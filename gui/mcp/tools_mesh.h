#pragma once
#include "toolregistry.h"
namespace Mcp {
class SessionManager;
// SE-FIT C1: mesh_target_check, the resolution rule evaluated after relaxation.
void registerMeshTools(ToolRegistry &,SessionManager &);
}
