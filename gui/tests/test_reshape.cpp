// D-316: where the parts of a page are while it turns into another.
#include "unit.h"
#include "reshape.h"

UNIT_SUITE(reshapeBetween)
{
    using namespace Reshape;
    const Part narrow{"right", Edge::Right, {900, 0, 100, 600}, {}}, wide{"right", Edge::Right, {700, 0, 300, 600}, {}};
    u.check(between(&narrow, &wide, 0) == narrow.area && between(&narrow, &wide, 1) == wide.area, "a shared part starts and ends in its places");
    u.check(between(&narrow, &wide, .5) == QRectF(800, 0, 200, 600), "and changes size evenly between them");
    u.check(between(&wide, nullptr, 0) == wide.area && between(&wide, nullptr, 1) == QRectF(1000, 0, 0, 600), "a right panel closes at the right edge");
    const Part left{"left", Edge::Left, {0, 0, 200, 600}, {}};
    u.check(between(nullptr, &left, 0) == QRectF(0, 0, 0, 600) && between(nullptr, &left, 1) == left.area, "a left panel opens from the left edge");
    const Part top{"top", Edge::Top, {0, 0, 1000, 80}, {}}, bottom{"bottom", Edge::Bottom, {0, 500, 1000, 100}, {}};
    u.check(between(nullptr, &top, 0) == QRectF(0, 0, 1000, 0) && between(nullptr, &bottom, 0) == QRectF(0, 600, 1000, 0), "a ribbon comes from above and a bottom panel from below");
    const Part card{"card", Edge::Float, {40, 40, 200, 100}, {}};
    u.check(between(nullptr, &card, 0) == card.area && between(&card, nullptr, 1) == card.area, "a floating card keeps its place");
}
