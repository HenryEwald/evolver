#include "unit.h"
#include "fluidfixture.h"
#include "fluid/constraintrole.h"
#include "fluid/generator.h"
#include "fluid/historymodel.h"
#include "fluid/profiles.h"
#include <QDir>
#include <QFile>
#include <QJsonArray>
using namespace Fluid;

namespace {
// RD-13 gate fixture: a drop on a plane. The Wall version uses the contact
// angle; the Constraint version states the same wetting energy as a user
// integrand, e1 = -cos(theta)*y with theta a runtime parameter in radians.
FluidDesign wallDrop()
{
    auto d = sessileDesign(60, false);
    d.id = "task56-wall-drop";
    d.study = {2, 100, "1e-12"};
    return d;
}

FluidDesign constraintDrop()
{
    auto d = wallDrop();
    d.id = "task56-constraint-drop";
    d.angles.clear();
    d.parameters = {{"theta-parameter", "theta", "1.0471975511965976", true}};
    auto &plane = d.features[0];
    plane.role = Role::Constraint;
    plane.dims["e1"] = "-cos(theta)*y";
    return d;
}

FluidDesign sphereFill(Role role, const QString &representation)
{
    auto d = sphereDropDesign();
    d.features[0].role = role;
    d.features[0].wallSurface = representation;
    if (role != Role::Wall)
        d.angles.clear();
    return d;
}

// An open revolved line is a profile-backed cylinder wall around a revolved
// liquid; the liquid's side is its only face on the wall (no shared edge).
FluidDesign cylinderWall(Role role, const QString &representation)
{
    auto d = FluidDesign::empty();
    d.gravity.enabled = false;
    d.units.length = "m";
    d.mesh.targetLength = "0.25";
    d.axes = {{"axis", "Z axis", {}, {"0", "0", "1"}}};
    Sketch profile;
    profile.id = "profile";
    profile.plane = SketchPlane::XZ;
    profile.points = {{0, 1, 1}, {1, 1, 0}};
    profile.entities = {{0, EntityKind::Line, 0, 1}};
    Sketch fill = profile;
    fill.id = "fill";
    fill.points = {{0, 0, 0}, {1, 1, 0}, {2, 1, 1}, {3, 0, 1}};
    fill.entities = {{0, EntityKind::Line, 0, 1}, {1, EntityKind::Line, 1, 2}, {2, EntityKind::Line, 2, 3}, {3, EntityKind::Line, 3, 0}};
    d.sketches = {profile, fill};
    Feature wall;
    wall.id = "wall";
    wall.name = "Tube";
    wall.kind = FeatureKind::Revolve;
    wall.role = role;
    wall.sketch = profile.id;
    wall.profileOpen = true;
    wall.axisRef = "axis";
    wall.wallSurface = representation;
    Feature liquid;
    liquid.id = "liquid";
    liquid.name = "Fill";
    liquid.kind = FeatureKind::Revolve;
    liquid.sketch = fill.id;
    liquid.axisRef = "axis";
    liquid.fluid = d.fluids[1].id;
    d.features = {wall, liquid};
    if (role == Role::Wall)
        d.angles = {{liquid.fluid, wall.id, "60"}};
    return d;
}

FluidDesign filmOnPlane()
{
    auto d = FluidDesign::empty();
    d.id = "task56-film-plane";
    d.gravity.enabled = false;
    d.mesh.targetLength = "0.25";
    Sketch strip;
    strip.id = "strip";
    strip.plane = SketchPlane::XY;
    strip.points = {{0, -1, 0}, {1, 1, 0}};
    strip.entities = {{0, EntityKind::Line, 0, 1}};
    d.sketches = {strip};
    Feature film;
    film.id = "film";
    film.name = "Strip";
    film.kind = FeatureKind::Extrude;
    film.role = Role::Film;
    film.profileOpen = true;
    film.sketch = strip.id;
    film.distance = "1";
    Feature plate;
    plate.id = "plate";
    plate.name = "Floor";
    plate.kind = FeatureKind::Plate;
    plate.role = Role::Constraint;
    plate.dims = {{"width", "10"}, {"depth", "10"}, {"thickness", "1"}};
    d.features = {film, plate};
    return d;
}

int constraintCount(const GeneratedStudy &study, const Id &constraint)
{
    int count = 0;
    for (const auto &vertex : study.model.vertices)
        count += vertex.properties.constraints.contains(constraint);
    return count;
}

int edgeCount(const GeneratedStudy &study, const Id &constraint)
{
    int count = 0;
    for (const auto &edge : study.model.edges)
        count += edge.properties.constraints.contains(constraint);
    return count;
}

void saveFixture(const QString &name, const FluidDesign &design, const GeneratedStudy &study)
{
    const auto directory = qEnvironmentVariable("EVOLVER_R6_CONSTRAINT_FIXTURES");
    if (directory.isEmpty() || !study.errors.isEmpty())
        return;
    QDir().mkpath(directory);
    QFile source(directory + "/" + name + ".evfd");
    if (source.open(QIODevice::WriteOnly))
        source.write(design.serialize());
    QFile generated(directory + "/" + name + ".fe");
    if (generated.open(QIODevice::WriteOnly))
        generated.write(emitDatafile(study));
}
}

