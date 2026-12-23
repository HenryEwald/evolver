#pragma once
#include "vecmath.h"
#include <QPointF>
#include <QString>
#include <QStringList>
#include <QVector>
namespace Fluid {
// PT-4: a planar region thickened by halfThickness with rounded free edges.
// Bodies stay outside through the NONNEGATIVE plateFormula.
struct PlateObstacle {
    Vec3 origin, eu{1, 0, 0}, ev{0, 1, 0}, n{0, 0, 1}; // orthonormal, n = eu x ev
    // A nonoverlapping CCW convex partition, as returned by convexPieces.
    // Shared partition edges are interior; arbitrary overlapping pieces are unsupported.
    QVector<QVector<QPointF>> pieces;
    double halfThickness = 0.02;
    // SE-FIT D1: with ringOuter > 0 the plate is the exact annulus about origin
    // between these radii, and pieces is its polygon for area and mesh tests.
    double ringOpening = 0, ringOuter = 0;
};
PlateObstacle ringPlate(double opening, double outer);   // about the origin in the xy plane
// Exposed CCW segments in local (eu,ev) coordinates, with partition seams
// split and cancelled. Projection/refinement helpers share this boundary.
struct PlateBoundaryEdge { QPointF a, b; };
QVector<PlateBoundaryEdge> plateBoundary(const PlateObstacle &);
double plateDistance(const PlateObstacle &, Vec3 x); // to the mid-surface; zero on it
QString plateDistanceText(const PlateObstacle &, const QStringList &names = {"x", "y", "z"});
QString plateFormula(const PlateObstacle &); // distance - halfThickness = 0
PlateObstacle rotatedCopy(const PlateObstacle &, Vec3 axisPoint, Vec3 axisDirection, double radians);
// Signed distance to the exterior boundary at a strict plane crossing:
// positive inside, negative outside, -inf when the segment does not cross.
double crossingDepth(const PlateObstacle &, Vec3 a, Vec3 b);
QString crossingDepthText(const PlateObstacle &); // x1..z2; -1e30 when no crossing
}
