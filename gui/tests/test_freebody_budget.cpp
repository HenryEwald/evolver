#include "unit.h"
#include "sidesignfixture.h"
#include "fluid/generator.h"
#include "fluid/freebody.h"
#include "fluid/evaluator.h"
#include "fluid/revolvedprofile.h"
#include <QRegularExpression>
#include <QDir>
#include <QFile>
using namespace Fluid;
namespace {
FluidDesign tankDesign()
{
    auto design = siDesignFixture();
    design.gravity.enabled = false;
    design.mesh.targetLength = "1";
    design.study.refinements = 1;
    design.fluids[1].density = "0";
    Feature tank;
    tank.id = Authoring::newAuthorId();
    tank.name = "Tank";
    tank.kind = FeatureKind::DomedTank;
    tank.role = Role::Wall;
    tank.dims = {{"radius", "10"}, {"length", "12"}, {"low_aspect", "0.5"}, {"high_aspect", "0.5"}, {"wall", "0.5"}};
    Feature body;
    body.id = Authoring::newAuthorId();
    body.name = "Bubble";
    body.kind = FeatureKind::Sphere;
    body.role = Role::Gas;
    body.fluid = design.fluids[1].id;
    body.dims = {{"radius", "4"}};
    design.features = {tank, body};
    design.angles = {{body.fluid, tank.id, "0"}};
    return design;
}
Solid profileSolid(const Id &id, QVector<ProfileSegment> segments)
{
    Solid solid;
    solid.feature = id;
    solid.role = Role::Wall;
    for (const auto &segment : segments) {
        Face face;
        face.feature = id;
        face.surface.type = SurfaceType::Revolved;
        face.surface.axis = {0, 0, 1};
        auto profile = RevolvedProfile::make({segment}, nullptr);
        if (profile)
            face.surface.profile = std::make_shared<const RevolvedProfile>(*profile);
        solid.faces.append(face);
    }
    return solid;
}
}
UNIT_SUITE(fluidFreeBodyLocalBudget)
{
    auto design = siDesignFixture();
    design.gravity.enabled = false;
    design.mesh.targetLength = "0.3";
    design.study.refinements = 0;
    design.fluids[1].density = "0";
    for (int i = 0; i < 21; ++i) {
        Feature tank;
        tank.id = Authoring::newAuthorId();
        tank.name = "Tank " + QString::number(i);
        tank.kind = FeatureKind::DomedTank;
        tank.role = Role::Wall;
        tank.origin.x = QString::number(30 * i);
        tank.dims = {{"radius", "10"}, {"length", "12"}, {"low_aspect", "0.5"}, {"high_aspect", "0.5"}, {"wall", "0.5"}};
        Feature bubble;
        bubble.id = Authoring::newAuthorId();
        bubble.name = "Bubble " + QString::number(i);
        bubble.kind = FeatureKind::Sphere;
        bubble.role = Role::Gas;
        bubble.fluid = design.fluids[1].id;
        bubble.origin = tank.origin;
        bubble.dims = {{"radius", "1"}};
        design.features.append(tank);
        design.features.append(bubble);
        design.angles.append({bubble.fluid, tank.id, "0"});
    }
    const auto study = generate(design);
    u.check(study.errors.isEmpty(), "21 distinct local containers generate: " + study.errors.join("; "));
    u.check(study.model.bodies.size() == 21 && study.model.constraints.size() == 21
        && study.containers.size() == 21, "declaration count may exceed global cap with separate scopes");
    u.check(std::none_of(study.model.constraints.cbegin(), study.model.constraints.cend(), [](const auto &c) { return c.global; }),
            "all disjoint containment memberships local");
    u.check(std::all_of(study.model.vertices.cbegin(), study.model.vertices.cend(), [](const auto &v) { return v.properties.constraints.size() == 1; }),
            "every initial vertex uses exactly one constraint map member");
    const auto bytes = emitDatafile(study);
    u.check(!bytes.isEmpty(), "local-21 model emits");
    const auto directory = qEnvironmentVariable("EVOLVER_TANK_EVIDENCE_DIR");
    if (!directory.isEmpty()) {
        QFile file(QDir(directory).filePath("local-21.fe"));
        u.check(file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size(), "export actual local-21 CLI fixture");
    }
}
UNIT_SUITE(fluidFreeBodyFields)
{
    auto design = tankDesign();
    design.units.length = "m";
    design.mesh.targetLength = "0.2";
    design.features[1].dims["radius"] = "0.1";
    Feature wall = design.features[0];
    wall.kind = FeatureKind::Revolve;
    wall.revolveDegrees = "360";
    design.features = {wall, design.features[1]};
    Solid sphere;
    sphere.feature = design.features[1].id;
    sphere.role = Role::Gas;
    Face face;
    face.surface.type = SurfaceType::Sphere;
    face.surface.radius = 0.1;
    sphere.faces = {face};
    auto evaluateFields = [&](const Solid &container) {
        Evaluator evaluator(design);
        return freeBodyConstraints(design, {container, sphere}, 1, [&](const QString &expression) {
            return evaluator.value(expression, nullptr).value_or(NAN);
        });
    };
    ProfileSegment line;
    line.kind = EntityKind::Line;
    line.a = {-1, 1};
    line.b = {1, 1};
    auto fields = evaluateFields(profileSolid(wall.id, {line}));
    u.check(fields.errors.isEmpty() && fields.containers.size() == 1, "exact flat cylinder profile");
    if (!fields.containers.isEmpty()) {
        u.near(containmentValue(fields.containers[0], {0.5, 0, 0}), 0.75, 1e-12, "cylinder radial field");
        u.check(containmentValue(fields.containers[0], {0, 0, 1.1}) < 0, "both axial ends clipped");
    }
    line.b = {1, 0};
    fields = evaluateFields(profileSolid(wall.id, {line}));
    u.check(fields.containers.size() == 1, "exact cone profile");
    if (!fields.containers.isEmpty())
        u.check(containmentValue(fields.containers[0], {0, 0, 1.5}) < 0, "cone pole rejects mirrored extrapolation");
    ProfileSegment arc;
    arc.kind = EntityKind::Arc;
    arc.a = {-1, 0};
    arc.b = {1, 0};
    arc.centre = {0, 0};
    arc.radius = 1;
    arc.ccw = false;
    fields = evaluateFields(profileSolid(wall.id, {arc}));
    u.check(fields.containers.size() == 1, "axis-centred arc exact");
    arc.centre.setY(1e-16);
    fields = evaluateFields(profileSolid(wall.id, {arc}));
    u.check(fields.containers.size() == 1, "on-axis roundoff remains exact spherical field");
    ProfileSegment cylinder = line;
    cylinder.a = {11, 0.7};
    cylinder.b = {12.3, 0.7};
    ProfileSegment dome = arc;
    dome.centre = {12.3, 0};
    dome.radius = 0.7;
    dome.a = {12.3, 0.7};
    dome.b = {13, 0};
    sphere.faces[0].surface.point.z = 12;
    fields = evaluateFields(profileSolid(wall.id, {cylinder, dome}));
    u.check(fields.containers.size() == 1 && fields.containers[0].pieces.size() == 2,
            "mixed cylinder and translated sphere continuity uses original endpoint radii");
    sphere.faces[0].surface.point.z = 0;
    cylinder.a = {1e7 - 1, 0.7};
    cylinder.b = {1e7, 0.7};
    dome.centre = {1e7, 0};
    dome.a = {1e7, 0.7};
    dome.b = {1e7 + 0.7, 0};
    sphere.faces[0].surface.point.z = 1e7;
    fields = evaluateFields(profileSolid(wall.id, {cylinder, dome}));
    u.check(fields.containers.size() == 1, "large axial offset mixed profile stays exact with local polynomial origin");
    if (!fields.containers.isEmpty())
        u.near(containmentValue(fields.containers[0], {0, 0, 1e7}), 1, 1e-12, "offset spherical centre avoids expanded polynomial cancellation");
    sphere.faces[0].surface.point.z = 0;
    const auto longTank = domedTank({}, {0, 0, 1}, 0.7, 2e7, 1, 1);
    u.near(containmentValue(longTank, {0.4, 0, 1e7}), (0.49 - 0.16) / 0.49, 1e-12,
           "long axial span avoids radial norm subtraction cancellation");
    u.near(containmentValue(longTank, {0.4, 0, 1e7 + 0.5}), (0.49 - 0.16 - 0.25) / 0.49, 1e-12,
           "long-span dome local polynomial matches analytic half-metre offset");
    const auto directory = qEnvironmentVariable("EVOLVER_TANK_EVIDENCE_DIR");
    if (!directory.isEmpty() && !fields.containers.isEmpty()) {
        QString commands;
        auto function = [&](const QString &name, const Containment &container) {
            QString expression = containmentFormula(container).section(" = ", 0, 0);
            expression.replace(QRegularExpression("\\b([xyz])\\b"), "\\1\\1");
            expression.replace(",", ",\n");
            commands += "function real " + name + "(real xx,real yy,real zz) { return " + expression + "; }\n";
        };
        function("tank_long_probe", longTank);
        function("tank_offset_probe", fields.containers[0]);
        commands += "printf \"TANK_FIELD 0 %.17g\\n\", tank_offset_probe(0,0,1e7)\n";
        commands += "printf \"TANK_FIELD 1 %.17g\\n\", tank_long_probe(.4,0,1e7)\n";
        commands += "printf \"TANK_FIELD 2 %.17g\\n\", tank_long_probe(.4,0,1e7+.5)\nq\nq\n";
        QFile file(QDir(directory).filePath("containment-probes.cmd"));
        u.check(file.open(QIODevice::WriteOnly) && file.write(commands.toUtf8()) == commands.toUtf8().size(), "export fixed analytic long-span CLI probes");
    }
    arc.centre.setY(1e-10);
    fields = evaluateFields(profileSolid(wall.id, {arc}));
    u.check(fields.containers.isEmpty() && fields.unsupportedContainers.contains(wall.id), "genuinely offset arc refused without approximation");
    ProfileSegment spline;
    spline.kind = EntityKind::Spline;
    spline.a = {-1, 1};
    spline.b = {1, 1};
    spline.ctrl = {{-1, 1}, {-1.0 / 3, 0.8}, {1.0 / 3, 0.8}, {1, 1}};
    fields = evaluateFields(profileSolid(wall.id, {spline}));
    u.check(fields.containers.size() == 1 && fields.containers[0].pieces[0].r2.size() == 7, "affine-s Bezier has exact degree-six squared radius");
    spline.ctrl[1].setX(-0.9);
    fields = evaluateFields(profileSolid(wall.id, {spline}));
    u.check(fields.containers.isEmpty() && fields.unsupportedContainers.contains(wall.id), "nonlinear-s Bezier explicitly refused");
    auto malformed = profileSolid(wall.id, {line});
    malformed.faces[0].outwardAway = false;
    fields = evaluateFields(malformed);
    u.check(fields.containers.isEmpty(), "hollow inner surface refused");
    ProfileSegment ledgeLow = line;
    ledgeLow.a = {-1, 1};
    ledgeLow.b = {0, 2};
    ProfileSegment ledgeHigh = line;
    ledgeHigh.a = {0, 1};
    ledgeHigh.b = {1, 1};
    malformed = profileSolid(wall.id, {ledgeLow, ledgeHigh});
    Face ledge;
    ledge.surface.type = SurfaceType::Plane;
    ledge.surface.axis = {0, 0, 1};
    ledge.loops = {{{{1, 0, 0}, {2, 0, 0}, {2, 1, 0}}, {}}};
    malformed.faces.append(ledge);
    fields = evaluateFields(malformed);
    u.check(fields.containers.isEmpty() && fields.unsupportedContainers.contains(wall.id), "internal radial ledge and radius jump refused");
    design.features[0].revolveDegrees = "180";
    fields = evaluateFields(profileSolid(wall.id, {line}));
    u.check(fields.unsupportedContainers.contains(wall.id), "partial revolve film containment refused");
    design = tankDesign();
    design.units.length = "m";
    design.features[0].role = Role::Ghost;
    Feature plate;
    plate.id = Authoring::newAuthorId();
    plate.name = "Plate";
    plate.kind = FeatureKind::Plate;
    plate.role = Role::Obstacle;
    plate.dims = {{"width", "1"}, {"depth", "1"}, {"half_thickness", "0.5"}};
    design.features.append(plate);
    auto obstacleFields = [&](const FluidDesign &document) {
        Evaluator evaluator(document);
        auto initial = sphere;
        initial.feature = document.features[1].id;
        return freeBodyConstraints(document, {initial}, 1, [&](const QString &expression) { return evaluator.value(expression, nullptr).value_or(NAN); });
    };
    auto original = obstacleFields(design);
    QString error;
    auto back = FluidDesign::fromJson(design.toJson(), &error);
    u.check(back && back->features.last().dims.value("half_thickness") == "0.5", "non-mm explicit thickness remains serialized");
    if (back)
        u.near(obstacleFields(*back).obstacles[0].halfThickness, original.obstacles[0].halfThickness, 1e-12, "metre thickness roundtrip physical invariant");
    design.features.last().dims.remove("half_thickness");
    u.near(obstacleFields(design).obstacles[0].halfThickness, 0.0005, 1e-12, "omitted SI thickness is physically0.5mm");
    design.units.length = "cm";
    design.features.last().dims["half_thickness"] = "0.05";
    back = FluidDesign::fromJson(design.toJson(), &error);
    u.check(back && !back->features.last().dims.contains("half_thickness"), "centimetre physical default is sparsely omitted");
    if (back)
        u.near(obstacleFields(*back).obstacles[0].halfThickness, 0.0005, 1e-12, "centimetre omitted default physical invariant");
    PlateObstacle obstacle;
    obstacle.pieces = {{{-0.1, -0.1}, {0.1, -0.1}, {0.1, 0.1}, {-0.1, 0.1}}};
    obstacle.halfThickness = 0.02;
    FreeBodyConstraints clear;
    clear.obstacles = {obstacle};
    clear.obstacleFeatures = {plate.id};
    SurfaceMesh mesh;
    mesh.vertices = {{{-2, -2, 0}, {}}, {{2, -2, 0}, {}}, {{0, 2, 0}, {}}};
    mesh.triangles = {{{0, 1, 2}, 0}};
    u.check(std::all_of(mesh.vertices.cbegin(), mesh.vertices.cend(), [&](const auto &v) { return plateDistance(obstacle, v.p) > 0.02; }), "facet-piercing fixture vertices clear");
    u.check(!freeBodyFeasibility(clear, mesh, 1, design.features[1], design).isEmpty(), "plate wholly enclosed by coplanar facet refused");
    for (auto &vertex : mesh.vertices)
        vertex.p.z = 0.01;
    u.check(!freeBodyFeasibility(clear, mesh, 1, design.features[1], design).isEmpty(), "same-side facet within rounded thickness refused");
    for (auto &vertex : mesh.vertices)
        vertex.p.z = 0.03;
    u.check(freeBodyFeasibility(clear, mesh, 1, design.features[1], design).isEmpty(), "parallel facet beyond thickness remains clear");
    mesh.vertices = {{{-0.05, 0, -1}, {}}, {{0.05, 0, 1}, {}}, {{2, 2, 1}, {}}};
    u.check(std::all_of(mesh.vertices.cbegin(), mesh.vertices.cend(), [&](const auto &v) { return plateDistance(obstacle, v.p) > 0.02; })
        && !freeBodyFeasibility(clear, mesh, 1, design.features[1], design).isEmpty(), "plane-piercing edge refused although all vertices clear");
    clear.obstacles[0].pieces = {{{0, 1e-7}, {100, -1e-7}, {50, 2e-7}}};
    clear.obstacles[0].halfThickness = 1e-12;
    mesh.vertices = {{{0, 0, 0}, {}}, {{100, 0, 0}, {}}, {{50, -1e-7, 0}, {}}};
    u.check(!freeBodyFeasibility(clear, mesh, 1, design.features[1], design).isEmpty(), "skinny coplanar triangles cannot miss nearly parallel edge crossing");
    GeneratedStudy distributed;
    for (int i = 0; i < 21; ++i) {
        Authoring::Constraint constraint;
        constraint.authorId = Authoring::newAuthorId();
        constraint.nonnegative = true;
        distributed.model.constraints.append(constraint);
        distributed.freeConstraintIds.insert(constraint.authorId);
        Authoring::Vertex vertex;
        vertex.properties.constraints = {constraint.authorId};
        distributed.model.vertices.append(vertex);
    }
    freeBodyBudget(distributed);
    u.check(distributed.errors.isEmpty(), "21 distributed local fields do not exceed any element map");
    auto crowded = distributed;
    for (const auto &constraint : crowded.model.constraints)
        crowded.model.vertices[0].properties.constraints.append(constraint.authorId);
    for (int i = 0; i < 3; ++i) {
        Authoring::Constraint contact;
        contact.authorId = Authoring::newAuthorId();
        crowded.model.constraints.append(contact);
        crowded.model.vertices[0].properties.constraints.append(contact.authorId);
    }
    freeBodyBudget(crowded);
    u.check(crowded.errors.join(" ").contains("24 > 23"), "actual element budget includes contact declarations");
    auto mixedBudget = distributed;
    mixedBudget.model.vertices.resize(1);
    mixedBudget.model.vertices[0].properties.constraints.clear();
    for (int i = 0; i < 20; ++i)
        mixedBudget.model.constraints[i].global = true;
    mixedBudget.model.vertices[0].properties.constraints.append(mixedBudget.model.constraints[20].authorId);
    for (int i = 0; i < 3; ++i) {
        Authoring::Constraint contact;
        contact.authorId = Authoring::newAuthorId();
        mixedBudget.model.constraints.append(contact);
        mixedBudget.model.vertices[0].properties.constraints.append(contact.authorId);
    }
    freeBodyBudget(mixedBudget);
    u.check(mixedBudget.errors.join(" ").contains("24 > 23"), "20 globals plus four local and contact fields exceed total capacity");
    mixedBudget.errors.clear();
    mixedBudget.model.vertices[0].properties.constraints.removeLast();
    freeBodyBudget(mixedBudget);
    u.check(mixedBudget.errors.isEmpty(), "20 globals plus three incident fields fit total capacity");
    auto globalBoundary = distributed;
    globalBoundary.model.constraints[0].global = true;
    globalBoundary.model.vertices[1].properties.boundary = Authoring::newAuthorId();
    freeBodyBudget(globalBoundary);
    u.check(globalBoundary.errors.join(" ").contains("parameter boundaries"), "global declarations reject unrelated boundary vertices");
    auto localBoundary = distributed;
    localBoundary.model.vertices[0].properties.boundary = Authoring::newAuthorId();
    freeBodyBudget(localBoundary);
    u.check(localBoundary.errors.join(" ").contains("parameter boundaries"), "local declaration rejects its incident boundary vertex");
    design.features.last().dims["width"] = "1e160";
    design.features.last().dims["depth"] = "1e160";
    u.check(obstacleFields(design).errors.join(" ").contains("finite model"), "derived obstacle segment-square overflow refused");
    design.features.last().dims["width"] = "1e-200";
    design.features.last().dims["depth"] = "1e-200";
    u.check(obstacleFields(design).errors.join(" ").contains("finite model"), "derived obstacle segment-square underflow refused");
    design.features.last().dims = {{"width", "1"}, {"depth", "1"}};
    design.units.system = "dimensionless";
    design.units.lengthScale = "5";
    auto dimensionless = obstacleFields(design);
    u.near(dimensionless.obstacles[0].halfThickness, 0.1, 1e-12, "dimensionless absent default uses lengthScale directly");
    design.features.last().dims["half_thickness"] = "0.02*L";
    back = FluidDesign::fromJson(design.toJson(), &error);
    u.check(back && !back->features.last().dims.contains("half_thickness"), "dimensionless L default omitted");
    if (back)
        u.near(obstacleFields(*back).obstacles[0].halfThickness, obstacleFields(design).obstacles[0].halfThickness, 1e-12,
               "dimensionless L context preserves physical default across roundtrip");
    design.parameters.append({Authoring::newAuthorId(), "L", "6", false});
    u.check(obstacleFields(design).errors.join(" ").contains("L is reserved"), "conflicting dimensionless length-scale context diagnosed");
    back = FluidDesign::fromJson(design.toJson(), &error);
    u.check(back && obstacleFields(*back).errors.join(" ").contains("L is reserved"), "omitting default cannot hide a conflicting context after reload");
    design.features.last().dims["half_thickness"] = "0.1";
    u.check(obstacleFields(design).errors.isEmpty(), "explicit unrelated thickness does not reserve an unused L context");
    auto invalid = tankDesign();
    auto initial = sphere;
    initial.feature = invalid.features[1].id;
    auto direct = [&]() {
        Evaluator evaluator(invalid);
        return freeBodyConstraints(invalid, {initial}, 1, [&](const QString &expression) { return evaluator.value(expression, nullptr).value_or(NAN); });
    };
    invalid.features[0].dims["radius"] = "-1";
    u.check(!direct().errors.isEmpty(), "public helper rejects invalid tank even without evaluated wall solid");
    invalid.features[0].dims["radius"] = "1e160";
    u.check(direct().errors.join(" ").contains("finite model"), "public helper rejects derived dome polynomial overflow");
}
