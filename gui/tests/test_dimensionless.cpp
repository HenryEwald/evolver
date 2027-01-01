#include "unit.h"
#include "fluid/evaluator.h"
#include "fluid/commandhandles.h"
#include "fluid/commandsession.h"
#include "fluid/filmgen.h"
#include "fluid/generator.h"
#include "fluid/results.h"
#include "fluid/templates.h"
#include "fluid/vecmath.h"
#include <QDir>
#include <QCryptographicHash>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>

using namespace Fluid;
namespace {
FluidDesign bubbleDesign()
{
    auto d = FluidDesign::empty();
    d.units.system = "dimensionless";
    d.fluids[0].name = "Ambient";
    d.fluids[0].density = "1";
    d.fluids[1].name = "Gas";
    d.fluids[1].density = "0";
    d.fluids[1].tension = "1";
    d.gravity.bond = "0.3";
    d.gravity.magnitude = "ignored_invalid_magnitude";
    d.gravity.direction = {"0", "-1", "0"};
    d.mesh.targetLength = "0.15";
    d.study = {0, 10, "1e-7"};
    Feature tank;
    tank.id = "tank";
    tank.name = "Tank";
    tank.kind = FeatureKind::DomedTank;
    tank.role = Role::Wall;
    tank.dims = {{"radius", "1"}, {"length", "1.2"}, {"low_aspect", "0.5"}, {"high_aspect", "0.5"}, {"wall", "0.05"}};
    Feature gas;
    gas.id = "bubble";
    gas.name = "Bubble";
    gas.kind = FeatureKind::Sphere;
    gas.role = Role::Gas;
    gas.fluid = d.fluids[1].id;
    gas.dims = {{"radius", "0.3"}};
    d.features = {tank, gas};
    d.angles = {{gas.fluid, tank.id, "0"}};
    return d;
}
double parameter(const GeneratedStudy &study, const QString &name)
{
    for (const auto &p : study.model.parameters)
        if (p.name == name)
            return p.value.toDouble();
    return NAN;
}
QByteArray normalized(QByteArray bytes)
{
    if (bytes.startsWith("// evolver-fluid-design"))
        bytes.remove(0, bytes.indexOf('\n') + 1);
    return QString::fromUtf8(bytes)
        .replace(QRegularExpression("@author [0-9a-f-]{36}"), "@author")
        .replace(QRegularExpression("(@author init )[0-9a-f-]{36}( step )[0-9a-f-]{36}"), "\\1UUID\\2UUID").toUtf8();
}
// Retain the frozen pre-Task8 baseline. PT9 intentionally adds only info-only
// moments and their explicit report reads; remove those exact owned additions
// from a test copy before comparing every remaining emitted byte.
GeneratedStudy beforeCentroids(Unit &u, GeneratedStudy study)
{
    QSet<QString> quantities;
    QSet<Id> methods;
    QSet<QString> reportFormats;
    for (auto body = study.bodyMomentQuantities.cbegin(); body != study.bodyMomentQuantities.cend(); ++body) {
        reportFormats.insert("fluid_report body " + body.key() + " volume %.17g\\n");
        for (const auto &name : body.value()) {
            quantities.insert(name);
            reportFormats.insert("fluid_report quantity " + name + " %.17g\\n");
        }
    }
    bool informational = true;
    for (const auto &quantity : study.model.quantities) {
        if (!quantities.contains(quantity.name))
            continue;
        informational = informational && quantity.role == "info_only";
        for (const auto &method : quantity.methods)
            methods.insert(method.reference);
    }
    for (const auto &method : study.model.methodInstances)
        if (methods.contains(method.authorId))
            informational = informational && method.method == "facet_vector_integral" && method.modulus == "1";
    u.check(informational, "PT9 baseline exclusions are exclusively informational facet moments");
    study.model.quantities.removeIf([&](const auto &quantity) { return quantities.contains(quantity.name); });
    study.model.methodInstances.removeIf([&](const auto &method) { return methods.contains(method.authorId); });
    for (auto &facet : study.model.facets)
        facet.properties.quantities.removeIf([&](const auto &method) { return methods.contains(method); });
    for (auto &statement : study.program.statements) {
        const auto variable = study.program.variable(statement.variable);
        if (!variable || variable->name != "fluid_report")
            continue;
        statement.body.removeIf([&](const auto &line) {
            return line.kind == Authoring::Statement::Kind::Printf && reportFormats.contains(line.format);
        });
    }
    study.bodyMomentQuantities.clear();
    return study;
}
void save(Unit &u, const QString &name, const GeneratedStudy &study)
{
    const auto directory = qEnvironmentVariable("EVOLVER_DIMENSIONLESS_EVIDENCE_DIR");
    if (directory.isEmpty())
        return;
    QDir().mkpath(directory);
    QFile file(QDir(directory).filePath(name + ".fe"));
    const auto bytes = emitDatafile(study);
    u.check(!bytes.isEmpty() && file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size(), "export " + name);
}
}
UNIT_SUITE(fluidDimensionless)
{
    auto d = bubbleDesign();
    const auto before = d.serialize();
    const auto study = generate(d);
    u.check(study.errors.isEmpty(), "dimensionless bubble generates: " + study.errors.join("; "));
    u.check(d.serialize() == before, "effective units never change the stored document");
    u.check(study.provenance.endsWith(d.sha256Hex()), "provenance hashes original stored units");
    u.near(study.scales.sigma0, 1, 0, "dimensionless tension scale");
    u.near(study.scales.L0, 1, 0, "default dimensionless length scale");
    u.check(!study.scales.capillary, "direct Bond has no capillary scale");
    u.near(parameter(study, "bond_Gas"), -0.3, 1e-15, "gas Bond density sign and ignored invalid magnitude");
    if (!study.errors.isEmpty())
        return;
    save(u, "bubble", study);
    QStringList geometryErrors;
    const auto solids = evaluate(d, &geometryErrors);
    u.check(geometryErrors.isEmpty() && solids.size() == 2, "standalone geometry ignores stored SI units");
    if (solids.size() == 2)
        u.near(solids[1].faces[0].surface.radius, 0.3, 1e-15, "standalone radius remains design number");
    Evaluator evaluator(d);
    u.near(evaluator.length("2", nullptr).value_or(NAN), 2, 0, "standalone evaluator uses pure lengths");
    auto alternate = d;
    alternate.units.length = "cm";
    alternate.units.tension = "N/m";
    alternate.units.density = "g/cm^3";
    alternate.units.pressure = "kPa";
    alternate.units.force = "N";
    const auto changedUnits = generate(alternate);
    u.check(changedUnits.errors.isEmpty() && normalized(emitDatafile(study)) == normalized(emitDatafile(changedUnits)),
        "every stored SI unit is ignored throughout dimensionless generation");
    d.units.lengthScale = "2";
    const auto scaled = generate(d);
    u.near(scaled.scales.L0, 2, 0, "nondefault dimensionless length scale");
    u.near(parameter(scaled, "bond_Gas"), -0.3, 1e-15, "direct Bond independent of length scale");
    u.check(scaled.model.vertices.size() == study.model.vertices.size(), "L0 changes normalization without remeshing physical geometry");
    if (!scaled.model.vertices.isEmpty()) {
        for (int axis = 0; axis < 3; ++axis)
            u.near(scaled.model.vertices[0].coordinates[axis].toDouble(), study.model.vertices[0].coordinates[axis].toDouble() / 2,
                1e-15, "normalized mesh coordinate");
    }
    d.features[1].dims["target_volume"] = "0.1";
    const auto target = generate(d);
    u.check(target.errors.isEmpty(), "explicit dimensionless volume generates");
    if (!target.model.bodies.isEmpty())
        u.near(target.model.bodies[0].targetVolume.value_or("nan").toDouble(), 0.1 / 8, 1e-15, "target volume normalization uses pure length");
    d.features[1].gasModel = "ideal_gas";
    const auto idealDefault = generate(d);
    u.check(idealDefault.errors.isEmpty(), "dimensionless ideal gas default generates");
    u.near(parameter(idealDefault, "fluid_ambient_pressure"), 2, 1e-15, "default pressure is pure 1 normalized by L0");
    d.features[1].dims["ambient_pressure"] = "3";
    const auto ideal = generate(d);
    u.check(ideal.errors.isEmpty(), "explicit dimensionless ideal pressure generates");
    u.near(parameter(ideal, "fluid_ambient_pressure"), 6, 1e-15, "explicit pressure ignores stored Pa units");
    save(u, "ideal", ideal);
    for (const QString scale : {QString("0"), QString("-1"), QString("unknown_scale")}) {
        auto bad = bubbleDesign();
        bad.units.lengthScale = scale;
        u.check(!generate(bad).errors.isEmpty(), "invalid dimensionless length scale refused: " + scale);
    }
    auto invalid = bubbleDesign();
    invalid.fluids[0].density = "0";
    u.check(generate(invalid).errors.join(';').contains("reference density"), "zero reference density refused");
    invalid.fluids[0].density = "-1";
    u.check(!generate(invalid).errors.isEmpty(), "negative density refused");
    invalid.fluids[0].density = "1e308";
    invalid.gravity.bond = "10";
    const auto huge = generate(invalid);
    u.check(huge.errors.isEmpty(), "finite large reference density generates");
    u.near(parameter(huge, "bond_Gas"), -10, 1e-15, "density ratio evaluated before multiplication avoids overflow");
    invalid.gravity.bond.clear();
    u.check(!generate(invalid).errors.isEmpty(), "magnitude expression is validated when Bond is absent");
    auto referenceDesign = bubbleDesign();
    auto unused = referenceDesign.fluids[1];
    unused.id = "unused-reference";
    unused.name = "Unused reference";
    unused.density = "3";
    referenceDesign.fluids.append(unused);
    const auto unusedReference = generate(referenceDesign);
    u.check(unusedReference.errors.isEmpty(), "unused fluid participates in complete reference density");
    u.near(parameter(unusedReference, "bond_Gas"), -0.1, 1e-15, "single-body Bond includes unused maximum density");
    for (const auto &density : {QString("-1"), QString("1e309")}) {
        referenceDesign.fluids.last().density = density;
        u.check(!generate(referenceDesign).errors.isEmpty(), "unused invalid reference density refused: " + density);
    }

    auto multi = bubbleDesign();
    multi.fluids[1].density = "0.25";
    auto secondFluid = multi.fluids[1];
    secondFluid.id = "second-fluid";
    secondFluid.name = "Dense";
    secondFluid.density = "2";
    multi.fluids.append(secondFluid);
    multi.features[1].dims["radius"] = "0.15";
    multi.mesh.targetLength = "0.05";
    multi.features[1].origin.x = "-0.3";
    auto second = multi.features[1];
    second.id = "second-body";
    second.name = "Second";
    second.fluid = secondFluid.id;
    second.origin.x = "0.3";
    multi.features.append(second);
    multi.angles.append({secondFluid.id, multi.features[0].id, "0"});
    const auto bodies = generate(multi);
    u.check(bodies.errors.isEmpty() && bodies.model.bodies.size() == 2, "dimensionless multibody generates: " + bodies.errors.join(';'));
    u.near(bodies.scales.L0, 1, 0, "multibody common dimensionless scale");
    u.near(parameter(bodies, "bond_Gas_1"), -0.1125, 1e-15, "body density difference uses complete design maximum");
    u.near(parameter(bodies, "bond_Dense_2"), 0.15, 1e-15, "second body keeps positive density ratio");
    save(u, "multibody", bodies);

    auto obstacle = bubbleDesign();
    obstacle.gravity.bond = "0";
    obstacle.units.lengthScale = "2";
    obstacle.axes.append({"copy-axis", "Offset axis", {"0.7", "0", "0"}, {"0", "0", "1"}});
    Feature plate;
    plate.id = "plate";
    plate.name = "Obstacle";
    plate.kind = FeatureKind::Plate;
    plate.role = Role::Obstacle;
    plate.origin = {"0.9", "0", "0.7"};
    plate.dims = {{"width", "0.2"}, {"depth", "0.2"}, {"copies", "2"}, {"copy_axis_point", "0.7,0,0"}, {"copy_axis_dir", "0,0,1"}};
    obstacle.features.append(plate);
    const auto obstacles = generate(obstacle);
    u.check(obstacles.errors.isEmpty() && obstacles.obstacles.size() == 2, "dimensionless obstacle copies generate: " + obstacles.errors.join(';'));
    if (!obstacles.obstacles.isEmpty()) {
        u.near(obstacles.obstacles[0].halfThickness, 0.02, 1e-15, "implicit .02 L0 thickness normalizes to .02");
        u.near(obstacles.obstacles[0].origin.x, 0.45, 1e-15, "copy axis and origin use pure lengths divided by L0");
        u.near(obstacles.obstacles[1].origin.x, 0.25, 1e-15, "copy rotation preserves offset physical axis");
    }
    QString why;
    const auto loaded = FluidDesign::fromJson(obstacle.toJson(), &why);
    u.check(loaded.has_value(), "dimensionless obstacle default JSON reload: " + why);
    if (loaded) {
        const auto reloaded = generate(*loaded);
        u.check(reloaded.errors.isEmpty() && normalized(emitDatafile(obstacles)) == normalized(emitDatafile(reloaded)),
            "implicit thickness survives JSON roundtrip without SI conversion");
    }
    obstacle.features.last().dims["half_thickness"] = "0.03*L";
    const auto localLength = generate(obstacle);
    if (!localLength.obstacles.isEmpty())
        u.near(localLength.obstacles[0].halfThickness, 0.03, 1e-15, "explicit local length-scale thickness");
    obstacle.features.last().dims["half_thickness"] = "missing_expression";
    u.check(!generate(obstacle).errors.isEmpty(), "unrelated obstacle expression error remains visible");

    PhysicalResults results;
    results.energy = 3;
    results.L0 = 2;
    results.sigma0 = 1;
    results.bodies.append({"Gas", 0.5, 0.5, 2, 0.25});
    const auto rows = resultRows(results, d.units);
    bool energy = false;
    bool volume = false;
    for (const auto &row : rows) {
        energy |= row.quantity == "Energy" && row.value == "3" && row.unit == "1";
        volume |= row.quantity == "Gas volume" && row.value == "0.5";
    }
    u.check(energy && volume, "Results displays pure numbers without SI scaling");

    const auto entry = templateLibrary().value(0);
    auto si = loadTemplate(entry.resource, nullptr);
    u.check(si.has_value(), "SI stale-Bond regression fixture loads");
    if (si) {
        const auto ordinary = generate(*si);
        si->gravity.bond = "invalid_stale_bond";
        const auto stale = generate(*si);
        u.check(stale.errors.isEmpty() && normalized(emitDatafile(ordinary)) == normalized(emitDatafile(stale)),
            "SI ignores stale Bond and retains magnitude and capillary scale");
    }
}

