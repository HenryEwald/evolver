#pragma once
// D-297 Task 51: Learn for agents, the tools. learn_search finds tutorials,
// controls and manual sections by the same search as the Learn window. It is in
// the core toolset, because it also works without the desktop app.
#include <QString>

namespace Mcp {
class AssistHost;
class ToolRegistry;

constexpr int LearnSearchMatches = 8, LearnSearchBytes = 4096;

// `assist` is null without a desktop window; it must outlive the registry.
// `docRoot` holds the manual, read at the first search that needs it.
void registerLearnTools(ToolRegistry &, AssistHost *assist, const QString &docRoot);
}
