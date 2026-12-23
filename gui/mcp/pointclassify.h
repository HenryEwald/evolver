#pragma once
#include "toolregistry.h"
#include "../criticalpoint.h"
namespace Mcp {
class SessionManager;
// Opens a saved state in its own session: the new session ID, or why not.
using OpenState = std::function<void(const QString &path, ToolContext, std::function<void(const QString &session, const QString &why)>)>;
struct ClassifyRequest { double tolerance = 1e-7; Critical::ClassifyOptions options; double timeout = 600; };
// SE-FIT C4. Saves the session's state in <project>/runs/classify-<id>/ and runs
// the Stability page's Classify command on that copy, in a private engine. The
// session itself runs one command, the dump. classification.json keeps the
// inertia and modes apart from the energy; a geometric crossing is not evaluated.
void runPointClassify(SessionManager &, const QString &session, const ClassifyRequest &, ToolContext, ToolReply, OpenState = {});

struct EscapeRequest { QString classification; int mode = 1, sign = 1; double amplitude = 0.05, tolerance = 1e-7; int steps = 500; double timeout = 600; };
// Only on request: follows one negative mode of a recorded saddle downhill in a
// new session, from the state saved with the classification. Neither that state,
// its record nor the session it came from is touched.
void runSaddleEscape(SessionManager &, const EscapeRequest &, ToolContext, ToolReply, OpenState = {});
}