UNIT_SUITE(constraintRoleDocument)
{
    auto d = constraintDrop();
    d.features[0].dims["c3"] = "0";
    d.features[0].dims["applies_to"] = "drop-a,drop-b";
    const auto json = d.toJson();
    u.check(json["features"].toArray()[0].toObject()["role"].toString() == "constraint", "Constraint role is stored as constraint");
    QString why;
    const auto back = FluidDesign::fromJson(json, &why);
    u.check(back && back->features[0].role == Role::Constraint, "Constraint role round trips: " + why);
    u.check(back && back->features[0].dims.value("e1") == "-cos(theta)*y" && back->features[0].dims.value("applies_to") == "drop-a,drop-b",
        "user integrands and applies_to round trip through dims");
    u.check(back && back->sameDocument(d), "Constraint design is the same document after a round trip");
    const auto wall = QString::fromUtf8(wallDrop().serialize());
    u.check(!wall.contains("constraint") && !wall.contains("applies_to"), "designs without a Constraint serialize without new keys");
    u.check(openProfileRole(Role::Constraint), "an open profile makes a Constraint surface");
    u.check(constraintApplies(d.features[0], "drop-b") && !constraintApplies(d.features[0], "other"), "applies_to lists feature ids");
    u.check(constraintApplies(constraintDrop().features[0], "anything"), "empty applies_to means every target");
    const auto integrand = constraintIntegrand(d.features[0], "e", nullptr);
    u.check(integrand == QVector<QString>({"-cos(theta)*y", "0", "0"}), "missing components default to zero");
    u.check(constraintIntegrand(d.features[0], "c", nullptr) == QVector<QString>({"0", "0", "0"}), "a given c3 completes the content triple");
    Feature none;
    u.check(constraintIntegrand(none, "e", nullptr).isEmpty(), "no integrand text means no integrand");
}

UNIT_SUITE(constraintRoleOpenProfile)
{
    auto d = FluidDesign::empty();
    Sketch strip;
    strip.id = "strip";
    strip.points = {{0, -1, 0}, {1, 1, 0}};
    strip.entities = {{0, EntityKind::Line, 0, 1}};
    d.sketches = {strip};
    Feature f;
    f.id = "sweep";
    f.name = "Sweep";
    f.kind = FeatureKind::Extrude;
    f.role = Role::Constraint;
    f.profileOpen = true;
    f.sketch = strip.id;
    f.distance = "1";
    d.features = {f};
    QStringList errors;
    const auto solids = evaluate(d, &errors);
    u.check(errors.isEmpty() && solids.size() == 1 && solids[0].role == Role::Constraint && !solids[0].faces.isEmpty(),
        "open Extrude profile gives a Constraint surface: " + errors.join(';'));
    d.features[0].role = Role::Liquid;
    errors.clear();
    evaluate(d, &errors);
    u.check(errors.join(';').contains("Constraint"), "open profile refusal names Constraint");
}

