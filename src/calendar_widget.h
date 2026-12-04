#pragma once
#include "google_calendar.h"
#include "week_view.h"
#include <QWidget>
class QLabel;class QPushButton;class QListWidget;class QCheckBox;class QComboBox;class QDialog;
class CalendarWidget final:public QWidget {
    Q_OBJECT
public:
    CalendarWidget(QSettings& settings,QString directory,bool preview,QWidget* parent=nullptr,std::unique_ptr<GoogleCalendar> injectedService={});
    GoogleCalendar& service(){return *service_;}
signals:
    void focusRequested(QString title);
private:
    void updateView();
    void setWeek(QDate date);
    void buildConnections();
    void createBlock(QDateTime start,int minutes=30,QJsonObject task={});
    void editEvent(QJsonObject event);
    void editTask(QJsonObject task={},QDate date={});
    QJsonObject selectedTask()const;
    void makeDemo();
    std::unique_ptr<CredentialStore> vault_;
    std::unique_ptr<GoogleCalendar> service_;
    WeekView* week_;
    QDate first_;
    QLabel *month_,*status_,*pending_,*taskHelp_;
    QPushButton *import_,*connect_,*disconnect_,*refresh_,*create_,*retry_,*cancel_,*newEvent_,*newTask_,*taskSchedule_,*taskFocus_,*enableTasks_;
    QListWidget *calendars_,*tasks_;
    QComboBox* lists_;
    QCheckBox *scheduling_,*tasksPermission_,*calendarEditing_,*completed_;
    QDialog* connections_;
    QWidget* taskPanel_;
    bool updating_=false,preview_=false,demo_=false;
    QJsonArray demoEvents_,demoTasks_;
};
