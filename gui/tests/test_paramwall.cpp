// gui/tests/test_paramwall.cpp
#include "unit.h"
#include "fluid/chebfit.h"
#include "fluid/paramwall.h"
#include "fluid/vecmath.h"
#include <cmath>
using namespace Fluid;

namespace {
ProfileSegment lineSegment(QPointF a, QPointF b)
{
    ProfileSegment s;
    s.kind = EntityKind::Line;
    s.a = a;
    s.b = b;
    return s;
}
ProfileSegment splineSegment(const QVector<QPointF> &ctrl)
{
    ProfileSegment s;
    s.kind = EntityKind::Spline;
    s.a = ctrl.first();
    s.b = ctrl.last();
    s.ctrl = ctrl;
    return s;
}

// Reads the emitted integrand text the way the engine's grammar does for the
// operators the generator writes: ?: < + - * / ^, unary minus, sqrt, numbers
// and the names x, y, z, gx, gy, gz. Parsed once, evaluated many times.
using Node = std::function<double(const double *)>;
class TextReader {
public:
    explicit TextReader(const QString &text) : m_text(text) {}
    Node parse()
    {
        Node node = conditional();
        if (m_at != m_text.size())
            m_failed = true;
        return node;
    }
    bool failed() const { return m_failed; }

private:
    QChar peek() const { return m_at < m_text.size() ? m_text[m_at] : QChar(); }
    bool take(QChar c)
    {
        if (peek() != c)
            return false;
        ++m_at;
        return true;
    }
    Node conditional()
    {
        Node test = comparison();
        if (!take('?'))
            return test;
        Node yes = conditional();
        if (!take(':'))
            m_failed = true;
        Node no = conditional();
        return [test, yes, no](const double *v) { return test(v) != 0 ? yes(v) : no(v); };
    }
    Node comparison()
    {
        Node left = sum();
        if (!take('<'))
            return left;
        Node right = sum();
        return [left, right](const double *v) { return left(v) < right(v) ? 1.0 : 0.0; };
    }
    Node sum()
    {
        Node left = product();
        while (peek() == '+' || peek() == '-') {
            const bool plus = take('+');
            if (!plus)
                take('-');
            Node right = product();
            Node previous = left;
            left = [previous, right, plus](const double *v) { return plus ? previous(v) + right(v) : previous(v) - right(v); };
        }
        return left;
    }
    Node product()
    {
        Node left = unary();
        while (peek() == '*' || peek() == '/') {
            const bool times = take('*');
            if (!times)
                take('/');
            Node right = unary();
            Node previous = left;
            left = [previous, right, times](const double *v) { return times ? previous(v) * right(v) : previous(v) / right(v); };
        }
        return left;
    }
    Node unary()
    {
        if (take('-')) {
            Node inner = unary();
            return [inner](const double *v) { return -inner(v); };
        }
        return power();
    }
    Node power()
    {
        Node base = atom();
        if (!take('^'))
            return base;
        Node exponent = unary();
        return [base, exponent](const double *v) { return std::pow(base(v), exponent(v)); };
    }
    Node atom()
    {
        if (take('(')) {
            Node inner = conditional();
            if (!take(')'))
                m_failed = true;
            return inner;
        }
        const int start = m_at;
        if (peek().isDigit() || peek() == '.') {
            while (peek().isDigit() || peek() == '.')
                ++m_at;
            if (peek() == 'e') {
                ++m_at;
                if (peek() == '-' || peek() == '+')
                    ++m_at;
                while (peek().isDigit())
                    ++m_at;
            }
            const double value = m_text.mid(start, m_at - start).toDouble();
            return [value](const double *) { return value; };
        }
        while (peek().isLetter())
            ++m_at;
        const QString name = m_text.mid(start, m_at - start);
        if (name == "sqrt") {
            Node inner = atom();
            return [inner](const double *v) { return std::sqrt(inner(v)); };
        }
        const QStringList names = {"x", "y", "z", "gx", "gy", "gz"};
        const int index = names.indexOf(name);
        if (index < 0) {
            m_failed = true;
            return [](const double *) { return 0.0; };
        }
        return [index](const double *v) { return v[index]; };
    }
    QString m_text;
    int m_at = 0;
    bool m_failed = false;
};

const int kOrder = 64;

// The closed/open self-check (design section 8) on a revolved profile: the
// circulation of `field` around the (s, phi) rectangle [sLo, sHi] x
// [phi0, phi1], oriented as the boundary with the liquid's outward normal,
// against the surface integral of the density. s is split at `cuts` so each
// Gauss-Legendre panel is smooth.
struct RevolvedLoop {
    const RevolvedProfile *profile;
    RevolutionFrame frame;
    QVector<double> cuts;
    double phi0;
    double phi1;
    Vec3 point(double s, double phi) const
    {
        const Vec3 radial = frame.e1 * std::cos(phi) + frame.e2 * std::sin(phi);
        return frame.c0 + frame.a * s + radial * *profile->rhoAtS(s);
    }
    Vec3 alongS(double s, double phi) const
    {
        const Vec3 radial = frame.e1 * std::cos(phi) + frame.e2 * std::sin(phi);
        return frame.a + radial * *profile->slopeAtS(s);
    }
    Vec3 alongPhi(double s, double phi) const
    {
        const Vec3 tangent = frame.e2 * std::cos(phi) - frame.e1 * std::sin(phi);
        return tangent * *profile->rhoAtS(s);
    }
    double circulation(const std::function<Vec3(const Vec3 &)> &w) const
    {
        double nodes[kOrder];
        double weights[kOrder];
        gaussLegendre64(nodes, weights);
        double total = 0;
        for (int k = 0; k + 1 < cuts.size(); ++k) {
            const double a = cuts[k];
            const double b = cuts[k + 1];
            for (int i = 0; i < kOrder; ++i) {
                const double s = 0.5 * (a + b) + 0.5 * (b - a) * nodes[i];
                const double weight = 0.5 * (b - a) * weights[i];
                total += weight * dot(w(point(s, phi0)), alongS(s, phi0));
                total -= weight * dot(w(point(s, phi1)), alongS(s, phi1));
            }
        }
        for (int i = 0; i < kOrder; ++i) {
            const double phi = 0.5 * (phi0 + phi1) + 0.5 * (phi1 - phi0) * nodes[i];
            const double weight = 0.5 * (phi1 - phi0) * weights[i];
            total += weight * dot(w(point(cuts.last(), phi)), alongPhi(cuts.last(), phi));
            total -= weight * dot(w(point(cuts.first(), phi)), alongPhi(cuts.first(), phi));
        }
        return frame.liquidOutside ? total : -total;
    }
    double surface(Density d, const Vec3 &g) const
    {
        double nodes[kOrder];
        double weights[kOrder];
        gaussLegendre64(nodes, weights);
        double total = 0;
        for (int k = 0; k + 1 < cuts.size(); ++k) {
            const double a = cuts[k];
            const double b = cuts[k + 1];
            for (int i = 0; i < kOrder; ++i) {
                const double s = 0.5 * (a + b) + 0.5 * (b - a) * nodes[i];
                for (int j = 0; j < kOrder; ++j) {
                    const double phi = 0.5 * (phi0 + phi1) + 0.5 * (phi1 - phi0) * nodes[j];
                    const double weight = 0.25 * (b - a) * (phi1 - phi0) * weights[i] * weights[j];
                    Vec3 normal = cross(alongS(s, phi), alongPhi(s, phi));
                    if (!frame.liquidOutside)
                        normal = normal * (-1);
                    total += weight * norm(normal) * densityAt(d, point(s, phi), unit(normal), g);
                }
            }
        }
        return total;
    }
};

// A two-piece cubic spline (C1 at its knot, s = 0.6) followed by a line.
QVector<ProfileSegment> splineWallChain()
{
    const QVector<QPointF> ctrl = {{0, 1.0}, {0.2, 1.15}, {0.4, 1.35}, {0.6, 1.3},
                                   {0.6, 1.3}, {0.8, 1.25}, {1.0, 1.1}, {1.2, 1.2}};
    return {splineSegment(ctrl), lineSegment({1.2, 1.2}, {1.8, 1.0})};
}

RevolutionFrame tiltedFrame(bool outside)
{
    const PlaneFrame basis = frame({}, {0.2, 0.1, 1});
    RevolutionFrame f;
    f.c0 = {0.3, -0.2, 0.4};
    f.a = basis.n;
    f.e1 = basis.eu;
    f.e2 = basis.ev;
    f.type = SurfaceType::Freeform;
    f.liquidOutside = outside;
    return f;
}
}