UNIT_SUITE(constraintRoleLiquid)
{
    const auto wallDesign = wallDrop();
    const auto wall = generate(wallDesign);
    u.check(wall.errors.isEmpty(), "wall drop generates: " + wall.errors.join(';'));
    const auto design = constraintDrop();
    const auto study = generate(design);
    u.check(study.errors.isEmpty(), "constraint drop generates: " + study.errors.join(';'));
    if (!wall.errors.isEmpty() || !study.errors.isEmpty())
        return;
    saveFixture("wall-drop", wallDesign, wall);
    saveFixture("constraint-drop", design, study);
    u.check(study.model.constraints.size() == 1, "a plain Constraint has no half-space guard");
    const auto &constraint = study.model.constraints[0];
    u.check(!constraint.nonnegative && !constraint.nonpositive, "the constraint is an equality");
    u.check(constraint.integrands.energy == QVector<QString>({"-cos(theta)*y", "0", "0"}) && constraint.integrands.content.isEmpty(),
        "user energy is the constraint energy integrand");
    u.check(wall.model.constraints.size() == 2 && wall.model.constraints[0].formula == constraint.formula,
        "the Constraint level set is the Wall's contact level set");
    u.check(study.model.vertices.size() == wall.model.vertices.size() && study.model.edges.size() == wall.model.edges.size(),
        "Constraint and Wall drops share one mesh");
    const int onPlane = constraintCount(study, constraint.authorId);
    u.check(onPlane > 8 && onPlane == constraintCount(wall, wall.model.constraints[0].authorId), "every contact-line vertex lies on the constraint");
    u.check(edgeCount(study, constraint.authorId) == onPlane, "every edge with both ends on the surface carries it");
    u.check(study.reportWalls.isEmpty(), "a Constraint adds no wetting report wall");
    bool wetting = false;
    for (const auto &instance : study.model.methodInstances)
        wetting |= instance.name.startsWith("wetting_") || instance.name.startsWith("gravity_wall_");
    u.check(!wetting, "no wall wetting or gravity-correction instance is emitted");
    bool angle = false;
    for (const auto &parameter : study.model.parameters)
        angle |= parameter.name.startsWith("theta_");
    u.check(!angle, "a Constraint carries no contact-angle parameter");
    bool runtime = false;
    for (const auto &parameter : study.model.parameters)
        runtime |= parameter.name == "theta";
    u.check(runtime, "the runtime design parameter reaches the model");

    auto content = constraintDrop();
    content.features[0].dims["c1"] = "0";
    content.features[0].dims["c2"] = "0";
    content.features[0].dims["c3"] = "z*x";
    const auto withContent = generate(content);
    u.check(withContent.errors.isEmpty() && withContent.model.constraints[0].integrands.content == QVector<QString>({"0", "0", "z*x"}),
        "user content is the constraint content integrand: " + withContent.errors.join(';'));

    // Task 62a (I3): an applies_to token that names no liquid, gas or film
    // feature is a generation error, never a silent skip.
    auto unknown = constraintDrop();
    unknown.features[0].dims["applies_to"] = "not-the-drop";
    const auto refused = generate(unknown);
    u.check(refused.errors.join(';').contains("applies to \"not-the-drop\", which is not a liquid, gas or film feature"),
        "an unresolved applies_to target is a generation error: " + refused.errors.join(';'));
    u.check(emitDatafile(refused).isEmpty(), "an unresolved applies_to target writes no datafile");
    auto wallTarget = constraintDrop();
    wallTarget.features[0].dims["applies_to"] = wallTarget.features[0].id;
    u.check(generate(wallTarget).errors.join(';').contains("not a liquid, gas or film"), "applies_to naming a non-liquid feature is refused");
    auto elsewhere = constraintDrop();
    auto other = elsewhere.features[1];
    other.id = "other-drop";
    other.name = "Other drop";
    other.suppressed = true;
    elsewhere.features.append(other);
    elsewhere.features[0].dims["applies_to"] = "other-drop";
    const auto skipped = generate(elsewhere);
    u.check(skipped.errors.isEmpty() && skipped.model.constraints.isEmpty(), "a Constraint that applies to another liquid is skipped: " + skipped.errors.join(';'));
    auto away = constraintDrop();
    away.features[0].origin.z = "-5";
    const auto untouched = generate(away);
    u.check(untouched.model.constraints.isEmpty() && untouched.warnings.join(';').contains("meets no face"),
        "a Constraint that meets no liquid face is reported");
    auto named = constraintDrop();
    named.features[1].id = "the-drop";
    named.features[0].dims["applies_to"] = "the-drop";
    u.check(generate(named).model.constraints.size() == 1, "applies_to selects the liquid by feature id");
    named.features[0].dims["applies_to"] = "x, the-drop";
    u.check(generate(named).errors.join(';').contains("applies to \"x\""), "one unresolved token among resolved ones is still an error");

    auto offset = constraintDrop();
    offset.features[0].variableOffset = "height";
    u.check(generate(offset).errors.join(';').contains("Wall features only"), "variable offset is a Wall feature");

    auto both = constraintDrop();
    auto second = both.features[0];
    second.id = "second";
    second.name = "Second plane";
    both.features.insert(1, second);
    u.check(generate(both).errors.join(';').contains("ambiguous"), "two Constraints on one face are refused");
}

