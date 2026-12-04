#pragma once
// Guided tutorials, overlay coach (overlay-coach-plan.md section 1,
// "Placement and motion"; D-251): where the coach card goes beside the
// step's target, when it may stay where it is, when a moving target has
// settled, and where an edge marker points at a target out of view. Pure
// geometry, no widgets, so it is tested in the unit target. The reference
// behaviour is place() in planning/gui/tutorial-preview/overlay-coach-mockup.html.
#include <QRect>
#include <QSize>
#include <QString>
#include <QtGlobal>

namespace Tutorial {

struct CardRequest {
    QRect bounds;            // window rect minus a 12 px margin
    QRect target;            // null: centre the card
    QSize card;              // the card's size hint
    QString placement;       // "auto" (right, below, left, above), a side, or "inside-tr"
    int gap = 18;            // card to target
    int pad = 6;             // ring outset around the target
};

struct CardPlacement {
    QRect rect;
    QString side;            // "right", "below", "left", "above", "inside-tr", "centre" or "corner"
    bool overlaps = false;   // no side fitted: the card sits in the lower right corner
};

// The first candidate that fits inside `bounds` and does not intersect the
// target grown by `pad` wins. Side candidates are centred on the target and
// clamped into the bounds along their side. When none fits, the card goes to
// the lower right corner and `overlaps` is set.
CardPlacement placeCard(const CardRequest &);

// Keeps the previous placement while the target moved < `hysteresis` px and
// the card height changed < `hysteresis` px.
bool keepPlacement(const QRect &prevTarget, const QSize &prevCard,
                   const QRect &target, const QSize &card, int hysteresis = 4);

// Feed one rectangle per frame after a workspace switch, a panel reveal or a
// scroll. It reports settled once the same rectangle was seen on two
// consecutive frames, or 300 ms after reset, whichever comes first.
class SettleTracker
{
public:
    static constexpr qint64 LimitMs = 300;
    void reset(qint64 nowMs);
    bool feed(const QRect &r, qint64 nowMs);
    bool settled() const { return settled_; }
    QRect last() const { return last_; }

private:
    qint64 start_ = 0;
    QRect last_;
    bool seen_ = false, settled_ = false;
};

// Where a ring marker goes when the target is outside `bounds`: the nearest
// point on the bounds edge, with the side it points to ("left", "right",
// "above", "below"). A target inside the bounds gives its centre and an
// empty side.
QPoint edgeMarker(const QRect &bounds, const QRect &target, QString *side);

} // namespace Tutorial
