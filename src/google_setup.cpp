#include "google_setup.h"
#include <QWizard>
#include <QWizardPage>
#include <QVBoxLayout>
#include <QLabel>
#include <QCheckBox>
#include <QPushButton>
#include <QFileDialog>
#include <QFile>
#include <QDesktopServices>
#include <QMessageBox>
namespace {
QLabel* note(QString text){auto label=new QLabel(text);label->setWordWrap(true);label->setTextFormat(Qt::PlainText);return label;}
class AppPage final:public QWizardPage{
public:GoogleCalendar& service;explicit AppPage(GoogleCalendar& s):service(s){}
 bool isComplete()const override{return service.configured();}
};
}
void showGoogleSetup(GoogleCalendar& service,QWidget* parent){
    QWizard wizard(parent);wizard.setObjectName("googleSetupWizard");wizard.setWindowTitle("Connect Google · guided setup");wizard.resize(660,530);wizard.setWizardStyle(QWizard::ModernStyle);
    auto setup=new AppPage(service);setup->setTitle("1. Prepare your connection");auto layout=new QVBoxLayout(setup);
    auto state=note({});layout->addWidget(state);
    layout->addWidget(note("Your existing connection is reused. If you have connected before, click Next. For new installations, Google sign-in needs to be configured once by the app provider; advanced setup is available for personal builds."));
    auto advanced=new QCheckBox("Advanced: configure my own Google project");layout->addWidget(advanced);auto advancedBody=new QWidget;auto config=new QVBoxLayout(advancedBody);
    config->addWidget(note("A. Open Google Cloud, select your project and enable Google Calendar API. Enable Google Tasks API if you want tasks.\nB. Configure Google Auth Platform audience/test users, then create an OAuth client of type Desktop app.\nC. Download its JSON and select it below. Never import a service-account key."));
    auto cloud=new QPushButton("Open Google Cloud setup");config->addWidget(cloud);QObject::connect(cloud,&QPushButton::clicked,&wizard,[]{QDesktopServices::openUrl(QUrl("https://console.cloud.google.com/auth/clients"));});
    auto api=new QPushButton("Open Calendar / Tasks API library");config->addWidget(api);QObject::connect(api,&QPushButton::clicked,&wizard,[]{QDesktopServices::openUrl(QUrl("https://console.cloud.google.com/apis/library"));});
    auto import=new QPushButton("Choose Desktop OAuth JSON…");import->setObjectName("wizardImportCredentials");config->addWidget(import);layout->addWidget(advancedBody);advancedBody->hide();QObject::connect(advanced,&QCheckBox::toggled,advancedBody,&QWidget::setVisible);
    QObject::connect(import,&QPushButton::clicked,&wizard,[&]{if(service.configured()&&QMessageBox::question(&wizard,"Replace Google configuration?","This disconnects the local account and removes unsent Calendar changes. Continue?",QMessageBox::Yes|QMessageBox::Cancel,QMessageBox::Cancel)!=QMessageBox::Yes)return;auto path=QFileDialog::getOpenFileName(&wizard,"Choose Desktop OAuth JSON",{},"JSON (*.json)");if(path.isEmpty())return;QFile file(path);if(!file.open(QIODevice::ReadOnly)||file.size()>65536){state->setText("Choose a readable JSON file smaller than 64 KB.");return;}service.importCredentials(file.readAll());});
    auto update=[&]{state->setText(service.configured()?"Google sign-in is ready. Click Next; no additional setup is needed.":"Google sign-in has not been configured for this build. Ask the app provider for a ready-to-connect version, or use advanced setup.");emit setup->completeChanged();};QObject::connect(&service,&GoogleCalendar::changed,&wizard,update);update();layout->addStretch();wizard.addPage(setup);
    auto permissions=new QWizardPage;permissions->setTitle("2. Choose what to connect");layout=new QVBoxLayout(permissions);layout->addWidget(note("Calendar reading is included. Add only the permissions you need. Google will show the complete consent screen in your browser."));
    auto schedule=new QCheckBox("Save sessions to a dedicated FocusDesk calendar");schedule->setChecked(true);auto tasks=new QCheckBox("Manage my Google Tasks");tasks->setChecked(service.canUseTasks());auto owned=new QCheckBox("Edit events in calendars I own");owned->setChecked(service.canEditOwnedCalendars());for(auto check:{schedule,tasks,owned})layout->addWidget(check);layout->addStretch();wizard.addPage(permissions);
    class SignInPage final:public QWizardPage{public:GoogleCalendar& service;QCheckBox *schedule,*tasks,*owned;SignInPage(GoogleCalendar& s,QCheckBox* a,QCheckBox* b,QCheckBox* c):service(s),schedule(a),tasks(b),owned(c){}bool isComplete()const override{return service.connected()&&(!schedule->isChecked()||service.canSchedule())&&(!tasks->isChecked()||service.canUseTasks())&&(!owned->isChecked()||service.canEditOwnedCalendars());}};
    auto signin=new SignInPage(service,schedule,tasks,owned);signin->setTitle("3. Sign in securely");layout=new QVBoxLayout(signin);layout->addWidget(note("Click Connect, select your Google account in the browser, then return here. FocusDesk never asks for your password. If Google denies access, verify the project's test users and enabled APIs before retrying."));
    auto connect=new QPushButton("Connect Google");connect->setObjectName("wizardConnectGoogle");auto cancel=new QPushButton("Cancel browser sign-in");layout->addWidget(connect);layout->addWidget(cancel);auto status=note(service.status());status->setObjectName("wizardConnectionStatus");layout->addWidget(status);layout->addWidget(note("Finish becomes available when the selected permissions are granted. If you already connected with fewer permissions, click Connect again or go Back and turn off the optional permissions you do not want. After setup, select calendars in Connections."));layout->addStretch();
    QObject::connect(connect,&QPushButton::clicked,&wizard,[&]{service.connectGoogle(schedule->isChecked(),tasks->isChecked(),owned->isChecked());});QObject::connect(cancel,&QPushButton::clicked,&service,&GoogleCalendar::cancelAuthorization);QObject::connect(&service,&GoogleCalendar::changed,&wizard,[&]{status->setText(service.status());connect->setEnabled(!service.busy());cancel->setEnabled(service.authorizing());emit signin->completeChanged();});wizard.addPage(signin);
    QObject::connect(&wizard,&QDialog::rejected,&service,&GoogleCalendar::cancelAuthorization);wizard.exec();
}
