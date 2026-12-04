#pragma once
#include "domain.h"
#include "platform.h"
#include "repository.h"
#include <QElapsedTimer>
#include <QSettings>
#include <QThread>
#include <QTimer>
#include <QHash>
#include <functional>
#include <QRegularExpression>

class Controller final : public QObject {
    Q_OBJECT
public:
    explicit Controller(QString dataDirectory, bool preview, QObject* parent = nullptr);
    ~Controller() override;
    bool tracking() const { return tracking_; }
    bool ready() const { return ready_; }
    QSettings& settings() { return settings_; }
    PlatformServices& platform() { return platform_; }
    const focusdesk::Session& session() const { return focus_.session; }
    QString dataDirectory() const { return directory_; }
    void setConsent(bool enabled);
    void setTracking(bool enabled);
    void startFocus(QString label, int minutes, QString mode);
    void toggleFocus();
    void finishFocus(bool cancelled = false);
    void refresh();
    const focusdesk::RuleSet& rules()const{return rules_;}
    void saveCategory(qint64 id,QString name,bool restricted);
    void deleteCategory(qint64 id);
    void assignCategory(QString key,QString name,qint64 categoryId);
    void exclude(QString key);
    void exportCsv(QString path);
    void loadActivity(focusdesk::ReportQuery query);
    void loadHeatmap(int year);
    void exportActivity(QString path,focusdesk::ReportQuery query);
    void retryDeepSync();
    void acknowledgeDeep(QString id);
    void saveCategoryDetails(qint64 id,QString name,bool restricted,bool productive);
    void saveTitleRule(focusdesk::TitleRule rule);
    void deleteTitleRule(qint64 id);
    void classifyIdle(QString id,qint64 category);
    void discardIdle(QString id);
    void loadPendingIdle();
    void saveDeepContext(QString id,QString summary);
    void updateContextPreferences();
    bool idleActive()const{return idleActive_;}
    void backup(QString path);
    void erase();
    void shutdown();
signals:
    void writeIntervals(QVector<focusdesk::Interval> intervals);
    void writeSession(focusdesk::Session session);
    void requestLoad(qint64 start, qint64 end);
    void requestSaveCategory(qint64 id,QString name,bool restricted);
    void requestDeleteCategory(qint64 id);
    void requestAssignCategory(QString key,QString name,qint64 categoryId);
    void requestExport(QString path, qint64 start, qint64 end);
    void requestBackup(QString path);
    void backupSaved(QString path);
    void requestClear();
    void requestActivity(focusdesk::ReportQuery query);
    void requestHeatmap(int year);
    void requestActivityExport(QString path,focusdesk::ReportQuery query);
    void requestDeepPending();
    void requestDeepAck(QString id);
    void requestCategoryDetails(qint64 id,QString name,bool restricted,bool productive);
    void requestTitleRule(focusdesk::TitleRule rule);
    void requestDeleteTitleRule(qint64 id);
    void requestIdleBegin(focusdesk::IdleBlock block,qint64 observedAt);
    void requestIdleTouch(QString id,qint64 time);
    void requestIdleEnd(QString id,qint64 time);
    void requestIdleClassify(QString id,qint64 category);
    void requestIdleDiscard(QString id);
    void requestIdlePending();
    void writeIntervention(focusdesk::Intervention event);
    void requestDeepContext(QString id,QString summary);
    void requestGoalTarget(qint64 ms);
    void changed();
    void focusChanged();
    void timerCompleted(bool isBreak);
    void snapshot(focusdesk::Snapshot result);
    void error(QString message);
    void notice(QString title, QString message);
    void distractionBlocked(QString application, QString message, bool interventionRequested);
    void protectionPreferencesChanged();
    void storageReady();
    void rulesChanged();
    void ruleError(QString message);
    void categorySaved(qint64 id);
    void uncategorizedApp(QString key,QString name);
    void classificationChanged(QString explanation);
    void activityReport(focusdesk::ActivityReport report);
    void heatmapLoaded(focusdesk::HeatmapData data);
    void deepSyncRequested(QVector<focusdesk::Session> sessions);
    void activityChanged();
    void reportError(QString message);
    void productiveToday(qint64 elapsed);
    void titleRuleSaved(qint64 id);
    void idleReturned(focusdesk::IdleBlock block);
    void idleSaved(QString id);
    void deepContextRequested(focusdesk::Session session);
    void deepContextSaved(QString id);
private:
    friend class UiTests;
    void sample();
    focusdesk::Observation resolveContext(focusdesk::Observation current)const;
    bool processIdle(const focusdesk::Observation& current,qint64 now);
    void resumeFromIdle(qint64 now);
    void workAlerts(qint64 delta,const focusdesk::Observation& current);
    bool focusModeActive()const;
    void evaluateRestriction(const focusdesk::Observation& current);
    void focusTick();
    void advanceFocus(qint64 delta);
    void saveFocus();
    void flush();
    std::pair<qint64,qint64> today() const;
    QString directory_;
    QSettings settings_;
    PlatformServices platform_;
    QThread worker_;
    LocalRepository* repository_;
    QTimer sampleTimer_, focusTimer_;
    QElapsedTimer sampleClock_, focusTickClock_;
    QVector<focusdesk::Interval> pending_;
    focusdesk::Observation previous_;
    focusdesk::FocusClock focus_;
    focusdesk::RuleSet rules_;
    QHash<QString,focusdesk::AppRule> ruleCache_;
    std::function<bool(const focusdesk::Observation&)> minimize_;
    std::function<focusdesk::Observation()> observe_;
    std::function<bool(const focusdesk::Observation&)> close_;
    struct CompiledTitle{focusdesk::TitleRule rule;QRegularExpression expression;};
    QVector<CompiledTitle> titleCache_;
    QHash<qint64,focusdesk::Category> categoryCache_;
    focusdesk::IdleBlock idleBlock_;
    bool idleActive_=false,fatigueNotified_=false;
    qint64 idleHeartbeat_=0,continuousWork_=0;
    qint64 observationStart_=0;
    QString lastInterventionTag_;
    QElapsedTimer lastInterventionClock_;
    QString quickKey_,quickName_,classification_;
    QHash<QString,qint64> lastBlockedNotice_;
    bool rulesReady_=false;
    qint64 previousWall_ = 0, lastSave_ = 0, lastSummary_=0;
    bool tracking_ = false, ready_ = false, closed_ = false, preview_ = false;
};
