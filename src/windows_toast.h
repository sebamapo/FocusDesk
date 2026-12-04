#pragma once
#include <QIcon>
#include <QString>
#include <functional>
#include <memory>

QString timerToastXml(const QString& title,const QString& message,const QString& iconPath);

class WindowsToast final {
public:
    WindowsToast(QString directory, QIcon icon);
    ~WindowsToast();
    void setActivation(std::function<void()> callback);
    bool show(const QString& title, const QString& message);
    void clear();
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