UNIT_SUITE(constraintRoleRepresentations)
{
    for (const QString representation : {"auto", "levelset", "boundary"}) {
        const auto wall = generate(cylinderWall(Role::Wall, representation));
        auto design = cylinderWall(Role::Constraint, representation);
        design.features[0].dims["e1"] = "0.5*y";
        design.features[0].dims["e2"] = "-0.5*x";
        design.features[0].dims["c3"] = "x";
        const auto study = generate(design);
        u.check(wall.errors.isEmpty() && study.errors.isEmpty(), "tube " + representation + ": " + wall.errors.join(';') + study.errors.join(';'));
        if (!wall.errors.isEmpty() || !study.errors.isEmpty())
            continue;
        if (representation == "boundary") {
            const bool two = study.model.boundaries.size() == 2 && wall.model.boundaries.size() == 2;
            u.check(two, "Boundary choice emits the wall's two seam charts");
            if (!two)
                continue;
            bool same = true;
            bool integrands = true;
            for (int i = 0; i < 2; ++i) {
                same &= study.model.boundaries[i].components == wall.model.boundaries[i].components;
                const auto &b = study.model.boundaries[i];
                integrands &= b.integrands.energy == QVector<QString>({"0.5*y", "-0.5*x", "0"})
                    && b.integrands.content == QVector<QString>({"-(0)", "-(0)", "-(x)"});
            }
            u.check(same, "Boundary components are the Wall's boundary components");
            u.check(integrands, "Boundary carries the energy and the negated content of the user text");
            u.check(study.model.constraints.isEmpty(), "Boundary contact has no wall guard or constraint");
        } else {
            const bool one = study.model.boundaries.isEmpty() && study.model.constraints.size() == 1 && !wall.model.constraints.isEmpty();
            u.check(one, "Constraint choice emits one CONSTRAINT");
            if (!one)
                continue;
            u.check(study.model.constraints[0].formula == wall.model.constraints[0].formula,
                "Constraint " + representation + " level set equals the Wall's: " + study.model.constraints[0].formula);
            u.check(study.model.constraints[0].integrands.energy == QVector<QString>({"0.5*y", "-0.5*x", "0"})
                && study.model.constraints[0].integrands.content == QVector<QString>({"0", "0", "x"}), "user integrands attach to the CONSTRAINT");
        }
        saveFixture("tube-" + representation, design, study);
    }
    const auto sphereWall = generate(sphereFill(Role::Wall, "exact"));
    const auto sphere = generate(sphereFill(Role::Constraint, "exact"));
    u.check(sphereWall.errors.isEmpty() && sphere.errors.isEmpty() && sphere.model.constraints.size() == 1
            && sphere.model.constraints[0].formula == sphereWall.model.constraints[0].formula,
        "sphere Constraint level set equals the Wall's: " + sphere.errors.join(';'));
    auto bad = sphereFill(Role::Constraint, "exact");
    bad.features[0].dims["e1"] = "x;y";
    u.check(generate(bad).errors.join(';').contains("one expression"), "a multi-statement integrand is refused");
    auto tank = sphereFill(Role::Constraint, "exact");
    tank.features[0].kind = FeatureKind::CylinderTank;
    tank.features[0].origin = {};
    tank.features[0].dims = {{"radius", "1"}, {"height", "3"}, {"wall", "0.1"}};
    tank.features[1].kind = FeatureKind::Cylinder;
    tank.features[1].dims = {{"radius", "1"}, {"height", "1"}};
    tank.features[1].origin = {};
    u.check(generate(tank).errors.join(';').contains("shares an edge"), "adjacent Constraint contact faces are refused");
}

