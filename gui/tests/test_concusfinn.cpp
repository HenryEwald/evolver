// Plan 2026-12-05 step 5 (audit handoff R11): the Concus-Finn corner advisory.
// The straight-wedge CLI validation that fixes the sign convention is in
// planning/fluid/validation/2026-12-05-step-5/README.md.
#include "unit.h"
#include "fluid/designchecks.h"
#include "fluid/geometry.h"
#include "fluid/junctionchecks.h"
#include "fluid/templates.h"
#include "authoring/testauthorids.h"
#include <QSet>
#include <cmath>
using namespace Fluid;
namespace {
// A unit liquid box in one bottom corner of a 2 x 2 x 2 box tank: it wets the
// floor and two perpendicular side walls, so it has three 90-degree seams.
FluidDesign boxCorner(const QString &theta)
{
    auto d = FluidDesign::empty();
    d.gravity.enabled = false;
    Feature tank;
    tank.id = Authoring::newAuthorId(); tank.name = "Tank"; tank.kind = FeatureKind::BoxTank; tank.role = Role::Wall;
    tank.dims = {{"width", "2"}, {"depth", "2"}, {"height", "2"}, {"wall", "0.1"}};
    Feature liquid;
    liquid.id = Authoring::newAuthorId(); liquid.name = "Corner"; liquid.kind = FeatureKind::Box; liquid.fluid = d.fluids[1].id;
    liquid.dims = {{"width", "1"}, {"depth", "1"}, {"height", "1"}};
    liquid.origin = {"-0.5", "-0.5", "0"};
    d.features = {tank, liquid};
    if (!theta.isEmpty()) d.angles = {{liquid.fluid, tank.id, theta}};
    return d;
}
// Two separate plates meeting at a right angle along the y axis: a floor
// (z = 0, the plate below it) and a wall (x = 0, the plate behind it). A unit
// liquid box sits in the corner, so the one seam has two declared angles.
FluidDesign twoPlates(const QString &floorTheta, const QString &wallTheta)
{
    auto d = FluidDesign::empty();
    d.gravity.enabled = false;
    Feature floor;
    floor.id = Authoring::newAuthorId(); floor.name = "Floor"; floor.kind = FeatureKind::Plate; floor.role = Role::Wall;
    floor.dims = {{"width", "4"}, {"depth", "4"}, {"thickness", "0.1"}};
    floor.origin = {"2", "0", "0"};
    Feature wall = floor;
    wall.id = Authoring::newAuthorId(); wall.name = "Wall";
    wall.rotationAxis = {"0", "1", "0"}; wall.rotationDegrees = "90";   // local +z -> +x
    wall.origin = {"0", "0", "2"};
    Feature liquid;
    liquid.id = Authoring::newAuthorId(); liquid.name = "Corner"; liquid.kind = FeatureKind::Box; liquid.fluid = d.fluids[1].id;
    liquid.dims = {{"width", "1"}, {"depth", "1"}, {"height", "1"}};
    liquid.origin = {"0.5", "0", "0"};
    d.features = {floor, wall, liquid};
    if (!floorTheta.isEmpty()) d.angles << ContactAngle{liquid.fluid, floor.id, floorTheta};
    if (!wallTheta.isEmpty()) d.angles << ContactAngle{liquid.fluid, wall.id, wallTheta};
    return d;
}
void polygon(Sketch &s, const QVector<QPointF> &p)
{
    s.points.clear(); s.entities.clear();
    for (int k = 0; k < p.size(); ++k) {
        s.points << SketchPoint{k, p[k].x(), p[k].y()};
        SketchEntity e; e.id = k; e.kind = EntityKind::Line; e.a = k; e.b = (k + 1) % p.size();
        s.entities << e;
    }
}
// A liquid prism in one 60-degree corner of an equilateral triangular tube,
// the straight wedge of the CLI validation at 2 alpha = 60 degrees.
FluidDesign triangleTube(const QString &theta)
{
    auto d = FluidDesign::empty();
    d.gravity.enabled = false;
    const double r3 = std::sqrt(3.0);
    Sketch tube; tube.id = Authoring::newAuthorId(); tube.name = "Tube";
    polygon(tube, {{0, 0}, {4, 0}, {2, 2 * r3}});
    Sketch corner; corner.id = Authoring::newAuthorId(); corner.name = "Corner";
    polygon(corner, {{0, 0}, {1, 0}, {0.5, r3 / 2}});
    d.sketches = {tube, corner};
    Feature wall;
    wall.id = Authoring::newAuthorId(); wall.name = "Tube"; wall.kind = FeatureKind::Extrude; wall.role = Role::Wall;
    wall.sketch = tube.id; wall.distance = "20";
    Feature liquid;
    liquid.id = Authoring::newAuthorId(); liquid.name = "Wedge"; liquid.kind = FeatureKind::Extrude; liquid.fluid = d.fluids[1].id;
    liquid.sketch = corner.id; liquid.distance = "2"; liquid.origin.z = "9";
    d.features = {wall, liquid};
    if (!theta.isEmpty()) d.angles = {{liquid.fluid, wall.id, theta}};
    return d;
}
QVector<DesignCheck> concus(const FluidDesign &d)
{
    QVector<DesignCheck> out;
    for (const auto &c : designChecks(d)) if (c.code.startsWith("concus_finn")) out << c;
    return out;
}
QString describe(const QVector<DesignCheck> &all)
{
    QStringList s;
    for (const auto &c : all) s << c.code + ": " + c.message;
    return s.isEmpty() ? QString("none") : s.join(" | ");
}
QVector<WettedSeam> seams(const FluidDesign &d)
{
    QStringList errors;
    return wettedSeams(d, evaluate(d, &errors));
}
}
UNIT_SUITE(fluidConcusFinn)
{
    Authoring::ScopedTestAuthorIds ids;
    // Box tank corner: three 90-degree seams on one wall feature.
    {
        const auto s = seams(boxCorner("30"));
        u.check(s.size() == 3, "a box in a tank corner has three wetted seams, got " + QString::number(s.size()));
        for (const auto &x : s) {
            u.near(x.opening, 90, 1e-9, "tank corner seam opening");
            u.near(x.margin, -30, 1e-9, "30 + 30 + 90 - 180");
            u.near(x.precision, 1 + 1e-9, 1e-15, "precision is the two declared half-units");
            u.check(x.wallName[0] == "Tank" && x.wallName[1] == "Tank", "both faces belong to the tank");
        }
        const auto corner = boxCorner("30");
        const auto rows = concus(corner);
        u.check(rows.size() == 1 && rows[0].code == "concus_finn" && rows[0].severity == DesignCheck::Info,
                "30 degrees in a 90-degree corner is below the threshold, one deduplicated Info row: " + describe(rows));
        if (rows.size() == 1) {
            u.check(rows[0].message.contains("-30.00°") && rows[0].message.contains("90.00° corner") && rows[0].message.contains("Corner")
                    && rows[0].message.contains("Tank"), "the message names the margin, the corner and the liquid: " + rows[0].message);
            u.check(rows[0].feature == corner.features[1].id, "the row targets the liquid");
        }
        u.check(concus(boxCorner("60")).isEmpty(), "60 degrees in a 90-degree corner has a meniscus: " + describe(concus(boxCorner("60"))));
        const auto marginal = concus(boxCorner("45"));
        u.check(marginal.size() == 1 && marginal[0].code == "concus_finn_marginal" && marginal[0].severity == DesignCheck::Info,
                "45 degrees in a 90-degree corner is marginal: " + describe(marginal));
        u.check(concus(boxCorner("44.9")).value(0).code == "concus_finn", "44.9 is below the threshold: margin -0.2 beyond ±0.1");
        u.check(concus(boxCorner("")).isEmpty() && seams(boxCorner("")).isEmpty(), "no declared angle, no seam and no check");
        for (const auto &c : designChecks(boxCorner("30")))
            u.check(c.code != "concus_finn" || c.severity == DesignCheck::Info, "the advisory is never a warning or an error");
        auto obstacle = boxCorner("30");
        obstacle.features[0].role = Role::Obstacle;
        u.check(concus(obstacle).isEmpty(), "an obstacle corner is ignored: " + describe(concus(obstacle)));
        auto suppressed = boxCorner("30");
        suppressed.features[0].suppressed = true;
        u.check(concus(suppressed).isEmpty(), "a suppressed tank has no seam");
        auto parameter = boxCorner("th");
        parameter.parameters = {{Authoring::newAuthorId(), "th", "30", false}};
        const auto p = seams(parameter);
        u.check(p.size() == 3 && std::fabs(p.value(0).margin + 30) < 1e-9 && std::fabs(p.value(0).precision - (2 * 30e-12 + 1e-9)) < 1e-15,
                "a parameter angle is evaluated, with the expression's relative precision");
    }
    // Two wall features meeting at a right angle, with unequal angles.
    {
        const auto s = seams(twoPlates("60", "30"));
        u.check(s.size() == 1, "one seam between the floor and wall plates, got " + QString::number(s.size()));
        if (s.size() == 1) {
            u.near(s[0].opening, 90, 1e-9, "plate seam opening");
            u.near(s[0].theta[0] + s[0].theta[1], 90, 1e-12, "the two declared angles");
            QSet<QString> names{s[0].wallName[0], s[0].wallName[1]};
            u.check(names == QSet<QString>{"Floor", "Wall"}, "the seam names both walls");
            u.near(std::fabs(s[0].to.y - s[0].from.y), 1, 1e-12, "the seam runs along the liquid's depth");
            u.near(s[0].from.x, 0, 1e-12, "the seam lies on x = 0"); u.near(s[0].from.z, 0, 1e-12, "and z = 0");
        }
        const auto rows = concus(twoPlates("60", "30"));
        u.check(rows.size() == 1 && rows[0].code == "concus_finn_marginal" && rows[0].message.contains(" and "),
                "60 + 30 at a right angle is marginal, as on the straight wedge: " + describe(rows));
        u.check(concus(twoPlates("60", "20")).value(0).code == "concus_finn", "60 + 20 is below the threshold");
        // The declared precision decides the marginal band: 45 + 44 is within
        // ±1 (half a unit each); 45.0 + 44.0 is beyond ±0.1.
        u.check(concus(twoPlates("45", "44")).value(0).code == "concus_finn_marginal", "45 + 44 is marginal within the declared ±1");
        u.check(concus(twoPlates("45.0", "44.0")).value(0).code == "concus_finn", "45.0 + 44.0 is below the threshold beyond ±0.1");
        u.check(concus(twoPlates("70", "30")).isEmpty(), "70 + 30 has a meniscus");
        u.check(concus(twoPlates("60", "")).isEmpty() && seams(twoPlates("60", "")).isEmpty(), "one missing angle: no check");
        auto obstacle = twoPlates("60", "20");
        obstacle.features[1].role = Role::Obstacle;
        u.check(concus(obstacle).isEmpty(), "an obstacle face does not form a seam: " + describe(concus(obstacle)));
        // A dry corner: the liquid touches only the floor.
        auto dry = twoPlates("10", "10");
        dry.features[2].origin.x = "1";
        u.check(seams(dry).isEmpty() && concus(dry).isEmpty(), "a liquid on one wall only has no seam");
    }
    // A 60-degree corner of a triangular tube (the second straight wedge).
    {
        const auto s = seams(triangleTube("55"));
        u.check(s.size() == 1, "one 60-degree seam in the triangular tube, got " + QString::number(s.size()));
        if (s.size() == 1) { u.near(s[0].opening, 60, 1e-9, "tube corner opening"); u.near(s[0].margin, -10, 1e-9, "55 + 55 + 60 - 180"); }
        u.check(concus(triangleTube("55")).value(0).code == "concus_finn", "55 degrees wicks in a 60-degree corner: " + describe(concus(triangleTube("55"))));
        u.check(concus(triangleTube("65")).isEmpty(), "65 degrees is bounded in a 60-degree corner");
        u.check(concus(triangleTube("60")).value(0).code == "concus_finn_marginal", "60 degrees is marginal in a 60-degree corner");
    }
    // Curved walls and smooth surfaces are excluded.
    {
        auto d = FluidDesign::empty();
        d.gravity.enabled = false;
        Feature tank;
        tank.id = Authoring::newAuthorId(); tank.name = "Can"; tank.kind = FeatureKind::CylinderTank; tank.role = Role::Wall;
        tank.dims = {{"radius", "1"}, {"height", "2"}, {"wall", "0.1"}};
        Feature liquid;
        liquid.id = Authoring::newAuthorId(); liquid.name = "Puddle"; liquid.kind = FeatureKind::Cylinder; liquid.fluid = d.fluids[1].id;
        liquid.dims = {{"radius", "1"}, {"height", "0.5"}};
        d.features = {tank, liquid};
        d.angles = {{liquid.fluid, tank.id, "10"}};
        u.check(seams(d).isEmpty() && concus(d).isEmpty(), "a liquid on a flat floor and a curved side has no planar seam: " + describe(concus(d)));
    }
    QString why;
    // No shipped template has a planar wetted seam below or at the threshold:
    // 09 and 13 are curved tanks, 16 and 17 smooth prisms.
    for (const auto *name : {"01-sessile-drop", "02-pendant-drop", "03-inclined-drop", "04-sphere-drop", "05-plate-bridge", "06-rod-bridge",
                             "07-sphere-bridge", "08-solder-column", "09-tank-ring", "10-two-layer", "11-bubble-in-drop", "12-double-bubble",
                             "13-spline-tank", "14-catenoid-film", "15-zero-vane-tank", "16-flattened-tube", "17-elliptic-tube"}) {
        const auto t = loadTemplate(QString(":/fluid/templates/") + name + ".fe", &why);
        u.check(t.has_value(), QString(name) + " loads " + why);
        if (t) u.check(concus(*t).isEmpty(), QString(name) + " has no Concus-Finn row: " + describe(concus(*t)));
    }
}
