#pragma once
#include "toolregistry.h"
namespace Mcp {
class SessionManager;
// D-259 Task 29: design_import, reference_faces and design_convert (toolset design).
void registerCadTools(ToolRegistry &, SessionManager &);
}
