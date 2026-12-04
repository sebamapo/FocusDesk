#pragma once
#include "domain.h"
#include <QObject>
#include <QSqlDatabase>
#include <QHash>

class LocalRepository final : public QObject {
    Q_OBJECT
public:
    explicit LocalRepository(QString path, QObject* parent = nullptr);
    ~LocalRepository() override;
public slots:
    void open();
    void append(QVector<focusdesk::Interval> intervals);
    void saveSession(focusdesk::Session session);
    void load(qint64 start, qint64 end);
    void loadRules();
    void saveCategory(qint64 id, QString name, bool restricted);
    void deleteCategory(qint64 id);
    void assignCategory(QString key, QString name, qint64 categoryId);
    void saveCategoryDetails(qint64 id,QString name,bool restricted,bool productive);
    void saveTitleRule(focusdesk::TitleRule rule);
    void deleteTitleRule(qint64 id);
    void beginIdle(focusdesk::IdleBlock block,qint64 observedAt);
    void touchIdle(QString id,qint64 time);
    void endIdle(QString id,qint64 time);
    void classifyIdle(QString id,qint64 category);
    void discardIdle(QString id);
    void loadPendingIdle();
    void auditIntervention(focusdesk::Intervention event);
    void saveDeepContext(QString id,QString summary);
    void loadDeepContexts();
    void setDailyGoal(qint64 milliseconds);
    void exportCsv(QString path, qint64 start, qint64 end);
    void loadActivity(focusdesk::ReportQuery query);
    void loadHeatmap(int year);
    void exportActivity(QString path,focusdesk::ReportQuery query);
    void loadDeepPending();
    void acknowledgeDeep(QString sessionId);
    void clearData();
    void createBackup(QString path={});
    void shutdown();
signals:
    void backupSaved(QString path);
    void ready();
    void snapshot(focusdesk::Snapshot result);
    void error(QString message);
    void exported(QString path);
    void rulesChanged(focusdesk::RuleSet rules);
    void ruleError(QString message);
    void categorySaved(qint64 id);
    void activityReport(focusdesk::ActivityReport report);
    void heatmapLoaded(focusdesk::HeatmapData data);
    void deepPending(QVector<focusdesk::Session> sessions);
    void activityChanged();
    void reportError(QString message);
    void productiveToday(qint64 elapsed);
    void titleRuleSaved(qint64 id);
    void idleReturned(focusdesk::IdleBlock block);
    void idleSaved(QString id);
    void deepContextRequested(focusdesk::Session session);
    void deepContextSaved(QString id);
    void dailyGoalReached(qint64 elapsed,qint64 goal);
private:
    bool buildReportRows(qint64 start,qint64 end,const QString& table,bool overlay=true);
    bool run(const QString& sql);
    QString path_, connection_;
    QSqlDatabase db_;
    qint64 goalMs_=0;
    QHash<QString,QString> reportCache_;
    QHash<int,focusdesk::HeatmapData> heatmapCache_;
};
