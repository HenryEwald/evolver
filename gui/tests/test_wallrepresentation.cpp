#include "unit.h"
#include "fluid/generator.h"
#include "fluid/designcommands.h"
#include "fluid/profiles.h"
#include "fluid/wallrepresentation.h"
#include "fluid/vecmath.h"
#include "textreader.h"
#include <QJsonArray>
#include <QFile>
#include <QDir>
#include <QJsonDocument>
using namespace Fluid;

namespace {
FluidDesign cylinderDesign(const QString &representation)
{
    auto d = FluidDesign::empty();
    d.gravity.enabled = false;
    d.units.length = "m";
    d.mesh.targetLength = "0.2";
    Feature tank;
    tank.id = "tank";
    tank.name = "Tank";
    tank.kind = FeatureKind::CylinderTank;
    tank.role = Role::Wall;
    tank.dims = {{"radius", "1"}, {"height", "3"}, {"wall", "0.1"}};
    Feature liquid;
    liquid.id = "liquid";
    liquid.name = "Fill";
    liquid.kind = FeatureKind::Cylinder;
    liquid.fluid = d.fluids[1].id;
    liquid.dims = {{"radius", "1"}, {"height", "1"}};
    d.features = {tank, liquid};
    d.angles = {{liquid.fluid, tank.id, "60"}};
    auto json = d.toJson();
    auto features = json["features"].toArray();
    auto wall = features[0].toObject();
    wall["wall_surface"] = representation;
    features[0] = wall;
    json["features"] = features;
    return *FluidDesign::fromJson(json, nullptr);
}

FluidDesign splineDesign(const QString &representation)
{
    auto d = FluidDesign::empty();
    d.units.length = "m";
    d.gravity.enabled = true;
    d.gravity.direction = {"0.3", "0.4", "-0.8660254037844386"};
    d.mesh.targetLength = "0.2";
    d.axes = {{"axis", "Spin", {}, {"0", "0", "1"}}};
    Sketch liquid;
    liquid.id = "liquid-sketch";
    liquid.plane = SketchPlane::XZ;
    liquid.points = {{0, 0, 0}, {1, 1, 0}, {2, 1.2, 1}, {3, 0, 1},
        {4, 1.1, 0.3333333333333333}, {5, 1.3, 1.3333333333333333}};
    SketchEntity curve{1, EntityKind::Spline, 1, 2};
    curve.fit = {1, 2};
    curve.handles = {4, 5};
    liquid.entities = {{0, EntityKind::Line, 0, 1}, curve,
        {2, EntityKind::Line, 2, 3}, {3, EntityKind::Line, 3, 0}};
    Sketch wall = liquid;
    wall.id = "wall-sketch";
    wall.points[0] = {0, 1.2, 1};
    wall.points[1] = {1, 1, 0};
    wall.points[4] = {4, 1.1, 0.6666666666666667};
    wall.points[5] = {5, 0.9, -0.3333333333333333};
    curve.a = 0;
    curve.b = 1;
    curve.fit = {0, 1};
    curve.handles = {4, 5};
    wall.entities = {curve};
    d.sketches = {wall, liquid};
    Feature f;
    f.id = "wall";
    f.name = "Spline wall";
    f.kind = FeatureKind::Revolve;
    f.role = Role::Wall;
    f.sketch = wall.id;
    f.axisRef = "axis";
    f.profileOpen = true;
    f.dims["profile_index"] = "0";
    Feature fill = f;
    fill.id = "fill";
    fill.name = "Fill";
    fill.sketch = liquid.id;
    fill.role = Role::Liquid;
    fill.fluid = d.fluids[1].id;
    fill.profileOpen = false;
    d.features = {f, fill};
    auto json = d.toJson();
    auto features = json["features"].toArray();
    auto item = features[0].toObject();
    item["wall_surface"] = representation;
    features[0] = item;
    json["features"] = features;
    return *FluidDesign::fromJson(json, nullptr);
}

// Task 62a (I1): a 1 mm liquid cylinder on a floor plate inside a revolved
// wall of radius 1 mm and height 3 mm. With spline = false the wall and the
// liquid side are sketch lines (analytic cylinder, Exact); with spline = true
// they are cubic splines with collinear handles, so the same straight
// cylinder reaches the generator as a Revolved profile (Level-set).
FluidDesign straightWallDesign(bool spline, bool gravity)
{
    auto d = FluidDesign::empty();
    d.units.length = "mm";
    d.gravity.enabled = gravity;
    d.gravity.direction = {"0.3", "0.4", "-0.8660254037844386"};
    d.mesh.targetLength = "0.2";
    d.study.refinements = 2;
    d.study.iterations = 100;
    d.study.tolerance = "1e-12";
    d.axes = {{"axis", "Spin", {}, {"0", "0", "1"}}};
    Sketch liquid;
    liquid.id = "liquid-sketch";
    liquid.plane = SketchPlane::XZ;
    liquid.points = {{0, 0, 0}, {1, 1, 0}, {2, 1, 1}, {3, 0, 1}};
    SketchEntity side{1, EntityKind::Line, 1, 2};
    if (spline) {
        liquid.points.append({4, 1, 1.0 / 3});
        liquid.points.append({5, 1, 4.0 / 3});
        side.kind = EntityKind::Spline;
        side.fit = {1, 2};
        side.handles = {4, 5};
    }
    liquid.entities = {{0, EntityKind::Line, 0, 1}, side, {2, EntityKind::Line, 2, 3}, {3, EntityKind::Line, 3, 0}};
    Sketch wall;
    wall.id = "wall-sketch";
    wall.plane = SketchPlane::XZ;
    wall.points = {{0, 1, 3}, {1, 1, 0}};
    SketchEntity profile{0, EntityKind::Line, 0, 1};
    if (spline) {
        wall.points.append({2, 1, 2});
        wall.points.append({3, 1, -1});
        profile.kind = EntityKind::Spline;
        profile.fit = {0, 1};
        profile.handles = {2, 3};
    }
    wall.entities = {profile};
    d.sketches = {wall, liquid};
    Feature floor;
    floor.id = "floor";
    floor.name = "Floor";
    floor.kind = FeatureKind::Plate;
    floor.role = Role::Wall;
    floor.dims = {{"width", "5"}, {"depth", "5"}, {"thickness", "0.2"}};
    Feature f;
    f.id = "wall";
    f.name = "Wall";
    f.kind = FeatureKind::Revolve;
    f.role = Role::Wall;
    f.sketch = wall.id;
    f.axisRef = "axis";
    f.profileOpen = true;
    f.dims["profile_index"] = "0";
    f.wallSurface = spline ? "levelset" : "exact";
    Feature fill = f;
    fill.id = "fill";
    fill.name = "Fill";
    fill.sketch = liquid.id;
    fill.role = Role::Liquid;
    fill.fluid = d.fluids[1].id;
    fill.profileOpen = false;
    fill.wallSurface = "auto";
    d.features = {floor, f, fill};
    d.angles = {{fill.fluid, "wall", "60"}};
    return d;
}

void saveSample(const QString &name, const GeneratedStudy &study)
{
    const auto directory = qEnvironmentVariable("EVOLVER_TASK53_SAMPLES");
    if (directory.isEmpty() || !study.errors.isEmpty())
        return;
    QDir().mkpath(directory);
    QFile file(directory + "/" + name + ".fe");
    if (file.open(QIODevice::WriteOnly))
        file.write(emitDatafile(study));
}
}

