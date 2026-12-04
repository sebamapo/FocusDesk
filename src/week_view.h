#pragma once
#include <QColor>
#include <QDateTime>
#include <QJsonArray>
#include <QJsonObject>
#include <QMap>
#include <QWidget>

struct CalendarBlock {QJsonObject event;int day=0,start=0,end=0,column=0,columns=1;};
namespace week {
QDate monday(QDate date);
QDate taskDate(const QJsonObject& task);
QVector<CalendarBlock> layout(QDate first,const QJsonArray& events);
}
class WeekHeader;class WeekCanvas;class QScrollArea;
class WeekView final:public QWidget {
    Q_OBJECT
public:
    explicit WeekView(QWidget* parent=nullptr);
    void setWeek(QDate first);
    void setData(QJsonArray events,QJsonArray tasks,QMap<QString,QColor> colours);
    QDate firstDate() const{return first_;}
    const QJsonArray& events()const{return events_;}
    const QJsonArray& tasks()const{return tasks_;}
    const QVector<CalendarBlock>& blocks()const{return blocks_;}
    QColor colour(const QJsonObject& event)const;
signals:
    void slotRequested(QDateTime start,int minutes);
    void eventActivated(QJsonObject event);
    void taskActivated(QJsonObject task);
    void eventMoved(QJsonObject event,QDateTime start,QDateTime end);
protected:
    bool eventFilter(QObject*,QEvent*)override;
private:
    QDate first_=week::monday(QDate::currentDate());
    QJsonArray events_,tasks_;
    QVector<CalendarBlock> blocks_;
    QMap<QString,QColor> colours_;
    WeekHeader* header_;
    WeekCanvas* canvas_;
    QScrollArea* scroll_;
};
