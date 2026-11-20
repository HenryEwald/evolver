#pragma once
#include "toolregistry.h"
namespace Mcp {
class SessionManager; class EnginePool; class JobManager;
// CC-16: design checks and the pinned stability probe for channel shapes.
void registerChannelTools(ToolRegistry &, SessionManager &);
// CC-16: the existence and regime-map job tools.
void registerChannelJobTools(ToolRegistry &, SessionManager &, EnginePool &, JobManager &);
}
