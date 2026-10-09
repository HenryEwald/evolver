#include "constraintrole.h"
#include "vecmath.h"
#include "wallrepresentation.h"
#include <QStringList>
namespace Fluid {
namespace {
QString number(double value)
{
    return QString::number(value, 'g', 17);
}
}

bool insideFace(Vec3 p, const Face &wall, double tolerance)
{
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
