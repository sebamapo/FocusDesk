#include "controller.h"
#include "context_rules.h"
#include <QDateTime>
#include <QCoreApplication>
#include <QDir>
#include <QUuid>

using namespace focusdesk;
Controller::Controller(QString dataDirectory, bool preview, QObject* parent)
    : QObject(parent), directory_(std::move(dataDirectory)), settings_(directory_+"/preferences.ini",QSettings::IniFormat),
      repository_(new LocalRepository(directory_+"/focusdesk.sqlite")), preview_(preview) {
    qRegisterMetaType<Interval>(); qRegisterMetaType<QVector<Interval>>();
    qRegisterMetaType<Session>(); qRegisterMetaType<Snapshot>();qRegisterMetaType<RuleSet>();
    qRegisterMetaType<ReportQuery>();qRegisterMetaType<ActivityReport>();qRegisterMetaType<HeatmapData>();qRegisterMetaType<QVector<Session>>();
    qRegisterMetaType<TitleRule>();qRegisterMetaType<IdleBlock>();qRegisterMetaType<Intervention>();
    close_=[this](const Observation& observation){return platform_.closeRestricted(observation);};
    minimize_=[this](const Observation& observation){return platform_.minimizeRestricted(observation);};
    observe_=[this]{return platform_.observe();};
    repository_->moveToThread(&worker_);
    connect(&worker_,&QThread::started,repository_,&LocalRepository::open);
    connect(&worker_,&QThread::finished,repository_,&QObject::deleteLater);
    connect(this,&Controller::writeIntervals,repository_,&LocalRepository::append);
    connect(this,&Controller::writeSession,repository_,&LocalRepository::saveSession);
    connect(this,&Controller::requestLoad,repository_,&LocalRepository::load);
    connect(this,&Controller::requestExport,repository_,&LocalRepository::exportCsv);
    connect(this,&Controller::requestClear,repository_,&LocalRepository::clearData);
    connect(this,&Controller::requestBackup,repository_,&LocalRepository::createBackup);
    connect(repository_,&LocalRepository::backupSaved,this,&Controller::backupSaved);
    auto backups=new QTimer(this);backups->setInterval(6*60*60*1000);connect(backups,&QTimer::timeout,this,[this]{if(ready_)emit requestBackup({});});backups->start();
    connect(this,&Controller::requestActivity,repository_,&LocalRepository::loadActivity);
    connect(this,&Controller::requestHeatmap,repository_,&LocalRepository::loadHeatmap);
    connect(this,&Controller::requestActivityExport,repository_,&LocalRepository::exportActivity);
    connect(this,&Controller::requestDeepPending,repository_,&LocalRepository::loadDeepPending);
    connect(this,&Controller::requestDeepAck,repository_,&LocalRepository::acknowledgeDeep);
    connect(this,&Controller::requestCategoryDetails,repository_,&LocalRepository::saveCategoryDetails);
    connect(this,&Controller::requestTitleRule,repository_,&LocalRepository::saveTitleRule);
    connect(this,&Controller::requestDeleteTitleRule,repository_,&LocalRepository::deleteTitleRule);
    connect(this,&Controller::requestIdleBegin,repository_,&LocalRepository::beginIdle);
    connect(this,&Controller::requestIdleTouch,repository_,&LocalRepository::touchIdle);
    connect(this,&Controller::requestIdleEnd,repository_,&LocalRepository::endIdle);
    connect(this,&Controller::requestIdleClassify,repository_,&LocalRepository::classifyIdle);
    connect(this,&Controller::requestIdleDiscard,repository_,&LocalRepository::discardIdle);
    connect(this,&Controller::requestIdlePending,repository_,&LocalRepository::loadPendingIdle);
    connect(this,&Controller::writeIntervention,repository_,&LocalRepository::auditIntervention);
    connect(this,&Controller::requestDeepContext,repository_,&LocalRepository::saveDeepContext);
    connect(this,&Controller::requestGoalTarget,repository_,&LocalRepository::setDailyGoal);
    connect(repository_,&LocalRepository::titleRuleSaved,this,&Controller::titleRuleSaved);
    connect(repository_,&LocalRepository::idleReturned,this,&Controller::idleReturned);
    connect(repository_,&LocalRepository::idleSaved,this,[this](QString id){emit idleSaved(id);refresh();});
    connect(repository_,&LocalRepository::deepContextRequested,this,&Controller::deepContextRequested);
    connect(repository_,&LocalRepository::deepContextSaved,this,&Controller::deepContextSaved);
    connect(repository_,&LocalRepository::dailyGoalReached,this,[this](qint64 elapsed,qint64 goal){emit notice("Daily goal reached!",QString("You have recorded %1 of productive time. Your daily goal is %2.").arg(duration(elapsed),duration(goal)));});
    connect(&platform_,&PlatformServices::inputReturned,this,[this](qint64 time){
        if(!idleActive_)return;
        const auto current=observe_();
        const auto threshold=std::clamp(settings_.value("idleMinutes",10).toInt(),1,120)*60000LL;
        // An input-sink notification alone must not split a continuous absence.
        // Validate it against Windows' last-input clock and desktop availability.
        if(current.state=="locked"||current.idleMs>=threshold){platform_.watchForReturn(true);return;}
        resumeFromIdle(time);
    });

    connect(repository_,&LocalRepository::activityReport,this,&Controller::activityReport);
    connect(repository_,&LocalRepository::heatmapLoaded,this,&Controller::heatmapLoaded);
    connect(repository_,&LocalRepository::deepPending,this,&Controller::deepSyncRequested);
    connect(repository_,&LocalRepository::activityChanged,this,&Controller::activityChanged);
    connect(repository_,&LocalRepository::reportError,this,&Controller::reportError);
    connect(repository_,&LocalRepository::productiveToday,this,&Controller::productiveToday);
    connect(this,&Controller::requestSaveCategory,repository_,&LocalRepository::saveCategory);
    connect(this,&Controller::requestDeleteCategory,repository_,&LocalRepository::deleteCategory);
    connect(this,&Controller::requestAssignCategory,repository_,&LocalRepository::assignCategory);
    connect(repository_,&LocalRepository::ruleError,this,&Controller::ruleError);
    connect(repository_,&LocalRepository::categorySaved,this,&Controller::categorySaved);
    connect(repository_,&LocalRepository::rulesChanged,this,[this](RuleSet rules){
        rules_=std::move(rules);ruleCache_.clear();for(const auto& rule:rules_.apps)if(rule.categoryId>0)ruleCache_.insert(rule.key,rule);
        titleCache_.clear();categoryCache_.clear();for(const auto& category:rules_.categories)categoryCache_.insert(category.id,category);
        for(const auto& rule:rules_.titles){auto expression=titleExpression(rule);if(expression.isValid())titleCache_.append({rule,expression});}
        bool any=false;for(const auto& rule:titleCache_)any=any||rule.rule.enabled;platform_.setTitleCapture(any&&settings_.value("context/enabled",true).toBool());
        lastInterventionTag_.clear();rulesReady_=true;
        if(ruleCache_.contains(quickKey_)){quickKey_.clear();quickName_.clear();emit uncategorizedApp({},{});}
        emit rulesChanged();refresh();
        if(!preview_&&(tracking_||focusModeActive()))evaluateRestriction(observe_());
    });
    connect(repository_,&LocalRepository::snapshot,this,&Controller::snapshot);
    connect(repository_,&LocalRepository::exported,this,[this](const QString&){emit notice("Export complete","Your activity CSV has been saved.");});
    connect(repository_,&LocalRepository::error,this,[this](const QString& message){
        tracking_=false;idleActive_=false;platform_.watchForReturn(false); sampleTimer_.stop(); previousWall_=0;
        if(focus_.running()) focus_.session.status="paused";
        emit changed(); emit focusChanged(); emit error(message);
    });
    connect(repository_,&LocalRepository::ready,this,[this]{
        ready_=true;updateContextPreferences();
        if(!preview_){sampleClock_.start();sampleTimer_.start(1000);setTracking(settings_.value("trackingConsent",false).toBool());}
        refresh(); emit storageReady();
    });
    connect(&sampleTimer_,&QTimer::timeout,this,&Controller::sample);
    connect(&focusTimer_,&QTimer::timeout,this,&Controller::focusTick);
    connect(&platform_,&PlatformServices::unavailable,this,[this]{
        if(focus_.running()) { focus_.session.status="paused"; saveFocus(); emit focusChanged(); emit notice("Focus paused","Your desktop became unavailable. Resume when you are ready."); }
        previousWall_=0; sampleClock_.restart(); flush();
    });
    focusTimer_.start(250); focusTickClock_.start();sampleClock_.start();
    worker_.start();
}
Controller::~Controller() { shutdown(); }
void Controller::setConsent(bool enabled) {
    settings_.setValue("trackingConsent",enabled); settings_.sync(); setTracking(enabled);
}
void Controller::setTracking(bool enabled) {
    enabled = enabled && ready_ && !preview_ && settings_.value("trackingConsent",false).toBool();
    if(tracking_ == enabled) return;
    if(!enabled&&idleActive_)resumeFromIdle(QDateTime::currentMSecsSinceEpoch());
    tracking_=enabled; previousWall_=0;
    continuousWork_=0;fatigueNotified_=false;
    if(enabled)observationStart_=QDateTime::currentMSecsSinceEpoch();
    if(enabled) { sampleClock_.start(); sampleTimer_.start(1000); sample(); }
    else { flush(); }
    emit changed(); refresh();
}
bool Controller::focusModeActive()const{return ready_&&rulesReady_&&!closed_&&focus_.running()&&focus_.session.mode!="break";}
void Controller::evaluateRestriction(const Observation& observed){
    auto current=resolveContext(observed);
    if(current.state!="active"||current.key.isEmpty()||current.processId==QCoreApplication::applicationPid()){lastInterventionTag_.clear();return;}
    auto app=ruleCache_.constFind(current.key);bool unknown=app==ruleCache_.cend()&&current.contextCategory==0;
    qint64 category=current.contextCategory>0?current.contextCategory:(app==ruleCache_.cend()?0:app->categoryId);
    bool restricted=current.contextCategory>0?categoryCache_.value(category).isRestricted:(app!=ruleCache_.cend()&&app->isRestricted);
    auto quickKey=unknown?current.key:QString(),quickName=unknown?current.name:QString();if(quickKey!=quickKey_||quickName!=quickName_){quickKey_=quickKey;quickName_=quickName;emit uncategorizedApp(quickKey_,quickName_);}
    QString explanation=current.name+" → "+(category>0?categoryCache_.value(category).name:QString("Uncategorized"));
    if(current.contextRule){for(const auto& entry:titleCache_)if(entry.rule.id==current.contextRule){explanation+=" · Title rule #"+QString::number(entry.rule.id)+": "+entry.rule.pattern+" (priority "+QString::number(entry.rule.priority)+")";break;}}
    else explanation+=category>0?" · Application category":" · No matching rule; allowed by default";
    if(explanation!=classification_){classification_=explanation;emit classificationChanged(explanation);}
    bool strict=focusModeActive()&&focus_.session.elapsed>=std::clamp(settings_.value("strict/preparationMinutes",0).toInt(),0,30)*60000LL&&settings_.value("strict/enabled",false).toBool();
    if(!strict||!restricted){lastInterventionTag_.clear();return;}
    auto tag=current.key+"|"+QString::number(current.window)+"|"+current.title+"|"+QString::number(category);
    auto action=settings_.value("strict/action","minimize").toString();
    if(action!="block"&&action!="close")action="minimize";
    // Block retries when the same window is brought back, even if no other app
    // was sampled between attempts. Bound intervention rate independently of pop-ups.
    if(tag==lastInterventionTag_&&(action!="block"||(lastInterventionClock_.isValid()&&lastInterventionClock_.elapsed()<500)))return;
    lastInterventionTag_=tag;lastInterventionClock_.restart();
    bool requested=action=="close"?close_(current):minimize_(current);auto now=QDateTime::currentMSecsSinceEpoch();
    emit writeIntervention({now,current.key,focus_.session.id,action,requested?"requested":"denied",category,current.contextRule});
    if(settings_.value("strict/showPopup",true).toBool()&&(!lastBlockedNotice_.contains(current.key)||now-lastBlockedNotice_.value(current.key)>=15000)){
        lastBlockedNotice_.insert(current.key,now);
        auto message=settings_.value("strict/popupMessage","Stay focused. You chose to keep this distraction out of your focus session.").toString().trimmed().left(500);
        if(message.isEmpty())message="Stay focused. You chose to keep this distraction out of your focus session.";
        emit distractionBlocked(current.name,message,requested);
    }
}
void Controller::sample() {
    if(!tracking_&&!focusModeActive()) return;
    auto now=QDateTime::currentMSecsSinceEpoch();
    auto delta=sampleClock_.restart();
    auto current=resolveContext(observe_());
    workAlerts(delta,current);
    if(tracking_&&processIdle(current,now))return;
    evaluateRestriction(current);
    if(!tracking_)return;
    qint64 threshold=settings_.value("idleMinutes",10).toInt()*60000LL;
    if(current.state!="locked" && current.idleMs>=threshold) current.state="idle";
    if(current.state=="active" && settings_.value("excludedApps").toStringList().contains(current.key)) current.state="excluded";
    if(previousWall_ && delta>0 && delta<=3000 && qAbs((now-previousWall_)-delta)<2000) {
        auto add=[&](qint64 from,qint64 to,QString state){
            if(to<=from) return;
            bool active=state=="active";
            pending_.append({from,to,delta*(to-from)/(now-previousWall_),active?previous_.key:QString(),active?previous_.name:QString(),state,active?previous_.contextCategory:0,active?previous_.contextRule:0});
        };
        if(current.state=="idle" && previous_.state=="active") {
            auto boundary=std::clamp(now-(current.idleMs-threshold),previousWall_,now);
            add(previousWall_,boundary,previous_.state); add(boundary,now,"idle");
        } else add(previousWall_,now,previous_.state);
    }
    if((current.state=="idle" || current.state=="locked") && focus_.running() && focus_.session.mode!="break") {
        focus_.session.status="paused"; saveFocus(); emit focusChanged();
        emit notice("Focus paused", "You appear to be away. Resume your session when you return.");
    }
    previous_=current; previousWall_=now;
    if(pending_.size()>=5) { flush(); refresh(); }
}
void Controller::flush() {
    if(!pending_.isEmpty()) { emit writeIntervals(pending_); pending_.clear(); }
}
void Controller::startFocus(QString label,int minutes,QString mode) {
    if(!ready_ || focus_.live()) return;
    lastInterventionTag_.clear();
    auto now=QDateTime::currentMSecsSinceEpoch();
    if(mode!="countdown"&&mode!="pomodoro"&&mode!="open_ended"&&mode!="break")return;
    minutes=std::clamp(minutes,1,240);
    focus_.session={QUuid::createUuid().toString(QUuid::WithoutBraces),label.trimmed().isEmpty()?(mode=="break"?"Break":"Focus session"):label.trimmed(),mode,"working",now,now,0,mode=="open_ended"?0:minutes*60000LL};
    focusTickClock_.restart(); saveFocus(); emit focusChanged();
    if(!preview_&&focusModeActive())evaluateRestriction(observe_());
}
void Controller::focusTick() {
    advanceFocus(focusTickClock_.restart());
}
void Controller::advanceFocus(qint64 delta) {
    if(!focus_.running()) return;
    bool completed=focus_.advance(delta);
    auto now=QDateTime::currentMSecsSinceEpoch();
    if(now-lastSave_>=1000 || completed || !focus_.running()) { saveFocus(); if(now-lastSummary_>=5000||completed||!focus_.running()){lastSummary_=now;refresh();} }
    emit focusChanged();
    if(completed) emit timerCompleted(focus_.session.mode=="break");
}
void Controller::saveFocus() {
    if(!focus_.exists()) return;
    focus_.session.updated=QDateTime::currentMSecsSinceEpoch(); lastSave_=focus_.session.updated;
    emit writeSession(focus_.session);
}
void Controller::toggleFocus() {
    if(!focus_.live()) return;
    // Commit the working delta before changing state, then anchor resume separately.
    if(focus_.running()) focusTick();
    if(!focus_.live()) return;
    focus_.session.status=focus_.running()?"paused":"working";lastInterventionTag_.clear();
    focusTickClock_.restart(); saveFocus(); emit focusChanged(); refresh();
}
void Controller::finishFocus(bool cancelled) {
    if(!focus_.live()) return;
    focusTick();
    if(!focus_.live()) return;
    focus_.session.status=cancelled?"cancelled":"completed";
    saveFocus(); emit focusChanged(); refresh();
}
std::pair<qint64,qint64> Controller::today() const {
    auto date=QDate::currentDate();
    return {date.startOfDay().toMSecsSinceEpoch(),date.addDays(1).startOfDay().toMSecsSinceEpoch()};
}
void Controller::refresh() { if(ready_) {auto [a,b]=today(); emit requestLoad(a,b);} }
void Controller::saveCategory(qint64 id,QString name,bool restricted){if(ready_)emit requestSaveCategory(id,name,restricted);}
void Controller::deleteCategory(qint64 id){if(ready_){flush();emit requestDeleteCategory(id);}}
void Controller::assignCategory(QString key,QString name,qint64 categoryId){if(ready_){flush();emit requestAssignCategory(key,name,categoryId);}}
void Controller::exclude(QString key) {
    auto list=settings_.value("excludedApps").toStringList();
    if(!list.contains(key)) list.append(key);
    settings_.setValue("excludedApps",list); settings_.sync();
    previousWall_=0;
    emit notice("Application excluded","Future observations will omit this application's identity. Existing records remain until deleted.");
}
void Controller::exportCsv(QString path) { flush(); auto [a,b]=today(); emit requestExport(path,a,b); }
void Controller::loadActivity(ReportQuery query){if(ready_){flush();emit requestActivity(query);}}
void Controller::loadHeatmap(int year){if(ready_)emit requestHeatmap(year);}
void Controller::exportActivity(QString path,ReportQuery query){if(ready_){flush();emit requestActivityExport(path,query);}}
void Controller::retryDeepSync(){if(ready_)emit requestDeepPending();}
void Controller::acknowledgeDeep(QString id){emit requestDeepAck(id);}
void Controller::backup(QString path){if(ready_){flush();settings_.sync();emit requestBackup(path);}}
void Controller::erase() {
    setTracking(false);
    if(focus_.live()) finishFocus(true);
    focus_.session={}; pending_.clear(); emit requestClear(); refresh(); emit focusChanged();
}
void Controller::shutdown() {
    if(closed_) return;
    if(idleActive_)resumeFromIdle(QDateTime::currentMSecsSinceEpoch());
    closed_=true; sampleTimer_.stop(); focusTimer_.stop(); flush();
    if(focus_.live()) { focus_.session.status="interrupted"; saveFocus(); }
    if(worker_.isRunning()) {
        QMetaObject::invokeMethod(repository_,&LocalRepository::shutdown,Qt::BlockingQueuedConnection);
        worker_.quit(); worker_.wait();
    }
    settings_.sync();
}
