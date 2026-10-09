// gui/fluid/revolvedprofile.cpp
#include "revolvedprofile.h"
#include <algorithm>
#include <cmath>

namespace Fluid {
namespace {
const int kSamples = 128;
}

double RevolvedProfile::s(int i, double t) const
{
    return profilePoint(m_pieces[i], t).x();
}
double RevolvedProfile::rho(int i, double t) const
{
    return profilePoint(m_pieces[i], t).y();
}
double RevolvedProfile::dsdt(int i, double t) const
{
    return profileDerivative(m_pieces[i], t).x();
}
double RevolvedProfile::drhodt(int i, double t) const
{
    return profileDerivative(m_pieces[i], t).y();
}

std::optional<RevolvedProfile> RevolvedProfile::make(const QVector<ProfileSegment> &chain, QStringList *errors)
{
    auto fail = [errors](const QString &why) -> std::optional<RevolvedProfile> {
        if (errors)
            *errors << why;
        return std::nullopt;
    };
    if (chain.isEmpty())
        return fail("revolved profile is empty");
    RevolvedProfile out;
    out.m_pieces = chain;
    double scale = 1;
    double smin = INFINITY;
    double smax = -INFINITY;
    double lowestRho = INFINITY;
    bool up = false;
    bool down = false;
    for (int i = 0; i < chain.size(); ++i) {
        for (int k = 0; k <= kSamples; ++k) {
            const double t = double(k) / kSamples;
            const QPointF p = profilePoint(chain[i], t);
            const QPointF d = profileDerivative(chain[i], t);
            scale = std::max({scale, std::fabs(p.x()), std::fabs(p.y())});
            smin = std::min(smin, p.x());
            smax = std::max(smax, p.x());
            lowestRho = std::min(lowestRho, p.y());
            const double speed = std::hypot(d.x(), d.y());
            if (d.x() > 1e-12 * speed)
                up = true;
            if (d.x() < -1e-12 * speed)
                down = true;
        }
    }
    for (int i = 0; i + 1 < chain.size(); ++i) {
        const QPointF end = profilePoint(chain[i], 1);
        const QPointF start = profilePoint(chain[i + 1], 0);
        if (std::hypot(end.x() - start.x(), end.y() - start.y()) > 1e-9 * scale)
            return fail("revolved profile pieces are not contiguous");
    }
    if (lowestRho < -1e-9 * scale)
        return fail("revolved profile crosses the axis (rho < 0)");
    out.m_monotone = (up != down);
    out.m_range = {smin, smax};
    return out;
}

std::optional<QPair<int, double>> RevolvedProfile::locate(double s) const
{
    if (!m_monotone)
        return std::nullopt;
    const double slack = 1e-12 * std::max({1.0, std::fabs(m_range.first), std::fabs(m_range.second)});
    for (int i = 0; i < m_pieces.size(); ++i) {
        double s0 = this->s(i, 0);
        double s1 = this->s(i, 1);
        const double low = std::min(s0, s1);
        const double high = std::max(s0, s1);
        if (s < low - slack || s > high + slack)
            continue;
        const bool rising = s1 >= s0;
        double lo = 0;
        double hi = 1;
        for (int step = 0; step < 100; ++step) {
            const double mid = 0.5 * (lo + hi);
            const bool below = this->s(i, mid) < s;
            if (below == rising)
                lo = mid;
            else
                hi = mid;
        }
        double t = 0.5 * (lo + hi);
        for (int newton = 0; newton < 3; ++newton) {
            const double slope = dsdt(i, t);
            if (std::fabs(slope) < 1e-300)
                break;
            const double next = t - (this->s(i, t) - s) / slope;
            if (next < 0 || next > 1)
                break;
            t = next;
        }
        return QPair<int, double>(i, t);
    }
    return std::nullopt;
}

std::optional<double> RevolvedProfile::rhoAtS(double s) const
{
    const auto at = locate(s);
    if (!at)
        return std::nullopt;
    return rho(at->first, at->second);
}

std::optional<double> RevolvedProfile::slopeAtS(double s) const
{
    const auto at = locate(s);
    if (!at)
        return std::nullopt;
    const double ds = dsdt(at->first, at->second);
    if (std::fabs(ds) < 1e-300)
        return std::nullopt;
    return drhodt(at->first, at->second) / ds;
}
}
