// gui/fluid/spline.h
#pragma once
#include "sketch.h"
#include <QPointF>
#include <QVector>
#include <optional>

namespace Fluid {
// R4 (RD-9): a sketch spline is a piecewise cubic Hermite curve through its
// fit points, one piece per pair of neighbouring fit points, each piece
// parameterised on [0, 1]. A piece is held in Bezier form.
struct CubicSegment {
    QPointF p0;
    QPointF c0;
    QPointF c1;
    QPointF p1;
};

// Tangent at each fit point. Automatic tangents are Catmull-Rom,
// (P[i+1] - P[i-1]) / 2, with quadratic end conditions
// T[0] = 2 (P[1] - P[0]) - T[1] and T[n-1] = 2 (P[n-1] - P[n-2]) - T[n-2];
// two fit points give the chord. A closed spline (last fit point equal to
// the first) wraps. A handle H[i] sets T[i] = 3 (H[i] - P[i]), so the handle
// is the outgoing Bezier control point.
QVector<QPointF> splineTangents(const QVector<QPointF> &fit, const QVector<std::optional<QPointF>> &handles, bool closed);
QVector<CubicSegment> splineSegments(const QVector<QPointF> &fit, const QVector<std::optional<QPointF>> &handles, bool closed);
QVector<CubicSegment> splineSegments(const Sketch &, const SketchEntity &);

QPointF cubicPoint(const CubicSegment &, double t);
QPointF cubicDerivative(const CubicSegment &, double t);
QPointF cubicSecond(const CubicSegment &, double t);
// u in [0, 1] across the whole spline, uniform per piece.
QPointF splinePoint(const QVector<CubicSegment> &, double u);
QPointF splineDerivative(const QVector<CubicSegment> &, double u);
// Signed area contribution (x dy - y dx) / 2 of one piece, exact.
double cubicAreaTerm(const CubicSegment &);
double cubicLength(const CubicSegment &);
CubicSegment reversedSegment(const CubicSegment &);
}
