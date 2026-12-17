#pragma once

#include "commandhistorykind.h"
#include <QList>
#include <QString>

namespace CommandHistory {
struct Record {
    QString command,origin,outcome;
    bool disposable=false,hidden=false;
    QString revision,time,error;
    Kind kind=Kind::Action;
    Replay replay=Replay::Audit;
    QString session,context,boundary,stamp,runId;
    int id=-1,group=-1;
    quint64 generation=0,endGeneration=0,request=0,execution=0,prompt=0;
    qint64 elapsed=0;
    bool stopRequested=false;
    Dependency dependency=Dependency::None;
    QString dependencyPath;
    QByteArray source,sha256;
    bool attached() const { return !disposable && !hidden && outcome!="sent"; }
};
// B1 pilot: the private owner of the journal's record storage. Append-only
// for the window lifetime; row IDs are immutable offsets into `records`.
// Shell keeps `historyRecords` as a compatibility view while consumers move.
class Journal {
public:
    QList<Record> records;
};
}
