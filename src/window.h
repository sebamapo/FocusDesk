#pragma once
#include "controller.h"
#include <QMainWindow>
#include <QSystemTrayIcon>
#include <QPointer>
class QDialog;

class QLabel; class QPushButton; class QLineEdit; class QComboBox; class QSpinBox;
class QTableWidget; class QStackedWidget; class QListWidget; class QProgressBar;
class TimerAlerts;

class MainWindow final : public QMainWindow {
    Q_OBJECT
public:
    MainWindow(Controller& controller, bool preview);
    void showPage(int index);
    static QIcon appIcon();
protected:
    void closeEvent(QCloseEvent*) override;
private:
    QWidget* makeToday();
    QWidget* makeFocus();
    QWidget* makeActivity();
    QWidget* makeSettings();
    QWidget* makeCalendar();
    void updateSnapshot(focusdesk::Snapshot data);
    void updateFocus();
    void updateTracking();
    void consent();
    void showDistractionPopup(QString application, QString message, bool requested);
    QPointer<QDialog> distractionPopup_;
    Controller& c_;
    QStackedWidget* pages_;
    QListWidget* nav_;
    QLabel *activeValue_,*focusValue_,*distractingValue_,*idleValue_,*sessionValue_,*manualValue_,*status_,*timer_,*sessionStatus_,*sessionLabel_;
    QPushButton *trackingButton_,*start_,*pause_,*finish_,*cancel_;
    QLineEdit* task_;
    QComboBox* mode_;
    QSpinBox* minutes_;
    QTableWidget *apps_,*timeline_,*history_;
    QProgressBar* progress_;
    QSystemTrayIcon tray_;
    TimerAlerts* alerts_;
    QAction *trayTracking_,*traySession_;
    bool preview_, quitting_=false;
};
