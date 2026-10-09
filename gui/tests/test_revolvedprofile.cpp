// gui/tests/test_revolvedprofile.cpp
#include "unit.h"
#include "fluid/chebfit.h"
#include "fluid/revolvedprofile.h"
#include <cmath>
using namespace Fluid;

namespace {
ProfileSegment splinePiece(QPointF p0, QPointF c0, QPointF c1, QPointF p1)
{
    ProfileSegment s;
    s.kind = EntityKind::Spline;
    s.a = p0;
    s.b = p1;
    s.ctrl = {p0, c0, c1, p1};
    return s;
}
ProfileSegment lineSegment(QPointF a, QPointF b)
{
    ProfileSegment s;
    s.kind = EntityKind::Line;
    s.a = a;
    s.b = b;
    return s;
}
}

UNIT_SUITE(chebyshevFits)
{
    double nodes[64];
    double weights[64];
    gaussLegendre64(nodes, weights);
    double sum = 0;
    double cubic = 0;
    for (int i = 0; i < 64; ++i) {
        sum += weights[i];
        cubic += weights[i] * nodes[i] * nodes[i];
    }
    u.near(sum, 2, 1e-14, "Gauss-Legendre weights sum to 2");
    u.near(cubic, 2.0 / 3.0, 1e-14, "Gauss-Legendre integrates x^2");

    const auto root = chebyshevFit([](double s) { return std::sqrt(1 + s); }, 0, 2);
    u.check(root.has_value(), "sqrt(1+s) on [0,2] fits");
    if (root) {
        u.check(root->coeffs.size() <= 17, "degree <= 16");
        u.check(root->maxRelError <= 1e-10, "recorded error within 1e-10");
        double worst = 0;
        for (int i = 0; i <= 200; ++i) {
            const double s = 2.0 * i / 200;
            worst = std::max(worst, std::fabs(root->evaluate(s) - std::sqrt(1 + s)));
        }
        u.check(worst < 1e-9, "sqrt(1+s) fit matches off the check points");
        u.check(root->horner().contains("u*("), "Horner text uses u");
    }

    const QPointF p0(0, 1);
    const QPointF p1(3, 2);
    const QPointF t0(1, 2);
    const QPointF t1(2, -1);
    auto hermite = [&](double s) {
        const double t = s / 3;
        const double h00 = 2 * t * t * t - 3 * t * t + 1;
        const double h10 = t * t * t - 2 * t * t + t;
        const double h01 = -2 * t * t * t + 3 * t * t;
        const double h11 = t * t * t - t * t;
        return p0.y() * h00 + t0.y() * h10 + p1.y() * h01 + t1.y() * h11;
    };
    const auto cubicFit = chebyshevFit(hermite, 0, 3);
    u.check(cubicFit.has_value(), "cubic Hermite piece fits");
    if (cubicFit) {
        u.check(cubicFit->coeffs.size() == 4, "a cubic is found at degree 3");
        u.near(cubicFit->evaluate(1.25), hermite(1.25), 1e-12, "cubic fit value");
    }

    const auto step = chebyshevFit([](double s) { return s < 0.5 ? 0.0 : 1.0; }, 0, 1);
    u.check(!step.has_value(), "a step function is refused");
    const auto bad = chebyshevFit([](double s) { return s > 0.5 ? NAN : 1.0; }, 0, 1);
    u.check(!bad.has_value(), "a non-finite function is refused");
    u.check(!chebyshevFit([](double s) { return s; }, 1, 1).has_value(), "an empty interval is refused");
}

UNIT_SUITE(revolvedProfiles)
{
    // A bowl: a spline rising in s from (0,1) to (3,2.5), then a straight run.
    const ProfileSegment curve = splinePiece({0, 1}, {1, 1.2}, {2, 2.6}, {3, 2.5});
    const ProfileSegment run = lineSegment({3, 2.5}, {5, 2.5});
    QStringList errors;
    const auto profile = RevolvedProfile::make({curve, run}, &errors);
    u.check(profile.has_value(), "profile builds");
    if (!profile)
        return;
    u.check(profile->monotoneInS(), "monotone in s");
    u.near(profile->wettedRange().first, 0, 1e-12, "wetted range start");
    u.near(profile->wettedRange().second, 5, 1e-12, "wetted range end");
    double worst = 0;
    for (int k = 0; k <= 50; ++k) {
        const double t = double(k) / 50;
        const double s = profile->s(0, t);
        const auto rho = profile->rhoAtS(s);
        if (!rho) {
            worst = 1;
            break;
        }
        worst = std::max(worst, std::fabs(*rho - profile->rho(0, t)));
    }
    u.check(worst < 1e-12, QString("rho(s) of the spline piece inverts to 1e-12 (%1)").arg(worst));
    u.near(*profile->rhoAtS(4), 2.5, 1e-12, "line piece rho");
    u.near(*profile->slopeAtS(4), 0, 1e-12, "line piece slope");
    u.check(!profile->rhoAtS(5.5).has_value(), "outside the wetted range is refused");
    const double slope = *profile->slopeAtS(1.5);
    const double h = 1e-6;
    u.near(slope, (*profile->rhoAtS(1.5 + h) - *profile->rhoAtS(1.5 - h)) / (2 * h), 1e-6, "slope matches a difference");

    // An S-bend that turns back in s is not monotone and gives no rho(s).
    const ProfileSegment back = splinePiece({0, 1}, {3, 1}, {-1, 2}, {2, 2});
    const auto bend = RevolvedProfile::make({back}, nullptr);
    u.check(bend.has_value() && !bend->monotoneInS(), "turning back is not monotone");
    u.check(bend && !bend->rhoAtS(1).has_value(), "no rho(s) for a non-monotone chain");

    // Decreasing s is monotone too.
    const auto reversed = RevolvedProfile::make({lineSegment({4, 1}, {0, 2})}, nullptr);
    u.check(reversed && reversed->monotoneInS(), "decreasing s is monotone");
    u.near(reversed ? *reversed->rhoAtS(1) : 0, 1.75, 1e-12, "decreasing chain rho");

    QStringList why;
    u.check(!RevolvedProfile::make({lineSegment({0, 1}, {1, 1}), lineSegment({2, 1}, {3, 1})}, &why).has_value() && !why.isEmpty(), "a gap is refused");
    why.clear();
    u.check(!RevolvedProfile::make({lineSegment({0, 1}, {1, -1})}, &why).has_value() && !why.isEmpty(), "crossing the axis is refused");
    u.check(!RevolvedProfile::make({}, nullptr).has_value(), "empty chain refused");
}
