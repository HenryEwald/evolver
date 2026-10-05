#pragma once
#include "poly.h"
namespace Fluid {
struct Vec3 { double x = 0, y = 0, z = 0; };
struct PlaneFrame { Vec3 origin, eu, ev, n; };          // n = eu x ev = liquid outward normal (into the wall)
// A field w with curl w . n = density on the plane, as Evolver integrand text in x, y, z.
struct FieldText { QString c[3]; Poly p[3]; };          // text for Evolver, Poly in (x, y, z) for numerics
enum class Density { Wetting, Content, Gravity };       // 1, (x . n)/3, -((g . x)^2/2)(g . n)
FieldText planeField(Density, const PlaneFrame &, const Vec3 &gravityUnit);
// Numerical helpers used by tests and the generator's constants:
double lineIntegral(const FieldText &, const Vec3 &a, const Vec3 &b);            // 8-point Gauss-Legendre
double densityAt(Density, const Vec3 &x, const Vec3 &n, const Vec3 &g);
}
