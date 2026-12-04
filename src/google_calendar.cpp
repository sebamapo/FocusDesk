#include <QCryptographicHash>
#include "google_calendar.h"
#include <QCryptographicHash>
#include <QFile>
#include <QJsonDocument>
#include <QNetworkRequest>
#include <QRandomGenerator>
#include <QSaveFile>
#include <QTcpSocket>
#include <QTimeZone>
#include <QUrlQuery>
#include <QUuid>
#include <algorithm>
#include <cstring>
#ifdef Q_OS_WIN
#include <windows.h>
#include <wincred.h>
#endif

QJsonObject WindowsCredentialStore::read(QString& error) {
#ifdef Q_OS_WIN
    PCREDENTIALW credential=nullptr;
    if(!CredReadW(reinterpret_cast<LPCWSTR>(target_.utf16()),CRED_TYPE_GENERIC,0,&credential)) {
        if(GetLastError()!=ERROR_NOT_FOUND) error="Windows Credential Manager could not be read.";
        return {};
    }
    QByteArray data(reinterpret_cast<const char*>(credential->CredentialBlob),static_cast<int>(credential->CredentialBlobSize));
    CredFree(credential);
    auto doc=QJsonDocument::fromJson(data);
    if(!doc.isObject())error="The saved Google credential is damaged. Import the OAuth JSON again.";
    return doc.object();
#else
    error="Secure Google credential storage is currently supported on Windows only.";return {};
#endif
}
bool WindowsCredentialStore::write(const QJsonObject& object,QString& error) {
#ifdef Q_OS_WIN
    auto bytes=QJsonDocument(object).toJson(QJsonDocument::Compact);
    if(bytes.size()>CRED_MAX_CREDENTIAL_BLOB_SIZE) {error="The Google credential exceeds the Windows secure storage limit.";return false;}
    CREDENTIALW credential{};credential.Type=CRED_TYPE_GENERIC;
    credential.TargetName=reinterpret_cast<LPWSTR>(const_cast<ushort*>(target_.utf16()));
    credential.CredentialBlobSize=static_cast<DWORD>(bytes.size());
    credential.CredentialBlob=reinterpret_cast<LPBYTE>(bytes.data());credential.Persist=CRED_PERSIST_LOCAL_MACHINE;
    if(CredWriteW(&credential,0))return true;
    auto code=GetLastError();error=QString("Windows Credential Manager could not save the credential (Windows error %1). Nothing will be stored in plaintext.").arg(code);return false;
#else
    Q_UNUSED(object);error="Secure credential storage is unavailable on this platform.";return false;
#endif
}
bool WindowsCredentialStore::remove(QString& error) {
#ifdef Q_OS_WIN
    if(CredDeleteW(reinterpret_cast<LPCWSTR>(target_.utf16()),CRED_TYPE_GENERIC,0)||GetLastError()==ERROR_NOT_FOUND)return true;
    error="Windows could not remove the credential. Remove the FocusDesk Google entry in Credential Manager.";return false;
#else
    error="Secure credential storage is unavailable.";return false;
#endif
}
namespace google {
QString pkceChallenge(const QByteArray& verifier) {return QString::fromLatin1(QCryptographicHash::hash(verifier,QCryptographicHash::Sha256).toBase64(QByteArray::Base64UrlEncoding|QByteArray::OmitTrailingEquals));}
QStringList readScopes() {return {"https://www.googleapis.com/auth/calendar.calendarlist.readonly","https://www.googleapis.com/auth/calendar.events.readonly"};}
QString writeScope() {return "https://www.googleapis.com/auth/calendar.app.created";}
QString tasksScope() {return "https://www.googleapis.com/auth/tasks";}
QString ownedEventsScope() {return "https://www.googleapis.com/auth/calendar.events.owned";}
QString taskPath(const QString& list,const QString& task){auto path="tasks:/lists/"+QString::fromLatin1(QUrl::toPercentEncoding(list))+"/tasks";if(!task.isEmpty())path+="/"+QString::fromLatin1(QUrl::toPercentEncoding(task));return path;}
QJsonObject taskPayload(QString title,QString notes,QDate due){QJsonObject p{{"title",title.trimmed()},{"notes",notes}};p["due"]=due.isValid()?QJsonValue(due.toString(Qt::ISODate)+"T00:00:00.000Z"):QJsonValue(QJsonValue::Null);return p;}
QString eventId() {return QUuid::createUuid().toString(QUuid::Id128).toLower();}
QString eventPath(const QString& calendar,const QString& event) {
    auto path="/calendars/"+QString::fromLatin1(QUrl::toPercentEncoding(calendar))+"/events";
    if(!event.isEmpty())path+="/"+QString::fromLatin1(QUrl::toPercentEncoding(event));return path;
}
QJsonObject focusEvent(const QString& id,const QString& title,const QDateTime& start,int minutes) {
    return {{"id",id},{"summary",title},{"description","Focus block scheduled with FocusDesk. This is planned time, not proof of completed work."},
        {"start",QJsonObject{{"dateTime",start.toUTC().toString(Qt::ISODate)}}},
        {"end",QJsonObject{{"dateTime",start.addSecs(minutes*60).toUTC().toString(Qt::ISODate)}}},
        {"extendedProperties",QJsonObject{{"private",QJsonObject{{"focusdeskBlockId",id}}}}}};
}
}
static QByteArray randomUrlBytes() {
    QByteArray bytes(32,Qt::Uninitialized);for(int i=0;i<32;i+=4){auto n=QRandomGenerator::system()->generate();memcpy(bytes.data()+i,&n,4);}
    return bytes.toBase64(QByteArray::Base64UrlEncoding|QByteArray::OmitTrailingEquals);
}
static QByteArray formBody(const QUrlQuery& query) {
    QByteArray result;for(const auto& item:query.queryItems(QUrl::FullyDecoded)){
        if(!result.isEmpty())result+='&';result+=QUrl::toPercentEncoding(item.first)+'='+QUrl::toPercentEncoding(item.second);
    }return result;
}
GoogleCalendar::GoogleCalendar(QSettings& settings,QString directory,CredentialStore& vault,QNetworkAccessManager* network,QObject* parent)
    :QObject(parent),settings_(settings),cachePath_(directory+"/calendar-cache.json"),vault_(vault),network_(network?network:new QNetworkAccessManager(this)) {
    QString error;credentials_=vault_.read(error);
    if(!configured()&&error.isEmpty()){QFile publisher(":/google/oauth-client.json");if(publisher.open(QIODevice::ReadOnly)&&publisher.size()<65536){auto installed=QJsonDocument::fromJson(publisher.readAll()).object().value("installed").toObject();if(installed.value("client_id").toString().endsWith(".apps.googleusercontent.com"))credentials_=QJsonObject{{"client_id",installed.value("client_id")},{"client_secret",installed.value("client_secret")}};}}
    if(!error.isEmpty())status_=error;
    else if(connected())status_="Google connection saved. Refresh to load your calendars.";
    else if(configured())status_="Google sign-in is ready. Open Guided Google setup to connect.";
    else status_="Not connected. Open Guided Google setup to begin.";
    QFile cache(cachePath_);
    if(cache.open(QIODevice::ReadOnly)&&cache.size()<32*1024*1024){auto object=QJsonDocument::fromJson(cache.readAll()).object();calendars_=object.value("calendars").toArray();events_=object.value("events").toArray();outbox_=object.value("outbox").toArray();deepReceipts_=object.value("deepReceipts").toObject();taskLists_=object.value("taskLists").toArray();tasks_=object.value("tasks").toArray();}
    authorizationTimeout_.setSingleShot(true);authorizationTimeout_.setInterval(180000);
    connect(&authorizationTimeout_,&QTimer::timeout,this,[this]{cancelAuthorization();setStatus("Google sign-in timed out. Connect again when you are ready.");});
    connect(&callbackServer_,&QTcpServer::newConnection,this,&GoogleCalendar::handleConnection);
    connect(&refreshTimer_,&QTimer::timeout,this,[this]{if(connected()&&!busy())refresh();});refreshTimer_.start(300000);
    connect(&retryTimer_,&QTimer::timeout,this,[this]{if(connected()&&!busy())processOutbox();});retryTimer_.start(10000);
}
GoogleCalendar::~GoogleCalendar(){blockSignals(true);stopRequests();}
bool GoogleCalendar::canSchedule() const {return credentials_.value("scope").toString().split(' ').contains(google::writeScope());}
bool GoogleCalendar::canUseTasks() const {return credentials_.value("scope").toString().split(' ').contains(google::tasksScope());}
bool GoogleCalendar::canEditOwnedCalendars()const{return credentials_.value("scope").toString().split(' ').contains(google::ownedEventsScope());}
bool GoogleCalendar::calendarWritable(QString id)const{
    if(!connected()||id.isEmpty())return false;if(canSchedule()&&id==settings_.value("google/focusCalendarId").toString())return true;
    if(canEditOwnedCalendars())for(const auto& v:calendars_){auto c=v.toObject();if(c.value("id").toString()==id&&c.value("accessRole").toString()=="owner")return true;}return false;
}
bool GoogleCalendar::hasFocusCalendar() const {return !settings_.value("google/focusCalendarId").toString().isEmpty();}
QStringList GoogleCalendar::selected() const {return settings_.value("google/selectedCalendars").toStringList();}
void GoogleCalendar::setStatus(QString text){status_=std::move(text);emit changed();}
void GoogleCalendar::setBusy(bool value){busy_=value;emit changed();}
bool GoogleCalendar::saveCredentials(){QString error;if(vault_.write(credentials_,error))return true;setStatus(error);return false;}
bool GoogleCalendar::saveCache(){
    QSaveFile file(cachePath_);if(!file.open(QIODevice::WriteOnly)){setStatus("Calendar changes could not be saved locally. Check disk space and folder permissions.");return false;}
    auto bytes=QJsonDocument(QJsonObject{{"calendars",calendars_},{"events",events_},{"outbox",outbox_},{"deepReceipts",deepReceipts_},{"taskLists",taskLists_},{"tasks",tasks_}}).toJson(QJsonDocument::Compact);
    if(file.write(bytes)!=bytes.size()||!file.commit()){setStatus("Calendar cache could not be committed. Pending changes were not sent.");return false;}return true;
}
bool GoogleCalendar::importCredentials(const QByteArray& bytes){
    if(busy())return false;
    auto object=QJsonDocument::fromJson(bytes).object().value("installed").toObject();
    auto client=object.value("client_id").toString();
    if(!client.endsWith(".apps.googleusercontent.com")||client.contains(' ')||client.size()>300){setStatus("Import a Google OAuth JSON downloaded for a Desktop app, not a Web application or service account.");return false;}
    QJsonObject replacement{{"client_id",client},{"client_secret",object.value("client_secret").toString()}};
    QString error;if(!vault_.write(replacement,error)){setStatus(error);return false;}
    stopRequests();credentials_=replacement;accessToken_.clear();expires_=0;calendars_={};events_={};outbox_={};deepReceipts_={};taskLists_={};tasks_={};settings_.remove("google/taskList");settings_.remove("google/taskCreationUncertain");
    settings_.remove("google/focusCalendarId");settings_.remove("google/accountPrimary");settings_.remove("google/selectedCalendars");settings_.remove("google/calendarCreationUncertain");settings_.sync();saveCache();
    setStatus("OAuth app imported into Windows Credential Manager. Connect Google to continue.");return true;
}
void GoogleCalendar::connectGoogle(bool scheduling,bool tasks,bool editOwnedCalendars){
    if(busy())return;
    if(!configured()){setStatus("Import the Desktop OAuth JSON first.");return;}
    settings_.remove("google/deepCalendarCreationTried");
    accountVerified_=false;
    if(!callbackServer_.listen(QHostAddress::LocalHost,0)){setStatus("Could not open the local Google sign-in callback. Check local security settings and try again.");return;}
    verifier_=randomUrlBytes();state_=randomUrlBytes();authorizing_=true;
    redirectUri_=QString("http://127.0.0.1:%1/oauth/callback").arg(callbackServer_.serverPort());
    auto scopes=google::readScopes();if(scheduling)scopes.append(google::writeScope());if(tasks)scopes.append(google::tasksScope());if(editOwnedCalendars)scopes.append(google::ownedEventsScope());requestedScopes_=scopes.join(' ');
    QUrl url("https://accounts.google.com/o/oauth2/v2/auth");QUrlQuery query;
    query.addQueryItem("client_id",credentials_.value("client_id").toString());query.addQueryItem("redirect_uri",redirectUri_);
    query.addQueryItem("response_type","code");query.addQueryItem("scope",requestedScopes_);query.addQueryItem("access_type","offline");
    query.addQueryItem("prompt","consent select_account");query.addQueryItem("state",QString::fromLatin1(state_));
    query.addQueryItem("code_challenge",google::pkceChallenge(verifier_));query.addQueryItem("code_challenge_method","S256");url.setQuery(query);
    authorizationTimeout_.start();setStatus("Complete sign-in and consent in your browser. FocusDesk never asks for your Google password.");emit authorizationRequested(url);
}
void GoogleCalendar::cancelAuthorization(){bool wasAuthorizing=authorizing_;callbackServer_.close();authorizationTimeout_.stop();authorizing_=false;verifier_.clear();state_.clear();if(wasAuthorizing)setStatus("Google sign-in cancelled.");else emit changed();}
void GoogleCalendar::handleConnection(){
    while(auto socket=callbackServer_.nextPendingConnection()){
        socket->setParent(this);auto buffer=std::make_shared<QByteArray>();
        QTimer::singleShot(5000,socket,[socket]{if(socket->state()!=QAbstractSocket::UnconnectedState)socket->disconnectFromHost();});
        connect(socket,&QTcpSocket::disconnected,socket,&QObject::deleteLater);
        connect(socket,&QTcpSocket::readyRead,this,[this,socket,buffer]{
            buffer->append(socket->readAll());if(buffer->size()>16384){socket->abort();return;}if(!buffer->contains("\r\n\r\n"))return;
            auto first=buffer->split('\n').value(0).trimmed().split(' ');bool good=false;
            if(first.size()==3&&first[0]=="GET"){
                auto target=QUrl::fromEncoded(first[1]);bool host=false;
                auto expected="host: 127.0.0.1:"+QByteArray::number(callbackServer_.serverPort());
                for(const auto& line:buffer->split('\n'))if(line.trimmed().toLower()==expected)host=true;
                if(host&&target.path()=="/oauth/callback"&&authorizing_)good=acceptRedirect(target);
            }
            auto body=good?QByteArray("Google authorization received. Return to FocusDesk to check the connection."):QByteArray("Invalid or expired sign-in callback. Return to FocusDesk and try again.");
            auto header=good?QByteArray("HTTP/1.1 200 OK\r\n"):QByteArray("HTTP/1.1 400 Bad Request\r\n");
            socket->write(header+"Content-Type: text/plain; charset=utf-8\r\nCache-Control: no-store\r\nContent-Security-Policy: default-src 'none'\r\nConnection: close\r\nContent-Length: "+QByteArray::number(body.size())+"\r\n\r\n"+body);
            socket->disconnectFromHost();buffer->clear();
        });
    }
}
bool GoogleCalendar::acceptRedirect(const QUrl& url){
    QUrlQuery query(url);
    if(query.allQueryItemValues("state").size()!=1||query.queryItemValue("state",QUrl::FullyDecoded).toLatin1()!=state_)return false;
    if(query.hasQueryItem("error")){cancelAuthorization();setStatus("Google authorization was declined. Local tracking and timers remain available.");return true;}
    if(query.allQueryItemValues("code").size()!=1||query.queryItemValue("code").isEmpty())return false;
    auto verifier=verifier_;auto redirect=redirectUri_;auto code=query.queryItemValue("code",QUrl::FullyDecoded);
    cancelAuthorization();setBusy(true);setStatus("Completing Google authorization...");
    QUrlQuery form;form.addQueryItem("grant_type","authorization_code");form.addQueryItem("code",code);form.addQueryItem("redirect_uri",redirect);
    form.addQueryItem("client_id",credentials_.value("client_id").toString());form.addQueryItem("client_secret",credentials_.value("client_secret").toString());form.addQueryItem("code_verifier",QString::fromLatin1(verifier));
    accessToken_.clear();
    raw("POST",QUrl("https://oauth2.googleapis.com/token"),formBody(form),"application/x-www-form-urlencoded",false,[this](Response r){consumeTokens(r,true);setBusy(false);if(connected()&&!accessToken_.isEmpty())refresh();});return true;
}
void GoogleCalendar::raw(QByteArray method,QUrl url,QByteArray body,QByteArray type,bool authenticated,Callback callback,QByteArray etag){
    QNetworkRequest request(url);request.setTransferTimeout(20000);request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,QNetworkRequest::ManualRedirectPolicy);
    request.setHeader(QNetworkRequest::ContentTypeHeader,type);request.setRawHeader("Accept","application/json");
    if(authenticated)request.setRawHeader("Authorization","Bearer "+accessToken_);
    if(!etag.isEmpty())request.setRawHeader("If-Match",etag);
    auto reply=network_->sendCustomRequest(request,method,body);replies_.insert(reply);auto generation=generation_;
    connect(reply,&QNetworkReply::finished,this,[this,reply,generation,callback=std::move(callback)]{
        replies_.remove(reply);auto data=reply->readAll();Response result;
        result.status=reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();result.networkError=reply->error()!=QNetworkReply::NoError;
        auto retry=reply->rawHeader("Retry-After");bool numeric=false;int seconds=retry.toInt(&numeric);
        if(!numeric&&!retry.isEmpty())seconds=static_cast<int>(QDateTime::currentDateTimeUtc().secsTo(QDateTime::fromString(QString::fromLatin1(retry),Qt::RFC2822Date)));
        result.retryAfter=std::clamp(seconds,0,3600);
        QJsonParseError parse;auto doc=QJsonDocument::fromJson(data,&parse);
        bool emptyRevocation=data.isEmpty()&&(reply->url().path()=="/revoke"||result.status==204);
        if(data.size()<=4*1024*1024&&(doc.isObject()||emptyRevocation))result.json=doc.object();
        else {result.networkError=true;result.status=0;}
        if(result.networkError&&result.status<400)result.status=0;
        reply->deleteLater();if(generation==generation_)callback(result);
    });
}
void GoogleCalendar::consumeTokens(Response r,bool initial){
    auto token=r.json.value("access_token").toString();
    if(r.status!=200||token.isEmpty()){
        if(r.json.value("error").toString()=="invalid_grant") {credentials_.remove("refresh_token");accessToken_.clear();saveCredentials();setStatus("Google authorization expired or was revoked. Connect Google again.");}
        else setStatus("Google authorization could not be completed. Check your Desktop OAuth setup, test-user access, and internet connection.");
        return;
    }
    auto updated=credentials_;if(r.json.contains("refresh_token"))updated["refresh_token"]=r.json.value("refresh_token");
    if(initial&&r.json.value("refresh_token").toString().isEmpty()){setStatus("Google did not provide a new offline credential. Connect again and approve consent.");return;}
    if(r.json.contains("scope"))updated["scope"]=r.json.value("scope");else if(initial){setStatus("Google did not return the granted permissions. Connect again.");return;}
    auto scopes=updated.value("scope").toString().split(' ');for(const auto& required:google::readScopes())if(!scopes.contains(required)){setStatus("Calendar reading permissions were not granted. Connect again and allow the listed calendar permissions.");return;}
    if(updated.value("refresh_token").toString().isEmpty()){setStatus("Google did not provide offline access. Reconnect and approve consent again.");return;}
    QString error;if(!vault_.write(updated,error)){setStatus(error);return;}
    credentials_=updated;accessToken_=token.toUtf8();expires_=QDateTime::currentSecsSinceEpoch()+std::clamp(r.json.value("expires_in").toInt(3600),60,86400)-30;
    setStatus(canSchedule()?"Connected to Google Calendar.":"Connected to Google Calendar (view only).");
}
void GoogleCalendar::ensureAccess(std::function<void(bool)> callback){
    if(!accessToken_.isEmpty()&&QDateTime::currentSecsSinceEpoch()<expires_){callback(true);return;}
    if(!connected()){callback(false);return;}
    tokenWaiters_.append(std::move(callback));if(refreshing_)return;refreshing_=true;accessToken_.clear();
    QUrlQuery form;form.addQueryItem("grant_type","refresh_token");form.addQueryItem("refresh_token",credentials_.value("refresh_token").toString());
    form.addQueryItem("client_id",credentials_.value("client_id").toString());form.addQueryItem("client_secret",credentials_.value("client_secret").toString());
    raw("POST",QUrl("https://oauth2.googleapis.com/token"),formBody(form),"application/x-www-form-urlencoded",false,[this](Response r){
        consumeTokens(r,false);refreshing_=false;auto waiters=std::move(tokenWaiters_);tokenWaiters_.clear();for(auto& cb:waiters)cb(!accessToken_.isEmpty());
    });
}
void GoogleCalendar::api(QByteArray method,QString path,QJsonObject body,Callback callback,int retry,QByteArray etag){
    ensureAccess([this,method,path,body,callback=std::move(callback),retry,etag](bool ok){
        if(!ok){callback({0,{},true});return;}
        QUrl endpoint(path.startsWith("tasks:")?"https://tasks.googleapis.com/tasks/v1"+path.mid(6):"https://www.googleapis.com/calendar/v3"+path);
        raw(method,endpoint,body.isEmpty()?QByteArray():QJsonDocument(body).toJson(QJsonDocument::Compact),"application/json",true,
            [this,method,path,body,callback,retry,etag](Response r){if(r.status==401&&retry==0){accessToken_.clear();api(method,path,body,callback,1,etag);}else callback(r);},etag);
    });
}
QString GoogleCalendar::apiError(const Response& r) const {
    if(!connected())return "Connect Google to continue. Local tracking still works.";
    if(r.status==403)return "Google denied this request. Check that the requested Calendar or Tasks API is enabled and the required permissions were granted.";
    if(r.status==404)return "This calendar is unavailable or was deleted. Refresh the calendar list.";
    if(r.status==429||r.status>=500||r.status==0)return "Google is temporarily unavailable. Cached events remain visible; pending focus blocks can be retried.";
    return "Google Calendar request failed (HTTP "+QString::number(r.status)+"). Refresh or reconnect to try again.";
}
void GoogleCalendar::refresh(){if(busy()||!connected())return;activeStart_=rangeStart_;activeEnd_=rangeEnd_;setBusy(true);setStatus("Refreshing your calendar...");fetchCalendars({},{});}
void GoogleCalendar::setVisibleRange(QDate first,QDate end){if(!first.isValid()||!end.isValid()||first>=end||first.daysTo(end)>62)return;if(first==rangeStart_&&end==rangeEnd_)return;rangeStart_=first;rangeEnd_=end;if(connected()&&!busy())refresh();}
void GoogleCalendar::fetchCalendars(QString page,QJsonArray accumulated){
    QUrlQuery query;query.addQueryItem("maxResults","250");if(!page.isEmpty())query.addQueryItem("pageToken",page);
    api("GET","/users/me/calendarList?"+query.query(QUrl::FullyEncoded),{},[this,accumulated](Response r)mutable{
        if(r.status!=200){setBusy(false);setStatus(apiError(r));return;}
        for(const auto& value:r.json.value("items").toArray()){
            auto c=value.toObject();if(c.value("deleted").toBool())continue;
            accumulated.append(QJsonObject{{"id",c.value("id")},{"summary",c.value("summary")},{"primary",c.value("primary")},{"accessRole",c.value("accessRole")},{"timeZone",c.value("timeZone")},{"backgroundColor",c.value("backgroundColor")}});
        }
        auto next=r.json.value("nextPageToken").toString();if(!next.isEmpty()&&accumulated.size()<2000){fetchCalendars(next,accumulated);return;}
        QString primary;for(const auto& v:accumulated)if(v.toObject().value("primary").toBool())primary=v.toObject().value("id").toString();
        auto previous=settings_.value("google/accountPrimary").toString();
        if(!previous.isEmpty()&&previous!=primary){settings_.remove("google/focusCalendarId");settings_.remove("google/selectedCalendars");settings_.remove("google/calendarCreationUncertain");settings_.remove("google/taskList");events_={};outbox_={};deepReceipts_={};taskLists_={};tasks_={};}
        accountVerified_=!primary.isEmpty();settings_.setValue("google/accountPrimary",primary);calendars_=accumulated;
        if(!settings_.contains("google/selectedCalendars")&&!primary.isEmpty())settings_.setValue("google/selectedCalendars",QStringList{primary});
        settings_.sync();saveCache();fetchAgenda(selected(),0,{},{});
    });
}
void GoogleCalendar::selectCalendars(QStringList ids){if(busy())return;settings_.setValue("google/selectedCalendars",ids);settings_.sync();}
void GoogleCalendar::fetchAgenda(QStringList ids,int index,QString page,QJsonArray accumulated){
    if(index>=ids.size()){
        events_=accumulated;saveCache();if(canUseTasks())fetchTaskLists({},{});else finishRefresh();return;
    }
    bool valid=false;for(const auto& v:calendars_)if(v.toObject().value("id").toString()==ids[index])valid=true;
    if(!valid){fetchAgenda(ids,index+1,{},accumulated);return;}
    QUrlQuery query;query.addQueryItem("singleEvents","true");query.addQueryItem("orderBy","startTime");query.addQueryItem("maxResults","250");
    query.addQueryItem("timeMin",activeStart_.startOfDay().toUTC().toString(Qt::ISODate));query.addQueryItem("timeMax",activeEnd_.startOfDay().toUTC().toString(Qt::ISODate));
    if(!page.isEmpty())query.addQueryItem("pageToken",page);
    api("GET",google::eventPath(ids[index])+"?"+query.query(QUrl::FullyEncoded),{},[this,ids,index,accumulated](Response r)mutable{
        if(r.status!=200){setBusy(false);setStatus(apiError(r));return;}
        for(const auto& value:r.json.value("items").toArray()){
            auto e=value.toObject();if(e.value("status").toString()=="cancelled")continue;
            bool declined=false;for(const auto& a:e.value("attendees").toArray())if(a.toObject().value("self").toBool()&&a.toObject().value("responseStatus").toString()=="declined")declined=true;
            if(declined)continue;
            accumulated.append(QJsonObject{{"id",e.value("id")},{"calendarId",ids[index]},{"summary",e.value("summary")},{"start",e.value("start")},{"end",e.value("end")},{"htmlLink",e.value("htmlLink")},{"status",e.value("status")},{"etag",e.value("etag")},{"colorId",e.value("colorId")},{"extendedProperties",e.value("extendedProperties")}});
        }
        auto next=r.json.value("nextPageToken").toString();if(!next.isEmpty()&&accumulated.size()<2000)fetchAgenda(ids,index,next,accumulated);
        else fetchAgenda(ids,index+1,{},accumulated);
    });
}
void GoogleCalendar::createFocusCalendar(){
    if(busy()||!connected()||!canSchedule()||!accountVerified_){setStatus("Refresh the connection with scheduling enabled before creating a focus calendar.");return;}
    if(hasFocusCalendar()){setStatus("Your dedicated FocusDesk calendar is ready.");return;}
    if(settings_.value("google/calendarCreationUncertain",false).toBool()){setStatus("A previous calendar creation had an uncertain result. Check Google Calendar before allowing another creation.");return;}
    settings_.setValue("google/calendarCreationUncertain",true);settings_.sync();if(settings_.status()!=QSettings::NoError){setStatus("Could not save calendar setup state. No request was sent.");return;}
    setBusy(true);api("POST","/calendars",{{"summary","FocusDesk"},{"description","Focus blocks created by FocusDesk."},{"timeZone",QString::fromUtf8(QTimeZone::systemTimeZoneId())}},[this](Response r){
        setBusy(false);
        if(r.status==200||r.status==201){auto id=r.json.value("id").toString();if(!id.isEmpty()){
            settings_.setValue("google/focusCalendarId",id);settings_.remove("google/calendarCreationUncertain");auto ids=selected();ids.append(id);settings_.setValue("google/selectedCalendars",ids);settings_.sync();setStatus("FocusDesk calendar created. You can schedule focus blocks now.");refresh();return;}}
        if(r.status>=400&&r.status<500&&r.status!=408)settings_.remove("google/calendarCreationUncertain");settings_.sync();setStatus(apiError(r));
    });
}
void GoogleCalendar::finishRefresh(){
    saveCache();setBusy(false);setStatus("Updated "+QTime::currentTime().toString("HH:mm")+" · Calendar time is planned time."+(tasks_.size()>=2000?" Showing up to 2000 tasks from this list.":QString()));
    if(activeStart_!=rangeStart_||activeEnd_!=rangeEnd_)QTimer::singleShot(0,this,&GoogleCalendar::refresh);else processOutbox();
}
void GoogleCalendar::fetchTaskLists(QString page,QJsonArray accumulated){
    QUrlQuery query;query.addQueryItem("maxResults","100");if(!page.isEmpty())query.addQueryItem("pageToken",page);
    api("GET","tasks:/users/@me/lists?"+query.query(QUrl::FullyEncoded),{},[this,accumulated](Response r)mutable{
        if(r.status!=200){setBusy(false);setStatus("Calendar is available. Tasks could not load: enable Google Tasks API in the same Cloud project and reconnect with Tasks permission.");return;}
        for(const auto& v:r.json.value("items").toArray()){auto item=v.toObject();accumulated.append(QJsonObject{{"id",item.value("id")},{"title",item.value("title")}});}
        auto next=r.json.value("nextPageToken").toString();if(!next.isEmpty()&&accumulated.size()<1000){fetchTaskLists(next,accumulated);return;}
        taskLists_=accumulated;auto selected=selectedTaskList();bool found=false;for(const auto& v:taskLists_)if(v.toObject().value("id").toString()==selected)found=true;
        if(!found){selected=taskLists_.isEmpty()?QString():taskLists_.first().toObject().value("id").toString();settings_.setValue("google/taskList",selected);settings_.sync();tasks_={};}
        if(selected.isEmpty()){finishRefresh();return;}fetchTasks(selected,{},{});
    });
}
void GoogleCalendar::fetchTasks(QString list,QString page,QJsonArray accumulated){
    QUrlQuery query;query.addQueryItem("maxResults","100");query.addQueryItem("showCompleted","true");query.addQueryItem("showHidden","true");query.addQueryItem("showDeleted","false");
    if(!page.isEmpty())query.addQueryItem("pageToken",page);
    api("GET",google::taskPath(list)+"?"+query.query(QUrl::FullyEncoded),{},[this,list,accumulated](Response r)mutable{
        if(r.status!=200){setBusy(false);setStatus("Tasks could not refresh. Check Tasks API access and reconnect if necessary. Cached data remains available.");return;}
        for(const auto& v:r.json.value("items").toArray()){auto task=v.toObject();if(task.value("deleted").toBool())continue;task["listId"]=list;accumulated.append(task);}
        auto next=r.json.value("nextPageToken").toString();if(!next.isEmpty()&&accumulated.size()<2000){fetchTasks(list,next,accumulated);return;}
        tasks_=accumulated;settings_.remove("google/taskCreationUncertain");finishRefresh();
    });
}
void GoogleCalendar::selectTaskList(QString id){
    if(busy()||id==selectedTaskList())return;bool valid=false;for(const auto& v:taskLists_)if(v.toObject().value("id").toString()==id)valid=true;if(!valid)return;
    settings_.setValue("google/taskList",id);settings_.sync();tasks_={};saveCache();emit changed();refreshTasks();
}
void GoogleCalendar::refreshTasks(){if(busy()||!connected()||!canUseTasks())return;setBusy(true);setStatus("Refreshing Google Tasks...");fetchTaskLists({},{});}
void GoogleCalendar::putTask(QJsonObject task,QString list){
    task["listId"]=list;for(int i=0;i<tasks_.size();++i)if(tasks_[i].toObject().value("id")==task.value("id")&&tasks_[i].toObject().value("listId").toString()==list){tasks_[i]=task;return;}tasks_.append(task);
}
void GoogleCalendar::createTask(QString title,QString notes,QDate due){
    if(busy()||!connected()||!canUseTasks()||!accountVerified_||selectedTaskList().isEmpty()){setStatus("Enable Google Tasks API and reconnect with Tasks permission, then choose a task list.");return;}
    if(title.trimmed().isEmpty()||title.size()>1024||notes.size()>8192){setStatus("Enter a task title (up to 1024 characters) and notes up to 8192 characters.");return;}
    if(settings_.value("google/taskCreationUncertain",false).toBool()){setStatus("The last task creation had an uncertain result. Refresh and check your task list before creating another task.");return;}
    settings_.setValue("google/taskCreationUncertain",true);settings_.sync();if(settings_.status()!=QSettings::NoError){setStatus("Could not save task creation state. No request was sent.");return;}
    auto payload=google::taskPayload(title,notes,due);if(!due.isValid())payload.remove("due");auto list=selectedTaskList();setStatus("Creating Google Task...");setBusy(true);
    api("POST",google::taskPath(list),payload,[this,list](Response r){
        if((r.status==200||r.status==201)&&!r.json.value("id").toString().isEmpty()){settings_.remove("google/taskCreationUncertain");auto saved=r.json;saved["listId"]=list;putTask(saved,list);saveCache();setBusy(false);setStatus("Task created in Google Tasks.");emit taskSaved(saved);}
        else {if(r.status>=400&&r.status<500&&r.status!=408)settings_.remove("google/taskCreationUncertain");setBusy(false);setStatus(r.status==0||r.status>=500||r.status==408?"Task creation result is uncertain. Refresh and check Google Tasks before creating it again; no automatic create retry was made.":apiError(r));}
        settings_.sync();
    });
}
void GoogleCalendar::updateTask(QJsonObject task,QJsonObject patch){
    if(busy()||!connected()||!canUseTasks()||!accountVerified_||task.value("listId").toString()!=selectedTaskList()||task.value("id").toString().isEmpty())return;
    QJsonObject allowed;for(const auto& key:{"title","notes","due","status","completed"})if(patch.contains(key))allowed[key]=patch.value(key);
    if(allowed.contains("title")&&(allowed.value("title").toString().trimmed().isEmpty()||allowed.value("title").toString().size()>1024)){setStatus("A task needs a title of up to 1024 characters.");return;}
    if(allowed.value("notes").toString().size()>8192){setStatus("Task notes must be at most 8192 characters.");return;}if(allowed.isEmpty())return;
    setStatus("Saving Google Task...");setBusy(true);auto list=task.value("listId").toString();api("PATCH",google::taskPath(list,task.value("id").toString()),allowed,[this,list,task,allowed](Response r)mutable{
        setBusy(false);if(r.status!=200){setStatus("Task update was not confirmed. Refresh before retrying. "+apiError(r));return;}
        for(auto it=allowed.begin();it!=allowed.end();++it)task[it.key()]=it.value();for(auto it=r.json.begin();it!=r.json.end();++it)task[it.key()]=it.value();task["listId"]=list;putTask(task,list);saveCache();setStatus("Task updated in Google Tasks.");emit taskSaved(task);
    });
}
void GoogleCalendar::deleteTask(QJsonObject task){
    if(busy()||!connected()||!canUseTasks()||!accountVerified_||task.value("listId").toString()!=selectedTaskList()||task.value("id").toString().isEmpty())return;
    setBusy(true);api("DELETE",google::taskPath(task.value("listId").toString(),task.value("id").toString()),{},[this,task](Response r){
        setBusy(false);if(r.status!=204){setStatus("Task deletion was not confirmed. Refresh to check its status.");return;}
        for(int i=tasks_.size()-1;i>=0;--i)if(tasks_[i].toObject().value("id")==task.value("id"))tasks_.removeAt(i);saveCache();setStatus("Task deleted. Existing linked calendar blocks remain.");
    });
}
void GoogleCalendar::putEvent(QJsonObject event,QString calendar){
    event["calendarId"]=calendar;for(int i=events_.size()-1;i>=0;--i)if(events_[i].toObject().value("id")==event.value("id")&&events_[i].toObject().value("calendarId").toString()==calendar)events_.removeAt(i);events_.append(event);
}
bool GoogleCalendar::editableEvent(const QJsonObject& event) const{
    auto id=event.value("calendarId").toString();if(!calendarWritable(id))return false;
    if(canEditOwnedCalendars())for(const auto& v:calendars_){auto c=v.toObject();if(c.value("id").toString()==id&&c.value("accessRole").toString()=="owner")return true;}
    return id==settings_.value("google/focusCalendarId").toString()&&!event.value("extendedProperties").toObject().value("private").toObject().value("focusdeskBlockId").toString().isEmpty();
}
void GoogleCalendar::editEvent(QJsonObject event,QString title,QDateTime start,QDateTime end){
    if(busy()||!accountVerified_||!editableEvent(event))return;
    if(!start.isValid()||!end.isValid()||end<=start||title.trimmed().isEmpty()){setStatus("Choose a title and an end time after the start time.");return;}
    auto etag=event.value("etag").toString();if(etag.isEmpty()){setStatus("Refresh this week before editing this event.");return;}
    QJsonObject patch{{"summary",title.trimmed()},{"start",QJsonObject{{"dateTime",start.toUTC().toString(Qt::ISODate)}}},{"end",QJsonObject{{"dateTime",end.toUTC().toString(Qt::ISODate)}}}};
    setBusy(true);api("PATCH",google::eventPath(event.value("calendarId").toString(),event.value("id").toString()),patch,[this,event](Response r){
        setBusy(false);if(r.status==412){setStatus("This event changed in Google Calendar. Refresh before editing; your change was not applied.");return;}
        if(r.status!=200){setStatus("Event update was not confirmed. Refresh to check its current time.");return;}
        putEvent(r.json,event.value("calendarId").toString());saveCache();setStatus("Event updated in Google Calendar.");
    },0,etag.toUtf8());
}
void GoogleCalendar::deleteEvent(QJsonObject event){
    if(busy()||!accountVerified_||!editableEvent(event))return;auto etag=event.value("etag").toString();if(etag.isEmpty()){setStatus("Refresh before deleting this event.");return;}
    setBusy(true);api("DELETE",google::eventPath(event.value("calendarId").toString(),event.value("id").toString()),{},[this,event](Response r){
        setBusy(false);if(r.status!=204){setStatus(r.status==412?"The event changed in Google Calendar. Refresh before deleting.":"Deletion was not confirmed. Refresh to check whether the event remains.");return;}
        for(int i=events_.size()-1;i>=0;--i)if(events_[i].toObject().value("id")==event.value("id")&&events_[i].toObject().value("calendarId")==event.value("calendarId"))events_.removeAt(i);saveCache();setStatus("Calendar block deleted. Its linked Google Task remains.");
    },0,etag.toUtf8());
}
void GoogleCalendar::resetUncertainCalendarCreation(){if(busy())return;settings_.remove("google/calendarCreationUncertain");settings_.sync();setStatus("Calendar setup reset. Create a new calendar only if you confirmed the previous one was not created.");}
QString GoogleCalendar::schedule(QString title,QDateTime start,int minutes,QJsonObject task,QString calendar){
    if(calendar.isEmpty())calendar=settings_.value("google/focusCalendarId").toString();
    if(busy()){setStatus("Google is finishing another request. Wait a moment and try again.");return {};}
    if(!accountVerified_){setStatus("Refresh your Google connection before saving. Your draft has not been sent.");return {};}
    if(!calendarWritable(calendar)){setStatus("Choose a calendar and allow FocusDesk to save events there. Your draft has not been sent.");return {};}
    if(title.trimmed().isEmpty()||title.size()>160||!start.isValid()||minutes<1||minutes>1440){setStatus("Choose a title, a valid start time, and a duration between 1 and 1440 minutes.");return {};}
    if(outbox_.size()>=100){setStatus("There are already 100 pending focus blocks. Retry or disconnect to discard the queue.");return {};}
    auto id=google::eventId();auto payload=google::focusEvent(id,title.trimmed(),start,minutes);
    if(!task.value("id").toString().isEmpty()){auto properties=payload.value("extendedProperties").toObject();auto priv=properties.value("private").toObject();priv["focusdeskTaskId"]=task.value("id");priv["focusdeskTaskListId"]=task.value("listId");properties["private"]=priv;payload["extendedProperties"]=properties;}
    outbox_.append(QJsonObject{{"id",id},{"calendarId",calendar},
        {"account",settings_.value("google/accountPrimary").toString()},{"payload",payload},{"attempts",0},{"nextAttempt",0},{"failed",false}});
    if(!saveCache()){outbox_.removeLast();return {};}settings_.setValue("google/defaultCalendar",calendar);auto visible=selected();if(!visible.contains(calendar)){visible.append(calendar);settings_.setValue("google/selectedCalendars",visible);}settings_.sync();setStatus("Calendar booking saved locally. Sending to Google...");processOutbox();return id;
}
QString GoogleCalendar::scheduleDeepSession(const focusdesk::Session& session){
    if(session.id.isEmpty()||session.status!="completed"||session.mode=="break"||session.elapsed<600000||session.updated<=session.started)return {};
    auto id="fd"+QString::fromLatin1(QCryptographicHash::hash(session.id.toUtf8(),QCryptographicHash::Sha256).toHex());
    if(deepReceipts_.contains(id))return deepReceipts_.value(id).toObject().value("account").toString()==settings_.value("google/accountPrimary").toString()?id:QString();
    for(const auto& item:outbox_)if(item.toObject().value("id").toString()==id)return id;
    if(!connected()||!accountVerified_||busy()||outbox_.size()>=100)return {};
    auto calendar=preferredCalendar();if(!calendarWritable(calendar))calendar=settings_.value("google/focusCalendarId").toString();
    if(!calendarWritable(calendar))for(const auto& item:calendars_){auto candidate=item.toObject();if(candidate.value("primary").toBool()&&calendarWritable(candidate.value("id").toString())){calendar=candidate.value("id").toString();break;}}
    if(!calendarWritable(calendar)){
        if(canSchedule()&&!hasFocusCalendar()&&!settings_.value("google/calendarCreationUncertain",false).toBool()&&!settings_.value("google/deepCalendarCreationTried",false).toBool()){
            settings_.setValue("google/deepCalendarCreationTried",true);settings_.sync();createFocusCalendar();
        }
        return {};
    }
    auto payload=google::focusEvent(id,session.label.left(160),QDateTime::fromMSecsSinceEpoch(session.started),10);
    payload["start"]=QJsonObject{{"dateTime",QDateTime::fromMSecsSinceEpoch(session.started).toUTC().toString(Qt::ISODateWithMs)}};
    payload["end"]=QJsonObject{{"dateTime",QDateTime::fromMSecsSinceEpoch(session.updated).toUTC().toString(Qt::ISODateWithMs)}};
    payload["description"]=QString("FocusDesk · Timer session. Effective time excluding pauses: %1 seconds. This is timer time, not verified productivity.").arg(session.elapsed/1000.0,0,'f',3);
    auto properties=payload.value("extendedProperties").toObject();auto priv=properties.value("private").toObject();priv["focusdeskSessionId"]=session.id;properties["private"]=priv;payload["extendedProperties"]=properties;
    outbox_.append(QJsonObject{{"id",id},{"calendarId",calendar},{"account",settings_.value("google/accountPrimary").toString()},{"payload",payload},{"attempts",0},{"nextAttempt",0},{"failed",false}});
    deepReceipts_[id]=QJsonObject{{"calendar",calendar},{"account",settings_.value("google/accountPrimary").toString()}};
    if(!saveCache()){outbox_.removeLast();deepReceipts_.remove(id);return {};}
    auto visible=selected();if(!visible.contains(calendar)){visible.append(calendar);settings_.setValue("google/selectedCalendars",visible);settings_.sync();}
    setStatus("Deep focus session saved to the Calendar queue.");processOutbox();return id;
}
void GoogleCalendar::retryPending(){if(busy()||!connected())return;for(int i=0;i<outbox_.size();++i){auto op=outbox_[i].toObject();op["failed"]=false;op["nextAttempt"]=0;op["attempts"]=0;outbox_[i]=op;}if(saveCache())processOutbox();}
void GoogleCalendar::processOutbox(){
    if(busy()||!connected()||!accountVerified_||outbox_.isEmpty())return;
    auto op=outbox_.first().toObject();if(op.value("failed").toBool()||op.value("nextAttempt").toDouble()>QDateTime::currentSecsSinceEpoch())return;
    if(op.value("account").toString().isEmpty()||op.value("account").toString()!=settings_.value("google/accountPrimary").toString()){setStatus("Pending focus block belongs to another account. Disconnect to discard it safely.");return;}
    setBusy(true);auto callback=[this,op](Response r){
        bool owned=r.json.value("id").toString()==op.value("id").toString()&&r.json.value("extendedProperties").toObject().value("private").toObject().value("focusdeskBlockId").toString()==op.value("id").toString();
        if((r.status==200||r.status==201)&&owned){
            if(selected().contains(op.value("calendarId").toString())){
                for(int i=events_.size()-1;i>=0;--i){auto event=events_[i].toObject();if(event.value("id")==op.value("id")&&event.value("calendarId")==op.value("calendarId"))events_.removeAt(i);}
                putEvent(r.json,op.value("calendarId").toString());
            }
            outbox_.removeFirst();saveCache();setBusy(false);setStatus("Event saved in Google Calendar.");emit scheduled(r.json.value("htmlLink").toString());QTimer::singleShot(0,this,[this]{if(activeStart_!=rangeStart_||activeEnd_!=rangeEnd_)refresh();else processOutbox();});return;
        }
        auto update=op;auto attempts=op.value("attempts").toInt()+1;update["attempts"]=attempts;
        bool transient=r.status==0||r.status==408||r.status==429||r.status>=500;
        auto errors=r.json.value("error").toObject().value("errors").toArray();
        auto reason=errors.isEmpty()?QString():errors.first().toObject().value("reason").toString();
        if(r.status==403&&(reason=="rateLimitExceeded"||reason=="userRateLimitExceeded"))transient=true;
        update["failed"]=!transient||attempts>=8;update["nextAttempt"]=static_cast<double>(QDateTime::currentSecsSinceEpoch()+std::max(r.retryAfter,std::min(300,1<<std::min(attempts,8)))+QRandomGenerator::global()->bounded(3));
        outbox_[0]=update;saveCache();setBusy(false);setStatus(owned||transient?apiError(r):"Focus block could not be confirmed. It remains in the queue; no different event ID will be generated when retrying.");
    };
    api("POST",google::eventPath(op.value("calendarId").toString()),op.value("payload").toObject(),[this,op,callback](Response r){
        if(r.status==409)api("GET",google::eventPath(op.value("calendarId").toString(),op.value("id").toString()),{},callback);else callback(r);
    });
}
void GoogleCalendar::stopRequests(){
    ++generation_;cancelAuthorization();auto replies=replies_;for(auto reply:replies)reply->abort();replies_.clear();tokenWaiters_.clear();refreshing_=false;busy_=false;
}
void GoogleCalendar::disconnectGoogle(){
    stopRequests();auto token=credentials_.value("refresh_token").toString();
    QString error;bool removed=vault_.remove(error);credentials_={};accessToken_.clear();expires_=0;accountVerified_=false;calendars_={};events_={};outbox_={};deepReceipts_={};tasks_={};taskLists_={};
    settings_.remove("google/accountPrimary");settings_.remove("google/selectedCalendars");settings_.remove("google/focusCalendarId");settings_.remove("google/calendarCreationUncertain");settings_.remove("google/taskList");settings_.remove("google/taskCreationUncertain");settings_.sync();
    QFile::remove(cachePath_);
    if(!token.isEmpty()){
        QUrlQuery form;form.addQueryItem("token",token);
        raw("POST",QUrl("https://oauth2.googleapis.com/revoke"),formBody(form),"application/x-www-form-urlencoded",false,[this,removed,error](Response r){setStatus(!removed?error:r.status==200?"Disconnected. Local calendar cache and queued focus blocks were removed. Remote events remain.":"Disconnected locally. Google revocation could not be confirmed; remove access in your Google Account security settings.");});
    }
    setStatus(removed?"Disconnected locally. Imported OAuth credentials and cached calendar data were removed. Remote events remain.":error);
}
