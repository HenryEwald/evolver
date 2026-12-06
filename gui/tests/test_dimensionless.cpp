#include "legacyemission.h"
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
    // The cohort is historical (the pre-Task 8 SI designs). Refreshed on the pinned
    // Windows kit, 2026-12-05: 01-13 change only by D-257's gravity, gravity_wall,
    // tension_update and update_tension blocks and the facet and edge method lists
    // (verified against a pre-step-6 build); 10 also carries the step-4 lens seed.
    // 14 is unchanged.
    const QVector<Fixture> fixtures{
        {"01-sessile-drop", "dd5dfc36c2a2b5fba82b26d2204621e2c2fb26959ced920e4dd1755d8362b7cf", 244575},
        {"02-pendant-drop", "77ad5d730553fc66d56519b54d9291b6f42d04e924a6b0bd1128abbc746de7be", 213020},
        {"03-inclined-drop", "1036e45de4e63a1e22b3d97192d9d258fb98f6a2b761427076721e5d927313e5", 184270},
        {"04-sphere-drop", "7df61a42817c3956b5e021b01a847d9001afd30248d96f0f654c1eb466591afc", 211815},
        {"05-plate-bridge", "1d124791ea24f82d232ffd72276bb01805a6b70cc52446fc0867ff9181accc49", 388492},
        {"06-rod-bridge", "82087699f919a49c90c50b3a092e0c939d6af828f34ce35c827fe094d31fa683", 220274},
        {"07-sphere-bridge", "a5390901cb024932797e50bebeb2bbefd3b7b12b61ee11b1b28343d241f9ecb2", 256737},
        {"08-solder-column", "e4620527bd6fdcce642a7c8fd2b5c5d999dbd9d771e807d6cf1eeb5510e6a501", 142784},
        {"09-tank-ring", "ece6aa234c7c955e12e836c9b0723771310b72fab69f4d3fe6cbf56c8a36485a", 278947},
        {"10-two-layer", "79b28e987460defbfeee72f82b712889ad339c764c1e3e3ec9b48a2ba31e7b13", 691486},
        {"11-bubble-in-drop", "38d4cb1078f87da1bae4013c1bce2771bd4f204888ffa8faecd0fd2ee08bb1d0", 1068240},
        {"12-double-bubble", "5cfe859f335c38e1f626722b955342121b6e886b85a97494c3df5eed2e5435dd", 165111},
        {"13-spline-tank", "6f6528c0fe3c5448bbe9a3beb541eb412604d0d2aafcf4f1832090726b50cb73", 413282},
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
        const auto actual = withoutSolveRecordAndCorners(normalized(emitDatafile(beforeCentroids(u, study))));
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
