#pragma once
// Editor math view (D-242, Task 4): boxes, caret stops and painting of one
// MathTree, following the plan's "Display rules" table
// (planning/ide/2026-11-25-math-view-plan.md). Layout reads structure only;
// no number is computed or simplified (D-003, IDE-2). QtGui only.
#include "ide/mathtree.h"

#include <QColor>
#include <QFont>
#include <QPainterPath>
#include <QPointF>
#include <QRectF>
#include <QVector>

class QPainter;

namespace Ide {

// Rects and points are relative to the baseline origin (y grows downward).
struct MathBox {
    enum class Part { Node, Open, Close, Operator };
    QRectF rect; int node=-1; qreal baseline=0;
    Part part=Part::Node;        // Open/Close: a bracket of the node; Operator: its sign, rule or name
};
struct MathCaretStop { QPointF top; qreal height=0; int node=-1; int offset=0; };  // offset into the node's text, or 0/1 before/after

// One painted item: a text run, a stroked path or a filled rule.
struct MathInk {
    enum class Kind { Text, Path, Rule };
    Kind kind=Kind::Text;
    QPointF at;                  // text baseline start
    QString text;
    QFont font;
    QPainterPath path;
    QRectF rect;
    qreal pen=1;
    bool faint=false;
};

struct MathLayout {
    QVector<MathBox> boxes; QVector<MathCaretStop> stops;
    QVector<MathInk> inks;
    qreal width=0, ascent=0, descent=0;
    static MathLayout build(const MathTree &, const QFont &base);
    void paint(QPainter &, QPointF baselineOrigin, const QColor &ink, const QColor &faint) const;
    int stopAt(QPointF point) const;                // nearest caret stop, for clicks
    int sourceColumnAt(QPointF point, const MathTree &) const;  // for preview-mode clicks
};

}
