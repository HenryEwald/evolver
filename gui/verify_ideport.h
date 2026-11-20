#pragma once
// D-238 Task 34: steps shared by the ide-port-* routes. A port route keeps
// the old route's engine and CLI comparisons and replaces its Author or
// Program dock gestures with the same source opened in the Editor and run
// through the Editor's own Apply or Run script (both reach the session
// through Shell::dispatch with the origin "editor").
#include <QString>

class Shell;
namespace Ide { class EditorWorkspace; }

namespace IdePort {

// Shows the Editor workspace (the workspace selector's entry 1).
Ide::EditorWorkspace *enter(Shell &);
// Back to Explore / Evolve.
void leave(Shell &);
// The session engine is at a ready boundary and not busy.
bool idle(Shell &,int ms);
// Opens `path` in the Editor (or makes its tab current); the document index.
int open(Shell &,const QString &path,QString *why=nullptr);
// F5: applies the datafile `path` in the session and waits until the
// document is in sync.
bool apply(Shell &,const QString &path,int ms,QString *why=nullptr);
// Run script: the session reads the saved script `path` (`read "path"`);
// `printed` receives the transcript text the run added.
bool runScript(Shell &,const QString &path,int ms,QString *printed=nullptr,QString *why=nullptr);
// Run selection: `text` in an untitled script, sent to the session as typed.
bool runText(Shell &,const QString &text,int ms,QString *printed=nullptr,QString *why=nullptr);
// The saved bytes of Editor document `index` (its own encoding and newlines).
QByteArray bytes(Shell &,int index);
// Replaces the one occurrence of `from` in document `index` with `to`, as one
// Editor edit (one undo step). False when `from` is missing or not unique.
bool patch(Shell &,int index,const QString &from,const QString &to);
// Writes `original` (LF text) without the matches of `pattern` to `path`,
// opens that copy in the Editor, types every match back at its place as one
// edit and saves. Returns the saved text with LF newlines, or empty.
QString typeBack(Shell &,const QString &original,const QString &pattern,const QString &path,QString *why=nullptr);

}
