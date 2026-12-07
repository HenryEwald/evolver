// D-259 Task 8: Patch faces on every surface type, containment through the
// surface charts, and the rule that a Patch wall writes the same constraint
// text as the primitive wall it replaces.
#include "unit.h"
#include "fluid/constraintrole.h"
#include "fluid/designchecks.h"
#include "fluid/generator.h"
#include "fluid/geometry.h"
#include "fluid/templates.h"
#include "fluid/units.h"
#include "fluid/vecmath.h"
#include "authoring/testauthorids.h"
#include <QRegularExpression>
#include <cmath>
using namespace Fluid;

namespace {
QString num(double x) { return QString::number(x, 'g', 17); }
Vec3Expr expr(Vec3 p) { return {num(p.x), num(p.y), num(p.z)}; }
// A chart loop sampled from (u, v) pairs, in design units (mm).
PatchLoop chartLoop(const Surface &s, const QVector<ChartPoint> &c)
{
    PatchLoop loop;
    for (const auto &q : c) {
        loop.points << expr(chartPoint(s, q));
        loop.kinds << 0;
    }
    return loop;
}
QVector<ChartPoint> ring(double v, bool forward, int n = 48)
{
    QVector<ChartPoint> out;
    for (int i = 0; i < n; ++i)
        out << ChartPoint{(forward ? 1 : -1) * 2 * M_PI * i / n, v};
    return out;
}
QVector<ChartPoint> square(double u0, double u1, double v0, double v1, bool ccw, int n = 8)
{
    QVector<ChartPoint> out;
    for (int i = 0; i < n; ++i) out << ChartPoint{u0 + (u1 - u0) * i / n, v0};
    for (int i = 0; i < n; ++i) out << ChartPoint{u1, v0 + (v1 - v0) * i / n};
    for (int i = 0; i < n; ++i) out << ChartPoint{u1 - (u1 - u0) * i / n, v1};
    for (int i = 0; i < n; ++i) out << ChartPoint{u0, v1 - (v1 - v0) * i / n};
    if (!ccw)
        std::reverse(out.begin(), out.end());
    return out;
}
Feature patch(const QString &kind, const Surface &s)
{
    Feature f;
    f.id = Authoring::newAuthorId();
    f.name = "Patch " + kind;
    f.kind = FeatureKind::Patch;
    f.role = Role::Wall;
    f.dims["surface"] = kind;
    f.dims["px"] = num(s.point.x); f.dims["py"] = num(s.point.y); f.dims["pz"] = num(s.point.z);
    f.dims["ax"] = num(s.axis.x); f.dims["ay"] = num(s.axis.y); f.dims["az"] = num(s.axis.z);
    if (s.radius > 0) f.dims["radius"] = num(s.radius);
    if (s.minor > 0) f.dims["minor"] = num(s.minor);
    if (s.type == SurfaceType::Cone) { f.dims["k"] = num(s.k); f.dims["s0"] = num(s.s0); }
    return f;
}
std::optional<Face> evaluated(const Feature &f, QStringList *errors)
{
    auto d = FluidDesign::empty();
    d.units = Units{};   // SI, millimetres
    d.features = {f};
    const auto solids = evaluate(d, errors);
    if (solids.size() != 1 || solids[0].faces.size() != 1)
        return std::nullopt;
    return solids[0].faces[0];
}
// A chart point in design units (mm) as the SI chart of the same surface.
ChartPoint siChart(const Surface &s, ChartPoint c)
{
    if (s.type == SurfaceType::Plane)
        return {c.u * 1e-3, c.v * 1e-3};
    if (s.type == SurfaceType::Torus)
        return c;
    return {c.u, c.v * 1e-3};
}
// Surfaces in design units (mm) and the SI copy used for test points.
Surface si(Surface s)
{
    s.point = s.point * 1e-3;
    s.radius *= 1e-3;
    s.minor *= 1e-3;
    s.s0 *= 1e-3;
    return s;
}
}

