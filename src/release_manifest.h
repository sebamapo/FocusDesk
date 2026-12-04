#pragma once
#include <QJsonObject>
#include <QRegularExpression>
#include <QVersionNumber>
#include <QUrl>
namespace release {
struct Manifest {QString version,file,sha256;QUrl url;};
inline bool parse(QJsonObject json,QString current,Manifest& result,QString& error){
    result={json.value("version").toString(),json.value("file").toString(),json.value("sha256").toString().toLower(),QUrl(json.value("url").toString())};
    if(!QRegularExpression("^\\d+\\.\\d+\\.\\d+$").match(result.version).hasMatch()||QVersionNumber::fromString(result.version)<=QVersionNumber::fromString(current)){error="No newer compatible release is available.";return false;}
    if(!QRegularExpression("^[a-f0-9]{64}$").match(result.sha256).hasMatch()||!QRegularExpression("^[A-Za-z0-9][A-Za-z0-9._-]*\\.exe$").match(result.file).hasMatch()){error="The release manifest has an invalid filename or checksum.";return false;}
    if(!result.url.isEmpty()&&(result.url.scheme()!="https"||result.url.host().isEmpty()||!result.url.userInfo().isEmpty())){error="Update downloads must use HTTPS without embedded credentials.";return false;}return true;
}
}
