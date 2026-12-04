#include "activity_widget.h"
#include "theme.h"
#include <QtCharts/QChartView>
#include <QtCharts/QPieSeries>
#include <QtCharts/QPieSlice>
#include <QtCharts/QHorizontalBarSeries>
#include <QtCharts/QBarSet>
#include <QtCharts/QBarSeries>
#include <QtCharts/QBarCategoryAxis>
#include <QtCharts/QValueAxis>
#include <QtCharts/QLegend>
#include <QComboBox>
#include <QDateEdit>
#include <QSpinBox>
#include <QLabel>
#include <QPushButton>
#include <QTableView>
#include <QStandardItemModel>
#include <QStyledItemDelegate>
#include <QHeaderView>
#include <QScrollArea>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QFileDialog>
#include <QSignalBlocker>
#include <QTimer>
#include <QPainter>
#include <QMouseEvent>
#include <QHelpEvent>
#include <QToolTip>
#include <QCursor>
#include <QShowEvent>
#include <QFileInfo>
#include <QDir>
#include <QMap>
using namespace focusdesk;
namespace{
QLabel* text(QString value,QString object={}){auto label=new QLabel(value);label->setTextFormat(Qt::PlainText);label->setWordWrap(true);label->setObjectName(object);return label;}
QFrame* card(QVBoxLayout*& layout){auto frame=new QFrame;frame->setObjectName("card");layout=new QVBoxLayout(frame);layout->setContentsMargins(20,18,20,18);layout->setSpacing(12);return frame;}
QString human(qint64 ms){if(ms<60000)return QString("%1 s").arg(ms/1000);return QString("%1 h %2 min").arg(ms/3600000).arg((ms/60000)%60);}
class CategoryDelegate final:public QStyledItemDelegate{
public:CategoryDelegate(Controller& controller,QObject* parent):QStyledItemDelegate(parent),c_(controller){}
    QWidget* createEditor(QWidget* parent,const QStyleOptionViewItem&,const QModelIndex& index)const override{
        if(!index.flags().testFlag(Qt::ItemIsEditable))return nullptr;
        auto box=new QComboBox(parent);box->addItem("Uncategorized",qint64(0));for(const auto& cat:c_.rules().categories)box->addItem(cat.name,cat.id);
        connect(box,&QComboBox::activated,box,[this,box]{auto self=const_cast<CategoryDelegate*>(this);emit self->commitData(box);emit self->closeEditor(box);});return box;
    }
    void setEditorData(QWidget* editor,const QModelIndex& index)const override{auto box=qobject_cast<QComboBox*>(editor);QSignalBlocker blocker(box);box->setCurrentIndex(box->findData(index.data(Qt::UserRole).toLongLong()));}
    void setModelData(QWidget* editor,QAbstractItemModel*,const QModelIndex& index)const override{auto box=qobject_cast<QComboBox*>(editor);c_.assignCategory(index.data(Qt::UserRole+1).toString(),index.data(Qt::UserRole+2).toString(),box->currentData().toLongLong());}
private:Controller& c_;
};
}
class HeatmapCanvas final:public QWidget{
public:
    int year=QDate::currentDate().year();QMap<QDate,qint64> days;QVector<QPair<QRectF,QDate>> cells;
    HeatmapCanvas(){setMinimumHeight(140);setMouseTracking(true);setObjectName("productiveHeatmap");}
    void paintEvent(QPaintEvent*)override{
        QPainter p(this);p.setRenderHint(QPainter::Antialiasing);const auto& palette=AppTheme::instance().colors();p.fillRect(rect(),palette.surface);cells.clear();
        QDate first(year,1,1),last(year,12,31),monday=first.addDays(1-first.dayOfWeek());int columns=(monday.daysTo(last)/7)+1;double size=std::min(16.0,(width()-58.0)/columns-3);size=std::max(6.0,size);qint64 maximum=0;for(auto value:days)maximum=std::max(maximum,value);
        p.setPen(palette.muted);p.drawText(0,42,"M");p.drawText(0,42+2*(size+3),"W");p.drawText(0,42+4*(size+3),"F");
        int previousMonth=0;
        for(auto date=first;date<=last;date=date.addDays(1)){int column=monday.daysTo(date)/7,row=date.dayOfWeek()-1;QRectF cell(30+column*(size+3),28+row*(size+3),size,size);auto ms=days.value(date);QColor colour=palette.hover;
            if(ms>0){double intensity=maximum>0?std::clamp(double(ms)/maximum,0.12,1.0):0;colour=palette.accent;colour.setAlphaF(0.25+0.75*intensity);}
            p.setPen(Qt::NoPen);p.setBrush(colour);p.drawRoundedRect(cell,3,3);cells.append({cell,date});
            if(date.month()!=previousMonth){p.setPen(palette.muted);p.drawText(QPointF(cell.left(),16),date.toString("MMM"));previousMonth=date.month();}
        }
    }
    bool event(QEvent* event)override{if(event->type()==QEvent::ToolTip){auto help=static_cast<QHelpEvent*>(event);for(const auto& cell:cells)if(cell.first.contains(help->pos())){QToolTip::showText(help->globalPos(),cell.second.toString("yyyy-MM-dd")+" · "+human(days.value(cell.second))+" productive",this);return true;}QToolTip::hideText();return true;}return QWidget::event(event);}
};
class DayTimeline final:public QWidget{
public:
    QDate day=QDate::currentDate();QVector<QPair<qint64,qint64>> spans;QVector<qint64> interruptions;QVector<Intervention> interventions;
    DayTimeline(){setMinimumHeight(135);setObjectName("interruptionTimeline");}
    double x(qint64 time)const{auto a=day.startOfDay().toMSecsSinceEpoch(),b=day.addDays(1).startOfDay().toMSecsSinceEpoch();return 22+(width()-44)*double(time-a)/(b-a);}
    void paintEvent(QPaintEvent*)override{QPainter p(this);const auto& c=AppTheme::instance().colors();p.fillRect(rect(),c.surface);p.setBrush(c.hover);p.setPen(Qt::NoPen);p.drawRoundedRect(22,38,width()-44,36,5,5);
        p.setBrush(c.accent);for(const auto& span:spans)p.drawRect(QRectF(x(span.first),38,std::max(2.0,x(span.second)-x(span.first)),36));p.setPen(QPen(QColor("#f16d75"),2));for(auto timestamp:interruptions)p.drawLine(QPointF(x(timestamp),28),QPointF(x(timestamp),84));
        for(const auto& event:interventions){auto at=x(event.time);p.setPen(QPen(event.outcome=="denied"?QColor("#e9ae61"):QColor("#f16d75"),2));p.drawLine(QPointF(at,20),QPointF(at,84));p.setBrush(event.outcome=="denied"?QColor("#e9ae61"):QColor("#f16d75"));p.drawPolygon(QPolygonF{QPointF(at-5,16),QPointF(at+5,16),QPointF(at,24)});}
        p.setPen(c.muted);for(int hour=0;hour<=24;hour+=3){double at=22+(width()-44)*hour/24.0;p.drawText(QRectF(at-20,90,40,22),Qt::AlignCenter,QString("%1:00").arg(hour,2,10,QChar('0')));}
    }
    bool event(QEvent* event)override{if(event->type()==QEvent::ToolTip){auto help=static_cast<QHelpEvent*>(event);for(const auto& audit:interventions)if(qAbs(help->pos().x()-x(audit.time))<5){QToolTip::showText(help->globalPos(),QDateTime::fromMSecsSinceEpoch(audit.time).toString("HH:mm:ss")+" · Strict Mode · "+QString(audit.action=="close"?"Close":audit.action=="block"?"Block":"Minimize")+" · "+QString(audit.outcome=="denied"?"Denied":"Requested")+"\n"+audit.key,this);return true;}for(auto timestamp:interruptions)if(qAbs(help->pos().x()-x(timestamp))<5){QToolTip::showText(help->globalPos(),"Distraction detected: "+QDateTime::fromMSecsSinceEpoch(timestamp).toString("yyyy-MM-dd HH:mm:ss"),this);return true;}for(auto span:spans)if(help->pos().x()>=x(span.first)&&help->pos().x()<=x(span.second)){QToolTip::showText(help->globalPos(),"Deep focus: "+QDateTime::fromMSecsSinceEpoch(span.first).toString("HH:mm:ss")+" – "+QDateTime::fromMSecsSinceEpoch(span.second).toString("HH:mm:ss"),this);return true;}QToolTip::hideText();return true;}return QWidget::event(event);}
};
ActivityWidget::ActivityWidget(Controller& controller,QWidget* parent):QWidget(parent),c_(controller){
    setObjectName("activityDashboard");auto outer=new QVBoxLayout(this);outer->setContentsMargins(0,0,0,0);auto scroll=new QScrollArea;scroll->setWidgetResizable(true);scroll->setFrameShape(QFrame::NoFrame);auto body=new QWidget;body->setObjectName("shell");scroll->setWidget(body);outer->addWidget(scroll);auto layout=new QVBoxLayout(body);layout->setContentsMargins(30,24,30,24);layout->setSpacing(18);
    layout->addWidget(text("Your activity, in perspective","pageTitle"));auto controls=new QHBoxLayout;period_=new QComboBox;period_->setObjectName("activityPeriod");period_->addItems({"Today","Yesterday","Last 7 days","This month"});category_=new QComboBox;category_->setObjectName("activityCategoryFilter");controls->addWidget(period_);controls->addWidget(category_,1);auto refreshButton=new QPushButton("Refresh");controls->addWidget(refreshButton);layout->addLayout(controls);
    summary_=text("Cargando actividad…","sectionTitle");summary_->setObjectName("activitySummary");layout->addWidget(summary_);
    auto graphs=new QHBoxLayout;QVBoxLayout *left,*right;auto lc=card(left),rc=card(right);left->addWidget(text("Time by category","sectionTitle"));right->addWidget(text("Top 5 applications","sectionTitle"));categoryChart_=new QChartView;categoryChart_->setObjectName("categoryChart");appsChart_=new QChartView;appsChart_->setObjectName("topAppsChart");for(auto view:{categoryChart_,appsChart_}){view->setFixedHeight(280);view->setFrameShape(QFrame::NoFrame);view->setRenderHint(QPainter::Antialiasing);}left->addWidget(categoryChart_);right->addWidget(appsChart_);graphs->addWidget(lc,1);graphs->addWidget(rc,1);layout->addLayout(graphs);
    QVBoxLayout* trendLayout;auto trendCard=card(trendLayout);trendLayout->addWidget(text("Trends compared with the previous period","sectionTitle"));trends_=text("Calculating comparison…","muted");trends_->setObjectName("activityTrends");trendLayout->addWidget(trends_);trendChart_=new QChartView;trendChart_->setObjectName("comparisonChart");trendChart_->setFixedHeight(190);trendChart_->setFrameShape(QFrame::NoFrame);trendChart_->setRenderHint(QPainter::Antialiasing);trendLayout->addWidget(trendChart_);layout->addWidget(trendCard);
    QVBoxLayout* hl;auto hc=card(hl);auto hr=new QHBoxLayout;hr->addWidget(text("Estimated productive consistency","sectionTitle"),1);year_=new QSpinBox;year_->setObjectName("heatmapYear");year_->setRange(2000,2100);year_->setValue(QDate::currentDate().year());hr->addWidget(year_);hl->addLayout(hr);heatmap_=new HeatmapCanvas;hl->addWidget(heatmap_);hl->addWidget(text("Each cell is a day. A stronger color means more productive time. The yearly heatmap is independent of the category filter.","muted"));layout->addWidget(hc);
    QVBoxLayout* tl;auto tc=card(tl);auto tr=new QHBoxLayout;tr->addWidget(text("Focus and interruptions · 24 hours","sectionTitle"),1);day_=new QDateEdit(QDate::currentDate());day_->setCalendarPopup(true);day_->setObjectName("timelineDay");day_->setDisplayFormat("yyyy-MM-dd");tr->addWidget(day_);tl->addLayout(tr);timeline_=new DayTimeline;tl->addWidget(timeline_);tl->addWidget(text("Green: timer sessions of at least 10 minutes, excluding pauses. Red: transitions to restricted windows, including title-rule matches. A timer block does not prove productive work.","muted"));layout->addWidget(tc);
    QVBoxLayout* al;auto ac=card(al);al->addWidget(text("Applications and categories","sectionTitle"));al->addWidget(text("Double-click an application category to edit it. Timers never override activity categories. Productive time is an estimate based on your categories.","muted"));apps_=new QTableView;apps_->setObjectName("activityAppsTable");appModel_=new QStandardItemModel(this);apps_->setModel(appModel_);apps_->setItemDelegateForColumn(1,new CategoryDelegate(c_,apps_));apps_->setFixedHeight(280);apps_->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);apps_->verticalHeader()->hide();apps_->setAlternatingRowColors(true);apps_->setEditTriggers(QAbstractItemView::DoubleClicked|QAbstractItemView::EditKeyPressed);al->addWidget(apps_);layout->addWidget(ac);
    QVBoxLayout* dl;auto dc=card(dl);auto dr=new QHBoxLayout;dr->addWidget(text("Detailed breakdown","sectionTitle"),1);detailMode_=new QComboBox;detailMode_->setObjectName("activityDetailMode");detailMode_->addItems({"All recorded activity","Observed apps only"});dr->addWidget(detailMode_);export_=new QPushButton("Export to CSV");export_->setObjectName("exportActivityCsv");dr->addWidget(export_);dl->addLayout(dr);details_=new QTableView;details_->setObjectName("activityDetailTable");detailModel_=new QStandardItemModel(this);details_->setModel(detailModel_);details_->setItemDelegateForColumn(4,new CategoryDelegate(c_,details_));details_->setFixedHeight(390);details_->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);details_->verticalHeader()->hide();details_->setAlternatingRowColors(true);details_->setEditTriggers(QAbstractItemView::DoubleClicked|QAbstractItemView::EditKeyPressed);dl->addWidget(details_);auto pager=new QHBoxLayout;previous_=new QPushButton("Previous");next_=new QPushButton("Next");pageLabel_=text("");pager->addWidget(previous_);pager->addWidget(pageLabel_,1);pager->addWidget(next_);dl->addLayout(pager);layout->addWidget(dc);status_=text("Charts exclude idle time and avoid counting focus time twice. Exports include the entire filtered period, not just the visible page.","muted");status_->setObjectName("activityStatus");layout->addWidget(status_);
    debounce_=new QTimer(this);debounce_->setSingleShot(true);debounce_->setInterval(200);connect(debounce_,&QTimer::timeout,this,[this]{refresh();});
    auto filters=[this]{page_=0;debounce_->start();};connect(detailMode_,&QComboBox::currentIndexChanged,this,filters);connect(period_,&QComboBox::currentIndexChanged,this,filters);connect(category_,&QComboBox::currentIndexChanged,this,filters);connect(day_,&QDateEdit::dateChanged,this,filters);connect(refreshButton,&QPushButton::clicked,this,[this]{refresh();c_.loadHeatmap(year_->value());});connect(year_,&QSpinBox::valueChanged,this,[this](int year){c_.loadHeatmap(year);});
    connect(previous_,&QPushButton::clicked,this,[this]{if(page_>0){--page_;refresh();}});connect(next_,&QPushButton::clicked,this,[this]{++page_;refresh();});connect(export_,&QPushButton::clicked,this,[this]{auto path=QFileDialog::getSaveFileName(this,"Export activity",QDir::homePath()+"/focusdesk-activity.csv","CSV (*.csv)");if(!path.isEmpty()){status_->setText("Exporting in the background…");c_.exportActivity(path,query());}});
    connect(&c_,&Controller::activityReport,this,&ActivityWidget::apply);connect(&c_,&Controller::heatmapLoaded,this,[this](HeatmapData data){if(data.year!=year_->value())return;heatmap_->year=data.year;heatmap_->days.clear();for(const auto& day:data.days)heatmap_->days.insert(day.first,day.second);heatmap_->update();});connect(&c_,&Controller::reportError,status_,&QLabel::setText);connect(&c_,&Controller::notice,this,[this](QString title,QString message){if(title=="Export complete")status_->setText(message);});connect(&c_,&Controller::rulesChanged,this,[this]{categoriesChanged();if(isVisible()){refresh(true);c_.loadHeatmap(year_->value());}});connect(&c_,&Controller::activityChanged,this,[this]{if(isVisible())debounce_->start();});connect(&c_,&Controller::storageReady,this,[this]{categoriesChanged();if(isVisible())debounce_->start();});connect(&AppTheme::instance(),&AppTheme::changed,this,[this]{charts();heatmap_->update();timeline_->update();});
    auto timer=new QTimer(this);connect(timer,&QTimer::timeout,this,[this]{if(isVisible())refresh();});timer->start(15000);categoriesChanged();charts();
}
void ActivityWidget::showEvent(QShowEvent* event){QWidget::showEvent(event);if(c_.ready()){refresh();c_.loadHeatmap(year_->value());}}
void ActivityWidget::categoriesChanged(){auto current=category_->currentData();QSignalBlocker blocker(category_);category_->clear();category_->addItem("All categories",qint64(-1));category_->addItem("Uncategorized",qint64(0));for(const auto& cat:c_.rules().categories)category_->addItem(cat.name,cat.id);auto selected=category_->findData(current);category_->setCurrentIndex(selected<0?0:selected);}
ReportQuery ActivityWidget::query()const{
    auto today=QDate::currentDate(),first=today,last=today.addDays(1),previous=today.addDays(-1);
    if(period_->currentIndex()==1){first=today.addDays(-1);last=today;previous=first.addDays(-1);}else if(period_->currentIndex()==2){first=today.addDays(-6);previous=first.addDays(-7);}else if(period_->currentIndex()==3){first=QDate(today.year(),today.month(),1);last=first.addMonths(1);previous=first.addMonths(-1);}
    return {first.startOfDay().toMSecsSinceEpoch(),last.startOfDay().toMSecsSinceEpoch(),category_->currentData().toLongLong(),day_->date(),revision_,page_,detailMode_->currentIndex()==1,previous.startOfDay().toMSecsSinceEpoch(),first.startOfDay().toMSecsSinceEpoch()};
}
void ActivityWidget::refresh(bool resetPage){if(!c_.ready())return;if(resetPage)page_=0;++revision_;auto value=query();{QSignalBlocker blocker(day_);day_->setMinimumDate(QDateTime::fromMSecsSinceEpoch(value.start).date());day_->setMaximumDate(std::min(QDate::currentDate(),QDateTime::fromMSecsSinceEpoch(value.end-1).date()));}value.day=day_->date();export_->setEnabled(false);status_->setText("Loading the selected period…");c_.loadActivity(value);}
void ActivityWidget::apply(ActivityReport report){if(report.query.revision!=revision_)return;report_=std::move(report);summary_->setText("Observed apps: "+human(report_.observed)+"   ·   Manual time: "+human(report_.manual)+"\nSession time: "+human(report_.session)+"   ·   Estimated productive: "+human(report_.productive));charts();timeline_->day=report_.query.day;timeline_->spans=report_.focusSpans;timeline_->interruptions=report_.interruptions;timeline_->interventions=report_.interventions;timeline_->update();
    auto delta=[](qint64 now,qint64 previous){if(previous==0)return now==0?QString("0 %"):QString("New (previous baseline = 0)");auto value=100.0*double(now-previous)/previous;return (value>0?"+":"")+QString::number(value,'f',1)+" %";};
    trends_->setText("Productive: "+human(report_.productive)+" (previous: "+human(report_.previousProductive)+"; Δ "+delta(report_.productive,report_.previousProductive)+")   ·   Restricted: "+human(report_.restricted)+" (previous: "+human(report_.previousRestricted)+"; Δ "+delta(report_.restricted,report_.previousRestricted)+")\nTop distraction by increase in time: "+(report_.topDistraction.isEmpty()?QString("no increases"):report_.topDistraction+" · +"+human(report_.topGrowth)));
    appModel_->clear();appModel_->setHorizontalHeaderLabels({"Application / executable","Category","Duration","Source"});
    auto categoryName=[this](qint64 id){if(!id)return QString("Uncategorized");for(const auto& cat:c_.rules().categories)if(cat.id==id)return cat.name;return QString("Category");};
    auto categoryItem=[&](QString key,QString name,qint64 id,QString origin){auto item=new QStandardItem(categoryName(id));item->setData(id,Qt::UserRole);item->setData(key,Qt::UserRole+1);item->setData(name,Qt::UserRole+2);item->setEditable(origin=="Activity"&&!key.startsWith("focusdesk:")&&!key.startsWith("manual:"));item->setToolTip(item->isEditable()?"Double-click to change category":"This record has a window-title or manual category override");return item;};
    for(const auto& app:report_.apps){auto a=new QStandardItem(app.name);a->setToolTip(app.key);auto d=new QStandardItem(duration(app.elapsed));auto o=new QStandardItem(app.origin);a->setEditable(false);d->setEditable(false);o->setEditable(false);appModel_->appendRow({a,categoryItem(app.key,app.name,app.categoryId,app.origin),d,o});}
    detailModel_->clear();detailModel_->setHorizontalHeaderLabels({"Date","Start","End","Executable","Category","Duration (s)","Source"});for(const auto& row:report_.rows){auto start=QDateTime::fromMSecsSinceEpoch(row.start),end=QDateTime::fromMSecsSinceEpoch(row.end);QList<QStandardItem*> items;for(auto value:{start.date().toString(Qt::ISODate),start.toString("HH:mm:ss"),end.toString("HH:mm:ss"),(row.key.startsWith("focusdesk:")||row.key.startsWith("manual:"))?row.name:QFileInfo(row.key).fileName()}){auto item=new QStandardItem(value);item->setEditable(false);items<<item;}items<<categoryItem(row.key,row.name,row.categoryId,row.origin);for(auto value:{QString::number(row.elapsed/1000.0,'f',3),row.origin}){auto item=new QStandardItem(value);item->setEditable(false);items<<item;}detailModel_->appendRow(items);}
    auto pages=std::max<qint64>(1,(report_.rowCount+199)/200);previous_->setEnabled(page_>0);next_->setEnabled((page_+1)*200<report_.rowCount);pageLabel_->setText(QString("Page %1 of %2 · %3 intervals").arg(page_+1).arg(pages).arg(report_.rowCount));export_->setEnabled(true);status_->setText("Charts reflect recorded categories. Session time is shown separately and ignores category filters. CSV includes every row in the selected view and filter, with local times and UTC offsets.");
}
void ActivityWidget::charts(){
    const auto& palette=AppTheme::instance().colors();auto make=[&](QChartView* view){view->setBackgroundBrush(palette.surface);auto chart=new QChart;chart->setTheme(AppTheme::instance().dark()?QChart::ChartThemeDark:QChart::ChartThemeLight);chart->setBackgroundBrush(palette.surface);chart->setBackgroundRoundness(0);chart->setTitleBrush(palette.text);chart->setMargins(QMargins(8,8,8,8));auto old=view->chart();view->setChart(chart);delete old;return chart;};
    auto comparison=make(trendChart_);auto series=new QBarSeries;auto current=new QBarSet("Current"),previous=new QBarSet("Previous");*current<<report_.productive/3600000.0<<report_.restricted/3600000.0;*previous<<report_.previousProductive/3600000.0<<report_.previousRestricted/3600000.0;current->setColor(palette.accent);previous->setColor(QColor("#7f9cbf"));series->append(current);series->append(previous);comparison->addSeries(series);auto categories=new QBarCategoryAxis;categories->append({"Productive","Restricted"});comparison->addAxis(categories,Qt::AlignBottom);series->attachAxis(categories);auto hours=new QValueAxis;hours->setTitleText("Hours");hours->setRange(0,std::max(1.0,std::max({report_.productive,report_.restricted,report_.previousProductive,report_.previousRestricted})/3600000.0*1.1));comparison->addAxis(hours,Qt::AlignLeft);series->attachAxis(hours);comparison->legend()->setAlignment(Qt::AlignBottom);
    auto chart=make(categoryChart_);auto pie=new QPieSeries;pie->setHoleSize(.5);for(const auto& category:report_.categories){auto slice=pie->append(category.name,category.elapsed/60000.0);QColor colour=category.categoryId==1?palette.accent:category.categoryId==2?QColor("#7f9cbf"):QColor::fromHsv(int(category.categoryId*67)%360,120,200);for(const auto& rule:c_.rules().categories)if(rule.id==category.categoryId&&rule.isRestricted)colour=QColor("#f07b83");slice->setColor(colour);connect(slice,&QPieSlice::hovered,this,[slice,category](bool hover){slice->setExploded(hover);if(hover)QToolTip::showText(QCursor::pos(),category.name+" · "+human(category.elapsed));else QToolTip::hideText();});connect(slice,&QPieSlice::clicked,this,[this,category]{auto index=category_->findData(category.categoryId);if(index>=0)category_->setCurrentIndex(index);});}chart->addSeries(pie);chart->legend()->setAlignment(Qt::AlignRight);if(report_.categories.isEmpty())chart->setTitle("No activity in this period");
    auto top=make(appsChart_);QMap<QString,ReportGroup> grouped;for(const auto& app:report_.apps)if(!app.key.startsWith("focusdesk:")&&!app.key.startsWith("manual:")){auto& entry=grouped[app.key];entry.key=app.key;entry.name=app.name;entry.elapsed+=app.elapsed;}QVector<ReportGroup> apps;for(const auto& app:grouped)apps<<app;std::sort(apps.begin(),apps.end(),[](const auto&a,const auto&b){return a.elapsed>b.elapsed;});if(apps.size()>5)apps.resize(5);std::reverse(apps.begin(),apps.end());auto bars=new QHorizontalBarSeries;auto set=new QBarSet("Minutes");set->setColor(palette.accent);QStringList names;for(const auto& app:apps){*set<<app.elapsed/60000.0;names<<app.name;}bars->append(set);top->addSeries(bars);auto axis=new QBarCategoryAxis;axis->append(names);axis->setReverse(false);top->addAxis(axis,Qt::AlignLeft);bars->attachAxis(axis);auto values=new QValueAxis;values->setRange(0,apps.isEmpty()?1:std::max(1.0,apps.last().elapsed/60000.0*1.12));values->setTitleText("Minutes");top->addAxis(values,Qt::AlignBottom);bars->attachAxis(values);top->legend()->hide();connect(set,&QBarSet::hovered,this,[apps](bool hover,int index){if(hover&&index>=0&&index<apps.size())QToolTip::showText(QCursor::pos(),apps[index].name+" · "+human(apps[index].elapsed));else QToolTip::hideText();});if(apps.isEmpty())top->setTitle("No applications recorded");
}
