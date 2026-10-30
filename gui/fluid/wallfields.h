#pragma once
#include "poly.h"
#include <functional>
namespace Fluid {
struct Vec3 { double x = 0, y = 0, z = 0; };
struct PlaneFrame { Vec3 origin, eu, ev, n; };          // n = eu x ev = liquid outward normal (into the wall)
// A field w with curl w . n = density on the plane, as Evolver integrand text in x, y, z.
struct FieldText { QString c[3]; Poly p[3]; std::function<Vec3(const Vec3 &)> evaluate; };          // text for Evolver, Poly in (x, y, z) for numerics
enum class Density { Wetting, Content, Gravity, GravityGradient, Pin };
struct GradientField { Vec3 axis{1,0,0}, normal{0,0,1}, centre; double coefficient=0.5, tidal=0; };
enum class SurfaceType { Plane, Cylinder, Sphere, Cone, Torus, Freeform, Revolved, Prism };   // profile-backed revolution (R6) or tube (CC-2)
struct RevolutionFrame { Vec3 c0, a, e1, e2; SurfaceType type; double R = 0, k = 0, s0 = 0; bool liquidOutside = true; bool capPoleGauge = false; };
FieldText revolutionField(Density, const RevolutionFrame &, const Vec3 &gravityUnit, bool runtimeGravity = false,const QString &offset={},Vec3 direction={}, const GradientField & = {});
RevolutionFrame chooseSphereAxis(const RevolutionFrame &, const Vec3 &wettedMeanNormal);
FieldText planeField(Density, const PlaneFrame &, const Vec3 &gravityUnit, const GradientField & = {}, bool runtimeGradient = false, const QString &offset = {}, Vec3 direction = {});
// Numerical helpers used by tests and the generator's constants:
double lineIntegral(const FieldText &, const Vec3 &a, const Vec3 &b);            // 8-point Gauss-Legendre
double densityAt(Density, const Vec3 &x, const Vec3 &n, const Vec3 &g, const GradientField & = {});
}
