#include "calendar_widget.h"
#include "google_setup.h"
#include "calendar_destination.h"
#include "theme.h"
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDateEdit>
#include <QDateTimeEdit>
#include <QDesktopServices>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFile>
#include <QFileDialog>
#include <QFormLayout>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPushButton>
#include <QSpinBox>
#include <QScrollArea>
#include <QTextEdit>
#include <QTimer>
#include <QUuid>
#include <QVBoxLayout>

namespace {
QLabel* label(QString text){auto l=new QLabel(text);l->setWordWrap(true);l->setTextFormat(Qt::PlainText);return l;}
QPushButton* action(QString text){auto b=new QPushButton(text);b->setMinimumHeight(34);b->setCursor(Qt::PointingHandCursor);return b;}
bool safeGoogleLink(const QUrl& u){return u.scheme()=="https"&&(u.host()=="calendar.google.com"||(u.host()=="www.google.com"&&u.path().startsWith("/calendar")));}
QDateTimeEdit* dateTime(QDateTime value){auto e=new QDateTimeEdit(value);e->setDisplayFormat("MMM d yyyy  HH:mm");e->setCalendarPopup(true);return e;}
class PreviewCredentialStore final:public CredentialStore {
public:QJsonObject read(QString&)override{return {};}
    bool write(const QJsonObject&,QString& error)override{error="Credential import is disabled in a preview render.";return false;}
    bool remove(QString&)override{return true;}
};
}
CalendarWidget::CalendarWidget(QSettings& settings,QString directory,bool preview,QWidget* parent,std::unique_ptr<GoogleCalendar> injectedService):QWidget(parent),first_(week::monday(QDate::currentDate())),preview_(preview){
    AppTheme::instance();setObjectName("calendarRoot");setAttribute(Qt::WA_StyledBackground,true);
    auto key=settings.value("google/vaultId").toString();if(key.isEmpty()){key=QUuid::createUuid().toString(QUuid::WithoutBraces);settings.setValue("google/vaultId",key);settings.sync();}
    if(preview)vault_=std::make_unique<PreviewCredentialStore>();else vault_=std::make_unique<WindowsCredentialStore>("FocusDesk/Google/"+key);
    service_=injectedService?std::move(injectedService):std::make_unique<GoogleCalendar>(settings,std::move(directory),*vault_);demo_=preview&&qApp->property("calendarDemo").toBool();if(demo_)makeDemo();
    auto root=new QVBoxLayout(this);root->setContentsMargins(12,12,12,6);root->setSpacing(8);
    auto bar=new QHBoxLayout;auto today=action("Today"),previous=action("‹"),next=action("›");previous->setAccessibleName("Previous week");next->setAccessibleName("Next week");previous->setFixedWidth(36);next->setFixedWidth(36);
    bar->addWidget(today);bar->addWidget(previous);bar->addWidget(next);month_=label({});month_->setObjectName("weekTitle");bar->addWidget(month_,1);newEvent_=action("+ New event");newEvent_->setObjectName("newBlock");bar->addWidget(newEvent_);auto toggle=action("Tasks"),settingsButton=action("Connections");bar->addWidget(toggle);bar->addWidget(settingsButton);root->addLayout(bar);
    auto content=new QHBoxLayout;content->setSpacing(10);week_=new WeekView;week_->setMinimumWidth(720);content->addWidget(week_,1);taskPanel_=new QFrame;taskPanel_->setObjectName("taskPanel");taskPanel_->setFixedWidth(248);auto tl=new QVBoxLayout(taskPanel_);tl->setContentsMargins(14,16,12,12);tl->setSpacing(12);
    auto heading=label("Google Tasks");heading->setObjectName("taskTitle");tl->addWidget(heading);lists_=new QComboBox;lists_->setAccessibleName("Google task list");tl->addWidget(lists_);enableTasks_=action("Connect Google Tasks");tl->addWidget(enableTasks_);newTask_=action("+ New task");newTask_->setObjectName("newGoogleTask");tl->addWidget(newTask_);completed_=new QCheckBox("Show completed");completed_->setChecked(settings.value("google/showCompleted",false).toBool());tl->addWidget(completed_);
    tasks_=new QListWidget;tasks_->setObjectName("googleTasksList");tasks_->setWordWrap(true);tasks_->setAccessibleName("Google tasks");tl->addWidget(tasks_,1);taskSchedule_=action("Schedule selected task");taskSchedule_->setObjectName("scheduleSelectedTask");taskFocus_=action("Focus on selected task");tl->addWidget(taskSchedule_);tl->addWidget(taskFocus_);taskHelp_=label("Select a task, then Schedule selected task to reserve time for it in Google Calendar.");taskHelp_->setObjectName("taskSchedulingHelp");tl->addWidget(taskHelp_);content->addWidget(taskPanel_);root->addLayout(content,1);status_=label({});status_->setMaximumHeight(46);root->addWidget(status_);buildConnections();
    connect(today,&QPushButton::clicked,this,[this]{setWeek(QDate::currentDate());});connect(previous,&QPushButton::clicked,this,[this]{setWeek(first_.addDays(-7));});connect(next,&QPushButton::clicked,this,[this]{setWeek(first_.addDays(7));});
    connect(settingsButton,&QPushButton::clicked,this,[this]{connections_->exec();if(service_->connected()&&!service_->busy())service_->refresh();});connect(toggle,&QPushButton::clicked,this,[this]{taskPanel_->setVisible(!taskPanel_->isVisible());});
    connect(newEvent_,&QPushButton::clicked,this,[this]{auto date=first_<=QDate::currentDate()&&first_.addDays(7)>QDate::currentDate()?QDate::currentDate():first_;createBlock(QDateTime(date,QTime(9,0)));});
    connect(week_,&WeekView::slotRequested,this,[this](QDateTime start,int minutes){if(service_->connected())createBlock(start,minutes);else status_->setText("Connect Google in Connections to create calendar blocks.");});connect(week_,&WeekView::eventActivated,this,&CalendarWidget::editEvent);connect(week_,&WeekView::taskActivated,this,[this](QJsonObject task){editTask(task);});connect(week_,&WeekView::eventMoved,this,[this](QJsonObject event,QDateTime start,QDateTime end){service_->editEvent(event,event.value("summary").toString(),start,end);});
    connect(enableTasks_,&QPushButton::clicked,this,[this]{tasksPermission_->setChecked(true);if(service_->configured()&&!service_->canUseTasks())service_->connectGoogle(service_->canSchedule(),true,service_->canEditOwnedCalendars());else if(service_->canUseTasks())QDesktopServices::openUrl(QUrl("https://console.cloud.google.com/apis/library/tasks.googleapis.com"));else connections_->exec();});connect(newTask_,&QPushButton::clicked,this,[this]{editTask({},QDate::currentDate());});connect(lists_,&QComboBox::currentIndexChanged,this,[this](int index){if(!updating_&&index>=0)service_->selectTaskList(lists_->itemData(index).toString());});
    connect(completed_,&QCheckBox::toggled,this,[this,&settings](bool checked){settings.setValue("google/showCompleted",checked);updateView();});
    connect(tasks_,&QListWidget::itemChanged,this,[this](QListWidgetItem* item){if(updating_)return;auto task=item->data(Qt::UserRole).toJsonObject();bool done=item->checkState()==Qt::Checked;QTimer::singleShot(0,this,[this,task,done]{service_->updateTask(task,{{"status",done?"completed":"needsAction"},{"completed",done?QJsonValue(QDateTime::currentDateTimeUtc().toString(Qt::ISODate)):QJsonValue(QJsonValue::Null)}});});});
    connect(tasks_,&QListWidget::itemDoubleClicked,this,[this](QListWidgetItem* item){editTask(item->data(Qt::UserRole).toJsonObject());});connect(tasks_,&QListWidget::itemSelectionChanged,this,[this]{bool selected=!selectedTask().isEmpty();taskSchedule_->setEnabled(selected&&service_->connected()&&!service_->busy());taskFocus_->setEnabled(selected&&!service_->busy());});
    connect(taskSchedule_,&QPushButton::clicked,this,[this]{auto task=selectedTask();if(!task.isEmpty())createBlock(QDateTime::currentDateTime().addSecs(3600),25,task);});connect(taskFocus_,&QPushButton::clicked,this,[this]{auto task=selectedTask();if(!task.isEmpty())emit focusRequested(task.value("title").toString());});
    connect(service_.get(),&GoogleCalendar::changed,this,&CalendarWidget::updateView);connect(service_.get(),&GoogleCalendar::authorizationRequested,this,[this](QUrl url){if(!QDesktopServices::openUrl(url)){service_->cancelAuthorization();QMessageBox::warning(this,"Cannot open browser","Configure a default browser and try connecting again.");}});
    week_->setWeek(first_);setWeek(first_);updateView();if(!preview&&service_->connected()&&!service_->busy())QTimer::singleShot(0,service_.get(),&GoogleCalendar::refresh);
}
void CalendarWidget::buildConnections(){
    connections_=new QDialog(this);connections_->setWindowTitle("Google connections");connections_->resize(650,650);auto l=new QVBoxLayout(connections_);l->setSpacing(12);l->addWidget(label("Use the guided setup to connect Calendar and Tasks. Existing Google configurations and saved connections are reused."));auto help=action("Guided Google setup");help->setObjectName("googleSetup");l->addWidget(help);connect(help,&QPushButton::clicked,this,[this]{showGoogleSetup(*service_,this);});
    scheduling_=new QCheckBox("Allow scheduling on the app-created FocusDesk calendar");scheduling_->setChecked(service_->canSchedule());tasksPermission_=new QCheckBox("Allow Google Tasks: view, create, edit, complete and delete tasks");tasksPermission_->setChecked(service_->canUseTasks());calendarEditing_=new QCheckBox("Allow creating, editing and deleting events in calendars you own");calendarEditing_->setChecked(service_->canEditOwnedCalendars());l->addWidget(scheduling_);l->addWidget(calendarEditing_);l->addWidget(tasksPermission_);
    auto auth=new QHBoxLayout;import_=action("Import Desktop OAuth JSON");connect_=action("Connect Google");disconnect_=action("Disconnect");auth->addWidget(import_);auth->addWidget(connect_);auth->addWidget(disconnect_);l->addLayout(auth);auto ops=new QHBoxLayout;refresh_=action("Refresh");cancel_=action("Cancel sign-in");create_=action("Create FocusDesk calendar");ops->addWidget(refresh_);ops->addWidget(cancel_);ops->addWidget(create_);l->addLayout(ops);
    l->addWidget(label("Calendars to display"));calendars_=new QListWidget;l->addWidget(calendars_,1);pending_=label({});l->addWidget(pending_);retry_=action("Retry pending blocks");l->addWidget(retry_);auto reset=action("Resolve uncertain calendar creation");l->addWidget(reset);auto close=new QDialogButtonBox(QDialogButtonBox::Close);l->addWidget(close);connect(close,&QDialogButtonBox::rejected,connections_,&QDialog::reject);
    connect(import_,&QPushButton::clicked,this,[this]{if(service_->configured()&&QMessageBox::question(this,"Replace configuration?","This removes the local Google connection, calendar/task cache and unsent focus blocks. Existing remote items remain.")!=QMessageBox::Yes)return;auto path=QFileDialog::getOpenFileName(this,"Import Desktop OAuth JSON",{},"JSON files (*.json)");if(path.isEmpty())return;QFile file(path);if(!file.open(QIODevice::ReadOnly)||file.size()>65536){QMessageBox::warning(this,"Cannot import","Choose a readable Desktop OAuth JSON below 64 KB.");return;}service_->importCredentials(file.readAll());});
    connect(connect_,&QPushButton::clicked,this,[this]{showGoogleSetup(*service_,this);});connect(cancel_,&QPushButton::clicked,service_.get(),&GoogleCalendar::cancelAuthorization);connect(refresh_,&QPushButton::clicked,service_.get(),&GoogleCalendar::refresh);connect(create_,&QPushButton::clicked,service_.get(),&GoogleCalendar::createFocusCalendar);connect(retry_,&QPushButton::clicked,service_.get(),&GoogleCalendar::retryPending);
    connect(disconnect_,&QPushButton::clicked,this,[this]{if(QMessageBox::question(this,"Disconnect Google?","Remove local credentials, Calendar/Tasks cache and unsent blocks, and revoke access? Remote events and tasks remain.")==QMessageBox::Yes)service_->disconnectGoogle();});
    connect(calendars_,&QListWidget::itemChanged,this,[this]{if(updating_)return;QStringList ids;for(int i=0;i<calendars_->count();++i)if(calendars_->item(i)->checkState()==Qt::Checked)ids.append(calendars_->item(i)->data(Qt::UserRole).toString());service_->selectCalendars(ids);});
    connect(reset,&QPushButton::clicked,this,[this]{if(QMessageBox::warning(this,"Check Google Calendar first","Only reset after confirming the previous FocusDesk calendar was NOT created. Resetting can allow an extra calendar.",QMessageBox::Yes|QMessageBox::Cancel,QMessageBox::Cancel)==QMessageBox::Yes)service_->resetUncertainCalendarCreation();});
}
void CalendarWidget::setWeek(QDate date){first_=week::monday(date);month_->setText(first_.toString("MMM d")+" – "+first_.addDays(6).toString("MMM d, yyyy"));week_->setWeek(first_);if(!preview_)service_->setVisibleRange(first_,first_.addDays(7));}
QJsonObject CalendarWidget::selectedTask()const{auto item=tasks_->currentItem();return item?item->data(Qt::UserRole).toJsonObject():QJsonObject();}
void CalendarWidget::updateView(){
    updating_=true;bool busy=service_->busy(),connected=service_->connected();auto previous=selectedTask().value("id").toString();status_->setText(demo_?"Sample schedule · visual preview only · events and tasks are not synced":service_->status());import_->setEnabled(!busy);connect_->setEnabled(!busy);connect_->setText(connected?"Reconnect / permissions":"Connect Google");disconnect_->setEnabled(service_->configured());refresh_->setEnabled(connected&&!busy);cancel_->setEnabled(service_->authorizing());scheduling_->setEnabled(!busy);tasksPermission_->setEnabled(!busy);calendarEditing_->setEnabled(!busy);
    create_->setEnabled(connected&&service_->canSchedule()&&!service_->hasFocusCalendar()&&!busy);retry_->setEnabled(connected&&service_->pendingCount()>0&&!busy);pending_->setText(QString("%1 pending calendar blocks. Close this dialog to return to the week.").arg(service_->pendingCount()));newEvent_->setEnabled(connected&&!busy);newTask_->setEnabled(connected&&service_->canUseTasks()&&!service_->selectedTaskList().isEmpty()&&!busy);enableTasks_->setVisible(!service_->canUseTasks()||service_->taskLists().isEmpty());enableTasks_->setText(service_->canUseTasks()?"Open Google Tasks API setup":"Connect Google Tasks");
    calendars_->setEnabled(connected&&!busy);calendars_->clear();auto selected=service_->selected();QMap<QString,QColor> colours;int ci=0;QStringList palette={"#7893e3","#8b80ce","#71bfa3","#d58c98","#d6b16a"};for(const auto& v:service_->calendars()){auto c=v.toObject();auto id=c.value("id").toString();QColor colour(c.value("backgroundColor").toString());colours[id]=colour.isValid()?colour.lighter(120):QColor(palette[ci++%palette.size()]);auto item=new QListWidgetItem(c.value("summary").toString(),calendars_);item->setData(Qt::UserRole,id);item->setFlags(item->flags()|Qt::ItemIsUserCheckable);item->setCheckState(selected.contains(id)?Qt::Checked:Qt::Unchecked);}
    lists_->clear();for(const auto& v:service_->taskLists()){auto list=v.toObject();lists_->addItem(list.value("title").toString(),list.value("id").toString());}lists_->setCurrentIndex(lists_->findData(service_->selectedTaskList()));lists_->setEnabled(connected&&service_->canUseTasks()&&!busy);
    auto displayed=demo_?demoTasks_:service_->tasks();tasks_->clear();for(const auto& v:displayed){auto t=v.toObject();bool done=t.value("status").toString()=="completed";if(done&&!completed_->isChecked())continue;auto due=week::taskDate(t);auto title=t.value("title").toString();if(due.isValid())title+="\n"+due.toString("MMM d");auto item=new QListWidgetItem(title,tasks_);item->setData(Qt::UserRole,t);item->setFlags(item->flags()|Qt::ItemIsUserCheckable);item->setCheckState(done?Qt::Checked:Qt::Unchecked);if(done){auto f=item->font();f.setStrikeOut(true);item->setFont(f);}if(t.value("id").toString()==previous)tasks_->setCurrentItem(item);}
    if(demo_){lists_->clear();lists_->addItem("My tasks · example");colours["classes"]=QColor("#7893e3");colours["work"]=QColor("#8a80ca");}tasks_->setEnabled(connected&&service_->canUseTasks()&&!busy);auto events=demo_?demoEvents_:service_->events();QJsonArray rendered;for(const auto& v:events){auto e=v.toObject();auto a=QDateTime::fromString(e.value("start").toObject().value("dateTime").toString(),Qt::ISODate).toLocalTime(),b=QDateTime::fromString(e.value("end").toObject().value("dateTime").toString(),Qt::ISODate).toLocalTime();e["editable"]=service_->editableEvent(e)&&!busy&&a.isValid()&&b.isValid()&&a.date()==b.date();rendered.append(e);}week_->setData(rendered,displayed,colours);bool hasTask=!selectedTask().isEmpty();taskSchedule_->setEnabled(hasTask&&connected&&!busy);taskFocus_->setEnabled(hasTask&&!busy&&!demo_);taskSchedule_->setToolTip(hasTask?"Choose a calendar and time for this task":"Select a task in the list first");taskHelp_->setText(!connected?"Connect Google to load your tasks.":!service_->canUseTasks()?"Click Connect Google Tasks to allow access to your task lists.":service_->taskLists().isEmpty()?"No task lists loaded. If Google Tasks API is not enabled in your Cloud project, enable it and refresh in Connections.":hasTask?"Click Schedule selected task to choose a calendar, start time and duration.":"Select a task in the list to schedule time for it.");updating_=false;
}
void CalendarWidget::createBlock(QDateTime start,int minutes,QJsonObject task){
    if(service_->busy())return;
    QDialog dialog(this);dialog.setObjectName("eventEditor");dialog.setWindowTitle(task.isEmpty()?"New event":"Schedule this task");dialog.resize(520,440);
    auto l=new QVBoxLayout(&dialog);auto form=new QFormLayout;
    auto title=new QLineEdit(task.value("title").toString());title->setObjectName("eventTitle");title->setMaxLength(160);title->setPlaceholderText("Event title");
    auto begin=dateTime(start);begin->setObjectName("eventStart");auto duration=new QSpinBox;duration->setObjectName("eventDuration");duration->setRange(1,1440);duration->setValue(minutes);duration->setSuffix(" minutes");
    form->addRow("Title",title);form->addRow("Starts",begin);form->addRow("Time to reserve",duration);l->addLayout(form);
    auto target=new CalendarDestination(*service_);l->addWidget(target);
    if(!task.isEmpty())l->addWidget(label("This reserves time for your task in Google Calendar. The task also stays in Google Tasks."));
    auto state=label({});state->setObjectName("eventSaveMessage");l->addWidget(state);
    auto buttons=new QDialogButtonBox(QDialogButtonBox::Save|QDialogButtonBox::Cancel);l->addWidget(buttons);auto save=buttons->button(QDialogButtonBox::Save);save->setObjectName("saveEvent");save->setText(task.isEmpty()?"Save event":"Schedule task");
    auto update=[target,save]{save->setEnabled(target->canSave());save->setToolTip(target->canSave()?QString():"Choose a calendar and allow saving before continuing.");};
    connect(target,&CalendarDestination::changed,&dialog,update);update();
    connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
    connect(buttons,&QDialogButtonBox::accepted,&dialog,[&,this]{
        if(title->text().trimmed().isEmpty()){state->setText("Enter an event title first.");title->setFocus();return;}
        auto id=service_->schedule(title->text(),begin->dateTime(),duration->value(),task,target->calendarId());
        if(!id.isEmpty()){setWeek(begin->date());dialog.accept();}else state->setText(service_->status());
    });
    dialog.exec();
}
void CalendarWidget::editEvent(QJsonObject event){
    QDialog dialog(this);dialog.setWindowTitle("Calendar event");dialog.resize(460,330);auto l=new QVBoxLayout(&dialog);auto title=new QLineEdit(event.value("summary").toString());auto start=QDateTime::fromString(event.value("start").toObject().value("dateTime").toString(),Qt::ISODate).toLocalTime(),end=QDateTime::fromString(event.value("end").toObject().value("dateTime").toString(),Qt::ISODate).toLocalTime();bool editable=service_->editableEvent(event)&&start.isValid()&&end.isValid()&&!service_->busy();title->setReadOnly(!editable);l->addWidget(title);QDateTimeEdit *a=nullptr,*b=nullptr;if(start.isValid()&&end.isValid()){auto f=new QFormLayout;a=dateTime(start);b=dateTime(end);a->setEnabled(editable);b->setEnabled(editable);f->addRow("Starts",a);f->addRow("Ends",b);l->addLayout(f);}else l->addWidget(label("All day · "+event.value("start").toObject().value("date").toString()));l->addWidget(label(editable?"Edit, move or resize this event. Google changes are checked before saving.":"Enable calendar editing in Connections for calendars you own, or open this event in Google Calendar."));auto actions=new QHBoxLayout;auto open=action("Open in Google Calendar");QUrl link(event.value("htmlLink").toString());open->setEnabled(safeGoogleLink(link));actions->addWidget(open);connect(open,&QPushButton::clicked,&dialog,[link]{QDesktopServices::openUrl(link);});
    if(editable){auto save=action("Save"),remove=action("Delete block");actions->addWidget(save);actions->addWidget(remove);connect(save,&QPushButton::clicked,&dialog,[&,this]{if(title->text().trimmed().isEmpty()||b->dateTime()<=a->dateTime())return;service_->editEvent(event,title->text(),a->dateTime(),b->dateTime());dialog.accept();});connect(remove,&QPushButton::clicked,&dialog,[&,this]{if(QMessageBox::question(&dialog,"Delete calendar block?","Delete this block from Google Calendar? Its linked task, if any, remains.")==QMessageBox::Yes){service_->deleteEvent(event);dialog.accept();}});}l->addLayout(actions);auto close=new QDialogButtonBox(QDialogButtonBox::Close);l->addWidget(close);connect(close,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);dialog.exec();
}
void CalendarWidget::editTask(QJsonObject task,QDate date){
    if(service_->busy())return;
    if(!service_->canUseTasks()||!service_->connected()){status_->setText("Click Connect Google Tasks to allow access to your tasks.");return;}
    bool existing=!task.value("id").toString().isEmpty();
    QDialog dialog(this);dialog.setObjectName("taskEditor");dialog.setWindowTitle(existing?"Edit task":"New task");dialog.resize(550,540);
    auto outer=new QVBoxLayout(&dialog);auto scroll=new QScrollArea;scroll->setWidgetResizable(true);scroll->setFrameShape(QFrame::NoFrame);auto content=new QWidget;content->setObjectName("taskEditorBody");auto l=new QVBoxLayout(content);scroll->setWidget(content);outer->addWidget(scroll,1);auto title=new QLineEdit(task.value("title").toString());title->setObjectName("taskTitleInput");title->setPlaceholderText("Task title");title->setMaxLength(1024);
    auto notes=new QTextEdit;notes->setObjectName("taskNotes");notes->setAcceptRichText(false);notes->setPlainText(task.value("notes").toString());notes->setPlaceholderText("Notes");notes->setMaximumHeight(85);l->addWidget(title);l->addWidget(notes);
    auto due=week::taskDate(task);auto row=new QHBoxLayout;auto hasDate=new QCheckBox("Show task on this date");hasDate->setChecked(due.isValid()||date.isValid());
    auto dateInput=new QDateEdit(due.isValid()?due:date.isValid()?date:QDate::currentDate());dateInput->setCalendarPopup(true);dateInput->setDisplayFormat("MMM d yyyy");dateInput->setEnabled(hasDate->isChecked());row->addWidget(hasDate);row->addWidget(dateInput);l->addLayout(row);connect(hasDate,&QCheckBox::toggled,dateInput,&QWidget::setEnabled);
    auto done=new QCheckBox("Completed");done->setChecked(task.value("status").toString()=="completed");done->setVisible(existing);l->addWidget(done);
    auto book=new QCheckBox("Schedule time for this task on my calendar");book->setObjectName("bookTaskTime");l->addWidget(book);
    auto booking=new QWidget;auto bl=new QVBoxLayout(booking);bl->setContentsMargins(0,0,0,0);
    auto timing=new QFormLayout;auto suggested=QDateTime(dateInput->date(),QTime(9,0));if(suggested<QDateTime::currentDateTime())suggested=QDateTime::currentDateTime().addSecs(3600);auto start=dateTime(suggested);start->setObjectName("taskBookingStart");auto minutes=new QSpinBox;minutes->setObjectName("taskBookingDuration");minutes->setRange(1,1440);minutes->setValue(25);minutes->setSuffix(" minutes");timing->addRow("Starts",start);timing->addRow("Time to reserve",minutes);bl->addLayout(timing);
    auto destination=new CalendarDestination(*service_);bl->addWidget(destination);bl->addWidget(label("Your task is saved in Google Tasks. Its reserved time appears as an event in the calendar you choose."));l->addWidget(booking);booking->hide();
    auto state=label({});state->setObjectName("taskSaveMessage");outer->addWidget(state);auto buttons=new QDialogButtonBox(QDialogButtonBox::Save|QDialogButtonBox::Cancel);outer->addWidget(buttons);auto save=buttons->button(QDialogButtonBox::Save);save->setObjectName("saveTask");
    QJsonObject savedTask;bool submitting=false;
    auto update=[&,this]{save->setEnabled(!service_->busy()&&(!book->isChecked()||destination->canSave()));save->setText(savedTask.isEmpty()?(book->isChecked()?"Save task and schedule":"Save task"):(book->isChecked()?"Schedule saved task":"Done (task saved)"));buttons->button(QDialogButtonBox::Cancel)->setEnabled(!(submitting&&service_->busy()));};
    connect(book,&QCheckBox::toggled,&dialog,[&](bool checked){booking->setVisible(checked);update();if(checked)QTimer::singleShot(0,scroll,[scroll,booking]{scroll->ensureWidgetVisible(booking);});});connect(destination,&CalendarDestination::changed,&dialog,update);
    connect(service_.get(),&GoogleCalendar::changed,&dialog,[&,this]{state->setText(service_->status());update();});
    auto scheduleSaved=[&,this]{
        auto id=service_->schedule(savedTask.value("title").toString().left(160),start->dateTime(),minutes->value(),savedTask,destination->calendarId());
        if(!id.isEmpty()){setWeek(start->date());dialog.accept();}else {state->setText("Your task was saved, but its calendar booking was not sent. "+service_->status());title->setReadOnly(true);notes->setReadOnly(true);hasDate->setEnabled(false);dateInput->setEnabled(false);done->setEnabled(false);update();}
    };
    connect(service_.get(),&GoogleCalendar::taskSaved,&dialog,[&,this](QJsonObject saved){
        if(!submitting)return;submitting=false;savedTask=saved;
        if(!book->isChecked())dialog.accept();else QTimer::singleShot(0,&dialog,scheduleSaved);
    });
    connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
    connect(buttons,&QDialogButtonBox::accepted,&dialog,[&,this]{
        if(title->text().trimmed().isEmpty()){state->setText("Enter a task title first.");scroll->ensureWidgetVisible(title);title->setFocus();return;}
        if(!savedTask.isEmpty()){if(book->isChecked())scheduleSaved();else dialog.accept();return;}
        submitting=true;auto chosen=hasDate->isChecked()?dateInput->date():QDate();
        if(!existing)service_->createTask(title->text(),notes->toPlainText(),chosen);
        else {auto patch=google::taskPayload(title->text(),notes->toPlainText(),chosen);bool complete=done->isChecked();patch["status"]=complete?"completed":"needsAction";patch["completed"]=complete?QJsonValue(QDateTime::currentDateTimeUtc().toString(Qt::ISODate)):QJsonValue(QJsonValue::Null);service_->updateTask(task,patch);}
    });
    if(existing){auto remove=buttons->addButton("Delete task",QDialogButtonBox::DestructiveRole);connect(remove,&QPushButton::clicked,&dialog,[&,this]{if(QMessageBox::question(&dialog,"Delete Google Task?","Delete this task from Google Tasks? Existing calendar bookings remain.")==QMessageBox::Yes){service_->deleteTask(task);dialog.accept();}});}
    update();dialog.exec();
}
void CalendarWidget::makeDemo(){
    auto add=[this](int day,QString title,QTime start,QTime end,QString calendar){auto date=first_.addDays(day);demoEvents_.append(QJsonObject{{"id",QString::number(demoEvents_.size())},{"calendarId",calendar},{"summary",title},{"start",QJsonObject{{"dateTime",QDateTime(date,start).toString(Qt::ISODate)}}},{"end",QJsonObject{{"dateTime",QDateTime(date,end).toString(Qt::ISODate)}}}});};add(0,"Application analysis and design 2",QTime(17,45),QTime(21,0),"classes");add(1,"Project management",QTime(17,45),QTime(21,0),"classes");add(2,"Application analysis and design 2",QTime(17,45),QTime(21,0),"classes");add(3,"LeetCode C++ and Quant development",QTime(11,0),QTime(14,0),"work");add(3,"Lunch and errands",QTime(14,0),QTime(15,0),"work");add(3,"Work block: Engineering and Systems",QTime(15,0),QTime(17,45),"work");add(3,"Business models",QTime(17,45),QTime(21,0),"classes");add(3,"Applications and daily wrap-up",QTime(21,30),QTime(23,45),"work");add(4,"Mathematics",QTime(17,45),QTime(21,0),"classes");demoTasks_.append(QJsonObject{{"id","example-task"},{"listId","example-list"},{"title","Interactive Brokers"},{"status","needsAction"},{"due",first_.addDays(2).toString(Qt::ISODate)+"T00:00:00.000Z"}});
}
