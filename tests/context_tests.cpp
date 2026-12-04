#include "repository.h"
#include "profile_storage.h"
#include "release_manifest.h"
#include <QFile>
#include <QJsonObject>
#include <QJsonDocument>
#include <QElapsedTimer>
#include "context_rules.h"
#include <QtTest>
#include <QTemporaryDir>
#include <QDir>
#include <QSignalSpy>
#include <QSqlQuery>
using namespace focusdesk;
class ContextTests final:public QObject{
 Q_OBJECT
private slots:
 void initTestCase(){qRegisterMetaType<RuleSet>();qRegisterMetaType<TitleRule>();qRegisterMetaType<IdleBlock>();qRegisterMetaType<Session>();qRegisterMetaType<QVector<Session>>();qRegisterMetaType<ActivityReport>();qRegisterMetaType<Snapshot>();}
 void threeHoursIdleIsOneWholeRecordAndOlderPendingBlocksDoNotRepeat(){
  QTemporaryDir dir;QVERIFY(dir.isValid());auto path=dir.path()+"/idle.sqlite";LocalRepository repo(path);QSignalSpy returned(&repo,&LocalRepository::idleReturned),saved(&repo,&LocalRepository::idleSaved),errors(&repo,&LocalRepository::error);repo.open();
  repo.beginIdle({"earlier-pending",1000,0},1500);repo.endIdle("earlier-pending",2000);QCOMPARE(returned.size(),1);returned.clear();
  constexpr qint64 start=10000000,quarter=15*60000LL,total=3*60*60000LL;
  repo.beginIdle({"three-hours",start,0},start+quarter);
  for(int n=1;n<=12;++n){repo.touchIdle("three-hours",start+n*quarter);QCOMPARE(returned.size(),0);}
  repo.endIdle("three-hours",start+total);QCOMPARE(returned.size(),1);auto block=qvariant_cast<IdleBlock>(returned.first().first());QCOMPARE(block.id,QString("three-hours"));QCOMPARE(block.start,start);QCOMPARE(block.end-block.start,total);
  repo.endIdle("three-hours",start+total+1000);QCOMPARE(returned.size(),1);
  repo.classifyIdle(block.id,5);QCOMPARE(saved.size(),1);QCOMPARE(errors.size(),0);
  const auto connection=QString("idle-three-hours-%1").arg(quintptr(this));
  {auto db=QSqlDatabase::addDatabase("QSQLITE",connection);db.setDatabaseName(path);QVERIFY(db.open());QSqlQuery q(db);QVERIFY(q.exec("SELECT COUNT(*),SUM(elapsed),MIN(start),MAX(end) FROM activity WHERE idle_block_id='three-hours' AND source='manual_idle'"));QVERIFY(q.next());QCOMPARE(q.value(0).toInt(),1);QCOMPARE(q.value(1).toLongLong(),total);QCOMPARE(q.value(2).toLongLong(),start);QCOMPARE(q.value(3).toLongLong(),start+total);q.finish();db.close();}QSqlDatabase::removeDatabase(connection);
  returned.clear();repo.loadPendingIdle();QCOMPARE(returned.size(),1);QCOMPARE(qvariant_cast<IdleBlock>(returned.first().first()).id,QString("earlier-pending"));
 }
 void deferredIdleHistorySurvivesRestartWithoutAutomaticQuestions(){
  QTemporaryDir dir;QVERIFY(dir.isValid());auto path=dir.path()+"/deferred.sqlite";
  {LocalRepository repo(path);repo.open();for(int n=0;n<12;++n){auto id=QString("legacy-%1").arg(n);repo.beginIdle({id,1000+n*900000LL,0},1000+(n+1)*900000LL);repo.endIdle(id,1000+(n+1)*900000LL);}}
  LocalRepository reopened(path);QSignalSpy returned(&reopened,&LocalRepository::idleReturned);reopened.open();QCOMPARE(returned.size(),0);reopened.loadPendingIdle();QCOMPARE(returned.size(),12);
 }
 void titleRulesAreValidatedAndContextSurvivesRuleDeletion(){
  QTemporaryDir dir(QDir::currentPath()+"/context-test-XXXXXX");QVERIFY(dir.isValid());LocalRepository repo(dir.path()+"/db.sqlite");QSignalSpy rules(&repo,&LocalRepository::rulesChanged),errors(&repo,&LocalRepository::error),invalid(&repo,&LocalRepository::ruleError),reports(&repo,&LocalRepository::activityReport);repo.open();QCOMPARE(errors.size(),0);
  TitleRule rule{0,"chrome.exe","*Docs*","wildcard",50,1,true};QVERIFY(titleExpression(rule).match("C++ Docs / Guide").hasMatch());QVERIFY(!titleExpression(rule).match("Video").hasMatch());QVERIFY(titleExecutableMatches(rule.executable,"c:/browser/chrome.exe"));repo.saveTitleRule(rule);auto state=qvariant_cast<RuleSet>(rules.last().at(0));QCOMPARE(state.titles.size(),1);rule=state.titles.first();
  repo.append({{1000,3000,2000,"c:/browser/chrome.exe","Chrome","active",1,rule.id},{3000,5000,2000,"c:/browser/chrome.exe","Chrome","active"}});repo.assignCategory("c:/browser/chrome.exe","Chrome",3);ReportQuery query{0,10000,-1,QDate(1970,1,1),1,0};repo.loadActivity(query);auto report=qvariant_cast<ActivityReport>(reports.last().at(0));QCOMPARE(report.productive,2000);QCOMPARE(report.restricted,2000);QCOMPARE(report.rows.size(),2);
  auto bad=rule;bad.pattern="[";bad.mode="regex";repo.saveTitleRule(bad);QCOMPARE(invalid.size(),1);repo.deleteTitleRule(rule.id);repo.loadActivity(query);report=qvariant_cast<ActivityReport>(reports.last().at(0));QCOMPARE(report.productive,2000);QCOMPARE(report.restricted,2000);QCOMPARE(errors.size(),0);
 }
 void categoryDeletionPreservesHistoryAndReassignsEveryReference(){
  QTemporaryDir dir(QDir::currentPath()+"/delete-category-test-XXXXXX");auto path=dir.path()+"/db.sqlite";qint64 id=0;
  {
   LocalRepository repo(path);QSignalSpy rules(&repo,&LocalRepository::rulesChanged),errors(&repo,&LocalRepository::ruleError),fatal(&repo,&LocalRepository::error);repo.open();repo.saveCategory(0,"Temporary category",true);id=qvariant_cast<RuleSet>(rules.last().at(0)).categories.last().id;
   repo.assignCategory("chrome.exe","Chrome",id);repo.saveTitleRule({0,"chrome.exe","*Video*","wildcard",50,id,true});auto rule=qvariant_cast<RuleSet>(rules.last().at(0)).titles.first().id;
   repo.append({{1000,3000,2000,"chrome.exe","Chrome","active",id,rule}});repo.beginIdle({"idle",5000,0},6000);repo.endIdle("idle",8000);repo.classifyIdle("idle",id);repo.auditIntervention({2000,"chrome.exe",{},"minimize","requested",id,rule});
   QCOMPARE(errors.size(),0);QCOMPARE(fatal.size(),0);repo.deleteCategory(id);QCOMPARE(errors.size(),0);auto state=qvariant_cast<RuleSet>(rules.last().at(0));QCOMPARE(state.categories.size(),6);QCOMPARE(state.titles.first().categoryId,2);for(const auto& app:state.apps)if(app.key=="chrome.exe")QCOMPARE(app.categoryId,2);
   repo.deleteCategory(2);QCOMPARE(errors.size(),1);repo.deleteCategory(id);QCOMPARE(errors.size(),2);
  }
  {
   auto db=QSqlDatabase::addDatabase("QSQLITE","delete-category-inspect");db.setDatabaseName(path);QVERIFY(db.open());QSqlQuery q(db);QVERIFY(q.exec("PRAGMA foreign_key_check"));QVERIFY(!q.next());
   for(const auto& table:{"app_rules","title_rules","idle_blocks","interventions","activity"}){auto column=QString(table)=="activity"?"category_override":"category_id";QVERIFY(q.exec(QString("SELECT count(*) FROM %1 WHERE %2=2").arg(table,column)));QVERIFY(q.next());QCOMPARE(q.value(0).toInt(),QString(table)=="activity"?2:1);q.finish();}
   QVERIFY(q.exec("SELECT SUM(elapsed) FROM activity"));QVERIFY(q.next());QCOMPARE(q.value(0).toLongLong(),5000);q.finish();db.close();
  }QSqlDatabase::removeDatabase("delete-category-inspect");
  LocalRepository reopened(path);QSignalSpy rules(&reopened,&LocalRepository::rulesChanged);reopened.open();auto state=qvariant_cast<RuleSet>(rules.last().at(0));for(const auto& category:state.categories)QVERIFY(category.id!=id);
 }
 void idleClassificationIsAtomicAndDoesNotTouchFocusSegments(){
  QTemporaryDir dir(QDir::currentPath()+"/idle-test-XXXXXX");LocalRepository repo(dir.path()+"/db.sqlite");QSignalSpy rules(&repo,&LocalRepository::rulesChanged),returned(&repo,&LocalRepository::idleReturned),saved(&repo,&LocalRepository::idleSaved),reports(&repo,&LocalRepository::activityReport),invalid(&repo,&LocalRepository::ruleError),errors(&repo,&LocalRepository::error);repo.open();repo.append({{1000,3000,2000,"app","App","active"},{3000,5000,2000,"app","App","active"}});repo.assignCategory("app","App",3);
  Session focus{"f","Work","countdown","working",1000,1000,0,60000};repo.saveSession(focus);focus.updated=2000;focus.elapsed=1000;focus.status="paused";repo.saveSession(focus);
  repo.beginIdle({"away",2500,0},5000);repo.touchIdle("away",6000);repo.endIdle("away",7500);QCOMPARE(returned.size(),1);auto block=qvariant_cast<IdleBlock>(returned.first().at(0));QCOMPARE(block.start,2500);QCOMPARE(block.end,7500);
  auto state=qvariant_cast<RuleSet>(rules.first().at(0));qint64 reading=0;for(const auto& cat:state.categories)if(cat.name=="Reading")reading=cat.id;QVERIFY(reading>0);repo.classifyIdle("away",reading);QCOMPARE(saved.size(),1);repo.classifyIdle("away",reading);QCOMPARE(saved.size(),1);QCOMPARE(invalid.size(),1);
  ReportQuery query{0,10000,-1,QDate(1970,1,1),2,0,false};repo.loadActivity(query);auto report=qvariant_cast<ActivityReport>(reports.last().at(0));QCOMPARE(report.total,6500);QCOMPARE(report.productive,5000);QCOMPARE(report.rows.size(),2);bool manual=false;for(const auto& row:report.rows)manual=manual||row.origin=="Assigned idle time";QVERIFY(manual);
  QSignalSpy snapshots(&repo,&LocalRepository::snapshot);repo.load(0,10000);QCOMPARE(qvariant_cast<Snapshot>(snapshots.last().at(0)).focused,1000);QCOMPARE(errors.size(),0);
 }
 void deepSummaryWaitsForConfirmationAndPersistsAcrossRestart(){
  QTemporaryDir dir(QDir::currentPath()+"/summary-test-XXXXXX");auto path=dir.path()+"/db.sqlite";
  {
   LocalRepository repo(path);repo.open();QSignalSpy context(&repo,&LocalRepository::deepContextRequested),pending(&repo,&LocalRepository::deepPending);Session session{"s","Generic","countdown","working",1000,1000,0,720000};repo.saveSession(session);session.updated=721000;session.elapsed=720000;session.status="completed";repo.saveSession(session);QCOMPARE(context.size(),1);repo.loadDeepPending();QVERIFY(qvariant_cast<QVector<Session>>(pending.last().at(0)).isEmpty());
  }
  LocalRepository repo(path);QSignalSpy context(&repo,&LocalRepository::deepContextRequested),pending(&repo,&LocalRepository::deepPending);repo.open();QCOMPARE(context.size(),1);repo.saveDeepContext("s","Parser de expresiones");auto list=qvariant_cast<QVector<Session>>(pending.last().at(0));QCOMPARE(list.size(),1);QCOMPARE(list.first().label,QString("Parser de expresiones"));repo.acknowledgeDeep("s");repo.loadDeepContexts();QCOMPARE(context.size(),1);
 }
 void trendsAndGoalsUseSqlAndPersistOneAchievementPerDay(){
  QTemporaryDir dir(QDir::currentPath()+"/trend-test-XXXXXX");auto path=dir.path()+"/db.sqlite";auto day=QDate(2026,10,29);auto start=day.startOfDay().toMSecsSinceEpoch(),previous=day.addDays(-1).startOfDay().toMSecsSinceEpoch();
  {
   LocalRepository repo(path);repo.open();QVector<Interval> rows;auto add=[&](qint64 at,qint64 ms,QString key){for(qint64 offset=0;offset<ms;offset+=2000)rows.append({at+offset,at+std::min(ms,offset+2000),std::min<qint64>(2000,ms-offset),key,key,"active"});};add(previous,600000,"work");add(previous+1000000,120000,"game");add(start,1200000,"work");add(start+2000000,300000,"game");repo.append(rows);repo.assignCategory("work","Work",1);repo.assignCategory("game","Game",3);QSignalSpy reports(&repo,&LocalRepository::activityReport);repo.loadActivity({start,day.addDays(1).startOfDay().toMSecsSinceEpoch(),-1,day,1,0,false,previous,start});auto report=qvariant_cast<ActivityReport>(reports.last().at(0));QCOMPARE(report.productive,1200000);QCOMPARE(report.previousProductive,600000);QCOMPARE(report.restricted,300000);QCOMPARE(report.previousRestricted,120000);QCOMPARE(report.topDistraction,QString("Game"));QCOMPARE(report.topGrowth,180000);
   QSignalSpy goals(&repo,&LocalRepository::dailyGoalReached);repo.setDailyGoal(900000);repo.load(start,day.addDays(1).startOfDay().toMSecsSinceEpoch());QCOMPARE(goals.size(),1);repo.load(start,day.addDays(1).startOfDay().toMSecsSinceEpoch());QCOMPARE(goals.size(),1);
  }
  LocalRepository repo(path);repo.open();QSignalSpy goals(&repo,&LocalRepository::dailyGoalReached);repo.setDailyGoal(900000);repo.load(start,day.addDays(1).startOfDay().toMSecsSinceEpoch());QCOMPARE(goals.size(),0);
 }
 void titleOnlyTransitionsRemainVisibleWithoutAnExecutableRule(){
  QTemporaryDir dir(QDir::currentPath()+"/reliability-XXXXXX");QVERIFY(dir.isValid());LocalRepository repo(dir.path()+"/db.sqlite");repo.open();QSignalSpy reports(&repo,&LocalRepository::activityReport);repo.saveTitleRule({0,"browser.exe","Video","regex",10,3,true});
  repo.append({{1000,2000,1000,"browser.exe","Browser","active",1},{2000,3000,1000,"browser.exe","Browser","active",3},{3000,4000,1000,"browser.exe","Browser","active",3},{4000,5000,1000,"browser.exe","Browser","active",1},{5000,6000,1000,"browser.exe","Browser","active",3}});
  repo.loadActivity({0,10000,-1,QDateTime::fromMSecsSinceEpoch(1000).date()});auto report=qvariant_cast<ActivityReport>(reports.last().at(0));QCOMPARE(report.interruptions,QVector<qint64>({2000,5000}));QCOMPARE(report.productive,2000);QCOMPARE(report.restricted,3000);
  repo.append({{6000,7000,1000,"browser.exe","Browser","active",1}});repo.loadActivity({0,10000,-1,QDateTime::fromMSecsSinceEpoch(1000).date()});report=qvariant_cast<ActivityReport>(reports.last().at(0));QCOMPARE(report.total,6000);QCOMPARE(report.productive,3000);
 }
 void timerCheckpointsCoalesceWithoutCreditingPauseGaps(){
  QTemporaryDir dir(QDir::currentPath()+"/reliability-XXXXXX");QVERIFY(dir.isValid());auto path=dir.path()+"/db.sqlite";
  {LocalRepository repo(path);repo.open();Session session{"coalesce","Work","open_ended","working",1000,1000,0,0};repo.saveSession(session);for(int i=1;i<=120;++i){session.updated=1000+i*1000;session.elapsed=i*1000;repo.saveSession(session);}session.status="paused";repo.saveSession(session);session.status="working";session.updated+=60000;repo.saveSession(session);session.updated+=1000;session.elapsed+=1000;repo.saveSession(session);}
  {auto db=QSqlDatabase::addDatabase("QSQLITE","coalesce-inspect");db.setDatabaseName(path);QVERIFY(db.open());QSqlQuery q(db);QVERIFY(q.exec("SELECT COUNT(*),SUM(elapsed),SUM(end-start) FROM session_segments"));QVERIFY(q.next());QCOMPARE(q.value(0).toInt(),3);QCOMPARE(q.value(1).toLongLong(),121000);QCOMPARE(q.value(2).toLongLong(),121000);q.finish();db.close();}QSqlDatabase::removeDatabase("coalesce-inspect");
 }
 void backupsRestoreHealthyAndCorruptProfilesAndPreserveSafetyCopies(){
  QTemporaryDir dir(QDir::currentPath()+"/reliability-XXXXXX");QVERIFY(dir.isValid());auto live=dir.path()+"/focusdesk.sqlite",backup=dir.path()+"/manual.sqlite";QString error;
  {LocalRepository repo(live);repo.open();repo.append({{1000,2000,1000,"app","App","active"}});repo.createBackup(backup);repo.append({{2000,4000,2000,"app","App","active"}});}
  QVERIFY2(profile::validate(backup,error),qPrintable(error));QVERIFY2(profile::restore(backup,dir.path(),error),qPrintable(error));QVERIFY(!QDir(dir.path()+"/backups").entryList({"before-restore-*.sqlite"}).isEmpty());
  {LocalRepository repo(live);QSignalSpy snapshots(&repo,&LocalRepository::snapshot);repo.open();repo.load(0,10000);QCOMPARE(qvariant_cast<Snapshot>(snapshots.last().at(0)).active,1000);}
  {QFile broken(live);QVERIFY(broken.open(QIODevice::WriteOnly|QIODevice::Truncate));broken.write("corrupt fixture");}
  QVERIFY2(profile::restore(backup,dir.path(),error),qPrintable(error));QVERIFY(!QDir(dir.path()+"/backups").entryList({"corrupt-before-restore-*.sqlite"}).isEmpty());
  auto invalid=dir.path()+"/invalid.sqlite";{QFile f(invalid);QVERIFY(f.open(QIODevice::WriteOnly));f.write("invalid backup");}QVERIFY(!profile::restore(invalid,dir.path(),error));QVERIFY(profile::validate(live,error));
  QTemporaryDir imported(QDir::currentPath()+"/import-recovery-XXXXXX");QVERIFY(imported.isValid());{QFile pref(dir.path()+"/preferences.ini");QVERIFY(pref.open(QIODevice::WriteOnly));pref.write("[google]\nvaultId=synthetic-vault\n");}QVERIFY2(profile::importLegacy(dir.path(),imported.path(),error),qPrintable(error));QVERIFY(QFile::exists(imported.path()+"/preferences.ini"));QVERIFY(profile::validate(imported.path()+"/focusdesk.sqlite",error));
 }
 void annualHistoryPerformanceAndBoundedReports(){
  QTemporaryDir dir(QDir::currentPath()+"/reliability-XXXXXX");QVERIFY(dir.isValid());auto path=dir.path()+"/db.sqlite";LocalRepository repo(path);repo.open();QDate first(2026,1,1);QElapsedTimer clock;clock.start();
  {auto db=QSqlDatabase::addDatabase("QSQLITE","annual-fixture");db.setDatabaseName(path);QVERIFY(db.open());QVERIFY(db.transaction());QSqlQuery q(db);QVERIFY(q.exec("INSERT INTO apps VALUES('bulk.exe','Bulk')"));QVERIFY(q.exec("INSERT INTO app_rules VALUES('bulk.exe',1)"));q.prepare("INSERT INTO activity(start,end,elapsed,app_key,state) VALUES(?,?,1000,'bulk.exe','active')");for(int day=0;day<365;++day){auto base=first.addDays(day).startOfDay().toMSecsSinceEpoch()+9*3600000;for(int n=0;n<800;++n){auto at=base+n*10000;q.bindValue(0,at);q.bindValue(1,at+1000);QVERIFY(q.exec());}}q.finish();QVERIFY(db.commit());db.close();}QSqlDatabase::removeDatabase("annual-fixture");auto seedMs=clock.restart();
  QSignalSpy reports(&repo,&LocalRepository::activityReport),heatmaps(&repo,&LocalRepository::heatmapLoaded);ReportQuery query{first.startOfDay().toMSecsSinceEpoch(),first.addMonths(1).startOfDay().toMSecsSinceEpoch(),-1,first};repo.loadActivity(query);auto monthMs=clock.restart();QVERIFY(!reports.isEmpty());auto report=qvariant_cast<ActivityReport>(reports.last().at(0));QCOMPARE(report.total,31LL*800*1000);QCOMPARE(report.rowCount,31*800);QCOMPARE(report.rows.size(),200);repo.loadActivity(query);auto cachedMs=clock.restart();
  repo.loadHeatmap(2026);auto yearMs=clock.restart();QVERIFY(!heatmaps.isEmpty());auto heatmap=qvariant_cast<HeatmapData>(heatmaps.last().at(0));QCOMPARE(heatmap.days.size(),365);for(const auto& day:heatmap.days)QCOMPARE(day.second,800000);
  repo.load(first.startOfDay().toMSecsSinceEpoch(),first.addDays(1).startOfDay().toMSecsSinceEpoch());auto todayMs=clock.restart();
  QJsonObject result{{"synthetic_days",365},{"activity_rows",292000},{"seed_ms",double(seedMs)},{"cold_month_ms",double(monthMs)},{"cached_month_ms",double(cachedMs)},{"annual_heatmap_ms",double(yearMs)},{"today_summary_ms",double(todayMs)}};QFile output(QDir::currentPath()+"/FocusDesk-benchmark.json");QVERIFY(output.open(QIODevice::WriteOnly));output.write(QJsonDocument(result).toJson());qInfo().noquote()<<QJsonDocument(result).toJson(QJsonDocument::Compact);
 }
 void updateManifestsRejectUnsafePathsAndDowngrades(){
  release::Manifest manifest;QString error;QJsonObject json{{"version","0.9.1"},{"file","FocusDesk-Setup.exe"},{"sha256",QString(64,'a')},{"url","https://example.com/FocusDesk-Setup.exe"}};QVERIFY(release::parse(json,"0.9.0",manifest,error));json["file"]="../run.exe";QVERIFY(!release::parse(json,"0.9.0",manifest,error));json["file"]="run.exe";json["url"]="http://example.com/run.exe";QVERIFY(!release::parse(json,"0.9.0",manifest,error));json["url"]="https://example.com/run.exe";json["version"]="0.8.0";QVERIFY(!release::parse(json,"0.9.0",manifest,error));json["version"]="0.9.1";json["sha256"]="bad";QVERIFY(!release::parse(json,"0.9.0",manifest,error));
 }
 void versionThreeMigrationKeepsExistingDeepQueueReady(){
  QTemporaryDir dir(QDir::currentPath()+"/v3-test-XXXXXX");auto path=dir.path()+"/db.sqlite";
  {
   auto db=QSqlDatabase::addDatabase("QSQLITE","v3-fixture");db.setDatabaseName(path);QVERIFY(db.open());QSqlQuery q(db);QStringList statements={"CREATE TABLE categories(id INTEGER PRIMARY KEY,name TEXT NOT NULL UNIQUE,is_restricted INTEGER NOT NULL)","INSERT INTO categories VALUES(1,'Work / Productive',0),(2,'Neutral',0),(3,'Distracting',1)","CREATE TABLE apps(key TEXT PRIMARY KEY,name TEXT NOT NULL)","CREATE TABLE app_rules(app_key TEXT PRIMARY KEY REFERENCES apps(key),category_id INTEGER REFERENCES categories(id))","CREATE TABLE activity(id INTEGER PRIMARY KEY,start INTEGER,end INTEGER,elapsed INTEGER,app_key TEXT REFERENCES apps(key),state TEXT)","CREATE TABLE sessions(id TEXT PRIMARY KEY,label TEXT,mode TEXT,status TEXT,started INTEGER,updated INTEGER,elapsed INTEGER,planned INTEGER)","CREATE TABLE session_segments(session_id TEXT REFERENCES sessions(id),start INTEGER,end INTEGER,elapsed INTEGER)","CREATE TABLE deep_sessions(session_id TEXT PRIMARY KEY REFERENCES sessions(id),label TEXT,start INTEGER,end INTEGER,elapsed INTEGER,queued INTEGER)","CREATE TABLE deep_work_spans(session_id TEXT REFERENCES deep_sessions(session_id),start INTEGER,end INTEGER,elapsed INTEGER)","INSERT INTO sessions VALUES('old','Old','countdown','completed',1000,721000,720000,720000)","INSERT INTO deep_sessions VALUES('old','Old',1000,721000,720000,0)","PRAGMA user_version=3"};for(const auto& sql:statements)QVERIFY2(q.exec(sql),qPrintable(sql));q.finish();db.close();
  }QSqlDatabase::removeDatabase("v3-fixture");
  LocalRepository repo(path);QSignalSpy errors(&repo,&LocalRepository::error),pending(&repo,&LocalRepository::deepPending),context(&repo,&LocalRepository::deepContextRequested),rules(&repo,&LocalRepository::rulesChanged);repo.open();QCOMPARE(errors.size(),0);QCOMPARE(context.size(),0);auto list=qvariant_cast<QVector<Session>>(pending.last().at(0));QCOMPARE(list.size(),1);QCOMPARE(list.first().id,QString("old"));QVERIFY(qvariant_cast<RuleSet>(rules.last().at(0)).categories.first().isProductive);QCOMPARE(QDir(dir.path()).entryList({"*.before-context-v4-*.sqlite"}).size(),1);
 }
};
QTEST_GUILESS_MAIN(ContextTests)
#include "context_tests.moc"
