#pragma once
// D-259 (CAD import, plan 4.3): least-squares primitive fits for recognised
// faces. Each fit starts from a closed-form estimate (principal directions of
// the points or of the normals) and is refined by Gauss-Newton with a
// numeric Jacobian and step halving, at most 50 iterations. Results follow
// Fluid::Surface exactly: plane point + normal; sphere centre + radius;
// cylinder point on the axis + axis + radius; cone rho = k (s - s0) with
// s measured from point along axis and k > 0; torus centre + axis, major
// radius in radius and minor radius in minor. Residuals are signed point to
// surface distances in the points' own units.
#include "../fluid/geometry.h"
#include <QVector>
namespace Cad {
struct FitResult { Fluid::Surface surface; double rms = 0, maxError = 0; bool ok = false; };
FitResult fitPlane(const QVector<Fluid::Vec3> &p);
FitResult fitSphere(const QVector<Fluid::Vec3> &p);
FitResult fitCylinder(const QVector<Fluid::Vec3> &p, const QVector<Fluid::Vec3> &n);
FitResult fitCone(const QVector<Fluid::Vec3> &p, const QVector<Fluid::Vec3> &n);
FitResult fitTorus(const QVector<Fluid::Vec3> &p, const QVector<Fluid::Vec3> &n);
// The simplest surface (plane, sphere, cylinder, cone, torus, in that order)
// whose RMS residual is under tolerance. When none is, the result is a
// Freeform surface with ok false and the smallest RMS any fit reached.
FitResult fitBest(const QVector<Fluid::Vec3> &p, const QVector<Fluid::Vec3> &n, double tolerance);
}
