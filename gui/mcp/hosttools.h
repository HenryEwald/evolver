#pragma once
#include <QString>
namespace Mcp {
class ToolRegistry; class ResourceRegistry; class SessionManager; class EnginePool; class JobManager;
void registerHostTools(ToolRegistry &,ResourceRegistry &,SessionManager &,EnginePool &,JobManager &,const QString &cli);
}