// Task 54's optional CLI evidence fixtures use the production generator and
// retain the Task 53 geometry. Numerical authority remains the Windows CLI.
UNIT_SUITE(wallPhysicsFixtures)
{
    const QString directory = qEnvironmentVariable("EVOLVER_R6_WALL_FIXTURES");
    if (directory.isEmpty())
        return;
    u.check(QDir().mkpath(directory), "create evidence directory");
    for (const QString family : {"cylinder", "spline"}) {
        const QStringList representations = family == "cylinder"
            ? QStringList{"exact", "levelset", "boundary"}
            : QStringList{"levelset", "boundary"};
        for (const QString &representation : representations) {
            auto design = family == "cylinder"
                ? cylinderDesign(representation) : splineDesign(representation);
            design.study.refinements = 3;
            design.study.iterations = 100;
            design.study.tolerance = "1e-12";
            const auto study = generate(design);
            u.check(study.errors.isEmpty(), family + " " + representation + ": " + study.errors.join(';'));
            if (!study.errors.isEmpty())
                continue;
            const QString stem = directory + "/" + family + "-" + representation;
            QFile source(stem + ".evfd");
            u.check(source.open(QIODevice::WriteOnly), "open design " + stem);
            u.check(source.write(design.serialize()) > 0, "write design " + stem);
            QFile generated(stem + ".fe");
            u.check(generated.open(QIODevice::WriteOnly), "open datafile " + stem);
            u.check(generated.write(emitDatafile(study)) > 0, "write datafile " + stem);
        }
    }
}

