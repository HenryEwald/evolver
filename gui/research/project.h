#pragma once
#include <QJsonArray>
#include <QJsonObject>
#include <QVector>
#include <optional>
namespace Research {
struct Gate { QString kind; std::optional<double> tolerance; QString fixedAt; QJsonObject original; };
struct Target {
    QString id,chapter,tool,what,result,status,review; QStringList figures,variants;
    QJsonObject published,trace; Gate gate; QJsonObject original;
};
struct Project {
    QString directory,id,title; QJsonObject source,budget; QJsonArray assumptions,discrepancies;
    QVector<Target> targets; QJsonObject original; QByteArray originalBytes;
};
std::optional<Project> loadProject(const QString &directory,QString *error);
bool saveProject(const Project &,QString *error);
QByteArray projectBytes(const Project &);
struct Evaluation { QString status,detail; };
Evaluation evaluateTarget(const Target &,const QJsonObject &resultFile);
}
