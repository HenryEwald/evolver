#pragma once
#include "toolregistry.h"
#include "../fluid/meshcleanup.h"
namespace Mcp {
class SessionManager;
// SE-FIT C2. One cleanup case on a session's live model. Each trial starts from
// a saved checkpoint in a folder this case created; a rejected, failed or
// cancelled trial reloads that checkpoint and compares it with the listing taken
// when it was saved. A restore that cannot be verified halts the case. Checkpoint
// files are never deleted.
void runMeshCleanup(SessionManager &, const QString &session, const Fluid::CleanupRule &, int maxTrials, double timeoutSeconds, ToolContext, ToolReply);
}
