#pragma once
// Editor workspace Task 18 (D-238, plan 5.2 and section 6 item 2): the pure
// parts of navigation. The location stack behind Back and Forward, bookmark
// re-anchoring after an outside edit, the reference groups of card K and the
// file named by an `#include` or `read "file"` under the caret. Everything
// reads the integer labels and spellings of the text (IDE-2).
#include "ide/feindex.h"

#include <QString>
#include <QStringList>
#include <QVector>

namespace Ide {

struct Location { QString path; int line=0, column=0; };

// Back and Forward (plan 5.2): 50 entries; a jump of more than 10 lines, or
// to another file, pushes the place it left.
class LocationStack {
public:
    static constexpr int capacity=50;
    static bool isJump(const Location &from,const Location &to);
    // Records a move; returns true when `from` was pushed. `always` is for an
    // explicit navigation command (F12, references, Go to), which pushes even
    // a short move so Alt+Left returns (Task 22: face 2 to edge 10 is 10 lines).
    bool record(const Location &from,const Location &to,bool always=false);
    bool canBack() const { return !past.isEmpty(); }
    bool canForward() const { return !future.isEmpty(); }
    // The place to go; `current` goes on the other stack. Empty path: none.
    Location back(const Location &current);
    Location forward(const Location &current);
    int backCount() const { return int(past.size()); }
private:
    QVector<Location> past, future;
};

// A bookmark keeps its line text so it can find itself again after the file
// changed outside the Editor (Task 18: the same text within 20 lines).
struct Bookmark { int line=0; QString text; };
int reanchorBookmark(const Bookmark &,const QStringList &lines);   // the new line, or -1 if lost

// Card K: references of the symbol at a position, grouped by role. A vertex
// adds the faces whose loops pass through it, by way of their edges.
struct ReferenceItem { int line=0, column=0, endColumn=0; QString label, detail; };
struct ReferenceGroup { QString title; QVector<ReferenceItem> items; };
struct ReferenceResult { bool valid=false; QString subject; int definitionLine=-1; QVector<ReferenceGroup> groups; };
ReferenceResult referencesFor(const FeIndex &,int symbol);

// The quoted file name of an `#include "x"` or `read "x"` line, wherever the
// caret is on that line (`column` is kept for a later per-token rule); else empty.
QString includeAt(const QString &lineText,int column);

}
