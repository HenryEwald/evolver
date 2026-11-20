#pragma once
#include "toolregistry.h"
namespace Mcp {
class SessionManager;
// Only a host-owned user-consent callback may authorize a new writable root.
void registerResearchTools(ToolRegistry &,ResourceRegistry &,SessionManager &,std::function<bool(const QString &)> approveRoot={});
}
