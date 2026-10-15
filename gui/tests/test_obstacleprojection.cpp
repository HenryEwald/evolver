#include "unit.h"
#include "fluid/obstacleprojection.h"
#include "fluid/sweep.h"
#include "authoring/programsource.h"
#include <QDir>
#include <QFile>
#include <cmath>
using namespace Fluid;
namespace {
QString number(double value)
{
    return QString::number(value, 'g', 17);
}
QString point(Vec3 p)
{
    return number(p.x) + " " + number(p.y) + " " + number(p.z);
}
Vec3 world(const PlateObstacle &o, Vec3 local)
{
    return o.origin + o.eu * local.x + o.ev * local.y + o.n * local.z;
}
void obstacle(GeneratedStudy &study, const PlateObstacle &plate, int label)
{
    study.obstacles.append(plate);
    Authoring::Constraint field;
    field.authorId = QString::number(label);
    field.sourceLabel = QString::number(label);
    field.formula = plateFormula(plate);
    field.nonnegative = true;
    field.global = true;
    study.model.constraints.append(field);
    study.freeConstraintIds.insert(field.authorId);
}
void exportCase(Unit &u, const QString &name, const GeneratedStudy &study,
                Vec3 a, Vec3 b, Vec3 c, bool reversed = false)
{
    const auto directory = qEnvironmentVariable("EVOLVER_OBSTACLE_PROJECTION_EVIDENCE_DIR");
    if (directory.isEmpty())
        return;
    QDir().mkpath(directory);
    QString source = "constraint_tolerance 1e-8\n";
    for (const auto &field : study.model.constraints)
        source += "constraint " + field.sourceLabel + " global nonnegative\nformula: " + field.formula + "\n";
    source += "vertices\n1 " + point(a) + "\n2 " + point(b) + "\n3 " + point(c)
        + "\nedges\n1 " + (reversed ? QString("2 1") : QString("1 2"))
        + "\n2 2 3\n3 3 1\nfaces\n1 " + (reversed ? QString("-1") : QString("1")) + " 2 3\nread\n";
    source += obstacleProcedureText(study, 0, 2);
    const QString commands = "fluid_obstacle_refine()\nrecalc\n"
        "printf \"RIM_COUNTS %d %d %.17g %d %d\\n\",\n"
        " vertex_count,facet_count,min(facet,area),sum(edge,fluid_obstacle_near),fluid_obstacle_mid_valid\n"
        "{ if vertex_count >= 4 then printf \"RIM_POINT %.17g %.17g %.17g\\n\",vertex[4].x,vertex[4].y,vertex[4].z; }\n"
        "fluid_obstacle_check()\nq\nq\n";
    // C++ reference for the first edge's divider, compared with the CLI result.
    const auto expected = obstacleMidpoint(obstacleProjectionGroups(study), (a + b) * .5);
    const QString reference = expected ? point(*expected) + "\n" : QString("REFUSED\n");
    QFile expectedFile(QDir(directory).filePath(name + ".expected"));
    u.check(expectedFile.open(QIODevice::WriteOnly) && expectedFile.write(reference.toUtf8()) == reference.toUtf8().size(),
        "export projection reference " + name);
    QFile model(QDir(directory).filePath(name + ".fe"));
    QFile script(QDir(directory).filePath(name + ".cmd"));
    u.check(model.open(QIODevice::WriteOnly) && model.write(source.toUtf8()) == source.toUtf8().size(),
        "export projection model " + name);
    u.check(script.open(QIODevice::WriteOnly) && script.write(commands.toUtf8()) == commands.toUtf8().size(),
        "export projection commands " + name);
}
}
UNIT_SUITE(fluidObstacleProjection)
{
    PlateObstacle square;
    square.pieces = {{{0, 0}, {1, 0}, {1, 1}, {0, 1}}};
    auto rim = obstacleRimPoint(square, {.99, .5, 0});
    u.check(rim.has_value(), "shallow interior midpoint has a rim initializer");
    if (rim) {
        u.near(rim->x, 1.02, 1e-14, "initializer exits nearest exposed free edge");
        u.near(rim->y, .5, 0, "initializer keeps tangential coordinate");
        u.near(rim->z, 0, 0, "initializer retains geometric midpoint normal");
        u.near(plateDistance(square, *rim), square.halfThickness, 1e-14, "initialized midpoint is feasible");
    }
    const auto corner = obstacleRimPoint(square, {1.005, 1.005, 0});
    u.check(corner.has_value(), "outside free corner has a rounded initializer");
    if (corner)
        u.near(plateDistance(square, *corner), .02, 1e-14, "free corner projection is Euclidean");
    u.check(!obstacleRimPoint(square, {.5, .5, 0}), "deep interior midpoint is refused");
    rim = obstacleRimPoint(square, {1, .5, 0});
    u.check(rim.has_value() && rim->x > 1, "zero boundary distance uses outward exposed normal");
    // Feasible endpoints (-.03,.5,.01) and (.1,.5,.02): the midpoint is under
    // the face, nearer that face than the rim, and moves along the normal.
    const auto under = obstacleRimPoint(square, {.035, .5, .015});
    u.check(under.has_value(), "shallow under-face midpoint is not refused");
    if (under) {
        u.near(under->x, .035, 0, "under-face projection keeps planar x");
        u.near(under->y, .5, 0, "under-face projection keeps planar y");
        u.near(under->z, .02, 0, "under-face projection reaches the face");
    }
    const auto below = obstacleRimPoint(square, {.5, .5, -.001});
    u.check(below && below->z == -.02, "under-face projection follows the normal sign");
    PlateObstacle ell;
    ell.pieces = {{{0, 0}, {2, 0}, {2, 1}, {0, 1}}, {{0, 1}, {1, 1}, {1, 2}, {0, 2}}};
    const auto reflex = obstacleMidpoint({ell}, {1.01, .99, 0});
    u.check(reflex.has_value(), "reflex union corner converges within the emitted three passes");
    if (reflex) {
        u.near(reflex->x, 1.02, 1e-15, "reflex corner second pass x");
        u.near(reflex->y, 1.02, 1e-15, "reflex corner first pass y");
        u.check(plateDistance(ell, *reflex) >= ell.halfThickness - obstacleMidpointTolerance(ell),
            "reflex corner result passes the emitted clearance audit");
    }
    u.check(!obstacleMidpoint({square}, {.5, .5, 0}), "multi-pass reference refuses a deep mid-plane midpoint");
    const auto clear = obstacleRimPoint(square, {.99, .5, .03});
    u.check(clear.has_value() && clear->z == .03, "already feasible midpoint is retained");
    const auto rotated = rotatedCopy(square, {2, -3, 0}, {1, 2, 3}, .37);
    const Vec3 midpoint = world(rotated, {.99, .5, 0});
    const auto placed = obstacleRimPoint(rotated, midpoint);
    u.check(placed.has_value(), "arbitrary rotated and translated rim is supported");
    if (placed) {
        u.near(plateDistance(rotated, *placed), .02, 1e-14, "placed initializer remains feasible");
        u.near(dot(*placed - midpoint, rotated.n), 0, 1e-14, "placed initializer retains midpoint normal");
    }
    GeneratedStudy fixture;
    obstacle(fixture, square, 1);
    const auto source = obstacleProcedureText(fixture, 0, 2);
    const auto imported = Authoring::importProgramText(source.toUtf8());
    u.check(imported.valid && imported.opaque.isEmpty() && imported.diagnostics.isEmpty(),
        "complete refinement and rim helper import as typed Program");
    QStringList errors;
    for (const auto &diagnostic : imported.program.validate())
        if (diagnostic.severity == Authoring::Diagnostic::Error)
            errors.append(diagnostic.message);
    u.check(errors.isEmpty(), "refinement operation bindings validate: " + errors.join("; "));
    u.check(!source.contains("vertex[1].on_constraint"), "constraint audit scope is the parent edge");
    GeneratedStudy quadratic = fixture;
    quadratic.model.settings.order = "quadratic";
    u.check(obstacleProjectionText(quadratic).contains(" if fluid_obstacle_mid_changed == 0 then return;\n printf \"ERROR: obstacle divider cannot move in a nonlinear or wrapped model; refinement refused\\n\"; abort;"),
        "nonlinear model refuses every moved divider");
    u.check(source.contains("set edge fluid_obstacle_near 0; return;"), "budget return clears pending selections");
    u.check(source.contains("if fluid_obstacle_mid_valid == 0 and fluid_obstacle_mid_fold == 0 then {")
            && source.contains("then { fluid_obstacle_mid_valid:=0; fluid_obstacle_mid_fold:=1; };")
            && source.contains("WARNING: obstacle refinement skipped %d edges whose divider would fold a facet"),
        "a folding divider skips its edge with a counted warning; other refusals abort");
    const int finite = source.indexOf("if not (fluid_obstacle_mid_x == fluid_obstacle_mid_x and");
    const int parentArea = source.indexOf("if not (fluid_obstacle_tri_area(fluid_obstacle_parent_facet.id) > 0) then {\n   fluid_obstacle_mid_valid:=0; return;");
    const int foldAudit = source.indexOf("fluid_obstacle_mid_fold:=1;");
    u.check(finite > 0 && parentArea > finite && foldAudit > parentArea,
        "non-finite dividers and degenerate parents abort before the fold audit");
    u.check(!source.contains(".length") && source.contains("chord:=sqrt("),
        "selection scan uses coordinate chords, never the calc_edge length attribute");
    u.check(source.contains("cuts:=1;") && source.contains("then cuts:=fluid_obstacle_cuts("),
        "already-refined short edges bypass physical-union crossing calculation");
    u.check(source.contains("fluid_obstacle_midpoint") && source.contains("fluid_obstacle_child_orient"),
        "candidate constraint and orientation audit precedes refinement");
    u.check(source.contains("if facet_count == oldfacets then break;\n  u;"),
        "fold-only passes stop before equiangulation can disturb relaxation");
    u.check(source.indexOf("fluid_obstacle_edge.fluid_obstacle_near:=0;") < source.indexOf("refine edge[fluid_obstacle_edge.id]"),
        "dynamic selection clears inherited child flags before division");
    u.check(source.contains("midvertex:=fluid_obstacle_edge.vertex[2].id"),
        "divider identity uses surviving parent edge head");
    exportCase(u, "touch", fixture, {.99, .5, -.02}, {.99, .5, .02}, {.8, .7, .1});
    exportCase(u, "reversed", fixture, {.99, .5, -.02}, {.99, .5, .02}, {.8, .7, .1}, true);
    exportCase(u, "corner", fixture, {1.005, 1.005, -.02}, {1.005, 1.005, .02}, {.8, .7, .1});
    exportCase(u, "fold-refused", fixture, {.99, .5, -.02}, {.99, .5, .02}, {1.015, .5, .015});
    GeneratedStudy transformed;
    obstacle(transformed, rotated, 1);
    exportCase(u, "rotated", transformed, world(rotated, {.99, .5, -.02}),
        world(rotated, {.99, .5, .02}), world(rotated, {.8, .7, .1}));
    GeneratedStudy blocked = fixture;
    Authoring::Constraint wall;
    wall.authorId = "2";
    wall.sourceLabel = "2";
    const auto container = domedTank({0, .5, 0}, {0, 0, 1}, 1.01, 2, 0, 0);
    wall.formula = containmentFormula(container);
    wall.global = true;
    wall.nonnegative = true;
    blocked.model.constraints.append(wall);
    blocked.freeConstraintIds.insert(wall.authorId);
    u.check(containmentValue(container, {1.02, .5, 0}) < 0, "incompatible rim lies outside actual closed containment");
    exportCase(u, "containment-refused", blocked, {.99, .5, -.02}, {.99, .5, .02}, {.8, .7, .1});
    exportCase(u, "deep-parent", fixture, {.5, .5, -.04}, {.5, .5, .04}, {.8, .7, .1});
    exportCase(u, "under-face", fixture, {-.03, .5, .01}, {.1, .5, .02}, {.05, .8, .1});
    GeneratedStudy reflexStudy;
    obstacle(reflexStudy, ell, 1);
    exportCase(u, "reflex", reflexStudy, {1.01, .99, -.02}, {1.01, .99, .02}, {1.3, 1.4, .1});
    GeneratedStudy crossed;
    PlateObstacle low;
    low.eu = {0, 1, 0};
    low.ev = {0, 0, 1};
    low.n = {1, 0, 0};
    low.pieces = {{{-1.2, -1.2}, {1.2, -1.2}, {1.2, -.6}, {-1.2, -.6}}};
    obstacle(crossed, low, 1);
    low.eu = {-1, 0, 0};
    low.n = {0, 1, 0};
    obstacle(crossed, low, 2);
    exportCase(u, "two-planes", crossed, {-.02, -.02, -.59}, {.02, .02, -.61}, {.2, -.3, -.5});
}
