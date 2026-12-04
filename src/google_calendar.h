#pragma once
#include <QDateTime>
#include <QJsonArray>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QSettings>
#include <QSet>
#include <QTcpServer>
#include <QTimer>
#include <functional>
#include <memory>
#include "domain.h"

class CredentialStore {
public:
    virtual ~CredentialStore() = default;
    virtual QJsonObject read(QString& error) = 0;
    virtual bool write(const QJsonObject& value, QString& error) = 0;
    virtual bool remove(QString& error) = 0;
};
class WindowsCredentialStore final : public CredentialStore {
public:
    explicit WindowsCredentialStore(QString target) : target_(std::move(target)) {}
    QJsonObject read(QString&) override;
    bool write(const QJsonObject&, QString&) override;
    bool remove(QString&) override;
private:
    QString target_;
};

namespace google {
QString pkceChallenge(const QByteArray& verifier);
QStringList readScopes();
QString writeScope();
QString tasksScope();
QString ownedEventsScope();
QString taskPath(const QString& list,const QString& task={});
QJsonObject taskPayload(QString title,QString notes,QDate due);
QString eventId();
QString eventPath(const QString& calendar, const QString& event = {});
QJsonObject focusEvent(const QString& id, const QString& title, const QDateTime& start, int minutes);
}

class GoogleCalendar final : public QObject {
    Q_OBJECT
public:
    GoogleCalendar(QSettings& settings, QString dataDirectory, CredentialStore& vault,
                   QNetworkAccessManager* network = nullptr, QObject* parent = nullptr);
    ~GoogleCalendar() override;
    bool configured() const { return !credentials_.value("client_id").toString().isEmpty(); }
    bool connected() const { return !credentials_.value("refresh_token").toString().isEmpty() || !accessToken_.isEmpty(); }
    bool canSchedule() const;
    bool canUseTasks() const;
    bool canEditOwnedCalendars() const;
    bool calendarWritable(QString id) const;
    bool busy() const { return busy_ || authorizing_; }
    bool authorizing() const { return authorizing_; }
    QString status() const { return status_; }
    QJsonArray calendars() const { return calendars_; }
    QJsonArray events() const { return events_; }
    QJsonArray taskLists() const { return taskLists_; }
    QJsonArray tasks() const { return tasks_; }
    QString selectedTaskList() const { return settings_.value("google/taskList").toString(); }
    QString preferredCalendar() const { return settings_.value("google/defaultCalendar").toString(); }
    QStringList selected() const;
    int pendingCount() const { return outbox_.size(); }
    bool hasFocusCalendar() const;
    bool importCredentials(const QByteArray& json);
    void connectGoogle(bool scheduling,bool tasks=false,bool editOwnedCalendars=false);
    void cancelAuthorization();
    void disconnectGoogle();
    void refresh();
    void selectCalendars(QStringList ids);
    void setVisibleRange(QDate first,QDate endExclusive);
    void selectTaskList(QString id);
    void refreshTasks();
    void createTask(QString title,QString notes,QDate due={});
    void updateTask(QJsonObject task,QJsonObject patch);
    void deleteTask(QJsonObject task);
    bool editableEvent(const QJsonObject& event) const;
    void editEvent(QJsonObject event,QString title,QDateTime start,QDateTime end);
    void deleteEvent(QJsonObject event);
    void createFocusCalendar();
    void resetUncertainCalendarCreation();
    QString schedule(QString title, QDateTime start, int minutes,QJsonObject task={},QString calendar={});
    void retryPending();
    QString scheduleDeepSession(const focusdesk::Session& session);
signals:
    void changed();
    void authorizationRequested(QUrl url);
    void scheduled(QString webLink);
    void taskSaved(QJsonObject task);
private:
    struct Response { int status=0; QJsonObject json; bool networkError=false; int retryAfter=0; };
    using Callback=std::function<void(Response)>;
    void setStatus(QString text);
    void setBusy(bool busy);
    bool saveCredentials();
    bool saveCache();
    void raw(QByteArray method, QUrl url, QByteArray body, QByteArray contentType, bool authenticated, Callback callback,QByteArray etag={});
    void api(QByteArray method, QString path, QJsonObject body, Callback callback, int retry=0,QByteArray etag={});
    void ensureAccess(std::function<void(bool)> callback);
    void consumeTokens(Response response, bool initial);
    void handleConnection();
    bool acceptRedirect(const QUrl& redirect);
    void fetchCalendars(QString page, QJsonArray accumulated);
    void fetchAgenda(QStringList ids, int index, QString page, QJsonArray accumulated);
    void finishRefresh();
    void fetchTaskLists(QString page,QJsonArray accumulated);
    void fetchTasks(QString list,QString page,QJsonArray accumulated);
    void putTask(QJsonObject task,QString list);
    void putEvent(QJsonObject event,QString calendar);
    void processOutbox();
    void stopRequests();
    QString apiError(const Response&) const;
    QSettings& settings_;
    QString cachePath_;
    CredentialStore& vault_;
    QNetworkAccessManager* network_;
    QJsonObject credentials_;
    QJsonObject deepReceipts_;
    QJsonArray calendars_,events_,outbox_,taskLists_,tasks_;
    QDate rangeStart_=QDate::currentDate(),rangeEnd_=QDate::currentDate().addDays(14),activeStart_,activeEnd_;
    QByteArray accessToken_,verifier_,state_;
    QString requestedScopes_,redirectUri_,status_="Not connected. Import your Google Desktop OAuth JSON to begin.";
    qint64 expires_=0;
    quint64 generation_=0;
    QSet<QNetworkReply*> replies_;
    QTcpServer callbackServer_;
    QTimer authorizationTimeout_,refreshTimer_,retryTimer_;
    bool busy_=false,authorizing_=false,refreshing_=false,accountVerified_=false;
    QVector<std::function<void(bool)>> tokenWaiters_;
};
