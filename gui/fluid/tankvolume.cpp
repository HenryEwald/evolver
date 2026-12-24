#include "tankvolume.h"
#include <algorithm>
#include <cmath>
#include <limits>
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
std::optional<ContainerMoments> containmentMoments(const Containment &c)
{
    if(!c.planes.isEmpty()) {
        if(!(c.volume>0) || !std::isfinite(c.volume) || !std::isfinite(norm(c.moment)))return {};
        return ContainerMoments{c.volume,c.moment};
    }
    const double axisLength=std::hypot(c.axis.x,c.axis.y,c.axis.z);
    if(c.pieces.isEmpty() || !(c.R>0) || !std::isfinite(c.R) || !std::isfinite(axisLength)
        || std::fabs(axisLength-1)>1e-12 || !std::isfinite(c.c0.x) || !std::isfinite(c.c0.y) || !std::isfinite(c.c0.z))
        return {};
    long double volume=0, axial=0;
    const long double pi=std::acos(-1.0L);
    double last=c.pieces.first().sFrom;
    for(const auto &piece:c.pieces) {
        if(piece.r2.isEmpty() || !std::isfinite(piece.sFrom) || !std::isfinite(piece.sTo)
            || !std::isfinite(piece.polynomialOrigin) || piece.sTo<piece.sFrom)
            return {};
        const double tolerance=64*std::numeric_limits<double>::epsilon()*std::max(c.R,piece.sTo-c.pieces.first().sFrom);
        if(std::fabs(piece.sFrom-last)>tolerance)return {};
        last=piece.sTo;
        const long double half=((long double)piece.sTo-piece.sFrom)/2;
        const long double middle=(long double)piece.sFrom+half;
        const long double shift=middle-piece.polynomialOrigin;
        // Translate by Horner to the interval midpoint, then integrate only
        // even powers for volume and odd powers for the local axial moment.
        QVector<long double> coefficients{0};
        for(int k=piece.r2.size()-1;k>=0;--k) {
            if(!std::isfinite(piece.r2[k]))return {};
            QVector<long double> next(coefficients.size()+1,0);
            for(int j=0;j<coefficients.size();++j) {
                next[j]+=coefficients[j]*shift;
                next[j+1]+=coefficients[j];
            }
            next[0]+=piece.r2[k];
            coefficients=next;
        }
        long double part=0, local=0;
        for(int k=0;k<coefficients.size();++k) {
            if(k%2==0)part+=coefficients[k]*2*std::pow(half,k+1)/(k+1);
            else local+=coefficients[k]*2*std::pow(half,k+2)/(k+2);
        }
        part*=pi;
        local*=pi;
        if(!(part>=0) || !std::isfinite(part) || !std::isfinite(local))return {};
        volume+=part;
        axial+=middle*part+local;
    }
    ContainerMoments result;
    result.volume=double(volume);
    result.moment={double(c.c0.x*volume+c.axis.x*axial),double(c.c0.y*volume+c.axis.y*axial),double(c.c0.z*volume+c.axis.z*axial)};
    if(!(result.volume>0) || !std::isfinite(result.volume) || !std::isfinite(result.moment.x)
        || !std::isfinite(result.moment.y) || !std::isfinite(result.moment.z))return {};
    return result;
}
}
