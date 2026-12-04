#include "controller.h"
#include "context_rules.h"
#include <QCoreApplication>
#include <QDateTime>
#include <QUuid>
using namespace focusdesk;
Observation Controller::resolveContext(Observation current)const{
    current.contextCategory=0;current.contextRule=0;
    if(!settings_.value("context/enabled",true).toBool()||current.title.isEmpty())return current;
    for(const auto& compiled:titleCache_)if(compiled.rule.enabled&&titleExecutableMatches(compiled.rule.executable,current.key)&&compiled.expression.match(current.title.left(1024)).hasMatch()){current.contextCategory=compiled.rule.categoryId;current.contextRule=compiled.rule.id;break;}
    return current;
}
void Controller::updateContextPreferences(){
    bool any=false;for(const auto& rule:titleCache_)any=any||rule.rule.enabled;
    platform_.setTitleCapture(any&&settings_.value("context/enabled",true).toBool());
    auto hours=std::clamp(settings_.value("alerts/goalHours",4.0).toDouble(),0.25,16.0);emit requestGoalTarget(settings_.value("alerts/goalEnabled",true).toBool()?qint64(hours*3600000):0);
    emit protectionPreferencesChanged();
    lastInterventionTag_.clear();if(ready_&&!preview_&&focusModeActive())evaluateRestriction(observe_());refresh();
}
void Controller::saveCategoryDetails(qint64 id,QString name,bool restricted,bool productive){if(ready_)emit requestCategoryDetails(id,name,restricted,productive);}
void Controller::saveTitleRule(TitleRule rule){if(ready_)emit requestTitleRule(rule);}
void Controller::deleteTitleRule(qint64 id){if(ready_)emit requestDeleteTitleRule(id);}
void Controller::classifyIdle(QString id,qint64 category){if(ready_)emit requestIdleClassify(id,category);}
void Controller::discardIdle(QString id){if(ready_)emit requestIdleDiscard(id);}
void Controller::loadPendingIdle(){if(ready_)emit requestIdlePending();}
void Controller::saveDeepContext(QString id,QString summary){if(ready_)emit requestDeepContext(id,summary);}
bool Controller::processIdle(const Observation& current,qint64 now){
    auto threshold=std::clamp(settings_.value("idleMinutes",10).toInt(),1,120)*60000LL;
    if(idleActive_){
        if(current.state!="locked"&&current.idleMs<threshold){resumeFromIdle(now);return true;}
        if(now-idleHeartbeat_>=60000){idleHeartbeat_=now;emit requestIdleTouch(idleBlock_.id,now);}return true;
    }
    if(!settings_.value("idle/assignOnReturn",true).toBool()||current.idleMs<threshold)return false;
    idleBlock_={QUuid::createUuid().toString(QUuid::WithoutBraces),std::max(now-current.idleMs,observationStart_),0};idleActive_=true;idleHeartbeat_=now;
    flush();emit requestIdleBegin(idleBlock_,now);platform_.watchForReturn(true);previousWall_=0;continuousWork_=0;fatigueNotified_=false;
    if(focus_.running()&&focus_.session.mode!="break"){focus_.session.status="paused";saveFocus();emit focusChanged();}
    emit changed();return true;
}
void Controller::resumeFromIdle(qint64 now){
    if(!idleActive_)return;idleActive_=false;platform_.watchForReturn(false);previousWall_=0;sampleClock_.restart();emit requestIdleEnd(idleBlock_.id,now);idleBlock_={};emit changed();refresh();
}
void Controller::workAlerts(qint64 delta,const Observation& current){
    auto threshold=std::clamp(settings_.value("idleMinutes",10).toInt(),1,120)*60000LL;
    if(current.state!="active"||current.idleMs>=threshold||(focus_.running()&&focus_.session.mode=="break")||delta>3000){continuousWork_=0;fatigueNotified_=false;return;}
    if(delta>0)continuousWork_+=delta;
    auto limit=std::clamp(settings_.value("alerts/fatigueMinutes",90).toInt(),15,240)*60000LL;
    if(settings_.value("alerts/fatigueEnabled",true).toBool()&&!fatigueNotified_&&continuousWork_>=limit){fatigueNotified_=true;emit notice("Time for a break",QString("You have worked continuously for %1 minutes. Rest your eyes and move around for a moment.").arg(limit/60000));}
}
