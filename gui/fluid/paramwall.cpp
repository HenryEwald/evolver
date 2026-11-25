// gui/fluid/paramwall.cpp
#include "paramwall.h"
#include "chebfit.h"
#include "poly.h"
#include "vecmath.h"
#include <QHash>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <memory>
#include <tuple>

namespace Fluid {
namespace {
// Polynomial variables: the profile part, then the gravity part.
const int kVars = 8;
const int kS = 0;
const int kF = 1;
const int kSlope = 2;
const int kArc = 3;   // sqrt(1 + F'^2)
const int kGravity = 4;   // G = g . c0, g_a, g_1, g_2
// rho^2 below this (times the profile scale squared) counts as on the axis.
const double kAxisGuard = 1e-24;

QString number(double v)
{
    return QString::number(v, 'g', 17);
}

QString densityName(Density d)
{
    if (d == Density::Content)
        return "content";
    if (d == Density::Gravity)
        return "gravity";
    if (d == Density::GravityGradient)
        return "gravity-gradient";
    return "wetting";
}

// A smooth stretch of the profile: one line or arc, or one Bezier piece of a
// spline segment. s runs from lo (at tLo) to hi (at tHi).
struct Interval {
    int piece = 0;
    double tLo = 0;
    double tHi = 1;
    double lo = 0;
    double hi = 1;
};

// One s-coefficient: the phi-mean (integrated into A) or one mode of B,
// for one gravity monomial. `poly` uses only the profile variables.
struct Coefficient {
    bool integrated = false;
    int mode = 0;
    bool sine = false;
    QVector<int> gravity;
    Poly poly;
};

void collect(const Poly &p, bool integrated, int mode, bool sine, QVector<Coefficient> &out)
{
    QMap<QVector<int>, Poly> byGravity;
    for (auto i = p.terms.cbegin(); i != p.terms.cend(); ++i) {
        const QVector<int> gravity = i.key().mid(kGravity);
        QVector<int> profile = i.key();
        for (int k = kGravity; k < kVars; ++k)
            profile[k] = 0;
        if (!byGravity.contains(gravity))
            byGravity.insert(gravity, Poly::zero(kVars));
        Poly term = Poly::zero(kVars);
        term.terms[profile] = i.value();
        byGravity[gravity] = byGravity[gravity] + term;
    }
    for (auto i = byGravity.cbegin(); i != byGravity.cend(); ++i) {
        if (i.value().terms.isEmpty())
            continue;
        Coefficient c;
        c.integrated = integrated;
        c.mode = mode;
        c.sine = sine;
        c.gravity = i.key();
        c.poly = i.value();
        out << c;
    }
}

class SplineWall {
public:
    SplineWall(const RevolvedProfile &profile, QVector<Interval> intervals, QVector<Coefficient> coefficients, bool anchorHigh)
        : m_profile(profile), m_intervals(std::move(intervals)), m_coefficients(std::move(coefficients))
    {
        const int count = m_coefficients.size();
        QVector<double> running(count, 0.0);
        for (const auto &interval : m_intervals) {
            m_base << running;
            const QVector<double> whole = integrals(interval.piece, interval.tLo, interval.tHi);
            for (int j = 0; j < count; ++j)
                running[j] += whole[j];
        }
        // Anchoring A where the profile meets the axis keeps the field finite there.
        if (anchorHigh) {
            for (auto &base : m_base) {
                for (int j = 0; j < count; ++j)
                    base[j] -= running[j];
            }
        }
    }
    const QVector<Interval> &intervals() const { return m_intervals; }
    const QVector<Coefficient> &coefficients() const { return m_coefficients; }
    int intervalAt(double s) const
    {
        for (int k = 0; k + 1 < m_intervals.size(); ++k) {
            if (s < m_intervals[k].hi)
                return k;
        }
        return m_intervals.size() - 1;
    }
    // Every coefficient's value at s (clamped into interval k): A from the
    // exact profile by quadrature, B pointwise.
    QVector<double> values(int k, double s) const
    {
        const Interval &interval = m_intervals[k];
        const double target = std::min(std::max(s, interval.lo), interval.hi);
        const double t = parameterAt(interval, target);
        const QVector<double> point = profileVariables(interval.piece, t);
        const QVector<double> partial = integrals(interval.piece, interval.tLo, t);
        QVector<double> out(m_coefficients.size());
        for (int j = 0; j < m_coefficients.size(); ++j) {
            if (m_coefficients[j].integrated)
                out[j] = m_base[k][j] + partial[j];
            else
                out[j] = m_coefficients[j].poly.evaluate(point);
        }
        return out;
    }

private:
    QVector<double> profileVariables(int piece, double t) const
    {
        QVector<double> out(kVars, 0.0);
        out[kS] = m_profile.s(piece, t);
        out[kF] = m_profile.rho(piece, t);
        out[kSlope] = m_profile.drhodt(piece, t) / m_profile.dsdt(piece, t);
        out[kArc] = std::sqrt(1 + out[kSlope] * out[kSlope]);
        return out;
    }
    // The integral over t in [ta, tb] of each phi-mean coefficient times ds/dt.
    QVector<double> integrals(int piece, double ta, double tb) const
    {
        static double nodes[64];
        static double weights[64];
        static const bool ready = (gaussLegendre64(nodes, weights), true);
        Q_UNUSED(ready);
        QVector<double> out(m_coefficients.size(), 0.0);
        if (ta == tb)
            return out;
        for (int i = 0; i < 64; ++i) {
            const double t = 0.5 * (ta + tb) + 0.5 * (tb - ta) * nodes[i];
            const QVector<double> point = profileVariables(piece, t);
            const double weight = 0.5 * (tb - ta) * weights[i] * m_profile.dsdt(piece, t);
            for (int j = 0; j < m_coefficients.size(); ++j) {
                if (m_coefficients[j].integrated)
                    out[j] += weight * m_coefficients[j].poly.evaluate(point);
            }
        }
        return out;
    }
    // t with s(t) = target inside the interval: bisection, then Newton.
    double parameterAt(const Interval &interval, double target) const
    {
        double low = interval.tLo;
        double high = interval.tHi;
        for (int step = 0; step < 100; ++step) {
            const double mid = 0.5 * (low + high);
            if (m_profile.s(interval.piece, mid) < target)
                low = mid;
            else
                high = mid;
        }
        double t = 0.5 * (low + high);
        const double tMin = std::min(interval.tLo, interval.tHi);
        const double tMax = std::max(interval.tLo, interval.tHi);
        for (int newton = 0; newton < 2; ++newton) {
            const double slope = m_profile.dsdt(interval.piece, t);
            if (std::fabs(slope) < 1e-300)
                break;
            const double next = t - (m_profile.s(interval.piece, t) - target) / slope;
            if (next < tMin || next > tMax)
                break;
            t = next;
        }
        return t;
    }
    RevolvedProfile m_profile;
    QVector<Interval> m_intervals;
    QVector<Coefficient> m_coefficients;
    QVector<QVector<double>> m_base;
};

// A stretch of s with one fit per coefficient. A smooth piece whose
// coefficients do not all fit is halved in s, up to kMaxHalvings times.
const int kMaxHalvings = 5;
struct FitRange {
    double lo = 0;
    double hi = 1;
    QVector<ChebFit> fits;
};

std::optional<QVector<FitRange>> fitRanges(const SplineWall &wall, const QString &density, QString *why)
{
    QVector<FitRange> out;
    for (int k = 0; k < wall.intervals().size(); ++k) {
        const Interval &interval = wall.intervals()[k];
        // One profile evaluation per s serves every coefficient.
        QHash<quint64, QVector<double>> cache;
        auto at = [&](double value) {
            quint64 key = 0;
            std::memcpy(&key, &value, sizeof key);
            auto found = cache.constFind(key);
            if (found == cache.cend())
                found = cache.insert(key, wall.values(k, value));
            return found.value();
        };
        // Each pending stretch is (lo, hi, depth); halves share their middle exactly.
        QVector<std::tuple<double, double, int>> pending = {{interval.lo, interval.hi, 0}};
        while (!pending.isEmpty()) {
            const auto next = pending.takeFirst();
            const int depth = std::get<2>(next);
            FitRange range;
            range.lo = std::get<0>(next);
            range.hi = std::get<1>(next);
            int failed = -1;
            for (int j = 0; j < wall.coefficients().size() && failed < 0; ++j) {
                const auto fit = chebyshevFit([&](double value) { return at(value)[j]; }, range.lo, range.hi);
                if (fit)
                    range.fits << *fit;
                else
                    failed = j;
            }
            if (failed < 0) {
                out << range;
                continue;
            }
            if (depth < kMaxHalvings) {
                const double middle = range.lo + 0.5 * (range.hi - range.lo);
                pending.prepend({middle, range.hi, depth + 1});
                pending.prepend({range.lo, middle, depth + 1});
                continue;
            }
            const Coefficient &c = wall.coefficients()[failed];
            const QString which = c.integrated ? QString("A") : QString("B mode %1 %2").arg(c.mode).arg(c.sine ? "sin" : "cos");
            *why = QString("spline wall: the %1 field's %2 coefficient on s in [%3, %4] (profile piece %5) does not fit a polynomial "
                           "of degree <= 16 to 1e-10 relative, even with the piece split into %6 parts")
                       .arg(density, which, number(range.lo), number(range.hi))
                       .arg(interval.piece + 1)
                       .arg(1 << kMaxHalvings);
            return std::nullopt;
        }
    }
    return out;
}

QString dotText(const Vec3 &v, const QStringList &coords)
{
    return "(" + number(v.x) + "*" + coords[0] + "+" + number(v.y) + "*" + coords[1] + "+" + number(v.z) + "*" + coords[2] + ")";
}

// Horner text in u whose coefficients are polynomials in the gravity variables.
QString hornerText(const QVector<Poly> &coefficients, const QString &u, const QStringList &gravityNames)
{
    if (coefficients.isEmpty())
        return "0";
    QString text = "(" + coefficients.last().text(gravityNames) + ")";
    for (int d = coefficients.size() - 2; d >= 0; --d)
        text = "(" + coefficients[d].text(gravityNames) + ")+" + u + "*(" + text + ")";
    return text;
}
}

static std::optional<FieldText> splineComponent(Density d, const RevolvedProfile &profile, const RevolutionFrame &f,
                                               const Vec3 &g, bool runtimeGravity, QStringList *errors, Vec3 centre = {}, const QStringList &names = {"gx", "gy", "gz"})
{
    auto fail = [errors](const QString &why) -> std::optional<FieldText> {
        if (errors)
            *errors << why;
        return std::nullopt;
    };
    if (!profile.monotoneInS())
        return fail("spline wall: the profile turns back in s over the wetted range, so its radius is not a function of s");
    const auto range = profile.wettedRange();
    const double scale = std::max({1.0, std::fabs(range.first), std::fabs(range.second)});
    QVector<Interval> intervals;
    for (int i = 0; i < profile.pieceCount(); ++i) {
        const ProfileSegment &segment = profile.piece(i);
        const int count = segment.kind == EntityKind::Spline ? std::max(1, int(segment.ctrl.size() / 4)) : 1;
        for (int k = 0; k < count; ++k) {
            const double ta = double(k) / count;
            const double tb = double(k + 1) / count;
            const double sa = profile.s(i, ta);
            const double sb = profile.s(i, tb);
            if (std::fabs(sb - sa) <= 1e-12 * scale)
                return fail(QString("spline wall: profile piece %1 is perpendicular to the axis at s = %2, so its radius is not a function of s")
                                .arg(i + 1)
                                .arg(number(sa)));
            Interval interval;
            interval.piece = i;
            interval.tLo = sa < sb ? ta : tb;
            interval.tHi = sa < sb ? tb : ta;
            interval.lo = std::min(sa, sb);
            interval.hi = std::max(sa, sb);
            intervals << interval;
        }
    }
    std::sort(intervals.begin(), intervals.end(), [](const Interval &x, const Interval &y) { return x.lo < y.lo; });

    // Design section 8 with f general: J = f sqrt(1 + f'^2), f f' = F F'.
    const int n = kVars;
    const Poly s = Poly::var(n, kS);
    const Poly F = Poly::var(n, kF);
    const Poly slope = Poly::var(n, kSlope);
    const Poly arc = Poly::var(n, kArc);
    const Poly G = Poly::var(n, kGravity);
    const Poly ga = Poly::var(n, kGravity + 1);
    const Poly g1 = Poly::var(n, kGravity + 2);
    const Poly g2 = Poly::var(n, kGravity + 3);
    const double sigma = f.liquidOutside ? -1 : 1;
    const double o = -sigma;
    const TrigPoly radial = TrigPoly::cosPhi(n) * g1 + TrigPoly::sinPhi(n) * g2;
    const Poly ffprime = F * slope;
    TrigPoly density = TrigPoly::constant(F * arc);
    if (d == Density::Content)
        density = TrigPoly::constant((F * F - s * ffprime) * (sigma / 3));
    if (d == Density::Gravity || d == Density::GravityGradient) {
        const TrigPoly height = TrigPoly::constant(G + s * ga) + radial * F;
        const TrigPoly normal = radial * F + TrigPoly::constant(ffprime * ga * (-1));
        // The same Fourier split integrates the cubic flux, with mode four.
        density = d == Density::Gravity ? height * height * normal * Poly::constant(n, -sigma / 2)
            : height * height * height * normal * Poly::constant(n, sigma);
    }
    QVector<Coefficient> coefficients;
    collect(density.mean() * o, true, 0, false, coefficients);
    const TrigPoly B = density.zeroMeanIntegral() * Poly::constant(n, -o);
    for (auto i = B.modes.cbegin(); i != B.modes.cend(); ++i) {
        collect(i.value().first, false, i.key(), false, coefficients);
        collect(i.value().second, false, i.key(), true, coefficients);
    }

    const double rhoLow = profile.rhoAtS(range.first).value_or(0);
    const double rhoHigh = profile.rhoAtS(range.second).value_or(0);
    const bool anchorHigh = rhoHigh <= 1e-9 * scale && rhoLow > 1e-9 * scale;
    const auto wall = std::make_shared<const SplineWall>(profile, intervals, coefficients, anchorHigh);

    QString why;
    const auto fitted = fitRanges(*wall, densityName(d), &why);
    if (!fitted)
        return fail(why);
    const QVector<FitRange> &ranges = *fitted;

    const QString c0[3] = {number(f.c0.x), number(f.c0.y), number(f.c0.z)};
    const QStringList y = {"(x-(" + c0[0] + "))", "(y-(" + c0[1] + "))", "(z-(" + c0[2] + "))"};
    const QString st = dotText(f.a, y);
    const QString fitSt = "((" + st + "<" + number(range.first) + ")?" + number(range.first)
        + ":((" + number(range.second) + "<" + st + ")?" + number(range.second) + ":" + st + "))";
    // rho^2 as |a x y|^2: never negative, and no cancellation between two
    // large squares far along the axis (Task 62a, I2: ERROR 1258 in the
    // engine). Within 1e-12 of the axis the field takes its axis value 0: the
    // anchored A vanishes there like rho^2, and an unanchored A is singular
    // on the axis, which a contact line on a wall of positive radius never
    // reaches unless the model has run away.
    // Group a negative coefficient so 2.70a does not see a decrement token.
    auto subtract=[](double v){return v<0?"-("+number(v)+")":"-"+number(v);};
    const QString ax[3] = {"(" + number(f.a.y) + "*" + y[2] + subtract(f.a.z) + "*" + y[1] + ")",
                           "(" + number(f.a.z) + "*" + y[0] + subtract(f.a.x) + "*" + y[2] + ")",
                           "(" + number(f.a.x) + "*" + y[1] + subtract(f.a.y) + "*" + y[0] + ")"};
    const QString r2 = "(" + ax[0] + "^2+" + ax[1] + "^2+" + ax[2] + "^2)";
    const QString nearAxis = "(" + r2 + "<" + number(kAxisGuard * scale * scale) + ")";
    const QString rt = "sqrt(" + r2 + ")";
    const QString C = "(" + nearAxis + "?1:(" + dotText(f.e1, y) + "/" + rt + "))";
    const QString S = "(" + nearAxis + "?0:(" + dotText(f.e2, y) + "/" + rt + "))";
    QStringList gravityNames = {"(" + number(dot(g, f.c0 - centre)) + ")", "(" + number(dot(g, f.a)) + ")",
                                "(" + number(dot(g, f.e1)) + ")", "(" + number(dot(g, f.e2)) + ")"};
    if (runtimeGravity) {
        const QStringList gs = names;
        gravityNames = {dotText(f.c0, gs), dotText(f.a, gs), dotText(f.e1, gs), dotText(f.e2, gs)};
    }
    if (d == Density::GravityGradient && runtimeGravity)
        gravityNames[0] = "(" + gravityNames[0] + "-(" + names[0] + "*gg_cx+" + names[1] + "*gg_cy+" + names[2] + "*gg_cz))";
    // One coefficient group (A, or one B mode and phase) as ?: over the intervals.
    auto groupText = [&](bool integrated, int mode, bool sine) {
        QStringList pieces;
        for (const FitRange &range : ranges) {
            QVector<Poly> horner;
            for (int j = 0; j < coefficients.size(); ++j) {
                const Coefficient &c = coefficients[j];
                if (c.integrated != integrated || c.mode != mode || c.sine != sine)
                    continue;
                const QVector<double> &cs = range.fits[j].coeffs;
                while (horner.size() < cs.size())
                    horner << Poly::zero(4);
                for (int e = 0; e < cs.size(); ++e) {
                    Poly term = Poly::zero(4);
                    term.terms[c.gravity] = cs[e];
                    horner[e] = horner[e] + term;
                }
            }
            // Every fit on a range shares its [lo, hi], so one substitution serves.
            pieces << hornerText(horner, "(" + range.fits.first().substitution(fitSt) + ")", gravityNames);
        }
        QString text = pieces.last();
        for (int k = ranges.size() - 2; k >= 0; --k)
            text = "((" + st + "<(" + number(ranges[k].hi) + "))?(" + pieces[k] + "):(" + text + "))";
        return text;
    };
    const QString A = groupText(true, 0, false);
    int topMode = 0;
    for (const auto &c : coefficients) {
        if (!c.integrated)
            topMode = std::max(topMode, c.mode);
    }
    QString bt = "0";
    QString cm = "1";
    QString sm = "0";
    for (int m = 1; m <= topMode; ++m) {
        const QString nextC = "(" + cm + "*" + C + "-" + sm + "*" + S + ")";
        const QString nextS = "(" + sm + "*" + C + "+" + cm + "*" + S + ")";
        cm = nextC;
        sm = nextS;
        bool hasCos = false;
        bool hasSin = false;
        for (const auto &c : coefficients) {
            if (!c.integrated && c.mode == m && !c.sine)
                hasCos = true;
            if (!c.integrated && c.mode == m && c.sine)
                hasSin = true;
        }
        if (hasCos)
            bt += "+(" + groupText(false, m, false) + ")*" + cm;
        if (hasSin)
            bt += "+(" + groupText(false, m, true) + ")*" + sm;
    }
    const double av[] = {f.a.x, f.a.y, f.a.z};
    FieldText result;
    for (int j = 0; j < 3; ++j) {
        result.c[j] = "(" + nearAxis + "?0:((" + A + ")*" + ax[j] + "/" + r2 + "))+(" + bt + ")*" + number(av[j]);
        result.p[j] = Poly::zero(3);
    }
    // curl(c0 x x)/6 = c0/3 supplies the translated content term.
    if (d == Density::Content) {
        result.c[0] += "+((" + c0[1] + ")*z-(" + c0[2] + ")*y)/6";
        result.c[1] += "+((" + c0[2] + ")*x-(" + c0[0] + ")*z)/6";
        result.c[2] += "+((" + c0[0] + ")*y-(" + c0[1] + ")*x)/6";
    }
    const QVector<double> gravityValues = {dot(g, f.c0 - centre), dot(g, f.a), dot(g, f.e1), dot(g, f.e2)};
    const double axisGuard = kAxisGuard * scale * scale;
    result.evaluate = [wall, f, d, gravityValues, range, axisGuard](const Vec3 &x) {
        const Vec3 yv = x - f.c0;
        const double sv = std::min(std::max(dot(f.a, yv), range.first), range.second);
        const Vec3 around = cross(f.a, yv);
        const double rho2 = dot(around, around);
        const bool nearAxis = rho2 < axisGuard;
        const double phi = nearAxis ? 0.0 : std::atan2(dot(f.e2, yv), dot(f.e1, yv));
        const QVector<double> values = wall->values(wall->intervalAt(sv), sv);
        double a = 0;
        double b = 0;
        for (int j = 0; j < values.size(); ++j) {
            const Coefficient &c = wall->coefficients()[j];
            double term = values[j];
            for (int k = 0; k < 4; ++k)
                term *= std::pow(gravityValues[k], c.gravity[k]);
            if (c.integrated)
                a += term;
            else
                b += term * (c.sine ? std::sin(c.mode * phi) : std::cos(c.mode * phi));
        }
        Vec3 w = f.a * b;
        if (!nearAxis)
            w = w + around * (a / rho2);
        if (d == Density::Content)
            w = w + cross(f.c0, x) * (1.0 / 6);
        return w;
    };
    return result;
}
std::optional<FieldText> splineRevolutionField(Density d, const RevolvedProfile &profile, const RevolutionFrame &f,
                                               const Vec3 &g, bool runtime, QStringList *errors, const GradientField &gg)
{
    if (d != Density::GravityGradient)
        return splineComponent(d, profile, f, g, runtime, errors);
    const auto radial = splineComponent(d, profile, f, gg.axis, runtime, errors, gg.centre, {"gg_ax", "gg_ay", "gg_az"});
    const auto normal = splineComponent(d, profile, f, gg.normal, runtime, errors, gg.centre, {"gg_nx", "gg_ny", "gg_nz"});
    if (!radial || !normal)
        return std::nullopt;
    FieldText result;
    for (int j = 0; j < 3; ++j) {
        result.p[j] = Poly::zero(3);
        result.c[j] = "(" + (runtime ? QString("-gg_k") : number(-gg.coefficient)) + ")*(" + radial->c[j]
            + ")+(" + (runtime ? QString("gg_t/6") : number(gg.tidal / 6)) + ")*(" + normal->c[j] + ")";
    }
    result.evaluate = [radial, normal, gg](const Vec3 &x) {
        return radial->evaluate(x) * (-gg.coefficient) + normal->evaluate(x) * (gg.tidal / 6);
    };
    return result;
}

}
