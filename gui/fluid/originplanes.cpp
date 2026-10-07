// gui/fluid/originplanes.cpp
#include "originplanes.h"
#include <QVector4D>
#include <cmath>
namespace Fluid {
OriginPlane hitOriginPlane(const Vec3 &origin, const Vec3 &direction, double halfSize, double *t)
{
    const double start[3] = {origin.x, origin.y, origin.z};
    const double step[3] = {direction.x, direction.y, direction.z};
    // XY is z = 0, XZ is y = 0, YZ is x = 0.
    const int normalAxis[3] = {2, 1, 0};
    OriginPlane best = OriginPlane::None;
    double nearest = INFINITY;
    for (int plane = 0; plane < 3; ++plane) {
        const int k = normalAxis[plane];
        if (step[k] == 0)
            continue;
        const double along = -start[k] / step[k];
        if (!(along > 0) || along >= nearest)
            continue;
        bool inside = true;
        for (int axis = 0; axis < 3; ++axis) {
            if (axis == k)
                continue;
            const double coordinate = start[axis] + step[axis] * along;
            if (std::fabs(coordinate) > halfSize)
                inside = false;
        }
        if (!inside)
            continue;
        nearest = along;
        best = OriginPlane(plane);
    }
    if (t && best != OriginPlane::None)
        *t = nearest;
    return best;
}

OriginPlane originPlaneAt(const QMatrix4x4 &clip, const QSize &pixels, const QPointF &pixel, double halfSize, Vec3 *point)
{
    if (pixels.width() <= 0 || pixels.height() <= 0)
        return OriginPlane::None;
    bool ok = false;
    const auto inverse = clip.inverted(&ok);
    if (!ok)
        return OriginPlane::None;
    const float x = float(2 * pixel.x() / pixels.width() - 1);
    const float y = float(1 - 2 * pixel.y() / pixels.height());
    auto a = inverse * QVector4D(x, y, -1, 1);
    auto b = inverse * QVector4D(x, y, 1, 1);
    if (!a.w() || !b.w())
        return OriginPlane::None;
    a /= a.w();
    b /= b.w();
    const Vec3 origin{a.x(), a.y(), a.z()};
    const Vec3 direction{b.x() - a.x(), b.y() - a.y(), b.z() - a.z()};
    double t = 0;
    const OriginPlane plane = hitOriginPlane(origin, direction, halfSize, &t);
    if (point && plane != OriginPlane::None)
        *point = Vec3{origin.x + direction.x * t, origin.y + direction.y * t, origin.z + direction.z * t};
    return plane;
}
}