UNIT_SUITE(patchGeometryContainment)
{
    Authoring::ScopedTestAuthorIds ids;
    struct Case { QString kind; Surface s; QVector<QVector<ChartPoint>> loops; ChartPoint in, out, hole; };
    const Vec3 c0{2, -1, 3}, a = unit({0.2, 0.1, 1});
    QVector<Case> cases;
    {   // plane: 40 x 30 rectangle with a 10 x 10 hole
        Surface s{SurfaceType::Plane, c0, a, 0, 0, 0, 0, {}, {}};
        cases << Case{"plane", s, {square(0, 40, 0, 30, true), square(15, 25, 10, 20, false)}, {5, 5}, {50, 5}, {20, 15}};
    }
    {   // cylinder R 5: band 0..10 with a hole around u = 0, v = 5
        Surface s{SurfaceType::Cylinder, c0, a, 5, 0, 0, 0, {}, {}};
        cases << Case{"cylinder", s, {ring(0, true), ring(10, false), square(-0.3, 0.3, 4, 6, false)}, {2, 2}, {1, 12}, {0, 5}};
    }
    {   // cone k 0.5 apex 4 below point: band 6..16 with a hole
        Surface s{SurfaceType::Cone, c0, a, 0, 0.5, -4, 0, {}, {}};
        cases << Case{"cone", s, {ring(6, true), ring(16, false), square(1, 1.6, 10, 12, false)}, {-2, 8}, {0, 20}, {1.3, 11}};
    }
    {   // sphere R 5: cap above v = -2 with a hole around the pole above v = 4
        Surface s{SurfaceType::Sphere, c0, a, 5, 0, 0, 0, {}, {}};
        cases << Case{"sphere", s, {ring(-2, true), ring(4, false)}, {1, 2}, {1, -4}, {1, 4.5}};
    }
    {   // torus R 10 r 3: outer band psi -1..1 with a hole around u = 1, psi = 0
        Surface s{SurfaceType::Torus, c0, a, 10, 0, 0, 3, {}, {}};
        cases << Case{"torus", s, {ring(-1, true), ring(1, false), square(0.8, 1.2, -0.3, 0.3, false)}, {-1, 0.5}, {2, 2.5}, {1, 0}};
    }
    for (const auto &c : cases) {
        for (const bool reversed : {false, true}) {
            auto f = patch(c.kind, c.s);
            for (auto loop : c.loops) {
                if (reversed)
                    std::reverse(loop.begin(), loop.end());
                f.loops << chartLoop(c.s, loop);
            }
            QStringList errors;
            const auto face = evaluated(f, &errors);
            const QString tag = c.kind + (reversed ? " (loops reversed)" : "");
            u.check(face.has_value() && errors.isEmpty(), tag + " patch evaluates: " + errors.join("; "));
            if (!face)
                continue;
            const auto s = si(c.s);
            const double tol = 1e-9;
            const auto at = [&](ChartPoint q) { return chartPoint(s, siChart(s, q)); };
            u.check(insideFace(at(c.in), *face, tol), tag + ": a point inside is inside");
            u.check(!insideFace(at(c.out), *face, tol), tag + ": a point outside is outside");
            u.check(!insideFace(at(c.hole), *face, tol), tag + ": a point in the hole is outside");
            u.check(onFaceSurface(at(c.in), *face, tol) && onConstraintFace(at(c.in), *face, tol), tag + ": on the surface");
            if (c.kind == "plane")
                u.check(std::fabs(dot(face->outward, a) - (reversed ? -1 : 1)) < 1e-12, tag + ": outward follows the loops");
            else {
                u.check(face->outwardAway == !reversed, tag + ": outward side follows the loops");
                u.check(!face->displayTriangles.isEmpty(), tag + ": trimmed display triangles");
            }
        }
    }
}

UNIT_SUITE(patchGeometryRefusals)
{
    Authoring::ScopedTestAuthorIds ids;
    Surface s{SurfaceType::Cylinder, {0, 0, 0}, {0, 0, 1}, 5, 0, 0, 0, {}, {}};
    auto good = patch("cylinder", s);
    good.loops = {chartLoop(s, ring(0, true)), chartLoop(s, ring(10, false))};
    QStringList errors;
    u.check(evaluated(good, &errors).has_value(), "a band evaluates");
    auto off = good;
    off.dims["radius"] = "6";
    errors.clear();
    u.check(!evaluated(off, &errors) && errors.join(' ').contains("leaves the cylinder surface"), "loops off the surface refuse: " + errors.join("; "));
    auto none = good;
    none.loops.clear();
    errors.clear();
    u.check(!evaluated(none, &errors) && errors.join(' ').contains("outer loop"), "no loop refuses");
    auto bad = good;
    bad.dims["radius"] = "-1";
    errors.clear();
    u.check(!evaluated(bad, &errors) && errors.join(' ').contains("radius"), "negative radius refuses");
    auto axis = good;
    axis.dims["ax"] = axis.dims["ay"] = axis.dims["az"] = "0";
    errors.clear();
    u.check(!evaluated(axis, &errors) && errors.join(' ').contains("axis"), "zero axis refuses");
    auto cone = patch("cone", Surface{SurfaceType::Cone, {0, 0, 0}, {0, 0, 1}, 0, 0, 0, 0, {}, {}});
    cone.loops = good.loops;
    errors.clear();
    u.check(!evaluated(cone, &errors) && errors.join(' ').contains("slope"), "a cone needs k > 0");
    Surface sphere{SurfaceType::Sphere, {0, 0, 0}, {0, 0, 1}, 5, 0, 0, 0, {}, {}};
    auto cap = patch("sphere", sphere);
    cap.loops = {chartLoop(sphere, ring(3, true))};
    errors.clear();
    const auto face = evaluated(cap, &errors);
    u.check(face && face->outwardAway && insideFace(chartPoint(si(sphere), {0.3, 4.5e-3}), *face, 1e-9)
            && !insideFace(chartPoint(si(sphere), {0.3, -4.5e-3}), *face, 1e-9), "a single loop on a sphere bounds the smaller cap");
}