UNIT_SUITE(fluidDimensionlessHandles)
{
    auto d = FluidDesign::empty();
    d.units.system = "dimensionless";
    d.gravity.enabled = false;
    Sketch sketch;
    sketch.id = "handle-profile";
    sketch.points = {{0, 0, 0}, {1, 1, 0}, {2, 1, 1}, {3, 0, 1}};
    sketch.entities = {{0, EntityKind::Line, 0, 1}, {1, EntityKind::Line, 1, 2},
        {2, EntityKind::Line, 2, 3}, {3, EntityKind::Line, 3, 0}};
    d.sketches.append(sketch);
    CommandContext context;
    context.sketch = sketch.id;
    CommandSession session(CommandKind::Extrude, d, context);
    session.setValue("distance", "2");
    u.check(session.beginHandle("distance"), "dimensionless extrusion handle begins");
    session.dragHandle(1);
    u.near(session.value("distance").toDouble(), 3, 1e-15, "handle displacement remains pure 1 with stored mm");
    QString why;
    const auto proposal = session.proposed(&why);
    u.check(proposal.has_value(), "dimensionless handle proposal: " + why);
    if (proposal) {
        const auto handles = commandHandles(CommandKind::Extrude, *proposal, session.context());
        u.check(handles.size() == 1, "one extrusion handle");
        if (!handles.isEmpty())
            u.near(handles[0].value, 3, 1e-15, "handle physical length equals design number");
        CommandContext moving;
        moving.feature = proposal->features.last().id;
        CommandSession move(CommandKind::Move, *proposal, moving);
        u.check(move.beginGizmo(), "dimensionless placement gizmo begins");
        move.dragGizmo(0, 1, 0);
        const auto moved = move.proposed(&why);
        u.check(moved.has_value(), "dimensionless gizmo proposal");
        if (moved)
            u.near(Evaluator(*moved).length(moved->features.last().origin.x, nullptr).value_or(NAN), 1, 1e-15,
                "gizmo placement stores pure length without mm multiplier");
    }
}

