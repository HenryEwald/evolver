#pragma once
#include "toolregistry.h"
namespace Mcp {
class SessionManager; class JobManager; class EnginePool;
class RunStore; struct JobRecord;
QString replayVerdict(const QByteArray &output,const QString &expected);
QString isolateReplayOutputs(const QString &commands,QJsonObject *paths);
bool verifyReplayArtifacts(RunStore &,const QString &run,const QJsonObject &hashes,QString *why,bool warmStart=false);
ToolResult replayReply(const JobRecord &); // the answer of replay_cli after its first wait
class ReplayLog {
public:
    ReplayLog(RunStore &,QString work);
    bool append(const QByteArray &,bool stderrStream=false);
    bool finish();
    QByteArray energyTail() const { return tail; }
    QString error() const { return diagnostic; }
private:
    bool flush(QByteArray &,const QString &name);
    RunStore &store; QString work,diagnostic; QByteArray output,errors,tail;
};
void registerReplayTools(ToolRegistry &,SessionManager &,EnginePool &,JobManager &,const QString &cli);
}
