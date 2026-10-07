#pragma once
#include <QPoint>
#include <QRect>
#include <QRectF>
#include <QSize>
#include <QtGlobal>
#include <cmath>

// Pure placement rules for the sketch value boxes. No widgets: callers pass
// rectangles in one common coordinate space.
namespace Fluid {

constexpr int valueBoxGap = 18;

// Diameter box: preferred position is above the anchor; when the circle
// bounds are known, right of and above the circle, falling back to the left
// side, then below, when the preferred spot leaves the available area. The
// result is always clamped into the available area.
inline QPoint placeDiameterBox(QPoint anchor, QSize box, QRect available, bool hasBounds, QRectF bounds)
{
    QPoint position = anchor - QPoint(0, box.height() + valueBoxGap);
    if (hasBounds) {
        position.setX(qMax(position.x(), int(std::ceil(bounds.right())) + valueBoxGap));
        position.setY(qMin(position.y(), int(std::floor(bounds.top())) - box.height() - valueBoxGap));
        const bool leftFits = bounds.left() - box.width() - valueBoxGap >= available.left();
        if (position.x() + box.width() > available.right() + 1 && leftFits)
            position.setX(int(std::floor(bounds.left())) - box.width() - valueBoxGap);
        const bool belowFits = bounds.bottom() + valueBoxGap + box.height() <= available.bottom() + 1;
        if (position.y() < available.top() && belowFits)
            position.setY(int(std::ceil(bounds.bottom())) + valueBoxGap);
    }
    const int maxX = qMax(available.left(), available.right() + 1 - box.width());
    const int maxY = qMax(available.top(), available.bottom() + 1 - box.height());
    position.setX(qBound(available.left(), position.x(), maxX));
    position.setY(qBound(available.top(), position.y(), maxY));
    return position;
}

// Tab moves focus to the neighbouring box only when the current box parsed;
// -1 means stay on the invalid box.
inline int tabTarget(bool accepted, int current, int count, int step)
{
    if (!accepted || count <= 0)
        return -1;
    return (current + step + count) % count;
}

}