UNIT_SUITE(splineWallSelfCheck)
{
    QStringList errors;
    const auto profile = RevolvedProfile::make(splineWallChain(), &errors);
    u.check(profile.has_value() && profile->pieceCount() == 2, "spline wall profile has two pieces");
    if (!profile)
        return;
    const Vec3 g = unit({0.2, -0.3, -0.9});
    const double gravity[3] = {g.x, g.y, g.z};
    for (bool outside : {true, false}) {
        RevolvedLoop loop{&*profile, tiltedFrame(outside), {0.15, 0.6, 1.2, 1.6}, 0.3, 1.9};
        for (Density d : {Density::Wetting, Density::Content, Density::Gravity}) {
            const QString label = QString("outside %1 density %2").arg(outside).arg(int(d));
            QStringList why;
            const auto field = splineRevolutionField(d, *profile, loop.frame, g, true, &why);
            u.check(field.has_value() && why.isEmpty(), label + " field is built " + why.join(" "));
            if (!field)
                continue;
            const double area = loop.surface(d, g);
            const double exact = loop.circulation(field->evaluate);
            u.near(exact, area, 1e-8 * std::fabs(area), label + " exact-profile circulation equals the surface integral");
            Node component[3];
            bool readable = true;
            for (int j = 0; j < 3; ++j) {
                TextReader reader(field->c[j]);
                component[j] = reader.parse();
                readable = readable && !reader.failed();
            }
            u.check(readable, label + " field text reads back");
            if (!readable)
                continue;
            const auto fromText = [&](const Vec3 &x) {
                const double v[6] = {x.x, x.y, x.z, gravity[0], gravity[1], gravity[2]};
                return Vec3{component[0](v), component[1](v), component[2](v)};
            };
            const double fitted = loop.circulation(fromText);
            u.near(fitted, area, 1e-8 * std::fabs(area), label + " fitted text circulation equals the surface integral");
            u.check(field->c[0].contains("?"), label + " text selects the piece with ?:");
            const auto range = profile->wettedRange();
            for (double s : {range.first - 0.2, range.second + 0.2}) {
                const Vec3 point = loop.frame.c0 + loop.frame.a * s + loop.frame.e1 * 1.4;
                const double error = norm(fromText(point) - field->evaluate(point));
                u.check(error <= 1e-9 * std::max(1.0, norm(field->evaluate(point))),
                    label + " emitted coefficients clamp outside the profile range");
            }
            if (d == Density::Gravity)
                u.check(field->c[0].contains("gx") && field->c[2].contains("gz"), label + " runtime gravity stays symbolic");
        }
    }
    QStringList why;
    const auto fixed = splineRevolutionField(Density::Gravity, *profile, tiltedFrame(true), g, false, &why);
    u.check(fixed.has_value() && !fixed->c[0].contains("gx"), "numeric gravity writes no gx");
}

