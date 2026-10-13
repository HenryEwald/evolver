#include "unit.h"
#include "fluid/seedmesh.h"
#include "fluid/obstacleprofiles.h"
#include "fluid/freebody.h"
#include "fluid/generator.h"
#include "fluid/evaluator.h"
#include "fluid/obstacleunion.h"
#include <QMap>
#include <QDir>
#include <QFile>
#include <QRegularExpression>
#include <algorithm>
using namespace Fluid;
namespace {
FluidDesign seedDesign()
{
    auto design = FluidDesign::empty();
    design.units.system = "dimensionless";
    design.gravity.enabled = false;
    design.study.refinements = 0;
    design.mesh.targetLength = "0.2";
    Feature body;
    body.id = Authoring::newAuthorId();
    body.name = "Bubble";
    body.kind = FeatureKind::Sphere;
    body.role = Role::Gas;
    body.fluid = design.fluids[1].id;
    body.origin = {"0", "0", "0.1"};
    body.dims = {{"radius", "(3*1.1728612573401895/(4*pi))^(1/3)"},
        {"target_volume", "1.1728612573401895"}, {"seed_mesh", "cube"}};
    design.features = {body};
    return design;
}
void loop(Sketch &sketch, const QVector<QPointF> &points)
{
    const int start = sketch.points.size();
    for (int i = 0; i < points.size(); ++i) {
        sketch.points.append({start + i, points[i].x(), points[i].y()});
        SketchEntity entity;
        entity.id = start + i;
        entity.kind = EntityKind::Line;
        entity.a = start + i;
        entity.b = start + (i + 1) % points.size();
        sketch.entities.append(entity);
    }
}
QPair<FluidDesign, Feature> vaneProfiles()
{
    auto design = seedDesign();
    Sketch sketch;
    sketch.id = Authoring::newAuthorId();
    sketch.plane = SketchPlane::YZ;
    loop(sketch, {{0, -1.2}, {1.2, -1.2}, {1.2, 0.6}, {0.85, 0.6}, {0.85, -0.6}, {0, -0.6}});
    loop(sketch, {{0, 0.95}, {1.2, 0.95}, {1.2, 1.2}, {0, 1.2}});
    design.sketches = {sketch};
    Feature vane;
    vane.id = Authoring::newAuthorId();
    vane.name = "Vane";
    vane.role = Role::Obstacle;
    vane.kind = FeatureKind::Plate;
    vane.sketch = sketch.id;
    vane.dims = {{"profile_indices", "0,1"}, {"copies", "4"}, {"half_thickness", "0.02"}};
    design.features.append(vane);
    return {design, vane};
}
void compareHandSeed(Unit &unit, const SurfaceMesh &mesh)
{
    QDir root = QDir::current();
    while (!root.exists("fe/vanetank.fe") && root.cdUp()) { }
    QFile reference(root.filePath("fe/vanetank.fe"));
    unit.check(reference.open(QIODevice::ReadOnly), "read actual hand reference seed");
    if (!reference.isOpen())
        return;
    const double half = std::cbrt(0.2 * (std::acos(-1.0) * 1.2 + 4 * std::acos(-1.0) * 0.5 / 3)) / 2;
    QMap<int, Vec3> vertices;
    QMap<int, QPair<int, int>> edges;
    QVector<QVector<int>> faces;
    QString section;
    bool valid = true;
    for (auto line : QString::fromUtf8(reference.readAll()).split('\n')) {
        line = line.section("//", 0, 0).trimmed();
        if (line == "vertices" || line == "edges" || line == "faces" || line == "bodies") {
            section = line;
            continue;
        }
        if (line.isEmpty() || section.isEmpty())
            continue;
        if (section == "bodies")
            break;
        const auto fields = line.split(QRegularExpression("\\s+"));
        bool idValid = false;
        const int id = fields[0].toInt(&idValid);
        valid = valid && idValid;
        if (section == "vertices" && fields.size() == 4) {
            Vec3 point;
            double *components[] = {&point.x, &point.y, &point.z};
            for (int i = 0; i < 3; ++i) {
                const QString expected = i == 2 ? "H0+Z0" : "H0";
                valid = valid && (fields[i + 1] == expected || fields[i + 1] == "-" + expected);
                *components[i] = (fields[i + 1].startsWith('-') ? -half : half) + (i == 2 ? 0.1 : 0);
            }
            vertices[id] = point;
        } else if (section == "edges" && fields.size() == 3) {
            edges[id] = {fields[1].toInt(), fields[2].toInt()};
        } else if (section == "faces" && fields.size() == 4) {
            QVector<int> triangle;
            for (int i = 1; i < 4; ++i) {
                const int edge = fields[i].toInt();
                triangle.append(edge > 0 ? edges[edge].first : edges[-edge].second);
            }
            faces.append(triangle);
        } else {
            valid = false;
        }
    }
    unit.check(valid && vertices.size() == 8 && edges.size() == 18 && faces.size() == 12,
        "independently decode hand vertices, oriented edges and faces");
    if (!valid || vertices.size() != 8 || faces.size() != 12)
        return;
    bool coordinates = true;
    for (auto vertex = vertices.cbegin(); vertex != vertices.cend(); ++vertex)
        coordinates = coordinates && std::any_of(mesh.vertices.cbegin(), mesh.vertices.cend(), [&](const auto &candidate) {
            return norm(candidate.p - vertex.value()) < 1e-14;
        });
    unit.check(coordinates, "emitted corner set matches actual reference coordinates");
    bool triangles = true;
    for (const auto &face : faces) {
        bool found = false;
        for (const auto &triangle : mesh.triangles)
            for (int shift = 0; shift < 3; ++shift) {
                bool equal = true;
                for (int i = 0; i < 3; ++i)
                    equal = equal && norm(vertices[face[i]] - mesh.vertices[triangle.v[(i + shift) % 3]].p) < 1e-14;
                found = found || equal;
            }
        triangles = triangles && found;
    }
    unit.check(triangles, "oriented triangle coordinate sets match actual hand faces");
}
}
UNIT_SUITE(fluidCubeSeed)
{
    auto design = seedDesign();
    u.check(seedMeshErrors(design).isEmpty(), "single explicit Sphere cube seed supported");
    QStringList errors;
    const auto solids = bodySolids(design, &errors);
    u.check(errors.isEmpty() && solids.size() == 1, "evaluated seed volume body");
    if (!errors.isEmpty() || solids.size() != 1)
        return;
    const auto mesh = cubeSeedMesh(solids[0], design.features[0], design, &errors);
    u.check(errors.isEmpty() && mesh.vertices.size() == 8 && mesh.triangles.size() == 12,
        "exact eight-corner twelve-triangle production seed");
    if (!errors.isEmpty())
        return;
    compareHandSeed(u, mesh);
    QMap<QPair<int, int>, QPair<int, int>> edges;
    const Vec3 centre = solids[0].faces[0].surface.point;
    double volume = 0;
    Vec3 moment{};
    for (const auto &triangle : mesh.triangles) {
        const Vec3 a = mesh.vertices[triangle.v[0]].p - centre;
        const Vec3 b = mesh.vertices[triangle.v[1]].p - centre;
        const Vec3 c = mesh.vertices[triangle.v[2]].p - centre;
        const double v = dot(a, cross(b, c)) / 6;
        volume += v;
        moment = moment + (a + b + c) * (v / 4);
        u.check(triangle.face == 0 && dot(cross(b - a, c - a), a + b + c) > 0,
            "outward nondegenerate triangle on Sphere source face");
        for (int i = 0; i < 3; ++i) {
            const int tail = triangle.v[i];
            const int head = triangle.v[(i + 1) % 3];
            const auto key = qMakePair(std::min(tail, head), std::max(tail, head));
            ++edges[key].first;
            edges[key].second += tail < head ? 1 : -1;
        }
    }
    u.check(edges.size() == 18 && std::all_of(edges.cbegin(), edges.cend(), [](const auto &edge) {
        return edge.first == 2 && edge.second == 0;
    }), "closed eighteen-edge oriented manifold");
    u.near(volume, solids[0].volume, 1e-14, "cube volume matches explicit target");
    u.near(norm(moment), 0, 1e-14, "centroid matches placed Sphere centre");
    design.features[0].rotationAxis = {"1", "2", "3"};
    design.features[0].rotationDegrees = "37";
    const auto rotated = cubeSeedMesh(solids[0], design.features[0], design, &errors);
    u.check(errors.isEmpty() && norm(rotated.vertices[0].p - mesh.vertices[0].p) > 0.1,
        "explicit cube follows feature local rotation");
    auto tinyAxis = seedDesign();
    tinyAxis.features[0].rotationAxis = {"1e-320", "0", "0"};
    tinyAxis.features[0].rotationDegrees = "37";
    const auto subnormal = cubeSeedMesh(solids[0], tinyAxis.features[0], tinyAxis, &errors);
    u.check(errors.isEmpty() && subnormal.vertices.size() == 8,
        "finite subnormal rotation axis normalizes without reciprocal overflow");
    auto collapsed = solids[0];
    collapsed.faces[0].surface.point.x = 1e100;
    errors.clear();
    u.check(cubeSeedMesh(collapsed, design.features[0], design, &errors).vertices.isEmpty()
        && !errors.isEmpty(), "refuse placement that collapses actual stored corners");
    auto unsupported = seedDesign();
    unsupported.features[0].dims["seed_mesh"] = "tetrahedron";
    u.check(!seedMeshErrors(unsupported).isEmpty(), "unknown seed explicitly refused");
    unsupported = seedDesign();
    unsupported.features[0].kind = FeatureKind::Box;
    u.check(!seedMeshErrors(unsupported).isEmpty(), "non-Sphere seed refused");
    unsupported = seedDesign();
    unsupported.features.append(unsupported.features[0]);
    u.check(!seedMeshErrors(unsupported).isEmpty(), "multibody composition refused");
    for (auto role : {Role::PinnedEdge, Role::Constraint, Role::BoundaryCurve, Role::Film}) {
        unsupported = seedDesign();
        auto other = unsupported.features[0];
        other.role = role;
        other.dims.clear();
        unsupported.features.append(other);
        u.check(!seedMeshErrors(unsupported).isEmpty(), "unsupported attached geometry refused");
    }
    unsupported = seedDesign();
    unsupported.mesh.order = "quadratic";
    u.check(!seedMeshErrors(unsupported).isEmpty(), "nonlinear cube refused");
    unsupported = seedDesign();
    auto wall = unsupported.features[0];
    wall.role = Role::Wall;
    wall.id = Authoring::newAuthorId();
    wall.dims.clear();
    unsupported.features.append(wall);
    u.check(!seedMeshErrors(unsupported).isEmpty(), "default wetting angle refused");
    unsupported.angles = {{unsupported.features[0].fluid, wall.id, "0"}};
    u.check(seedMeshErrors(unsupported).isEmpty(), "zero-angle film separation allowed");
    unsupported.features[0].dims.remove("seed_mesh");
    unsupported.mesh.order = "quadratic";
    u.check(seedMeshErrors(unsupported).isEmpty(), "absent key leaves ordinary workflows unchanged");
    design = seedDesign();
    const auto generated = generate(design);
    u.check(generated.errors.isEmpty() && generated.model.vertices.size() == 8
        && generated.model.edges.size() == 18 && generated.model.facets.size() == 12,
        "production generator uses explicit cube: " + generated.errors.join("; "));
    u.check(emitDatafile(generated).contains("explicit volume-matched cube seed"), "source identifies explicit seed");
    // The sphere proxy lies inside R=.7, but cube corner radial radius is >.7.
    // The emitted seed must be checked instead of remeshing the smaller proxy.
    design.features[0].dims["radius"] = "0.4";
    Feature tank;
    tank.id = Authoring::newAuthorId();
    tank.name = "Narrow tank";
    tank.kind = FeatureKind::DomedTank;
    tank.role = Role::Wall;
    tank.dims = {{"radius", "0.7"}, {"length", "2"}, {"low_aspect", "0.5"},
        {"high_aspect", "0.5"}, {"wall", "0.05"}};
    design.features.append(tank);
    design.angles = {{design.features[0].fluid, tank.id, "0"}};
    const auto narrowErrors = generate(design).errors.join(" ");
    u.check(narrowErrors.contains("crosses Narrow tank"),
        "actual cube containment refuses proxy-clear corner: " + narrowErrors);
    design.features.removeLast();
    design.angles.clear();
    Feature plate;
    plate.id = Authoring::newAuthorId();
    plate.name = "Corner plate";
    plate.kind = FeatureKind::Plate;
    plate.role = Role::Obstacle;
    plate.origin = {"0.52", "0.52", "0.6"};
    plate.dims = {{"width", "0.1"}, {"depth", "0.1"}, {"half_thickness", "0.02"}};
    design.features.append(plate);
    u.check(generate(design).errors.join(" ").contains("crosses Corner plate"), "actual cube obstacle distance refuses proxy-clear corner");
}
UNIT_SUITE(fluidDisconnectedObstacleProfiles)
{
    auto fixture = vaneProfiles();
    QStringList errors;
    const auto plate = sketchObstaclePlate(fixture.first, fixture.second, 1, 1, &errors);
    u.check(plate && errors.isEmpty(), "disconnected closed line profiles accepted: " + errors.join("; "));
    if (!plate)
        return;
    u.near(plateDistance(*plate, {0, 1, 0}), 0, 1e-14, "cylinder vane strip exists");
    u.near(plateDistance(*plate, {0, 0.2, -1}), 0, 1e-14, "lower vane exists");
    u.near(plateDistance(*plate, {0, 0.2, 1}), 0, 1e-14, "disconnected upper cap exists");
    u.near(plateDistance(*plate, {0, 1, 0.8}), 0.15, 1e-14, "reference strip gap retained");
    const auto study = generate(fixture.first);
    u.check(study.errors.isEmpty() && study.obstacles.size() == 4 && study.model.constraints.size() == 2,
        "production four copies retain metadata with two physical plane fields: " + study.errors.join("; "));
    for (const auto &indices : {"", "0,0", "-1", "0.5", "0,9", "0,1,", "2147483648", "0+1"}) {
        auto invalid = fixture.second;
        invalid.dims["profile_indices"] = indices;
        errors.clear();
        u.check(!sketchObstaclePlate(fixture.first, invalid, 1, 1, &errors) && !errors.isEmpty(),
            "invalid index selection refused: " + QString(indices));
    }
    auto legacy = fixture.second;
    legacy.dims.remove("profile_indices");
    legacy.dims["profile_index"] = "1";
    errors.clear();
    const auto one = sketchObstaclePlate(fixture.first, legacy, 1, 1, &errors);
    u.check(one && errors.isEmpty(), "legacy single profile selection accepted");
    if (one)
        u.check(plateDistance(*one, {0, 1, 0}) > 0, "legacy profile_index selects only requested loop");
}
UNIT_SUITE(fluidGroupedObstacleFields)
{
    auto design = seedDesign();
    design.mesh.targetLength = "0.1";
    auto leftBody = design.features[0];
    leftBody.dims.remove("seed_mesh");
    leftBody.dims.remove("target_volume");
    leftBody.dims["radius"] = "0.2";
    leftBody.origin.x = "-3";
    auto rightBody = leftBody;
    rightBody.id = Authoring::newAuthorId();
    rightBody.name = "Right bubble";
    rightBody.origin.x = "3";
    Feature leftTank;
    leftTank.id = Authoring::newAuthorId();
    leftTank.name = "Left tank";
    leftTank.role = Role::Wall;
    leftTank.kind = FeatureKind::DomedTank;
    leftTank.origin.x = "-3";
    leftTank.dims = {{"radius", "2"}, {"length", "4"}, {"low_aspect", "0.5"},
        {"high_aspect", "0.5"}, {"wall", "0.05"}};
    auto rightTank = leftTank;
    rightTank.id = Authoring::newAuthorId();
    rightTank.name = "Right tank";
    rightTank.origin.x = "3";
    Feature leftPlate;
    leftPlate.id = Authoring::newAuthorId();
    leftPlate.name = "Left plate";
    leftPlate.role = Role::Obstacle;
    leftPlate.kind = FeatureKind::Plate;
    leftPlate.origin = {"-0.5", "0", "2"};
    leftPlate.dims = {{"width", "1"}, {"depth", "2"}, {"half_thickness", "0.02"}};
    auto rightPlate = leftPlate;
    rightPlate.id = Authoring::newAuthorId();
    rightPlate.name = "Right plate";
    rightPlate.origin.x = "0.5";
    design.features = {leftTank, leftPlate, leftBody, rightTank, rightPlate, rightBody};
    design.angles = {{leftBody.fluid, leftTank.id, "0"}, {leftBody.fluid, rightTank.id, "0"}};
    Evaluator evaluator(design);
    auto value = [&](const QString &expression) {
        QString why;
        return evaluator.value(expression, &why).value_or(NAN);
    };
    QStringList errors;
    const auto solids = bodySolids(design, &errors);
    const auto policy = freeBodyConstraints(design, solids, 1, value);
    u.check(errors.isEmpty() && policy.errors.isEmpty() && policy.constraints.size() == 3,
        "two adjacent obstacle features emit one physical union beside two containers");
    if (policy.constraints.size() != 3)
        return;
    u.check(policy.obstacles.size() == 2 && policy.obstacleFeatures == QVector<Id>{leftPlate.id, rightPlate.id},
        "original obstacle geometry and feature provenance retained");
    u.check(policy.features == QVector<Id>{leftTank.id, rightTank.id, leftPlate.id},
        "union uses first member as representative declaration owner");
    u.check(policy.appliesTo[0] == QSet<Id>{leftBody.id} && policy.appliesTo[1] == QSet<Id>{rightBody.id}
        && policy.appliesTo[2] == QSet<Id>{leftBody.id, rightBody.id},
        "container membership preserved and grouped obstacle protects every body");
    u.check(!policy.constraints[0].global && !policy.constraints[1].global && policy.constraints[2].global,
        "local containment scopes and universal obstacle scope preserved");
    const auto groups = obstacleCrossingGroups(policy.obstacles, &errors);
    u.check(errors.isEmpty() && groups.size() == 2 && policy.constraints[2].formula == plateFormula(groups[0]),
        "emitted distance field uses same complete physical group as crossing checker");
    const auto generated = generate(design);
    u.check(generated.errors.isEmpty() && generated.model.constraints.size() == 3
        && generated.obstacles.size() == 2 && generated.containers.size() == 2,
        "body composition retains one physical union and both containers: " + generated.errors.join("; "));
    if (generated.model.constraints.size() == 3)
        u.check(generated.model.constraints[1].formula.contains("sqrt("),
            "canonical declaration order uses grouped obstacle representative feature");
}
