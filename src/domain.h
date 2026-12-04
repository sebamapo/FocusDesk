#pragma once
#include <QString>
#include <QMetaType>
#include <QVector>
#include <QtGlobal>
#include <algorithm>
#include <QDate>

namespace focusdesk {
struct Observation {
    QString key, name;
    QString state = "unknown";
    qint64 idleMs = 0;
    quintptr window = 0;
    quint32 processId = 0;
    QString title;
    qint64 contextCategory=0,contextRule=0;
};
struct Interval {
    qint64 start = 0, end = 0, elapsed = 0;
    QString key, name, state;
    qint64 categoryOverride=0,contextRule=0;
};
struct AppTotal { QString key, name, category; qint64 elapsed = 0; qint64 categoryId = 0; };
struct Category { qint64 id = 0; QString name; bool isRestricted = false; bool isProductive=false; };
struct TitleRule {qint64 id=0;QString executable,pattern,mode="wildcard";int priority=0;qint64 categoryId=0;bool enabled=true;};
struct IdleBlock {QString id;qint64 start=0,end=0;};
struct Intervention {qint64 time=0;QString key,session,action,outcome;qint64 category=0,rule=0;};
struct AppRule { QString key, name; qint64 categoryId = 0; bool isRestricted = false; };
struct RuleSet { QVector<Category> categories; QVector<AppRule> apps; QVector<TitleRule> titles; };
struct TimelineRow { qint64 start = 0, end = 0, elapsed = 0; QString name, state; };
struct SessionRow { QString label, status, mode; qint64 started = 0, elapsed = 0; };
struct Snapshot {
    qint64 active = 0, idle = 0, distracting = 0, focused = 0, observed=0, manual=0;
    QVector<AppTotal> apps;
    QVector<TimelineRow> timeline;
    QVector<SessionRow> sessions;
};
struct Session {
    QString id, label, mode = "countdown", status = "working";
    qint64 started = 0, updated = 0, elapsed = 0, planned = 0;
};
struct ReportQuery {
    qint64 start=0,end=0,category=-1;
    QDate day;
    quint64 revision=0;
    int page=0;
    bool original=false;
    qint64 previousStart=0,previousEnd=0;
};
struct ReportRow { qint64 start=0,end=0,elapsed=0,categoryId=0;QString key,name,category,origin; };
struct ReportGroup {QString key,name; qint64 categoryId=0,elapsed=0;QString origin;};
struct ActivityReport {
    ReportQuery query;
    QVector<ReportGroup> categories,apps;
    QVector<ReportRow> rows;
    QVector<QPair<qint64,qint64>> focusSpans;
    QVector<qint64> interruptions;
    qint64 total=0,productive=0,rowCount=0,observed=0,manual=0,session=0;
    qint64 restricted=0,previousProductive=0,previousRestricted=0,topGrowth=0;
    QString topDistraction;
    QVector<Intervention> interventions;
};
struct HeatmapData { int year=0;QVector<QPair<QDate,qint64>> days; };
inline QString duration(qint64 ms) {
    auto seconds = std::max<qint64>(0, ms / 1000);
    return QString("%1:%2:%3").arg(seconds / 3600, 2, 10, QChar('0'))
        .arg((seconds / 60) % 60, 2, 10, QChar('0')).arg(seconds % 60, 2, 10, QChar('0'));
}
inline qint64 overlap(qint64 a, qint64 b, qint64 c, qint64 d) {
    return std::max<qint64>(0, std::min(b, d) - std::max(a, c));
}
// Timer callbacks supply elapsed monotonic time, not an assumed tick duration.
class FocusClock {
public:
    Session session;
    bool exists() const { return !session.id.isEmpty(); }
    bool running() const { return exists() && session.status == "working"; }
    bool live() const { return exists() && (session.status == "working" || session.status == "paused"); }
    bool advance(qint64 delta) {
        if (!running() || delta <= 0) return false;
        if (delta > 3000) { session.status = "paused"; return false; }
        session.elapsed += delta;
        if (session.planned > 0 && session.elapsed >= session.planned) {
            session.elapsed = session.planned;
            session.status = "completed";
            return true;
        }
        return false;
    }
};
}
Q_DECLARE_METATYPE(focusdesk::Interval)
Q_DECLARE_METATYPE(focusdesk::Session)
Q_DECLARE_METATYPE(focusdesk::Snapshot)
Q_DECLARE_METATYPE(focusdesk::RuleSet)
Q_DECLARE_METATYPE(focusdesk::ReportQuery)
Q_DECLARE_METATYPE(focusdesk::ActivityReport)
Q_DECLARE_METATYPE(focusdesk::HeatmapData)
Q_DECLARE_METATYPE(QVector<focusdesk::Session>)
Q_DECLARE_METATYPE(focusdesk::TitleRule)
Q_DECLARE_METATYPE(focusdesk::IdleBlock)
Q_DECLARE_METATYPE(focusdesk::Intervention)
