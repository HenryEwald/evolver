#pragma once
#include "toolregistry.h"
namespace Mcp {
class SessionManager;
// SE-FIT C1: mesh_target_check, the resolution rule evaluated after relaxation.
// SE-FIT C2: mesh_cleanup, checkpointed trials on short edges and poor triangles.
// SE-FIT C3: mesh_loop, relax, measure, clean or refine, and relax again.
void registerMeshTools(ToolRegistry &,SessionManager &);
}
