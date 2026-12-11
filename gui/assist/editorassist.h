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
#include <QStringList>

class QMenu;
class QPlainTextEdit;
class QPoint;
class Shell;
namespace Ide { class FeEditor; }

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

// D-258 Task 19 (plan section 4.5): Explain selection, Find where used and
// Explain error post a chat message with their context; editor_propose
// shows an inline diff that changes text only on Accept.
enum { ProposalIndicator = 25 };

// Sets Ide::FeEditor::contextMenuHook to addEditorMenuItems for every editor.
void installEditorMenus();
// Explain selection (or Explain line N without a selection) and, over a
// symbol, Find where NAME is used, for a click at viewport point `at`.
void addEditorMenuItems(Shell &, Ide::FeEditor *, QMenu *, const QPoint &at);
// Explain error on a Console transcript line matching ERROR (\d+).
void addConsoleMenuItems(Shell &, QPlainTextEdit *transcript, QMenu *, const QPoint &at);

// An engine error read from Console text: "[FATAL |SYNTAX |DATAFILE ]ERROR n:
// message", the continuation lines after it, and the file and line from the
// "FILE Line N:" header before it or "file FILE at line N" after it.
struct EngineError
{
    int number = -1;
    QString kind, message, file;
    int line = -1;
};
EngineError parseEngineError(const QStringList &lines, int at);
// "src/file.c:line" of each kb_error(number, ...) call in `srcDir`, at most `limit`.
QStringList errorCallSites(const QString &srcDir, int number, int limit = 3);

// {proposal_id, path, name, from, to, visible}: shows replacing lines
// from..to of an open document with `replacement`, with Accept and Reject; a
// newer proposal for the same document withdraws the older one.
QJsonObject editorPropose(Shell &, const QString &path, int from, int to, const QString &replacement, const QString &reason);
// {proposal_id, choice (pending|accepted|rejected|withdrawn), path, from, to,
// check?{running, problems, errors}}: Accept is one undo step and runs Check.
QJsonObject editorProposal(Shell &, const QString &id);

}
