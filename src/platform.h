#pragma once
#include "domain.h"
#include <QAbstractNativeEventFilter>
#include <QObject>

class PlatformServices final : public QObject, public QAbstractNativeEventFilter {
    Q_OBJECT
public:
    explicit PlatformServices(QObject* parent = nullptr);
    ~PlatformServices() override;
    focusdesk::Observation observe() const;
    bool minimizeRestricted(const focusdesk::Observation& observed) const;
    bool closeRestricted(const focusdesk::Observation& observed) const;
    void setTitleCapture(bool enabled){captureTitles_=enabled;}
    void watchForReturn(bool enabled){watchReturn_=enabled;}
    bool inputEventsAvailable()const{return rawInput_;}
    void registerWindow(quintptr handle);
    bool nativeEventFilter(const QByteArray&, void*, qintptr*) override;
signals:
    void unavailable();
    void inputReturned(qint64 time);
private:
    bool intervene(const focusdesk::Observation& observed,bool close)const;
    quintptr window_ = 0;
    bool locked_ = false;
    bool suspended_ = false;
    bool captureTitles_=false,watchReturn_=false,rawInput_=false;
};
