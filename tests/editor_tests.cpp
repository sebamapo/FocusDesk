#include "fake_google.h"
#include "calendar_widget.h"
#include "google_setup.h"
#include <QWizard>
#include "calendar_destination.h"
#include "theme.h"
#include <QCheckBox>
#include <QComboBox>
#include <QDateTimeEdit>
#include <QDialog>
#include <QEventLoop>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QSpinBox>
#include <QTextEdit>
#include <QFontDatabase>

struct EditorFixture {
    QTemporaryDir directory{QDir::currentPath()+"/editor-test-XXXXXX"};
    QSettings settings{directory.path()+"/prefs.ini",QSettings::IniFormat};
    MemoryVault vault;FakeNetwork network;std::unique_ptr<GoogleCalendar> service;GoogleCalendar* api=nullptr;
    explicit EditorFixture(bool writable){
        authorize(vault);vault.data["scope"]=scopes()+" "+google::tasksScope()+(writable?" "+google::ownedEventsScope():QString());
        network.add(200,{{"access_token","access-synthetic"},{"expires_in",3600}});
        network.add(200,{{"items",QJsonArray{primaryCalendar(),QJsonObject{{"id","work-calendar"},{"summary","Work"},{"accessRole","owner"}},QJsonObject{{"id","holidays"},{"summary","Holidays"},{"accessRole","reader"}}}}});
        network.add(200,{{"items",QJsonArray{}}});network.add(200,{{"items",QJsonArray{QJsonObject{{"id","list-a"},{"title","My tasks"}}}}});
        network.add(200,{{"items",QJsonArray{QJsonObject{{"id","task-a"},{"title","Plan report"},{"status","needsAction"},{"due","2026-10-28T00:00:00.000Z"}}}}});
        service=std::make_unique<GoogleCalendar>(settings,directory.path(),vault,&network);api=service.get();
        QEventLoop loop;QObject::connect(api,&GoogleCalendar::changed,&loop,[&]{if(!api->busy())loop.quit();});QTimer::singleShot(3000,&loop,&QEventLoop::quit);api->refresh();if(api->busy())loop.exec();network.echoEventCreates=true;
    }
};
static QPushButton* namedButton(QWidget& w,QString name){for(auto b:w.findChildren<QPushButton*>())if(b->objectName()==name||b->text()==name)return b;return nullptr;}
class EditorTests final:public QObject {
    Q_OBJECT
private slots:
    void guidedSetupReusesAnExistingConnectionWithoutReplacingCredentials(){
        EditorFixture fixture(true);auto before=fixture.vault.data;bool inspected=false;QTimer::singleShot(0,[&]{auto wizard=qobject_cast<QWizard*>(QApplication::activeModalWidget());if(!wizard)return;QTimer::singleShot(3000,wizard,&QDialog::reject);inspected=true;QVERIFY(wizard->button(QWizard::NextButton)->isEnabled());wizard->next();QCOMPARE(wizard->currentId(),1);for(auto check:wizard->findChildren<QCheckBox*>())if(check->text().startsWith("Save sessions"))check->setChecked(false);wizard->next();QCOMPARE(wizard->currentId(),2);QVERIFY(wizard->button(QWizard::FinishButton)->isEnabled());wizard->reject();});showGoogleSetup(*fixture.api,nullptr);QVERIFY(inspected);QVERIFY(fixture.api->connected());QCOMPARE(fixture.vault.data,before);
    }

