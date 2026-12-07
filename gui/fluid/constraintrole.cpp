#include "constraintrole.h"
#include "vecmath.h"
#include "wallrepresentation.h"
#include <QStringList>
#include <algorithm>
#include <cmath>
#include <limits>
namespace Fluid {
namespace {
QString number(double value)
{
    return QString::number(value, 'g', 17);
}
}

namespace {
struct ChartLoop { QVector<ChartPoint> p; int wrapU = 0, wrapV = 0; };   // unwrapped, closed (last = first + wrap)
bool periodicV(const Surface &s) { return s.type == SurfaceType::Torus; }
ChartLoop unwrap(const Surface &s, const Loop &loop)
{
    ChartLoop out;
    if (loop.points.isEmpty())
        return out;
    for (int i = 0; i <= loop.points.size(); ++i) {
        auto c = surfaceChart(s, loop.points[i % loop.points.size()]);
        if (!out.p.isEmpty()) {
            const auto &prev = out.p.last();
            if (s.type != SurfaceType::Plane)
                c.u += 2 * M_PI * std::round((prev.u - c.u) / (2 * M_PI));
            if (periodicV(s))
                c.v += 2 * M_PI * std::round((prev.v - c.v) / (2 * M_PI));
        }
        out.p << c;
    }
    out.wrapU = int(std::lround((out.p.last().u - out.p.first().u) / (2 * M_PI)));
    out.wrapV = periodicV(s) ? int(std::lround((out.p.last().v - out.p.first().v) / (2 * M_PI))) : 0;
    return out;
}
// The nearest loop crossing above (+v) the point on the line u = u0 decides:
// a boundary run in -u has the face below it (inside), in +u above it.
bool insideCurved(Vec3 p, const Face &face)
{
    const auto &s = face.surface;
    const auto c = surfaceChart(s, p);
    double nearest = std::numeric_limits<double>::infinity();
    bool inside = false;
    int wrap = 0;
    for (const auto &loop : face.loops) {
        const auto chart = unwrap(s, loop);
        wrap += chart.wrapU;
        for (int i = 0; i + 1 < chart.p.size(); ++i) {
            const auto a = chart.p[i], b = chart.p[i + 1];
            if (a.u == b.u)
                continue;
            const double base = c.u + 2 * M_PI * std::round((a.u - c.u) / (2 * M_PI));
            for (int m = -1; m <= 1; ++m) {
                const double u = base + 2 * M_PI * m;
                if (!((a.u <= u && u < b.u) || (b.u <= u && u < a.u)))
                    continue;
                const double v = a.v + (u - a.u) / (b.u - a.u) * (b.v - a.v);
                double above = v - c.v;
                if (periodicV(s))
                    above = std::fmod(std::fmod(above, 2 * M_PI) + 2 * M_PI, 2 * M_PI);
                if (above <= 0 || above >= nearest)
                    continue;
                nearest = above;
                inside = b.u < a.u;
            }
        }
    }
    return std::isfinite(nearest) ? inside : wrap > 0;
}
}

bool hasChart(SurfaceType t)
{
    return t == SurfaceType::Plane || t == SurfaceType::Cylinder || t == SurfaceType::Cone || t == SurfaceType::Sphere
        || t == SurfaceType::Torus;
}

ChartPoint surfaceChart(const Surface &s, Vec3 p)
{
    const auto fr = frame(s.point, s.axis);
    const Vec3 y = p - s.point;
    if (s.type == SurfaceType::Plane)
        return {dot(y, fr.eu), dot(y, fr.ev)};
    const double along = dot(y, fr.n), x = dot(y, fr.eu), z = dot(y, fr.ev);
    const double u = std::atan2(z, x);
    if (s.type == SurfaceType::Torus)
        return {u, std::atan2(along, std::hypot(x, z) - s.radius)};
    return {u, along};
}

Vec3 chartPoint(const Surface &s, ChartPoint c)
{
    const auto fr = frame(s.point, s.axis);
    if (s.type == SurfaceType::Plane)
        return s.point + fr.eu * c.u + fr.ev * c.v;
    const Vec3 radial = fr.eu * std::cos(c.u) + fr.ev * std::sin(c.u);
    double rho = s.radius, along = c.v;
    if (s.type == SurfaceType::Cone)
        rho = s.k * (c.v - s.s0);
    else if (s.type == SurfaceType::Sphere)
        rho = std::sqrt(std::max(0.0, s.radius * s.radius - c.v * c.v));
    else if (s.type == SurfaceType::Torus) {
        rho = s.radius + s.minor * std::cos(c.v);
        along = s.minor * std::sin(c.v);
    }
    return s.point + radial * rho + fr.n * along;
}

int loopOrientation(const Surface &s, const QVector<Loop> &loops)
{
    if (loops.isEmpty())
        return 0;
    if (s.type == SurfaceType::Plane) {
        Vec3 newell;
        const auto &p = loops.first().points;
        for (int i = 0; i < p.size(); ++i)
            newell = newell + cross(p[i], p[(i + 1) % p.size()]);
        const double d = dot(newell, s.axis);
        return d > 0 ? 1 : d < 0 ? -1 : 0;
    }
    double areaV = 0, areaU = 0;   // -loop integral of v du, loop integral of u dv
    int wrapU = 0, wrapV = 0;
    for (const auto &loop : loops) {
        const auto c = unwrap(s, loop);
        wrapU += c.wrapU;
        wrapV += c.wrapV;
        for (int i = 0; i + 1 < c.p.size(); ++i) {
            areaV -= 0.5 * (c.p[i].v + c.p[i + 1].v) * (c.p[i + 1].u - c.p[i].u);
            areaU += 0.5 * (c.p[i].u + c.p[i + 1].u) * (c.p[i + 1].v - c.p[i].v);
        }
    }
    const auto sign = [](double x) { return x > 0 ? 1 : x < 0 ? -1 : 0; };
    const auto smaller = [](double plus, double minus) { return plus <= minus ? 1 : -1; };
    if (s.type == SurfaceType::Sphere && wrapU != 0) {
        const double pole = 2 * M_PI * s.radius * std::abs(wrapU);
        return smaller(areaV + pole, -areaV + pole);
    }
    if (s.type == SurfaceType::Cone && wrapU != 0)
        return sign(areaV + 2 * M_PI * s.s0 * wrapU);
    if (s.type == SurfaceType::Torus && (wrapU != 0 || wrapV != 0)) {
        const double whole = 4 * M_PI * M_PI, a = wrapU != 0 ? areaV : areaU;
        const auto wrapArea = [&](double x) { return std::fmod(std::fmod(x, whole) + whole, whole); };
        return smaller(wrapArea(a), wrapArea(-a));
    }
    return sign(areaV);
}

QVector<std::array<Vec3, 3>> chartTriangles(const Face &face, int columns, int rows)
{
    QVector<std::array<Vec3, 3>> out;
    const auto &s = face.surface;
    if (!hasChart(s.type) || s.type == SurfaceType::Plane || face.loops.isEmpty())
        return out;
    double u0 = 1e300, u1 = -1e300, v0 = 1e300, v1 = -1e300;
    int wrapU = 0, wrapV = 0;
    bool anyWrapU = false, anyWrapV = false;
    for (const auto &loop : face.loops) {
        auto c = unwrap(s, loop);
        wrapU += c.wrapU;
        wrapV += c.wrapV;
        anyWrapU |= c.wrapU != 0;
        anyWrapV |= c.wrapV != 0;
        const double shift = 2 * M_PI * std::round(c.p.value(0).u / (2 * M_PI));
        for (const auto &p : c.p) {
            u0 = std::min(u0, p.u - shift);
            u1 = std::max(u1, p.u - shift);
            v0 = std::min(v0, p.v);
            v1 = std::max(v1, p.v);
        }
    }
    if (anyWrapU) {
        u0 = -M_PI;
        u1 = M_PI;
    }
    if (anyWrapV) {
        v0 = -M_PI;
        v1 = M_PI;
    }
    if (s.type == SurfaceType::Sphere && wrapU != 0) {
        const bool top = loopOrientation(s, face.loops) * wrapU > 0;
        (top ? v1 : v0) = top ? s.radius : -s.radius;
    }
    if (s.type == SurfaceType::Cone && wrapU != 0)
        v0 = std::min(v0, s.s0), v1 = std::max(v1, s.s0);
    if (!(u1 > u0) || !(v1 > v0))
        return out;
    Face oriented = face;
    // The containment rule reads loops about the surface's own normal.
    if (loopOrientation(s, face.loops) < 0)
        for (auto &l : oriented.loops)
            std::reverse(l.points.begin(), l.points.end());
    for (int i = 0; i < columns; ++i)
        for (int j = 0; j < rows; ++j) {
            const double ua = u0 + (u1 - u0) * i / columns, ub = u0 + (u1 - u0) * (i + 1) / columns;
            const double va = v0 + (v1 - v0) * j / rows, vb = v0 + (v1 - v0) * (j + 1) / rows;
            if (!insideCurved(chartPoint(s, {(ua + ub) / 2, (va + vb) / 2}), oriented))
                continue;
            const Vec3 a = chartPoint(s, {ua, va}), b = chartPoint(s, {ub, va}), c = chartPoint(s, {ub, vb}), d = chartPoint(s, {ua, vb});
            out.append({a, b, c});
            out.append({a, c, d});
        }
    return out;
}

bool insideFace(Vec3 p, const Face &wall, double tolerance)
{
    if (wall.surface.type != SurfaceType::Plane && hasChart(wall.surface.type)) {
        for (const auto &loop : wall.loops)
            for (int i = 0; i < loop.points.size(); ++i) {
                const Vec3 a = loop.points[i], delta = loop.points[(i + 1) % loop.points.size()] - a, r = p - a;
                const double t = dot(delta, delta) > 0 ? dot(r, delta) / dot(delta, delta) : 0;
                if (t >= 0 && t <= 1 && norm(r - delta * t) <= tolerance)
                    return true;
            }
        Face oriented = wall;
        if (loopOrientation(wall.surface, wall.loops) < 0)
            for (auto &l : oriented.loops)
                std::reverse(l.points.begin(), l.points.end());
        return insideCurved(p, oriented);
    }
    const auto fr = frame(wall.surface.point, wall.outward);
    const double x = dot(p - fr.origin, fr.eu);
    const double y = dot(p - fr.origin, fr.ev);
    bool contained = false;
    for (const auto &loop : wall.loops) {
        bool in = false;
        // A full circle loop is the polygon sample of an exact circle (D-171).
        // Compare with the circle itself, so a coincident face sampled at
        // other angles is not outside by the chord sagitta.
        if (loop.points.size() >= 8 && loop.curveKind.size() == loop.points.size()
            && std::all_of(loop.curveKind.cbegin(), loop.curveKind.cend(), [](int k) { return k == 1; })) {
            double cx = 0;
            double cy = 0;
            double radius = 0;
            for (auto q : loop.points) {
                cx += dot(q - fr.origin, fr.eu);
                cy += dot(q - fr.origin, fr.ev);
            }
            cx /= loop.points.size();
            cy /= loop.points.size();
            for (auto q : loop.points)
                radius += std::hypot(dot(q - fr.origin, fr.eu) - cx, dot(q - fr.origin, fr.ev) - cy);
            radius /= loop.points.size();
            const double distance = std::hypot(x - cx, y - cy);
            if (std::fabs(distance - radius) <= tolerance)
                return true;
            contained ^= distance < radius;
            continue;
        }
        for (int i = 0, j = int(loop.points.size()) - 1; i < loop.points.size(); j = i++) {
            const auto a = loop.points[i] - fr.origin;
            const auto b = loop.points[j] - fr.origin;
            const double ax = dot(a, fr.eu);
            const double ay = dot(a, fr.ev);
            const double bx = dot(b, fr.eu);
            const double by = dot(b, fr.ev);
            const Vec3 delta = loop.points[j] - loop.points[i];
            const Vec3 r = p - loop.points[i];
            const double t = dot(r, delta) / dot(delta, delta);
            if (t >= 0 && t <= 1 && norm(r - delta * t) <= tolerance)
                return true;
            if ((ay > y) != (by > y) && x < (bx - ax) * (y - ay) / (by - ay) + ax)
                in = !in;
        }
        contained ^= in;
    }
    return contained;
}

bool onFaceSurface(Vec3 p, const Face &face, double tolerance)
{
    const auto y = p - face.surface.point;
    const auto &s = face.surface;
    if (s.type == SurfaceType::Plane)
        return std::fabs(dot(y, s.axis)) <= tolerance;
    if (s.type == SurfaceType::Sphere)
        return std::fabs(norm(y) - s.radius) <= tolerance;
    const double axial = dot(y, s.axis);
    const double radius = norm(y - s.axis * axial);
    if (s.type == SurfaceType::Revolved)
        return s.profile && profileResidual(*s.profile, axial, radius) <= tolerance;
    if (s.type == SurfaceType::Torus)   // D-259: Patch tori
        return std::fabs(std::hypot(radius - s.radius, axial) - s.minor) <= tolerance;
    return std::fabs(radius - (s.type == SurfaceType::Cone ? s.k * (axial - s.s0) : s.radius)) <= tolerance;
}

bool onConstraintFace(Vec3 point, const Face &face, double tolerance)
{
    if (!onFaceSurface(point, face, tolerance))
        return false;
    return face.surface.type != SurfaceType::Plane || insideFace(point, face, tolerance);
}

bool constraintApplies(const Feature &constraint, const Id &target)
{
    const auto text = constraint.dims.value("applies_to").trimmed();
    if (text.isEmpty())
        return true;
    for (const auto &item : text.split(',', Qt::SkipEmptyParts)) {
        if (item.trimmed() == target)
            return true;
    }
    return false;
}

bool appliesToTarget(const Feature &feature)
{
    return feature.role == Role::Liquid || feature.role == Role::Gas || feature.role == Role::Film;
}

QStringList appliesToErrors(const FluidDesign &d)
{
    QStringList errors;
    for (const auto &constraint : d.features) {
        if (constraint.suppressed || constraint.role != Role::Constraint)
            continue;
        for (const auto &item : constraint.dims.value("applies_to").split(',', Qt::SkipEmptyParts)) {
            const auto id = item.trimmed();
            const auto target = d.feature(id);
            if (target && appliesToTarget(*target))
                continue;
            errors.append("Constraint " + constraint.name + " applies to \"" + id
                + "\", which is not a liquid, gas or film feature");
        }
    }
    return errors;
}

std::optional<QString> resolveAppliesTo(const FluidDesign &d, const QString &names, QString *why)
{
    QStringList ids;
    for (const auto &token : names.split(',', Qt::SkipEmptyParts)) {
        const auto name = token.trimmed();
        if (name.isEmpty())
            continue;
        Id id;
        for (const auto &candidate : d.features) {
            if (candidate.name == name && appliesToTarget(candidate))
                id = candidate.id;
        }
        if (id.isEmpty()) {
            if (why)
                *why = "\"" + name + "\" is not the name of a liquid, gas or film feature";
            return std::nullopt;
        }
        if (!ids.contains(id))
            ids << id;
    }
    return ids.join(",");
}

void stripAppliesTo(FluidDesign &d, const Id &deleted)
{
    for (auto &feature : d.features) {
        if (feature.role != Role::Constraint || !feature.dims.contains("applies_to"))
            continue;
        QStringList kept;
        bool removed = false;
        for (const auto &item : feature.dims.value("applies_to").split(',', Qt::SkipEmptyParts)) {
            if (item.trimmed() == deleted)
                removed = true;
            else
                kept << item.trimmed();
        }
        if (!removed)
            continue;
        if (kept.isEmpty()) {
            feature.dims.remove("applies_to");
            feature.suppressed = true;
        } else {
            feature.dims["applies_to"] = kept.join(",");
        }
    }
}

QVector<QString> constraintIntegrand(const Feature &constraint, const QString &prefix, QStringList *errors)
{
    QVector<QString> components;
    bool any = false;
    for (int j = 1; j <= 3; ++j) {
        const auto text = constraint.dims.value(prefix + QString::number(j)).trimmed();
        any |= !text.isEmpty();
        components.append(text.isEmpty() ? QString("0") : text);
    }
    if (!any)
        return {};
    for (const auto &text : components) {
        if (text.contains(';') || text.contains('\n')) {
            if (errors)
                errors->append(constraint.name + ": integrand " + prefix + " must be one expression per component");
            return {};
        }
    }
    return components;
}

std::optional<QString> constraintFormula(const Face &face, const QString &representation, double lengthUnit, QStringList *errors)
{
    auto fail = [&](const QString &why) -> std::optional<QString> {
        if (errors)
            errors->append(why);
        return {};
    };
    const auto &surface = face.surface;
    const double scale = 1 / lengthUnit;
    if (surface.type == SurfaceType::Plane) {
        const auto n = face.outward;
        const auto origin = surface.point * scale;
        return number(n.x) + "*x+" + number(n.y) + "*y+" + number(n.z) + "*z=" + number(dot(n, origin));
    }
    if (surface.type == SurfaceType::Torus || surface.type == SurfaceType::Freeform)
        return fail("a Constraint cannot use a torus or freeform face");
    const bool revolved = surface.type == SurfaceType::Revolved;
    QString chosen = representation;
    if (chosen == "auto")
        chosen = revolved ? "levelset" : "exact";
    if (chosen == "exact" && revolved)
        return fail("Exact constraint representation requires an analytic surface");
    const auto basis = frame(surface.point * scale, surface.axis);
    RevolutionFrame r{basis.origin, basis.n, basis.eu, basis.ev, surface.type, surface.radius * scale, surface.k, surface.s0 * scale, true};
    if (chosen == "levelset") {
        const auto profile = wallProfile(face, scale, errors);
        if (!profile)
            return {};
        if (!profile->monotoneInS())
            return fail("Level-set constraint profile is not single-valued in s");
        const QString radius = profileRadiusText(*profile, axialText(r), errors);
        return radialText(r) + "-(" + radius + ")=0";
    }
    const Poly x = Poly::var(3, 0) - Poly::constant(3, r.c0.x);
    const Poly y = Poly::var(3, 1) - Poly::constant(3, r.c0.y);
    const Poly z = Poly::var(3, 2) - Poly::constant(3, r.c0.z);
    auto lhs = x * x + y * y + z * z;
    if (r.type != SurfaceType::Sphere) {
        auto axial = x * r.a.x + y * r.a.y + z * r.a.z;
        lhs = lhs - axial * axial;
        if (r.type == SurfaceType::Cone) {
            auto q = axial - Poly::constant(3, r.s0);
            lhs = lhs - q * q * (r.k * r.k);
        }
    }
    return lhs.text({"x", "y", "z"}) + "=" + number(r.type == SurfaceType::Cone ? 0 : r.R * r.R);
}
}
