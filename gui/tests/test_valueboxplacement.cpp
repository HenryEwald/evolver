#include "unit.h"
#include "fluid/valueboxplacement.h"

using namespace Fluid;

UNIT_SUITE(valueBoxPlacement)
{
    const QRect available(100, 50, 800, 600);
    const QSize box(112, 26);
    // Circle bounds centred in the area, 100 px across.
    const QRectF bounds(450, 300, 100, 100);
    const QPoint anchor(500, 300);

    const QPoint preferred = placeDiameterBox(anchor, box, available, true, bounds);
    u.check(preferred == QPoint(568, 256), "preferred position is right of and above the circle");
    u.check(preferred.x() >= int(bounds.right()) + valueBoxGap, "preferred box clears the circle on the right");
    u.check(preferred.y() + box.height() <= int(bounds.top()) - valueBoxGap + 1, "preferred box clears the circle above");

    const QPoint noBounds = placeDiameterBox(anchor, box, available, false, QRectF());
    u.check(noBounds == QPoint(500, 300 - 26 - valueBoxGap), "without bounds the box sits above the anchor");

    const QPoint clamped = placeDiameterBox(QPoint(5000, 5000), box, available, false, QRectF());
    u.check(clamped == QPoint(available.right() + 1 - box.width(), available.bottom() + 1 - box.height()), "far anchor is clamped into the window");
    const QPoint clampedLow = placeDiameterBox(QPoint(-500, -500), box, available, false, QRectF());
    u.check(clampedLow == available.topLeft(), "negative anchor is clamped to the window corner");
    const QRect tiny(10, 10, 50, 10);
    const QPoint oversized = placeDiameterBox(QPoint(30, 30), box, tiny, false, QRectF());
    u.check(oversized == tiny.topLeft(), "box larger than the window pins to its top left");

    const QRectF rightEdge(780, 300, 100, 100);
    const QPoint left = placeDiameterBox(QPoint(830, 300), box, available, true, rightEdge);
    u.check(left.x() == 780 - box.width() - valueBoxGap, "fallback puts the box left of a circle at the right edge");
    u.check(left.x() + box.width() <= available.right() + 1, "left fallback stays inside the window");

    const QRectF topEdge(450, 60, 100, 100);
    const QPoint below = placeDiameterBox(QPoint(500, 60), box, available, true, topEdge);
    u.check(below.y() == 160 + valueBoxGap, "fallback puts the box below a circle at the top edge");

    u.check(tabTarget(true, 0, 2, 1) == 1, "Tab advances to the next box");
    u.check(tabTarget(true, 1, 2, 1) == 0, "Tab wraps from the last box");
    u.check(tabTarget(true, 0, 2, -1) == 1, "Shift-Tab wraps from the first box");
    u.check(tabTarget(false, 0, 2, 1) == -1, "Tab refuses to leave an invalid box");
    u.check(tabTarget(false, 1, 2, -1) == -1, "Shift-Tab refuses to leave an invalid box");
}
