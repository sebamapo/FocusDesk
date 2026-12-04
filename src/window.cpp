#include "window.h"
#include "maintenance_widget.h"
#include <QProcess>
#include <QTabWidget>
#include <QGridLayout>
#include "calendar_widget.h"
#include "theme.h"
#include "alerts.h"
#include "category_manager.h"
#include "activity_widget.h"
#include "context_widgets.h"
#include <QScrollArea>
#include <QApplication>
#include <QCheckBox>
#include <QCloseEvent>
#include <QComboBox>
#include <QDateTime>
#include <QDialog>
#include <QDesktopServices>
#include <QFileDialog>
#include <QFrame>
#include <QHeaderView>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMessageBox>
#include <QPainter>
#include <QProgressBar>
#include <QPushButton>
#include <QShortcut>
#include <QSpinBox>
#include <QStackedWidget>
#include <QTableWidget>
#include <QVBoxLayout>
#ifdef Q_OS_WIN
#include <windows.h>
#endif

using namespace focusdesk;
namespace {
class ToggleSwitch final : public QCheckBox {
public:
    explicit ToggleSwitch(QString label):QCheckBox(std::move(label)){setCursor(Qt::PointingHandCursor);setMinimumHeight(34);}
    QSize sizeHint()const override{return {fontMetrics().horizontalAdvance(text())+64,34};}
protected:
    bool hitButton(const QPoint& point)const override{return rect().contains(point);}
    void paintEvent(QPaintEvent*)override{
        QPainter painter(this);painter.setRenderHint(QPainter::Antialiasing);const auto& colors=AppTheme::instance().colors();
        painter.setPen(Qt::NoPen);painter.setBrush(isChecked()?colors.accent:colors.border);painter.drawRoundedRect(QRectF(2,8,36,20),10,10);
        painter.setBrush(isChecked()?colors.onAccent:colors.surface);painter.drawEllipse(QRectF(isChecked()?22:5,11,14,14));
        painter.setPen(isEnabled()?colors.text:colors.disabledText);painter.drawText(QRect(50,0,width()-50,height()),Qt::AlignVCenter|Qt::AlignLeft,text());
        if(hasFocus()){painter.setPen(QPen(colors.accent,1,Qt::DashLine));painter.setBrush(Qt::NoBrush);painter.drawRoundedRect(rect().adjusted(0,0,-1,-1),5,5);}
    }
};
QLabel* text(QString value,QString object={}) { auto l=new QLabel(value); l->setObjectName(object); l->setWordWrap(true); return l; }
QPushButton* button(QString label,QString object={}) {auto b=new QPushButton(label);b->setObjectName(object);b->setCursor(Qt::PointingHandCursor);b->setMinimumHeight(38);return b;}
QVBoxLayout* pageLayout(QWidget* page,QString title,QString subtitle) {
    auto layout=new QVBoxLayout(page); layout->setContentsMargins(36,28,36,28); layout->setSpacing(18);
    layout->addWidget(text(title,"pageTitle")); layout->addWidget(text(subtitle,"muted")); return layout;
}
QFrame* card() {auto f=new QFrame;f->setObjectName("card");return f;}
QTableWidget* table(QStringList headers) {
    auto t=new QTableWidget(0,headers.size());t->setHorizontalHeaderLabels(headers);
    t->verticalHeader()->hide();t->setShowGrid(false);t->setAlternatingRowColors(true);
    t->setEditTriggers(QAbstractItemView::NoEditTriggers);t->setSelectionBehavior(QAbstractItemView::SelectRows);
    t->setSelectionMode(QAbstractItemView::SingleSelection); t->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    t->verticalHeader()->setDefaultSectionSize(38);return t;
}
void cell(QTableWidget* t,int row,int col,QString value) {t->setItem(row,col,new QTableWidgetItem(value));}
}
QIcon MainWindow::appIcon() {
    QIcon embedded(":/icons/focusdesk.ico");if(!embedded.isNull())return embedded;
    QPixmap p(64,64); p.fill(Qt::transparent); QPainter painter(&p);painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(Qt::NoPen); painter.setBrush(QColor("#12614c"));painter.drawRoundedRect(0,0,64,64,17,17);
    painter.setPen(QPen(QColor("#d8f4b3"),5,Qt::SolidLine,Qt::RoundCap));painter.drawArc(15,15,34,34,40*16,290*16);
    painter.drawLine(32,32,32,22);painter.drawLine(32,32,41,36); return QIcon(p);
}
MainWindow::MainWindow(Controller& controller,bool preview) : c_(controller),preview_(preview) {
    setWindowTitle("FocusDesk");setWindowIcon(appIcon());resize(1440,900);setMinimumSize(1120,720);
    auto preferred=c_.settings().value("appearance/theme","light").toString();
    if(preview_&&!qApp->property("previewTheme").toString().isEmpty())preferred=qApp->property("previewTheme").toString();
    AppTheme::instance().apply(preferred);
    alerts_=new TimerAlerts(c_.settings(),tray_,appIcon(),c_.dataDirectory(),preview_,this);
    connect(alerts_,&TimerAlerts::activated,this,[this]{
        showPage(1);showNormal();raise();activateWindow();
#ifdef Q_OS_WIN
        ::ShowWindow(reinterpret_cast<HWND>(winId()),SW_RESTORE);
        ::SetForegroundWindow(reinterpret_cast<HWND>(winId()));
#endif
    });
    new CaptureDialogs(c_,this);
    auto shell=new QWidget; shell->setObjectName("shell");setCentralWidget(shell);auto root=new QHBoxLayout(shell);root->setContentsMargins(0,0,0,0);root->setSpacing(0);
    auto sidebar=new QFrame;sidebar->setObjectName("sidebar");sidebar->setFixedWidth(220);
    auto sl=new QVBoxLayout(sidebar);sl->setContentsMargins(20,30,20,24);sl->setSpacing(12);
    auto logo=new QLabel;logo->setPixmap(appIcon().pixmap(36,36));sl->addWidget(logo);
    sl->addWidget(text("FocusDesk","brand"));sl->addWidget(text("Make room for good work.","muted"));sl->addSpacing(28);
    nav_=new QListWidget;nav_->setObjectName("navigation");nav_->addItems({"Today","Focus session","Activity","Calendar","Settings"});sl->addWidget(nav_,1);
    sl->addWidget(text("ON YOUR COMPUTER","eyebrow"));sl->addWidget(text("Your activity stays local.\nYou control the recording.","muted"));sl->addSpacing(8);
    status_=text("Starting local storage...","muted");sl->addWidget(status_);trackingButton_=button("Resume tracking");sl->addWidget(trackingButton_);
    root->addWidget(sidebar);pages_=new QStackedWidget;root->addWidget(pages_,1);
    pages_->addWidget(makeToday());pages_->addWidget(makeFocus());pages_->addWidget(makeActivity());pages_->addWidget(makeCalendar());pages_->addWidget(makeSettings());
    connect(nav_,&QListWidget::currentRowChanged,pages_,&QStackedWidget::setCurrentIndex);nav_->setCurrentRow(0);
    connect(trackingButton_,&QPushButton::clicked,this,[this]{
        if(!c_.settings().value("trackingConsent",false).toBool()) consent(); else c_.setTracking(!c_.tracking());
    });
    tray_.setIcon(appIcon());tray_.setToolTip("FocusDesk");auto menu=new QMenu(this);
    menu->addAction("Start focus session",this,[this]{showPage(1);showNormal();activateWindow();});
    traySession_=menu->addAction("No active session");traySession_->setEnabled(false);
    trayTracking_=menu->addAction("Resume tracking",this,[this]{trackingButton_->click();});menu->addSeparator();
    menu->addAction("Today's summary",this,[this]{showPage(0);showNormal();activateWindow();});
    menu->addAction("Open dashboard",this,[this]{showNormal();activateWindow();});menu->addSeparator();
    menu->addAction("Quit FocusDesk",this,[this]{quitting_=true;qApp->quit();});tray_.setContextMenu(menu);
    connect(&tray_,&QSystemTrayIcon::activated,this,[this](auto reason){if(reason==QSystemTrayIcon::DoubleClick){showNormal();activateWindow();}});
    if(!preview_) tray_.show();
    connect(&c_,&Controller::snapshot,this,&MainWindow::updateSnapshot);
    connect(&c_,&Controller::productiveToday,this,[this](qint64 elapsed){focusValue_->setText(duration(elapsed));});
    connect(&c_,&Controller::changed,this,&MainWindow::updateTracking);
    connect(&c_,&Controller::focusChanged,this,&MainWindow::updateFocus);
    connect(&c_,&Controller::storageReady,this,[this]{updateTracking();updateFocus();if(!preview_&&!c_.settings().contains("trackingConsent"))consent();});
    connect(&c_,&Controller::error,this,[this](const QString& message){QMessageBox::critical(this,"FocusDesk could not save data",message+"\n\nTracking has paused. Check disk space and permissions, then restart.");});
    connect(&c_,&Controller::notice,alerts_,&TimerAlerts::showNotice);
    connect(&c_,&Controller::distractionBlocked,this,&MainWindow::showDistractionPopup);
    auto dismissPopup=[this]{
        if(distractionPopup_&&(c_.session().status!="working"||!c_.settings().value("strict/enabled",false).toBool()||!c_.settings().value("strict/showPopup",true).toBool()))distractionPopup_->close();
    };
    connect(&c_,&Controller::focusChanged,this,dismissPopup);
    connect(&c_,&Controller::protectionPreferencesChanged,this,dismissPopup);
    connect(&c_,&Controller::timerCompleted,alerts_,&TimerAlerts::timerCompleted);
    auto shortcut=[this](QString keys,int page){auto s=new QShortcut(QKeySequence(keys),this);connect(s,&QShortcut::activated,this,[this,page]{showPage(page);});};
    shortcut("Ctrl+1",0);shortcut("Ctrl+2",2);shortcut("Ctrl+N",1);shortcut("Ctrl+,",4);
    updateTracking();updateFocus();
}
void MainWindow::showPage(int index) {nav_->setCurrentRow(index);}
void MainWindow::showDistractionPopup(QString application,QString message,bool requested){
    if(!c_.settings().value("strict/showPopup",true).toBool()||!c_.settings().value("strict/enabled",false).toBool()||c_.session().status!="working")return;
    if(!distractionPopup_){
        auto dialog=new QDialog(this,Qt::Tool|Qt::WindowStaysOnTopHint);
        distractionPopup_=dialog;dialog->setObjectName("distractionPopup");dialog->setAttribute(Qt::WA_DeleteOnClose);
        dialog->setWindowIcon(appIcon());dialog->setWindowTitle("FocusDesk · Distraction blocked");dialog->setMinimumWidth(360);dialog->resize(460,240);
        auto layout=new QVBoxLayout(dialog);layout->setContentsMargins(24,24,24,24);layout->setSpacing(16);
        auto title=text("Distraction blocked","sectionTitle");title->setTextFormat(Qt::PlainText);layout->addWidget(title);
        auto app=text({},"blockedApplication");app->setTextFormat(Qt::PlainText);layout->addWidget(app);
        auto copy=text({},"distractionMessage");copy->setTextFormat(Qt::PlainText);layout->addWidget(copy);
        auto back=button("Back to focus","primary");layout->addWidget(back);connect(back,&QPushButton::clicked,dialog,&QDialog::close);
    }
    distractionPopup_->findChild<QLabel*>("blockedApplication")->setText(application+(requested?" · Window restriction requested":" · Windows could not restrict this window"));
    distractionPopup_->findChild<QLabel*>("distractionMessage")->setText(message.left(500));
    if(!distractionPopup_->isVisible()){distractionPopup_->show();distractionPopup_->raise();}
}
QWidget* MainWindow::makeToday() {
    auto p=new QWidget;auto layout=pageLayout(p,"A little clarity for your day",QDate::currentDate().toString("dddd, MMMM d")+"  /  Local time");
    auto hero=new QFrame;hero->setObjectName("hero");auto hl=new QHBoxLayout(hero);hl->setContentsMargins(24,23,24,23);
    auto copy=new QVBoxLayout;copy->addWidget(text("ONE THING AT A TIME","eyebrow"));copy->addWidget(text("Give your next task some space.","sectionTitle"));copy->addWidget(text("Choose a task, start a timer, and settle into your work.","muted"));hl->addLayout(copy,1);
    auto focus=button("Start a focus session","primary");hl->addWidget(focus);connect(focus,&QPushButton::clicked,this,[this]{showPage(1);});layout->addWidget(hero);
    auto metrics=new QGridLayout;metrics->setSpacing(12);int metricIndex=0;
    auto metric=[&](QString title,QLabel*& value,QString note){auto frame=card();auto l=new QVBoxLayout(frame);l->setContentsMargins(17,17,17,17);l->addWidget(text(title,"muted"));value=text("00:00:00","metric");l->addWidget(value);l->addWidget(text(note,"muted"));metrics->addWidget(frame,metricIndex/3,metricIndex%3);++metricIndex;};
    metric("Observed apps",activeValue_,"Foreground app time");metric("Estimated productive",focusValue_,"Categories, not timer time");metric("Session time",sessionValue_,"Timer work, excluding pauses");metric("Manual time",manualValue_,"Assigned away-time intervals");metric("Restricted-category time",distractingValue_,"Part of active time");metric("Unassigned time",idleValue_,"Idle time and pending blocks");layout->addLayout(metrics);
    layout->addWidget(text("Where your time went","sectionTitle"));
    apps_=table({"Application","Time today","Category"});apps_->setObjectName("trackedApps");layout->addWidget(apps_,1);
    layout->addWidget(text("Estimated productive time comes from your categories, including assigned manual time. Session time is a separate timer measurement; it never changes those categories.","muted"));
    auto why=text("Enable tracking or start a session to see how the current window is classified.","muted");why->setObjectName("liveClassification");layout->addWidget(why);connect(&c_,&Controller::classificationChanged,why,&QLabel::setText);
    auto footer=new QHBoxLayout;auto exclude=button("Exclude selected app");auto refresh=button("Refresh");footer->addWidget(exclude);footer->addStretch();footer->addWidget(refresh);layout->addLayout(footer);
    connect(refresh,&QPushButton::clicked,&c_,&Controller::refresh);
    connect(exclude,&QPushButton::clicked,this,[this]{int row=apps_->currentRow();if(row>=0)c_.exclude(apps_->item(row,0)->data(Qt::UserRole).toString());});
    return p;
}
QWidget* MainWindow::makeFocus() {
    auto p=new QWidget;auto layout=pageLayout(p,"Your next focus session","A clear intention. A little uninterrupted time.");
    auto frame=card();auto fl=new QVBoxLayout(frame);fl->setContentsMargins(32,25,32,25);fl->setSpacing(14);
    task_=new QLineEdit;task_->setObjectName("sessionTask");task_->setPlaceholderText("What would you like to work on?");task_->setMaxLength(160);task_->setAccessibleName("Session task");fl->addWidget(task_);
    auto options=new QHBoxLayout;mode_=new QComboBox;mode_->setObjectName("sessionMode");mode_->addItems({"Countdown","Pomodoro work interval","Open-ended","Break"});minutes_=new QSpinBox;minutes_->setObjectName("sessionMinutes");minutes_->setRange(1,240);minutes_->setValue(25);minutes_->setSuffix(" min");options->addWidget(mode_,1);options->addWidget(minutes_);fl->addLayout(options);
    sessionLabel_=text("Ready when you are","muted");sessionLabel_->setAlignment(Qt::AlignCenter);fl->addWidget(sessionLabel_);
    timer_=text("25:00","timer");timer_->setAlignment(Qt::AlignCenter);fl->addWidget(timer_);
    sessionStatus_=text("Set one intention, then begin.","muted");sessionStatus_->setAlignment(Qt::AlignCenter);fl->addWidget(sessionStatus_);
    progress_=new QProgressBar;progress_->setRange(0,1000);progress_->setValue(0);progress_->setTextVisible(false);fl->addWidget(progress_);
    auto actions=new QHBoxLayout;start_=button("Begin session","primary");start_->setAccessibleName("Begin session");pause_=button("Pause");pause_->setAccessibleName("Pause or resume session");finish_=button("Finish");finish_->setAccessibleName("Finish session");cancel_=button("Cancel","danger");actions->addWidget(start_);actions->addWidget(pause_);actions->addWidget(finish_);actions->addWidget(cancel_);fl->addLayout(actions);layout->addWidget(frame);
    layout->addWidget(text("Choose Break for a timed rest (5 minutes by default). Start each work interval or break manually. Breaks do not count as session work. Idle, lock, or sleep can pause work sessions.","muted"));
    layout->addWidget(text("Session history today","sectionTitle"));history_=table({"Task / break","Started","Elapsed time","Status"});layout->addWidget(history_,1);
    connect(start_,&QPushButton::clicked,this,[this]{c_.startFocus(task_->text(),minutes_->value(),mode_->currentIndex()==3?"break":mode_->currentIndex()==2?"open_ended":mode_->currentIndex()==1?"pomodoro":"countdown");});
    connect(mode_,&QComboBox::currentIndexChanged,this,[this](int index){
        if(!c_.session().id.isEmpty()&&(c_.session().status=="working"||c_.session().status=="paused"))return;
        minutes_->setEnabled(index!=2);minutes_->setValue(index==3?5:25);
        task_->setPlaceholderText(index==3?"Optional break label":"What would you like to work on?");
        timer_->setText(duration(index==2?0:minutes_->value()*60000LL));
    });
    connect(pause_,&QPushButton::clicked,&c_,&Controller::toggleFocus);connect(finish_,&QPushButton::clicked,this,[this]{c_.finishFocus();});connect(cancel_,&QPushButton::clicked,this,[this]{c_.finishFocus(true);});
    connect(minutes_,&QSpinBox::valueChanged,this,[this]{if(!c_.session().id.isEmpty()&&(c_.session().status=="working"||c_.session().status=="paused"))return;timer_->setText(duration(mode_->currentIndex()==2?0:minutes_->value()*60000LL));});
    return p;
}
QWidget* MainWindow::makeActivity() {return new ActivityWidget(c_);}
QWidget* MainWindow::makeCalendar() {
    auto widget=new CalendarWidget(c_.settings(),c_.dataDirectory(),preview_);
    connect(&c_,&Controller::deepSyncRequested,widget,[this,widget](const QVector<Session>& sessions){for(const auto& session:sessions)if(!widget->service().scheduleDeepSession(session).isEmpty())c_.acknowledgeDeep(session.id);});
    connect(&widget->service(),&GoogleCalendar::changed,&c_,&Controller::retryDeepSync);
    connect(widget,&CalendarWidget::focusRequested,this,[this](QString title){c_.startFocus(title,25,"countdown");showPage(1);});return widget;
}
QWidget* MainWindow::makeSettings() {
    auto wrapper=new QWidget;auto outer=new QVBoxLayout(wrapper);outer->setContentsMargins(0,0,0,0);auto tabs=new QTabWidget;tabs->setObjectName("settingsTabs");outer->addWidget(tabs);
    auto section=[tabs](QString title){auto scroll=new QScrollArea;scroll->setWidgetResizable(true);scroll->setFrameShape(QFrame::NoFrame);auto p=new QWidget;p->setObjectName("shell");scroll->setWidget(p);tabs->addTab(scroll,title);return pageLayout(p,title,"");};
    auto general=section("General");auto focusSettings=section("Focus and rules");auto categorySettings=section("Categories");auto privacy=section("Data and updates");auto layout=general;
    auto appearance=card();auto appearanceLayout=new QVBoxLayout(appearance);appearanceLayout->setContentsMargins(25,20,25,20);
    appearanceLayout->addWidget(text("Appearance","sectionTitle"));auto themeRow=new QHBoxLayout;themeRow->addWidget(text("Theme"));
    auto themes=new QComboBox;themes->setObjectName("themeSelector");themes->setAccessibleName("App color theme");themes->addItem("Light","light");themes->addItem("Dark","dark");themes->setCurrentIndex(themes->findData(AppTheme::instance().mode()));
    themeRow->addWidget(themes,1);appearanceLayout->addLayout(themeRow);appearanceLayout->addWidget(text("Changes every page, the calendar and app dialogs immediately. Your choice is saved.","muted"));layout->addWidget(appearance);
    connect(themes,&QComboBox::currentIndexChanged,this,[this,themes](int index){auto mode=themes->itemData(index).toString();c_.settings().setValue("appearance/theme",mode);c_.settings().sync();AppTheme::instance().apply(mode);});
    focusSettings->addWidget(new ContextSettings(c_));focusSettings->addStretch();
    categorySettings->addWidget(new CategoryManager(c_));categorySettings->addStretch();
    auto notifications=card();auto nl=new QVBoxLayout(notifications);nl->setContentsMargins(25,20,25,20);nl->setSpacing(10);
    nl->addWidget(text("Notifications & audio","sectionTitle"));
    auto sounds=new ToggleSwitch("Enable Timer Sounds");sounds->setObjectName("timerSoundsToggle");sounds->setChecked(alerts_->soundsEnabled());nl->addWidget(sounds);
    auto desktop=new ToggleSwitch("Enable Desktop Notifications");desktop->setObjectName("desktopNotificationsToggle");desktop->setChecked(alerts_->desktopEnabled());nl->addWidget(desktop);
    connect(sounds,&QCheckBox::toggled,alerts_,&TimerAlerts::setSoundsEnabled);connect(desktop,&QCheckBox::toggled,alerts_,&TimerAlerts::setDesktopEnabled);
    auto alertStatus=text("A brief chime plays when work or a break reaches zero. Windows volume, mute and Do Not Disturb settings apply.","muted");nl->addWidget(alertStatus);
    connect(alerts_,&TimerAlerts::deliveryUnavailable,alertStatus,&QLabel::setText);
    auto testAlerts=button("Test timer alerts");testAlerts->setObjectName("testTimerAlerts");nl->addWidget(testAlerts);
    connect(testAlerts,&QPushButton::clicked,this,[this,alertStatus]{alertStatus->setText("Testing with your current sound and notification settings.");alerts_->timerCompleted(false);});layout->addWidget(notifications);
    general->addStretch();layout=privacy;
    auto frame=card();auto l=new QVBoxLayout(frame);l->setContentsMargins(25,23,25,23);l->setSpacing(12);
    l->addWidget(text("Tracking & privacy","sectionTitle"));
    auto consentBox=new QCheckBox("Allow local foreground-application tracking");consentBox->setChecked(c_.settings().value("trackingConsent",false).toBool());l->addWidget(consentBox);
    connect(consentBox,&QCheckBox::toggled,&c_,&Controller::setConsent);
    connect(&c_,&Controller::changed,this,[this,consentBox]{consentBox->blockSignals(true);consentBox->setChecked(c_.settings().value("trackingConsent",false).toBool());consentBox->blockSignals(false);});


    l->addWidget(text("With enabled rules, titles are evaluated in memory and never stored. Keystrokes, mouse coordinates, screenshots and page content are not recorded. Manual entries and interventions are identified by their source.","muted"));
    auto reset=button("Clear future app exclusions");l->addWidget(reset);connect(reset,&QPushButton::clicked,this,[this]{c_.settings().remove("excludedApps");QMessageBox::information(this,"Exclusions cleared","All apps are eligible for future tracking again.");});
    layout->addWidget(frame);
    auto data=card();auto dl=new QVBoxLayout(data);dl->setContentsMargins(25,23,25,23);dl->addWidget(text("Local data","sectionTitle"));
    auto path=text(c_.dataDirectory(),"muted");path->setTextInteractionFlags(Qt::TextSelectableByMouse);dl->addWidget(path);
    dl->addWidget(text("Stored locally in SQLite and INI files, without database encryption. Activity history is retained until you delete it; daily backups have separate retention. Deletion stops tracking and removes activity, app assignments and sessions. Category definitions are kept.","muted"));
    auto actions=new QHBoxLayout;auto open=button("Open data folder");auto erase=button("Delete local history","danger");actions->addWidget(open);actions->addWidget(erase);actions->addStretch();dl->addLayout(actions);layout->addWidget(data);
    connect(open,&QPushButton::clicked,this,[this]{QDesktopServices::openUrl(QUrl::fromLocalFile(c_.dataDirectory()));});
    connect(erase,&QPushButton::clicked,this,[this]{if(QMessageBox::warning(this,"Delete local history?","This removes local activity, app category assignments, and session records. Your category definitions are kept. Tracking will pause.",QMessageBox::Cancel|QMessageBox::Yes,QMessageBox::Cancel)==QMessageBox::Yes)c_.erase();});
    auto maintenance=new MaintenanceWidget(c_);layout->addWidget(maintenance);
    connect(maintenance,&MaintenanceWidget::restartRequested,this,[this](QStringList args){if(QProcess::startDetached(QCoreApplication::applicationFilePath(),args)){quitting_=true;c_.shutdown();qApp->quit();}else QMessageBox::warning(this,"Cannot restart","Restart could not be started. The database was not changed.");});
    connect(maintenance,&MaintenanceWidget::installerRequested,this,[this](QString path){if(QProcess::startDetached(path,{"/CURRENTUSER","/NORESTART"})){quitting_=true;c_.shutdown();qApp->quit();}else QMessageBox::warning(this,"Cannot start installer","Open the verified installer manually after quitting FocusDesk.");});
    layout->addWidget(text("FocusDesk 0.9  /  C++20 + Qt 6  /  Windows preview","muted"));layout->addStretch();return wrapper;
}
void MainWindow::updateSnapshot(Snapshot data) {
    manualValue_->setText(duration(data.manual));activeValue_->setText(duration(data.observed));sessionValue_->setText(duration(data.focused));distractingValue_->setText(duration(data.distracting));idleValue_->setText(duration(data.idle));
    QString selectedKey;int selected=apps_->currentRow();if(selected>=0)selectedKey=apps_->item(selected,0)->data(Qt::UserRole).toString();
    apps_->setRowCount(data.apps.size());
    for(int i=0;i<data.apps.size();++i){const auto& a=data.apps[i];cell(apps_,i,0,a.name);apps_->item(i,0)->setData(Qt::UserRole,a.key);cell(apps_,i,1,duration(a.elapsed));cell(apps_,i,2,a.category);if(a.key==selectedKey)apps_->selectRow(i);}
    history_->setRowCount(data.sessions.size());
    for(int i=0;i<data.sessions.size();++i){const auto& s=data.sessions[i];cell(history_,i,0,s.mode=="break"?"Break · "+s.label:s.label);cell(history_,i,1,QDateTime::fromMSecsSinceEpoch(s.started).toString("HH:mm"));cell(history_,i,2,duration(s.elapsed));cell(history_,i,3,s.status);}
}
void MainWindow::updateFocus() {
    auto s=c_.session();bool live=!s.id.isEmpty()&&(s.status=="working"||s.status=="paused");bool running=live&&s.status=="working";
    start_->setEnabled(c_.ready()&&!live);pause_->setEnabled(live);finish_->setEnabled(live);cancel_->setEnabled(live);task_->setEnabled(!live);minutes_->setEnabled(!live&&mode_->currentIndex()!=2);mode_->setEnabled(!live);
    pause_->setText(running?"Pause":"Resume");
    if(!s.id.isEmpty()) {
        auto value=s.planned>0?std::max<qint64>(0,s.planned-s.elapsed):s.elapsed;
        if(live&&s.planned>0)value=((value+999)/1000)*1000;
        timer_->setText(duration(value));sessionLabel_->setText(s.label);sessionStatus_->setText(s.status=="working"?(s.mode=="break"?"Taking a break — give yourself some space.":"Working — keep going at your own pace."):s.status=="paused"?"Paused. Resume when you are ready.":"Session "+s.status+". You can start a new one.");
        progress_->setValue(s.planned>0?static_cast<int>(s.elapsed*1000/s.planned):0);
        traySession_->setText(live?duration(value)+" · "+s.status:"No active session");
        tray_.setToolTip(live?"FocusDesk · "+duration(value)+" · "+s.status:"FocusDesk");
    } else {timer_->setText("25:00");sessionLabel_->setText("Ready when you are");sessionStatus_->setText("Set one intention, then begin.");progress_->setValue(0);}
}
void MainWindow::updateTracking() {
    status_->setText(!c_.ready()?"Starting local storage...":c_.tracking()?(c_.idleActive()?"Paused due to inactivity":"● Tracking is on"):"○ Tracking is paused");
    trackingButton_->setText(c_.tracking()?"Pause tracking":"Resume tracking");trackingButton_->setEnabled(c_.ready());
    if(trayTracking_)trayTracking_->setText(trackingButton_->text());
}
void MainWindow::consent() {
    auto answer=QMessageBox::question(this,"Your activity stays on this computer","FocusDesk can record which application is in the foreground and when you are idle.\n\nContext rules may evaluate window titles in memory without storing them. Keystrokes, mouse coordinates, screenshots and page content are not recorded. Data is saved in the app's local data folder. You can pause tracking or delete history in Settings.\n\nEnable local activity tracking?",QMessageBox::Yes|QMessageBox::No,QMessageBox::No);
    c_.setConsent(answer==QMessageBox::Yes);
}
void MainWindow::closeEvent(QCloseEvent* event) {
    if(!quitting_&&!preview_&&QSystemTrayIcon::isSystemTrayAvailable()) {
        hide();event->ignore();
        if(!c_.settings().value("trayExplained",false).toBool()){alerts_->showNotice("FocusDesk is in your tray","Use the tray menu to open FocusDesk or quit. Tracking continues while it is enabled.");c_.settings().setValue("trayExplained",true);}
    } else {event->accept();qApp->quit();}
}

