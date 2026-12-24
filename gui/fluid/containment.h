#pragma once
#include "vecmath.h"
#include <QString>
#include <QVector>
namespace Fluid {
// PT-2: the inside of a closed wall of revolution as one NONNEGATIVE level
// set f = (r2(s) - rho^2)/R^2, with r2 = rho(s)^2 a polynomial per piece
// (exact for cylinders, cones, spheres and ellipsoids) and flat ends as
// planes. Positive inside, zero on the wall.
struct ContainPiece {
    double sFrom = 0, sTo = 0;
    QVector<double> r2;
    double polynomialOrigin = 0; // r2(s) = sum r2[k] (s-polynomialOrigin)^k
};
// SE-FIT D2: one plane of a closed convex planar cavity; normal points inward.
struct ContainPlane {
    Vec3 point, normal;
    QString feature;                 // the wall this plane belongs to
};
struct Containment {
    Vec3 c0, axis{0, 0, 1};          // model units; axis is a unit vector
    double R = 1;                    // normalising radius
    QVector<ContainPiece> pieces;    // contiguous, increasing s
    bool flatLow = false, flatHigh = false;
    // SE-FIT D2: with planes, the inside is where every plane's distance is
    // positive; pieces is empty and R only normalises. volume and moment are
    // the capacity and first moment, NaN when the walls do not close.
    QVector<ContainPlane> planes;
    double volume = 0;
    Vec3 moment;
};
Containment domedTank(Vec3 c0, Vec3 axis, double radius, double length, double lowAspect, double highAspect);
double containmentValue(const Containment &, Vec3 x);
QString containmentFormula(const Containment &);   // "<f> = 0"
QString planeFormula(const ContainPlane &);        // the inward distance, "<f> = 0"
}
