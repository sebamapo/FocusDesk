#pragma once
#include <QObject>
#include <QIcon>
#include <QSettings>
#include <functional>
#include <memory>

class QSystemTrayIcon;
// Injectable output keeps timer/setting tests independent of real speakers and the Windows shell.
class AlertOutput {
public:
    virtual ~AlertOutput() = default;
    virtual void playChime() = 0;
    virtual void stopChime() = 0;
    virtual bool showDesktop(const QString& title, const QString& message) = 0;
    virtual void clearDesktop() = 0;
    virtual void onActivation(std::function<void()> handler) = 0;
};

class TimerAlerts final : public QObject {
    Q_OBJECT
public:
    TimerAlerts(QSettings& settings, QSystemTrayIcon& tray, QIcon icon, QString dataDirectory,
                bool preview, QObject* parent = nullptr, std::unique_ptr<AlertOutput> output = {});
    ~TimerAlerts() override;
    bool soundsEnabled() const;
    bool desktopEnabled() const;
    void setSoundsEnabled(bool enabled);
    void setDesktopEnabled(bool enabled);
    void timerCompleted(bool isBreak);
    void showNotice(const QString& title, const QString& message);
signals:
    void activated();
    void deliveryUnavailable(QString message);
private:
    QSettings& settings_;
    std::unique_ptr<AlertOutput> output_;
};
