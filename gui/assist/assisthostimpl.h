#pragma once
// D-258 Task 12: the GUI's Mcp::AssistHost, over the control help catalog,
// Shell::agentOverlay and the local manual (doc/*.htm).
#include <memory>

class Shell;
namespace Mcp { class AssistHost; }

namespace Assist {
std::unique_ptr<Mcp::AssistHost> makeAssistHost(Shell &);
}
