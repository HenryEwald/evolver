#include "spin.h"
#include "evaluator.h"
#include "vecmath.h"
#include <cmath>
namespace Fluid {
QStringList spinUnits() { return {"rad/s", "rpm", "deg/s"}; }
double spinRadians(const QString &unit, double value)
{
    return unit == "rad/s" ? value : unit == "rpm" ? value * M_PI / 30 : unit == "deg/s" ? value * M_PI / 180 : NAN;
}
SpinField spinField(const FluidDesign &d)
{
    SpinField out;
    const auto &s = d.acceleration.spin;
    if (!s.enabled)
        return out;
    const Evaluator e(d);
    QString why;
    const auto value = [&](const QString &x) { return e.value(x, &why).value_or(NAN); };
    const auto length = [&](const QString &x) { return e.length(x, &why).value_or(NAN); };
    const Vec3 axis{value(s.axis.x), value(s.axis.y), value(s.axis.z)};
    out.origin = {length(s.origin.x), length(s.origin.y), length(s.origin.z)};
    out.omega = spinRadians(s.unit, value(s.speed));
    const double size = norm(axis);
    if (!std::isfinite(size))
        out.error = "Steady spin: the axis must have three finite components.";
    else if (!(size > 0))
        out.error = "Steady spin: the axis is zero. Give it a direction.";
    else if (!std::isfinite(norm(out.origin)))
        out.error = "Steady spin: the origin must have three finite lengths.";
    else if (!std::isfinite(out.omega) || !std::isfinite(out.omega * out.omega))
        out.error = "Steady spin: the angular speed must be a finite number.";
    else {
        out.axis = unit(axis);
        out.active = out.omega != 0;
    }
    return out;
}
GradientField spinFlux(const Vec3 &axis, const Vec3 &centre)
{
    const auto across = frame({}, axis);
    return {across.eu, across.ev, centre, 1.0 / 6, -1};
}
QString spinText(QString text)
{
    return text.replace("gg_a", "spin_u").replace("gg_n", "spin_v").replace("gg_c", "spin_c").replace("gg_k", "(1/6)").replace("gg_t", "(-1)");
}
QString spinNotice()
{
    return "Preview only. The centrifugal potential requires scientific validation before solving.";
}
}