UNIT_SUITE(splineWallRefusals)
{
    const Vec3 g = {0, 0, -1};
    QStringList errors;
    const auto turning = RevolvedProfile::make({splineSegment({{0, 1}, {1, 1.2}, {1, 1.4}, {0, 1.6}})}, &errors);
    QStringList why;
    u.check(turning && !splineRevolutionField(Density::Wetting, *turning, tiltedFrame(true), g, false, &why), "a profile that turns back in s is refused");
    u.check(why.join(" ").contains("turns back"), "the refusal says the profile turns back: " + why.join(" "));

    const auto step = RevolvedProfile::make({lineSegment({0, 1}, {0.5, 1}), lineSegment({0.5, 1}, {0.5, 1.4}), lineSegment({0.5, 1.4}, {1, 1.4})}, &errors);
    why.clear();
    u.check(step && !splineRevolutionField(Density::Content, *step, tiltedFrame(true), g, false, &why), "a piece perpendicular to the axis is refused");
    u.check(why.join(" ").contains("perpendicular to the axis"), "the refusal names the perpendicular piece: " + why.join(" "));

    // ds/dt = 0 at s = 0: the slope is unbounded there and no fit meets 1e-10.
    const auto vertical = RevolvedProfile::make({splineSegment({{0, 1}, {0, 1.3}, {0.5, 1.5}, {1, 1.5}})}, &errors);
    why.clear();
    u.check(vertical && !splineRevolutionField(Density::Wetting, *vertical, tiltedFrame(true), g, false, &why), "an unfittable coefficient is refused, never degraded");
    u.check(why.join(" ").contains("does not fit"), "the refusal says which coefficient does not fit: " + why.join(" "));
}
