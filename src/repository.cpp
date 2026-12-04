#include "repository.h"
#include "profile_storage.h"
#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QSaveFile>
#include <QSqlError>
#include <QSqlQuery>
#include <QTextStream>
#include <QUuid>

using namespace focusdesk;
LocalRepository::LocalRepository(QString path, QObject* parent) : QObject(parent), path_(std::move(path)), connection_(QUuid::createUuid().toString()) {
    connect(this,&LocalRepository::rulesChanged,this,[this]{reportCache_.clear();heatmapCache_.clear();});
    connect(this,&LocalRepository::activityChanged,this,[this]{reportCache_.clear();heatmapCache_.clear();});
}
LocalRepository::~LocalRepository() { shutdown(); }
bool LocalRepository::run(const QString& sql) {
    QSqlQuery query(db_);
    if (query.exec(sql)) return true;
    emit error("Database operation failed: " + query.lastError().text()); return false;
}
void LocalRepository::open() {
    QDir().mkpath(QFileInfo(path_).absolutePath());
    db_ = QSqlDatabase::addDatabase("QSQLITE", connection_);
    db_.setDatabaseName(path_);
    if (!db_.open()) { emit error("Cannot open local database: " + db_.lastError().text()); return; }
    if (!run("PRAGMA temp_store=FILE") || !run("PRAGMA foreign_keys=ON") || !run("PRAGMA journal_mode=WAL") || !run("PRAGMA busy_timeout=3000")) return;
    QSqlQuery version(db_);if(!version.exec("PRAGMA user_version")||!version.next()){emit error("Cannot read database version.");return;}
    int schemaVersion=version.value(0).toInt();version.finish();
    if (schemaVersion > 4) { emit error("This data was created by a newer FocusDesk version. Use the newer app."); return; }
    if(schemaVersion>0&&schemaVersion<4){
        auto backup=path_+".before-context-v4-"+QUuid::createUuid().toString(QUuid::WithoutBraces)+".sqlite";
        QSqlQuery copy(db_);copy.prepare("VACUUM INTO ?");copy.addBindValue(backup);
        if(!copy.exec()){emit error("Could not create the pre-upgrade database backup: "+copy.lastError().text());return;}
    }
    if (!db_.transaction()) { emit error(db_.lastError().text()); return; }
    QStringList schema;
    if(schemaVersion<2){
        schema << "CREATE TABLE categories (id INTEGER PRIMARY KEY, name TEXT NOT NULL COLLATE NOCASE UNIQUE CHECK(length(trim(name)) BETWEEN 1 AND 80), is_restricted INTEGER NOT NULL CHECK(is_restricted IN (0,1)))"
               << "INSERT INTO categories(id,name,is_restricted) VALUES(1,'Work / Productive',0),(2,'Neutral',0),(3,'Distracting',1)";
        if(schemaVersion==1){
            // Rebuild both FK-linked tables in one transaction, retaining every activity ID.
            schema << "CREATE TABLE apps_v2 (key TEXT PRIMARY KEY, name TEXT NOT NULL)"
                   << "INSERT INTO apps_v2 SELECT key,name FROM apps"
                   << "CREATE TABLE app_rules (app_key TEXT PRIMARY KEY REFERENCES apps_v2(key) ON DELETE CASCADE, category_id INTEGER NOT NULL REFERENCES categories(id))"
                   << "INSERT INTO app_rules SELECT key,CASE category WHEN 'Productive' THEN 1 WHEN 'Distracting' THEN 3 ELSE 2 END FROM apps"
                   << "CREATE TABLE activity_v2 (id INTEGER PRIMARY KEY, start INTEGER NOT NULL, end INTEGER NOT NULL CHECK(end>=start), elapsed INTEGER NOT NULL CHECK(elapsed>=0), app_key TEXT REFERENCES apps_v2(key), state TEXT NOT NULL, CHECK(state='active' OR app_key IS NULL))"
                   << "INSERT INTO activity_v2 SELECT id,start,end,elapsed,app_key,state FROM activity"
                   << "DROP TABLE activity" << "DROP TABLE apps"
                   << "ALTER TABLE apps_v2 RENAME TO apps" << "ALTER TABLE activity_v2 RENAME TO activity";
        }else{
            schema << "CREATE TABLE apps (key TEXT PRIMARY KEY, name TEXT NOT NULL)"
                   << "CREATE TABLE app_rules (app_key TEXT PRIMARY KEY REFERENCES apps(key) ON DELETE CASCADE, category_id INTEGER NOT NULL REFERENCES categories(id))"
                   << "CREATE TABLE activity (id INTEGER PRIMARY KEY, start INTEGER NOT NULL, end INTEGER NOT NULL CHECK(end>=start), elapsed INTEGER NOT NULL CHECK(elapsed>=0), app_key TEXT REFERENCES apps(key), state TEXT NOT NULL, CHECK(state='active' OR app_key IS NULL))";
        }
    }
    schema << "CREATE INDEX IF NOT EXISTS activity_end ON activity(end)"
           << "CREATE INDEX IF NOT EXISTS activity_start ON activity(start)"
           << "CREATE TABLE IF NOT EXISTS sessions (id TEXT PRIMARY KEY, label TEXT NOT NULL, mode TEXT NOT NULL, status TEXT NOT NULL, started INTEGER NOT NULL, updated INTEGER NOT NULL, elapsed INTEGER NOT NULL CHECK(elapsed>=0), planned INTEGER NOT NULL)"
           << "CREATE UNIQUE INDEX IF NOT EXISTS one_live_session ON sessions((1)) WHERE status IN ('working','paused')"
           << "CREATE TABLE IF NOT EXISTS session_segments (session_id TEXT REFERENCES sessions(id) ON DELETE CASCADE, start INTEGER NOT NULL, end INTEGER NOT NULL CHECK(end>=start), elapsed INTEGER NOT NULL CHECK(elapsed>=0))"
           << "CREATE INDEX IF NOT EXISTS segment_start ON session_segments(start)"
           << "CREATE INDEX IF NOT EXISTS rule_category ON app_rules(category_id)"
           << "CREATE TABLE IF NOT EXISTS deep_sessions (session_id TEXT PRIMARY KEY REFERENCES sessions(id) ON DELETE CASCADE, label TEXT NOT NULL, start INTEGER NOT NULL, end INTEGER NOT NULL, elapsed INTEGER NOT NULL, queued INTEGER NOT NULL DEFAULT 0)"
           << "CREATE TABLE IF NOT EXISTS deep_work_spans (session_id TEXT NOT NULL REFERENCES deep_sessions(session_id) ON DELETE CASCADE, start INTEGER NOT NULL, end INTEGER NOT NULL, elapsed INTEGER NOT NULL)"
           << "CREATE INDEX IF NOT EXISTS deep_span_start ON deep_work_spans(start)"
           ;
    if(schemaVersion<4){
        schema << "ALTER TABLE categories ADD COLUMN is_productive INTEGER NOT NULL DEFAULT 0 CHECK(is_productive IN(0,1))"
               << "UPDATE categories SET is_productive=1 WHERE id=1"
               << "INSERT OR IGNORE INTO categories(name,is_restricted,is_productive) VALUES('Meeting',0,1),('Reading',0,1),('Break',0,0)"
               << "CREATE TABLE title_rules(id INTEGER PRIMARY KEY,executable TEXT NOT NULL,pattern TEXT NOT NULL,mode TEXT NOT NULL CHECK(mode IN('regex','wildcard')),priority INTEGER NOT NULL,category_id INTEGER NOT NULL REFERENCES categories(id),enabled INTEGER NOT NULL CHECK(enabled IN(0,1)))"
               << "CREATE TABLE idle_blocks(id TEXT PRIMARY KEY,start INTEGER NOT NULL,end INTEGER,last_seen INTEGER NOT NULL,category_id INTEGER REFERENCES categories(id),status TEXT NOT NULL CHECK(status IN('open','pending','classified','discarded')))"
               << "ALTER TABLE activity ADD COLUMN category_override INTEGER REFERENCES categories(id)"
               << "ALTER TABLE activity ADD COLUMN context_rule_id INTEGER REFERENCES title_rules(id) ON DELETE SET NULL"
               << "ALTER TABLE activity ADD COLUMN source TEXT NOT NULL DEFAULT 'auto'"
               << "ALTER TABLE activity ADD COLUMN idle_block_id TEXT REFERENCES idle_blocks(id) ON DELETE SET NULL"
               << "CREATE UNIQUE INDEX activity_idle_link ON activity(idle_block_id)"
               << "ALTER TABLE deep_sessions ADD COLUMN ready_for_sync INTEGER NOT NULL DEFAULT 1 CHECK(ready_for_sync IN(0,1))"
               << "CREATE TABLE interventions(id INTEGER PRIMARY KEY,time INTEGER NOT NULL,app_key TEXT NOT NULL,session_id TEXT REFERENCES sessions(id) ON DELETE SET NULL,category_id INTEGER REFERENCES categories(id),rule_id INTEGER REFERENCES title_rules(id) ON DELETE SET NULL,action TEXT NOT NULL,outcome TEXT NOT NULL)"
               << "CREATE INDEX intervention_time ON interventions(time)"
               << "CREATE TABLE daily_achievements(day TEXT PRIMARY KEY,goal INTEGER NOT NULL,reached_at INTEGER NOT NULL)";
    }
    // Translate unchanged factory names while preserving IDs, rules and custom names.
    schema << "UPDATE categories SET name='Meeting' WHERE id=4 AND name='Reunión' AND NOT EXISTS(SELECT 1 FROM categories WHERE name='Meeting')"
           << "UPDATE categories SET name='Reading' WHERE id=5 AND name='Lectura' AND NOT EXISTS(SELECT 1 FROM categories WHERE name='Reading')"
           << "UPDATE categories SET name='Break' WHERE id=6 AND name='Descanso' AND NOT EXISTS(SELECT 1 FROM categories WHERE name='Break')"
           << "CREATE INDEX IF NOT EXISTS session_segment_range ON session_segments(session_id,end)"
           << "CREATE INDEX IF NOT EXISTS segment_end ON session_segments(end)"
           << "CREATE INDEX IF NOT EXISTS activity_app_range ON activity(app_key,end)"
           << "PRAGMA user_version=4";
    for (const auto& sql : schema) if (!run(sql)) { db_.rollback(); return; }
    if (!run("UPDATE sessions SET status='interrupted' WHERE status IN ('working','paused')") || !db_.commit()) { db_.rollback(); emit error("Could not complete database recovery."); return; }
    run("UPDATE idle_blocks SET end=MAX(start,last_seen),status='pending' WHERE status='open'");
    loadRules();
    createBackup();
    // Previously deferred idle questions stay available on demand; reopening
    // the app must not start replaying a backlog of modal questions.
    emit ready();loadDeepPending();loadDeepContexts();
}
void LocalRepository::append(QVector<Interval> intervals) {
    if (!db_.isOpen() || intervals.isEmpty()) return;
    if (!db_.transaction()) { emit error(db_.lastError().text()); return; }
    auto failure = [this](const QSqlQuery& q) { db_.rollback(); emit error("Activity could not be saved: " + q.lastError().text()); };
    bool rulesDirty=false;
    for (const auto& i : intervals) {
        if (i.end < i.start || i.elapsed < 0 || i.elapsed > 3000) continue;
        QString key = i.state == "active" ? i.key : QString();
        QSqlQuery q(db_);
        if (!key.isEmpty()) {
            q.prepare("INSERT INTO apps(key,name) VALUES(?,?) ON CONFLICT(key) DO NOTHING");
            q.addBindValue(key); q.addBindValue(i.name);
            if (!q.exec()) { failure(q); return; }
            rulesDirty=rulesDirty||q.numRowsAffected()>0;
            q.prepare("UPDATE apps SET name=? WHERE key=? AND name<>?");q.addBindValue(i.name);q.addBindValue(key);q.addBindValue(i.name);
            if(!q.exec()){failure(q);return;}rulesDirty=rulesDirty||q.numRowsAffected()>0;
        }
        q.exec("SELECT id,end,elapsed,app_key,state,start,COALESCE(category_override,0),COALESCE(context_rule_id,0),source FROM activity ORDER BY id DESC LIMIT 1");
        bool merge = q.next() && q.value(1).toLongLong() == i.start && q.value(3).toString() == key && q.value(4).toString() == i.state && (i.end - q.value(5).toLongLong()) < 60000 && q.value(6).toLongLong()==i.categoryOverride && q.value(7).toLongLong()==i.contextRule && q.value(8).toString()=="auto";
        auto id = merge ? q.value(0).toLongLong() : 0;
        if (merge) {
            q.prepare("UPDATE activity SET end=?,elapsed=elapsed+? WHERE id=?");
            q.addBindValue(i.end); q.addBindValue(i.elapsed); q.addBindValue(id);
        } else {
            q.prepare("INSERT INTO activity(start,end,elapsed,app_key,state,category_override,context_rule_id) VALUES(?,?,?,?,?,?,?)");
            q.addBindValue(i.start); q.addBindValue(i.end); q.addBindValue(i.elapsed);
            q.addBindValue(key.isEmpty() ? QVariant() : QVariant(key)); q.addBindValue(i.state);q.addBindValue(i.categoryOverride>0?QVariant(i.categoryOverride):QVariant());q.addBindValue(i.contextRule>0?QVariant(i.contextRule):QVariant());
        }
        if (!q.exec()) { failure(q); return; }
    }
    if (!db_.commit()) { db_.rollback(); emit error("Activity commit failed: " + db_.lastError().text()); }
    else {reportCache_.clear();heatmapCache_.clear();if(rulesDirty)loadRules();}
}
void LocalRepository::saveSession(Session s) {
    if (!db_.isOpen()) return;
    if (!db_.transaction()) { emit error(db_.lastError().text()); return; }
    QSqlQuery old(db_); old.prepare("SELECT updated,elapsed FROM sessions WHERE id=?"); old.addBindValue(s.id);
    if (!old.exec()) { db_.rollback(); emit error(old.lastError().text()); return; }
    if (old.next()) {
        auto previous = old.value(0).toLongLong();
        auto delta = s.elapsed - old.value(1).toLongLong();
        if (delta > 0 && s.updated > previous && s.mode!="break") {
            QSqlQuery segment(db_);segment.prepare("SELECT rowid,start FROM session_segments WHERE session_id=? AND end=? ORDER BY rowid DESC LIMIT 1");segment.addBindValue(s.id);segment.addBindValue(previous);
            qint64 mergeId=0;if(segment.exec()&&segment.next()&&s.updated-segment.value(1).toLongLong()<=60000)mergeId=segment.value(0).toLongLong();segment.finish();
            if(mergeId){segment.prepare("UPDATE session_segments SET end=?,elapsed=elapsed+? WHERE rowid=?");segment.addBindValue(s.updated);segment.addBindValue(delta);segment.addBindValue(mergeId);}
            else {segment.prepare("INSERT INTO session_segments VALUES(?,?,?,?)");segment.addBindValue(s.id);segment.addBindValue(previous);segment.addBindValue(s.updated);segment.addBindValue(delta);}
            if (!segment.exec()) { db_.rollback(); emit error(segment.lastError().text()); return; }
        }
    }
    QSqlQuery q(db_);
    q.prepare("INSERT INTO sessions VALUES(?,?,?,?,?,?,?,?) ON CONFLICT(id) DO UPDATE SET status=excluded.status,updated=excluded.updated,elapsed=excluded.elapsed");
    q.addBindValue(s.id); q.addBindValue(s.label); q.addBindValue(s.mode); q.addBindValue(s.status);
    q.addBindValue(s.started); q.addBindValue(s.updated); q.addBindValue(s.elapsed); q.addBindValue(s.planned);
    if(!q.exec()){db_.rollback();emit error("Session could not be saved: "+q.lastError().text());return;}
    bool deep=s.status=="completed"&&s.mode!="break"&&s.elapsed>=600000;
    bool inserted=false;
    if(deep){
        q.prepare("INSERT OR IGNORE INTO deep_sessions(session_id,label,start,end,elapsed,ready_for_sync) VALUES(?,?,?,?,?,?)");q.addBindValue(s.id);q.addBindValue(s.label);q.addBindValue(s.started);q.addBindValue(s.updated);q.addBindValue(s.elapsed);q.addBindValue(s.elapsed>600000?0:1);
        if(!q.exec()){db_.rollback();emit error(q.lastError().text());return;}inserted=q.numRowsAffected()>0;
        if(inserted){
            QSqlQuery segments(db_);segments.prepare("SELECT start,end,elapsed FROM session_segments WHERE session_id=? AND elapsed>0 AND end>start ORDER BY start");segments.addBindValue(s.id);
            if(!segments.exec()){db_.rollback();emit error(segments.lastError().text());return;}
            qint64 a=0,b=0,ms=0;
            auto save=[&]{if(b<=a||ms<=0)return true;QSqlQuery span(db_);span.prepare("INSERT INTO deep_work_spans VALUES(?,?,?,?)");span.addBindValue(s.id);span.addBindValue(a);span.addBindValue(b);span.addBindValue(ms);return span.exec();};
            while(segments.next()){auto from=segments.value(0).toLongLong(),to=segments.value(1).toLongLong(),delta=segments.value(2).toLongLong();if(ms>0&&from==b){b=to;ms+=delta;}else{if(!save()){db_.rollback();emit error("Could not save focus spans.");return;}a=from;b=to;ms=delta;}}
            if(!save()){db_.rollback();emit error("Could not save focus spans.");return;}
        }
    }
    q.finish();if(!db_.commit()){db_.rollback();emit error("Session commit failed: "+db_.lastError().text());return;}
    if(inserted){
        if(s.elapsed>600000)emit deepContextRequested(s);
        emit activityChanged();loadDeepPending();
    }

}
void LocalRepository::load(qint64 start,qint64 end){
    if(!db_.isOpen()||end<=start)return;Snapshot result;QSqlQuery q(db_);
    auto base=QString(" FROM activity a LEFT JOIN apps p ON p.key=a.app_key LEFT JOIN app_rules r ON r.app_key=a.app_key LEFT JOIN categories c ON c.id=COALESCE(a.category_override,r.category_id) WHERE a.end>? AND a.start<? AND a.end>a.start");
    auto clip=QString("a.elapsed*(MIN(a.end,%1)-MAX(a.start,%2))/(a.end-a.start)").arg(end).arg(start);
    q.prepare("SELECT COALESCE(SUM(CASE WHEN a.state='active' THEN "+clip+" ELSE 0 END),0),COALESCE(SUM(CASE WHEN a.state='idle' THEN "+clip+" ELSE 0 END),0),COALESCE(SUM(CASE WHEN a.state='active' AND c.is_restricted=1 THEN "+clip+" ELSE 0 END),0),COALESCE(SUM(CASE WHEN a.state='active' AND c.is_productive=1 AND c.is_restricted=0 THEN "+clip+" ELSE 0 END),0),COALESCE(SUM(CASE WHEN a.state='active' AND a.source='manual_idle' THEN "+clip+" ELSE 0 END),0)"+base);q.addBindValue(start);q.addBindValue(end);qint64 productive=0;
    if(q.exec()&&q.next()){result.active=q.value(0).toLongLong();result.idle=q.value(1).toLongLong();result.distracting=q.value(2).toLongLong();productive=q.value(3).toLongLong();result.manual=q.value(4).toLongLong();result.observed=result.active-result.manual;}q.finish();
    q.prepare("SELECT p.key,p.name,COALESCE(c.name,'Uncategorized'),COALESCE(c.id,0),SUM("+clip+")"+base+" AND a.state='active' GROUP BY p.key,p.name,c.id,c.name ORDER BY SUM("+clip+") DESC LIMIT 200");q.addBindValue(start);q.addBindValue(end);if(q.exec())while(q.next())result.apps.append({q.value(0).toString(),q.value(1).toString(),q.value(2).toString(),q.value(4).toLongLong(),q.value(3).toLongLong()});q.finish();
    q.prepare("SELECT MAX(a.start,?),MIN(a.end,?),"+clip+",COALESCE(p.name,''),a.state"+base+" ORDER BY a.start DESC,a.id DESC LIMIT 500");q.addBindValue(start);q.addBindValue(end);q.addBindValue(start);q.addBindValue(end);if(q.exec())while(q.next())result.timeline.prepend({q.value(0).toLongLong(),q.value(1).toLongLong(),q.value(2).toLongLong(),q.value(3).toString(),q.value(4).toString()});q.finish();
    q.prepare("SELECT COALESCE(SUM(elapsed*(MIN(end,?)-MAX(start,?))/(end-start)),0) FROM session_segments WHERE end>? AND start<? AND end>start");q.addBindValue(end);q.addBindValue(start);q.addBindValue(start);q.addBindValue(end);if(q.exec()&&q.next())result.focused=q.value(0).toLongLong();q.finish();
    q.prepare("SELECT label,status,mode,started,elapsed FROM sessions WHERE started<? AND updated>=? ORDER BY started DESC LIMIT 100");q.addBindValue(end);q.addBindValue(start);if(q.exec())while(q.next())result.sessions.append({q.value(0).toString(),q.value(1).toString(),q.value(2).toString(),q.value(3).toLongLong(),q.value(4).toLongLong()});q.finish();
    q.prepare("SELECT COALESCE(SUM(MIN(COALESCE(end,last_seen),?)-MAX(start,?)),0) FROM idle_blocks WHERE COALESCE(end,last_seen)>? AND start<? AND status IN('open','pending')");q.addBindValue(end);q.addBindValue(start);q.addBindValue(start);q.addBindValue(end);if(q.exec()&&q.next())result.idle+=q.value(0).toLongLong();q.finish();
    emit productiveToday(productive);
    if(goalMs_>0&&productive>=goalMs_){q.prepare("INSERT OR IGNORE INTO daily_achievements VALUES(?,?,?)");q.addBindValue(QDateTime::fromMSecsSinceEpoch(start).date().toString(Qt::ISODate));q.addBindValue(goalMs_);q.addBindValue(QDateTime::currentMSecsSinceEpoch());if(q.exec()&&q.numRowsAffected()>0)emit dailyGoalReached(productive,goalMs_);}
    emit snapshot(result);
}
void LocalRepository::loadRules(){
    if(!db_.isOpen())return;
    RuleSet rules;QSqlQuery q(db_);
    if(!q.exec("SELECT id,name,is_restricted,is_productive FROM categories ORDER BY id")){emit error(q.lastError().text());return;}
    while(q.next())rules.categories.append({q.value(0).toLongLong(),q.value(1).toString(),q.value(2).toBool(),q.value(3).toBool()});
    if(!q.exec("SELECT a.key,a.name,COALESCE(r.category_id,0),COALESCE(c.is_restricted,0) FROM apps a LEFT JOIN app_rules r ON r.app_key=a.key LEFT JOIN categories c ON c.id=r.category_id ORDER BY a.name COLLATE NOCASE,a.key")){emit error(q.lastError().text());return;}
    while(q.next())rules.apps.append({q.value(0).toString(),q.value(1).toString(),q.value(2).toLongLong(),q.value(3).toBool()});
    if(!q.exec("SELECT id,executable,pattern,mode,priority,category_id,enabled FROM title_rules ORDER BY priority DESC,id ASC")){emit error(q.lastError().text());return;}
    while(q.next())rules.titles.append({q.value(0).toLongLong(),q.value(1).toString(),q.value(2).toString(),q.value(3).toString(),q.value(4).toInt(),q.value(5).toLongLong(),q.value(6).toBool()});
    emit rulesChanged(rules);
}
void LocalRepository::deleteCategory(qint64 id){
    if(id<=3){emit ruleError("The three core categories cannot be deleted.");return;}
    if(!db_.transaction()){emit ruleError(db_.lastError().text());return;}
    QSqlQuery q(db_);
    q.prepare("SELECT id FROM categories WHERE id=?");q.addBindValue(id);
    if(!q.exec()||!q.next()){q.finish();db_.rollback();emit ruleError("That category no longer exists.");return;}
    q.finish();
    for(const auto& table:{"app_rules","title_rules","idle_blocks","interventions","activity"}){
        auto column=QString(table)=="activity"?"category_override":"category_id";
        q.prepare(QString("UPDATE %1 SET %2=2 WHERE %2=?").arg(table,column));q.addBindValue(id);
        if(!q.exec()){auto message=q.lastError().text();q.finish();db_.rollback();emit ruleError("Could not move category assignments: "+message);return;}
        q.finish();
    }
    q.prepare("DELETE FROM categories WHERE id=?");q.addBindValue(id);
    if(!q.exec()){auto message=q.lastError().text();q.finish();db_.rollback();emit ruleError("Could not delete category: "+message);return;}
    q.finish();
    if(!db_.commit()){db_.rollback();emit ruleError("Could not save category deletion.");return;}
    loadRules();emit activityChanged();
}
void LocalRepository::saveCategory(qint64 id,QString name,bool restricted){
    bool productive=false;QSqlQuery existing(db_);existing.prepare("SELECT is_productive FROM categories WHERE id=?");existing.addBindValue(id);if(existing.exec()&&existing.next())productive=existing.value(0).toBool();existing.finish();saveCategoryDetails(id,name,restricted,productive);
}
void LocalRepository::saveCategoryDetails(qint64 id,QString name,bool restricted,bool productive){
    name=name.trimmed();
    if(name.isEmpty()||name.size()>80||name.contains(QChar(0))){emit ruleError("Use a category name between 1 and 80 characters.");return;}
    if(!db_.isOpen()){emit ruleError("The database is not ready.");return;}
    QSqlQuery q(db_);
    if(id==0){q.prepare("INSERT INTO categories(name,is_restricted,is_productive) VALUES(?,?,?)");q.addBindValue(name);q.addBindValue(restricted?1:0);q.addBindValue(productive?1:0);}
    else {q.prepare("UPDATE categories SET name=?,is_restricted=?,is_productive=? WHERE id=?");q.addBindValue(name);q.addBindValue(restricted?1:0);q.addBindValue(productive?1:0);q.addBindValue(id);}
    if(!q.exec()){emit ruleError("Category could not be saved. Names must be unique. "+q.lastError().text());return;}
    if(id!=0&&q.numRowsAffected()!=1){emit ruleError("That category no longer exists.");return;}
    auto saved=id==0?q.lastInsertId().toLongLong():id;q.finish();loadRules();emit categorySaved(saved);
}
void LocalRepository::assignCategory(QString key,QString name,qint64 categoryId){
    if(key.isEmpty()||name.isEmpty()||categoryId<0){emit ruleError("Choose an application and a valid category.");return;}
    if(!db_.transaction()){emit ruleError(db_.lastError().text());return;}
    QSqlQuery q(db_);q.prepare("INSERT INTO apps(key,name) VALUES(?,?) ON CONFLICT(key) DO UPDATE SET name=excluded.name");q.addBindValue(key);q.addBindValue(name);
    if(!q.exec()){db_.rollback();emit ruleError(q.lastError().text());return;}
    if(categoryId==0){q.prepare("DELETE FROM app_rules WHERE app_key=?");q.addBindValue(key);}
    else{q.prepare("INSERT INTO app_rules(app_key,category_id) VALUES(?,?) ON CONFLICT(app_key) DO UPDATE SET category_id=excluded.category_id");q.addBindValue(key);q.addBindValue(categoryId);}
    if(!q.exec()){db_.rollback();emit ruleError("App category could not be saved: "+q.lastError().text());return;}
    q.finish();if(!db_.commit()){db_.rollback();emit ruleError(db_.lastError().text());return;}loadRules();
}
static QString csv(QString value) {
    if (!value.isEmpty() && QString("=+-@\t\r\n").contains(value.front())) value.prepend('\'');
    value.replace('"',"\"\""); return '"'+value+'"';
}
void LocalRepository::exportCsv(QString path, qint64 start, qint64 end) {
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly)) { emit error("Cannot open export destination."); return; }
    QTextStream out(&file); out.setEncoding(QStringConverter::Utf8);
    out << "start_utc,end_utc,application,state,category,elapsed_seconds\n";
    QSqlQuery q(db_);
    q.prepare("SELECT a.start,a.end,COALESCE(p.name,''),a.state,CASE WHEN a.state='active' THEN COALESCE(c.name,'Uncategorized') ELSE '' END,a.elapsed FROM activity a LEFT JOIN apps p ON p.key=a.app_key LEFT JOIN app_rules r ON r.app_key=p.key LEFT JOIN categories c ON c.id=COALESCE(a.category_override,r.category_id) WHERE a.end>? AND a.start<? ORDER BY a.start");
    q.addBindValue(start); q.addBindValue(end);
    if (!q.exec()) { emit error(q.lastError().text()); return; }
    while(q.next()) {
        auto a=q.value(0).toLongLong(), b=q.value(1).toLongLong();
        auto ms=b>a ? q.value(5).toLongLong()*overlap(a,b,start,end)/(b-a) : 0;
        out << csv(QDateTime::fromMSecsSinceEpoch(std::max(a,start),Qt::UTC).toString(Qt::ISODateWithMs)) << ','
            << csv(QDateTime::fromMSecsSinceEpoch(std::min(b,end),Qt::UTC).toString(Qt::ISODateWithMs)) << ','
            << csv(q.value(2).toString()) << ',' << csv(q.value(3).toString()) << ',' << csv(q.value(4).toString()) << ',' << QString::number(ms/1000.0,'f',3) << '\n';
    }
    out.flush();
    if (!file.commit()) { emit error("Could not finish CSV export."); return; }
    emit exported(path);
}
void LocalRepository::clearData() {
    if (!db_.transaction()) { emit error(db_.lastError().text()); return; }
    if (!run("DELETE FROM interventions") || !run("DELETE FROM daily_achievements") || !run("DELETE FROM deep_work_spans") || !run("DELETE FROM deep_sessions") || !run("DELETE FROM session_segments") || !run("DELETE FROM sessions") || !run("DELETE FROM activity") || !run("DELETE FROM idle_blocks") || !run("DELETE FROM app_rules") || !run("DELETE FROM apps") || !db_.commit()) { db_.rollback(); return; }
    run("PRAGMA wal_checkpoint(TRUNCATE)"); run("VACUUM");loadRules();
}
void LocalRepository::createBackup(QString path){
    bool automatic=path.isEmpty();auto directory=QFileInfo(path_).absolutePath()+"/backups";
    if(automatic){path=directory+"/daily-"+QDate::currentDate().toString(Qt::ISODate)+".sqlite";if(QFileInfo::exists(path))return;}
    QString message;if(!profile::snapshot(db_,path,message)){emit reportError("Backup failed: "+message);return;}
    if(automatic){auto dir=QDir(directory);auto files=dir.entryList({"daily-????-??-??.sqlite"},QDir::Files,QDir::Name);while(files.size()>14){dir.remove(files.takeFirst());}}
    else emit backupSaved(path);
}
void LocalRepository::shutdown() {
    if (db_.isValid()) { db_.close(); db_=QSqlDatabase(); QSqlDatabase::removeDatabase(connection_); }
}
