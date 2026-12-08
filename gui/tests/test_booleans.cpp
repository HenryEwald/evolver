// D-259 Task 18: Cut and Intersect geometry (fluid/booleans.cpp).
#include "unit.h"
#include "fluid/booleans.h"
#include "fluid/constraintrole.h"
#include "fluid/vecmath.h"
#include "sidesignfixture.h"
#include <cmath>
using namespace Fluid;

namespace {
constexpr double Mm = 1e-3;   // the fixture's length unit
// A sketch with one circle of radius r at (u, v), or a polygon.
Sketch circleSketch(SketchPlane plane, const QString &offset, double u, double v, double r)
{
    Sketch s;
    s.id = Authoring::newAuthorId();
    s.name = "Port";
    s.plane = plane;
    s.offset = offset;
    s.points = {{0, u, v}};
    SketchEntity c;
    c.id = 0;
    c.kind = EntityKind::Circle;
    c.centre = 0;
    c.radius = r;
    s.entities = {c};
    return s;
}
Sketch polygonSketch(SketchPlane plane, const QString &offset, const QVector<QPointF> &corners)
{
    Sketch s;
    s.id = Authoring::newAuthorId();
    s.name = "Slot";
    s.plane = plane;
    s.offset = offset;
    for (int i = 0; i < corners.size(); ++i) {
        s.points.append({i, corners[i].x(), corners[i].y()});
        s.entities.append({i, EntityKind::Line, i, (i + 1) % int(corners.size())});
    }
    return s;
}
Feature cutTool(const Sketch &s, const QString &distance, const QString &rim = "seal")
{
    Feature f;
    f.id = Authoring::newAuthorId();
    f.name = "Port cut";
    f.kind = FeatureKind::Extrude;
    f.role = Role::Wall;
    f.sketch = s.id;
    f.distance = distance;
    f.operation = "cut";
    f.rim = rim;
    return f;
}
Feature plate()
{
    Feature w;
    w.id = Authoring::newAuthorId();
    w.name = "Plate";
    w.kind = FeatureKind::Box;
    w.role = Role::Wall;
    w.dims = {{"width", "100"}, {"depth", "100"}, {"height", "5"}};
    return w;
}
Feature tube()
{
    Feature w;
    w.id = Authoring::newAuthorId();
    w.name = "Shell";
    w.kind = FeatureKind::Cylinder;
    w.role = Role::Wall;
    w.dims = {{"radius", "50"}, {"inner_radius", "45"}, {"height", "100"}};
    return w;
}
int holes(const Solid &s)
{
    int n = 0;
    for (const auto &f : s.faces)
        n += f.rims.size();
    return n;
}
}

UNIT_SUITE(booleansPlatePort)
{
    auto d = siDesignFixture();
    const auto port = circleSketch(SketchPlane::XY, "-10", 0, 0, 10);
    d.sketches = {port};
    d.features = {plate(), cutTool(port, "30")};
    QStringList errors;
    const auto solids = evaluate(d, &errors);
    u.check(errors.isEmpty() && solids.size() == 1, "the tool is no body of its own: " + errors.join("; "));
    if (solids.size() != 1)
        return;
    u.check(holes(solids[0]) == 2, "the port cuts the top and bottom faces: " + QString::number(holes(solids[0])));
    double worst = 0;
    bool clockwise = true;
    for (const auto &f : solids[0].faces)
        for (const auto &r : f.rims) {
            const auto &loop = f.loops[r.loop];
            for (const auto &p : loop.points) {
                worst = std::max(worst, std::fabs(std::hypot(p.x, p.y) - 10 * Mm));
                worst = std::max(worst, std::fabs(dot(p - f.surface.point, unit(f.surface.axis))));
            }
            Vec3 area;
            for (int i = 0; i < loop.points.size(); ++i)
                area = area + cross(loop.points[i], loop.points[(i + 1) % loop.points.size()]);
            clockwise = clockwise && dot(area, f.outward) < 0;
            u.check(r.role == "seal" && r.singleSurface && r.lateral.type == SurfaceType::Cylinder && std::fabs(r.lateral.radius - 10 * Mm) < 1e-15,
                    "the rim records the tool's R 10 side");
        }
    u.check(worst < 1e-15, "hole samples lie on both surfaces: " + QString::number(worst, 'g', 3));
    u.check(clockwise, "holes run clockwise about the outward normal");
    // A point in the hole is outside the face, one beside it inside.
    for (const auto &f : solids[0].faces)
        if (!f.rims.isEmpty()) {
            const Vec3 n = unit(f.outward), c = f.surface.point;
            const Vec3 centre = Vec3{0, 0, c.z};
            u.check(!insideFace(centre, f, 1e-12) && insideFace(Vec3{20 * Mm, 0, c.z}, f, 1e-12), "the hole is outside the face");
            (void)n;
        }
}

