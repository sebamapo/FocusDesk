#pragma once
#include <QString>
#include <QSqlDatabase>
namespace profile {
bool snapshot(QSqlDatabase db,const QString& destination,QString& error);
bool validate(const QString& path,QString& error);
bool restore(const QString& source,const QString& directory,QString& error);
bool importLegacy(const QString& sourceDirectory,const QString& directory,QString& error);
}
