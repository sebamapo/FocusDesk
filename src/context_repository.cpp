#include "repository.h"
#include "context_rules.h"
#include <QSqlQuery>
#include <QSqlError>
#include <QDateTime>
#include <QScopeGuard>
using namespace focusdesk;
void LocalRepository::saveTitleRule(TitleRule rule){
    rule.pattern=rule.pattern.trimmed();rule.executable=rule.executable.trimmed().toLower();
    auto expression=titleExpression(rule);
    if(rule.pattern.isEmpty()||rule.pattern.size()>256||(rule.mode!="regex"&&rule.mode!="wildcard")||!expression.isValid()||rule.categoryId<=0||rule.priority<0||rule.priority>999){emit ruleError("Invalid rule: check the pattern, category and priority (0–999). "+expression.errorString());return;}
    QSqlQuery q(db_);q.prepare(rule.id?"UPDATE title_rules SET executable=?,pattern=?,mode=?,priority=?,category_id=?,enabled=? WHERE id=?":"INSERT INTO title_rules(executable,pattern,mode,priority,category_id,enabled) VALUES(?,?,?,?,?,?)");
    q.addBindValue(rule.executable);q.addBindValue(rule.pattern);q.addBindValue(rule.mode);q.addBindValue(rule.priority);q.addBindValue(rule.categoryId);q.addBindValue(rule.enabled?1:0);if(rule.id)q.addBindValue(rule.id);
    if(!q.exec()||q.numRowsAffected()!=1){emit ruleError("Could not save the rule. "+q.lastError().text());return;}
    auto id=rule.id?rule.id:q.lastInsertId().toLongLong();q.finish();loadRules();emit titleRuleSaved(id);
}
void LocalRepository::deleteTitleRule(qint64 id){QSqlQuery q(db_);q.prepare("DELETE FROM title_rules WHERE id=?");q.addBindValue(id);if(!q.exec()){emit ruleError(q.lastError().text());return;}q.finish();loadRules();}
void LocalRepository::beginIdle(IdleBlock block,qint64 observedAt){
    if(block.id.isEmpty()||block.start>observedAt)return;
    if(!db_.transaction()){emit error(db_.lastError().text());return;}auto rollback=qScopeGuard([this]{db_.rollback();});QSqlQuery q(db_);
    q.prepare("INSERT OR IGNORE INTO idle_blocks(id,start,last_seen,status) VALUES(?,?,?,'open')");q.addBindValue(block.id);q.addBindValue(block.start);q.addBindValue(observedAt);if(!q.exec()){emit error(q.lastError().text());return;}if(!q.numRowsAffected()){db_.rollback();rollback.dismiss();return;}
    // The confirmed away interval starts with the last input, including the grace period.
    q.prepare("DELETE FROM activity WHERE source='auto' AND start>=? AND start<?");q.addBindValue(block.start);q.addBindValue(observedAt);if(!q.exec()){emit error(q.lastError().text());return;}
    q.prepare("UPDATE activity SET elapsed=elapsed*(?-start)/(end-start),end=? WHERE source='auto' AND start<? AND end>?");q.addBindValue(block.start);q.addBindValue(block.start);q.addBindValue(block.start);q.addBindValue(block.start);if(!q.exec()){emit error(q.lastError().text());return;}
    q.finish();if(!db_.commit()){emit error(db_.lastError().text());return;}rollback.dismiss();emit activityChanged();
}
void LocalRepository::touchIdle(QString id,qint64 time){QSqlQuery q(db_);q.prepare("UPDATE idle_blocks SET last_seen=MAX(last_seen,?) WHERE id=? AND status='open'");q.addBindValue(time);q.addBindValue(id);q.exec();}
void LocalRepository::endIdle(QString id,qint64 time){
    QSqlQuery q(db_);q.prepare("UPDATE idle_blocks SET end=MAX(start,?),last_seen=?,status='pending' WHERE id=? AND status='open'");q.addBindValue(time);q.addBindValue(time);q.addBindValue(id);
    if(!q.exec()){emit reportError(q.lastError().text());return;}
    if(!q.numRowsAffected())return;
    q.finish();
    // Automatically ask only about the absence that just ended. Older pending
    // blocks remain available through the explicit Classify pending blocks action.
    q.prepare("SELECT id,start,end FROM idle_blocks WHERE id=? AND status='pending' AND end>start");q.addBindValue(id);
    if(!q.exec()){emit reportError(q.lastError().text());return;}
    if(q.next())emit idleReturned({q.value(0).toString(),q.value(1).toLongLong(),q.value(2).toLongLong()});
}
void LocalRepository::loadPendingIdle(){QSqlQuery q(db_);if(q.exec("SELECT id,start,end FROM idle_blocks WHERE status='pending' AND end>start ORDER BY start LIMIT 100"))while(q.next())emit idleReturned({q.value(0).toString(),q.value(1).toLongLong(),q.value(2).toLongLong()});}
void LocalRepository::classifyIdle(QString id,qint64 category){
    if(!db_.transaction()){emit ruleError(db_.lastError().text());return;}auto rollback=qScopeGuard([this]{db_.rollback();});QSqlQuery q(db_);q.prepare("SELECT b.start,b.end,c.name FROM idle_blocks b JOIN categories c ON c.id=? WHERE b.id=? AND b.status='pending' AND b.end>b.start");q.addBindValue(category);q.addBindValue(id);if(!q.exec()||!q.next()){emit ruleError("Select a category and a valid pending block.");return;}
    auto start=q.value(0).toLongLong(),end=q.value(1).toLongLong();auto name=q.value(2).toString(),key="manual:"+id;q.finish();
    q.prepare("INSERT INTO apps(key,name) VALUES(?,?)");q.addBindValue(key);q.addBindValue(name);if(!q.exec()){emit ruleError(q.lastError().text());return;}
    q.prepare("INSERT INTO activity(start,end,elapsed,app_key,state,category_override,source,idle_block_id) VALUES(?,?,?,?,'active',?,'manual_idle',?)");q.addBindValue(start);q.addBindValue(end);q.addBindValue(end-start);q.addBindValue(key);q.addBindValue(category);q.addBindValue(id);if(!q.exec()){emit ruleError(q.lastError().text());return;}
    q.prepare("UPDATE idle_blocks SET status='classified',category_id=? WHERE id=? AND status='pending'");q.addBindValue(category);q.addBindValue(id);if(!q.exec()){emit ruleError(q.lastError().text());return;}q.finish();
    if(!db_.commit()){emit ruleError(db_.lastError().text());return;}rollback.dismiss();emit idleSaved(id);emit activityChanged();loadRules();
}
void LocalRepository::discardIdle(QString id){QSqlQuery q(db_);q.prepare("UPDATE idle_blocks SET status='discarded' WHERE id=? AND status='pending'");q.addBindValue(id);if(!q.exec()){emit ruleError(q.lastError().text());return;}if(q.numRowsAffected())emit idleSaved(id);}
void LocalRepository::auditIntervention(Intervention event){QSqlQuery q(db_);q.prepare("INSERT INTO interventions(time,app_key,session_id,category_id,rule_id,action,outcome) VALUES(?,?,?,?,?,?,?)");q.addBindValue(event.time);q.addBindValue(event.key);q.addBindValue(event.session.isEmpty()?QVariant():QVariant(event.session));q.addBindValue(event.category>0?QVariant(event.category):QVariant());q.addBindValue(event.rule>0?QVariant(event.rule):QVariant());q.addBindValue(event.action);q.addBindValue(event.outcome);if(!q.exec()){emit reportError(q.lastError().text());return;}emit activityChanged();}
void LocalRepository::loadDeepContexts(){QSqlQuery q(db_);if(q.exec("SELECT session_id,label,start,end,elapsed FROM deep_sessions WHERE ready_for_sync=0 AND queued=0 ORDER BY start LIMIT 100"))while(q.next())emit deepContextRequested({q.value(0).toString(),q.value(1).toString(),"countdown","completed",q.value(2).toLongLong(),q.value(3).toLongLong(),q.value(4).toLongLong(),0});}
void LocalRepository::saveDeepContext(QString id,QString summary){
    summary=summary.trimmed();if(summary.size()>160){emit ruleError("Use a title of up to 160 characters.");return;}QSqlQuery q(db_);q.prepare("UPDATE deep_sessions SET label=CASE WHEN ?='' THEN label ELSE ? END,ready_for_sync=1 WHERE session_id=? AND queued=0 AND ready_for_sync=0");q.addBindValue(summary);q.addBindValue(summary);q.addBindValue(id);if(!q.exec()){emit ruleError(q.lastError().text());return;}if(!q.numRowsAffected()){emit ruleError("This session context has already been saved.");return;}q.finish();emit deepContextSaved(id);loadDeepPending();
}
void LocalRepository::setDailyGoal(qint64 ms){goalMs_=ms>0?std::clamp<qint64>(ms,900000,57600000):0;}
