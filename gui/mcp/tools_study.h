#pragma once
#include "toolregistry.h"
namespace Mcp {
class SessionManager; class EnginePool;
void registerStudyTools(ToolRegistry &,SessionManager &,EnginePool &);
}