UNIT_SUITE(fluidDimensionlessFilms)
{
    auto d = FluidDesign::empty();
    d.units.system = "dimensionless";
    d.units.lengthScale = "2";
    d.gravity.enabled = false;
    d.mesh.targetLength = "0.25";
    d.study = {0, 10, "1e-7"};
    Sketch profile;
    profile.id = "film-profile";
    profile.plane = SketchPlane::XZ;
    profile.points = {{0, 1, -0.55}, {1, 1, 0.55}};
    profile.entities = {{0, EntityKind::Line, 0, 1}};
    d.sketches.append(profile);
    d.axes.append({"film-axis", "Axis", {}, {"0", "0", "1"}});
    Feature film;
    film.id = "film";
    film.name = "Film";
    film.kind = FeatureKind::Revolve;
    film.role = Role::Film;
    film.profileOpen = true;
    film.sketch = profile.id;
    film.axisRef = "film-axis";
    d.features.append(film);
    for (int end = 0; end < 2; ++end) {
        Sketch rim;
        rim.id = "rim-" + QString::number(end);
        rim.points = {{0, 0, 0}};
        SketchEntity circle;
        circle.id = 0;
        circle.kind = EntityKind::Circle;
        circle.centre = 0;
        circle.radius = 1;
        rim.entities = {circle};
        d.sketches.append(rim);
        Feature boundary;
        boundary.id = rim.id;
        boundary.name = rim.id;
        boundary.role = Role::BoundaryCurve;
        boundary.sketch = rim.id;
        boundary.origin.z = end == 0 ? "-0.55" : "0.55";
        d.features.append(boundary);
    }
    const auto study = generate(d);
    u.check(study.errors.isEmpty(), "nondefault L0 film with sketched rims: " + study.errors.join(';'));
    u.near(study.scales.L0, 2, 0, "film uses declared L0");
    u.near(study.scales.sigma0, 1, 0, "film uses unit tension scale");
    u.check(study.model.bodies.isEmpty() && study.model.boundaries.size() == 2, "film rims emit two boundaries without bodies");
    if (!study.model.boundaries.isEmpty())
        u.check(study.model.boundaries[0].components[0].contains("0.5"), "pure sketch radius normalized by L0, not scaled twice");
    auto effective = d;
    effective.units = effectiveUnits(d.units);
    const auto direct = generateFilms(d);
    u.check(direct.errors.isEmpty() && normalized(emitDatafile(direct)) == normalized(emitDatafile(generateFilms(effective))),
        "direct film entry also ignores stored SI fields");
    save(u, "film", study);
}