// A separate equilibrium fixture: floor at z=0, 3 mm wall, 1 mm fill.
// Both profiles follow rho(z)=1+0.1*z+0.01*z^2 in millimetres.
UNIT_SUITE(confinedSplinePhysicsFixtures)
{
    const QString directory = qEnvironmentVariable("EVOLVER_R6_CONFINED_FIXTURES");
    if (directory.isEmpty())
        return;
    u.check(QDir().mkpath(directory), "create confined evidence directory");
    for (const QString representation : {"levelset", "boundary"}) {
        auto design = splineDesign(representation);
        design.units.length = "mm";
        design.gravity.direction = {"0", "0", "-1"};
        design.mesh.targetLength = "0.25";
        design.study.refinements = 1;
        design.study.iterations = 100;
        design.study.tolerance = "1e-12";
        design.sketches[0].points = {{0, 1.39, 3}, {1, 1, 0},
            {4, 1.23, 2}, {5, 0.9, -1}};
        design.sketches[1].points = {{0, 0, 0}, {1, 1, 0}, {2, 1.11, 1},
            {3, 0, 1}, {4, 1.0333333333333333, 0.3333333333333333},
            {5, 1.15, 1.3333333333333333}};
        Feature floor;
        floor.id = "floor";
        floor.name = "Tank floor";
        floor.kind = FeatureKind::Plate;
        floor.role = Role::Wall;
        floor.dims = {{"width", "5"}, {"depth", "5"}, {"thickness", "0.2"}};
        design.features.prepend(floor);
        design.angles = {{design.features.last().fluid, "wall", "60"}};
        const auto study = generate(design);
        u.check(study.errors.isEmpty(), representation + " confined generation: " + study.errors.join(';'));
        if (!study.errors.isEmpty())
            continue;
        bool floorGuard = false;
        for (const auto &constraint : study.model.constraints) {
            if (constraint.nonnegative && constraint.formula == "0*x+0*y+1*z=0") {
                floorGuard = std::all_of(study.model.vertices.cbegin(), study.model.vertices.cend(),
                    [&](const Authoring::Vertex &v) { return !v.properties.boundary.isEmpty()
                        || v.properties.constraints.contains(constraint.authorId); });
            }
        }
        u.check(floorGuard, representation + " physical floor guard applies to every nonboundary liquid vertex");
        const QString stem = directory + "/spline-tank-" + representation;
        QFile source(stem + ".evfd");
        u.check(source.open(QIODevice::WriteOnly) && source.write(design.serialize()) > 0, "save confined design");
        QFile generated(stem + ".fe");
        u.check(generated.open(QIODevice::WriteOnly) && generated.write(emitDatafile(study)) > 0, "save confined datafile");
        QJsonObject metadata;
        metadata["length_scale_m"] = study.scales.L0;
        metadata["wall_height_engine"] = 0.003 / study.scales.L0;
        metadata["floor_guard_nonboundary_vertices"] = floorGuard;
        metadata["floor_guard_label"] = "2";
        metadata["unused_constraint"] = "1";
        QFile record(stem + "-metadata.json");
        u.check(record.open(QIODevice::WriteOnly) && record.write(QJsonDocument(metadata).toJson()) > 0, "save confinement metadata");
    }
}

