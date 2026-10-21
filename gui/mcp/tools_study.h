#pragma once
#include "toolregistry.h"
namespace Mcp {
class SessionManager; class EnginePool; class JobManager; class Workspace;
void awaitStudyReady(SessionManager &,Workspace *,ToolContext,std::function<void(QString)>);
class RunStore; struct RunRecord;
ToolResult recordStudyRun(SessionManager &,RunStore &,RunRecord,const QString &key,const QString &transcript,const QJsonObject &state,ToolResult,double elapsed);
void registerStudyTools(ToolRegistry &,SessionManager &,EnginePool &,JobManager &);
}
