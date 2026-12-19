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
// What a finished command leaves on each of its rows.
struct Settlement {
    QString outcome,boundary,revision,time,error;
    quint64 endGeneration=0;
    qint64 elapsed=0;
};

// B1 pilot: the private owner of the journal's record storage. Append-only
// for the window lifetime; row IDs are immutable offsets into `records`.
// Shell keeps `historyRecords` as a compatibility view while consumers move.
// Callers copy a Record out before dispatching: an observer may append.
class Journal {
public:
    QList<Record> records;

    int size() const { return records.size(); }
    bool contains(int id) const { return id>=0 && id<records.size(); }
    const Record &at(int id) const { return records.at(id); }

    // Gives `r` the next stable ID. A row sent while earlier rows still
    // wait for their outcome (`pending`) joins the first pending row's group.
    int append(Record r,const QList<int> &pending)
    {
        r.id=records.size();
        r.group=pending.isEmpty()?r.id:pending.first();
        records.append(r);
        return r.id;
    }

    // Writes one outcome onto every row a command produced. The error text
    // is kept only for an error outcome. IDs outside the journal are ignored.
    void settle(const QList<int> &rows,const Settlement &s)
    {
        for(int id:rows) {
            if(!contains(id)) continue;
            auto &r=records[id];
            r.outcome=s.outcome;
            r.boundary=s.boundary;
            r.revision=s.revision;
            r.endGeneration=s.endGeneration;
            r.time=s.time;
            r.elapsed=s.elapsed;
            if(s.outcome=="error") r.error=s.error;
        }
    }

    // Rows of one group, in ID order.
    QList<int> group(int g) const
    {
        QList<int> rows;
        for(const auto &r:records) if(r.group==g) rows<<r.id;
        return rows;
    }

    // Visible-row projection: the first ID the drawer renders so that it
    // lists at most `limit` rows of any kind but Display.
    int windowStart(int limit) const
    {
        int first=records.size(),count=0;
        while(first && count<limit)
            if(records.at(--first).kind!=Kind::Display) ++count;
        return first;
    }
};

// The drawer's result text: "Running" while sent, else the outcome and time.
inline QString resultLabel(const Record &r)
{
    if(r.outcome=="sent") return QStringLiteral("Running");
    const QString label=r.outcome=="ok"?"Succeeded":r.outcome=="error"?"Failed":
        r.outcome=="cancelled"?"Cancelled":"Interrupted";
    return label+" · "+QString::number(r.elapsed/1000.0,'f',3)+" s";
}
}
