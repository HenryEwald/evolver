#pragma once
#include "toolregistry.h"
namespace Mcp {
class SessionManager; class EnginePool; class JobManager;
void registerStudyTools(ToolRegistry &,SessionManager &,EnginePool &,JobManager &);
}
