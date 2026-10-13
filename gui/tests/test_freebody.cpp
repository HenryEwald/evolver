#include "unit.h"
#include "fluid/freebody.h"
#include "fluid/generator.h"
#include "fluid/evaluator.h"
#include "fluid/revolvedprofile.h"
#include "fluidfixture.h"
#include <QFile>
#include <QDir>
#include <limits>
using namespace Fluid;
namespace {
FluidDesign tankDesign()
{
    auto design = FluidDesign::empty();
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
void addVane(FluidDesign &design)
{
    Sketch sketch;
    sketch.id = Authoring::newAuthorId();
    sketch.name = "Vane outline";
    sketch.plane = SketchPlane::YZ;
    const QVector<QPointF> outline{{0, -12}, {12, -12}, {12, 12}, {0, 12},
                                  {0, 9.5}, {8.5, 9.5}, {8.5, -6}, {0, -6}};
    for (int i = 0; i < outline.size(); ++i) {
        sketch.points.append({i, outline[i].x(), outline[i].y()});
        SketchEntity entity;
        entity.id = i;
        entity.kind = EntityKind::Line;
        entity.a = i;
        entity.b = (i + 1) % outline.size();
        sketch.entities.append(entity);
    }
    design.sketches.append(sketch);
    Feature vane;
    vane.id = Authoring::newAuthorId();
    vane.name = "Vanes";
    vane.kind = FeatureKind::Plate;
    vane.role = Role::Obstacle;
    vane.sketch = sketch.id;
    vane.dims = {{"half_thickness", "0.2"}, {"copies", "4"}};
    design.features.append(vane);
}
void evidence(Unit &unit, const QString &name, const GeneratedStudy &study)
{
    const auto directory = qEnvironmentVariable("EVOLVER_TANK_EVIDENCE_DIR");
    if (directory.isEmpty())
        return;
    QDir().mkpath(directory);
    QFile file(QDir(directory).filePath(name + ".fe"));
    const auto bytes = emitDatafile(study);
    unit.check(!bytes.isEmpty() && file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size(), "export CLI fixture " + name);
}

}
UNIT_SUITE(fluidGeneratorFreeBody)
{
    auto design = tankDesign();
    auto study = generate(design);
    u.check(study.errors.isEmpty(), "film-separated gas generation: " + study.errors.join("; "));
    if (!study.errors.isEmpty())
        return;
    u.check(study.model.constraints.size() == 1 && study.model.constraints[0].global && study.model.constraints[0].nonnegative,
            "one global NONNEGATIVE containment");
    const auto expected = domedTank({}, {0, 0, 1}, 0.01 * (1 / study.scales.L0), 0.012 * (1 / study.scales.L0), 0.5, 0.5);
    u.check(study.model.constraints[0].formula == containmentFormula(expected), "exact scaled containment formula");
    u.check(std::none_of(study.model.methodInstances.cbegin(), study.model.methodInstances.cend(), [](const auto &i) {
        return i.name.startsWith("wetting_");
    }), "zero angle has no wetting method");
    u.near(study.model.bodies[0].targetVolume->toDouble(), 4 * std::acos(-1.0) * std::pow(0.004 / study.scales.L0, 3) / 3,
           1e-12, "gas target volume scaled");
    evidence(u, "tank", study);
    design.gravity.enabled = true;
    u.check(generate(design).errors.isEmpty(), "container supplies gravity support");
    design.gravity.enabled = false;
    addVane(design);
    study = generate(design);
    u.check(study.errors.isEmpty(), "four-vane generation: " + study.errors.join("; "));
    u.check(study.model.constraints.size() == 3 && study.obstacles.size() == 4 && study.containers.size() == 1,
        "four vane copies use two physical plane fields and one container");
    u.check(std::all_of(study.model.constraints.cbegin(), study.model.constraints.cend(), [](const auto &c) { return c.global; }), "all applicable declarations global");
    u.check(study.model.settings.constraintTolerance == "1e-8", "obstacle projection tolerance");
    bool hooks = true;
    int refinements = 0, checks = 0;
    for (const auto &statement : study.program.statements) {
        if (statement.kind != Authoring::Statement::Kind::Command)
            continue;
        int go = 0;
        for (int i = 0; i < statement.body.size(); ++i) {
            const auto &operation = statement.body[i];
            const auto callee = study.program.variable(operation.variable);
            if (callee && callee->name == "fluid_obstacle_refine")
                ++refinements;
            if (callee && callee->name == "fluid_obstacle_check")
                ++checks;
            if (operation.actionId.startsWith("mesh.refine") || (operation.actionId == "evolve.go" && ++go % 2 == 0))
                hooks = hooks && i + 1 < statement.body.size() && study.program.variable(statement.body[i + 1].variable)
                    && study.program.variable(statement.body[i + 1].variable)->name == "fluid_obstacle_refine";
        }
    }
    u.check(hooks && refinements == 2 && checks == 1, "solve calls follow refinements and second go and end with check");
    QStringList parameters;
    for (const auto &parameter : study.model.parameters)
        parameters.append(parameter.name);
    const auto diagnostics = study.program.validate(parameters);
    QStringList failures;
    for (const auto &diagnostic : diagnostics)
        if (diagnostic.severity == Authoring::Diagnostic::Error)
            failures.append(diagnostic.message);
    u.check(failures.isEmpty(), "obstacle program validates with owned calls: " + failures.join("; "));
    u.check(!emitDatafile(study).isEmpty(), "obstacle study emits without evidence mode");
    evidence(u, "vanes", study);
    design.features[1].dims["radius"] = "9.5";
    u.check(generate(design).errors.join(" ").contains("initial Bubble crosses Vanes"), "oversized start with retained vanes refused");
    design.features[1].dims["radius"] = "4";
    design.features.last().dims["copies"] = "21";
    u.check(generate(design).errors.join(" ").contains("too many containers and obstacles"), "unique global budget refuses 21 copies");
    design.features.last().dims["copies"] = "1.5";
    u.check(generate(design).errors.join(" ").contains("copy count"), "fractional copy count refused");
    design.features.last().dims["copies"] = "4";
    design.features.last().dims["copy_axis_dir"] = "0,0";
    u.check(generate(design).errors.join(" ").contains("three comma"), "malformed copy axis refused");
    design.features.last().dims["copy_axis_dir"] = "0,0,0";
    u.check(generate(design).errors.join(" ").contains("axis must"), "zero copy axis refused");
    auto pair = tankDesign();
    pair.mesh.targetLength = "0.3";
    pair.features[1].dims["radius"] = "1";
    pair.features[1].origin.x = "-3";
    auto other = pair.features[1];
    other.id = Authoring::newAuthorId();
    other.name = "Other bubble";
    other.origin.x = "3";
    pair.features.append(other);
    study = generate(pair);
    u.check(study.errors.isEmpty() && study.model.bodies.size() == 2 && study.model.constraints.size() == 1
        && study.model.constraints[0].global && study.containers.size() == 1, "two bodies share one universal containment");
    evidence(u, "shared-tank", study);
    pair.features[1].origin.x = "0";
    pair.features[2].origin.x = "30";
    auto secondTank = pair.features[0];
    secondTank.id = Authoring::newAuthorId();
    secondTank.name = "Other tank";
    secondTank.origin.x = "30";
    pair.features.append(secondTank);
    pair.angles.append({other.fluid, secondTank.id, "0"});
    study = generate(pair);
    u.check(study.errors.isEmpty() && study.model.constraints.size() == 2 && study.containers.size() == 2,
            "two disjoint containers generate: " + study.errors.join("; "));
    u.check(std::none_of(study.model.constraints.cbegin(), study.model.constraints.cend(), [](const auto &c) { return c.global; }), "nonuniversal membership stays local");
    u.check(std::all_of(study.model.vertices.cbegin(), study.model.vertices.cend(), [](const auto &v) { return v.properties.constraints.size() == 1; })
        && std::all_of(study.model.edges.cbegin(), study.model.edges.cend(), [](const auto &e) { return e.properties.constraints.size() == 1; })
        && std::all_of(study.model.facets.cbegin(), study.model.facets.cend(), [](const auto &f) { return f.properties.constraints.size() == 1; }), "local memberships survive composition on all elements");
    evidence(u, "disjoint-tanks", study);
    const auto originalDeclarations = study.model.constraints;
    auto joined = tankDesign();
    joined.mesh.targetLength = "0.1";
    auto leftTank = joined.features[0];
    leftTank.origin.x = "-2";
    leftTank.dims["radius"] = "2.3";
    auto rightTank = leftTank;
    rightTank.id = Authoring::newAuthorId();
    rightTank.name = "Right tank";
    rightTank.origin.x = "2";
    auto leftBody = joined.features[1];
    leftBody.kind = FeatureKind::Box;
    leftBody.origin = {"-0.5", "0", "-0.2"};
    leftBody.dims = {{"width", "1"}, {"depth", "0.4"}, {"height", "0.4"}};
    auto rightFluid = joined.fluids[1];
    rightFluid.id = Authoring::newAuthorId();
    rightFluid.name = "Right gas";
    joined.fluids.append(rightFluid);
    auto rightBody = leftBody;
    rightBody.id = Authoring::newAuthorId();
    rightBody.name = "Right bubble";
    rightBody.origin.x = "0.5";
    rightBody.fluid = rightFluid.id;
    joined.features = {leftTank, rightTank, leftBody, rightBody};
    joined.angles = {{leftBody.fluid, leftTank.id, "0"}, {leftBody.fluid, rightTank.id, "0"},
                     {rightBody.fluid, leftTank.id, "0"}, {rightBody.fluid, rightTank.id, "0"}};
    joined.tensions = {{leftBody.fluid, rightBody.fluid, "72.75"}};
    const auto welded = generate(joined);
    u.check(welded.errors.isEmpty(), "shared facets with distinct containment membership: " + welded.errors.join("; "));
    int sharedFacets = 0;
    bool memberships = true;
    QMap<Id, const Authoring::Vertex *> weldedVertices;
    QMap<Id, const Authoring::Edge *> weldedEdges;
    QMap<Id, const Authoring::Facet *> weldedFacets;
    for (const auto &vertex : welded.model.vertices)
        weldedVertices[vertex.authorId] = &vertex;
    for (const auto &edge : welded.model.edges)
        weldedEdges[edge.authorId] = &edge;
    for (const auto &facet : welded.model.facets)
        weldedFacets[facet.authorId] = &facet;
    if (welded.model.bodies.size() == 2)
        for (const auto &a : welded.model.bodies[0].boundary)
            for (const auto &b : welded.model.bodies[1].boundary) {
                if (a.target != b.target)
                    continue;
                ++sharedFacets;
                const auto facet = weldedFacets.value(a.target);
                memberships = memberships && a.reversed != b.reversed && facet->properties.constraints.size() == 2;
                for (const auto &edgeRef : facet->boundary) {
                    const auto edge = weldedEdges.value(edgeRef.target);
                    memberships = memberships && edge->properties.constraints.size() == 2
                        && weldedVertices.value(edge->tail)->properties.constraints.size() == 2
                        && weldedVertices.value(edge->head)->properties.constraints.size() == 2;
                }
            }
    u.check(sharedFacets > 0 && memberships, "welded vertices, edges and shared facets retain both local fields");
    evidence(u, "shared-facets", welded);
    auto reverseBodies = pair;
    std::swap(reverseBodies.features[1], reverseBodies.features[2]);
    const auto ordered = generate(reverseBodies);
    u.check(ordered.errors.isEmpty() && ordered.containerFeatures == QVector<Id>{pair.features[0].id, pair.features.last().id},
            "descriptor provenance follows feature order even when body order reverses");
    bool declarationsOrdered = ordered.model.constraints.size() == originalDeclarations.size();
    for (int i = 0; i < ordered.model.constraints.size() && declarationsOrdered; ++i)
        declarationsOrdered = ordered.model.constraints[i].formula == originalDeclarations[i].formula
            && ordered.model.constraints[i].sourceLabel == originalDeclarations[i].sourceLabel;
    u.check(declarationsOrdered, "free declaration formulas and labels follow feature order when bodies reverse");
    auto wet = tankDesign();
    wet.features[1].kind = FeatureKind::Cylinder;
    wet.features[1].dims = {{"radius", "10"}, {"height", "4"}};
    wet.features[1].origin.z = "-2";
    wet.angles[0].degrees = "30";
    study = generate(wet);
    u.check(study.errors.isEmpty(), "actually coincident cylinder wetting: " + study.errors.join("; "));
    u.check(std::any_of(study.model.methodInstances.cbegin(), study.model.methodInstances.cend(), [](const auto &i) { return i.name.startsWith("wetting_"); }), "angle30 preserves wetting path");
    u.check(study.model.constraints.size() == 2 && study.containers.size() == 1, "contact and guard without duplicate containment");
    evidence(u, "wet-cylinder", study);
    auto bubble = tankDesign().features[1];
    bubble.id = Authoring::newAuthorId();
    auto gas = wet.fluids[1];
    gas.id = Authoring::newAuthorId();
    gas.name = "Other gas";
    wet.fluids.append(gas);
    bubble.fluid = gas.id;
    bubble.dims["radius"] = "1";
    wet.features.append(bubble);
    wet.mesh.targetLength = "0.3";
    wet.tensions.append({wet.features[1].fluid, gas.id, "72.75"});
    wet.angles.append({gas.id, wet.features[0].id, "0"});
    study = generate(wet);
    u.check(study.errors.isEmpty() && study.model.constraints.size() == 3, "mixed film and wet bodies: " + study.errors.join("; "));
    u.check(std::none_of(study.model.constraints.cbegin(), study.model.constraints.cend(), [](const auto &c) { return c.global; }), "mixed design keeps film containment local");
    int lastExisting = 0, firstFree = std::numeric_limits<int>::max();
    for (const auto &constraint : study.model.constraints)
        if (study.freeConstraintIds.contains(constraint.authorId))
            firstFree = std::min(firstFree, constraint.sourceLabel.toInt());
        else
            lastExisting = std::max(lastExisting, constraint.sourceLabel.toInt());
    u.check(firstFree > lastExisting, "new free labels follow retained contact and guard labels");
    evidence(u, "mixed", study);
    auto duplicate = tankDesign();
    auto sameTank = duplicate.features[0];
    sameTank.id = Authoring::newAuthorId();
    duplicate.features.append(sameTank);
    duplicate.angles.append({duplicate.features[1].fluid, sameTank.id, "0"});
    study = generate(duplicate);
    u.check(study.errors.isEmpty() && study.model.constraints.size() == 1 && study.model.constraints[0].global && study.containers.size() == 1,
            "identical global fields actually deduplicate before emission");
    evidence(u, "duplicate", study);
    auto largeAxis = tankDesign();
    largeAxis.features[0].rotationAxis = {"0", "0", "1e200"};
    u.check(generate(largeAxis).errors.isEmpty(), "finite large axis normalized with hypot");
    largeAxis.features[0].rotationDegrees = "1e308";
    u.check(generate(largeAxis).errors.isEmpty(), "huge finite degree conversion keeps both CAD and field frames finite");
    auto enclosed = tankDesign();
    enclosed.features[1].kind = FeatureKind::Cylinder;
    enclosed.features[1].dims = {{"radius", "10"}, {"height", "4"}};
    enclosed.features[1].origin.z = "-2";
    enclosed.angles[0].degrees = "30";
    Feature internalPlate;
    internalPlate.id = Authoring::newAuthorId();
    internalPlate.name = "Internal plate";
    internalPlate.kind = FeatureKind::Plate;
    internalPlate.role = Role::Obstacle;
    internalPlate.dims = {{"width", "1"}, {"depth", "1"}, {"half_thickness", "0.02"}};
    enclosed.features.append(internalPlate);
    u.check(generate(enclosed).errors.join(" ").contains("initial Bubble crosses Internal plate"),
            "closed wetted-body mesh detects wholly enclosed plate");
    auto pinned = bridgeDesign(true);
    pinned.gravity.enabled = false;
    auto surrounding = tankDesign().features[0];
    pinned.features.append(surrounding);
    pinned.angles.append({pinned.features[2].fluid, surrounding.id, "0"});
    u.check(generate(pinned).errors.join(" ").contains("parameter boundaries"), "global containment plus pinned boundaries explicitly refused");
    auto revolved = tankDesign();
    revolved.mesh.targetLength = "0.3";
    revolved.features[1].dims["radius"] = "1";
    revolved.features[0].kind = FeatureKind::Revolve;
    revolved.features[0].origin = {"3", "4", "5"};
    revolved.features[0].rotationAxis = {"0", "1", "0"};
    revolved.features[0].rotationDegrees = "90";
    revolved.features[1].origin = revolved.features[0].origin;
    Sketch meridian;
    meridian.id = Authoring::newAuthorId();
    meridian.points = {{0, -10, 0}, {1, 10, 0}, {2, 10, 8}, {3, -10, 8}};
    for (int i = 0; i < 4; ++i) {
        SketchEntity entity;
        entity.id = i;
        entity.kind = EntityKind::Line;
        entity.a = i;
        entity.b = (i + 1) % 4;
        meridian.entities.append(entity);
    }
    SketchEntity axis;
    axis.id = 4;
    axis.kind = EntityKind::Line;
    axis.a = 0;
    axis.b = 1;
    axis.construction = true;
    meridian.entities.append(axis);
    revolved.sketches = {meridian};
    revolved.features[0].sketch = meridian.id;
    revolved.features[0].axisEntity = axis.id;
    study = generate(revolved);
    u.check(study.errors.isEmpty() && study.containers.size() == 1, "placed rotated closed revolve pipeline: " + study.errors.join("; "));
    if (!study.containers.isEmpty()) {
        u.near(dot(study.containers[0].axis, {0, 0, -1}), 1, 1e-12, "rotated revolve axis");
        u.near(containmentValue(study.containers[0], {0.003 / study.scales.L0, 0.004 / study.scales.L0, 0.005 / study.scales.L0}), 1,
               1e-12, "placed revolve contains its axial centre");
    }
    evidence(u, "revolve", study);
    Sketch arcSketch;
    arcSketch.id = Authoring::newAuthorId();
    const double axisLength = std::hypot(0.3, 0.7);
    const QPointF along(0.3 / axisLength, 0.7 / axisLength);
    const QPointF centre(2.1, 4.4);
    const QPointF low = centre - along * 2;
    const QPointF high = centre + along * 2;
    arcSketch.points = {{0, low.x(), low.y()}, {1, high.x(), high.y()}, {2, centre.x(), centre.y()}};
    SketchEntity spherical;
    spherical.id = 0;
    spherical.kind = EntityKind::Arc;
    spherical.a = 0;
    spherical.b = 1;
    spherical.centre = 2;
    spherical.radius = 2;
    SketchEntity diameter;
    diameter.id = 1;
    diameter.kind = EntityKind::Line;
    diameter.a = 1;
    diameter.b = 0;
    arcSketch.entities = {spherical, diameter};
    revolved.sketches = {arcSketch};
    ConstructionAxis construction;
    construction.id = Authoring::newAuthorId();
    construction.name = "Nonaligned axis";
    construction.point = {"1.2", "2.3", "0"};
    construction.direction = {"0.3", "0.7", "0"};
    revolved.axes = {construction};
    revolved.features[0].sketch = arcSketch.id;
    revolved.features[0].axisEntity = -1;
    revolved.features[0].axisRef = construction.id;
    revolved.features[0].rotationDegrees = "0";
    revolved.features[0].origin = {};
    revolved.features[1].origin = {"2.1", "4.4", "0"};
    revolved.features[1].dims["radius"] = "0.5";
    revolved.mesh.targetLength = "0.1";
    study = generate(revolved);
    u.check(study.errors.isEmpty() && study.containers.size() == 1, "nonaligned construction-axis spherical arc pipeline: " + study.errors.join("; "));
    evidence(u, "arc-revolve", study);
}
