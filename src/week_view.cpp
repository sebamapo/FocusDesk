#include "week_view.h"
#include "theme.h"
#include <QEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QScrollArea>
#include <QScrollBar>
#include <QTimer>
#include <QVBoxLayout>
#include <algorithm>

namespace week {
QDate monday(QDate date){return date.addDays(1-date.dayOfWeek());}
QDate taskDate(const QJsonObject& task){return QDate::fromString(task.value("due").toString().left(10),Qt::ISODate);}
QVector<CalendarBlock> layout(QDate first,const QJsonArray& events){
    QVector<CalendarBlock> result;
    for(const auto& v:events){auto e=v.toObject();auto start=QDateTime::fromString(e.value("start").toObject().value("dateTime").toString(),Qt::ISODate).toLocalTime();auto end=QDateTime::fromString(e.value("end").toObject().value("dateTime").toString(),Qt::ISODate).toLocalTime();
        if(!start.isValid()||!end.isValid()||end<=start||e.value("status").toString()=="cancelled")continue;
        for(int day=0;day<7;++day){auto date=first.addDays(day);auto a=std::max(start,date.startOfDay()),b=std::min(end,date.addDays(1).startOfDay());if(b<=a)continue;
            int s=a.time().hour()*60+a.time().minute(),t=b.date()>date?1440:b.time().hour()*60+b.time().minute();result.append({e,day,s,std::max(s+1,t),0,1});}
    }
    std::sort(result.begin(),result.end(),[](const auto& a,const auto& b){return a.day!=b.day?a.day<b.day:a.start!=b.start?a.start<b.start:a.end<b.end;});
    int begin=0;while(begin<result.size()){
        int end=begin+1,limit=result[begin].end;while(end<result.size()&&result[end].day==result[begin].day&&result[end].start<limit){limit=std::max(limit,result[end].end);++end;}
        QVector<int> columnEnds;for(int i=begin;i<end;++i){int column=0;while(column<columnEnds.size()&&columnEnds[column]>result[i].start)++column;if(column==columnEnds.size())columnEnds.append(result[i].end);else columnEnds[column]=result[i].end;result[i].column=column;}
        for(int i=begin;i<end;++i)result[i].columns=columnEnds.size();begin=end;
    }return result;
}
}
namespace {constexpr int gutter=54,hour=48,dayHeight=hour*24;
QDateTime timeAt(QDate date,int minute){if(minute>=1440)return date.addDays(1).startOfDay();return QDateTime(date,QTime(minute/60,minute%60));}
struct Hit{QRectF rect;QJsonObject item;bool task=false;};
}
class WeekHeader final:public QWidget {
public:
    WeekHeader(WeekView* view):QWidget(view),view_(view){setFixedHeight(142);setMouseTracking(true);}
protected:
    void paintEvent(QPaintEvent*)override{
        QPainter p(this);p.setRenderHint(QPainter::Antialiasing);p.fillRect(rect(),AppTheme::instance().colors().calendar);hits_.clear();double w=(width()-gutter)/7.0;
        QFont font("Segoe UI",10);p.setFont(font);p.setPen(AppTheme::instance().colors().muted);p.drawText(QRectF(0,100,gutter-7,25),Qt::AlignRight|Qt::AlignVCenter,"Tasks");
        QStringList names={"MON","TUE","WED","THU","FRI","SAT","SUN"};
        for(int d=0;d<7;++d){double x=gutter+d*w;auto date=view_->firstDate().addDays(d);bool today=date==QDate::currentDate();p.setPen(today?AppTheme::instance().colors().todayText:AppTheme::instance().colors().muted);p.setFont(QFont("Segoe UI",10));p.drawText(QRectF(x,8,w,20),Qt::AlignCenter,names[d]);
            if(today){p.setPen(Qt::NoPen);p.setBrush(AppTheme::instance().colors().todayBadge);p.drawEllipse(QPointF(x+w/2,52),23,23);}p.setPen(today?AppTheme::instance().colors().todayInk:AppTheme::instance().colors().text);p.setFont(QFont("Segoe UI",23));p.drawText(QRectF(x,28,w,46),Qt::AlignCenter,QString::number(date.day()));
            QVector<Hit> items;
            for(const auto& v:view_->events()){auto e=v.toObject();auto a=QDate::fromString(e.value("start").toObject().value("date").toString(),Qt::ISODate);auto b=QDate::fromString(e.value("end").toObject().value("date").toString(),Qt::ISODate);if(a.isValid()&&date>=a&&date<b)items.append({{},e,false});}
            for(const auto& v:view_->tasks()){auto t=v.toObject();if(t.value("status").toString()!="completed"&&week::taskDate(t)==date)items.append({{},t,true});}
            for(int i=0;i<std::min(2,static_cast<int>(items.size()));++i){auto item=items[i];item.rect=QRectF(x+3,83+i*27,w-6,24);auto colour=item.task?QColor("#e5c461"):view_->colour(item.item);p.setPen(Qt::NoPen);p.setBrush(colour);p.drawRoundedRect(item.rect,6,6);p.setPen(AppTheme::eventText(colour));p.setFont(QFont("Segoe UI",10));QString title=item.item.value(item.task?"title":"summary").toString("Untitled");
                if(item.task){p.setBrush(Qt::NoBrush);p.drawEllipse(QPointF(item.rect.left()+12,item.rect.center().y()),5,5);}auto content=item.rect.adjusted(item.task?23:7,0,-5,0);p.drawText(content,Qt::AlignVCenter,p.fontMetrics().elidedText(title,Qt::ElideRight,static_cast<int>(content.width())));hits_.append(item);}
            if(items.size()>2){p.setPen(AppTheme::instance().colors().muted);p.setFont(QFont("Segoe UI",8));p.drawText(QRectF(x+3,132,w-6,10),Qt::AlignRight,QString("+%1 more").arg(items.size()-2));}
            p.setPen(AppTheme::instance().colors().grid);p.drawLine(QPointF(x,78),QPointF(x,height()));
        }p.setPen(AppTheme::instance().colors().grid);p.drawLine(0,height()-1,width(),height()-1);
    }
    void mouseReleaseEvent(QMouseEvent* e)override{if(e->button()!=Qt::LeftButton)return;for(const auto& h:hits_)if(h.rect.contains(e->position())){if(h.task)emit view_->taskActivated(h.item);else emit view_->eventActivated(h.item);return;}}
    void mouseMoveEvent(QMouseEvent* e)override{for(const auto& h:hits_)if(h.rect.contains(e->position())){setCursor(Qt::PointingHandCursor);setToolTip(h.item.value(h.task?"title":"summary").toString());return;}unsetCursor();setToolTip({});}
private:WeekView* view_;QVector<Hit> hits_;
};
class WeekCanvas final:public QWidget {
public:
    WeekCanvas(WeekView* view):QWidget(view),view_(view){setMinimumWidth(700);setFixedHeight(dayHeight+1);setMouseTracking(true);setAccessibleName("Weekly calendar time grid");}
protected:
    void paintEvent(QPaintEvent*)override{
        QPainter p(this);p.setRenderHint(QPainter::Antialiasing);p.fillRect(rect(),AppTheme::instance().colors().calendar);double w=(width()-gutter)/7.0;hits_.clear();
        int today=view_->firstDate().daysTo(QDate::currentDate());if(today>=0&&today<7)p.fillRect(QRectF(gutter+today*w,0,w,height()),AppTheme::instance().colors().todayColumn);
        p.setFont(QFont("Segoe UI",9));for(int h=0;h<=24;++h){double y=h*hour;p.setPen(AppTheme::instance().colors().grid);p.drawLine(QPointF(gutter,y),QPointF(width(),y));if(h<24){p.setPen(AppTheme::instance().colors().muted);p.drawText(QRectF(0,y+3,gutter-8,20),Qt::AlignRight,QString("%1:00").arg(h,2,10,QChar('0')));}}
        p.setPen(AppTheme::instance().colors().grid);for(int d=0;d<8;++d)p.drawLine(QPointF(gutter+d*w,0),QPointF(gutter+d*w,height()));
        for(const auto& b:view_->blocks()){
            auto colour=view_->colour(b.event);auto end=QDateTime::fromString(b.event.value("end").toObject().value("dateTime").toString(),Qt::ISODate);bool past=end<QDateTime::currentDateTime();if(past)colour=AppTheme::instance().dark()?colour.darker(145):colour.lighter(130);
            double sub=(w-5)/b.columns;QRectF box(gutter+b.day*w+2+b.column*sub,b.start*hour/60.0+1,sub-2,std::max(19.0,(b.end-b.start)*hour/60.0-2));
            p.setPen(Qt::NoPen);p.setBrush(colour);p.drawRoundedRect(box,7,7);p.save();p.setClipRect(box.adjusted(5,2,-4,-2));p.setPen(AppTheme::eventText(colour));p.setFont(QFont("Segoe UI",10));
            auto s=QDateTime::fromString(b.event.value("start").toObject().value("dateTime").toString(),Qt::ISODate).toLocalTime();QString title=b.event.value("summary").toString("Untitled event");
            double line=p.fontMetrics().height();bool showTime=box.height()>=2*line+7;int lines=std::clamp(static_cast<int>((box.height()-8-(showTime?line:0))/line),1,3);
            QRectF titleRect(box.left()+8,box.top()+4,box.width()-13,lines*line);auto titleText=lines==1?p.fontMetrics().elidedText(title,Qt::ElideRight,static_cast<int>(titleRect.width())):title;
            p.drawText(titleRect,Qt::AlignTop|Qt::TextWordWrap,titleText);if(showTime){auto used=p.fontMetrics().boundingRect(titleRect.toRect(),Qt::TextWordWrap,titleText).height();double y=titleRect.top()+std::min(static_cast<double>(used),titleRect.height());p.drawText(QRectF(titleRect.left(),y,titleRect.width(),line+2),Qt::AlignTop,s.toString("HH:mm")+" – "+end.toLocalTime().toString("HH:mm"));}p.restore();hits_.append({box,b.event,false});
        }
        if(pressed_&&dragging_){p.setPen(QPen(AppTheme::instance().colors().todayText,2,Qt::DashLine));p.setBrush(QColor(168,199,250,35));p.drawRoundedRect(ghost_,6,6);}
        if(today>=0&&today<7){auto now=QTime::currentTime();double y=(now.hour()*60+now.minute())*hour/60.0;double x=gutter+today*w;p.setPen(QPen(QColor("#ed625c"),2));p.drawLine(QPointF(x,y),QPointF(x+w,y));p.setPen(Qt::NoPen);p.setBrush(QColor("#ed625c"));p.drawEllipse(QPointF(x,y),5,5);}
    }
    void mousePressEvent(QMouseEvent* e)override{
        if(e->button()!=Qt::LeftButton||e->position().x()<gutter)return;pressed_=true;dragging_=false;origin_=e->position();moving_={};resizing_=false;
        for(auto it=hits_.crbegin();it!=hits_.crend();++it)if(it->rect.contains(origin_)){moving_=it->item;originalBox_=it->rect;resizing_=moving_.value("editable").toBool()&&origin_.y()>it->rect.bottom()-8;break;}
    }
    void mouseMoveEvent(QMouseEvent* e)override{
        if(!pressed_){for(auto it=hits_.crbegin();it!=hits_.crend();++it)if(it->rect.contains(e->position())){setCursor(it->item.value("editable").toBool()&&e->position().y()>it->rect.bottom()-8?Qt::SizeVerCursor:Qt::PointingHandCursor);setToolTip(it->item.value("summary").toString());return;}setCursor(Qt::CrossCursor);setToolTip("Click or drag to create a calendar block");return;}
        if((e->position()-origin_).manhattanLength()<8)return;if(!moving_.isEmpty()&&!moving_.value("editable").toBool())return;dragging_=true;double w=(width()-gutter)/7.0;int day=std::clamp(static_cast<int>((e->position().x()-gutter)/w),0,6);
        int minute=std::clamp(static_cast<int>(e->position().y()*60/hour/15)*15,0,1425);
        if(moving_.isEmpty()){int a=std::clamp(static_cast<int>(origin_.y()*60/hour/15)*15,0,1425);int b=std::clamp(qRound(e->position().y()*60/hour/15)*15,0,1440);day=std::clamp(static_cast<int>((origin_.x()-gutter)/w),0,6);ghost_=QRectF(gutter+day*w+2,std::min(a,b)*hour/60.0,w-5,std::max(15,std::abs(a-b))*hour/60.0);}
        else if(resizing_){ghost_=originalBox_;double bottom=std::clamp(qRound(e->position().y()*60/hour/15)*15,0,1440)*hour/60.0;ghost_.setBottom(std::max(originalBox_.top()+15*hour/60.0,bottom));}
        else {double offset=origin_.y()-originalBox_.top();minute=std::clamp(qRound((e->position().y()-offset)*60/hour/15)*15,0,1425);ghost_=QRectF(gutter+day*w+2,minute*hour/60.0,originalBox_.width(),originalBox_.height());}update();
    }
    void mouseReleaseEvent(QMouseEvent* e)override{
        if(e->button()!=Qt::LeftButton||!pressed_)return;pressed_=false;double w=(width()-gutter)/7.0;
        if(!moving_.isEmpty()){
            if(!dragging_)emit view_->eventActivated(moving_);
            else {auto oldStart=QDateTime::fromString(moving_.value("start").toObject().value("dateTime").toString(),Qt::ISODate).toLocalTime(),oldEnd=QDateTime::fromString(moving_.value("end").toObject().value("dateTime").toString(),Qt::ISODate).toLocalTime();
                int day=std::clamp(static_cast<int>((ghost_.left()-gutter)/w),0,6);int minute=std::clamp(static_cast<int>(ghost_.top()*60/hour+0.5),0,1439);auto start=resizing_?oldStart:timeAt(view_->firstDate().addDays(day),minute);
                auto end=resizing_?timeAt(view_->firstDate().addDays(day),std::clamp(static_cast<int>(ghost_.bottom()*60/hour+0.5),std::min(minute+15,1440),1440)):start.addSecs(oldStart.secsTo(oldEnd));emit view_->eventMoved(moving_,start,end);}
        }else {int day=std::clamp(static_cast<int>(((dragging_?ghost_.left():e->position().x())-gutter)/w),0,6);int minute=dragging_?static_cast<int>(ghost_.top()*60/hour+0.5):std::clamp(static_cast<int>(e->position().y()*60/hour/15)*15,0,1425);emit view_->slotRequested(timeAt(view_->firstDate().addDays(day),minute),dragging_?std::clamp(static_cast<int>(ghost_.height()*60/hour+0.5),15,1440-minute):30);}
        dragging_=false;update();
    }
private:WeekView* view_;QVector<Hit> hits_;bool pressed_=false,dragging_=false,resizing_=false;QPointF origin_;QRectF originalBox_,ghost_;QJsonObject moving_;
};
WeekView::WeekView(QWidget* parent):QWidget(parent){
    AppTheme::instance();
    auto l=new QVBoxLayout(this);l->setContentsMargins(0,0,0,0);l->setSpacing(0);header_=new WeekHeader(this);l->addWidget(header_,0,Qt::AlignLeft);scroll_=new QScrollArea;scroll_->setFrameShape(QFrame::NoFrame);scroll_->setWidgetResizable(true);canvas_=new WeekCanvas(this);scroll_->setWidget(canvas_);l->addWidget(scroll_,1);scroll_->viewport()->installEventFilter(this);
    connect(&AppTheme::instance(),&AppTheme::changed,this,[this]{header_->update();canvas_->update();});
    auto timer=new QTimer(this);connect(timer,&QTimer::timeout,this,[this]{header_->update();canvas_->update();});timer->start(30000);
    QTimer::singleShot(0,this,[this]{scroll_->verticalScrollBar()->setValue(std::clamp(QTime::currentTime().hour()-7,7,11)*hour);});
}
bool WeekView::eventFilter(QObject* object,QEvent* event){if(object==scroll_->viewport()&&event->type()==QEvent::Resize)header_->setFixedWidth(std::max(700,scroll_->viewport()->width()));return QWidget::eventFilter(object,event);}
void WeekView::setWeek(QDate first){first_=week::monday(first);blocks_=week::layout(first_,events_);header_->update();canvas_->update();}
void WeekView::setData(QJsonArray events,QJsonArray tasks,QMap<QString,QColor> colours){events_=std::move(events);tasks_=std::move(tasks);colours_=std::move(colours);blocks_=week::layout(first_,events_);header_->update();canvas_->update();}
QColor WeekView::colour(const QJsonObject& event)const{auto value=colours_.value(event.value("calendarId").toString(),QColor("#7e91dc"));if(event.value("extendedProperties").toObject().value("private").toObject().contains("focusdeskTaskId"))value=QColor("#8c81cf");return value;}
