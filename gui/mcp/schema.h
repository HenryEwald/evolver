#pragma once
#include <QJsonArray>
#include <QJsonObject>
#include <QMap>
#include <QStringList>
#include <QVector>
namespace Mcp {
QJsonObject objectSchema(const QJsonObject &properties,const QStringList &required);
QJsonObject prop(const QString &type,const QString &description);
QJsonObject enumProp(const QStringList &values,const QString &description);
bool validateArgs(const QJsonObject &schema,const QJsonObject &args,QString *error);
QJsonValue compactNumber(const QString &engineDecimal,bool full);
QJsonObject table(const QStringList &columns,const QMap<QString,QString> &units,const QVector<QJsonArray> &rows);
}
