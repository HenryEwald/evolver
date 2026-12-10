#pragma once
#include <QString>
namespace Mcp {
class AssistHost; class ToolRegistry; class ResourceRegistry; class PromptRegistry; class SessionManager; class EnginePool; class JobManager;
void registerPrompts(PromptRegistry &);
void registerHostTools(ToolRegistry &,ResourceRegistry &,SessionManager &,EnginePool &,JobManager &,const QString &cli,const QString &docRoot={},AssistHost *assist=nullptr);
}