// Task 62a (I1) gate fixtures: the straight spline wall in Level-set against
// the analytic cylinder in Exact. The CLI runs and tolerance are recorded in
// planning/fluid/validation/R7-fixes/.
UNIT_SUITE(straightSplineWall)
{
    for (const QString representation : {"auto", "levelset", "boundary"}) {
        auto design = straightWallDesign(true, false);
        design.features[1].wallSurface = representation;
        const auto study = generate(design);
        const QString warning = study.warnings.join(';');
        u.check(study.errors.isEmpty(), representation + " spline warning fixture generates: " + study.errors.join(';'));
        u.check(warning.contains("Level-set spline wall failed its reference gate"),
            representation + " discloses the failed spline gate: " + warning);
        u.check(warning.contains("7.8e-3") && warning.contains("1.9e-1") && warning.contains("gate 1e-6") && warning.contains("not validated"),
            representation + " retains spline failure results and fixed tolerance: " + warning);
        u.check(!warning.contains("Use Exact") && !warning.contains("Level-set for validated results"),
            representation + " does not recommend an unavailable or unvalidated spline alternative: " + warning);
        if (representation == "boundary")
            u.check(warning.contains("Boundary wall representation, which is experimental"),
                "Boundary spline also discloses the experimental Boundary representation: " + warning);
    }
    const QString analyticWarning = generate(cylinderDesign("boundary")).warnings.join(';');
    u.check(analyticWarning.contains("Use Exact or Level-set for validated results."),
        "analytic Boundary advice keeps its validated alternatives: " + analyticWarning);
    const QString directory = qEnvironmentVariable("EVOLVER_R7_SPLINE_GATE");
    if (!directory.isEmpty())
        u.check(QDir().mkpath(directory), "create spline gate directory");
    for (bool gravity : {false, true}) {
        for (bool spline : {false, true}) {
            const auto design = straightWallDesign(spline, gravity);
            const QString label = QString(spline ? "spline-levelset" : "line-exact") + (gravity ? "-gravity" : "-zero-g");
            const auto solids = evaluate(design, nullptr);
            bool revolved = false;
            bool cylinder = false;
            for (const auto &solid : solids) {
                if (solid.feature != "wall")
                    continue;
                for (const auto &face : solid.faces) {
                    revolved |= face.surface.type == SurfaceType::Revolved;
                    cylinder |= face.surface.type == SurfaceType::Cylinder;
                }
            }
            u.check(spline ? revolved && !cylinder : cylinder && !revolved, label + " wall surface type");
            const auto study = generate(design);
            u.check(study.errors.isEmpty(), label + " generates: " + study.errors.join(';'));
            bool levelset = false;
            for (const auto &constraint : study.model.constraints)
                levelset |= constraint.formula.startsWith("sqrt(");
            u.check(spline == levelset, label + " wall constraint form");
            if (directory.isEmpty() || !study.errors.isEmpty())
                continue;
            QFile source(directory + "/" + label + ".evfd");
            u.check(source.open(QIODevice::WriteOnly) && source.write(design.serialize()) > 0, "save " + label + " design");
            QFile generated(directory + "/" + label + ".fe");
            u.check(generated.open(QIODevice::WriteOnly) && generated.write(emitDatafile(study)) > 0, "save " + label + " datafile");
        }
    }
}

