#include "window.h"
#include "week_view.h"
#include "theme.h"
#include "alerts.h"
#include "windows_toast.h"
#include <QXmlStreamReader>
#include <QCheckBox>
#include <QStackedWidget>
#include <QSpinBox>
#include <QDoubleSpinBox>
#include <QSoundEffect>
#include <QDialogButtonBox>
#include <QTableWidget>
#include <QTableView>
#include <QStandardItemModel>
#include <QtCharts/QChartView>
#include <QtCharts/QHorizontalBarSeries>
#include <QtCharts/QBarSet>
#include <QProcess>
#include <QScopeGuard>
#ifdef Q_OS_WIN
#include <windows.h>
#include <wtsapi32.h>
#endif
#include <QComboBox>
#include <QDialog>
#include <QTabWidget>
#include <QMessageBox>
#include <QFrame>
#include <QScrollArea>
#include <QVBoxLayout>
#include <QDir>
#include <QLineEdit>
#include <QPushButton>
#include <QPlainTextEdit>
#include <QLabel>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest>

class FakeAlertOutput final : public AlertOutput {
public:
    int sounds=0,stops=0,desktop=0,clears=0;
    bool available=true;
    QString title,message;
    std::function<void()> activation;
    void playChime()override{++sounds;}
    void stopChime()override{++stops;}
    bool showDesktop(const QString& t,const QString& m)override{++desktop;title=t;message=m;return available;}
    void clearDesktop()override{++clears;}
    void onActivation(std::function<void()> callback)override{activation=std::move(callback);}
};

