#include "alerts.h"
#include "windows_toast.h"
#include <QCoreApplication>
#include <QPointer>
#include <QSoundEffect>
#include <QSystemTrayIcon>
#include <QUrl>

namespace {
class SystemAlertOutput final : public AlertOutput {
public:
    SystemAlertOutput(QSystemTrayIcon& tray, QIcon icon, QString directory)
        : tray_(tray), icon_(std::move(icon)), windows_(std::move(directory),icon_) {
        sound_.setLoopCount(1);
        sound_.setVolume(0.35f);
        sound_.setSource(QUrl("qrc:/audio/timer-complete.wav"));
    }
    void playChime() override {
        // A request may arrive before the asynchronous WAV load has completed.
        pending_=true;
        if(sound_.status()==QSoundEffect::Ready){pending_=false;sound_.play();}
        else if(sound_.status()==QSoundEffect::Error)pending_=false;
    }
    void stopChime() override {pending_=false;sound_.stop();}
    bool showDesktop(const QString& title,const QString& message) override {
#ifdef Q_OS_WIN
        // Qt 6.8 uses Shell_NotifyIcon without NIIF_NOSOUND; use WinRT for silent,
        // persistent toasts so the QSoundEffect switch alone controls timer audio.
        return windows_.show(title,message);
#else
        if(!QSystemTrayIcon::supportsMessages())return false;
        tray_.showMessage(title,message,icon_,7000);return true;
#endif
    }
    void clearDesktop() override {windows_.clear();}
    void onActivation(std::function<void()> handler) override {
        windows_.setActivation(handler);
        QObject::connect(&tray_,&QSystemTrayIcon::messageClicked,&sound_,std::move(handler));
    }
private:
    QSystemTrayIcon& tray_;
    QIcon icon_;
    WindowsToast windows_;
    QSoundEffect sound_;
    bool pending_=false;
    // The context object is the sound effect, so this connection dies with the output.
    QMetaObject::Connection loadConnection_=QObject::connect(&sound_,&QSoundEffect::statusChanged,&sound_,[this]{
        if(pending_&&sound_.status()==QSoundEffect::Ready){pending_=false;sound_.play();}
        if(sound_.status()==QSoundEffect::Error)pending_=false;
    });
};
}
TimerAlerts::TimerAlerts(QSettings& settings,QSystemTrayIcon& tray,QIcon icon,QString directory,
                         bool preview,QObject* parent,std::unique_ptr<AlertOutput> output)
    :QObject(parent),settings_(settings),output_(std::move(output)) {
    if(!output_&&!preview)output_=std::make_unique<SystemAlertOutput>(tray,std::move(icon),std::move(directory));
    if(output_){
        QPointer<TimerAlerts> guard(this);
        output_->onActivation([guard]{
            // COM invokes activation on an RPC thread. Touch widgets only on the Qt thread.
            QMetaObject::invokeMethod(QCoreApplication::instance(),[guard]{if(guard){guard->output_->clearDesktop();emit guard->activated();}},Qt::QueuedConnection);
        });
    }
}
TimerAlerts::~TimerAlerts()=default;
bool TimerAlerts::soundsEnabled()const{return settings_.value("notifications/timerSounds",true).toBool();}
bool TimerAlerts::desktopEnabled()const{return settings_.value("notifications/desktop",true).toBool();}
void TimerAlerts::setSoundsEnabled(bool enabled){settings_.setValue("notifications/timerSounds",enabled);settings_.sync();if(!enabled&&output_)output_->stopChime();}
void TimerAlerts::setDesktopEnabled(bool enabled){settings_.setValue("notifications/desktop",enabled);settings_.sync();if(!enabled&&output_)output_->clearDesktop();}
void TimerAlerts::timerCompleted(bool isBreak){
    if(output_&&soundsEnabled())output_->playChime();
    showNotice(isBreak?"Break Complete":"Focus Session Complete",
               isBreak?"Your break is over. Ready for your next focus session?":"Time for a 5-minute break. Start it when you are ready.");
}
void TimerAlerts::showNotice(const QString& title,const QString& message){
    if(output_&&desktopEnabled()&&!output_->showDesktop(title,message))
        emit deliveryUnavailable("Desktop notification could not be delivered. Check Windows notification settings.");
}
