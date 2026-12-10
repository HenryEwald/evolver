#pragma once
#include "toolregistry.h"
namespace Mcp {
class AssistHost;
// D-258 Task 12: ui_snapshot, ui_describe, ui_highlight, ui_callout, ui_clear
// and manual_lookup (toolset assist). With no host (the headless server) each
// tool returns "requires an attached GUI session".
void registerAssistTools(ToolRegistry &, AssistHost *);
}
