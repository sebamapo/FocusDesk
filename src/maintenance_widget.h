#pragma once
#include "controller.h"
#include <QFrame>
#include <QNetworkAccessManager>
class QLabel;
class MaintenanceWidget final:public QFrame{
    Q_OBJECT
public:explicit MaintenanceWidget(Controller& controller,QWidget* parent=nullptr);
signals:void restartRequested(QStringList arguments);void installerRequested(QString path);
private:void checkUpdates();void offlineUpdate();void offerInstaller(QString path);void verifyInstaller(QString path,QString sha256);Controller& c_;QLabel* status_;QNetworkAccessManager network_;bool busy_=false;QString pendingInstaller_,pendingBackup_;
};