    void initTestCase(){
#ifdef Q_OS_WIN
        QFontDatabase::addApplicationFont("C:/Windows/Fonts/segoeui.ttf");QApplication::setFont(QFont("Segoe UI",10));
#endif
    }
    void readOnlyCalendarsStayVisibleWithAnAction(){
        EditorFixture fixture(false);QVERIFY(!fixture.api->busy());CalendarWidget widget(fixture.settings,fixture.directory.path(),true,nullptr,std::move(fixture.service));widget.resize(1100,760);widget.show();
        auto button=namedButton(widget,"+ New event");QVERIFY(button);QVERIFY(button->isEnabled());bool visible=false,allow=false,draft=false,viewOnly=false;
        QTimer::singleShot(0,&widget,[&]{auto d=widget.findChild<QDialog*>("eventEditor");if(!d)return;QTimer::singleShot(1000,d,&QDialog::reject);
            auto picker=d->findChild<CalendarDestination*>();auto combo=d->findChild<QComboBox*>("destinationCalendar");auto title=d->findChild<QLineEdit*>("eventTitle");auto save=d->findChild<QPushButton*>("saveEvent");
            if(picker&&combo&&title&&save){visible=combo->count()==3&&combo->isEnabled()&&combo->findText("Personal")>=0;title->setText("Keep this draft");combo->setCurrentIndex(combo->findData("work-calendar"));allow=d->findChild<QPushButton*>("allowCalendarSaving")->isVisible()&&!save->isEnabled()&&picker->calendarId()=="work-calendar";draft=title->text()=="Keep this draft";
                if(!qEnvironmentVariableIsEmpty("FOCUSDESK_CAPTURE_DIALOG"))d->grab().save(qEnvironmentVariable("FOCUSDESK_CAPTURE_DIALOG"));
                combo->setCurrentIndex(combo->findData("holidays"));viewOnly=!save->isEnabled()&&d->findChild<QLabel*>("calendarAccessMessage")->text().contains("view-only");}
            d->reject();});QTest::mouseClick(button,Qt::LeftButton);QVERIFY(visible);QVERIFY(allow);QVERIFY(draft);QVERIFY(viewOnly);QCOMPARE(fixture.network.unexpected,0);
    }
    void openEditorSwitchesThemeWithoutLosingDraft(){
        EditorFixture fixture(true);CalendarWidget widget(fixture.settings,fixture.directory.path(),true,nullptr,std::move(fixture.service));widget.resize(1100,760);widget.show();bool dark=false,light=false,kept=false;
        QTimer::singleShot(0,&widget,[&]{auto d=widget.findChild<QDialog*>("eventEditor");if(!d)return;QTimer::singleShot(2000,d,&QDialog::reject);auto title=d->findChild<QLineEdit*>("eventTitle");auto calendars=d->findChild<QComboBox*>("destinationCalendar");if(title&&calendars){title->setText("Keep this event");calendars->setCurrentIndex(calendars->findData("work-calendar"));AppTheme::instance().apply("dark");QCoreApplication::processEvents();dark=d->grab().toImage().pixelColor(2,2).lightnessF()<0.3;AppTheme::instance().apply("light");QCoreApplication::processEvents();light=d->grab().toImage().pixelColor(2,2).lightnessF()>0.8;kept=title->text()=="Keep this event"&&calendars->currentData().toString()=="work-calendar";}d->reject();});
        QTest::mouseClick(namedButton(widget,"+ New event"),Qt::LeftButton);QVERIFY(dark);QVERIFY(light);QVERIFY(kept);QCOMPARE(fixture.network.unexpected,0);
    }
    void eventUsesTheCalendarChosenByTheUser(){
        EditorFixture fixture(true);CalendarWidget widget(fixture.settings,fixture.directory.path(),true,nullptr,std::move(fixture.service));widget.resize(1100,760);widget.show();bool ready=false;
        QTimer::singleShot(0,&widget,[&]{auto d=widget.findChild<QDialog*>("eventEditor");if(!d)return;QTimer::singleShot(2000,d,&QDialog::reject);auto combo=d->findChild<QComboBox*>("destinationCalendar");auto title=d->findChild<QLineEdit*>("eventTitle");auto save=d->findChild<QPushButton*>("saveEvent");if(combo&&title&&save){combo->setCurrentIndex(combo->findData("work-calendar"));title->setText("Write the report");ready=save->isEnabled();if(ready)QTest::mouseClick(save,Qt::LeftButton);}else d->reject();});
        QTest::mouseClick(namedButton(widget,"+ New event"),Qt::LeftButton);QVERIFY(ready);QTRY_VERIFY_WITH_TIMEOUT(!fixture.api->busy(),3000);
        auto call=fixture.network.calls.last();QVERIFY(call.url.path().contains("/work-calendar/events"));QCOMPARE(QJsonDocument::fromJson(call.body).object().value("summary").toString(),QString("Write the report"));QCOMPARE(fixture.api->preferredCalendar(),QString("work-calendar"));QVERIFY(fixture.api->selected().contains("work-calendar"));QCOMPARE(widget.findChild<WeekView*>()->events().size(),1);QCOMPARE(fixture.network.unexpected,0);
    }
    void taskSchedulingOpensEvenWithoutEventWritePermission(){
        EditorFixture fixture(false);CalendarWidget widget(fixture.settings,fixture.directory.path(),true,nullptr,std::move(fixture.service));widget.resize(1100,760);widget.show();auto list=widget.findChild<QListWidget*>("googleTasksList");QVERIFY(list);QCOMPARE(list->count(),1);list->setCurrentRow(0);auto button=widget.findChild<QPushButton*>("scheduleSelectedTask");QVERIFY(button->isEnabled());bool opened=false;
        QTimer::singleShot(0,&widget,[&]{auto d=widget.findChild<QDialog*>("eventEditor");if(!d)return;QTimer::singleShot(1000,d,&QDialog::reject);auto title=d->findChild<QLineEdit*>("eventTitle");auto allow=d->findChild<QPushButton*>("allowCalendarSaving");opened=title&&title->text()=="Plan report"&&allow&&allow->isVisible();d->reject();});QTest::mouseClick(button,Qt::LeftButton);QVERIFY(opened);QCOMPARE(fixture.network.unexpected,0);
    }
    void newTaskCanBeSavedAndScheduledInOneFlow_data(){QTest::addColumn<bool>("retryCalendar");QTest::newRow("saved immediately")<<false;QTest::newRow("booking retry does not duplicate task")<<true;}
    void newTaskCanBeSavedAndScheduledInOneFlow(){
        QFETCH(bool,retryCalendar);
        EditorFixture fixture(true);CalendarWidget widget(fixture.settings,fixture.directory.path(),true,nullptr,std::move(fixture.service));widget.resize(1100,760);widget.show();
        fixture.network.add(200,{{"id","created-task"},{"title","Prepare budget"},{"status","needsAction"},{"due","2026-10-28T00:00:00.000Z"}});if(retryCalendar)fixture.network.add(503);bool controls=false;
        QTimer::singleShot(0,&widget,[&]{auto d=widget.findChild<QDialog*>("taskEditor");if(!d)return;QTimer::singleShot(3000,d,&QDialog::reject);auto title=d->findChild<QLineEdit*>("taskTitleInput");auto book=d->findChild<QCheckBox*>("bookTaskTime");auto save=d->findChild<QPushButton*>("saveTask");auto combo=d->findChild<QComboBox*>("destinationCalendar");auto minutes=d->findChild<QSpinBox*>("taskBookingDuration");
            if(title&&book&&save&&combo&&minutes){title->setText("Prepare budget");book->setChecked(true);combo->setCurrentIndex(combo->findData("work-calendar"));minutes->setValue(45);controls=combo->isVisible()&&save->isEnabled();if(controls)QTest::mouseClick(save,Qt::LeftButton);else d->reject();}else d->reject();});
        QTest::mouseClick(widget.findChild<QPushButton*>("newGoogleTask"),Qt::LeftButton);QVERIFY(controls);QTRY_VERIFY_WITH_TIMEOUT(!fixture.api->busy(),3000);
        QVector<FakeNetwork::Call> tasks,events;for(const auto& call:fixture.network.calls)if(call.method=="POST"){if(call.url.host()=="tasks.googleapis.com")tasks.append(call);if(call.url.path().endsWith("/events"))events.append(call);}
        QCOMPARE(tasks.size(),1);QCOMPARE(events.size(),1);QVERIFY(events[0].url.path().contains("/work-calendar/events"));auto event=QJsonDocument::fromJson(events[0].body).object();auto priv=event.value("extendedProperties").toObject().value("private").toObject();QCOMPARE(priv.value("focusdeskTaskId").toString(),QString("created-task"));QCOMPARE(priv.value("focusdeskTaskListId").toString(),QString("list-a"));
        if(retryCalendar){QCOMPARE(fixture.api->pendingCount(),1);fixture.api->retryPending();QTRY_COMPARE_WITH_TIMEOUT(fixture.api->pendingCount(),0,3000);int taskWrites=0,eventWrites=0;QString lastId;for(const auto& call:fixture.network.calls)if(call.method=="POST"){if(call.url.host()=="tasks.googleapis.com")++taskWrites;if(call.url.path().endsWith("/events")){++eventWrites;lastId=QJsonDocument::fromJson(call.body).object().value("id").toString();}}QCOMPARE(taskWrites,1);QCOMPARE(eventWrites,2);QCOMPARE(lastId,event.value("id").toString());}
        auto start=QDateTime::fromString(event.value("start").toObject().value("dateTime").toString(),Qt::ISODate),end=QDateTime::fromString(event.value("end").toObject().value("dateTime").toString(),Qt::ISODate);QCOMPARE(start.secsTo(end),45*60);QCOMPARE(fixture.network.unexpected,0);
    }
};
QTEST_MAIN(EditorTests)
#include "editor_tests.moc"
