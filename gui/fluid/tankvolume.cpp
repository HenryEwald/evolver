#include "tankvolume.h"
#include <cmath>
namespace Fluid {
std::optional<ContainerMoments> domedTankMoments(double R, double L, double la, double ha, Vec3 c0, Vec3 axis)
{
    const double axisLength = std::hypot(axis.x, axis.y, axis.z);
    if (!std::isfinite(R) || !std::isfinite(L) || !std::isfinite(la) || !std::isfinite(ha)
        || !std::isfinite(c0.x) || !std::isfinite(c0.y) || !std::isfinite(c0.z)
        || !std::isfinite(axisLength) || !(axisLength > 0)
        || !(R > 0) || !(L >= 0) || !(la >= 0) || !(ha >= 0))
        return std::nullopt;
    const double half = L / 2;
    const double hl = la * R;
    const double hh = ha * R;
    const double vc = M_PI * R * R * L;
    const double vl = 2.0 / 3.0 * M_PI * R * R * hl;
    const double vh = 2.0 / 3.0 * M_PI * R * R * hh;
    // A half-ellipsoid centroid is 3h/8 from its base.
    const double axial = vh * (half + 3 * hh / 8) - vl * (half + 3 * hl / 8);
    ContainerMoments m;
    m.volume = vc + vl + vh;
    const Vec3 direction{axis.x / axisLength, axis.y / axisLength, axis.z / axisLength};
    m.moment = c0 * m.volume + direction * axial;
    if (!std::isfinite(m.volume) || !std::isfinite(m.moment.x)
        || !std::isfinite(m.moment.y) || !std::isfinite(m.moment.z))
        return std::nullopt;
    return m;
}
}
