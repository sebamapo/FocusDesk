#include "domain.h"
#include "repository.h"
#include <QDir>
#include <QFile>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QSqlQuery>
#include <QtTest>

using namespace focusdesk;
class Tests final : public QObject {
    Q_OBJECT
private slots:
    void initTestCase() {qRegisterMetaType<Snapshot>();qRegisterMetaType<RuleSet>();qRegisterMetaType<ActivityReport>();qRegisterMetaType<HeatmapData>();qRegisterMetaType<QVector<Session>>();qRegisterMetaType<TitleRule>();qRegisterMetaType<IdleBlock>();qRegisterMetaType<Intervention>();}
    void timerTimeNeverOverridesObservedProductivity(){
        QTemporaryDir dir(QDir::currentPath()+"/report-test-XXXXXX");LocalRepository repo(dir.path()+"/db.sqlite");repo.open();QSignalSpy reports(&repo,&LocalRepository::activityReport),heatmaps(&repo,&LocalRepository::heatmapLoaded),pending(&repo,&LocalRepository::deepPending);
        auto date=QDate(2026,10,28);auto start=QDateTime(date,QTime(9,0)).toMSecsSinceEpoch();QVector<Interval> intervals;
        for(int i=0;i<360;++i){auto key=i<240?"c:/one.exe":"c:/two.exe";intervals.append({start+i*2000,start+(i+1)*2000,2000,key,key,"active"});}repo.append(intervals);repo.assignCategory("c:/one.exe","One",3);repo.assignCategory("c:/two.exe","Two",3);
        Session session{"deep","Research","countdown","working",start,start,0,600000};repo.saveSession(session);session.updated=start+300000;session.elapsed=300000;repo.saveSession(session);session.status="paused";repo.saveSession(session);session.updated=start+420000;session.status="working";repo.saveSession(session);session.updated=start+720000;session.elapsed=600000;session.status="completed";repo.saveSession(session);
        ReportQuery query{date.startOfDay().toMSecsSinceEpoch(),date.addDays(1).startOfDay().toMSecsSinceEpoch(),-1,date,1,0};repo.loadActivity(query);auto report=qvariant_cast<ActivityReport>(reports.last().at(0));QCOMPARE(report.total,720000);QCOMPARE(report.observed,720000);QCOMPARE(report.session,600000);QCOMPARE(report.productive,0);QCOMPARE(report.restricted,720000);QCOMPARE(report.focusSpans.size(),2);QCOMPARE(report.interruptions.size(),2);QCOMPARE(report.interruptions[1],start+480000);
        query.category=1;repo.loadActivity(query);report=qvariant_cast<ActivityReport>(reports.last().at(0));QCOMPARE(report.total,0);QCOMPARE(report.session,600000);QVERIFY(report.rows.isEmpty());
        query.category=3;auto csv=dir.path()+"/observed.csv";repo.exportActivity(csv,query);QFile file(csv);QVERIFY(file.open(QIODevice::ReadOnly));auto contents=file.readAll();QVERIFY(contents.contains("Distracting"));QVERIFY(!contents.contains("Deep focus"));
        repo.loadHeatmap(2026);QVERIFY(qvariant_cast<HeatmapData>(heatmaps.last().at(0)).days.isEmpty());
        repo.saveSession(session);repo.loadDeepPending();QCOMPARE(qvariant_cast<QVector<Session>>(pending.last().at(0)).size(),1);repo.acknowledgeDeep("deep");repo.loadDeepPending();QVERIFY(qvariant_cast<QVector<Session>>(pending.last().at(0)).isEmpty());
    }
    void thresholdPauseGapsMidnightAndReportPagination(){
        QTemporaryDir dir(QDir::currentPath()+"/report-test-XXXXXX");QVERIFY(dir.isValid());LocalRepository repo(dir.path()+"/db.sqlite");repo.open();QSignalSpy pending(&repo,&LocalRepository::deepPending),reports(&repo,&LocalRepository::activityReport),heatmaps(&repo,&LocalRepository::heatmapLoaded);
        auto date=QDate(2026,10,28);auto midnight=date.addDays(1).startOfDay().toMSecsSinceEpoch();
        Session shortOne{"short","Short","countdown","working",midnight-1200000,midnight-1200000,0,600000};repo.saveSession(shortOne);shortOne.updated+=599999;shortOne.elapsed=599999;shortOne.status="completed";repo.saveSession(shortOne);repo.loadDeepPending();QVERIFY(qvariant_cast<QVector<Session>>(pending.last().at(0)).isEmpty());
        Session deep{"midnight","Deep","open_ended","working",midnight-300000,midnight-300000,0,0};repo.saveSession(deep);deep.updated=midnight+300000;deep.elapsed=600000;deep.status="completed";repo.saveSession(deep);
        repo.loadHeatmap(2026);auto heatmap=qvariant_cast<HeatmapData>(heatmaps.last().at(0));QVERIFY(heatmap.days.isEmpty());
        ReportQuery query{date.addDays(1).startOfDay().toMSecsSinceEpoch(),date.addDays(2).startOfDay().toMSecsSinceEpoch(),1,date.addDays(1),2,0};repo.loadActivity(query);auto report=qvariant_cast<ActivityReport>(reports.last().at(0));QCOMPARE(report.total,0);QVERIFY(report.rows.isEmpty());QCOMPARE(report.session,300000);
        QVector<Interval> rows;auto base=midnight+3600000;for(int i=0;i<250;++i)rows.append({base+i*4000,base+i*4000+2000,2000,"c:/app.exe","App","active"});repo.append(rows);query.category=0;repo.loadActivity(query);report=qvariant_cast<ActivityReport>(reports.last().at(0));QCOMPARE(report.rowCount,250);QCOMPARE(report.rows.size(),200);query.page=1;repo.loadActivity(query);report=qvariant_cast<ActivityReport>(reports.last().at(0));QCOMPARE(report.rows.size(),50);QCOMPARE(report.total,500000);
    }
    void categoriesPersistAndUseAttributes(){
        QTemporaryDir dir(QDir::currentPath()+"/category-test-XXXXXX");QVERIFY(dir.isValid());auto path=dir.path()+"/db.sqlite";qint64 customId=0;
        {
            LocalRepository repo(path);QSignalSpy rules(&repo,&LocalRepository::rulesChanged),errors(&repo,&LocalRepository::error),invalid(&repo,&LocalRepository::ruleError);repo.open();QCOMPARE(errors.size(),0);QCOMPARE(rules.size(),1);
            auto state=qvariant_cast<RuleSet>(rules.last().at(0));QCOMPARE(state.categories.size(),6);QCOMPARE(state.categories[0].name,QString("Work / Productive"));QVERIFY(!state.categories[0].isRestricted);QVERIFY(!state.categories[1].isRestricted);QVERIFY(state.categories[2].isRestricted);
            repo.append({{1000,2000,1000,"a","Reader","active"}});QSignalSpy snapshots(&repo,&LocalRepository::snapshot);repo.load(0,3000);auto snapshot=qvariant_cast<Snapshot>(snapshots.last().at(0));QCOMPARE(snapshot.distracting,0);QCOMPARE(snapshot.apps[0].category,QString("Uncategorized"));QCOMPARE(snapshot.apps[0].categoryId,0);
            repo.saveCategory(0,"  Work / Good  ",true);state=qvariant_cast<RuleSet>(rules.last().at(0));QCOMPARE(state.categories.size(),7);customId=state.categories.last().id;QCOMPARE(state.categories.last().name,QString("Work / Good"));QVERIFY(state.categories.last().isRestricted);
            repo.assignCategory("a","Reader",customId);repo.load(0,3000);snapshot=qvariant_cast<Snapshot>(snapshots.last().at(0));QCOMPARE(snapshot.distracting,1000);QCOMPARE(snapshot.apps[0].categoryId,customId);
            repo.saveCategory(customId,"Distracting in name only",false);repo.load(0,3000);snapshot=qvariant_cast<Snapshot>(snapshots.last().at(0));QCOMPARE(snapshot.distracting,0);QCOMPARE(snapshot.apps[0].category,QString("Distracting in name only"));
            auto before=rules.size();repo.saveCategory(0,"NEUTRAL",true);repo.saveCategory(0,"   ",false);repo.saveCategory(99999,"Missing",false);repo.assignCategory("a","Reader",99999);QCOMPARE(invalid.size(),4);QCOMPARE(rules.size(),before);QCOMPARE(errors.size(),0);
            auto csvPath=dir.path()+"/custom.csv";repo.exportCsv(csvPath,0,3000);QFile file(csvPath);QVERIFY(file.open(QIODevice::ReadOnly));QVERIFY(file.readAll().contains("Distracting in name only"));
        }
        LocalRepository reopened(path);QSignalSpy rules(&reopened,&LocalRepository::rulesChanged),errors(&reopened,&LocalRepository::error);reopened.open();QCOMPARE(errors.size(),0);auto state=qvariant_cast<RuleSet>(rules.last().at(0));QCOMPARE(state.categories.size(),7);QCOMPARE(state.categories.last().id,customId);QVERIFY(!state.categories.last().isRestricted);QCOMPARE(state.apps.size(),1);QCOMPARE(state.apps[0].categoryId,customId);
        reopened.clearData();state=qvariant_cast<RuleSet>(rules.last().at(0));QCOMPARE(state.categories.size(),7);QVERIFY(state.apps.isEmpty());
    }
    void versionOneMigrationPreservesHistoryAndAssignments(){
        QTemporaryDir dir(QDir::currentPath()+"/migration-test-XXXXXX");QVERIFY(dir.isValid());auto path=dir.path()+"/db.sqlite";
        {
            auto db=QSqlDatabase::addDatabase("QSQLITE","legacy-category-test");db.setDatabaseName(path);QVERIFY(db.open());QSqlQuery q(db);
            QVERIFY(q.exec("PRAGMA foreign_keys=ON"));QVERIFY(q.exec("CREATE TABLE apps(key TEXT PRIMARY KEY,name TEXT NOT NULL,category TEXT NOT NULL DEFAULT 'Neutral' CHECK(category IN ('Productive','Neutral','Distracting')))"));
            QVERIFY(q.exec("CREATE TABLE activity(id INTEGER PRIMARY KEY,start INTEGER NOT NULL,end INTEGER NOT NULL,elapsed INTEGER NOT NULL,app_key TEXT REFERENCES apps(key),state TEXT NOT NULL)"));
            QVERIFY(q.exec("INSERT INTO apps VALUES('editor','Editor','Productive'),('game','Game','Distracting'),('other','Other','Neutral')"));QVERIFY(q.exec("INSERT INTO activity VALUES(42,1000,2000,1000,'editor','active'),(43,2000,3000,1000,'game','active'),(44,3000,4000,1000,'other','active')"));QVERIFY(q.exec("PRAGMA user_version=1"));q.finish();db.close();
        }
        QSqlDatabase::removeDatabase("legacy-category-test");
        {
            LocalRepository repo(path);QSignalSpy errors(&repo,&LocalRepository::error),rules(&repo,&LocalRepository::rulesChanged),snapshots(&repo,&LocalRepository::snapshot);repo.open();QCOMPARE(errors.size(),0);QCOMPARE(rules.size(),1);auto state=qvariant_cast<RuleSet>(rules.last().at(0));QCOMPARE(state.apps.size(),3);repo.load(0,5000);auto snapshot=qvariant_cast<Snapshot>(snapshots.last().at(0));QCOMPARE(snapshot.active,3000);QCOMPARE(snapshot.distracting,1000);QCOMPARE(snapshot.timeline.size(),3);
            repo.saveCategory(3,"Allowed recreation",false);repo.load(0,5000);snapshot=qvariant_cast<Snapshot>(snapshots.last().at(0));QCOMPARE(snapshot.active,3000);QCOMPARE(snapshot.distracting,0);QCOMPARE(errors.size(),0);
        }
        {
            auto db=QSqlDatabase::addDatabase("QSQLITE","migration-inspect");db.setDatabaseName(path);QVERIFY(db.open());QSqlQuery q(db);QVERIFY(q.exec("PRAGMA user_version"));QVERIFY(q.next());QCOMPARE(q.value(0).toInt(),4);QVERIFY(q.exec("PRAGMA foreign_key_check"));QVERIFY(!q.next());QVERIFY(q.exec("SELECT min(id),max(id),count(*) FROM activity"));QVERIFY(q.next());QCOMPARE(q.value(0).toInt(),42);QCOMPARE(q.value(1).toInt(),44);QCOMPARE(q.value(2).toInt(),3);QVERIFY(q.exec("PRAGMA table_info(apps)"));int columns=0;while(q.next()){QVERIFY(q.value(1).toString()!="category");++columns;}QCOMPARE(columns,2);q.finish();db.close();
        }
        QSqlDatabase::removeDatabase("migration-inspect");
        auto backups=QDir(dir.path()).entryList({"db.sqlite.before-context-v4-*.sqlite"},QDir::Files);QCOMPARE(backups.size(),1);
        {
            auto db=QSqlDatabase::addDatabase("QSQLITE","backup-inspect");db.setDatabaseName(dir.path()+"/"+backups.first());QVERIFY(db.open());QSqlQuery q(db);QVERIFY(q.exec("PRAGMA user_version"));QVERIFY(q.next());QCOMPARE(q.value(0).toInt(),1);QVERIFY(q.exec("SELECT count(*) FROM activity"));QVERIFY(q.next());QCOMPARE(q.value(0).toInt(),3);q.finish();db.close();
        }
        QSqlDatabase::removeDatabase("backup-inspect");
    }
    void intervalIntersection() {
        QCOMPARE(overlap(0,100,100,200),0);QCOMPARE(overlap(0,100,50,200),50);
        QCOMPARE(overlap(20,30,0,100),10);QCOMPARE(overlap(0,100,200,300),0);
    }
    void elapsedTimerAndPauses() {
        FocusClock c;c.session.id="x";c.session.planned=5000;
        QVERIFY(!c.advance(1250));QCOMPARE(c.session.elapsed,1250);
        c.session.status="paused";c.advance(1000);QCOMPARE(c.session.elapsed,1250);
        c.session.status="working";c.advance(2750);QVERIFY(c.advance(2000));
        QCOMPARE(c.session.elapsed,5000);QCOMPARE(c.session.status,QString("completed"));
        c.advance(1000);QCOMPARE(c.session.elapsed,5000);
    }
    void breaksDoNotInflateFocusTotals(){
        QTemporaryDir dir(QDir::currentPath()+"/test-XXXXXX");QVERIFY(dir.isValid());LocalRepository repo(dir.path()+"/db.sqlite");repo.open();
        Session rest{"break-id","Rest","break","working",1000,1000,0,60000};repo.saveSession(rest);rest.updated=3000;rest.elapsed=2000;rest.status="completed";repo.saveSession(rest);
        Session work{"work-id","Focus","countdown","working",4000,4000,0,60000};repo.saveSession(work);work.updated=6000;work.elapsed=2000;work.status="completed";repo.saveSession(work);
        QSignalSpy spy(&repo,&LocalRepository::snapshot);repo.load(0,10000);QCOMPARE(spy.size(),1);auto snapshot=qvariant_cast<Snapshot>(spy.first().at(0));QCOMPARE(snapshot.focused,2000);QCOMPARE(snapshot.sessions.size(),2);
    }
    void suspensionDoesNotCreditTime() {
        FocusClock c;c.session.id="x";c.advance(1000);c.advance(60000);
        QCOMPARE(c.session.elapsed,1000);QCOMPARE(c.session.status,QString("paused"));
    }
    void openEndedAndNegativeDelta() {
        FocusClock c;c.session.id="x";c.session.planned=0;c.advance(-1);c.advance(0);
        c.advance(1500);c.advance(1700);QCOMPARE(c.session.elapsed,3200);QVERIFY(c.running());
    }
    void activityClippingAndClassification() {
        QTemporaryDir dir(QDir::currentPath()+"/test-XXXXXX");QVERIFY(dir.isValid());
        LocalRepository repo(dir.path()+"/db.sqlite");QSignalSpy errors(&repo,&LocalRepository::error);repo.open();
        repo.append({{1000,2000,1000,"a","Editor","active"},{2000,3000,1000,"a","Editor","active"},{3000,4000,1000,"","","idle"}});
        repo.assignCategory("a","Editor",3);QSignalSpy spy(&repo,&LocalRepository::snapshot);repo.load(1500,3500);
        QCOMPARE(errors.size(),0);QCOMPARE(spy.size(),1);auto s=qvariant_cast<Snapshot>(spy.takeFirst().at(0));
        QCOMPARE(s.active,1500);QCOMPARE(s.idle,500);QCOMPARE(s.distracting,1500);QCOMPARE(s.apps.size(),1);
        QCOMPARE(s.timeline.size(),2);
    }
    void ignoredIdentityAndInvalidIntervals() {
        QTemporaryDir dir(QDir::currentPath()+"/test-XXXXXX");LocalRepository repo(dir.path()+"/db.sqlite");repo.open();
        repo.append({{1000,2000,1000,"secret-path","secret-app","excluded"},{3000,2000,1000,"a","a","active"}});
        QSignalSpy spy(&repo,&LocalRepository::snapshot);repo.load(0,5000);auto s=qvariant_cast<Snapshot>(spy.takeFirst().at(0));
        QCOMPARE(s.active,0);QCOMPARE(s.apps.size(),0);QCOMPARE(s.timeline.size(),1);QVERIFY(s.timeline[0].name.isEmpty());
    }
    void sessionSegmentsAndCrashRecovery() {
        QTemporaryDir dir(QDir::currentPath()+"/test-XXXXXX");auto path=dir.path()+"/db.sqlite";
        {
            LocalRepository repo(path);repo.open();Session s{"id","Write","countdown","working",1000,1000,0,10000};
            repo.saveSession(s);s.updated=2000;s.elapsed=1000;repo.saveSession(s);
            s.updated=3000;s.status="paused";repo.saveSession(s);
            s.updated=9000;s.status="working";repo.saveSession(s);
            s.updated=10000;s.elapsed=2000;repo.saveSession(s);
            QSignalSpy spy(&repo,&LocalRepository::snapshot);repo.load(0,20000);auto r=qvariant_cast<Snapshot>(spy.takeFirst().at(0));QCOMPARE(r.focused,2000);
        }
        LocalRepository reopened(path);reopened.open();QSignalSpy spy(&reopened,&LocalRepository::snapshot);reopened.load(0,20000);
        auto s=qvariant_cast<Snapshot>(spy.takeFirst().at(0));QCOMPARE(s.sessions.size(),1);QCOMPARE(s.sessions[0].status,QString("interrupted"));QCOMPARE(s.focused,2000);
    }
    void exportAndDelete() {
        QTemporaryDir dir(QDir::currentPath()+"/test-XXXXXX");LocalRepository repo(dir.path()+"/db.sqlite");repo.open();
        repo.append({{1000,2000,1000,"a","=formula,\"quoted\"","active"}});
        auto csv=dir.path()+"/export.csv";repo.exportCsv(csv,1500,3000);QFile file(csv);QVERIFY(file.open(QIODevice::ReadOnly));auto data=file.readAll();
        QVERIFY(data.contains("\"'=formula,\"\"quoted\"\"\""));QVERIFY(data.contains("0.500"));file.close();
        repo.clearData();QSignalSpy spy(&repo,&LocalRepository::snapshot);repo.load(0,3000);auto s=qvariant_cast<Snapshot>(spy.takeFirst().at(0));QCOMPARE(s.active,0);QVERIFY(s.apps.isEmpty());
    }
};
QTEST_GUILESS_MAIN(Tests)
#include "tests.moc"
