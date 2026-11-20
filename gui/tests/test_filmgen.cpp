#include "unit.h"
#include "fluid/generator.h"
#include "fluid/filmgen.h"
#include "fluid/profiles.h"
#include "fluid/vecmath.h"
#include <QDir>
#include <QFile>
#include <QJsonArray>
using namespace Fluid;

namespace {
FluidDesign catenoid()
{
    auto d = FluidDesign::empty();
    d.id = "task55-catenoid";
    d.name = "Catenoid radius 1 half height 0.55";
    d.fluids[0].id = "air";
    d.fluids[1].id = "water";
    d.units.length = "m";
    d.units.tension = "N/m";
    d.gravity.enabled = false;
    d.mesh.targetLength = "0.25";
    d.study = {2, 100, "1e-10"};
    d.axes = {{"axis", "Z axis", {}, {"0", "0", "1"}}};
    Sketch profile;
    profile.id = "profile";
    profile.name = "Open cylinder generator";
    profile.plane = SketchPlane::XZ;
    profile.points = {{0, 1, -0.55}, {1, 1, 0.55}};
    profile.entities = {{0, EntityKind::Line, 0, 1}};
    d.sketches = {profile};
    Feature film;
    film.id = "film";
    film.name = "Film";
    film.kind = FeatureKind::Revolve;
    film.role = Role::Film;
    film.profileOpen = true;
    film.sketch = profile.id;
    film.axisRef = "axis";
    Feature lower;
    lower.id = "lower";
    lower.name = "Lower ring";
    lower.kind = FeatureKind::Ring;
    lower.role = Role::BoundaryCurve;
    lower.dims = {{"radius", "1"}};
    lower.origin.z = "-0.55";
    lower.fixed = true;
    Feature upper = lower;
    upper.id = "upper";
    upper.name = "Upper ring";
    upper.origin.z = "0.55";
    d.features = {film, lower, upper};
    return d;
}

void saveSample(const QString &, const FluidDesign &, const GeneratedStudy &);

UNIT_SUITE(filmReviewRegressions)
{
    auto window=catenoid();window.study.fixedScaleWindow=true;
    u.check(!generate(window).errors.isEmpty()&&!generateFilms(window).errors.isEmpty(),"F1 refuses both main and public film entry points");
    auto hessian=catenoid();hessian.study.hessianInterleave=true;
    for(const auto &s:{generate(hessian),generateFilms(hessian)})
        u.check(!s.errors.isEmpty()&&s.errors.join("; ").contains("hessian_interleave")&&emitDatafile(s).isEmpty(),"film entry points refuse Hessian approach without emission");
    auto approach=catenoid();approach.study.conjugateGradient=true;const auto refused=generate(approach);
    u.check(refused.errors.contains("conjugate_gradient is not available for film studies")&&emitDatafile(refused).isEmpty(),"film refuses conjugate approach without emission");
    auto longer=catenoid();longer.study.convergenceIterations=10000;
    auto study=generate(longer);
    u.check(study.errors.isEmpty() && emitDatafile(study).contains("gui_converge_steps < 10000"),"film schedule honors optional convergence workload");
    longer.study.convergenceIterations=1000001;
    u.check(!generate(longer).errors.isEmpty(),"film refuses cap outside supported range");
    auto d = catenoid();
    d.axes.clear();
    d.sketches[0].plane = SketchPlane::XY;
    d.sketches[0].points = {{0, -1, 0}, {1, 1, 0}};
    d.features[0].kind = FeatureKind::Extrude;
    d.features[0].axisRef.clear();
    d.features[0].distance = "1";
    Sketch chain;
    chain.id = "unsampled-chain";
    chain.plane = SketchPlane::XZ;
    chain.points = {{0, -1, 0}, {1, 1, 0}, {2, 1, 1}, {3, -1, 1}, {4, 0.1, 0}};
    chain.entities = {{0, EntityKind::Line, 0, 4}, {4, EntityKind::Line, 4, 1},
        {1, EntityKind::Line, 1, 2}, {2, EntityKind::Line, 2, 3}, {3, EntityKind::Line, 3, 0}};
    d.sketches.append(chain);
    Feature boundary;
    boundary.id = "split-frame";
    boundary.role = Role::BoundaryCurve;
    boundary.sketch = chain.id;
    d.features = {d.features[0], boundary};
    for (const bool fixed : {false, true}) {
        d.features[1].fixed = fixed;
        const auto study = generate(d);
        u.check(study.errors.isEmpty(), "unsampled collinear joint generates: " + study.errors.join(';'));
        bool joint = false;
        bool covered = true;
        QMap<Id, int> incidence;
        for (const auto &facet : study.model.facets) {
            for (const auto &edge : facet.boundary)
                ++incidence[edge.target];
        }
        for (const auto &edge : study.model.edges) {
            if (incidence[edge.authorId] == 1)
                covered &= !edge.properties.boundary.isEmpty() && edge.properties.fixed == fixed;
        }
        for (const auto &vertex : study.model.vertices) {
            const auto p = study.boundaryVertexPositions.value(vertex.authorId);
            if (norm(p - Vec3{0.1, 0, 0}) < 1e-12)
                joint = vertex.properties.fixed && vertex.coordinates.size() == 1;
        }
        u.check(joint, "unsampled finite-chord joint is present and fixed");
        u.check(covered, "every exterior edge has finite-chord membership and optional fixed");
        saveSample(fixed ? "unsampled-fixed" : "unsampled-sliding", d, study);
    }
    auto ghostDesign = d;
    ghostDesign.features.removeLast();
    Feature ghost;
    ghost.id = "construction-box";
    ghost.kind = FeatureKind::Box;
    ghost.role = Role::Ghost;
    ghost.dims = {{"width", "2"}, {"depth", "2"}, {"height", "0.5"}};
    ghostDesign.features.prepend(ghost);
    ghostDesign.sketches[0].plane = SketchPlane::Face;
    ghostDesign.sketches[0].faceFeature = ghost.id;
    ghostDesign.sketches[0].faceIndex = 1;
    const auto dependency = generate(ghostDesign);
    u.check(dependency.errors.isEmpty(), "Film sketch resolves Ghost face dependency: " + dependency.errors.join(';'));
    auto bare = d;
    bare.features.removeLast();
    const auto bareStudy = generate(bare);
    u.check(dependency.model.facets.size() == bareStudy.model.facets.size() && dependency.model.bodies.isEmpty(),
        "Ghost contributes neither facets nor a volume body");
    saveSample("ghost-face", ghostDesign, dependency);
    auto named = catenoid();
    named.parameters = {{"runtime-eps", "eps", "1e-10", true}, {"static-bias", "bias", "0", false}};
    named.study.tolerance = "eps+bias";
    const auto runtime = generate(named);
    bool declared = false;
    for (const auto &p : runtime.model.parameters)
        declared |= p.name == "eps" && p.value.toDouble() == 1e-10;
    const auto runtimeSource = emitDatafile(runtime);
    u.check(runtime.errors.isEmpty() && declared, "named runtime tolerance is declared with validated initial value");
    u.check(runtimeSource.contains("> eps+(0)") && !runtimeSource.contains("> eps+bias"),
        "runtime tolerance keeps its declared name and inlines static dependencies");
    saveSample("named-tolerance", named, runtime);
    named.parameters[0].runtime = false;
    const auto staticStudy = generate(named);
    u.check(staticStudy.errors.isEmpty() && !emitDatafile(staticStudy).contains("> eps")
        && staticStudy.model.parameters.isEmpty(), "static named tolerance emits the validated numeric value");
    saveSample("static-tolerance", named, staticStudy);
}

void saveSample(const QString &name, const FluidDesign &design, const GeneratedStudy &study)
{
    const auto directory = qEnvironmentVariable("EVOLVER_TASK55_SAMPLES");
    if (directory.isEmpty() || !study.errors.isEmpty())
        return;
    QDir().mkpath(directory);
    QFile datafile(directory + "/" + name + ".fe");
    if (datafile.open(QIODevice::WriteOnly))
        datafile.write(emitDatafile(study));
    QFile document(directory + "/" + name + ".evfd");
    if (document.open(QIODevice::WriteOnly))
        document.write(design.serialize());
}
}

