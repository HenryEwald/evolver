#pragma once
#include "toolregistry.h"
namespace Mcp {
class SessionManager;
// SE-FIT C4: point_classify, and saddle_escape_start, its separate opt-in.
void registerClassifyTools(ToolRegistry &, SessionManager &);
}
