#include "repository.h"
#include <QSqlQuery>
#include <QSqlError>
#include <QDateTime>
#include <QFileInfo>
#include <QSaveFile>
#include <QTextStream>
#include <algorithm>
#include <QMap>
#include <QScopeGuard>
using namespace focusdesk;
namespace {
struct Span{qint64 start,end,elapsed;};
QString quoteCsv(QString value){if(!value.isEmpty()&&QString("=+-@\t\r\n").contains(value.front()))value.prepend('\'');value.replace('"',"\"\"");return '"'+value+'"';}
QString selection(const ReportQuery& q){return q.category<0?QString():" WHERE category_id="+QString::number(q.category);}
}
bool LocalRepository::buildReportRows(qint64 start,qint64 end,const QString& table,bool overlay){
    if(!db_.isOpen()||end<=start||end-start>370LL*86400000)return false;
    auto cacheKey=QString::number(start)+":"+QString::number(end)+":"+QString::number(overlay);
    if(reportCache_.value(table)==cacheKey)return true;
    QSqlQuery setup(db_);
    if(!setup.exec("CREATE TEMP TABLE IF NOT EXISTS "+table+" (start INTEGER,end INTEGER,elapsed INTEGER,app_key TEXT,name TEXT,category_id INTEGER,category TEXT,origin TEXT,day TEXT,productive INTEGER,restricted INTEGER)"))return false;
    if(!setup.exec("DELETE FROM "+table))return false;
    if(!db_.transaction())return false;auto rollback=qScopeGuard([this]{db_.rollback();});
    QSqlQuery insert(db_);insert.prepare("INSERT INTO "+table+" VALUES(?,?,?,?,?,?,?,?,?,?,?)");
    auto add=[&](qint64 a,qint64 b,qint64 elapsed,QString key,QString name,qint64 categoryId,QString category,QString origin,bool productive,bool restricted=false){
        if(b<=a||elapsed<=0)return true;auto original=a;auto length=b-a;
        while(a<b){auto date=QDateTime::fromMSecsSinceEpoch(a).date();auto edge=std::min(b,date.addDays(1).startOfDay().toMSecsSinceEpoch());if(edge<=a)return false;
            auto ms=elapsed*(edge-original)/length-elapsed*(a-original)/length;
            insert.bindValue(0,a);insert.bindValue(1,edge);insert.bindValue(2,ms);insert.bindValue(3,key);insert.bindValue(4,name);insert.bindValue(5,categoryId);insert.bindValue(6,category);insert.bindValue(7,origin);insert.bindValue(8,date.toString(Qt::ISODate));insert.bindValue(9,productive?1:0);insert.bindValue(10,restricted?1:0);if(!insert.exec())return false;a=edge;}
        return true;
    };
    QSqlQuery q(db_);
    q.prepare("SELECT a.start,a.end,a.elapsed,p.key,p.name,COALESCE(c.id,0),COALESCE(c.name,'Uncategorized'),COALESCE(c.is_productive,0),COALESCE(c.is_restricted,0),a.source,COALESCE(a.category_override,0) FROM activity a LEFT JOIN apps p ON p.key=a.app_key LEFT JOIN app_rules r ON r.app_key=a.app_key LEFT JOIN categories c ON c.id=COALESCE(a.category_override,r.category_id) WHERE a.end>? AND a.start<? AND a.state='active' ORDER BY a.start,a.id");q.addBindValue(start);q.addBindValue(end);if(!q.exec())return false;
    while(q.next()){
        bool manual=q.value(9).toString()=="manual_idle";if(!overlay&&manual)continue;
        auto from=q.value(0).toLongLong(),to=q.value(1).toLongLong();auto a=std::max(from,start),b=std::min(to,end);if(to<=from||b<=a)continue;
        auto ms=q.value(2).toLongLong()*(b-from)/(to-from)-q.value(2).toLongLong()*(a-from)/(to-from);
        auto origin=manual?QString("Assigned idle time"):q.value(10).toLongLong()>0?QString("Window title rule"):QString("Activity");
        if(!add(a,b,ms,q.value(3).toString(),q.value(4).toString(),q.value(5).toLongLong(),q.value(6).toString(),origin,q.value(7).toBool()&&!q.value(8).toBool(),q.value(8).toBool()))return false;
    }q.finish();
    if(!db_.commit())return false;rollback.dismiss();reportCache_.insert(table,cacheKey);return true;
}
void LocalRepository::loadActivity(ReportQuery query){
    if(!buildReportRows(query.start,query.end,"report_rows")){emit reportError("Could not query the activity period.");return;}
    ActivityReport result;result.query=query;QSqlQuery q(db_);auto where=selection(query);
    if(!q.exec("SELECT category_id,category,SUM(elapsed) FROM report_rows"+where+" GROUP BY category_id,category ORDER BY SUM(elapsed) DESC")){emit reportError(q.lastError().text());return;}
    while(q.next())result.categories.append({{},q.value(1).toString(),q.value(0).toLongLong(),q.value(2).toLongLong()});
    if(!q.exec("SELECT app_key,name,category_id,category,SUM(elapsed),origin FROM report_rows"+where+" GROUP BY app_key,name,category_id,category,origin ORDER BY SUM(elapsed) DESC"))return;
    while(q.next())result.apps.append({q.value(0).toString(),q.value(1).toString(),q.value(2).toLongLong(),q.value(4).toLongLong(),q.value(5).toString()});
    if(!q.exec("SELECT COALESCE(SUM(elapsed),0),COALESCE(SUM(CASE WHEN productive=1 THEN elapsed ELSE 0 END),0),COUNT(*),COALESCE(SUM(CASE WHEN restricted=1 THEN elapsed ELSE 0 END),0) FROM report_rows"+where))return;
    if(q.next()){result.total=q.value(0).toLongLong();result.productive=q.value(1).toLongLong();result.rowCount=q.value(2).toLongLong();result.restricted=q.value(3).toLongLong();}
    q.finish();
    if(q.exec("SELECT COALESCE(SUM(CASE WHEN origin<>'Assigned idle time' THEN elapsed ELSE 0 END),0),COALESCE(SUM(CASE WHEN origin='Assigned idle time' THEN elapsed ELSE 0 END),0) FROM report_rows"+where)&&q.next()){result.observed=q.value(0).toLongLong();result.manual=q.value(1).toLongLong();}q.finish();
    q.prepare("SELECT COALESCE(SUM(elapsed*(MIN(end,?)-MAX(start,?))/(end-start)),0) FROM session_segments WHERE end>? AND start<? AND end>start");q.addBindValue(query.end);q.addBindValue(query.start);q.addBindValue(query.start);q.addBindValue(query.end);if(q.exec()&&q.next())result.session=q.value(0).toLongLong();q.finish();
    auto detailTable=query.original?QString("raw_rows"):QString("report_rows");
    if(query.original){if(!buildReportRows(query.start,query.end,detailTable,false)){emit reportError("Could not load the original records.");return;}if(q.exec("SELECT COUNT(*) FROM raw_rows"+where)&&q.next())result.rowCount=q.value(0).toLongLong();q.finish();}
    q.prepare("SELECT start,end,elapsed,app_key,name,category_id,category,origin FROM "+detailTable+where+" ORDER BY start DESC LIMIT 200 OFFSET ?");q.addBindValue(std::max(0,query.page)*200);if(!q.exec())return;
    while(q.next())result.rows.append({q.value(0).toLongLong(),q.value(1).toLongLong(),q.value(2).toLongLong(),q.value(5).toLongLong(),q.value(3).toString(),q.value(4).toString(),q.value(6).toString(),q.value(7).toString()});q.finish();
    auto previousStart=query.previousStart,previousEnd=query.previousEnd;
    if(previousEnd<=previousStart){previousEnd=query.start;previousStart=query.start-(query.end-query.start);}
    if(buildReportRows(previousStart,previousEnd,"trend_rows")){
        if(q.exec("SELECT COALESCE(SUM(CASE WHEN productive=1 THEN elapsed ELSE 0 END),0),COALESCE(SUM(CASE WHEN restricted=1 THEN elapsed ELSE 0 END),0) FROM trend_rows"+where)&&q.next()){result.previousProductive=q.value(0).toLongLong();result.previousRestricted=q.value(1).toLongLong();}q.finish();
        auto clause=where+(where.isEmpty()?" WHERE ":" AND ")+"restricted=1";
        QMap<QString,qint64> previous;
        if(q.exec("SELECT app_key,SUM(elapsed) FROM trend_rows"+clause+" GROUP BY app_key"))while(q.next())previous.insert(q.value(0).toString(),q.value(1).toLongLong());q.finish();
        if(q.exec("SELECT app_key,name,SUM(elapsed) FROM report_rows"+clause+" GROUP BY app_key,name"))while(q.next()){auto increase=q.value(2).toLongLong()-previous.value(q.value(0).toString());if(increase>result.topGrowth){result.topGrowth=increase;result.topDistraction=q.value(1).toString();}}q.finish();
    }
    auto day=query.day.isValid()?query.day:QDate::currentDate();auto a=day.startOfDay().toMSecsSinceEpoch(),b=day.addDays(1).startOfDay().toMSecsSinceEpoch();
    q.prepare("SELECT start,end FROM deep_work_spans WHERE end>? AND start<? ORDER BY start");q.addBindValue(a);q.addBindValue(b);if(q.exec())while(q.next())result.focusSpans.append({std::max(a,q.value(0).toLongLong()),std::min(b,q.value(1).toLongLong())});q.finish();
    q.prepare("SELECT a.start FROM activity a LEFT JOIN app_rules r ON r.app_key=a.app_key JOIN categories c ON c.id=COALESCE(a.category_override,r.category_id) WHERE a.start>=? AND a.start<? AND a.state='active' AND a.source='auto' AND c.is_restricted=1 AND NOT EXISTS(SELECT 1 FROM activity previous LEFT JOIN app_rules pr ON pr.app_key=previous.app_key JOIN categories pc ON pc.id=COALESCE(previous.category_override,pr.category_id) WHERE previous.end=a.start AND previous.app_key=a.app_key AND previous.state='active' AND pc.is_restricted=1 AND previous.start<a.start) ORDER BY a.start");q.addBindValue(a);q.addBindValue(b);if(q.exec())while(q.next())result.interruptions.append(q.value(0).toLongLong());
    q.finish();q.prepare("SELECT time,app_key,COALESCE(session_id,''),action,outcome,COALESCE(category_id,0),COALESCE(rule_id,0) FROM interventions WHERE time>=? AND time<? ORDER BY time");q.addBindValue(a);q.addBindValue(b);if(q.exec())while(q.next())result.interventions.append({q.value(0).toLongLong(),q.value(1).toString(),q.value(2).toString(),q.value(3).toString(),q.value(4).toString(),q.value(5).toLongLong(),q.value(6).toLongLong()});
    emit activityReport(result);
}
void LocalRepository::loadHeatmap(int year){
    QDate first(year,1,1);if(!first.isValid())return;
    if(heatmapCache_.contains(year)){emit heatmapLoaded(heatmapCache_.value(year));return;}
    auto start=first.startOfDay().toMSecsSinceEpoch(),end=first.addYears(1).startOfDay().toMSecsSinceEpoch();QSqlQuery q(db_);
    q.prepare("SELECT a.start,a.end,a.elapsed FROM activity a LEFT JOIN app_rules r ON r.app_key=a.app_key JOIN categories c ON c.id=COALESCE(a.category_override,r.category_id) WHERE a.end>? AND a.start<? AND a.end>a.start AND a.state='active' AND c.is_productive=1 AND c.is_restricted=0 ORDER BY a.start");q.addBindValue(start);q.addBindValue(end);if(!q.exec()){emit reportError(q.lastError().text());return;}
    QMap<QDate,qint64> totals;QDate date; qint64 edge=0,dayStart=0;
    while(q.next()){
        auto from=q.value(0).toLongLong(),to=q.value(1).toLongLong(),elapsed=q.value(2).toLongLong(),a=std::max(from,start),b=std::min(to,end);
        while(a<b){if(!date.isValid()||a>=edge||a<dayStart){date=QDateTime::fromMSecsSinceEpoch(a).date();dayStart=date.startOfDay().toMSecsSinceEpoch();edge=date.addDays(1).startOfDay().toMSecsSinceEpoch();}auto stop=std::min(b,edge);if(stop<=a)break;totals[date]+=elapsed*(stop-from)/(to-from)-elapsed*(a-from)/(to-from);a=stop;}
    }
    HeatmapData result;result.year=year;for(auto it=totals.cbegin();it!=totals.cend();++it)if(it.value()>0)result.days.append({it.key(),it.value()});heatmapCache_.insert(year,result);emit heatmapLoaded(result);
}
void LocalRepository::exportActivity(QString path,ReportQuery query){
    if(!buildReportRows(query.start,query.end,"export_rows",!query.original)){emit reportError("Could not prepare the export.");return;}
    QSaveFile file(path);if(!file.open(QIODevice::WriteOnly)){emit reportError("Could not open the CSV file.");return;}QTextStream out(&file);out.setEncoding(QStringConverter::Utf8);out.setGenerateByteOrderMark(true);
    out<<"Date,Start Time,End Time,Executable Name,Category,Duration (seconds),Path,Source\n";
    QSqlQuery q(db_);if(!q.exec("SELECT start,end,elapsed,app_key,name,category,origin FROM export_rows"+selection(query)+" ORDER BY start")){emit reportError(q.lastError().text());return;}
    while(q.next()){auto start=QDateTime::fromMSecsSinceEpoch(q.value(0).toLongLong()),end=QDateTime::fromMSecsSinceEpoch(q.value(1).toLongLong());auto key=q.value(3).toString();auto name=(key.startsWith("focusdesk:")||key.startsWith("manual:"))?q.value(4).toString():QFileInfo(key).fileName();out<<quoteCsv(start.date().toString(Qt::ISODate))<<','<<quoteCsv(start.toString(Qt::ISODateWithMs))<<','<<quoteCsv(end.toString(Qt::ISODateWithMs))<<','<<quoteCsv(name)<<','<<quoteCsv(q.value(5).toString())<<','<<QString::number(q.value(2).toLongLong()/1000.0,'f',3)<<','<<quoteCsv(key)<<','<<quoteCsv(q.value(6).toString())<<'\n';}
    out.flush();if(out.status()!=QTextStream::Ok||!file.commit()){emit reportError("Could not finish writing the CSV file.");return;}emit exported(path);
}
void LocalRepository::loadDeepPending(){
    QVector<Session> sessions;QSqlQuery q(db_);if(!q.exec("SELECT session_id,label,start,end,elapsed FROM deep_sessions WHERE queued=0 AND ready_for_sync=1 ORDER BY start LIMIT 100"))return;
    while(q.next())sessions.append({q.value(0).toString(),q.value(1).toString(),"countdown","completed",q.value(2).toLongLong(),q.value(3).toLongLong(),q.value(4).toLongLong(),0});emit deepPending(sessions);
}
void LocalRepository::acknowledgeDeep(QString sessionId){QSqlQuery q(db_);q.prepare("UPDATE deep_sessions SET queued=1 WHERE session_id=?");q.addBindValue(sessionId);if(!q.exec())emit reportError(q.lastError().text());}