// Task 62a (I2): the original Task 54 open-side spline tank (splineDesign,
// Level-set, 3 refinements) aborted the engine with ERROR 1258, division by
// zero in the wall constraint's content, after the run had diverged onto the
// axis. Its emitted content field must stay finite on the axis and where
// |y|^2 - s^2 cancels to zero far along it.
UNIT_SUITE(splineFieldNearAxis)
{
    auto design = splineDesign("levelset");
    design.study.refinements = 3;
    design.study.iterations = 100;
    design.study.tolerance = "1e-12";
    const auto study = generate(design);
    u.check(study.errors.isEmpty(), "original spline fixture generates: " + study.errors.join(';'));
    const Authoring::Constraint *wall = nullptr;
    for (const auto &constraint : study.model.constraints) {
        if (constraint.formula.startsWith("sqrt(") && constraint.integrands.content.size() == 3)
            wall = &constraint;
    }
    u.check(wall != nullptr, "the spline wall constraint carries a content field");
    if (!wall)
        return;
    const double far = 1e5;
    const double offset = 1e-7;
    u.check((offset * offset + far * far) - far * far == 0, "the far point cancels |y|^2 - s^2 to zero in double");
    const QVector<Vec3> points = {{0, 0, 0}, {0, 0, 0.5}, {0, 0, 3}, {0, 0, -2}, {0, 0, far},
                                  {offset, 0, far}, {0, 3 * offset, -far}};
    for (int j = 0; j < 3; ++j) {
        TestText::TextReader reader(wall->integrands.content[j]);
        const auto component = reader.parse();
        u.check(!reader.failed(), QString("content component %1 reads back").arg(j + 1));
        if (reader.failed())
            continue;
        bool finite = true;
        for (const auto &p : points) {
            const double v[6] = {p.x, p.y, p.z, 0, 0, -1};
            finite &= std::isfinite(component(v));
        }
        u.check(finite, QString("content component %1 is finite on and near the axis").arg(j + 1));
    }
}