// Checks: a Patch takes the face roles only, and a stored surface its loops
// leave is reported on the feature; "Make it a wall" is the one fix.
UNIT_SUITE(patchGeometryChecks)
{
    Authoring::ScopedTestAuthorIds ids;
    Surface s{SurfaceType::Cylinder, {0, 0, 0}, {0, 0, 1}, 5, 0, 0, 0, {}, {}};
    auto f = patch("cylinder", s);
    f.loops = {chartLoop(s, ring(0, true)), chartLoop(s, ring(10, false))};
    auto d = FluidDesign::empty();
    d.units = Units{};
    const auto codes = [&](const FluidDesign &x) {
        QStringList out;
        for (const auto &c : designChecks(x))
            if (c.feature == f.id)
                out << c.code;
        return out;
    };
    for (auto role : {Role::Wall, Role::Constraint, Role::PinnedEdge, Role::BoundaryCurve}) {
        d.features = {f};
        d.features[0].role = role;
        u.check(codes(d).isEmpty(), QString("role %1 is accepted: %2").arg(int(role)).arg(codes(d).join(",")));
    }
    for (auto role : {Role::Liquid, Role::Gas, Role::Film, Role::Obstacle}) {
        d.features = {f};
        d.features[0].role = role;
        u.check(codes(d) == QStringList{"patch_role"}, QString("role %1 is refused: %2").arg(int(role)).arg(codes(d).join(",")));
    }
    d.features = {f};
    d.features[0].role = Role::Liquid;
    DesignCheck role;
    for (const auto &c : designChecks(d))
        if (c.code == "patch_role")
            role = c;
    const auto fixed = applyCheckFix(d, role);
    u.check(role.fix == "patch_wall" && fixed && fixed->features[0].role == Role::Wall && codes(*fixed).isEmpty(), "Make it a wall fixes the role");
    d.features = {f};
    d.features[0].dims["radius"] = "6";
    QString message;
    for (const auto &c : designChecks(d))
        if (c.code == "patch_invalid")
            message = c.message;
    u.check(message.contains("leaves the cylinder surface"), "an off-surface loop is an error on the Patch: " + message);
    d.features[0].suppressed = true;
    u.check(codes(d).isEmpty(), "a suppressed Patch is not checked");
}

namespace {
// Constraint blocks of a datafile (formula and integrands), comments dropped.
QStringList constraintText(const QByteArray &datafile)
{
    QStringList out;
    bool inside = false;
    for (QString line : QString::fromUtf8(datafile).split('\n')) {
        line.remove(QRegularExpression("\\s*//.*$"));
        if (line.startsWith("constraint "))
            inside = true;
        else if (!line.startsWith(' '))
            inside = false;
        if (inside)
            out << line;
    }
    return out;
}
// The face's loops re-ordered counter-clockwise about its outward side (Patch convention).
PatchLoop toPatch(const Face &face, const Loop &loop, double perUnit)
{
    Loop l = loop;
    Face one = face;
    one.loops = {l};
    PatchLoop out;
    for (int i = 0; i < l.points.size(); ++i) {
        out.points << expr(l.points[i] * (1 / perUnit));
        out.kinds << l.curveKind.value(i, 0);
    }
    return out;
}
}

