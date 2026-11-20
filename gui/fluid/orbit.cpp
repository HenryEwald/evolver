#include "orbit.h"
#include <cmath>
#include <limits>
namespace Fluid {
const QVector<OrbitBody> &orbitBodies()
{
    static const QVector<OrbitBody> bodies{{"Earth",3.986004418e14,6371.0e3},{"Moon",4.9048695e12,1737.4e3},{"Mars",4.282837e13,3389.5e3}};
    return bodies;
}
double orbitOmega(double mu,double bodyRadius,double altitude)
{
    if(!std::isfinite(mu) || !std::isfinite(bodyRadius) || !std::isfinite(altitude) || mu<=0 || bodyRadius<=0 || altitude<0) return std::numeric_limits<double>::quiet_NaN();
    const double r=bodyRadius+altitude; return std::sqrt((mu/r)/r/r);
}
double gradientAcceleration(double omega,double s)
{ return 3*omega*omega*s; }
double gradientBond(double rho,double radius,double sigma,double omega)
{
    if(!std::isfinite(rho) || !std::isfinite(radius) || !std::isfinite(sigma) || !std::isfinite(omega) || rho<0 || radius<0 || sigma<=0 || omega<0) return std::numeric_limits<double>::quiet_NaN();
    return 3*rho*omega*omega*radius*radius*radius/(4*sigma);
}
}
