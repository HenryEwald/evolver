#pragma once
#include "fluiddesign.h"
#include "wallfields.h"
namespace Fluid {
// SE-FIT D3: steady rotation of the whole model about a fixed axis, seen in
// the rotating frame. The energy density is -(1/2)*rho*omega^2*r^2, with r the
// distance from the axis. Orbital tides are a separate field.
constexpr bool SpinQualified = false;      // a reviewer sets this after accepting the evidence
struct SpinField {
    bool active = false;                   // enabled with a nonzero speed
    Vec3 axis{0, 0, 1}, origin;            // unit vector, SI metres
    double omega = 0;                      // rad/s, right-handed about the axis
    QString error;
};
QStringList spinUnits();                   // rad/s, rpm, deg/s
double spinRadians(const QString &unit, double value);
SpinField spinField(const FluidDesign &);
// The same potential as a gravity-gradient flux: with p and q across the axis
// div(-(p^3 p' + q^3 q')/6) = -(p^2 + q^2)/2. `centre` is in model units.
GradientField spinFlux(const Vec3 &axis, const Vec3 &centre);
QString spinText(QString gradientText);    // gg_ parameter names to the spin ones
QString spinNotice();
}