UNIT_SUITE(patchGeometryWallEquivalence)
{
    Authoring::ScopedTestAuthorIds ids;
    QString why;
    const auto tankDesign = loadTemplate(":/fluid/templates/09-tank-ring.fe", &why);
    u.check(tankDesign.has_value(), "tank template loads: " + why);
    if (!tankDesign)
        return;
    int tank = -1;
    for (int i = 0; i < tankDesign->features.size(); ++i)
        if (tankDesign->features[i].kind == FeatureKind::CylinderTank)
            tank = i;
    u.check(tank >= 0, "template has a cylindrical tank");
    if (tank < 0)
        return;
    QStringList errors;
    const auto solids = evaluate(*tankDesign, &errors);
    const Solid *wall = nullptr;
    for (const auto &s : solids)
        if (s.feature == tankDesign->features[tank].id)
            wall = &s;
    u.check(wall && wall->faces.size() >= 2, "tank evaluates");
    if (!wall)
        return;
    const double perUnit = toSI(Quantity::Length, effectiveUnits(tankDesign->units).length, 1);
    const auto &tankFeature = tankDesign->features[tank];
    // The floor (plane) and the shell (cylinder) as Patch walls in design units.
    const auto &floor = wall->faces[0], &shell = wall->faces[1];
    auto toUnits = [&](Surface s) { s.point = s.point * (1 / perUnit); s.radius /= perUnit; return s; };
    Feature floorPatch = patch("plane", toUnits(floor.surface));
    floorPatch.loops = {toPatch(floor, floor.loops[0], perUnit)};
    Feature shellPatch = patch("cylinder", toUnits(shell.surface));
    // The shell's two circles run the same way; the face is outward toward the axis,
    // so the loop nearer the axis origin turns clockwise about the outward-away normal.
    auto shellLoops = shell.loops;
    {
        const auto level = [&](const Loop &l) { return dot(l.points[0] - shell.surface.point, shell.surface.axis); };
        if (level(shellLoops[0]) > level(shellLoops[1]))
            std::swap(shellLoops[0], shellLoops[1]);
        Face probe = shell;
        probe.loops = {shellLoops[0], shellLoops[1]};
        // Make the lower loop run -u and the upper +u (outward toward the axis).
        const auto turn = [&](const Loop &l) {
            const auto a = surfaceChart(shell.surface, l.points[0]), b = surfaceChart(shell.surface, l.points[1]);
            return std::remainder(b.u - a.u, 2 * M_PI);
        };
        if (turn(shellLoops[0]) > 0)
            std::reverse(shellLoops[0].points.begin(), shellLoops[0].points.end());
        if (turn(shellLoops[1]) < 0)
            std::reverse(shellLoops[1].points.begin(), shellLoops[1].points.end());
    }
    shellPatch.loops = {toPatch(shell, shellLoops[0], perUnit), toPatch(shell, shellLoops[1], perUnit)};
    for (auto *p : {&floorPatch, &shellPatch}) {
        p->role = tankFeature.role;
        p->convex = tankFeature.convex;
        p->name = tankFeature.name;
    }
    shellPatch.name = tankFeature.name + "_1";
    auto converted = *tankDesign;
    converted.features[tank] = floorPatch;
    converted.features.insert(tank + 1, shellPatch);
    // Contact angles name the wall feature: keep one per patch, as for the tank.
    QVector<ContactAngle> angles;
    for (const auto &c : converted.angles)
        if (c.wall == tankFeature.id) {
            angles << ContactAngle{c.fluid, floorPatch.id, c.degrees} << ContactAngle{c.fluid, shellPatch.id, c.degrees};
        } else {
            angles << c;
        }
    converted.angles = angles;
    QStringList patchErrors;
    const auto patchSolids = evaluate(converted, &patchErrors);
    u.check(patchErrors.isEmpty(), "patch walls evaluate: " + patchErrors.join("; "));
    for (const auto &s : patchSolids)
        if (s.feature == shellPatch.id && !s.faces.isEmpty())
            u.check(!s.faces[0].outwardAway && std::fabs(s.faces[0].surface.radius - shell.surface.radius) < 1e-15, "shell patch faces the axis");
    const auto plain = generate(*tankDesign), patched = generate(converted);
    u.check(plain.errors.isEmpty() && patched.errors.isEmpty(), "both generate: " + patched.errors.join("; "));
    const auto a = constraintText(emitDatafile(plain)), b = constraintText(emitDatafile(patched));
    QString first;
    for (int i = 0; i < std::max(a.size(), b.size()) && first.isEmpty(); ++i)
        if (a.value(i) != b.value(i))
            first = QString::number(i) + ": " + a.value(i).left(200) + " / " + b.value(i).left(200);
    u.check(!a.isEmpty() && first.isEmpty(), QString("Patch walls write the tank's constraint text (%1 lines) %2").arg(a.size()).arg(first));
}