UNIT_SUITE(wallRepresentations)
{
    for (const QString representation : {"exact", "levelset", "boundary"}) {
        const auto d = cylinderDesign(representation);
        const auto stored = d.toJson()["features"].toArray()[0].toObject();
        u.check(stored["wall_surface"].toString() == representation, "wall representation round trips " + representation);
        const auto study = generate(d);
        u.check(study.errors.isEmpty(), "cylinder " + representation + ": " + study.errors.join(';'));
        if (representation == "boundary") {
            u.check(study.model.boundaries.size() == 2, "contact loop uses two seam charts");
            u.check(study.model.settings.metricView.interpBdryParam, "boundary parameters interpolate within each chart");
            bool contact = false;
            bool exclusive = true;
            for (const auto &vertex : study.model.vertices) {
                if (vertex.properties.boundary.isEmpty())
                    continue;
                contact = true;
                exclusive &= vertex.coordinates.size() == 2 && vertex.properties.constraints.isEmpty();
            }
            u.check(contact && exclusive, "boundary contact vertices carry only two parameters");
            bool local = true;
            int seams = 0;
            QMap<Id, const Authoring::Vertex *> vertices;
            for (const auto &vertex : study.model.vertices)
                vertices[vertex.authorId] = &vertex;
            for (const auto &edge : study.model.edges) {
                if (edge.properties.boundary.isEmpty())
                    continue;
                const auto tail = vertices.value(edge.tail);
                const auto head = vertices.value(edge.head);
                if (tail->properties.boundary == head->properties.boundary)
                    local &= std::fabs(tail->coordinates[1].toDouble() - head->coordinates[1].toDouble()) <= M_PI;
                else {
                    ++seams;
                    local &= edge.properties.boundary == tail->properties.boundary || edge.properties.boundary == head->properties.boundary;
                }
            }
            u.check(local && seams == 2, "two chart transitions use endpoint extrapolation; same-chart edges never wrap");
            const auto exact = generate(cylinderDesign("exact"));
            const auto content = exact.model.constraints[2].integrands.content;
            bool signs = content.size() == 3;
            for (const auto &boundary : study.model.boundaries) {
                signs &= boundary.integrands.energy.size() == 3 && boundary.integrands.content.size() == 3;
                for (int j = 0; j < 3 && signs; ++j)
                    signs &= content[j] == "-(" + boundary.integrands.content[j] + ")";
            }
            u.check(signs, "boundary content negates the constraint form and energy attaches to boundary");
            QSet<QString> labels;
            for (const auto &wall : study.reportWalls)
                labels.insert(wall.label);
            u.check(labels.size() == study.reportWalls.size(), "report identities distinguish boundary and constraint walls");
        }
        saveSample("cylinder-" + representation, study);
    }
    // Task 62a (C1, I1): experimental families are labelled and warned on every Generate.
    u.check(wallRepresentationLabels(false).value(2) == "Boundary (experimental)" && wallRepresentationLabels(false).value(3) == "Level-set",
        "Boundary is labelled experimental; Level-set on an analytic wall is not");
    u.check(wallRepresentationLabels(true).value(3) == "Level-set (experimental)" && wallRepresentationLabels(true).value(0).contains("experimental"),
        "Level-set and Auto are labelled experimental on a spline wall");
    u.check(wallRepresentationKey("Boundary (experimental)") == "boundary" && wallRepresentationKey("Level-set (experimental)") == "levelset"
        && wallRepresentationKey("Boundary").isEmpty(), "labels map back to the persisted keys");
    const auto boundaryWarning = generate(cylinderDesign("boundary")).warnings.join(';');
    u.check(boundaryWarning.contains("Boundary wall representation, which is experimental"), "a Boundary wall warns on Generate: " + boundaryWarning);
    u.check(!generate(cylinderDesign("levelset")).warnings.join(';').contains("experimental"), "an analytic Level-set wall does not warn");
    for (const QString representation : {"auto", "levelset", "boundary"}) {
        const auto warning = generate(splineDesign(representation)).warnings.join(';');
        u.check(warning.contains("experimental"), "a spline wall warns on Generate (" + representation + "): " + warning);
    }
    auto legacy = cylinderDesign("auto");
    u.check(!legacy.toJson()["features"].toArray()[0].toObject().contains("wall_surface"), "Auto keeps legacy serialization");
    auto invalid = legacy.toJson();
    auto invalidFeatures = invalid["features"].toArray();
    auto invalidWall = invalidFeatures[0].toObject();
    invalidWall["wall_surface"] = "unknown";
    invalidFeatures[0] = invalidWall;
    invalid["features"] = invalidFeatures;
    u.check(!FluidDesign::fromJson(invalid, nullptr), "unknown wall representation is refused");
    legacy.features[0].wallSurface = "unknown";
    u.check(generate(legacy).errors.join(';').contains("unknown wall representation"), "programmatic unknown representation is refused by generation");
    for (const QString representation : {"auto", "levelset", "boundary", "exact"}) {
        const auto d = splineDesign(representation);
        const auto study = generate(d);
        if (representation == "exact") {
            u.check(!study.errors.isEmpty(), "Exact refuses a nonanalytic spline wall");
            continue;
        }
        u.check(study.errors.isEmpty(), "spline " + representation + ": " + study.errors.join(';'));
        if (representation == "auto")
            u.check(study.model.boundaries.isEmpty(), "Auto uses Level-set after the Task50 gate failure");
        saveSample("spline-" + representation, study);
    }
    auto tilted = splineDesign("boundary");
    for (auto &feature : tilted.features) {
        feature.origin = {"0.25", "0.125", "0.4"};
        feature.rotationAxis = {"0", "1", "0"};
        feature.rotationDegrees = "30";
    }
    const auto large = generate(tilted);
    u.check(large.errors.isEmpty(), "tilted and translated spline fields generate: " + large.errors.join(';'));
    saveSample("spline-tilted", large);
    const auto walls = evaluate(tilted, nullptr);
    bool onlyFace = !walls.isEmpty();
    for (const auto &solid : walls) {
        for (const auto &face : solid.faces) {
            if (face.surface.type != SurfaceType::Revolved)
                continue;
            onlyFace &= face.surface.profile && face.surface.profile->pieceCount() == 1;
        }
    }
    u.check(onlyFace, "revolved spline surfaces retain only their own wall-face profile");
    if (walls.size() == 2) {
        const auto &wall = walls[0].faces[0];
        const auto &liquid = walls[1].faces[1];
        u.check(wall.outwardAway != liquid.outwardAway && dot(wall.outward, liquid.outward) < -1 + 1e-10,
            "opposite radial normals are independent of the patch grid orientation");
    }
    for (const QString representation : {"boundary", "levelset"}) {
        auto displaced = splineDesign(representation);
        displaced.features[0].variableOffset = "height";
        u.check(generate(displaced).errors.join(';').contains("Variable wall offset"), "spline offset refuses incomplete runtime fields " + representation);
    }
    auto displacedCylinder = cylinderDesign("boundary");
    displacedCylinder.features[0].variableOffset = "height";
    u.check(generate(displacedCylinder).errors.join(';').contains("Variable wall offset"), "Boundary cylinder offset is refused explicitly");
    auto pair = cylinderDesign("boundary");
    const auto single = generate(pair);
    auto secondWall = pair.features[0];
    secondWall.id = "second-wall";
    secondWall.origin.x = "4";
    auto secondFill = pair.features[1];
    secondFill.id = "second-fill";
    secondFill.origin.x = "4";
    pair.features.append(secondWall);
    pair.features.append(secondFill);
    const auto combined = generate(pair);
    u.check(combined.errors.isEmpty() && combined.model.vertices.size() == 2 * single.model.vertices.size(),
        "body composition welds parameter vertices by their physical position: " + combined.errors.join(';'));
    QSet<QString> selectors;
    for (const auto &statement : combined.program.statements) {
        for (const auto &operation : statement.body) {
            if (operation.actionId == "mesh.refine_selected" && operation.arguments.value("selector").contains("on_boundary"))
                selectors.insert(operation.arguments.value("selector"));
        }
    }
    u.check(selectors.contains("edge where on_boundary 1 or on_boundary 2") && selectors.contains("edge where on_boundary 3 or on_boundary 4"),
        "body composition remaps both boundary refinement selectors");
    saveSample("cylinder-pair", combined);
}

