#pragma once
#include "toolregistry.h"
namespace Mcp {
class SessionManager; class JobManager; class EnginePool;
QString replayVerdict(const QByteArray &output,const QString &expected);
void registerReplayTools(ToolRegistry &,SessionManager &,EnginePool &,JobManager &,const QString &cli);
}