class UiTests final : public QObject {
    Q_OBJECT
private slots:
    void threeHoursAwayShowsOneQuestionWithTheEntireDuration(){
        QTemporaryDir dir;QVERIFY(dir.isValid());Controller c(dir.path(),true);MainWindow w(c,true);w.show();QTRY_VERIFY_WITH_TIMEOUT(c.ready(),5000);c.settings().setValue("idleMinutes",15);
        const auto start=QDateTime::currentMSecsSinceEpoch();c.observationStart_=start;QSignalSpy begun(&c,&Controller::requestIdleBegin),ended(&c,&Controller::requestIdleEnd),returned(&c,&Controller::idleReturned),saved(&c,&Controller::idleSaved);
        focusdesk::Observation observation;observation.state="active";observation.idleMs=15*60000LL;c.observe_=[&]{return observation;};QVERIFY(c.processIdle(observation,start+observation.idleMs));QCOMPARE(begun.size(),1);
        for(int n=1;n<=12;++n){observation.idleMs=n*15*60000LL;QVERIFY(c.processIdle(observation,start+observation.idleMs));QVERIFY(c.idleActive());QCOMPARE(ended.size(),0);}
        // A background raw-input notification does not establish that the user returned.
        emit c.platform().inputReturned(start+observation.idleMs);QVERIFY(c.idleActive());QCOMPARE(ended.size(),0);QCOMPARE(returned.size(),0);QVERIFY(!w.findChild<QDialog*>("idleReturnDialog"));
        observation.state="locked";observation.idleMs=0;emit c.platform().inputReturned(start+3*60*60000LL);QVERIFY(c.idleActive());QCOMPARE(ended.size(),0);
        observation.state="active";observation.idleMs=0;QVERIFY(c.processIdle(observation,start+3*60*60000LL));QVERIFY(!c.idleActive());QCOMPARE(ended.size(),1);
        QTRY_COMPARE(returned.size(),1);auto block=qvariant_cast<focusdesk::IdleBlock>(returned.first().first());QCOMPARE(block.end-block.start,3*60*60000LL);
        QTRY_VERIFY(w.findChild<QDialog*>("idleReturnDialog"));auto dialog=w.findChild<QDialog*>("idleReturnDialog");auto duration=dialog->findChild<QLabel*>("idleBlockDuration");QVERIFY(duration);QVERIFY(duration->text().contains("03:00:00"));
        dialog->findChild<QComboBox*>("idleCategory")->setCurrentIndex(0);dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Save)->click();QTRY_COMPARE(saved.size(),1);QTRY_VERIFY(!QApplication::activeModalWidget());QCOMPARE(returned.size(),1);c.shutdown();
    }
    void laterDoesNotReplayAnOlderAbsenceWhenAnotherOneEnds(){
        QTemporaryDir dir;QVERIFY(dir.isValid());Controller c(dir.path(),true);MainWindow w(c,true);w.show();QTRY_VERIFY_WITH_TIMEOUT(c.ready(),5000);QSignalSpy returned(&c,&Controller::idleReturned);
        auto now=QDateTime::currentMSecsSinceEpoch();emit c.requestIdleBegin({"first-away",now-7200000,0},now-6300000);emit c.requestIdleEnd("first-away",now-3600000);
        QTRY_COMPARE(returned.size(),1);QTRY_VERIFY(QApplication::activeModalWidget());auto first=qobject_cast<QDialog*>(QApplication::activeModalWidget());QVERIFY(first);first->reject();QTRY_VERIFY(!QApplication::activeModalWidget());QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);
        emit c.requestIdleBegin({"second-away",now-1800000,0},now-900000);emit c.requestIdleEnd("second-away",now);
        QTRY_COMPARE(returned.size(),2);QCOMPARE(qvariant_cast<focusdesk::IdleBlock>(returned.last().first()).id,QString("second-away"));QTRY_VERIFY(QApplication::activeModalWidget());qobject_cast<QDialog*>(QApplication::activeModalWidget())->reject();QTest::qWait(600);QVERIFY(!QApplication::activeModalWidget());QCOMPARE(returned.size(),2);c.shutdown();
    }
    void rawInputWhileLockedOrSuspendedDoesNotEndAnAbsence(){
#ifdef Q_OS_WIN
        PlatformServices platform;QSignalSpy returned(&platform,&PlatformServices::inputReturned);platform.watchForReturn(true);qintptr result=0;MSG msg{};msg.message=WM_WTSSESSION_CHANGE;msg.wParam=WTS_SESSION_LOCK;platform.nativeEventFilter({},&msg,&result);msg.message=WM_INPUT;platform.nativeEventFilter({},&msg,&result);QCOMPARE(returned.size(),0);
        msg.message=WM_WTSSESSION_CHANGE;msg.wParam=WTS_SESSION_UNLOCK;platform.nativeEventFilter({},&msg,&result);msg.message=WM_POWERBROADCAST;msg.wParam=PBT_APMSUSPEND;platform.nativeEventFilter({},&msg,&result);msg.message=WM_INPUT;platform.nativeEventFilter({},&msg,&result);QCOMPARE(returned.size(),0);
        msg.message=WM_POWERBROADCAST;msg.wParam=PBT_APMRESUMEAUTOMATIC;platform.nativeEventFilter({},&msg,&result);msg.message=WM_INPUT;platform.nativeEventFilter({},&msg,&result);QCOMPARE(returned.size(),1);
#endif
    }
    void blockRetriesWhilePopupIsOptionalAndPersonalized(){
        QTemporaryDir dir;QVERIFY(dir.isValid());Controller c(dir.path(),true);QTRY_VERIFY_WITH_TIMEOUT(c.ready(),5000);
        c.assignCategory("game.exe","Game",3);QTRY_VERIFY(c.ruleCache_.contains("game.exe"));
        focusdesk::Observation app;app.key="game.exe";app.name="Game";app.state="active";app.window=123;app.processId=999999;
        int attempts=0;c.minimize_=[&](const focusdesk::Observation&){++attempts;return true;};
        c.settings().setValue("strict/enabled",true);c.settings().setValue("strict/action","block");c.settings().setValue("strict/showPopup",false);
        QSignalSpy popup(&c,&Controller::distractionBlocked),notices(&c,&Controller::notice),audits(&c,&Controller::writeIntervention);
        c.startFocus("Study",25,"countdown");c.evaluateRestriction(app);QCOMPARE(attempts,1);QCOMPARE(popup.size(),0);QCOMPARE(notices.size(),0);
        c.evaluateRestriction(app);QCOMPARE(attempts,1);QTest::qWait(510);c.evaluateRestriction(app);QCOMPARE(attempts,2);
        c.settings().setValue("strict/showPopup",true);c.settings().setValue("strict/popupMessage","Remember your exam <b>tomorrow</b>!");
        c.lastInterventionTag_.clear();c.evaluateRestriction(app);QCOMPARE(popup.size(),1);QCOMPARE(popup.first().at(1).toString(),QString("Remember your exam <b>tomorrow</b>!"));QVERIFY(popup.first().at(2).toBool());
        QCOMPARE(qvariant_cast<focusdesk::Intervention>(audits.last().at(0)).action,QString("block"));
        c.lastInterventionTag_.clear();c.evaluateRestriction(app);QCOMPARE(popup.size(),1);
        c.toggleFocus();int before=attempts;c.evaluateRestriction(app);QCOMPARE(attempts,before);
        c.toggleFocus();c.settings().setValue("strict/showPopup",false);c.evaluateRestriction(app);QVERIFY(attempts>before);QCOMPARE(popup.size(),1);
        c.finishFocus();before=attempts;c.evaluateRestriction(app);QCOMPARE(attempts,before);c.shutdown();
    }
    void distractionPopupSettingsPersistAndNeverStack(){
        QTemporaryDir dir;QVERIFY(dir.isValid());
        {
            Controller c(dir.path(),true);MainWindow w(c,true);QTRY_VERIFY_WITH_TIMEOUT(c.ready(),5000);
            auto toggle=w.findChild<QCheckBox*>("strictPopupEnabled");auto message=w.findChild<QPlainTextEdit*>("strictPopupMessage");auto action=w.findChild<QComboBox*>("strictAction");QVERIFY(toggle);QVERIFY(message);QVERIFY(action);
            action->setCurrentIndex(action->findData("block"));message->setPlainText("Finish your project <b>first</b>.");w.findChild<QCheckBox*>("strictModeEnabled")->setChecked(true);
            c.startFocus("Work",25,"countdown");emit c.distractionBlocked("Game",message->toPlainText(),true);
            auto dialog=w.findChild<QDialog*>("distractionPopup");QVERIFY(dialog);QVERIFY(dialog->isVisible());QVERIFY(!dialog->isModal());
            auto label=dialog->findChild<QLabel*>("distractionMessage");QCOMPARE(label->textFormat(),Qt::PlainText);QCOMPARE(label->text(),message->toPlainText());
            emit c.distractionBlocked("Another game","Another reminder",true);QCOMPARE(w.findChildren<QDialog*>("distractionPopup").size(),1);
            toggle->setChecked(false);QVERIFY(!dialog->isVisible());QVERIFY(!message->isEnabled());
            emit c.distractionBlocked("Game","Must stay silent",true);QVERIFY(!dialog->isVisible());
            toggle->setChecked(true);QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);
            emit c.distractionBlocked("Game","Resume work",true);dialog=w.findChild<QDialog*>("distractionPopup");QVERIFY(dialog);QVERIFY(dialog->isVisible());c.toggleFocus();QVERIFY(!dialog->isVisible());c.shutdown();
        }
        Controller recovered(dir.path(),true);QCOMPARE(recovered.settings().value("strict/action").toString(),QString("block"));QVERIFY(recovered.settings().value("strict/showPopup").toBool());QCOMPARE(recovered.settings().value("strict/popupMessage").toString(),QString("Finish your project <b>first</b>."));recovered.shutdown();
    }
    void idleBackfillNeverPredatesTheCurrentObservationRun(){
        QTemporaryDir dir(QDir::currentPath()+"/idle-boundary-test-XXXXXX");Controller c(dir.path(),true);QTRY_VERIFY_WITH_TIMEOUT(c.ready(),5000);c.settings().setValue("idleMinutes",1);auto now=QDateTime::currentMSecsSinceEpoch();c.observationStart_=now-2000;focusdesk::Observation away;away.state="active";away.idleMs=120000;QSignalSpy started(&c,&Controller::requestIdleBegin);QVERIFY(c.processIdle(away,now));QCOMPARE(started.size(),1);QCOMPARE(qvariant_cast<focusdesk::IdleBlock>(started.first().at(0)).start,now-2000);c.resumeFromIdle(now+1000);c.shutdown();
    }
    void windowsInputSinkRegistrationAndOneShotReturn(){
#ifdef Q_OS_WIN
        if(QGuiApplication::platformName()!="windows")QSKIP("Runs separately with the native Windows platform and a hidden owned window.");
        QWidget window;PlatformServices platform;platform.registerWindow(window.winId());
        if(!platform.inputEventsAvailable())QSKIP("Windows did not allow Raw Input registration in this execution environment; polling fallback remains available.");
        QSignalSpy returned(&platform,&PlatformServices::inputReturned);platform.watchForReturn(true);MSG message{};message.message=WM_INPUT;qintptr result=0;QVERIFY(!platform.nativeEventFilter({},&message,&result));QCOMPARE(returned.size(),1);QVERIFY(returned.first().first().toLongLong()>0);platform.nativeEventFilter({},&message,&result);QCOMPARE(returned.size(),1);
#else
        QSKIP("Windows-only integration test.");
#endif
    }
    void titleContextPriorityAndStrictPhaseAreIndependentOfExecutable(){
        QTemporaryDir dir(QDir::currentPath()+"/title-engine-test-XXXXXX");Controller c(dir.path(),true);QTRY_VERIFY_WITH_TIMEOUT(c.ready(),5000);c.assignCategory("c:/chrome.exe","Chrome",3);QTRY_VERIFY(c.ruleCache_.contains("c:/chrome.exe"));
        c.saveTitleRule({0,"chrome.exe","*Docs*","wildcard",20,3,true});c.saveTitleRule({0,"chrome.exe","Docs|Manual","regex",100,1,true});QTRY_COMPARE(c.titleCache_.size(),2);
        focusdesk::Observation app;app.key="c:/chrome.exe";app.name="Chrome";app.title="C++ Docs / Manual";app.state="active";app.window=1234;app.processId=999999;QCOMPARE(c.resolveContext(app).contextCategory,1);
        int closed=0,minimized=0;c.close_=[&](const focusdesk::Observation&){++closed;return true;};c.minimize_=[&](const focusdesk::Observation&){++minimized;return true;};c.settings().setValue("strict/enabled",true);c.settings().setValue("strict/action","close");c.settings().setValue("strict/preparationMinutes",10);QSignalSpy audits(&c,&Controller::writeIntervention);
        c.startFocus("Study",25,"countdown");app.title="Video";c.evaluateRestriction(app);QCOMPARE(closed,0);c.focus_.session.elapsed=600001;c.evaluateRestriction(app);QCOMPARE(closed,1);QCOMPARE(minimized,0);QCOMPARE(audits.size(),1);QCOMPARE(qvariant_cast<focusdesk::Intervention>(audits.first().at(0)).action,QString("close"));c.evaluateRestriction(app);QCOMPARE(closed,1);
        app.title="Docs";c.evaluateRestriction(app);QCOMPARE(closed,1);app.title="Video";c.evaluateRestriction(app);QCOMPARE(closed,2);c.toggleFocus();app.title="Other video";c.evaluateRestriction(app);QCOMPARE(closed,2);c.shutdown();
    }
    void strictProtectionStartsImmediatelyOrAfterPreparationAndExplainsRules(){
        QTemporaryDir dir(QDir::currentPath()+"/reliability-XXXXXX");QVERIFY(dir.isValid());Controller c(dir.path(),true);QTRY_VERIFY_WITH_TIMEOUT(c.ready(),5000);c.assignCategory("game.exe","Game",3);QTRY_VERIFY(c.ruleCache_.contains("game.exe"));focusdesk::Observation app;app.key="game.exe";app.name="Game";app.state="active";app.window=123;app.processId=999999;int attempts=0;c.minimize_=[&](const focusdesk::Observation&){++attempts;return true;};QSignalSpy explanations(&c,&Controller::classificationChanged);c.settings().setValue("strict/enabled",true);c.startFocus("Work",25,"countdown");c.evaluateRestriction(app);QCOMPARE(attempts,1);QVERIFY(!explanations.isEmpty());QVERIFY(explanations.last().first().toString().contains("Application category"));
        c.settings().setValue("strict/preparationMinutes",2);c.evaluateRestriction(app);QCOMPARE(attempts,1);c.focus_.session.elapsed=119999;c.evaluateRestriction(app);QCOMPARE(attempts,1);c.focus_.session.elapsed=120000;c.evaluateRestriction(app);QCOMPARE(attempts,2);c.toggleFocus();c.evaluateRestriction(app);QCOMPARE(attempts,2);c.shutdown();
    }
    void fatigueAlertsResetAfterRestAndDoNotRepeat(){
        QTemporaryDir dir(QDir::currentPath()+"/fatigue-test-XXXXXX");Controller c(dir.path(),true);QTRY_VERIFY_WITH_TIMEOUT(c.ready(),5000);c.settings().setValue("alerts/fatigueMinutes",15);QSignalSpy notices(&c,&Controller::notice);focusdesk::Observation app;app.state="active";for(int i=0;i<300;++i)c.workAlerts(3000,app);QCOMPARE(notices.size(),1);c.workAlerts(3000,app);QCOMPARE(notices.size(),1);app.idleMs=600000;c.workAlerts(1000,app);app.idleMs=0;for(int i=0;i<300;++i)c.workAlerts(3000,app);QCOMPARE(notices.size(),2);c.settings().setValue("alerts/fatigueEnabled",false);c.continuousWork_=900000;c.fatigueNotified_=false;c.workAlerts(1000,app);QCOMPARE(notices.size(),2);c.shutdown();
    }
    void returnDialogSavesManualTimeWithoutResumingFocus(){
        QTemporaryDir dir(QDir::currentPath()+"/idle-ui-test-XXXXXX");Controller c(dir.path(),true);MainWindow w(c,true);w.show();QTRY_VERIFY_WITH_TIMEOUT(c.ready(),5000);c.settings().setValue("idleMinutes",1);c.tracking_=true;c.startFocus("Keep paused",25,"countdown");focusdesk::Observation away;away.state="active";away.idleMs=61000;auto now=QDateTime::currentMSecsSinceEpoch();QVERIFY(c.processIdle(away,now));QVERIFY(c.idleActive());QCOMPARE(c.session().status,QString("paused"));auto elapsed=c.session().elapsed;c.resumeFromIdle(now+1000);
        QTRY_VERIFY_WITH_TIMEOUT(QApplication::activeModalWidget()&&QApplication::activeModalWidget()->objectName()=="idleReturnDialog",5000);auto dialog=qobject_cast<QDialog*>(QApplication::activeModalWidget());QVERIFY(dialog);auto categories=dialog->findChild<QComboBox*>("idleCategory");QVERIFY(categories);categories->setCurrentIndex(categories->findData(qint64(1)));QSignalSpy saved(&c,&Controller::idleSaved);dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Save)->click();QTRY_COMPARE(saved.size(),1);QTRY_VERIFY(!QApplication::activeModalWidget());QCOMPARE(c.session().elapsed,elapsed);QCOMPARE(c.session().status,QString("paused"));c.shutdown();
    }
    void optionalCalendarSummaryIsEnteredBeforeQueueing(){
        QTemporaryDir dir(QDir::currentPath()+"/summary-ui-test-XXXXXX");Controller c(dir.path(),true);MainWindow w(c,true);w.show();QTRY_VERIFY_WITH_TIMEOUT(c.ready(),5000);auto now=QDateTime::currentMSecsSinceEpoch();focusdesk::Session session{"semantic-ui","Generic","countdown","working",now-720000,now-720000,0,720000};emit c.writeSession(session);session.updated=now;session.elapsed=720000;session.status="completed";QSignalSpy pending(&c,&Controller::deepSyncRequested),saved(&c,&Controller::deepContextSaved);emit c.writeSession(session);
        QTRY_VERIFY_WITH_TIMEOUT(QApplication::activeModalWidget()&&QApplication::activeModalWidget()->objectName()=="deepContextDialog",5000);auto dialog=qobject_cast<QDialog*>(QApplication::activeModalWidget());auto title=dialog->findChild<QLineEdit*>("deepContextTitle");QVERIFY(title);title->setText("Documentar el parser");dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Save)->click();QTRY_COMPARE(saved.size(),1);QTRY_VERIFY(!QApplication::activeModalWidget());bool found=false;for(const auto& call:pending)for(const auto& item:qvariant_cast<QVector<focusdesk::Session>>(call.at(0)))if(item.id==session.id&&item.label=="Documentar el parser")found=true;QVERIFY(found);c.shutdown();
    }
    void contextSettingsCreateRuleAndPersistOptions(){
        QTemporaryDir dir(QDir::currentPath()+"/context-ui-test-XXXXXX");Controller c(dir.path(),true);MainWindow w(c,true);w.show();w.showPage(4);QTRY_VERIFY_WITH_TIMEOUT(c.ready(),5000);auto create=w.findChild<QPushButton*>("createTitleRule");QVERIFY(create);bool filled=false;QTimer::singleShot(0,&w,[&]{auto dialog=qobject_cast<QDialog*>(QApplication::activeModalWidget());if(!dialog)return;QTimer::singleShot(2500,dialog,&QDialog::reject);auto pattern=dialog->findChild<QLineEdit*>("rulePattern");auto executable=dialog->findChild<QLineEdit*>("ruleExecutable");auto category=dialog->findChild<QComboBox*>("ruleCategory");if(!pattern||!executable||!category)return;filled=true;pattern->setText("*Documentation*");executable->setText("chrome.exe");category->setCurrentIndex(category->findData(qint64(1)));dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Save)->click();});create->click();QVERIFY(filled);QTRY_COMPARE(c.rules().titles.size(),1);auto strict=w.findChild<QCheckBox*>("strictModeEnabled");QVERIFY(strict);QVERIFY(!strict->isChecked());strict->setChecked(true);QVERIFY(c.settings().value("strict/enabled").toBool());QVERIFY(w.findChild<QSpinBox*>("fatigueMinutes"));QVERIFY(w.findChild<QDoubleSpinBox*>("dailyGoalHours"));c.shutdown();
    }
    void activityChartsFiltersAndInlineCategoryEditing(){
        QTemporaryDir dir(QDir::currentPath()+"/activity-ui-test-XXXXXX");QVERIFY(dir.isValid());Controller c(dir.path(),true);MainWindow w(c,true);w.show();QTRY_VERIFY_WITH_TIMEOUT(c.ready(),5000);
        auto yesterday=QDate::currentDate().addDays(-1);auto start=yesterday.startOfDay().addSecs(36000).toMSecsSinceEpoch();QVector<focusdesk::Interval> intervals;for(int app=0;app<6;++app)for(int sample=0;sample<app+1;++sample){auto key=QString("c:/app%1.exe").arg(app);intervals.append({start,start+2000,2000,key,QString("App %1").arg(app),"active"});start+=2000;}emit c.writeIntervals(intervals);QTRY_COMPARE(c.rules().apps.size(),6);
        w.showPage(2);auto period=w.findChild<QComboBox*>("activityPeriod");auto apps=w.findChild<QTableView*>("activityAppsTable");auto detail=w.findChild<QTableView*>("activityDetailTable");auto chart=w.findChild<QChartView*>("topAppsChart");QVERIFY(period&&apps&&detail&&chart);period->setCurrentIndex(1);QTRY_COMPARE_WITH_TIMEOUT(apps->model()->rowCount(),6,5000);
        auto series=qobject_cast<QHorizontalBarSeries*>(chart->chart()->series().first());QVERIFY(series);QCOMPARE(series->barSets().first()->count(),5);QVERIFY(detail->mapTo(&w,QPoint()).y()>chart->mapTo(&w,QPoint()).y()+chart->height());QVERIFY(!w.findChild<QPushButton*>("quickCategorize"));
        auto index=apps->model()->index(0,1);auto key=index.data(Qt::UserRole+1).toString();apps->edit(index);auto editor=apps->findChild<QComboBox*>();QVERIFY(editor);auto restricted=editor->findData(qint64(3));QVERIFY(restricted>=0);editor->setCurrentIndex(restricted);QMetaObject::invokeMethod(editor,"activated",Q_ARG(int,restricted));QTRY_COMPARE(c.ruleCache_.value(key).categoryId,3);
        auto categories=w.findChild<QComboBox*>("activityCategoryFilter");categories->setCurrentIndex(categories->findData(qint64(3)));QTRY_COMPARE_WITH_TIMEOUT(apps->model()->rowCount(),1,5000);period->setCurrentIndex(0);QTRY_COMPARE_WITH_TIMEOUT(apps->model()->rowCount(),0,5000);c.shutdown();
    }
    void controlledNativeWindowMinimization(){
#ifdef Q_OS_WIN
        if(!qEnvironmentVariableIsSet("FOCUSDESK_NATIVE_WINDOW_TEST"))QSKIP("Opt-in native integration test uses only a dedicated blank test process.");
        QProcess child;child.start(QCoreApplication::applicationDirPath()+"/FocusDeskMinimizeTarget.exe");QVERIFY(child.waitForStarted(3000));auto cleanup=qScopeGuard([&]{child.terminate();child.waitForFinished(3000);});
        PlatformServices platform;focusdesk::Observation observed;
        for(int i=0;i<50;++i){observed=platform.observe();if(observed.processId==child.processId())break;QTest::qWait(50);}
        if(observed.processId!=child.processId())QSKIP("Windows did not grant foreground activation to the dedicated test process.");
        QVERIFY(observed.window!=0);QVERIFY(!IsIconic(reinterpret_cast<HWND>(observed.window)));QVERIFY(platform.minimizeRestricted(observed));QTRY_VERIFY_WITH_TIMEOUT(IsIconic(reinterpret_cast<HWND>(observed.window)),3000);
        QVERIFY(!platform.minimizeRestricted(observed)); // A minimized/stale foreground target is rejected.
#else
        QSKIP("Windows-only integration test.");
#endif
    }
    void committedRuleChangeImmediatelyRechecksForegroundWithoutRecording(){
        QTemporaryDir dir(QDir::currentPath()+"/live-rule-test-XXXXXX");QVERIFY(dir.isValid());Controller c(dir.path(),true);QTRY_VERIFY_WITH_TIMEOUT(c.ready(),5000);
        focusdesk::Observation app;app.key="c:/reader.exe";app.name="Reader";app.state="active";app.processId=999999;app.window=1234;int minimizes=0;c.observe_=[app]{return app;};c.minimize_=[&](const focusdesk::Observation&){++minimizes;return true;};c.preview_=false;
        QSignalSpy records(&c,&Controller::writeIntervals);c.settings().setValue("strict/enabled",true);c.startFocus("Work",25,"countdown");c.focus_.session.elapsed=600001;QCOMPARE(minimizes,0);
        c.assignCategory(app.key,app.name,3);QTRY_COMPARE(minimizes,1);QVERIFY(c.ruleCache_.value(app.key).isRestricted);
        c.saveCategory(3,"Allowed now",false);QTRY_VERIFY(!c.ruleCache_.value(app.key).isRestricted);c.sample();QCOMPARE(minimizes,1);
        c.saveCategory(3,"Work / Good",true);QTRY_COMPARE(minimizes,2);c.sample();QCOMPARE(minimizes,2);QCOMPARE(records.size(),0);QVERIFY(c.pending_.isEmpty());QVERIFY(!c.tracking());c.shutdown();
    }
    void focusRulesUseCommittedCategoryFlags(){
        QTemporaryDir dir(QDir::currentPath()+"/focus-rule-test-XXXXXX");QVERIFY(dir.isValid());Controller c(dir.path(),true);QTRY_VERIFY_WITH_TIMEOUT(c.ready(),5000);QCOMPARE(c.rules().categories.size(),6);
        int minimizes=0;c.minimize_=[&](const focusdesk::Observation&){++minimizes;return true;};focusdesk::Observation app;app.key="c:/example/game.exe";app.name="Game";app.state="active";app.window=1234;app.processId=999999;
        QSignalSpy notices(&c,&Controller::distractionBlocked),unknown(&c,&Controller::uncategorizedApp),invalid(&c,&Controller::ruleError);
        c.settings().setValue("strict/enabled",true);c.startFocus("Test",25,"countdown");c.focus_.session.elapsed=600001;QVERIFY(c.focusModeActive());QVERIFY(!c.tracking());c.evaluateRestriction(app);QCOMPARE(minimizes,0);QCOMPARE(unknown.size(),1);
        c.assignCategory(app.key,app.name,1);QTRY_VERIFY(c.ruleCache_.contains(app.key));c.evaluateRestriction(app);QCOMPARE(minimizes,0);
        c.saveCategory(0,"Work / Good",true);QTRY_COMPARE(c.rules().categories.size(),7);auto id=c.rules().categories.last().id;c.assignCategory(app.key,app.name,id);QTRY_COMPARE(c.ruleCache_.value(app.key).categoryId,id);
        for(int i=0;i<5;++i)c.evaluateRestriction(app);QCOMPARE(minimizes,1);QCOMPARE(notices.size(),1);
        c.saveCategory(id,"Gaming but allowed",false);QTRY_VERIFY(!c.ruleCache_.value(app.key).isRestricted);c.evaluateRestriction(app);QCOMPARE(minimizes,1);QCOMPARE(c.session().status,QString("working"));
        c.saveCategory(id,"Restricted reading",true);QTRY_VERIFY(c.ruleCache_.value(app.key).isRestricted);c.assignCategory(app.key,app.name,99999);QTRY_COMPARE(invalid.size(),1);QVERIFY(c.ruleCache_.value(app.key).isRestricted);
        c.toggleFocus();c.evaluateRestriction(app);QCOMPARE(minimizes,1);c.toggleFocus();c.evaluateRestriction(app);QCOMPARE(minimizes,2);c.finishFocus();c.evaluateRestriction(app);QCOMPARE(minimizes,2);
        c.startFocus("Break",5,"break");c.evaluateRestriction(app);QCOMPARE(minimizes,2);c.finishFocus(true);
        c.startFocus("Again",25,"pomodoro");c.minimize_=[](const focusdesk::Observation&){return false;};auto before=notices.size();c.evaluateRestriction(app);QCOMPARE(notices.size(),before);
        c.assignCategory(app.key,app.name,0);QTRY_VERIFY(!c.ruleCache_.contains(app.key));c.evaluateRestriction(app);QCOMPARE(minimizes,2);c.shutdown();
    }
    void categoryManagerCreatesAndUpdatesCategories(){
        QTemporaryDir dir(QDir::currentPath()+"/category-ui-test-XXXXXX");QVERIFY(dir.isValid());Controller c(dir.path(),true);MainWindow w(c,true);w.show();w.showPage(4);w.findChild<QTabWidget*>("settingsTabs")->setCurrentIndex(2);QTRY_VERIFY_WITH_TIMEOUT(c.ready(),5000);
        auto table=w.findChild<QTableWidget*>("categoryTable");auto create=w.findChild<QPushButton*>("createCategory");QVERIFY(table&&create);QTRY_COMPARE(table->rowCount(),6);bool filled=false;
        QTimer::singleShot(0,&w,[&]{auto dialog=qobject_cast<QDialog*>(QApplication::activeModalWidget());if(!dialog)return;QTimer::singleShot(2000,dialog,&QDialog::reject);auto name=dialog->findChild<QLineEdit*>("categoryName");auto restricted=dialog->findChild<QCheckBox*>("categoryRestricted");auto buttons=dialog->findChild<QDialogButtonBox*>();if(!name||!restricted||!buttons)return;filled=true;QCOMPARE(restricted->text(),QString("Restrict during Focus Mode"));name->setText("Social Media");restricted->setChecked(true);buttons->button(QDialogButtonBox::Save)->click();});
        create->click();QVERIFY(filled);QTRY_COMPARE(table->rowCount(),7);auto id=c.rules().categories.last().id;QVERIFY(c.rules().categories.last().isRestricted);
        auto toggle=w.findChild<QCheckBox*>("categoryRestriction_"+QString::number(id));QVERIFY(toggle);toggle->setChecked(false);QTRY_VERIFY(!c.rules().categories.last().isRestricted);QCOMPARE(c.rules().categories.last().name,QString("Social Media"));
        auto coreDelete=w.findChild<QPushButton*>("deleteCategory_1");QVERIFY(coreDelete);QVERIFY(!coreDelete->isEnabled());
        auto remove=w.findChild<QPushButton*>("deleteCategory_"+QString::number(id));QVERIFY(remove);bool cancelled=false,confirmed=false;
        QTimer::singleShot(0,&w,[&]{auto box=qobject_cast<QMessageBox*>(QApplication::activeModalWidget());if(box){cancelled=true;box->button(QMessageBox::Cancel)->click();}});remove->click();QVERIFY(cancelled);QCOMPARE(table->rowCount(),7);
        QTimer::singleShot(0,&w,[&]{auto box=qobject_cast<QMessageBox*>(QApplication::activeModalWidget());if(box){confirmed=true;box->button(QMessageBox::Yes)->click();}});remove->click();QVERIFY(confirmed);QTRY_COMPARE(table->rowCount(),6);
        QVERIFY(!w.findChild<QPushButton*>("quickCategorize"));c.shutdown();
    }
    void nativeMinimizerRejectsInvalidAndOwnWindows(){
        PlatformServices platform;focusdesk::Observation observation;QVERIFY(!platform.minimizeRestricted(observation));
        QWidget window;observation.state="active";observation.key=QCoreApplication::applicationFilePath().toLower();observation.processId=QCoreApplication::applicationPid();observation.window=window.winId();platform.registerWindow(window.winId());QVERIFY(!platform.minimizeRestricted(observation));
        observation.processId=999999;observation.window=1;QVERIFY(!platform.minimizeRestricted(observation));
    }
    void nativeToastPayloadIsSilentAndEscapesText(){
        auto xml=timerToastXml("Focus <complete>","Rest & recover","C:/FocusDesk/icon.png");QXmlStreamReader reader(xml);
        QStringList texts;bool silent=false,icon=false;
        while(!reader.atEnd()){
            reader.readNext();if(!reader.isStartElement())continue;
            if(reader.name()==u"text")texts<<reader.readElementText();
            else if(reader.name()==u"audio")silent=reader.attributes().value("silent")==u"true";
            else if(reader.name()==u"image")icon=reader.attributes().value("placement")==u"appLogoOverride"&&reader.attributes().value("src").startsWith(u"file:");
        }
        QVERIFY(!reader.hasError());QCOMPARE(texts,QStringList({"Focus <complete>","Rest & recover"}));QVERIFY(silent);QVERIFY(icon);
    }
    void independentAlertsAndSavedSettings(){
        QTemporaryDir dir(QDir::currentPath()+"/alert-test-XXXXXX");QVERIFY(dir.isValid());
        QSettings settings(dir.path()+"/preferences.ini",QSettings::IniFormat);QSystemTrayIcon tray;
        auto fake=std::make_unique<FakeAlertOutput>();auto output=fake.get();
        TimerAlerts alerts(settings,tray,MainWindow::appIcon(),dir.path(),true,nullptr,std::move(fake));
        QSignalSpy activation(&alerts,&TimerAlerts::activated),failure(&alerts,&TimerAlerts::deliveryUnavailable);
        QVERIFY(alerts.soundsEnabled());QVERIFY(alerts.desktopEnabled());
        alerts.timerCompleted(false);QCOMPARE(output->sounds,1);QCOMPARE(output->desktop,1);QCOMPARE(output->title,QString("Focus Session Complete"));QVERIFY(output->message.contains("5-minute break"));
        alerts.setSoundsEnabled(false);alerts.timerCompleted(true);QCOMPARE(output->sounds,1);QCOMPARE(output->desktop,2);QCOMPARE(output->title,QString("Break Complete"));QCOMPARE(output->stops,1);
        alerts.setSoundsEnabled(true);alerts.setDesktopEnabled(false);alerts.timerCompleted(false);QCOMPARE(output->sounds,2);QCOMPARE(output->desktop,2);QCOMPARE(output->clears,1);
        alerts.setSoundsEnabled(false);alerts.timerCompleted(false);QCOMPARE(output->sounds,2);QCOMPARE(output->desktop,2);
        QSettings reopened(dir.path()+"/preferences.ini",QSettings::IniFormat);QVERIFY(!reopened.value("notifications/timerSounds",true).toBool());QVERIFY(!reopened.value("notifications/desktop",true).toBool());
        output->activation();QTRY_COMPARE(activation.size(),1);
        alerts.setDesktopEnabled(true);output->available=false;alerts.timerCompleted(false);QCOMPARE(failure.size(),1);QCOMPARE(output->sounds,2);
    }
    void timersAlertOnlyOnNaturalCompletion(){
        QTemporaryDir dir(QDir::currentPath()+"/alert-test-XXXXXX");QVERIFY(dir.isValid());Controller c(dir.path(),true);
        QTRY_VERIFY_WITH_TIMEOUT(c.ready(),5000);QSignalSpy completed(&c,&Controller::timerCompleted);
        c.startFocus("Focus",1,"countdown");for(int i=0;i<29;++i)c.advanceFocus(2000);QCOMPARE(completed.size(),0);
        c.advanceFocus(2000);QCOMPARE(completed.size(),1);QCOMPARE(completed.last().at(0).toBool(),false);QCOMPARE(c.session().status,QString("completed"));QCOMPARE(c.session().elapsed,60000);
        c.advanceFocus(2000);QCOMPARE(completed.size(),1);
        c.startFocus("Rest",1,"break");for(int i=0;i<30;++i)c.advanceFocus(2000);QCOMPARE(completed.size(),2);QCOMPARE(completed.last().at(0).toBool(),true);
        c.startFocus("Manual finish",1,"countdown");c.advanceFocus(1000);c.finishFocus();QCOMPARE(completed.size(),2);
        c.startFocus("Cancelled",1,"pomodoro");c.finishFocus(true);QCOMPARE(completed.size(),2);
        c.startFocus("Paused",1,"break");c.toggleFocus();c.advanceFocus(2000);QCOMPARE(completed.size(),2);QCOMPARE(c.session().status,QString("paused"));c.finishFocus(true);
        c.startFocus("Open",1,"open_ended");for(int i=0;i<35;++i)c.advanceFocus(2000);QCOMPARE(completed.size(),2);QCOMPARE(c.session().status,QString("working"));c.shutdown();
    }
    void alertSettingsAndWindowActivation(){
        QTemporaryDir dir(QDir::currentPath()+"/alert-test-XXXXXX");QVERIFY(dir.isValid());
        {
            Controller c(dir.path(),true);MainWindow w(c,true);w.show();QTRY_VERIFY_WITH_TIMEOUT(c.ready(),5000);w.showPage(4);
            auto sounds=w.findChild<QCheckBox*>("timerSoundsToggle"),desktop=w.findChild<QCheckBox*>("desktopNotificationsToggle");QVERIFY(sounds&&desktop);QVERIFY(sounds->isChecked());QVERIFY(desktop->isChecked());
            QCOMPARE(sounds->text(),QString("Enable Timer Sounds"));QCOMPARE(desktop->text(),QString("Enable Desktop Notifications"));sounds->setChecked(false);QVERIFY(desktop->isChecked());desktop->setChecked(false);
            auto alerts=w.findChild<TimerAlerts*>();QVERIFY(alerts);w.hide();emit alerts->activated();QVERIFY(w.isVisible());QCOMPARE(w.findChild<QStackedWidget*>()->currentIndex(),1);
            auto mode=w.findChild<QComboBox*>("sessionMode");auto minutes=w.findChild<QSpinBox*>("sessionMinutes");QVERIFY(mode&&minutes);mode->setCurrentIndex(3);QCOMPARE(minutes->value(),5);
            for(auto b:w.findChildren<QPushButton*>())if(b->accessibleName()=="Begin session")b->click();QCOMPARE(c.session().mode,QString("break"));QCOMPARE(c.session().planned,300000);c.finishFocus(true);c.shutdown();
        }
        Controller c(dir.path(),true);MainWindow w(c,true);QTRY_VERIFY_WITH_TIMEOUT(c.ready(),5000);QVERIFY(!w.findChild<QCheckBox*>("timerSoundsToggle")->isChecked());QVERIFY(!w.findChild<QCheckBox*>("desktopNotificationsToggle")->isChecked());c.shutdown();
    }
    void bundledChimeLoads(){
        QSoundEffect sound;sound.setSource(QUrl("qrc:/audio/timer-complete.wav"));
        QTRY_VERIFY_WITH_TIMEOUT(sound.status()==QSoundEffect::Ready||sound.status()==QSoundEffect::Error,5000);
        QCOMPARE(sound.status(),QSoundEffect::Ready); // Decode/load only; do not play audio in tests.
    }
    void themeChangesEveryPageAndPersists(){
        QTemporaryDir dir(QDir::currentPath()+"/ui-test-XXXXXX");QVERIFY(dir.isValid());
        auto darkPixel=[](QColor c){return c.lightnessF()<0.3;};auto lightPixel=[](QColor c){return c.lightnessF()>0.8;};
        {
            Controller c(dir.path(),true);MainWindow w(c,true);w.show();QTRY_VERIFY_WITH_TIMEOUT(c.ready(),5000);w.showPage(4);
            auto selector=w.findChild<QComboBox*>("themeSelector");QVERIFY(selector);QCOMPARE(selector->currentData().toString(),QString("light"));
            c.startFocus("Keep the active focus session",25,"countdown");auto focusId=c.session().id;QVERIFY(!focusId.isEmpty());
            selector->setCurrentIndex(selector->findData("dark"));QCOMPARE(c.settings().value("appearance/theme").toString(),QString("dark"));QCOMPARE(AppTheme::instance().mode(),QString("dark"));
            auto sidebar=w.findChild<QFrame*>("sidebar");QVERIFY(sidebar);QVERIFY(darkPixel(sidebar->grab().toImage().pixelColor(2,2)));
            for(int page=0;page<5;++page){w.showPage(page);QCoreApplication::processEvents();QVERIFY2(darkPixel(w.centralWidget()->grab().toImage().pixelColor(230,2)),qPrintable(QString("Page %1 retained a light background").arg(page)));}
            w.showPage(3);auto week=w.findChild<WeekView*>();QVERIFY(week);auto canvas=week->findChild<QScrollArea*>()->widget();QVERIFY(darkPixel(canvas->grab().toImage().pixelColor(4,150)));
            QDialog dialog(&w);auto dl=new QVBoxLayout(&dialog);auto input=new QLineEdit("Keep my draft");dl->addWidget(input);dialog.resize(300,150);dialog.show();QCoreApplication::processEvents();QVERIFY(darkPixel(dialog.grab().toImage().pixelColor(2,2)));
            selector->setCurrentIndex(selector->findData("light"));QCoreApplication::processEvents();QVERIFY(lightPixel(sidebar->grab().toImage().pixelColor(2,2)));QVERIFY(lightPixel(canvas->grab().toImage().pixelColor(4,150)));QVERIFY(lightPixel(dialog.grab().toImage().pixelColor(2,2)));QCOMPARE(input->text(),QString("Keep my draft"));
            for(int page=0;page<5;++page){w.showPage(page);QCoreApplication::processEvents();QVERIFY2(lightPixel(w.centralWidget()->grab().toImage().pixelColor(230,2)),qPrintable(QString("Page %1 retained a dark background").arg(page)));}
            QCOMPARE(c.session().id,focusId);QCOMPARE(c.session().status,QString("working"));c.finishFocus();selector->setCurrentIndex(selector->findData("dark"));c.shutdown();
        }
        {
            Controller c(dir.path(),true);MainWindow w(c,true);w.show();QTRY_VERIFY_WITH_TIMEOUT(c.ready(),5000);auto selector=w.findChild<QComboBox*>("themeSelector");QVERIFY(selector);QCOMPARE(selector->currentData().toString(),QString("dark"));QVERIFY(darkPixel(w.findChild<QFrame*>("sidebar")->grab().toImage().pixelColor(2,2)));
            selector->setCurrentIndex(selector->findData("light"));c.shutdown();
        }
    }
    void calendarStartsDisconnected(){
        QTemporaryDir dir(QDir::currentPath()+"/ui-test-XXXXXX");QVERIFY(dir.isValid());
        Controller c(dir.path(),true);MainWindow w(c,true);w.show();w.showPage(3);QTRY_VERIFY_WITH_TIMEOUT(c.ready(),5000);
        QPushButton *connectButton=nullptr,*eventButton=nullptr,*importButton=nullptr;
        for(auto b:w.findChildren<QPushButton*>()){if(b->text()=="Connect Google")connectButton=b;if(b->text()=="+ New event")eventButton=b;if(b->text()=="Import Desktop OAuth JSON")importButton=b;}
        QVERIFY(connectButton&&eventButton&&importButton);QVERIFY(connectButton->isEnabled());QVERIFY(!eventButton->isEnabled());QVERIFY(importButton->isEnabled());QVERIFY(w.findChild<WeekView*>()->isVisible());
        auto view=w.findChild<WeekView*>();auto original=view->firstDate();for(auto b:w.findChildren<QPushButton*>())if(b->accessibleName()=="Next week")QTest::mouseClick(b,Qt::LeftButton);QCOMPARE(view->firstDate(),original.addDays(7));c.shutdown();
    }
    void sessionControlsPersistAndRecover() {
        QTemporaryDir dir(QDir::currentPath()+"/ui-test-XXXXXX");QVERIFY(dir.isValid());
        {
            Controller c(dir.path(),true);MainWindow w(c,true);w.show();
            QTRY_VERIFY_WITH_TIMEOUT(c.ready(),5000);QVERIFY(!c.tracking());w.showPage(1);
            auto findButton=[&](QString name){for(auto b:w.findChildren<QPushButton*>())if(b->accessibleName()==name)return b;return static_cast<QPushButton*>(nullptr);};
            auto start=findButton("Begin session"),pause=findButton("Pause or resume session"),finish=findButton("Finish session");
            QVERIFY(start&&pause&&finish);QVERIFY(start->isEnabled());QVERIFY(!pause->isEnabled());
            auto task=w.findChild<QLineEdit*>("sessionTask");QVERIFY(task);task->setText("UI smoke session");
            QTest::mouseClick(start,Qt::LeftButton);QVERIFY(!start->isEnabled());QVERIFY(pause->isEnabled());
            QTRY_VERIFY_WITH_TIMEOUT(c.session().elapsed>=1000,4000);
            QTest::mouseClick(pause,Qt::LeftButton);QCOMPARE(c.session().status,QString("paused"));
            auto saved=c.session().elapsed;QTest::qWait(350);QCOMPARE(c.session().elapsed,saved);
            QTest::mouseClick(pause,Qt::LeftButton);QCOMPARE(c.session().status,QString("working"));
            QTest::mouseClick(finish,Qt::LeftButton);QCOMPARE(c.session().status,QString("completed"));QVERIFY(start->isEnabled());
            c.shutdown();
        }
        Controller recovered(dir.path(),true);QSignalSpy spy(&recovered,&Controller::snapshot);
        QTRY_VERIFY_WITH_TIMEOUT(recovered.ready(),5000);recovered.refresh();QTRY_VERIFY_WITH_TIMEOUT(!spy.isEmpty(),5000);
        auto s=qvariant_cast<focusdesk::Snapshot>(spy.last().at(0));QCOMPARE(s.sessions.size(),1);QCOMPARE(s.sessions[0].status,QString("completed"));QVERIFY(s.focused>=1000);
        recovered.shutdown();
    }
};
QTEST_MAIN(UiTests)
#include "ui_tests.moc"
