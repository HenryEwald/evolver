#pragma once
#include "toolregistry.h"
namespace Mcp {
// Lean tool context. tool_describe returns a tool's full schema, UI location
// and guides and, in the lean profile, adds it to the client's tools/list.
// tool_run calls any enabled tool by name; McpServer unwraps it before
// admission, so consent, approval and logging see the inner tool.
void registerCatalogTools(ToolRegistry &);
// The tool names by toolset, with the rule for loading them; the lean
// profile appends it to the server instructions.
QString leanCatalogInstructions(const ToolRegistry &);
// Guide resource names (evolver://guide/<name>) for a toolset.
QStringList toolsetGuides(const QString &toolset);
// UI location of a tool from the embedded tools.csv, or empty.
QString toolUiLocation(const QString &tool);
// The first sentence of a description.
QString firstSentence(const QString &text);
// Valid profile names: full lists every enabled tool, lean lists core only.
inline bool validProfile(const QString &p) { return p == QLatin1String("full") || p == QLatin1String("lean"); }
}
