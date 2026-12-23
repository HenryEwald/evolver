#pragma once
#include "jobs.h"
#include "runstore.h"
#include "sessions.h"
namespace Mcp {
// SE-FIT B4: a saved, ordered queue of approved datafiles and commands.
// runs/<queue>/queue.json is written once and never edited. Each attempt has
// its own run folder, attempt-<case>-<n>.json reserves it before launch, and
// case-<case>.json (written once) is the accepted result of the case.
struct QueueSource {
    QString error;
    QByteArray model;                 // the source with every include in place
    QString sourceHash;
    QJsonArray includes;              // {path, sha256}, in reading order
};
// Reads a datafile and its includes. Refuses files outside the allowed roots
// and text that would load another file or start a program.
QueueSource readQueueSource(const Policy &,const QString &project,const QString &file);
// Why these case commands cannot be approved; empty when they can.
QString queueCommandRefusal(const QString &commands);
struct QueueRequest { QString onFailure; std::optional<bool> retryOnce; };
// Compares every case with what was approved. Starts no engine and writes nothing.
QJsonObject checkCaseQueue(const Policy &,const EnginePool &,const QString &project,const QString &queue,double remainingSeconds,QString *error);
double queueBalance(const JobManager &);
ToolResult createCaseQueue(SessionManager &,const EnginePool &,const QJsonObject &args);
ToolResult runCaseQueue(SessionManager &,EnginePool &,JobManager &,const QString &queue,const QueueRequest &,ToolContext);
void registerCaseQueueTools(ToolRegistry &,SessionManager &,EnginePool &,JobManager &);
}
