// gui/fluid/revolvedprofile.cpp
#include "revolvedprofile.h"
#include <algorithm>
#include <cmath>

namespace Fluid {
namespace {
const int kSamples = 128;

// Parameters in [0, 1] where ds/dt of a piece can change sign, plus 0 and 1,
// sorted. Lines have none; an arc has them where its angle is a multiple of
// pi; a spline piece (Bezier x control values) has the roots of the quadratic
// ds/dtau inside (0, 1).
QVector<double> breakpoints(const ProfileSegment &seg)
{
    QVector<double> out = {0.0, 1.0};
    if (seg.kind == EntityKind::Arc || seg.kind == EntityKind::Circle) {
        const double sweep = profileSweep(seg);
        const double start = std::atan2(seg.a.y() - seg.centre.y(), seg.a.x() - seg.centre.x());
        const double low = std::min(start, start + sweep);
        const double high = std::max(start, start + sweep);
        for (int k = int(std::ceil(low / M_PI)); k * M_PI <= high; ++k) {
            const double t = (k * M_PI - start) / sweep;
            if (t > 0 && t < 1)
                out << t;
        }
    } else if (seg.kind == EntityKind::Spline) {
        const int count = seg.ctrl.size() / 4;
        for (int piece = 0; piece < count; ++piece) {
            if (piece > 0)
                out << double(piece) / count;
            const double x0 = seg.ctrl[4 * piece].x();
            const double x1 = seg.ctrl[4 * piece + 1].x();
            const double x2 = seg.ctrl[4 * piece + 2].x();
            const double x3 = seg.ctrl[4 * piece + 3].x();
            const double a0 = x1 - x0;
            const double a1 = x2 - x1;
            const double a2 = x3 - x2;
            // q(tau) = a0 + 2 (a1 - a0) tau + (a0 - 2 a1 + a2) tau^2
            const double qa = a0 - 2 * a1 + a2;
            const double qb = 2 * (a1 - a0);
            const double qc = a0;
            QVector<double> roots;
            const double scale = std::max({std::fabs(a0), std::fabs(a1), std::fabs(a2), 1e-300});
            if (std::fabs(qa) <= 1e-14 * scale) {
                if (std::fabs(qb) > 1e-14 * scale)
                    roots << -qc / qb;
            } else {
                const double disc = qb * qb - 4 * qa * qc;
                if (disc >= 0) {
                    const double sign = qb < 0 ? -1.0 : 1.0;
                    const double q = -(qb + sign * std::sqrt(disc)) / 2;
                    roots << q / qa;
                    if (q != 0)
                        roots << qc / q;
                }
            }
            for (double tau : roots) {
                if (tau > 0 && tau < 1)
                    out << (piece + tau) / count;
            }
        }
    }
    std::sort(out.begin(), out.end());
    return out;
}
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
            scale = std::max({scale, std::fabs(p.x()), std::fabs(p.y())});
            smin = std::min(smin, p.x());
            smax = std::max(smax, p.x());
            lowestRho = std::min(lowestRho, p.y());
        }
        const QVector<double> cuts = breakpoints(chain[i]);
        for (int k = 0; k < cuts.size(); ++k) {
            const QPointF p = profilePoint(chain[i], cuts[k]);
            scale = std::max({scale, std::fabs(p.x()), std::fabs(p.y())});
            smin = std::min(smin, p.x());
            smax = std::max(smax, p.x());
            lowestRho = std::min(lowestRho, p.y());
            if (k + 1 == cuts.size() || cuts[k + 1] - cuts[k] < 1e-15)
                continue;
            const QPointF d = profileDerivative(chain[i], 0.5 * (cuts[k] + cuts[k + 1]));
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

std::optional<QPair<int, double>> RevolvedProfile::locate(double target) const
{
    if (!m_monotone)
        return std::nullopt;
    const double slack = 1e-12 * std::max({1.0, std::fabs(m_range.first), std::fabs(m_range.second)});
    for (int i = 0; i < m_pieces.size(); ++i) {
        const double s0 = s(i, 0);
        const double s1 = s(i, 1);
        const double low = std::min(s0, s1);
        const double high = std::max(s0, s1);
        if (target < low - slack || target > high + slack)
            continue;
        const bool rising = s1 >= s0;
        double lo = 0;
        double hi = 1;
        for (int step = 0; step < 100; ++step) {
            const double mid = 0.5 * (lo + hi);
            const bool below = s(i, mid) < target;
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
            const double next = t - (s(i, t) - target) / slope;
            if (next < 0 || next > 1)
                break;
            t = next;
        }
        return QPair<int, double>(i, t);
    }
    return std::nullopt;
}

std::optional<double> RevolvedProfile::rhoAtS(double target) const
{
    const auto at = locate(target);
    if (!at)
        return std::nullopt;
    return rho(at->first, at->second);
}

std::optional<double> RevolvedProfile::slopeAtS(double target) const
{
    const auto at = locate(target);
    if (!at)
        return std::nullopt;
    const double ds = dsdt(at->first, at->second);
    if (std::fabs(ds) < 1e-300)
        return std::nullopt;
    return drhodt(at->first, at->second) / ds;
}
}