UNIT_SUITE(constraintRoleFilm)
{
    auto d = filmOnPlane();
    d.features[1].dims["e1"] = "0.25*x";
    const auto study = generate(d);
    u.check(study.errors.isEmpty(), "film on a Constraint plane generates: " + study.errors.join(';'));
    if (!study.errors.isEmpty())
        return;
    u.check(study.model.constraints.size() == 1, "only the touched constraint face is declared");
    const auto &constraint = study.model.constraints[0];
    u.check(constraint.integrands.energy == QVector<QString>({"0.25*x", "0", "0"}), "film constraint carries user energy");
    int low = 0;
    for (const auto &vertex : study.model.vertices)
        low += std::fabs(vertex.coordinates.value(2).toDouble()) < 1e-12;
    const int on = constraintCount(study, constraint.authorId);
    u.check(low > 4 && on == low, "every film vertex on the plane carries the constraint, and no other");
    u.check(edgeCount(study, constraint.authorId) == on - 1, "the edges between constrained film vertices carry it");
    auto elsewhere = d;
    elsewhere.features[1].dims["applies_to"] = "another-film";
    u.check(generate(elsewhere).model.constraints.isEmpty(), "applies_to restricts which films are constrained");
    auto named = d;
    named.features[1].dims["applies_to"] = "film";
    u.check(generate(named).model.constraints.size() == 1, "applies_to names a film by feature id");
    auto boundary = d;
    boundary.features[1].wallSurface = "boundary";
    u.check(generate(boundary).errors.join(';').contains("liquid contacts"), "a film refuses the Boundary representation");
    saveFixture("film-plane", d, study);
}

// Task 62a (I3): Properties resolves names to ids and refuses unknown names;
// deleting a target removes its id from every applies_to in the same edit.
UNIT_SUITE(constraintAppliesTo)
{
    auto d = constraintDrop();
    d.features[1].id = "the-drop";
    auto second = d.features[1];
    second.id = "second-drop";
    second.name = "Second drop";
    d.features.append(second);
    QString why;
    const auto both = resolveAppliesTo(d, "Drop, Second drop", &why);
    u.check(both && *both == "the-drop,second-drop", "Properties resolves names to feature ids: " + both.value_or("refused") + " " + why);
    u.check(resolveAppliesTo(d, "", &why) == QString(), "empty text applies to every liquid");
    why.clear();
    u.check(!resolveAppliesTo(d, "Drop, Dorp", &why) && why.contains("\"Dorp\""), "an unknown name is refused: " + why);
    why.clear();
    u.check(!resolveAppliesTo(d, d.features[0].name, &why), "the name of a non-liquid feature is refused: " + why);

    d.features[0].dims["applies_to"] = "the-drop,second-drop";
    const auto once = deleteFeature(d, "second-drop");
    u.check(once.features[0].dims.value("applies_to") == "the-drop" && !once.features[0].suppressed,
        "History Delete strips the deleted id and keeps the other target");
    u.check(appliesToErrors(once).isEmpty(), "no applies_to token dangles after Delete");
    const auto twice = deleteFeature(once, "the-drop");
    u.check(!twice.features[0].dims.contains("applies_to") && twice.features[0].suppressed,
        "deleting the last target suppresses the Constraint instead of widening it to every liquid");
    auto direct = d;
    direct.features.removeIf([](const Feature &f) { return f.id == "the-drop"; });
    stripAppliesTo(direct, "the-drop");
    u.check(direct.features[0].dims.value("applies_to") == "second-drop", "the Browser Delete helper strips the deleted id");
}
