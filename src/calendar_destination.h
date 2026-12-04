#pragma once
#include "google_calendar.h"
#include <QWidget>
class QComboBox;class QLabel;class QPushButton;
// Shared by the event and task editors so permission recovery behaves identically.
class CalendarDestination final:public QWidget {
    Q_OBJECT
public:
    explicit CalendarDestination(GoogleCalendar& service,QWidget* parent=nullptr);
    QString calendarId()const;
    bool canSave()const;
signals:
    void changed();
private:
    void updateState();
    GoogleCalendar& service_;
    QComboBox* calendars_;
    QLabel* explanation_;
    QPushButton *allow_,*refresh_;
    QJsonArray known_;
};
