#pragma once
// Editor math view (D-242, Task 7): structured editing of one expression in
// its typeset form. Pure: every operation maps a tree and a caret to a new
// span text, re-parses it and finds the caret again. Text stays the only
// model (IDE-7); nothing is evaluated (D-003, IDE-2).
//
// An empty slot (after `^`, `/`, `+`, inside `sqrt(`) is a Name node with
// empty text and begin==end: it prints as nothing, so a tree that holds one
// is a draft that the field shows but never commits.
#include "ide/mathtree.h"

#include <QStringView>
#include <QVector>

namespace Ide {

// Child indices from the root, then the offset in a leaf's text, or 0/1
// before/after a compound node (the MathCaretStop convention).
struct MathCaret { QVector<int> path; int offset=0; };
// `tree` is the re-parsed draft of `text` (empty slots included), so a field
// can keep showing a draft that does not commit yet.
struct MathEditResult { QString text; MathCaret caret; bool ok=false; MathTree tree; };

MathEditResult mathInsert(const MathTree &, const MathCaret &, QStringView typed);   // digits, names, operators, ( ) / ^
MathEditResult mathBackspace(const MathTree &, const MathCaret &);
MathCaret mathMove(const MathTree &, const MathCaret &, int dx, int dy);
MathCaret caretFromColumn(const MathTree &, int column);
int columnFromCaret(const MathTree &, const MathCaret &);

// What a typed key does in the field: an edit, nothing (a space or a key the
// structure rejects inside the expression), or the editor's (at the span's
// begin, or at its end when there is no empty slot: the key types raw). A
// caret in a draft's empty slot is never an edge, so a draft never gives way
// at its end and is never written.
enum class MathKey { Edit, Ignore, Editor };
MathKey mathKeyAction(const MathTree &, const MathCaret &, QStringView typed);

// A tree of `text` with empty slots at the given columns; root -1 when it
// does not parse. With no holes it is MathTree::parse(text).
MathTree mathDraft(QStringView text, const QVector<int> &holes);
QVector<int> mathHoles(const MathTree &);          // columns of the empty slots
bool isMathHole(const MathTree &, int node);
QVector<int> mathPath(const MathTree &, int node);
int mathNodeAt(const MathTree &, const QVector<int> &path);   // -1 when the path is not in the tree

}
