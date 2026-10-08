// gui/fluid/spline.cpp
#include "spline.h"
#include <algorithm>
#include <cmath>

namespace Fluid {
namespace {
// 8-point Gauss-Legendre on [0, 1]: exact for the degree-5 area integrand.
const double nodes[] = {0.019855071751231856, 0.10166676129318664, 0.2372337950418355, 0.4082826787521751,
                        0.5917173212478249, 0.7627662049581645, 0.8983332387068134, 0.9801449282487681};
const double weights[] = {0.05061426814518813, 0.11119051722668724, 0.15685332293894363, 0.18134189168918100,
                          0.18134189168918100, 0.15685332293894363, 0.11119051722668724, 0.05061426814518813};

double cross(QPointF a, QPointF b)
{
    return a.x() * b.y() - a.y() * b.x();
}

QPointF positionOf(const Sketch &s, int id)
{
    for (const auto &p : s.points)
        if (p.id == id)
            return QPointF(p.x, p.y);
    return QPointF(NAN, NAN);
}
}

QVector<QPointF> splineTangents(const QVector<QPointF> &fit, const QVector<std::optional<QPointF>> &handles, bool closed)
{
    const int count = int(fit.size());
    QVector<QPointF> tangents(count);
    if (count < 2)
        return tangents;
    auto handleTangent = [&](int i) -> std::optional<QPointF> {
        if (i >= handles.size() || !handles[i])
            return std::nullopt;
        return (*handles[i] - fit[i]) * 3;
    };
    if (closed) {
        const int n = count - 1;
        for (int i = 0; i < n; ++i) {
            tangents[i] = (fit[(i + 1) % n] - fit[(i + n - 1) % n]) / 2;
        }
        tangents[n] = tangents[0];
        for (int i = 0; i < count; ++i) {
            const auto handle = handleTangent(i);
            if (handle)
                tangents[i] = *handle;
        }
        return tangents;
    }
    if (count == 2) {
        tangents[0] = handleTangent(0).value_or(fit[1] - fit[0]);
        tangents[1] = handleTangent(1).value_or(fit[1] - fit[0]);
        return tangents;
    }
    for (int i = 1; i < count - 1; ++i)
        tangents[i] = handleTangent(i).value_or((fit[i + 1] - fit[i - 1]) / 2);
    tangents[0] = handleTangent(0).value_or((fit[1] - fit[0]) * 2 - tangents[1]);
    tangents[count - 1] = handleTangent(count - 1).value_or((fit[count - 1] - fit[count - 2]) * 2 - tangents[count - 2]);
    return tangents;
}

QVector<CubicSegment> splineSegments(const QVector<QPointF> &fit, const QVector<std::optional<QPointF>> &handles, bool closed)
{
    QVector<CubicSegment> segments;
    const QVector<QPointF> tangents = splineTangents(fit, handles, closed);
    for (int i = 0; i + 1 < fit.size(); ++i) {
        CubicSegment piece;
        piece.p0 = fit[i];
        piece.p1 = fit[i + 1];
        piece.c0 = fit[i] + tangents[i] / 3;
        piece.c1 = fit[i + 1] - tangents[i + 1] / 3;
        segments << piece;
    }
    return segments;
}

QVector<CubicSegment> splineSegments(const Sketch &s, const SketchEntity &e)
{
    QVector<QPointF> fit;
    QVector<std::optional<QPointF>> handles;
    for (int i = 0; i < e.fit.size(); ++i) {
        fit << positionOf(s, e.fit[i]);
        const int handle = e.handles.value(i, -1);
        if (handle >= 0)
            handles << positionOf(s, handle);
        else
            handles << std::nullopt;
    }
    return splineSegments(fit, handles, e.kind == EntityKind::Spline && e.a == e.b);
}

QPointF cubicPoint(const CubicSegment &c, double t)
{
    const double u = 1 - t;
    return c.p0 * (u * u * u) + c.c0 * (3 * u * u * t) + c.c1 * (3 * u * t * t) + c.p1 * (t * t * t);
}

QPointF cubicDerivative(const CubicSegment &c, double t)
{
    const double u = 1 - t;
    return (c.c0 - c.p0) * (3 * u * u) + (c.c1 - c.c0) * (6 * u * t) + (c.p1 - c.c1) * (3 * t * t);
}

QPointF cubicSecond(const CubicSegment &c, double t)
{
    const double u = 1 - t;
    return (c.c1 - c.c0 * 2 + c.p0) * (6 * u) + (c.p1 - c.c1 * 2 + c.c0) * (6 * t);
}

static int pieceOf(int count, double u, double *t)
{
    const double scaled = std::clamp(u, 0.0, 1.0) * count;
    const int piece = std::min(count - 1, int(std::floor(scaled)));
    *t = scaled - piece;
    return piece;
}

QPointF splinePoint(const QVector<CubicSegment> &segments, double u)
{
    if (segments.isEmpty())
        return QPointF(NAN, NAN);
    double t = 0;
    const int piece = pieceOf(int(segments.size()), u, &t);
    return cubicPoint(segments[piece], t);
}

QPointF splineDerivative(const QVector<CubicSegment> &segments, double u)
{
    if (segments.isEmpty())
        return QPointF(NAN, NAN);
    double t = 0;
    const int piece = pieceOf(int(segments.size()), u, &t);
    return cubicDerivative(segments[piece], t) * double(segments.size());
}

double cubicAreaTerm(const CubicSegment &c)
{
    double sum = 0;
    for (int i = 0; i < 8; ++i)
        sum += weights[i] * cross(cubicPoint(c, nodes[i]), cubicDerivative(c, nodes[i]));
    return sum / 2;
}

double cubicLength(const CubicSegment &c)
{
    double sum = 0;
    for (int i = 0; i < 8; ++i) {
        const QPointF d = cubicDerivative(c, nodes[i]);
        sum += weights[i] * std::hypot(d.x(), d.y());
    }
    return sum;
}

CubicSegment reversedSegment(const CubicSegment &c)
{
    return {c.p1, c.c1, c.c0, c.p0};
}
}