UNIT_SUITE(booleansTubePort)
{
    auto d = siDesignFixture();
    // Along -y from y = 60 through both sides of the R 50 / R 45 tube at z = 50.
    const auto port = circleSketch(SketchPlane::XZ, "60", 0, 50, 5);
    d.sketches = {port};
    d.features = {tube(), cutTool(port, "120")};
    QStringList errors;
    const auto solids = evaluate(d, &errors);
    u.check(errors.isEmpty() && solids.size() == 1, "tube cut evaluates: " + errors.join("; "));
    if (solids.size() != 1)
        return;
    u.check(holes(solids[0]) == 4, "both sides of both skins: " + QString::number(holes(solids[0])));
    double worst = 0;
    for (const auto &f : solids[0].faces)
        for (const auto &r : f.rims)
            for (const auto &p : f.loops[r.loop].points) {
                worst = std::max(worst, std::fabs(std::hypot(p.x, p.y) - f.surface.radius));
                worst = std::max(worst, std::fabs(std::hypot(p.x, p.z - 50 * Mm) - 5 * Mm));
            }
    u.check(worst < 1e-15, "cylinder-cylinder curve samples on both cylinders: " + QString::number(worst, 'g', 3));
}

UNIT_SUITE(booleansBoreAndPinned)
{
    auto d = siDesignFixture();
    const auto port = circleSketch(SketchPlane::XY, "-10", 0, 0, 10);
    d.sketches = {port};
    auto tool = cutTool(port, "30", "bore");
    tool.dims["bore_angle"] = "30";
    d.features = {plate(), tool};
    QStringList errors;
    auto solids = evaluate(d, &errors);
    u.check(errors.isEmpty() && solids.size() == 1, "bored port evaluates: " + errors.join("; "));
    if (solids.size() == 1) {
        const Face *bore = nullptr;
        for (const auto &f : solids[0].faces)
            if (f.feature == tool.id)
                bore = &f;
        u.check(bore && bore->surface.type == SurfaceType::Cylinder && bore->loops.size() == 2 && !bore->outwardAway && bore->boreOf == d.features[0].id,
                "the bore is the tool's cylinder between the two rims, facing the hole");
        if (bore) {
            double lo = 1, hi = -1;
            for (const auto &l : bore->loops)
                for (const auto &p : l.points) {
                    lo = std::min(lo, p.z);
                    hi = std::max(hi, p.z);
                }
            u.check(std::fabs(lo) < 1e-15 && std::fabs(hi - 5 * Mm) < 1e-15, "the bore spans the wall thickness");
        }
        bool angle = false;
        for (const auto &f : solids[0].faces)
            for (const auto &r : f.rims)
                angle = angle || (r.role == "bore" && r.boreDegrees == "30");
        u.check(angle, "the rims carry the bore contact angle");
    }
    d.features[1].rim = "pinned";
    solids = evaluate(d, &errors);
    bool pinned = solids.size() == 1 && holes(solids[0]) == 2;
    for (const auto &f : solids.value(0).faces)
        for (const auto &r : f.rims)
            pinned = pinned && r.role == "pinned";
    u.check(errors.isEmpty() && pinned, "a pinned rim marks both holes: " + errors.join("; "));
    // A square tool has four side planes: no single rim surface for pinning.
    const auto square = polygonSketch(SketchPlane::XY, "-10", {{-5, -5}, {5, -5}, {5, 5}, {-5, 5}});
    d.sketches = {square};
    d.features[1].sketch = square.id;
    evaluate(d, &errors);
    u.check(errors.join(' ').contains("one surface"), "pinning a polygon rim is refused: " + errors.join("; "));
    d.features[1].rim = "seal";
    solids = evaluate(d, &errors);
    u.check(errors.isEmpty() && solids.size() == 1 && holes(solids[0]) == 2, "a square port with a sealed rim cuts: " + errors.join("; "));
}

