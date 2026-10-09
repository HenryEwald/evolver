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

UNIT_SUITE(chebyshevText)
{
    auto fitOn = [](double a, double b) {
        return chebyshevFit([](double s) { return 1 + 0.5 * s - 0.25 * s * s; }, a, b);
    };
    for (const auto &range : {std::pair<double, double>(-3, -1), {-2, 2}, {0, 4}, {-1, 3}, {2, 5}}) {
        const auto fit = fitOn(range.first, range.second);
        const QString label = QString("[%1, %2]").arg(range.first).arg(range.second);
        u.check(fit.has_value(), "quadratic fits on " + label);
        if (!fit)
            continue;
        const QString sub = fit->substitution();
        const QString horner = fit->horner();
        u.check(!sub.contains("--") && !sub.contains("+-") && !sub.contains("-+"), "substitution well formed on " + label + ": " + sub);
        u.check(!horner.contains("--") && !horner.contains("+-") && !horner.contains("-+"), "horner well formed on " + label + ": " + horner);
    }
    const auto negative = fitOn(-3, -1);
    u.check(negative && negative->substitution() == "(2*s+4)/(2)", "negative interval text is (2*s+4)/(2)");
    const auto symmetric = fitOn(-2, 2);
    u.check(symmetric && symmetric->substitution() == "(2*s-0)/(4)", "zero-sum interval text is (2*s-0)/(4)");
    const auto zeroStart = fitOn(0, 4);
    u.check(zeroStart && zeroStart->substitution() == "(2*s-4)/(4)", "zero start text is (2*s-4)/(4)");
    ChebFit fixed;
    fixed.coeffs = {-1.5, 2, -0.25};
    u.check(fixed.horner() == "-1.5+u*(2+u*(-0.25))", "horner with negative coefficients: " + fixed.horner());
    ChebFit one;
    one.coeffs = {-2};
    u.check(one.horner("v") == "-2", "single coefficient horner");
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

    // ds/dtau = 3 k (tau - .501)(tau - .505): s turns back only between 128-sample points.
    const double k = 3;
    const double a0 = k * 0.501 * 0.505;
    const double a1 = a0 - k * 1.006 / 2;
    const double a2 = k - a0 + 2 * a1;
    const ProfileSegment brief = splinePiece({0, 1}, {a0, 1.1}, {a0 + a1, 1.2}, {a0 + a1 + a2, 1.3});
    const auto hidden = RevolvedProfile::make({brief}, nullptr);
    u.check(hidden && !hidden->monotoneInS(), "a brief reversal between samples is not monotone");
    u.check(hidden && !hidden->rhoAtS(0.1).has_value(), "no rho(s) for the brief reversal");

    // Same shape without the reversal (double root outside) stays monotone.
    const ProfileSegment calm = splinePiece({0, 1}, {1, 1.1}, {2, 1.2}, {3, 1.3});
    const auto fine = RevolvedProfile::make({calm}, nullptr);
    u.check(fine && fine->monotoneInS(), "uniform spline is monotone");

    // Arc: bottom of a circle about (0, 2), counterclockwise past angle 0.
    ProfileSegment arc;
    arc.kind = EntityKind::Arc;
    arc.a = {0, 1};
    arc.b = {-1, 2};
    arc.centre = {0, 2};
    arc.radius = 1;
    arc.ccw = true;
    const auto round = RevolvedProfile::make({arc}, nullptr);
    u.check(round && !round->monotoneInS(), "arc through angle 0 and pi/2 turns back in s");
    ProfileSegment cap = arc;
    cap.a = {0.8, 2.6};
    cap.b = {-0.8, 2.6};
    cap.centre = {0, 2};
    cap.radius = 1;
    const auto top = RevolvedProfile::make({cap}, nullptr);
    u.check(top && top->monotoneInS(), "arc over the top is monotone");

    // Three pieces; the knot at 1/3 has a vertical tangent in s (ds/dt = 0 there) and s reverses.
    ProfileSegment knots;
    knots.kind = EntityKind::Spline;
    knots.ctrl = {{0, 1}, {1, 1.1}, {2, 1.2}, {3, 1.3},
                  {3, 1.3}, {3, 1.4}, {3, 1.5}, {3, 1.6},
                  {3, 1.6}, {3, 1.7}, {2, 1.8}, {1, 1.9}};
    knots.a = knots.ctrl.first();
    knots.b = knots.ctrl.last();
    const auto reversed3 = RevolvedProfile::make({knots}, nullptr);
    u.check(reversed3 && !reversed3->monotoneInS(), "a reversal at a knot of a 3-piece spline is not monotone");
    ProfileSegment steady = knots;
    steady.ctrl[9] = {4, 1.7};
    steady.ctrl[10] = {5, 1.8};
    steady.ctrl[11] = {6, 1.9};
    const auto steady3 = RevolvedProfile::make({steady}, nullptr);
    u.check(steady3 && steady3->monotoneInS(), "a stationary knot without reversal stays monotone");
}
