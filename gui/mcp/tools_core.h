#pragma once
#include "toolregistry.h"
namespace Mcp {
class SessionManager;
QJsonObject commandCaptureSchema();
void registerCoreTools(ToolRegistry &,SessionManager &);
void runWorkspaceCommand(SessionManager &,const QString &id,const QString &command,ToolContext,ToolReply,double timeout=20,const QString &usageTool={});
}