UNIT_SUITE(booleansRefusals)
{
    auto d = siDesignFixture();
    // At the plate's edge: the curve would cross the face boundary.
    const auto edge = circleSketch(SketchPlane::XY, "-10", 50, 0, 10);
    d.sketches = {edge};
    d.features = {plate(), cutTool(edge, "30")};
    QStringList errors;
    auto solids = evaluate(d, &errors);
    u.check(errors.join(' ').contains("Cut refused") && errors.join(' ').contains("edge"), "a cut across the edge is refused: " + errors.join("; "));
    // Not convex.
    const auto ell = polygonSketch(SketchPlane::XY, "-10", {{0, 0}, {20, 0}, {20, 5}, {5, 5}, {5, 20}, {0, 20}});
    d.sketches = {ell};
    d.features[1].sketch = ell.id;
    evaluate(d, &errors);
    u.check(errors.join(' ').contains("convex"), "a non-convex tool is refused: " + errors.join("; "));
    // A groove: the tool runs along the top face.
    const auto groove = circleSketch(SketchPlane::XZ, "60", 0, 5, 3);
    d.sketches = {groove};
    d.features[1].sketch = groove.id;
    evaluate(d, &errors);
    u.check(errors.join(' ').contains("Cut refused"), "a groove along a face is refused: " + errors.join("; "));
    // A fluid target.
    const auto port = circleSketch(SketchPlane::XY, "-10", 0, 0, 10);
    d.sketches = {port};
    auto liquid = plate();
    liquid.role = Role::Liquid;
    liquid.fluid = d.fluids[1].id;
    auto tool = cutTool(port, "30");
    tool.targets = {liquid.id};
    d.features = {liquid, tool};
    evaluate(d, &errors);
    u.check(errors.join(' ').contains("only walls"), "cutting a liquid is refused: " + errors.join("; "));
    // Intersect: a plate inside the tool is kept, a crossing one refused.
    auto big = circleSketch(SketchPlane::XY, "-10", 0, 0, 200);
    d.sketches = {big};
    auto keep = cutTool(big, "30");
    keep.operation = "intersect";
    d.features = {plate(), keep};
    solids = evaluate(d, &errors);
    u.check(errors.isEmpty() && solids.size() == 1 && holes(solids[0]) == 0, "Intersect keeps a target inside the tool: " + errors.join("; "));
    d.sketches = {port};
    d.features[1].sketch = port.id;
    evaluate(d, &errors);
    u.check(errors.join(' ').contains("Intersect refused"), "a crossing Intersect is refused: " + errors.join("; "));
}

UNIT_SUITE(booleansRevolveWall)
{
    // A Revolve wall (annulus R 45..50, z 0..100 about z; primitive faces) cut like the tube.
    auto d = siDesignFixture();
    Sketch profile = polygonSketch(SketchPlane::XZ, "0", {{45, 0}, {50, 0}, {50, 100}, {45, 100}});
    profile.name = "Section";
    profile.points.append({4, 0, 0});
    profile.points.append({5, 0, 1});
    SketchEntity axis{4, EntityKind::Line, 4, 5};
    axis.construction = true;
    profile.entities.append(axis);
    Feature wall;
    wall.id = Authoring::newAuthorId();
    wall.name = "Vessel";
    wall.kind = FeatureKind::Revolve;
    wall.role = Role::Wall;
    wall.sketch = profile.id;
    wall.axisEntity = 4;
    wall.revolveDegrees = "360";
    const auto port = circleSketch(SketchPlane::XZ, "60", 0, 50, 5);
    d.sketches = {profile, port};
    d.features = {wall, cutTool(port, "120")};
    QStringList errors;
    const auto solids = evaluate(d, &errors);
    u.check(errors.isEmpty() && solids.size() == 1 && holes(solids[0]) == 4,
            "the Revolve wall is cut through both skins on both sides: " + errors.join("; ") + " holes " + QString::number(solids.isEmpty() ? -1 : holes(solids[0])));
}
