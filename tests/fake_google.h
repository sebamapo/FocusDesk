#pragma once
#include "google_calendar.h"
#include <QFile>
#include <QDir>
#include <QJsonDocument>
#include <QQueue>
#include <QRegularExpression>
#include <QSignalSpy>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QUrlQuery>
#include <QUuid>
#include <QtTest>
#include <cstring>

class MemoryVault final : public CredentialStore {
public:
    QJsonObject data;bool fail=false;
    QJsonObject read(QString&) override{return data;}
    bool write(const QJsonObject& value,QString& error) override{if(fail){error="Synthetic secure-store failure";return false;}data=value;return true;}
    bool remove(QString&) override{data={};return true;}
};
class FakeReply final : public QNetworkReply {
public:
    FakeReply(const QNetworkRequest& request,QNetworkAccessManager::Operation operation,int status,QJsonObject json,QObject* parent,QByteArray raw={}):QNetworkReply(parent),body_(raw.isEmpty()?QJsonDocument(json).toJson(QJsonDocument::Compact):raw){
        setRequest(request);setUrl(request.url());setOperation(operation);setAttribute(QNetworkRequest::HttpStatusCodeAttribute,status);open(QIODevice::ReadOnly|QIODevice::Unbuffered);
        QTimer::singleShot(0,this,[this,status]{if(isFinished())return;if(status>=400)setError(QNetworkReply::ContentAccessDenied,"Synthetic HTTP failure");setFinished(true);emit readyRead();emit finished();});
    }
    void abort()override{if(!isFinished()){setError(QNetworkReply::OperationCanceledError,"Cancelled");setFinished(true);emit finished();}}
    qint64 bytesAvailable()const override{return body_.size()-offset_+QNetworkReply::bytesAvailable();}
protected:
    qint64 readData(char* output,qint64 maximum)override{auto count=std::min<qint64>(maximum,body_.size()-offset_);if(count<=0)return -1;memcpy(output,body_.constData()+offset_,static_cast<size_t>(count));offset_+=count;return count;}
private:QByteArray body_;qint64 offset_=0;
};
class FakeNetwork final : public QNetworkAccessManager {
public:
    struct Answer{int status;QJsonObject body;QByteArray raw;};
    struct Call{QUrl url;QByteArray method,body,authorization,etag;};
    QQueue<Answer> answers;QVector<Call> calls;int unexpected=0;bool echoEventCreates=false;
    void add(int status,QJsonObject body={}){answers.enqueue({status,body});}
    void addRaw(int status,QByteArray data){answers.enqueue({status,{},data});}
protected:
    QNetworkReply* createRequest(Operation op,const QNetworkRequest& request,QIODevice* data)override{
        calls.append({request.url(),request.attribute(QNetworkRequest::CustomVerbAttribute).toByteArray(),data?data->readAll():QByteArray(),request.rawHeader("Authorization"),request.rawHeader("If-Match")});
        Answer answer{500,{}};
        if(answers.isEmpty()&&echoEventCreates&&calls.last().method=="POST"&&request.url().path().endsWith("/events")){
            answer.status=200;answer.body=QJsonDocument::fromJson(calls.last().body).object();answer.body["etag"]="\"fixture\"";
        }else if(answers.isEmpty())++unexpected;else answer=answers.dequeue();
        return new FakeReply(request,op,answer.status,answer.body,this,answer.raw);
    }
};
static QString scopes(bool write=false){auto s=google::readScopes();if(write)s.append(google::writeScope());return s.join(' ');}
static void authorize(MemoryVault& v,bool write=false){v.data={{"client_id","synthetic.apps.googleusercontent.com"},{"client_secret","synthetic+secret"},{"refresh_token","refresh-synthetic"},{"scope",scopes(write)}};}
static QJsonObject primaryCalendar(QString id="owner@example.invalid"){return {{"id",id},{"summary","Personal"},{"primary",true},{"accessRole","owner"},{"timeZone","America/Montevideo"}};}
static void queueRefresh(FakeNetwork& n,QString primary="owner@example.invalid"){
    n.add(200,{{"access_token","access-synthetic"},{"expires_in",3600}});
    n.add(200,{{"items",QJsonArray{primaryCalendar(primary),QJsonObject{{"id","focus-calendar"},{"summary","FocusDesk"},{"accessRole","owner"}}}}});
    n.add(200,{{"items",QJsonArray{}}});
}
