#include "maintenance_widget.h"
#include "profile_storage.h"
#include "release_manifest.h"
#include <QVBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QFileDialog>
#include <QMessageBox>
#include <QCoreApplication>
#include <QDateTime>
#include <QDesktopServices>
#include <QJsonDocument>
#include <QFile>
#include <QFileInfo>
#include <QDir>
#include <QSaveFile>
#include <QCryptographicHash>
#include <QNetworkReply>
#include <QThread>
#include <QPointer>
#include <memory>
namespace {QLabel* note(QString text){auto label=new QLabel(text);label->setTextFormat(Qt::PlainText);label->setWordWrap(true);return label;}}
MaintenanceWidget::MaintenanceWidget(Controller& c,QWidget* parent):QFrame(parent),c_(c){
 network_.setTransferTimeout(30000);setObjectName("card");auto layout=new QVBoxLayout(this);layout->setContentsMargins(25,23,25,23);auto title=note("Backups, recovery & updates");title->setObjectName("sectionTitle");layout->addWidget(title);
 layout->addWidget(note("SQLite backups are made daily while the app runs; the last 14 daily copies are kept. They contain activity, categories and sessions. Google credentials and preferences are not included in a database backup. Keep backups private."));
 auto add=[&](QString text,QString name){auto b=new QPushButton(text);b->setObjectName(name);layout->addWidget(b);return b;};auto backup=add("Back up database…","backupDatabase"),restore=add("Restore database backup…","restoreDatabase"),check=add("Check for updates","checkUpdates"),offline=add("Install offline update…","offlineUpdate");
 auto versions=add("Open installed versions (rollback)","installedVersions");connect(versions,&QPushButton::clicked,this,[]{QDesktopServices::openUrl(QUrl::fromLocalFile(QFileInfo(QCoreApplication::applicationDirPath()).dir().absolutePath()));});
 status_=note("Current version: "+QCoreApplication::applicationVersion());status_->setObjectName("maintenanceStatus");layout->addWidget(status_);
 connect(backup,&QPushButton::clicked,this,[this]{auto path=QFileDialog::getSaveFileName(this,"Save database backup",QDir::homePath()+"/FocusDesk-backup.sqlite","SQLite backup (*.sqlite)");if(path.isEmpty())return;status_->setText("Creating a consistent backup in the background…");c_.backup(path);});connect(&c_,&Controller::backupSaved,this,[this](QString path){status_->setText("Database backup saved: "+path);if(!pendingInstaller_.isEmpty()&&path==pendingBackup_){auto installer=pendingInstaller_;pendingInstaller_.clear();emit installerRequested(installer);}});connect(&c_,&Controller::reportError,this,[this](QString error){pendingInstaller_.clear();status_->setText(error);});
 connect(restore,&QPushButton::clicked,this,[this]{
    if(busy_)return;auto path=QFileDialog::getOpenFileName(this,"Choose database backup",c_.dataDirectory()+"/backups","SQLite backup (*.sqlite)");if(path.isEmpty())return;
    if(QMessageBox::question(this,"Restore and restart?","After validating the backup, the app will restart with it. A safety copy of the current database is saved first. Google connection and preferences stay unchanged.",QMessageBox::Yes|QMessageBox::Cancel,QMessageBox::Cancel)!=QMessageBox::Yes)return;
    busy_=true;status_->setText("Validating database backup in the background…");QPointer<MaintenanceWidget> guard(this);
    auto worker=QThread::create([guard,path]{QString error;bool valid=profile::validate(path,error);if(guard)QMetaObject::invokeMethod(guard,[guard,path,valid,error]{if(!guard)return;guard->busy_=false;if(!valid){guard->status_->setText(error);return;}emit guard->restartRequested({"--data-dir",guard->c_.dataDirectory(),"--restore-database",path,"--wait-for-profile"});},Qt::QueuedConnection);});connect(worker,&QThread::finished,worker,&QObject::deleteLater);worker->start();
 });
 connect(check,&QPushButton::clicked,this,&MaintenanceWidget::checkUpdates);connect(offline,&QPushButton::clicked,this,&MaintenanceWidget::offlineUpdate);
}
void MaintenanceWidget::offerInstaller(QString path){busy_=false;status_->setText("Installer checksum verified. Ready to update.");if(QMessageBox::question(this,"Install update?","Quit FocusDesk and open the verified installer? Your profile is kept separately from the program files.",QMessageBox::Yes|QMessageBox::Cancel,QMessageBox::Cancel)==QMessageBox::Yes){pendingInstaller_=path;status_->setText("Backing up the database before updating…");pendingBackup_=c_.dataDirectory()+"/backups/before-update-"+QDateTime::currentDateTimeUtc().toString("yyyyMMdd-HHmmss-zzz")+".sqlite";c_.backup(pendingBackup_);}}
void MaintenanceWidget::verifyInstaller(QString path,QString expected){
 if(busy_)return;busy_=true;status_->setText("Verifying installer in the background…");QPointer<MaintenanceWidget> guard(this);
 auto worker=QThread::create([guard,path,expected]{QFile file(path);QString error;QCryptographicHash hash(QCryptographicHash::Sha256);if(!file.open(QIODevice::ReadOnly)||file.size()>512LL*1024*1024||!hash.addData(&file))error="Cannot read the update installer.";else if(QString::fromLatin1(hash.result().toHex())!=expected)error="Installer checksum mismatch. The update was not started.";if(guard)QMetaObject::invokeMethod(guard,[guard,path,error]{if(!guard)return;guard->busy_=false;if(error.isEmpty())guard->offerInstaller(path);else guard->status_->setText(error);},Qt::QueuedConnection);});connect(worker,&QThread::finished,worker,&QObject::deleteLater);worker->start();
}
void MaintenanceWidget::offlineUpdate(){
 if(busy_)return;auto path=QFileDialog::getOpenFileName(this,"Choose the publisher's release manifest",{},"Release manifest (*.json)");if(path.isEmpty())return;QFile file(path);if(!file.open(QIODevice::ReadOnly)||file.size()>65536){status_->setText("Choose a valid release manifest smaller than 64 KB.");return;}release::Manifest manifest;QString error;if(!release::parse(QJsonDocument::fromJson(file.readAll()).object(),QCoreApplication::applicationVersion(),manifest,error)){status_->setText(error);return;}verifyInstaller(QFileInfo(path).dir().filePath(manifest.file),manifest.sha256);
}
void MaintenanceWidget::checkUpdates(){
 if(busy_)return;QFile config(QCoreApplication::applicationDirPath()+"/publisher.json");QString feed;if(config.open(QIODevice::ReadOnly)&&config.size()<65536)feed=QJsonDocument::fromJson(config.readAll()).object().value("update_feed").toString();QUrl url(feed);
 if(url.scheme()!="https"||url.host().isEmpty()||!url.userInfo().isEmpty()){status_->setText("No online release feed is configured by this publisher. Use Install offline update with a release manifest, or obtain a publisher-configured build.");return;}
 busy_=true;status_->setText("Checking the publisher's HTTPS release feed…");auto reply=network_.get(QNetworkRequest(url));auto bytes=std::make_shared<QByteArray>();connect(reply,&QNetworkReply::readyRead,this,[reply,bytes]{bytes->append(reply->readAll());if(bytes->size()>65536)reply->abort();});connect(reply,&QNetworkReply::finished,this,[this,reply,bytes]{bytes->append(reply->readAll());bool ok=reply->error()==QNetworkReply::NoError&&reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt()==200&&bytes->size()<=65536;reply->deleteLater();busy_=false;if(!ok){status_->setText("Could not read the release feed. Your installed version was not changed.");return;}release::Manifest manifest;QString error;if(!release::parse(QJsonDocument::fromJson(*bytes).object(),QCoreApplication::applicationVersion(),manifest,error)||manifest.url.isEmpty()){status_->setText(error.isEmpty()?"This release has no HTTPS installer URL.":error);return;}
    if(QMessageBox::question(this,"Update available",QString("Download FocusDesk %1?").arg(manifest.version),QMessageBox::Yes|QMessageBox::Cancel,QMessageBox::Cancel)!=QMessageBox::Yes)return;
    busy_=true;auto directory=c_.dataDirectory()+"/updates";QDir().mkpath(directory);auto path=directory+"/"+manifest.file;auto file=std::make_shared<QSaveFile>(path);if(!file->open(QIODevice::WriteOnly)){busy_=false;status_->setText("Cannot create the update download file.");return;}auto hash=std::make_shared<QCryptographicHash>(QCryptographicHash::Sha256);auto count=std::make_shared<qint64>(0);auto download=network_.get(QNetworkRequest(manifest.url));status_->setText("Downloading update…");
    auto consume=[file,hash,count,download]{auto data=download->readAll();*count+=data.size();if(*count>512LL*1024*1024||file->write(data)!=data.size()){download->abort();return;}hash->addData(data);};connect(download,&QNetworkReply::readyRead,this,consume);connect(download,&QNetworkReply::finished,this,[=,this]{consume();bool valid=download->error()==QNetworkReply::NoError&&download->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt()==200&&QString::fromLatin1(hash->result().toHex())==manifest.sha256&&*count<=512LL*1024*1024;download->deleteLater();busy_=false;if(!valid||!file->commit()){file->cancelWriting();status_->setText("Download or checksum verification failed. The installer was not started.");return;}offerInstaller(path);});
 });
}
