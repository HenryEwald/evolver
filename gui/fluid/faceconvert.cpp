#include "faceconvert.h"
#include "units.h"
#include "vecmath.h"
#include "../authoring/generatedauthorids.h"
#include <algorithm>
#include <cmath>
namespace Fluid {
namespace {
QString num(double x) { return QString::number(x, 'g', 17); }
Vec3Expr expr(const Vec3 &p, double perUnit) { return {num(p.x / perUnit), num(p.y / perUnit), num(p.z / perUnit)}; }
// Newell normal of a closed loop.
Vec3 loopNormal(const QVector<Vec3> &l)
{
    Vec3 n;
    for (int i = 0; i < l.size(); ++i) {
        const Vec3 &a = l[i], &b = l[(i + 1) % l.size()];
        n = n + Vec3{(a.y - b.y) * (a.z + b.z), (a.z - b.z) * (a.x + b.x), (a.x - b.x) * (a.y + b.y)};
    }
    return norm(n) > 0 ? unit(n) : Vec3{0, 0, 1};
}
Vec3 centroid(const QVector<Vec3> &l)
{
    Vec3 c;
    for (const auto &p : l)
        c = c + p;
    return l.isEmpty() ? c : c * (1.0 / l.size());
}
// Largest component positive, so a converted axis and a primitive's axis agree.
Vec3 canonical(Vec3 a)
{
    const double lead = std::fabs(a.x) >= std::max(std::fabs(a.y), std::fabs(a.z)) ? a.x : std::fabs(a.y) >= std::fabs(a.z) ? a.y : a.z;
    return lead < 0 ? a * -1 : a;
}
QString uniqueName(const FluidDesign &d, const QString &base, int i)
{
    QString name = i == 0 ? base : base + "_" + QString::number(i);
    QStringList taken;
    for (const auto &f : d.features) taken << f.name;
    for (const auto &p : d.planes) taken << p.name;
    for (const auto &a : d.axes) taken << a.name;
    for (int k = 1; taken.contains(name); ++k)
        name = base + "_" + QString::number(i + k);
    return name;
}
// Axis-angle of the rotation taking x, y, z to e1, e2, e3 (right-handed).
std::pair<Vec3, double> axisAngle(const Vec3 &e1, const Vec3 &e2, const Vec3 &e3)
{
    const double R[3][3] = {{e1.x, e2.x, e3.x}, {e1.y, e2.y, e3.y}, {e1.z, e2.z, e3.z}};
    const double c = std::clamp((R[0][0] + R[1][1] + R[2][2] - 1) / 2, -1.0, 1.0);
    const double angle = std::acos(c);
    if (angle < 1e-12)
        return {{0, 0, 1}, 0};
    Vec3 axis{R[2][1] - R[1][2], R[0][2] - R[2][0], R[1][0] - R[0][1]};
    if (norm(axis) > 1e-9)
        return {unit(axis), angle};
    // Half turn: the axis is the column of R + I with the largest norm.
    Vec3 best;
    for (int j = 0; j < 3; ++j) {
        Vec3 col{R[0][j] + (j == 0), R[1][j] + (j == 1), R[2][j] + (j == 2)};
        if (norm(col) > norm(best))
            best = col;
    }
    return {unit(best), angle};
}
// Corners of a planar loop: points where the direction turns by more than 5 degrees.
QVector<Vec3> corners(const QVector<Vec3> &l)
{
    QVector<Vec3> out;
    const int n = l.size();
    for (int i = 0; i < n; ++i) {
        const Vec3 a = l[(i + n - 1) % n], b = l[i], c = l[(i + 1) % n];
        if (norm(b - a) == 0 || norm(c - b) == 0)
            continue;
        if (dot(unit(b - a), unit(c - b)) < std::cos(5 * M_PI / 180))
            out << b;
    }
    return out;
}
}

QStringList convertTargetNames()
{
    return {"Wall (exact surface)", "Constraint", "Pinned edge (rim)", "Plate obstacle", "Construction plane", "Construction axis"};
}

std::optional<ConvertTarget> convertTarget(const QString &name)
{
    const int i = convertTargetNames().indexOf(name);
    if (i < 0)
        return std::nullopt;
    return ConvertTarget(i);
}

Feature patchFromFace(const SourceFace &source, double perUnit, Role role, const QString &name)
{
    Feature f;
    f.id = Authoring::newAuthorId();
    f.name = name;
    f.kind = FeatureKind::Patch;
    f.role = role;
    Surface s = source.face.surface;
    const char *kinds[] = {"plane", "cylinder", "sphere", "cone", "torus"};
    const int index = s.type == SurfaceType::Plane ? 0 : s.type == SurfaceType::Cylinder ? 1 : s.type == SurfaceType::Sphere ? 2
                    : s.type == SurfaceType::Cone ? 3 : 4;
    f.dims["surface"] = kinds[index];
    const auto &loops = source.face.loops;
    if (s.type == SurfaceType::Cylinder || s.type == SurfaceType::Torus)
        s.axis = canonical(s.axis);
    if (s.type == SurfaceType::Sphere && !loops.isEmpty()) {
        // A cap's axis is its rim's normal, pointing from the rim to the cap.
        s.axis = loopNormal(loops[0].points);
        if (dot(source.sample - centroid(loops[0].points), s.axis) < 0)
            s.axis = s.axis * -1;
    }
    // Fitted axes and axis points carry the mesh's round-off; components below
    // 1e-7 (relative to the face's size for points) are snapped to 0, so a
    // wall on a coordinate axis meets primitives there exactly.
    double size = std::max({s.radius, s.minor, 1e-12});
    for (const auto &l : loops)
        for (const auto &p : l.points)
            size = std::max(size, norm(p - s.point));
    const auto snap = [](double v, double limit) { return std::fabs(v) < limit ? 0.0 : v; };
    s.axis = unit(Vec3{snap(s.axis.x, 1e-7), snap(s.axis.y, 1e-7), snap(s.axis.z, 1e-7)});
    if (s.type == SurfaceType::Cylinder)
        s.point = s.point - s.axis * dot(s.point, s.axis);
    if (s.type == SurfaceType::Plane)
        s.point = s.axis * dot(s.point, s.axis);
    s.point = {snap(s.point.x, 1e-7 * size), snap(s.point.y, 1e-7 * size), snap(s.point.z, 1e-7 * size)};
    const auto put = [&](const char *key, double v) { f.dims[key] = num(v); };
    put("px", s.point.x / perUnit);
    put("py", s.point.y / perUnit);
    put("pz", s.point.z / perUnit);
    put("ax", s.axis.x);
    put("ay", s.axis.y);
    put("az", s.axis.z);
    if (s.type == SurfaceType::Cylinder || s.type == SurfaceType::Sphere || s.type == SurfaceType::Torus)
        put("radius", s.radius / perUnit);
    if (s.type == SurfaceType::Torus)
        put("minor", s.minor / perUnit);
    if (s.type == SurfaceType::Cone) {
        put("k", s.k);
        put("s0", s.s0 / perUnit);
    }
    const int count = role == Role::PinnedEdge ? std::min<int>(1, loops.size()) : loops.size();
    for (int l = 0; l < count; ++l) {
        const auto &loop = loops[l];
        // A loop that is a circle is snapped onto it and stored as arcs.
        const Vec3 axis = s.type == SurfaceType::Plane || s.type == SurfaceType::Cylinder ? s.axis : loopNormal(loop.points);
        const Vec3 centre = centroid(loop.points);
        double radius = 0, spread = 0;
        for (const auto &p : loop.points) {
            const Vec3 y = p - centre;
            radius += norm(y - axis * dot(y, axis));
        }
        radius /= std::max<qsizetype>(1, loop.points.size());
        for (const auto &p : loop.points) {
            const Vec3 y = p - centre;
            spread = std::max({spread, std::fabs(norm(y - axis * dot(y, axis)) - radius), std::fabs(dot(y, axis))});
        }
        const bool circle = loop.points.size() >= 8 && spread <= 1e-9 * std::max(radius, 1e-12);
        PatchLoop out;
        for (const auto &p : loop.points) {
            Vec3 q = p;
            if (circle) {
                const Vec3 y = p - centre;
                q = centre + unit(y - axis * dot(y, axis)) * radius;
            }
            out.points << expr(q, perUnit);
            out.kinds << (circle ? 1 : 0);
        }
        if ((role == Role::Wall || role == Role::Constraint) && !source.fluidAlongNormal) {
            // The patch's outward side follows its loops; face it into the fluid.
            std::reverse(out.points.begin(), out.points.end());
            std::reverse(out.kinds.begin(), out.kinds.end());
        }
        f.loops << out;
    }
    return f;
}

std::optional<FluidDesign> convertFaces(const FluidDesign &before, const Id &reference, const QVector<SourceFace> &faces, ConvertTarget target,
                                        const QString &name, const QString &contactAngle, QString *why)
{
    const auto refuse = [&](const QString &text) -> std::optional<FluidDesign> { if (why) *why = text; return std::nullopt; };
    if (faces.isEmpty())
        return refuse("Select one or more faces to convert.");
    for (const auto &f : faces)
        if (f.freeform || f.face.surface.type == SurfaceType::Freeform)
            return refuse(QString("Face %1 has no exact surface; use Fit as... first.").arg(f.index + 1));
    const QString base = name.trimmed().isEmpty() ? QString("Face") : name.trimmed();
    const double perUnit = toSI(Quantity::Length, effectiveUnits(before.units).length, 1);
    auto after = before;
    const auto link = [&](Feature &f, const SourceFace &s) { f.link = {reference, QString::number(s.index), s.key}; };
    switch (target) {
    case ConvertTarget::Wall:
    case ConvertTarget::Constraint:
    case ConvertTarget::PinnedEdge: {
        const Role role = target == ConvertTarget::Wall ? Role::Wall : target == ConvertTarget::Constraint ? Role::Constraint : Role::PinnedEdge;
        bool angle = false;
        if (!contactAngle.trimmed().isEmpty()) {
            bool ok = false;
            const double degrees = contactAngle.trimmed().toDouble(&ok);
            if (!ok || !(degrees > 0 && degrees < 180))
                return refuse("Contact angle must be a number of degrees strictly between 0 and 180.");
            angle = role == Role::Wall;
        }
        for (int i = 0; i < faces.size(); ++i) {
            auto f = patchFromFace(faces[i], perUnit, role, uniqueName(after, base, i));
            link(f, faces[i]);
            after.features << f;
            if (angle)
                for (const auto &fluid : after.fluids)
                    if (!fluid.ambient)
                        after.angles << ContactAngle{fluid.id, f.id, contactAngle.trimmed()};
        }
        break;
    }
    case ConvertTarget::PlateObstacle: {
        if (faces.size() != 2 || faces[0].face.surface.type != SurfaceType::Plane || faces[1].face.surface.type != SurfaceType::Plane)
            return refuse("A plate needs two parallel plane faces (its two sides).");
        const auto &a = faces[0].face, &b = faces[1].face;
        const Vec3 na = unit(a.surface.axis), nb = unit(b.surface.axis);
        if (std::fabs(std::fabs(dot(na, nb)) - 1) > 1e-6)
            return refuse("The two plane faces are not parallel.");
        const double thickness = std::fabs(dot(b.surface.point - a.surface.point, na));
        if (!(thickness > 0))
            return refuse("The two plane faces lie on the same plane.");
        if (a.loops.isEmpty())
            return refuse("The plate face has no outline.");
        const auto c = corners(a.loops[0].points);
        if (c.size() != 4)
            return refuse("The plate outline is not a rectangle.");
        const Vec3 u = c[1] - c[0], v = c[3] - c[0];
        if (std::fabs(dot(unit(u), unit(v))) > 1e-6 || norm(c[2] - c[1] - v) > 1e-6 * norm(u))
            return refuse("The plate outline is not a rectangle.");
        // Local x, y along the sides; local z from side b to side a, so the
        // plate (local z from -thickness to 0) fills the gap below face a.
        Vec3 e3 = dot(a.surface.point - b.surface.point, na) > 0 ? na : na * -1;
        Vec3 e1 = unit(u), e2 = cross(e3, e1);
        if (dot(e2, v) < 0) {
            e1 = unit(v);
            e2 = cross(e3, e1);
        }
        const double width = std::fabs(dot(c[1] - c[0], e1)) + std::fabs(dot(c[3] - c[0], e1));
        const double depth = std::fabs(dot(c[1] - c[0], e2)) + std::fabs(dot(c[3] - c[0], e2));
        const Vec3 centre = (c[0] + c[1] + c[2] + c[3]) * 0.25;
        const Vec3 top = centre - e3 * dot(centre - a.surface.point, e3);
        const auto [axis, angle] = axisAngle(e1, e2, e3);
        Feature f;
        f.id = Authoring::newAuthorId();
        f.name = uniqueName(after, base, 0);
        f.kind = FeatureKind::Plate;
        f.role = Role::Obstacle;
        f.dims = {{"width", num(width / perUnit)}, {"depth", num(depth / perUnit)}, {"thickness", num(thickness / perUnit)}};
        f.origin = expr(top, perUnit);
        f.rotationAxis = {num(axis.x), num(axis.y), num(axis.z)};
        f.rotationDegrees = num(angle * 180 / M_PI);
        link(f, faces[0]);
        after.features << f;
        break;
    }
    case ConvertTarget::ConstructionPlane: {
        for (int i = 0; i < faces.size(); ++i) {
            const auto &s = faces[i].face.surface;
            if (s.type != SurfaceType::Plane)
                return refuse(QString("Face %1 is not a plane.").arg(faces[i].index + 1));
            const Vec3 n = unit(s.axis);
            const char *bases[] = {"yz", "xz", "xy"};
            const double c[] = {n.x, n.y, n.z};
            int axis = -1;
            for (int k = 0; k < 3; ++k)
                if (std::fabs(std::fabs(c[k]) - 1) < 1e-9)
                    axis = k;
            if (axis < 0)
                return refuse(QString("Face %1 is not parallel to xy, xz or yz; construction planes are.").arg(faces[i].index + 1));
            const double p[] = {s.point.x, s.point.y, s.point.z};
            after.planes << ConstructionPlane{Authoring::newAuthorId(), uniqueName(after, base, i), bases[axis], num(p[axis] / perUnit)};
        }
        break;
    }
    case ConvertTarget::ConstructionAxis: {
        for (int i = 0; i < faces.size(); ++i) {
            const auto &s = faces[i].face.surface;
            if (s.type != SurfaceType::Cylinder && s.type != SurfaceType::Cone && s.type != SurfaceType::Torus)
                return refuse(QString("Face %1 has no axis (cylinders, cones and tori do).").arg(faces[i].index + 1));
            const Vec3 a = canonical(unit(s.axis));
            const Vec3 point = s.type == SurfaceType::Cylinder ? s.point - a * dot(s.point, a) : s.point;
            after.axes << ConstructionAxis{Authoring::newAuthorId(), uniqueName(after, base, i), expr(point, perUnit), {num(a.x), num(a.y), num(a.z)}};
        }
        break;
    }
    }
    return after;
}
}
