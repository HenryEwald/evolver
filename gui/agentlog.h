#pragma once
#include <QDateTime>
#include <QJsonArray>
#include <QJsonObject>
#include <QVector>
struct AgentCallRow {
    QDateTime time; QString tool,arguments,outcome; qint64 milliseconds=0;
};
class AgentLog {
public:
    void append(const QString &,const QJsonObject &,const QString &outcome,qint64 milliseconds);
    QVector<AgentCallRow> rows;
    quint64 rowsRevision=0;
    QJsonArray questions;
    QString client,project;
    bool paused=false,jobActive=false; int activeCalls=0,engines=0,engineLimit=0;
    double hours=0,hourLimit=0,diskGb=0,diskLimit=0;
    QString status() const;
};