UNIT_SUITE(fluidSiEmissionCompatibility)
{
    const auto directory = qEnvironmentVariable("EVOLVER_SI_BASELINE_DIR");
    struct Fixture { QString stem, sha256; int bytes; };
    // The sphere drop, sphere bridge and tank ring baselines include parentheses
    // around the wall cross-product's negative coefficients for 2.70a.
    const QVector<Fixture> fixtures{
        {"01-sessile-drop", "64a9309d0258bebcd2fd9bbb5f4423b9b8639f6829cee92e5617058ac276deac", 288036},
        {"02-pendant-drop", "8ad6d6085d312f96d665b740460f754b0332655cd3cd239e50e6ca312ed280cd", 247454},
        {"03-inclined-drop", "960b190cbaeda1b28846b1e9be3eb4504b6a3bd6679c2082e46d8881280284a1", 217719},   // FIX-488: pinned vertices and edges are fixed
        {"04-sphere-drop", "0e4bf592f0ae269bb5d39e412a7500aa51655e8bf02ff568c1efd9094e3c3c77", 341494},
        {"05-plate-bridge", "5d820dce12b99ec5a4c89c8236c81293f43b8a2cecd933cc941f4ca21437c92f", 444333},
        {"06-rod-bridge", "7f4c015d7b4a14b51f37e7171f208f9a294082a883458e956469f4f1d0684127", 251696},
        {"07-sphere-bridge", "7a0069378daac5a05f91274a78624c676e27903db2de4d4a1cff10538042ad60", 449035},
        {"08-solder-column", "08031b34b180b4ca593f819907aed8bbcf89f7e2ab8180ef67361c2da29f3f86", 177914},   // FIX-488: pinned vertices and edges are fixed
        {"09-tank-ring", "2dfade5ae878e466602725ec4e99f724e59c3515f2d3866c902edcbe3c331b6b", 317822},   // D-270: CONVEX gap schedule (FIX-012 volconst sign before); FIX-008 exact quarter-turn rotations
        {"10-two-layer", "a14105649b43de180220686556640693c1939fa9d680a1b9c933cfcd7f052c51", 830379},
        {"11-bubble-in-drop", "410421ae5c2361a8addfba3e6f0bc40526d3a548b1460fa16b66ca0f2c045683", 1613156},
        {"12-double-bubble", "0e9e7f8b5716f320a31fe65f3685da4b7f797de0f1f11ed28714d6683173d80f", 255085},
        {"13-spline-tank", "bfd2283de8aa0a54e0e6c53633a8f2554a464240c7e5dc3021a01be36abf14b4", 476379},
        {"14-catenoid-film", "d16b6386b985f59d1f0c8d173a7bf4ac88e5ae4c08b86e4a5b405b606b5008dc", 66012}
    };
    const auto library = templateLibrary();
    u.check(library.size() == 17, "seventeen templates, with fourteen historical SI emission baselines");
    int compared = 0;
    for (const auto &entry : library) {
        QString why;
        const auto design = loadTemplate(entry.resource, &why);
        u.check(design.has_value(), "SI fixture loads " + entry.title + ": " + why);
        if (!design)
            continue;
        if (QStringList{"15-zero-vane-tank", "16-flattened-tube", "17-elliptic-tube"}.contains(QFileInfo(entry.resource).baseName())) {
            u.check(design->units.system == "dimensionless", QFileInfo(entry.resource).baseName() + " is dimensionless, outside the pre-Task8 SI cohort");
            continue;
        }
        ++compared;
        const auto study = generate(*design);
        u.check(study.errors.isEmpty(), "SI fixture generates " + entry.title + ": " + study.errors.join(';'));
        const auto actual = normalized(emitDatafile(beforeCentroids(u, study)));
        const auto stem = QFileInfo(entry.resource).baseName();
        const auto actualHash = QCryptographicHash::hash(actual, QCryptographicHash::Sha256).toHex();
        bool matches = false;
        for (const auto &fixture : fixtures)
            if (fixture.stem == stem)
                matches = actual.size() == fixture.bytes && actualHash == fixture.sha256.toLatin1();
        u.check(matches, entry.title + " matches the SI emission baseline (" +
                QString::number(actual.size()) + " bytes, SHA-256 " + QString::fromLatin1(actualHash) + ")");
        if (!directory.isEmpty()) {
            QFile baseline(QDir(directory).filePath(stem + ".fe"));
            u.check(baseline.open(QIODevice::ReadOnly), "pre-change fixture exists " + entry.title);
            const auto expected = baseline.readAll();
            int mismatch = 0;
            while (mismatch < actual.size() && mismatch < expected.size() && actual[mismatch] == expected[mismatch])
                ++mismatch;
            u.check(actual == expected, entry.title + " SI emission byte-identical, compared " + QString::number(mismatch) + " bytes");
        }
    }
    u.check(compared == fixtures.size(), "all fourteen frozen SI emission baselines are still compared");
}
