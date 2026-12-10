#pragma once
// D-258 Task 18: what the agent reads and marks in the Editor (plan section
// 4.5): the buffer, the outline, agent marks and reveal. Everything goes
// through EditorWorkspace's public accessors and the FeEditor widgets; no
// byte of a document changes. Each function returns {error} on refusal.
//
// Agent marks use their own indicator (AgentIndicator) and markers
// AgentMarkFirst.. for the numbered margin tags 1 to 9; hovering a tag shows
// its label. Lines and columns are 1-based throughout.
#include <QJsonArray>
#include <QJsonObject>

class Shell;

namespace Assist {

enum { AgentIndicator = 24, AgentMarkFirst = 9, AgentMarkLimit = 9 };

// {path, name, untitled, unsaved, lines, from, to, text, truncated, next_from?,
// selection?, caret, documents[]}: lines from..to (0: the whole document),
// cut at a line end to at most `limit` characters.
QJsonObject editorGet(Shell &, const QString &path, int from, int to, int limit);
// {path, name, shape, nodes[{icon, name, detail, line, end_line, errors?,
// children?}], truncated}: the outline to `depth` levels, at most `limit` nodes.
QJsonObject editorOutline(Shell &, const QString &path, int depth, int limit);
// {path, marks[{number, from, to, label, visible}]}: replaces the document's
// agent marks with `marks` [{from, to, label}]; an empty array clears them.
QJsonObject editorMark(Shell &, const QString &path, const QJsonArray &marks);
// {path, line, column, visible}: opens the document when needed, shows the
// Editor and scrolls the line into view with a ring; the caret stays.
QJsonObject editorReveal(Shell &, const QString &path, int line, int column);
// Removes the agent marks of every open document.
void clearEditorMarks(Shell &);

}
