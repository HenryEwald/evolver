#pragma once
#include "toolregistry.h"
#include "../fluid/meshloop.h"
namespace Mcp {
class SessionManager;
struct MeshLoopRequest { Fluid::MeshTarget target; Fluid::CleanupRule rule; Fluid::LoopLimits limits; double tolerance = 1e-7, timeout = 600; };
// SE-FIT C3. Runs the coupled loop on a session's live model and leaves the last
// mesh there. The mesh it started from is saved first in <project>/runs/mesh-loop-<id>/.
void runMeshLoop(SessionManager &, const QString &session, const MeshLoopRequest &, ToolContext, ToolReply);
}
