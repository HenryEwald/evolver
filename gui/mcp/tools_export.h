#pragma once
#include "toolregistry.h"
namespace Mcp {
class SessionManager; class EnginePool; class JobManager;
ToolResult writeExportTable(SessionManager &,const QString &name,const QString &table,const QJsonObject &data,QJsonObject provenance,bool overwrite);
void registerExportTools(ToolRegistry &,SessionManager &,EnginePool &,JobManager &);
}