UNIT_SUITE(wallFrameAndSharedRing)
{
    for (const QString representation : {"levelset", "boundary"}) {
        const auto reference = generate(splineDesign(representation));
        auto contactCount = [](const GeneratedStudy &study) {
            int count = 0;
            for (const auto &vertex : study.model.vertices) {
                bool contact = !vertex.properties.boundary.isEmpty();
                for (const auto &id : vertex.properties.constraints) {
                    const auto constraint = study.model.constraint(id);
                    contact |= constraint && !constraint->nonnegative && !constraint->nonpositive;
                }
                count += contact;
            }
            return count;
        };
        for (const QString frame : {"shifted", "reversed", "shifted-reversed"}) {
            auto d = splineDesign(representation);
            if (frame.contains("shifted")) {
                d.features[0].origin.z = "0.5";
                for (auto &point : d.sketches[0].points)
                    point.y -= 0.5;
            }
            if (frame.contains("reversed")) {
                d.axes.append({"reverse-axis", "Reverse", {}, {"0", "0", "-1"}});
                d.features[0].axisRef = "reverse-axis";
            }
            const auto study = generate(d);
            const QString label = representation + " " + frame;
            u.check(study.errors.isEmpty(), label + " coincident wall generates: " + study.errors.join(';'));
            u.check(contactCount(reference) > 0 && contactCount(study) == contactCount(reference),
                label + " preserves every contact vertex despite a different wall frame");
            saveSample("spline-" + representation + "-" + frame, study);
        }
    }
    auto shared = cylinderDesign("exact");
    auto upper = shared.features[1];
    upper.id = "upper-fill";
    upper.origin.z = "1";
    shared.features.append(upper);
    shared.tensions = {{upper.fluid, upper.fluid, "72.75"}};
    const auto exact = generate(shared);
    bool commonInterface = false;
    if (exact.model.bodies.size() == 2) {
        for (const auto &a : exact.model.bodies[0].boundary) {
            for (const auto &b : exact.model.bodies[1].boundary)
                commonInterface |= a.target == b.target && a.reversed != b.reversed;
        }
    }
    u.check(exact.errors.isEmpty() && commonInterface, "stacked cylinders have an actual shared contact-ring interface in Exact: " + exact.errors.join(';'));
    shared.features[0].wallSurface = "boundary";
    const auto boundary = generate(shared);
    u.check(boundary.errors.join(';').contains("Boundary walls cannot compose shared contact vertices"),
        "Boundary composition explicitly refuses the shared contact ring before losing oriented integrands");
    u.check(emitDatafile(boundary).isEmpty(), "refused shared Boundary contact produces no datafile");
}
