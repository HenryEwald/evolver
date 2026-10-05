#include "oracles.h"
#include "units.h"
#include <cmath>
Fluid::CapSolution Fluid::sphericalCap(double volume, double thetaDegrees)
{
    const double t = thetaDegrees * M_PI / 180, c = std::cos(t), s = std::sin(t);
    const double R = std::cbrt(3 * volume / (M_PI * (2 - 3 * c + c * c * c)));
    return {R, R * (1 - c), R * s, 2 * M_PI * R * R * (1 - c) - c * M_PI * R * R * s * s, 2 / R};
}
Fluid::MeniscusSolution Fluid::tubeMeniscus(double a, double volume, double thetaDegrees)
{
    // Concave cap (theta < 90): radius a/cos(theta), sagitta Rc(1 - sin(theta)).
    const double t = thetaDegrees * M_PI / 180, c = std::cos(t), s = std::sin(t);
    const double Rc = a / c, h = Rc * (1 - s);
    const double capVolume = M_PI * h * (3 * a * a + h * h) / 6;
    const double H = (volume + capVolume) / (M_PI * a * a);
    const double energy = M_PI * (a * a + h * h) - c * 2 * M_PI * a * H;     // floor constant excluded
    return {Rc, h, H, energy, -2 * c / a};
}
Fluid::Scales Fluid::scales(double sigma0, double rhoL, double rhoA, double g, bool gravityOn, double totalVolume)
{
    const double drho = rhoL - rhoA;
    if (gravityOn && g > 0 && drho > 0) return {sigma0, std::sqrt(sigma0 / (drho * g)), g, true};
    return {sigma0, std::cbrt(totalVolume), g, false};
}
double Fluid::bond(double drho, double g, double L0, double sigma0) { return drho * g * L0 * L0 / sigma0; }
