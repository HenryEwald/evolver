#pragma once
#include "toolregistry.h"
namespace Mcp {
class SessionManager; class JobManager; class EnginePool;
class RunStore;
QString replayVerdict(const QByteArray &output,const QString &expected);
QString isolateReplayOutputs(const QString &commands,QJsonObject *paths);
bool verifyReplayArtifacts(RunStore &,const QString &run,const QJsonObject &hashes,QString *why,bool warmStart=false);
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
