#include "profile_storage.h"
#include <QSqlQuery>
#include <QSqlError>
#include <QFile>
#include <QFileInfo>
#include <QDir>
#include <QSaveFile>
#include <QUuid>
#include <QLockFile>
#include <QDateTime>
#include <QScopeGuard>
namespace {
bool copyAtomic(const QString& from,const QString& to,QString& error){QFile in(from);QSaveFile out(to);if(!in.open(QIODevice::ReadOnly)||!out.open(QIODevice::WriteOnly)){error="Cannot read the backup or write the destination.";return false;}while(!in.atEnd()){auto bytes=in.read(1024*1024);if(bytes.isEmpty()&&in.error()!=QFile::NoError){error=in.errorString();return false;}if(out.write(bytes)!=bytes.size()){error=out.errorString();return false;}}if(!out.commit()){error=out.errorString();return false;}return true;}
}
bool profile::validate(const QString& path,QString& error){
    if(!QFileInfo::exists(path)||QFileInfo(path).size()<100){error="Choose an existing FocusDesk SQLite backup.";return false;}
    auto name=QUuid::createUuid().toString();bool valid=false;
    {auto db=QSqlDatabase::addDatabase("QSQLITE",name);db.setConnectOptions("QSQLITE_OPEN_READONLY");db.setDatabaseName(path);if(db.open()){QSqlQuery q(db);if(q.exec("PRAGMA integrity_check")&&q.next()&&q.value(0).toString()=="ok"&&q.exec("PRAGMA user_version")&&q.next()&&q.value(0).toInt()>=1&&q.value(0).toInt()<=4&&q.exec("SELECT id,label FROM sessions LIMIT 1")&&q.exec("SELECT start,end,elapsed FROM activity LIMIT 1"))valid=true;q.finish();db.close();}}
    QSqlDatabase::removeDatabase(name);if(!valid)error="This is not a healthy, compatible FocusDesk database.";return valid;
}
bool profile::snapshot(QSqlDatabase db,const QString& destination,QString& error){
    auto target=QFileInfo(destination).absoluteFilePath();if(target==QFileInfo(db.databaseName()).absoluteFilePath()){error="Choose a different file from the live database.";return false;}
    QDir().mkpath(QFileInfo(target).absolutePath());auto stage=target+".staging-"+QUuid::createUuid().toString(QUuid::WithoutBraces);QSqlQuery query(db);query.prepare("VACUUM INTO ?");query.addBindValue(stage);
    if(!query.exec()){error=query.lastError().text();QFile::remove(stage);return false;}query.finish();bool ok=copyAtomic(stage,target,error);QFile::remove(stage);return ok;
}
bool profile::restore(const QString& source,const QString& directory,QString& error){
    if(!validate(source,error))return false;auto target=QDir(directory).filePath("focusdesk.sqlite");if(QFileInfo(source).absoluteFilePath()==QFileInfo(target).absoluteFilePath()){error="Select a backup, not the live database.";return false;}
    QDir().mkpath(directory);auto name=QUuid::createUuid().toString();bool ready=true;
    auto stage=target+".restore-"+name;auto cleanup=qScopeGuard([&]{QFile::remove(stage);});
    {auto input=QSqlDatabase::addDatabase("QSQLITE",name);input.setConnectOptions("QSQLITE_OPEN_READONLY");input.setDatabaseName(source);if(input.open())ready=snapshot(input,stage,error);else{error=input.lastError().text();ready=false;}input.close();}QSqlDatabase::removeDatabase(name);
    if(!ready||!validate(stage,error))return false;
    QString health;
    if(QFileInfo::exists(target)&&!validate(target,health)){
        auto backup=QDir(directory).filePath("backups/corrupt-before-restore-"+name+".sqlite");QDir().mkpath(QFileInfo(backup).absolutePath());
        if(!copyAtomic(target,backup,error))return false;
        for(const auto& suffix:{"-wal","-shm"})if(QFileInfo::exists(target+suffix)&&!copyAtomic(target+suffix,backup+suffix,error))return false;
    }else if(QFileInfo::exists(target)){
        {auto db=QSqlDatabase::addDatabase("QSQLITE",name);db.setDatabaseName(target);if(!db.open()){error=db.lastError().text();ready=false;}else{QSqlQuery q(db);if(!q.exec("PRAGMA wal_checkpoint(TRUNCATE)")||!q.next()||q.value(0).toInt()!=0){error="Close other programs using the database before restoring.";ready=false;}q.finish();if(ready){auto backup=QDir(directory).filePath("backups/before-restore-"+QDateTime::currentDateTimeUtc().toString("yyyyMMdd-HHmmss-zzz")+".sqlite");ready=snapshot(db,backup,error);}db.close();}}
        QSqlDatabase::removeDatabase(name);
    }
    if(!ready)return false;
    // The profile lock is held by the caller and SQLite connections are closed.
    if(QFileInfo::exists(target+"-wal")&&!QFile::remove(target+"-wal")){error="Could not remove the old WAL file.";return false;}
    if(QFileInfo::exists(target+"-shm")&&!QFile::remove(target+"-shm")){error="Could not remove the old SQLite shared-memory file.";return false;}
    return copyAtomic(stage,target,error);
}
bool profile::importLegacy(const QString& sourceDirectory,const QString& directory,QString& error){
    QLockFile lock(QDir(sourceDirectory).filePath("focusdesk.lock"));lock.setStaleLockTime(0);if(!lock.tryLock(100)){error="Quit the earlier FocusDesk version from its tray menu first.";return false;}
    auto source=QDir(sourceDirectory).filePath("focusdesk.sqlite");if(!validate(source,error))return false;
    auto target=QDir(directory).filePath("focusdesk.sqlite");if(QFileInfo::exists(target)){error="Import is available only into an empty profile. Use database restore for an existing profile.";return false;}
    auto name=QUuid::createUuid().toString();bool ok=false;
    {auto db=QSqlDatabase::addDatabase("QSQLITE",name);db.setDatabaseName(source);if(db.open()){ok=snapshot(db,target,error);db.close();}else error=db.lastError().text();}QSqlDatabase::removeDatabase(name);
    if(!ok)return false;
    for(const auto& file:{"preferences.ini","calendar-cache.json"}){auto from=QDir(sourceDirectory).filePath(file);if(QFileInfo::exists(from)&&!copyAtomic(from,QDir(directory).filePath(file),error)){QFile::remove(target);return false;}}
    return true;
}
