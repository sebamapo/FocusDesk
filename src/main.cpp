#include "window.h"
#include "profile_storage.h"
#include <QStandardPaths>
#include <QFileDialog>
#include <QThread>
#include <QPushButton>
#include <QTabWidget>
#include "calendar_widget.h"
#include "google_setup.h"
#include <QApplication>
#include <QCommandLineParser>
#include <QDir>
#include <QFile>
#include <QLockFile>
#include <QMessageBox>
#include <QTimer>
#include <QStyleHints>
#include <QCryptographicHash>
#include <QLocalServer>
#include <QLocalSocket>
#include <QScrollArea>
#include <QScrollBar>
#include <QLocale>
#ifdef Q_OS_WIN
#include <windows.h>
#endif

int main(int argc,char** argv) {
#ifdef Q_OS_WIN
    HANDLE runningMutex=CreateMutexW(nullptr,FALSE,L"Local\\FocusDesk.Application.Running");
    Q_UNUSED(runningMutex); // Windows releases it automatically when the process exits.
    // QSoundEffect needs native audio output only; do not require FFmpeg codecs.
    if(qEnvironmentVariableIsEmpty("QT_MEDIA_BACKEND"))qputenv("QT_MEDIA_BACKEND","windows");
#endif
    QLocale::setDefault(QLocale(QLocale::English, QLocale::UnitedStates));
    QApplication::setAttribute(Qt::AA_DontUseNativeDialogs);
    QApplication app(argc,argv);app.setApplicationName("FocusDesk");app.setApplicationVersion("0.9.1");app.setOrganizationName("FocusDesk");
    app.setWindowIcon(QIcon(":/icons/focusdesk.ico"));
    QCommandLineParser parser;parser.setSingleDashWordOptionMode(QCommandLineParser::ParseAsLongOptions);parser.setApplicationDescription("Local desktop activity tracking and focus sessions.");parser.addHelpOption();parser.addVersionOption();
    parser.addOption({"Embedding","Windows COM activation flag."});
    parser.addOption({"restore-database","Restore a validated SQLite backup before opening the profile.","sqlite"});
    parser.addOption({"wait-for-profile","Wait briefly for the previous process to release its profile lock."});
    parser.addOption({"data-dir","Data directory (default: data beside the executable).","directory"});
    parser.addOption({"preview","Render an empty dashboard to a PNG and exit without tracking.","png"});
    parser.addOption({"preview-page","Page index for a preview (0 Today, 3 Calendar).","index","0"});
    parser.addOption({"preview-demo","Show example Calendar data during a preview render only."});
    parser.addOption({"preview-bottom","Scroll the visible page to the bottom before a preview render."});
    parser.addOption({"preview-settings-tab","Settings tab index for a preview.","index","0"});
    parser.addOption({"preview-focus-tab","Focus settings sub-tab index for a preview.","index","0"});
    parser.addOption({"preview-google-setup","Render the Google setup wizard in preview mode."});
    parser.addOption({"notification-server","Started by Windows to activate a desktop notification."});
    parser.addOption({"preview-theme","Theme for a preview render: light or dark.","mode"});parser.process(app);
    if(parser.isSet("preview-demo")&&!parser.isSet("preview"))parser.showHelp(1);
    if(parser.isSet("preview-bottom")&&!parser.isSet("preview"))parser.showHelp(1);
    if(parser.isSet("preview-theme")){if(!parser.isSet("preview")||(parser.value("preview-theme")!="light"&&parser.value("preview-theme")!="dark"))parser.showHelp(1);app.setProperty("previewTheme",parser.value("preview-theme"));}
    app.setProperty("calendarDemo",parser.isSet("preview")&&parser.isSet("preview-demo"));
    QString directory=parser.value("data-dir");
    bool defaultProfile=directory.isEmpty();
    if(defaultProfile){
        if(parser.isSet("preview"))directory=QStandardPaths::writableLocation(QStandardPaths::TempLocation)+"/FocusDesk-preview";
        else directory=QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation)+"/FocusDesk";
    }
    directory=QDir(directory).absolutePath();
    auto activationName="FocusDesk-"+QString::fromLatin1(QCryptographicHash::hash(directory.toCaseFolded().toUtf8(),QCryptographicHash::Sha256).toHex());
    if(!QDir().mkpath(directory)){QMessageBox::critical(nullptr,"FocusDesk","The data directory is not writable. Move the portable folder to a writable location.");return 1;}
    QLockFile lock(directory+"/focusdesk.lock");lock.setStaleLockTime(0);
    bool acquired=lock.tryLock(100);
    if(!acquired&&parser.isSet("wait-for-profile")){for(int retry=0;retry<100&&!acquired;++retry){QThread::msleep(50);acquired=lock.tryLock(10);}}
    if(!acquired){
        if(parser.isSet("notification-server")){
            QLocalSocket socket;socket.connectToServer(activationName);
            if(socket.waitForConnected(1500)){socket.write("activate");socket.waitForBytesWritten(1000);return 0;}
            return 1;
        }
        QMessageBox::information(nullptr,"FocusDesk","Another FocusDesk instance is already using this data folder. Quit the earlier version through its tray menu, then reopen this version. Your saved Google connection and history will be reused.");return 1;
    }
    if(parser.isSet("restore-database")){QString error;if(!profile::restore(parser.value("restore-database"),directory,error)){QMessageBox::critical(nullptr,"Restore failed",error);return 1;}}
    if(defaultProfile&&!parser.isSet("preview")&&!QFile::exists(directory+"/focusdesk.sqlite")){
        QString legacy;auto parent=QDir(QCoreApplication::applicationDirPath()+"/..");
        for(const auto& name:{"FocusDesk-0.8","FocusDesk-0.7","FocusDesk-0.6"}){auto candidate=parent.absoluteFilePath(QString(name)+"/data");if(QFile::exists(candidate+"/focusdesk.sqlite")){legacy=candidate;break;}}
        auto message=legacy.isEmpty()?QString("Create a new local profile, or import the data folder from an earlier FocusDesk version. Import preserves history, preferences and this computer's saved Google connection."):QString("An earlier profile was found at %1. Import it to preserve history, preferences and this computer's Google connection.").arg(legacy);
        QMessageBox choice(QMessageBox::Question,"Welcome to FocusDesk",message,QMessageBox::NoButton);auto fresh=choice.addButton("Start fresh",QMessageBox::AcceptRole);auto import=choice.addButton("Import existing profile…",QMessageBox::ActionRole);choice.addButton(QMessageBox::Cancel);choice.exec();
        if(choice.clickedButton()==import){if(legacy.isEmpty())legacy=QFileDialog::getExistingDirectory(nullptr,"Select the old FocusDesk data folder");if(legacy.isEmpty())return 0;QString error;if(!profile::importLegacy(legacy,directory,error)){QMessageBox::critical(nullptr,"Import failed",error);return 1;}}
        else if(choice.clickedButton()!=fresh)return 0;
    }
    bool preview=parser.isSet("preview");
    Controller controller(directory,preview);MainWindow window(controller,preview);
    QLocalServer activationServer;
    if(!preview){
        activationServer.setSocketOptions(QLocalServer::UserAccessOption);QLocalServer::removeServer(activationName);
        if(activationServer.listen(activationName))QObject::connect(&activationServer,&QLocalServer::newConnection,&window,[&]{
            while(auto socket=activationServer.nextPendingConnection()){
                // The endpoint is restricted to this Windows user; no remote input is evaluated.
                window.showPage(1);window.showNormal();window.raise();window.activateWindow();socket->deleteLater();
            }
        });
    }
    controller.platform().registerWindow(window.winId());
    QObject::connect(&app,&QCoreApplication::aboutToQuit,&controller,&Controller::shutdown);
    window.show();
    if(parser.isSet("notification-server"))window.showPage(1);
    if(preview) {window.showPage(std::clamp(parser.value("preview-page").toInt(),0,4));
        if(auto tabs=window.findChild<QTabWidget*>("settingsTabs"))tabs->setCurrentIndex(std::clamp(parser.value("preview-settings-tab").toInt(),0,tabs->count()-1));
        if(auto tabs=window.findChild<QTabWidget*>("focusSettingsTabs"))tabs->setCurrentIndex(std::clamp(parser.value("preview-focus-tab").toInt(),0,tabs->count()-1));
        if(parser.isSet("preview-google-setup"))QTimer::singleShot(100,&window,[&]{if(auto calendar=window.findChild<CalendarWidget*>())showGoogleSetup(calendar->service(),&window);});QTimer::singleShot(900,&window,[&]{if(parser.isSet("preview-bottom")){for(auto scroll:window.findChildren<QScrollArea*>())if(scroll->isVisible())scroll->verticalScrollBar()->setValue(scroll->verticalScrollBar()->maximum());QCoreApplication::processEvents();}(QApplication::activeModalWidget()?QApplication::activeModalWidget():&window)->grab().save(parser.value("preview"));app.quit();});}
    return app.exec();
}