UNIT_SUITE(fluidFilms)
{
    auto d = FluidDesign::empty();
    d.gravity.enabled = false;
    Feature film;
    film.id = "film";
    film.name = "Film";
    film.kind = FeatureKind::Ring;
    film.dims = {{"radius", "1"}};
    d.features = {film};
    auto json = d.toJson();
    auto features = json["features"].toArray();
    auto feature = features[0].toObject();
    feature["role"] = "film";
    features[0] = feature;
    json["features"] = features;
    QString why;
    const auto parsed = FluidDesign::fromJson(json, &why);
    u.check(parsed.has_value(), "Film role reads in format 1: " + why);
    if (!parsed)
        return;
    const auto study = generate(*parsed);
    u.check(study.errors.isEmpty(), "film-only study generates: " + study.errors.join(';'));
    u.check(study.model.bodies.isEmpty() && !study.model.facets.isEmpty(),
        "film meshes faces with no volume body");
    u.check(openProfileRole(Role::Film), "Film accepts the Task42 open-profile handoff");
    u.check(!film.fixed && !feature.contains("fixed"), "default fixed adds no JSON key");
    const auto reference = d.serialize();
    auto legacy = FluidDesign::fromJson(d.toJson(), nullptr);
    u.check(legacy && legacy->serialize() == reference, "legacy default JSON is byte-identical after round trip");
    auto cat = catenoid();
    const auto generated = generate(cat);
    u.check(generated.errors.isEmpty(), "open revolve catenoid generates: " + generated.errors.join(';'));
    u.check(generated.model.bodies.isEmpty() && generated.model.constraints.isEmpty()
        && generated.model.boundaries.size() == 2, "catenoid has two boundaries and no body/constraint");
    int contacts = 0;
    bool parameters = true;
    bool densities = true;
    for (const auto &vertex : generated.model.vertices) {
        if (vertex.properties.boundary.isEmpty())
            continue;
        ++contacts;
        parameters &= vertex.coordinates.size() == 1 && vertex.properties.fixed
            && vertex.properties.constraints.isEmpty();
        const auto position = generated.boundaryVertexPositions.value(vertex.authorId);
        parameters &= std::fabs(std::hypot(position.x, position.y) - 1) < 1e-12
            && std::fabs(std::fabs(position.z) - 0.55) < 1e-12;
    }
    for (const auto &facet : generated.model.facets)
        densities &= facet.properties.density == "1";
    u.check(contacts > 30 && parameters, "boundary contacts have angle tuples, exact positions and optional fixed");
    u.check(densities, "film tension defaults to 1 on every facet");
    auto defaultTension = cat;
    defaultTension.features[0].dims["tension"] = "1";
    u.check(!defaultTension.toJson()["features"].toArray()[0].toObject()["dims"].toObject().contains("tension"),
        "explicit default film tension emits no new JSON key");
    u.check(emitDatafile(generated).contains("fluid_solve :="), "film emits the shared solve command");
    QString whyCat;
    const auto roundTrip = FluidDesign::fromJson(cat.toJson(), &whyCat);
    u.check(roundTrip && roundTrip->serialize() == cat.serialize(), "Film and BoundaryCurve fixed round trip: " + whyCat);
    auto invalidFixed = cat.toJson();
    auto invalidFeatures = invalidFixed["features"].toArray();
    auto invalidBoundary = invalidFeatures[1].toObject();
    invalidBoundary["fixed"] = "true";
    invalidFeatures[1] = invalidBoundary;
    invalidFixed["features"] = invalidFeatures;
    u.check(!FluidDesign::fromJson(invalidFixed, nullptr), "non-boolean fixed JSON is refused");
    saveSample("catenoid", cat, generated);
    for (auto &f : cat.features)
        f.fixed = false;
    const auto sliding = generate(cat);
    bool free = true;
    for (const auto &v : sliding.model.vertices)
        free &= !v.properties.fixed;
    u.check(sliding.errors.isEmpty() && free, "default ring contacts slide on a 1-parameter boundary");
    saveSample("catenoid-sliding", cat, sliding);
    cat.features[0].dims["tension"] = "2.5";
    const auto tense = generate(cat);
    bool custom = !tense.model.facets.isEmpty();
    for (const auto &facet : tense.model.facets)
        custom &= facet.properties.density == "2.5";
    u.check(tense.errors.isEmpty() && custom, "custom film tension is applied to every face");
    cat.features[0].dims["tension"] = "-1";
    u.check(!generate(cat).errors.isEmpty(), "negative film tension refuses emission");
    cat = catenoid();
    cat.features[0].profileOpen = false;
    u.check(generate(cat).errors.join(';').contains("open profile"), "closed sweep is refused for Film");
    cat = catenoid();
    Feature liquid;
    liquid.id = "liquid";
    liquid.name = "Volume";
    cat.features.append(liquid);
    const auto mixed = generate(cat);
    u.check(mixed.errors.join(';').contains("cannot combine") && emitDatafile(mixed).isEmpty(), "mixed film/volume refuses a misleading partial study");
    cat = catenoid();
    cat.features[0].role = Role::Liquid;
    const auto noFilm = generate(cat);
    u.check(noFilm.errors.join(';').contains("film-only study"), "BoundaryCurve with a volume refuses silent omission");
    cat = catenoid();
    auto duplicate = cat.features[1];
    duplicate.id = "duplicate";
    cat.features.append(duplicate);
    u.check(generate(cat).errors.join(';').contains("ambiguous"), "coincident duplicate boundary rings are refused");
    cat = catenoid();
    for (auto &f : cat.features) {
        f.origin.x = "0.25";
        f.origin.y = "-0.125";
        f.origin.z = "(" + f.origin.z + ")+0.4";
        f.rotationAxis = {"0", "1", "0"};
        f.rotationDegrees = "30";
    }
    // Placement rotates each local feature then translates it; ring centres
    // must follow the same transform as the film's original +/-0.55 planes.
    for (int i = 1; i < 3; ++i) {
        const double z = i == 1 ? -0.55 : 0.55;
        cat.features[i].origin.x = QString::number(0.25 + 0.5 * z, 'g', 17);
        cat.features[i].origin.z = QString::number(0.4 + std::sqrt(0.75) * z, 'g', 17);
    }
    const auto tilted = generate(cat);
    int tiltedContacts = 0;
    for (const auto &v : tilted.model.vertices)
        tiltedContacts += !v.properties.boundary.isEmpty();
    u.check(tilted.errors.isEmpty() && tiltedContacts == contacts,
        "rotated and translated ring/film frames preserve every contact");
    cat = catenoid();
    cat.features[0].kind = FeatureKind::Cylinder;
    cat.features[0].sketch.clear();
    cat.features[0].profileOpen = false;
    cat.features[0].dims = {{"radius", "1"}, {"height", "1.1"}};
    cat.features[0].origin.z = "-0.55";
    const auto primitive = generate(cat);
    u.check(primitive.errors.isEmpty() && primitive.model.bodies.isEmpty(),
        "primitive face set meshes without a volume body");
    bool noInternalContacts = true;
    for (const auto &v : primitive.model.vertices)
        noInternalContacts &= v.properties.boundary.isEmpty();
    u.check(noInternalContacts, "closed primitive rim edges are interior and do not acquire boundary contacts");
}

