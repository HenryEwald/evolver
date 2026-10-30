#include "oracles.h"
#include "units.h"
#include "chebfit.h"
#include <cmath>
#include <limits>
double Fluid::slotMeniscusRise(double B, double L)
{
    // The cubic reaches its extremum at x=L/sqrt(3). Check that point,
    // rather than only quadrature nodes, to catch a singularity between nodes.
    if (!std::isfinite(B) || !std::isfinite(L) || L < 0
        || std::abs(B) * L * L * L / (3 * std::sqrt(3.0)) >= 1)
        return std::numeric_limits<double>::quiet_NaN();
    double nodes[64], weights[64], sum = 0;
    Fluid::gaussLegendre64(nodes, weights);
    for (int i = 0; i < 64; ++i) {
        const double x = L * (1 + nodes[i]) / 2;
        const double s = B * x * (L * L - x * x) / 2;
        sum += weights[i] * s / std::sqrt(1 - s * s);
    }
    return sum * L / 2;
}
Fluid::CapSolution Fluid::sphericalCap(double volume, double thetaDegrees)
{
    const double t = thetaDegrees * M_PI / 180, c = std::cos(t), s = std::sin(t);
    const double R = std::cbrt(3 * volume / (M_PI * (2 - 3 * c + c * c * c)));
    return {R, R * (1 - c), R * s, 2 * M_PI * R * R * (1 - c) - c * M_PI * R * R * s * s, 2 / R};
}
Fluid::PlugSolution Fluid::plugMinimum(double thetaDegrees, double R)
{
    if(!std::isfinite(thetaDegrees)||thetaDegrees<0||thetaDegrees>180||!std::isfinite(R)||R<=0)return {};
    const double t=thetaDegrees*M_PI/180,s=std::sin(t),c=thetaDegrees==90?0:std::cos(t),denom=1+s;
    // (1-s)/c = c/(1+s); (2-3s+s^3)/c^3 = c*(2+s)/(1+s)^2.
    // These avoid cancellation and division by zero at theta=90 (D-02).
    PlugSolution p;p.volume=(2*M_PI/3)*R*R*R*c*(thetaDegrees<90?1+2*s:-(2+s))/(denom*denom);
    p.freeArea=4*M_PI*R*R/denom;p.wettedArea=thetaDegrees<90?4*M_PI*R*R*c/denom:0;
    p.energy=p.freeArea-p.wettedArea*c;
    if(!std::isfinite(p.volume)||!std::isfinite(p.freeArea)||!std::isfinite(p.wettedArea)||!std::isfinite(p.energy))return {};
    return p;
}
double Fluid::plugEnergy(double volume, double thetaDegrees, double R)
{
    const auto p=plugMinimum(thetaDegrees,R);
    if(!std::isfinite(volume)||!std::isfinite(p.volume)||volume<p.volume)return NAN;
    const double c=thetaDegrees==90?0:std::cos(thetaDegrees*M_PI/180);
    const double energy=p.energy-2*c*(volume-p.volume)/R;
    return std::isfinite(energy)?energy:NAN;
}
double Fluid::plugEnergyPrism(double volume, double thetaDegrees, double perimeter, double area, double vMin, double eMin)
{
    if(!std::isfinite(volume)||!std::isfinite(thetaDegrees)||thetaDegrees<0||thetaDegrees>180||
       !std::isfinite(perimeter)||perimeter<=0||!std::isfinite(area)||area<=0||
       !std::isfinite(vMin)||vMin<0||!std::isfinite(eMin)||volume<vMin)return NAN;
    const double c=thetaDegrees==90?0:std::cos(thetaDegrees*M_PI/180);
    const double energy=eMin-c*perimeter*(volume-vMin)/area;
    return std::isfinite(energy)?energy:NAN;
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
