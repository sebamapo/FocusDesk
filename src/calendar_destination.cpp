#include "calendar_destination.h"
#include <QComboBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QSignalBlocker>
#include <QVBoxLayout>

CalendarDestination::CalendarDestination(GoogleCalendar& service,QWidget* parent):QWidget(parent),service_(service){
    setObjectName("calendarDestination");auto l=new QVBoxLayout(this);l->setContentsMargins(0,0,0,0);l->setSpacing(7);
    auto title=new QLabel("Save event in");l->addWidget(title);calendars_=new QComboBox;calendars_->setObjectName("destinationCalendar");calendars_->setAccessibleName("Calendar where the event will be saved");calendars_->setMinimumContentsLength(20);calendars_->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);l->addWidget(calendars_);
    auto help=new QLabel("A calendar is where an event appears in Google Calendar, such as Personal or Work.");help->setWordWrap(true);l->addWidget(help);
    explanation_=new QLabel;explanation_->setObjectName("calendarAccessMessage");explanation_->setWordWrap(true);explanation_->setTextFormat(Qt::PlainText);l->addWidget(explanation_);
    auto actions=new QHBoxLayout;allow_=new QPushButton("Allow saving to this calendar");allow_->setObjectName("allowCalendarSaving");refresh_=new QPushButton("Refresh calendars");refresh_->setObjectName("refreshDestinations");actions->addWidget(allow_);actions->addWidget(refresh_);l->addLayout(actions);
    connect(calendars_,&QComboBox::currentIndexChanged,this,[this]{updateState();});
    connect(allow_,&QPushButton::clicked,this,[this]{service_.connectGoogle(service_.canSchedule(),service_.canUseTasks(),true);});
    connect(refresh_,&QPushButton::clicked,&service_,&GoogleCalendar::refresh);
    connect(&service_,&GoogleCalendar::changed,this,&CalendarDestination::updateState);updateState();
}
QString CalendarDestination::calendarId()const{return calendars_->currentData().toString();}
bool CalendarDestination::canSave()const{return service_.calendarWritable(calendarId())&&!service_.busy();}
void CalendarDestination::updateState(){
    auto calendars=service_.calendars();
    if(calendars!=known_||calendars_->count()==0){
        auto chosen=calendarId();if(chosen.isEmpty())chosen=service_.preferredCalendar();known_=calendars;QSignalBlocker blocker(calendars_);calendars_->clear();
        int firstWritable=-1,primary=-1;
        for(const auto& value:known_){auto calendar=value.toObject();auto id=calendar.value("id").toString();auto name=calendar.value("summary").toString();if(name.isEmpty())name=id;
            auto item=calendars_->count();if(service_.calendarWritable(id)&&firstWritable<0)firstWritable=item;if(calendar.value("primary").toBool())primary=item;
            calendars_->addItem(name,id);calendars_->setItemData(item,calendar.value("accessRole").toString(),Qt::UserRole+1);
        }
        if(calendars_->count()==0)calendars_->addItem("No calendars loaded",QString());
        int index=calendars_->findData(chosen);if(index<0)index=firstWritable>=0?firstWritable:primary>=0?primary:0;calendars_->setCurrentIndex(index);
    }
    auto id=calendarId();bool owner=calendars_->currentData(Qt::UserRole+1).toString()=="owner";
    bool writable=service_.calendarWritable(id);calendars_->setEnabled(service_.connected()&&!service_.busy()&&!id.isEmpty());
    allow_->setVisible(service_.connected()&&owner&&!writable&&!id.isEmpty());allow_->setEnabled(!service_.busy());refresh_->setEnabled(service_.connected()&&!service_.busy());
    if(service_.authorizing())explanation_->setText("Approve access in your browser, then return here. Your title, date and time stay in this window.");
    else if(!service_.connected())explanation_->setText("Connect Google to load your calendars. Your draft has not been sent.");
    else if(id.isEmpty())explanation_->setText("Your calendars have not loaded. Click Refresh calendars to try again.");
    else if(writable)explanation_->setText("This event will appear in “"+calendars_->currentText()+"”.");
    else if(owner)explanation_->setText("You can view this calendar, but FocusDesk does not yet have permission to add events. Click Allow saving to this calendar and approve access in Google.");
    else explanation_->setText("This calendar is view-only in FocusDesk. Choose a calendar you own, or the dedicated FocusDesk calendar.");
    emit changed();
}
