#pragma once
// Guided tutorials: where an annotation tag goes (tutorial-system-plan.md,
// "Text attached to highlighted targets"). Pure geometry so it can be tested.
//
// A tag sits outside its target, never over any highlighted target, inside
// the window and clear of every tag already placed. It tries the authored
// side first (or right, below, left, above for "auto"). When no side fits,
// the tag collapses to its numbered marker; the dock lists its full text.
#include <QList>
#include <QRect>
#include <QSize>
#include <QString>

namespace Tutorial {

struct TagRequest {
    QRect target;        // window coordinates
    QSize size;          // the tag's full size
    QString placement;   // "auto", "right", "left", "above", "below"
    QList<QRect> around; // rectangles in `avoid` that surround the target: the tag may lie inside them when no side is clear
};

struct TagPlacement {
    bool collapsed = true;   // marker only
    QRect rect;              // the tag, when not collapsed
    QPoint anchor;           // where the leader line meets the target
    QPoint marker;           // the numbered marker's centre (target corner)
};

// `prefer` lists rectangles a tag should not cover when it can help, such as
// buttons and fields: a side clear of them is chosen first, and only when no
// side is clear of them does a tag cover one.
QList<TagPlacement> placeTags(const QRect &bounds, const QList<QRect> &avoid,
                              const QList<TagRequest> &requests, int gap = 10,
                              const QList<QRect> &prefer = {});

} // namespace Tutorial