UNIT_SUITE(filmLineChains)
{
    auto d = catenoid();
    d.axes.clear();
    d.sketches[0].plane = SketchPlane::XY;
    d.sketches[0].points = {{0, -1, 0}, {1, 1, 0}};
    auto &film = d.features[0];
    film.kind = FeatureKind::Extrude;
    film.axisRef.clear();
    film.distance = "1";
    Sketch chain;
    chain.id = "chain";
    chain.name = "Rectangular frame";
    chain.plane = SketchPlane::XZ;
    chain.points = {{0, -1, 0}, {1, 1, 0}, {2, 1, 1}, {3, -1, 1}};
    chain.entities = {{0, EntityKind::Line, 0, 1}, {1, EntityKind::Line, 1, 2},
        {2, EntityKind::Line, 2, 3}, {3, EntityKind::Line, 3, 0}};
    d.sketches.append(chain);
    Feature boundary;
    boundary.id = "chain-boundary";
    boundary.name = "Frame";
    boundary.role = Role::BoundaryCurve;
    boundary.sketch = chain.id;
    d.features = {film, boundary};
    const auto study = generate(d);
    u.check(study.errors.isEmpty(), "open extrude film with line-chain boundary: " + study.errors.join(';'));
    u.check(study.model.boundaries.size() == 4, "one boundary per chord");
    int fixed = 0;
    int sliding = 0;
    for (const auto &vertex : study.model.vertices) {
        if (vertex.properties.boundary.isEmpty())
            continue;
        fixed += vertex.properties.fixed;
        sliding += !vertex.properties.fixed && vertex.coordinates.size() == 1;
    }
    u.check(fixed == 4 && sliding > 10, "four joints stay fixed while chord interior vertices slide");
    saveSample("line-chain", d, study);
    d.sketches[1].entities.removeLast();
    const auto open = generate(d);
    u.check(open.errors.isEmpty() && open.model.boundaries.size() == 3, "open line chains are accepted");
    d.sketches[1].entities.append({4, EntityKind::Line, 1, 3});
    u.check(generate(d).errors.join(';').contains("branches"), "branched line chains are refused");
    d.sketches[1].entities = {{0, EntityKind::Arc, 0, 1, 2, 1}};
    u.check(generate(d).errors.join(';').contains("only circles"), "unsupported arc boundary is diagnosed");
    d = catenoid();
    Sketch circle;
    circle.id = "circle";
    circle.offset = "0.55";
    circle.points = {{0, 0, 0}};
    circle.entities = {{0, EntityKind::Circle, -1, -1, 0, 1}};
    d.sketches.append(circle);
    d.features[2].sketch = circle.id;
    d.features[2].origin = {};
    const auto circular = generate(d);
    u.check(circular.errors.isEmpty() && circular.model.boundaries.size() == 2, "sketch circle supplies an exact circular boundary");
    saveSample("sketch-circle", d, circular);
}
