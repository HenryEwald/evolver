#pragma once

#include <QString>

namespace CommandHistory {
enum class Kind { Action, Console, Menu, Form, Editor, Agent, Camera, Startup, Reply, Display, SavedState, Seed };
enum class Dependency { None, Program, PrivateModel, Results };
enum class Replay { Command, Answer, StartingModel, Audit };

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
}
