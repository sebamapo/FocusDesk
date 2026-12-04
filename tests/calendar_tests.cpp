#include "fake_google.h"
class CalendarTests final:public QObject {
    Q_OBJECT
    void callback(QUrl redirect,QString state,QString code="test+code"){
        QTcpSocket socket;socket.connectToHost(QHostAddress::LocalHost,static_cast<quint16>(redirect.port()));QTRY_COMPARE_WITH_TIMEOUT(socket.state(),QAbstractSocket::ConnectedState,3000);
        QUrlQuery query;query.addQueryItem("state",state);query.addQueryItem("code",code);
        QByteArray request="GET "+redirect.path().toUtf8()+"?"+query.query(QUrl::FullyEncoded).toUtf8()+" HTTP/1.1\r\nHost: 127.0.0.1:"+QByteArray::number(redirect.port())+"\r\n\r\n";
        socket.write(request);QTRY_VERIFY_WITH_TIMEOUT(socket.bytesAvailable()>0||socket.state()==QAbstractSocket::UnconnectedState,3000);
    }
private slots:
    void automaticCalendarCreationDoesNotLoopAfterPermissionFailure(){
        QTemporaryDir dir(QDir::currentPath()+"/deep-create-test-XXXXXX");QSettings settings(dir.path()+"/prefs.ini",QSettings::IniFormat);MemoryVault vault;authorize(vault,true);FakeNetwork network;queueRefresh(network);GoogleCalendar service(settings,dir.path(),vault,&network);service.refresh();QTRY_VERIFY_WITH_TIMEOUT(!service.busy(),3000);auto before=network.calls.size();auto now=QDateTime::currentMSecsSinceEpoch();focusdesk::Session session{"deep-no-calendar","Task","countdown","completed",now-600000,now,600000,0};network.add(403);QVERIFY(service.scheduleDeepSession(session).isEmpty());QTRY_VERIFY_WITH_TIMEOUT(!service.busy(),3000);QCOMPARE(network.calls.size(),before+1);QVERIFY(service.scheduleDeepSession(session).isEmpty());QCOMPARE(network.calls.size(),before+1);QCOMPARE(network.unexpected,0);
    }
    void automaticDeepSessionThresholdExactTimesAndIdempotency(){
        QTemporaryDir dir(QDir::currentPath()+"/deep-calendar-test-XXXXXX");QSettings settings(dir.path()+"/prefs.ini",QSettings::IniFormat);settings.setValue("google/focusCalendarId","focus-calendar");MemoryVault v;authorize(v,true);FakeNetwork n;queueRefresh(n);auto service=std::make_unique<GoogleCalendar>(settings,dir.path(),v,&n);service->refresh();QTRY_VERIFY_WITH_TIMEOUT(!service->busy(),3000);
        auto start=QDateTime::fromString("2026-10-28T09:00:00-03:00",Qt::ISODate).toMSecsSinceEpoch();focusdesk::Session session{"local-session-1","Análisis profundo","countdown","completed",start,start+900123,599999,0};QVERIFY(service->scheduleDeepSession(session).isEmpty());QCOMPARE(service->pendingCount(),0);
        session.elapsed=600000;n.add(503);auto id=service->scheduleDeepSession(session);QVERIFY(!id.isEmpty());QTRY_VERIFY_WITH_TIMEOUT(!service->busy(),3000);QCOMPARE(service->pendingCount(),1);auto payload=QJsonDocument::fromJson(n.calls.last().body).object();QCOMPARE(payload.value("id").toString(),id);QCOMPARE(QDateTime::fromString(payload.value("end").toObject().value("dateTime").toString(),Qt::ISODateWithMs).toMSecsSinceEpoch(),session.updated);QCOMPARE(payload.value("summary").toString(),session.label);QCOMPARE(service->scheduleDeepSession(session),id);QCOMPARE(service->pendingCount(),1);QCOMPARE(n.unexpected,0);
        service.reset();FakeNetwork retry;queueRefresh(retry);retry.add(200,{{"items",QJsonArray{}}});service=std::make_unique<GoogleCalendar>(settings,dir.path(),v,&retry);service->refresh();QTRY_VERIFY_WITH_TIMEOUT(!service->busy(),3000);retry.add(409);retry.add(200,payload);service->retryPending();QTRY_COMPARE_WITH_TIMEOUT(service->pendingCount(),0,3000);auto count=retry.calls.size();QCOMPARE(service->scheduleDeepSession(session),id);QCOMPARE(retry.calls.size(),count);QCOMPARE(retry.unexpected,0);
    }
    void knownPkceAndEventPayload(){
        QCOMPARE(google::pkceChallenge("dBjftJeZ4CVP-mB92K27uhbUJU1p1r_wW1gFWFOEjXk"),QString("E9Melhoa2OwvFrEMTJguCHaoeK1t8URWbuGJSstw-cM"));
        auto id=google::eventId();QVERIFY(QRegularExpression("^[0-9a-f]{32}$").match(id).hasMatch());
        auto start=QDateTime::fromString("2026-11-01T09:00:00-03:00",Qt::ISODate);auto event=google::focusEvent(id,"Write",start,25);
        QCOMPARE(event.value("start").toObject().value("dateTime").toString(),QString("2026-11-01T12:00:00Z"));
        QCOMPARE(event.value("end").toObject().value("dateTime").toString(),QString("2026-11-01T12:25:00Z"));
        QCOMPARE(event.value("extendedProperties").toObject().value("private").toObject().value("focusdeskBlockId").toString(),id);
    }
    void credentialImportValidationAndFailure(){
        QTemporaryDir dir(QDir::currentPath()+"/calendar-test-XXXXXX");QSettings settings(dir.path()+"/prefs.ini",QSettings::IniFormat);MemoryVault v;FakeNetwork n;GoogleCalendar service(settings,dir.path(),v,&n);
        QVERIFY(!service.importCredentials("{\"web\":{\"client_id\":\"synthetic.apps.googleusercontent.com\"}}"));QVERIFY(!service.configured());
        auto json=QJsonDocument(QJsonObject{{"installed",QJsonObject{{"client_id","synthetic.apps.googleusercontent.com"},{"client_secret","synthetic"}}}}).toJson();
        v.fail=true;QVERIFY(!service.importCredentials(json));QVERIFY(!service.configured());
        v.fail=false;QVERIFY(service.importCredentials(json));QVERIFY(service.configured());QVERIFY(!service.connected());QCOMPARE(n.calls.size(),0);
    }
    void calendarPaginationAndExpandedAgenda(){
        QTemporaryDir dir(QDir::currentPath()+"/calendar-test-XXXXXX");QSettings settings(dir.path()+"/prefs.ini",QSettings::IniFormat);MemoryVault v;authorize(v);FakeNetwork n;
        n.add(200,{{"access_token","access-synthetic"},{"expires_in",3600}});
        n.add(200,{{"items",QJsonArray{primaryCalendar()}},{"nextPageToken","page-two"}});
        n.add(200,{{"items",QJsonArray{QJsonObject{{"id","shared"},{"summary","Shared"}}}}});
        n.add(200,{{"items",QJsonArray{QJsonObject{{"id","one"},{"summary","Meeting"},{"start",QJsonObject{{"dateTime","2026-11-01T09:00:00-03:00"}}},{"end",QJsonObject{{"dateTime","2026-11-01T10:00:00-03:00"}}}},QJsonObject{{"id","deleted"},{"status","cancelled"}}}},{"nextPageToken","events-two"}});
        n.add(200,{{"items",QJsonArray{QJsonObject{{"id","all-day"},{"summary","Holiday"},{"start",QJsonObject{{"date","2026-11-02"}}},{"end",QJsonObject{{"date","2026-11-03"}}}}}}});
        GoogleCalendar service(settings,dir.path(),v,&n);service.refresh();QTRY_VERIFY_WITH_TIMEOUT(!service.busy(),3000);
        QCOMPARE(service.calendars().size(),2);QCOMPARE(service.events().size(),2);QCOMPARE(n.unexpected,0);QCOMPARE(n.calls.size(),5);
        QVERIFY(n.calls[2].url.query().contains("pageToken=page-two"));QVERIFY(n.calls[3].url.query().contains("singleEvents=true"));
        QCOMPARE(n.calls[0].authorization,QByteArray());QCOMPARE(n.calls[1].authorization,QByteArray("Bearer access-synthetic"));
        QFile cache(dir.path()+"/calendar-cache.json");QVERIFY(cache.open(QIODevice::ReadOnly));auto bytes=cache.readAll();QVERIFY(!bytes.contains("access-synthetic"));QVERIFY(!bytes.contains("refresh-synthetic"));
    }
    void oauthStateLoopbackAndFormEncoding(){
        QTemporaryDir dir(QDir::currentPath()+"/calendar-test-XXXXXX");QSettings settings(dir.path()+"/prefs.ini",QSettings::IniFormat);MemoryVault v;v.data={{"client_id","synthetic.apps.googleusercontent.com"},{"client_secret","synthetic+secret"}};FakeNetwork n;
        n.add(200,{{"access_token","access-synthetic"},{"refresh_token","refresh-synthetic"},{"scope",scopes()},{"expires_in",3600}});
        n.add(200,{{"items",QJsonArray{primaryCalendar()}}});n.add(200,{{"items",QJsonArray{}}});
        GoogleCalendar service(settings,dir.path(),v,&n);QSignalSpy browser(&service,&GoogleCalendar::authorizationRequested);service.connectGoogle(false);QCOMPARE(browser.size(),1);
        QUrlQuery auth(browser.first()[0].toUrl());QCOMPARE(auth.queryItemValue("code_challenge_method"),QString("S256"));QVERIFY(auth.queryItemValue("scope").contains("calendar.events.readonly"));
        auto redirect=QUrl(auth.queryItemValue("redirect_uri",QUrl::FullyDecoded));auto state=auth.queryItemValue("state");
        callback(redirect,"wrong-state");QCOMPARE(n.calls.size(),0);QVERIFY(service.busy());
        callback(redirect,state);QTRY_VERIFY_WITH_TIMEOUT(!service.busy(),3000);QVERIFY(service.connected());QCOMPARE(n.unexpected,0);QCOMPARE(n.calls.size(),3);
        QVERIFY(n.calls[0].body.contains("code=test%2Bcode"));QVERIFY(n.calls[0].body.contains("client_secret=synthetic%2Bsecret"));
        QUrlQuery form(QString::fromUtf8(n.calls[0].body));auto verifier=form.queryItemValue("code_verifier",QUrl::FullyDecoded).toLatin1();QCOMPARE(google::pkceChallenge(verifier),auth.queryItemValue("code_challenge"));
    }
    void rejectedPartialPermissions(){
        QTemporaryDir dir(QDir::currentPath()+"/calendar-test-XXXXXX");QSettings settings(dir.path()+"/prefs.ini",QSettings::IniFormat);MemoryVault v;v.data={{"client_id","synthetic.apps.googleusercontent.com"}};FakeNetwork n;
        n.add(200,{{"access_token","access-synthetic"},{"refresh_token","refresh-synthetic"},{"scope",google::readScopes().first()},{"expires_in",3600}});
        GoogleCalendar service(settings,dir.path(),v,&n);QSignalSpy browser(&service,&GoogleCalendar::authorizationRequested);service.connectGoogle(false);QCOMPARE(browser.size(),1);QUrlQuery auth(browser.first()[0].toUrl());
        callback(QUrl(auth.queryItemValue("redirect_uri",QUrl::FullyDecoded)),auth.queryItemValue("state"));QTRY_VERIFY_WITH_TIMEOUT(!service.busy(),3000);
        QVERIFY(!service.connected());QVERIFY(service.status().contains("permissions"));QVERIFY(!v.data.contains("refresh_token"));QCOMPARE(n.calls.size(),1);
    }
    void durableQueueAndDuplicateRecovery(){
        QTemporaryDir dir(QDir::currentPath()+"/calendar-test-XXXXXX");QSettings settings(dir.path()+"/prefs.ini",QSettings::IniFormat);settings.setValue("google/focusCalendarId","focus-calendar");MemoryVault v;authorize(v,true);FakeNetwork n;queueRefresh(n);
        auto service=std::make_unique<GoogleCalendar>(settings,dir.path(),v,&n);service->refresh();QTRY_VERIFY_WITH_TIMEOUT(!service->busy(),3000);
        n.add(503);service->schedule("Write code",QDateTime::currentDateTime().addSecs(3600),25);QTRY_VERIFY_WITH_TIMEOUT(!service->busy(),3000);QCOMPARE(service->pendingCount(),1);
        auto payload=QJsonDocument::fromJson(n.calls.last().body).object();auto id=payload.value("id").toString();QVERIFY(!id.isEmpty());service.reset();
        FakeNetwork retry;queueRefresh(retry);retry.add(200,{{"items",QJsonArray{}}});service=std::make_unique<GoogleCalendar>(settings,dir.path(),v,&retry);QCOMPARE(service->pendingCount(),1);service->refresh();QTRY_VERIFY_WITH_TIMEOUT(!service->busy(),3000);
        retry.add(409);payload["htmlLink"]="https://calendar.google.com/calendar/event?eid=synthetic";retry.add(200,payload);QSignalSpy done(service.get(),&GoogleCalendar::scheduled);service->retryPending();
        QTRY_COMPARE_WITH_TIMEOUT(service->pendingCount(),0,3000);QCOMPARE(done.size(),1);QCOMPARE(retry.unexpected,0);
        QCOMPARE(QJsonDocument::fromJson(retry.calls[4].body).object().value("id").toString(),id);QVERIFY(retry.calls[5].url.path().endsWith('/'+id));
    }
    void revokedRefreshTokenRequiresReconnect(){
        QTemporaryDir dir(QDir::currentPath()+"/calendar-test-XXXXXX");QSettings settings(dir.path()+"/prefs.ini",QSettings::IniFormat);MemoryVault v;authorize(v);FakeNetwork n;n.add(400,{{"error","invalid_grant"}});
        GoogleCalendar service(settings,dir.path(),v,&n);service.refresh();QTRY_VERIFY_WITH_TIMEOUT(!service.busy(),3000);QVERIFY(!service.connected());QVERIFY(!v.data.contains("refresh_token"));QCOMPARE(n.calls.size(),1);
    }
    void malformedResponsePreservesCache(){
        QTemporaryDir dir(QDir::currentPath()+"/calendar-test-XXXXXX");QSettings settings(dir.path()+"/prefs.ini",QSettings::IniFormat);MemoryVault v;authorize(v);FakeNetwork n;queueRefresh(n);
        GoogleCalendar service(settings,dir.path(),v,&n);service.refresh();QTRY_VERIFY_WITH_TIMEOUT(!service.busy(),3000);QCOMPARE(service.calendars().size(),2);
        settings.setValue("google/focusCalendarId","focus-calendar");n.addRaw(200,"<html>not a Google JSON response</html>");service.refresh();QTRY_VERIFY_WITH_TIMEOUT(!service.busy(),3000);
        QCOMPARE(service.calendars().size(),2);QVERIFY(service.hasFocusCalendar());QCOMPARE(settings.value("google/accountPrimary").toString(),QString("owner@example.invalid"));QCOMPARE(n.unexpected,0);
    }
    void disconnectCancelsInFlightAuthorization(){
        QTemporaryDir dir(QDir::currentPath()+"/calendar-test-XXXXXX");QSettings settings(dir.path()+"/prefs.ini",QSettings::IniFormat);MemoryVault v;authorize(v);FakeNetwork n;n.add(200,{{"access_token","should-not-return"},{"expires_in",3600}});n.add(200);
        GoogleCalendar service(settings,dir.path(),v,&n);service.refresh();service.disconnectGoogle();QTest::qWait(50);QVERIFY(!service.connected());QVERIFY(v.data.isEmpty());QVERIFY(service.events().isEmpty());QCOMPARE(n.calls.size(),2);QVERIFY(!QFile::exists(dir.path()+"/calendar-cache.json"));
    }
    void accountSwitchDropsOldWriteTarget(){
        QTemporaryDir dir(QDir::currentPath()+"/calendar-test-XXXXXX");QSettings settings(dir.path()+"/prefs.ini",QSettings::IniFormat);settings.setValue("google/accountPrimary","old@example.invalid");settings.setValue("google/focusCalendarId","old-focus");MemoryVault v;authorize(v,true);FakeNetwork n;queueRefresh(n,"new@example.invalid");
        GoogleCalendar service(settings,dir.path(),v,&n);service.refresh();QTRY_VERIFY_WITH_TIMEOUT(!service.busy(),3000);QVERIFY(!service.hasFocusCalendar());QCOMPARE(settings.value("google/accountPrimary").toString(),QString("new@example.invalid"));QCOMPARE(n.unexpected,0);
    }
    void tasksPaginationAndDateOnlyPayload(){
        QTemporaryDir dir(QDir::currentPath()+"/calendar-test-XXXXXX");QSettings settings(dir.path()+"/prefs.ini",QSettings::IniFormat);MemoryVault v;authorize(v,true);v.data["scope"]=scopes(true)+" "+google::tasksScope();FakeNetwork n;queueRefresh(n);
        n.add(200,{{"items",QJsonArray{QJsonObject{{"id","list-a"},{"title","My tasks"}}}},{"nextPageToken","list-next"}});
        n.add(200,{{"items",QJsonArray{QJsonObject{{"id","list-b"},{"title","Other"}}}}});
        n.add(200,{{"items",QJsonArray{QJsonObject{{"id","task-a"},{"title","Check account"},{"due","2026-10-28T00:00:00.000Z"},{"status","needsAction"}}}},{"nextPageToken","task-next"}});
        n.add(200,{{"items",QJsonArray{QJsonObject{{"id","task-b"},{"title","Completed"},{"status","completed"},{"hidden",true}}}}});
        GoogleCalendar service(settings,dir.path(),v,&n);service.refresh();QTRY_VERIFY_WITH_TIMEOUT(!service.busy(),3000);QCOMPARE(service.taskLists().size(),2);QCOMPARE(service.tasks().size(),2);QCOMPARE(service.selectedTaskList(),QString("list-a"));QCOMPARE(n.unexpected,0);
        QCOMPARE(n.calls[3].url.host(),QString("tasks.googleapis.com"));QVERIFY(n.calls[5].url.query().contains("showHidden=true"));QVERIFY(n.calls[6].url.query().contains("pageToken=task-next"));
        auto payload=google::taskPayload("  Task  ","Notes",QDate(2026,10,28));QCOMPARE(payload.value("title").toString(),QString("Task"));QCOMPARE(payload.value("due").toString(),QString("2026-10-28T00:00:00.000Z"));QVERIFY(google::taskPayload("Task","",{}).value("due").isNull());
    }
    void createCompleteEditDeleteGoogleTask(){
        QTemporaryDir dir(QDir::currentPath()+"/calendar-test-XXXXXX");QSettings settings(dir.path()+"/prefs.ini",QSettings::IniFormat);MemoryVault v;authorize(v);v.data["scope"]=scopes()+" "+google::tasksScope();FakeNetwork n;queueRefresh(n);n.add(200,{{"items",QJsonArray{QJsonObject{{"id","list-a"},{"title","My tasks"}}}}});n.add(200,{{"items",QJsonArray{}}});
        GoogleCalendar service(settings,dir.path(),v,&n);service.refresh();QTRY_VERIFY_WITH_TIMEOUT(!service.busy(),3000);
        n.add(200,{{"id","task-new"},{"title","Write"},{"notes","Review design"},{"due","2026-10-28T00:00:00.000Z"},{"status","needsAction"}});service.createTask("Write","Review design",QDate(2026,10,28));QTRY_VERIFY_WITH_TIMEOUT(!service.busy(),3000);QCOMPARE(service.tasks().size(),1);QCOMPARE(n.calls.last().method,QByteArray("POST"));
        auto task=service.tasks().first().toObject();QCOMPARE(task.value("listId").toString(),QString("list-a"));n.add(200,{{"id","task-new"},{"status","completed"}});service.updateTask(task,{{"status","completed"}});QTRY_VERIFY_WITH_TIMEOUT(!service.busy(),3000);QCOMPARE(service.tasks().first().toObject().value("status").toString(),QString("completed"));auto patch=QJsonDocument::fromJson(n.calls.last().body).object();QCOMPARE(patch.size(),1);QVERIFY(!patch.contains("due"));
        task=service.tasks().first().toObject();n.add(200,{{"id","task-new"},{"title","Revised"},{"due",QJsonValue(QJsonValue::Null)}});service.updateTask(task,google::taskPayload("Revised","",{}));QTRY_VERIFY_WITH_TIMEOUT(!service.busy(),3000);QVERIFY(service.tasks().first().toObject().value("due").isNull());
        task=service.tasks().first().toObject();n.add(204);service.deleteTask(task);QTRY_VERIFY_WITH_TIMEOUT(!service.busy(),3000);QVERIFY(service.tasks().isEmpty());QCOMPARE(n.calls.last().method,QByteArray("DELETE"));QCOMPARE(n.unexpected,0);
    }
    void uncertainTaskCreateIsNotRetried(){
        QTemporaryDir dir(QDir::currentPath()+"/calendar-test-XXXXXX");QSettings settings(dir.path()+"/prefs.ini",QSettings::IniFormat);MemoryVault v;authorize(v);v.data["scope"]=scopes()+" "+google::tasksScope();FakeNetwork n;queueRefresh(n);n.add(200,{{"items",QJsonArray{QJsonObject{{"id","list-a"},{"title","My tasks"}}}}});n.add(200,{{"items",QJsonArray{}}});GoogleCalendar service(settings,dir.path(),v,&n);service.refresh();QTRY_VERIFY_WITH_TIMEOUT(!service.busy(),3000);
        n.add(503);service.createTask("Unique task","",{});QTRY_VERIFY_WITH_TIMEOUT(!service.busy(),3000);auto calls=n.calls.size();service.createTask("Unique task","",{});QCOMPARE(n.calls.size(),calls);QVERIFY(settings.value("google/taskCreationUncertain").toBool());QCOMPARE(n.unexpected,0);
    }
    void visibleWeekUsesFullBoundaries(){
        QTemporaryDir dir(QDir::currentPath()+"/calendar-test-XXXXXX");QSettings settings(dir.path()+"/prefs.ini",QSettings::IniFormat);MemoryVault v;authorize(v);FakeNetwork n;queueRefresh(n);GoogleCalendar service(settings,dir.path(),v,&n);service.setVisibleRange(QDate(2026,10,26),QDate(2026,11,2));QTRY_VERIFY_WITH_TIMEOUT(!service.busy(),3000);
        QUrlQuery query(n.calls.last().url);auto start=QDateTime::fromString(query.queryItemValue("timeMin",QUrl::FullyDecoded),Qt::ISODate).toLocalTime(),end=QDateTime::fromString(query.queryItemValue("timeMax",QUrl::FullyDecoded),Qt::ISODate).toLocalTime();QCOMPARE(start.date(),QDate(2026,10,26));QCOMPARE(start.time(),QTime(0,0));QCOMPARE(end.date(),QDate(2026,11,2));QCOMPARE(end.time(),QTime(0,0));
    }
    void eventChangesUseEtagsAndRespectOwnership(){
        QTemporaryDir dir(QDir::currentPath()+"/calendar-test-XXXXXX");QSettings settings(dir.path()+"/prefs.ini",QSettings::IniFormat);settings.setValue("google/focusCalendarId","focus-calendar");MemoryVault v;authorize(v,true);FakeNetwork n;queueRefresh(n);GoogleCalendar service(settings,dir.path(),v,&n);service.refresh();QTRY_VERIFY_WITH_TIMEOUT(!service.busy(),3000);
        auto start=QDateTime::currentDateTime().addSecs(3600);auto e=google::focusEvent("owned","Write",start,30);e["calendarId"]="focus-calendar";e["etag"]="\"v1\"";QVERIFY(service.editableEvent(e));auto unrelated=e;unrelated["calendarId"]="other-calendar";QVERIFY(!service.editableEvent(unrelated));int calls=n.calls.size();service.editEvent(unrelated,"Changed",start,start.addSecs(3600));QCOMPARE(n.calls.size(),calls);
        n.add(412);service.editEvent(e,"Changed",start,start.addSecs(3600));QTRY_VERIFY_WITH_TIMEOUT(!service.busy(),3000);QCOMPARE(n.calls.last().etag,QByteArray("\"v1\""));QVERIFY(service.status().contains("changed in Google"));QVERIFY(service.events().isEmpty());
        auto changed=e;changed["summary"]="Changed";changed["etag"]="\"v2\"";n.add(200,changed);service.editEvent(e,"Changed",start,start.addSecs(3600));QTRY_VERIFY_WITH_TIMEOUT(!service.busy(),3000);QCOMPARE(service.events().size(),1);n.add(204);service.deleteEvent(service.events().first().toObject());QTRY_VERIFY_WITH_TIMEOUT(!service.busy(),3000);QVERIFY(service.events().isEmpty());QCOMPARE(n.calls.last().etag,QByteArray("\"v2\""));QCOMPARE(n.unexpected,0);
    }
    void tasksRequireExplicitAdditionalScope(){
        QTemporaryDir dir(QDir::currentPath()+"/calendar-test-XXXXXX");QSettings settings(dir.path()+"/prefs.ini",QSettings::IniFormat);MemoryVault v;v.data={{"client_id","synthetic.apps.googleusercontent.com"}};FakeNetwork n;GoogleCalendar service(settings,dir.path(),v,&n);QSignalSpy browser(&service,&GoogleCalendar::authorizationRequested);service.connectGoogle(true,true);QCOMPARE(browser.size(),1);QUrlQuery query(browser.first()[0].toUrl());QVERIFY(query.queryItemValue("scope").contains(google::tasksScope()));QVERIFY(query.queryItemValue("scope").contains(google::writeScope()));service.cancelAuthorization();QVERIFY(!service.canUseTasks());QCOMPARE(n.calls.size(),0);
    }
    void ownedCalendarWritingIsOptionalAndScoped(){
        QTemporaryDir dir(QDir::currentPath()+"/calendar-test-XXXXXX");QSettings settings(dir.path()+"/prefs.ini",QSettings::IniFormat);MemoryVault v;authorize(v);v.data["scope"]=scopes()+" "+google::ownedEventsScope();FakeNetwork n;queueRefresh(n);GoogleCalendar service(settings,dir.path(),v,&n);service.refresh();QTRY_VERIFY_WITH_TIMEOUT(!service.busy(),3000);
        QVERIFY(service.canEditOwnedCalendars());QVERIFY(service.calendarWritable("owner@example.invalid"));QVERIFY(!service.calendarWritable("not-owned"));
        auto start=QDateTime::currentDateTime().addSecs(3600);auto existing=google::focusEvent("existing","Meeting",start,30);existing.remove("extendedProperties");existing["calendarId"]="owner@example.invalid";existing["etag"]="\"old\"";QVERIFY(service.editableEvent(existing));
        n.add(200,existing);service.editEvent(existing,"Renamed",start,start.addSecs(3600));QTRY_VERIFY_WITH_TIMEOUT(!service.busy(),3000);QCOMPARE(n.calls.last().method,QByteArray("PATCH"));QCOMPARE(n.calls.last().etag,QByteArray("\"old\""));QCOMPARE(n.unexpected,0);
    }
    void windowsVaultRoundTrip(){
#ifdef Q_OS_WIN
        WindowsCredentialStore vault("FocusDesk/Test/"+QUuid::createUuid().toString(QUuid::WithoutBraces));QString error;
        bool written=vault.write({{"synthetic","not-a-real-token"}},error);
        if(!written&&error.contains("Windows error 5"))QSKIP("This execution sandbox denies Credential Manager writes. Run this test in the normal Windows user session to validate the native vault.");
        QVERIFY2(written,qPrintable(error));auto read=vault.read(error);bool removed=vault.remove(error);QVERIFY2(removed,qPrintable(error));QCOMPARE(read.value("synthetic").toString(),QString("not-a-real-token"));QVERIFY(vault.read(error).isEmpty());
#endif
    }
};
QTEST_GUILESS_MAIN(CalendarTests)
#include "calendar_tests.moc"
