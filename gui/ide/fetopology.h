#pragma once
// Editor workspace (D-238, plan section 6 item 3): face loops, edge ends and
// body closure from the integer labels of the text alone. Edge e runs tail to
// head and -e head to tail (src/lexinit.c read_faces, read_bodies); nothing
// here evaluates an expression (IDE-2).
#include "ide/feindex.h"
#include "ide/textedit.h"

namespace Ide {

struct LoopResult { QVector<int> vertices; bool closed=false; int breakIndex=-1; QString why; };
LoopResult faceLoop(const FeIndex &, int faceRow);          // signed edges to a vertex chain
QVector<int> verticesOfEdge(const FeIndex &, int edgeRow);  // {tail, head}
bool bodyCloses(const FeIndex &, int bodyRow, QString *why); // each edge used once in each direction
QVector<TextEdit> flipSignFix(const QString &text, const FeIndex &, int faceRow, int refIndex);
QVector<TextEdit> reverseLoopFix(const QString &text, const FeIndex &, int faceRow);
// "2→3→7→6", the chain as the hints and card D write it.
QString chainText(const QVector<int> &vertices);

}
