#include "unit.h"
#include "limitsearch_cases.h"
#include "fluid/bodyextent.h"
#include "fluid/criticalfill.h"
#include "fluid/generator.h"
#include "fluid/limitadapter.h"
#include "fluid/limitsearchpanel.h"
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>

// SE-FIT step 1a/1b pure checks (planning/gui/SE-FIT-PLAN.md). Fixtures T and
// R run through LimitCases, shared with gui/tests/portable/limitsearch_check.cpp.
UNIT_SUITE(limitSearch)
{
    QJsonObject provenance{{"datafile_sha256","input"},{"commands_sha256","commands"}};
    QMap<QString,QString> files{{"model.fe","input"},{"run.cmd","commands"}};
    QStringList reads;
    auto hash=[&](const QString &file){reads<<file;return files.value(file);};
    u.check(verifyLimitArtifacts(provenance,hash)&&!reads.contains("solved.dmp"),"legacy: no unrecorded dump read");
    provenance["dump_sha256"]="";
    u.check(!verifyLimitArtifacts(provenance,hash),"legacy: empty dump hash does not bypass verification");
    provenance["dump_sha256"]="dump";
    u.check(!verifyLimitArtifacts(provenance,hash),"reload: missing required dump refused");
    files["solved.dmp"]="dump";
    u.check(verifyLimitArtifacts(provenance,hash),"reload: restored dump accepted");
    LimitCases::run([&u](bool ok, const std::string &name) { u.check(ok, QString::fromStdString(name)); });
    // The legacy Critical fill planner keeps its [0,1] clamp and semantics.
    Fluid::CriticalFillPlan legacy; Fluid::recordProbe(legacy, {-0.25, Fluid::FillProbe::Yes, "negative"});
    u.check(legacy.state == "failed", "legacy fill: negative fill still rejected by the unchanged planner");
    Fluid::CriticalFillPlan fresh;
    u.check(Fluid::nextFills(fresh).size() == 4 && fresh.lo == 0 && fresh.hi == 1 && fresh.tolerance == 0.0025, "legacy fill: defaults unchanged");
}

namespace {
using namespace Fluid;
QJsonObject ref(const QString &id) { return {{"vertex", QJsonObject{{"id", id}, {"type", "vertex"}, {"null", false}}}}; }
QJsonObject facet(const QString &id, const QString &front, const QString &back, QStringList corners)
{
    QJsonArray c; for (const auto &v : corners) c.append(ref(v));
    return {{"id", id}, {"type", "facet"}, {"valid", true}, {"corners", c},
            {"front_body", QJsonObject{{"ordinal", front}}}, {"back_body", QJsonObject{{"ordinal", back}}}};
}
QJsonObject vertex(const QString &id, const QStringList &xyz)
{
    return {{"id", id}, {"type", "vertex"}, {"valid", true}, {"coordinates", QJsonArray{xyz[0], xyz[1], xyz[2]}}};
}
QJsonObject page(const QString &type, const QJsonArray &elements) { return {{"type", type}, {"elements", elements}, {"more", false}}; }
ExtentModel linearModel()
{
    ExtentModel m; m.representation = "soapfilm"; m.modelType = "linear"; m.spaceDimension = 3; m.torus = false; m.symmetry = false;
    m.generation = 4; m.revision = 17; m.lengthUnit = "L0"; return m;
}
// Asymmetric tetrahedron (body 1) beside a second body (body 2), all dyadic.
QJsonArray facets()
{
    return {facet("f1", "1", "0", {"a", "b", "c"}), facet("f2", "0", "1", {"a", "b", "d"}), facet("f3", "1", "0", {"a", "c", "d"}),
            facet("f4", "1", "0", {"b", "c", "d"}), facet("g1", "2", "0", {"p", "q", "r"})};
}
QJsonArray vertices(double dx, double dy, double dz)
{
    const auto n = [](double x) { return QString::number(x, 'g', 17); };
    return {vertex("a", {n(0.25 + dx), n(-0.5 + dy), n(1.125 + dz)}), vertex("b", {n(1.5 + dx), n(0.75 + dy), n(1.25 + dz)}),
            vertex("c", {n(-0.75 + dx), n(2.0 + dy), n(0.5 + dz)}), vertex("d", {n(0.5 + dx), n(0.25 + dy), n(3.0 + dz)}),
            vertex("p", {"9", "9", "9"}), vertex("q", {"10", "9", "9"}), vertex("r", {"9", "10", "-9"})};
}
std::optional<BodyExtent> read(const QString &body, double dx = 0, double dy = 0, double dz = 0, QString *why = nullptr)
{
    BodyExtentReader r(body, linearModel());
    r.facetPage(page("facet", facets()), 17); r.vertexPage(page("vertex", vertices(dx, dy, dz)), 17);
    auto e = r.finish(); if (why) *why = r.error(); return e;
}
}

UNIT_SUITE(bodyExtent)
{
    auto e = read("1");
    u.check(e && e->facets == 4 && e->vertices == 4, "A1: four facets and four vertices of body 1 measured");
    if (!e) return;
    u.check(e->min[0].value == -0.75 && e->max[0].value == 1.5 && e->min[1].value == -0.5 && e->max[1].value == 2.0 && e->min[2].value == 0.5 && e->max[2].value == 3.0,
            "A1: model-frame min/max on all axes");
    u.check(e->max[2].vertex == "d" && e->min[0].vertex == "c" && e->unit == "L0" && e->revision == 17, "A1: extreme vertex identity, units and revision retained");
    auto moved = read("1", 0.5, -2, 0.125);
    bool shifted = moved.has_value();
    for (int i = 0; shifted && i < 3; ++i) {
        const double d = i == 0 ? 0.5 : i == 1 ? -2 : 0.125;
        shifted = moved->min[i].value - e->min[i].value == d && moved->max[i].value - e->max[i].value == d;
    }
    u.check(shifted, "A1: translation shifts each axis by exactly its component");
    auto withCamera = page("vertex", vertices(0, 0, 0)); withCamera["view_matrix"] = QJsonArray{0, 1, 0, 0};
    BodyExtentReader cam("1", linearModel()); cam.facetPage(page("facet", facets()), 17); cam.vertexPage(withCamera, 17);
    const auto rotated = cam.finish();
    u.check(rotated && rotated->toJson() == e->toJson(), "A1: no camera input; display fields cannot change the measurement");
    auto other = read("2");
    u.check(other && other->facets == 1 && other->max[0].value == 10 && other->min[2].value == -9, "A1: second body measured independently");
    QString why;
    u.check(!read("", 0, 0, 0, &why) && why.contains("Select one body"), "A1: empty selection refused");
    u.check(!read("3", 0, 0, 0, &why) && why.contains("No facets bound body 3"), "A1: missing body refused");
    auto unitless = linearModel(); unitless.lengthUnit.clear();
    BodyExtentReader noUnit("1", unitless); u.check(noUnit.failed() && noUnit.error().contains("unit unknown"), "A1: missing units refused");
    BodyExtentReader stale("1", linearModel()); stale.facetPage(page("facet", facets()), 17);
    u.check(!stale.vertexPage(page("vertex", vertices(0, 0, 0)), 18) && !stale.finish() && stale.error().contains("stale"), "A1: revision change during read refused");
    BodyExtentReader partial("1", linearModel()); partial.facetPage(page("facet", facets()), 17);
    QJsonArray three = vertices(0, 0, 0); three.removeAt(3); partial.vertexPage(page("vertex", three), 17);
    u.check(!partial.finish() && partial.error().contains("1 body vertices missing"), "A1: incomplete geometry refused");
    for (const auto &[field, value] : QVector<QPair<QString, QString>>{{"model_type", "quadratic"}, {"model_type", "lagrange"}, {"representation", "string"}}) {
        auto m = linearModel(); if (field == "model_type") m.modelType = value; else m.representation = value;
        BodyExtentReader r("1", m); u.check(r.failed(), "A1: unsupported " + value + " model refused");
    }
    auto torus = linearModel(); torus.torus = true; auto unknown = linearModel(); unknown.symmetry.reset();
    u.check(BodyExtentReader("1", torus).failed() && BodyExtentReader("1", unknown).error().contains("unpublished"), "A1: torus refused and unpublished symmetry unknown");
    QJsonArray quad = facets(); auto f = quad[0].toObject(); auto corners = f["corners"].toArray(); corners.append(ref("e")); f["corners"] = corners; quad[0] = f;
    BodyExtentReader curved("1", linearModel()); u.check(!curved.facetPage(page("facet", quad), 17) && curved.error().contains("triangular"), "A1: non-triangular facet refused");
    BodyExtentReader precise("1", linearModel()); precise.facetPage(page("facet", facets()), 17);
    auto exact = vertices(0, 0, 0); exact[3] = vertex("d", {"0.5", "0.25", "3.0000000000000004"}); precise.vertexPage(page("vertex", exact), 17);
    const auto p = precise.finish();
    u.check(p && p->max[2].text == "3.0000000000000004" && p->toJson().value("max").toObject().value("z").toString() == "3.0000000000000004", "A1: engine decimal preserved unrounded");
    const auto top = extremeOf(*e, 2, true), bottom = extremeOf(*e, 2, false);
    u.check(top && bottom && top->value == 3 && bottom->value == 0.5 && !extremeOf(*e, 3, true), "A1: observable selects axis and sense");
    ExtentModel fromState = ExtentModel::fromState({{"representation", "soapfilm"}, {"model_type", "linear"}, {"space_dimension", "3"}}, {{"torus", false}, {"symmetry_group", false}}, 4, 17, "L0");
    u.check(!BodyExtentReader("1", fromState).failed(), "A1: state values and capabilities map to a supported model");
    ExtentModel old = ExtentModel::fromState({{"representation", "soapfilm"}, {"model_type", "linear"}, {"space_dimension", "3"}}, {}, 4, 17, "L0");
    u.check(BodyExtentReader("1", old).failed(), "A1: an old peer without torus/symmetry keys stays unknown");
}

// Real element pages and separate CLI extrema, both written by
// planning/gui/validation/se-fit-1a/check-extent.py.
UNIT_SUITE(bodyExtentEngine)
{
    QFile file(QStringLiteral(EVOLVER_SOURCE_ROOT "/gui/tests/data/bodyextent-engine.json"));
    const bool opened = file.open(QIODevice::ReadOnly);
    const auto fixture = QJsonDocument::fromJson(opened ? file.readAll() : QByteArray()).object();
    u.check(!fixture.isEmpty(), "A1: engine capture loaded");
    if (fixture.isEmpty()) return;
    const auto measure = [&](const QString &state, const QString &body, QString *why = nullptr) {
        const auto s = fixture[state].toObject(); const qint64 revision = s["revision"].toString().toLongLong();
        BodyExtentReader r(body, ExtentModel::fromState(s["values"].toObject(), s["capabilities"].toObject(), s["generation"].toString().toLongLong(), revision, "L0"));
        for (const auto &p : s["facet"].toArray()) r.facetPage(p.toObject(), revision);
        for (const auto &p : s["vertex"].toArray()) r.vertexPage(p.toObject(), revision);
        const auto e = r.finish(); if (why) *why = r.error(); return e;
    };
    static const char *axes[3] = {"x", "y", "z"};
    const auto shift = fixture["shift"].toArray();
    for (const QString body : {"1", "2"}) {
        QString why;
        const auto base = measure("base", body, &why), camera = measure("camera", body), moved = measure("moved", body);
        u.check(base && camera && moved, "A1: engine pages of body " + body + " measured " + why);
        if (!base || !camera || !moved) continue;
        // One refinement of a tetrahedron: 16 facets on 4 corners and 6 midpoints.
        u.check(base->facets == 16 && base->vertices == 10, "A1: engine body " + body + " boundary only");
        const auto agrees = [&](const BodyExtent &e, const QString &state) {
            const auto cli = fixture["cli"].toObject()[state].toObject()[body].toObject(); bool same = true;
            for (int i = 0; i < 3; ++i) {
                bool a = false, b = false;
                same = same && e.min[i].value == cli["min"].toObject()[axes[i]].toString().toDouble(&a)
                    && e.max[i].value == cli["max"].toObject()[axes[i]].toString().toDouble(&b) && a && b;
            }
            return same;
        };
        u.check(agrees(*base, "base") && agrees(*moved, "moved"), "A1: engine extrema of body " + body + " equal the independent CLI exactly");
        bool exact = true, shifted = shift.size() == 3;
        for (int i = 0; shifted && i < 3; ++i) {
            exact = exact && camera->min[i].text == base->min[i].text && camera->max[i].text == base->max[i].text
                && camera->min[i].vertex == base->min[i].vertex && camera->max[i].vertex == base->max[i].vertex;
            const double d = shift[i].toString().toDouble();
            shifted = moved->min[i].value - base->min[i].value == d && moved->max[i].value - base->max[i].value == d;
        }
        u.check(exact, "A1: engine camera rotation leaves body " + body + " extrema identical");
        u.check(shifted, "A1: engine translation shifts body " + body + " by its components");
    }
    QString why;
    u.check(!measure("base", "3", &why) && why.contains("No facets bound body 3"), "A1: engine model without body 3 refused");
    u.check(!measure("quadratic", "1", &why) && why.contains("curved"), "A1: engine quadratic model refused");
}

namespace {
FluidDesign bondBubble()
{
    auto d = FluidDesign::empty();
    d.units.system = "dimensionless";
    d.fluids[0].name = "Ambient"; d.fluids[0].density = "1";
    d.fluids[1].name = "Gas"; d.fluids[1].density = "0"; d.fluids[1].tension = "1";
    d.gravity.bond = "0.3"; d.gravity.direction = {"0", "0", "-1"};
    d.mesh.targetLength = "0.15"; d.study = {0, 10, "1e-7"};
    Feature tank; tank.id = "tank"; tank.name = "Tank"; tank.kind = FeatureKind::DomedTank; tank.role = Role::Wall;
    tank.dims = {{"radius", "1"}, {"length", "1.2"}, {"low_aspect", "0.5"}, {"high_aspect", "0.5"}, {"wall", "0.05"}};
    Feature gas; gas.id = "bubble"; gas.name = "Bubble"; gas.kind = FeatureKind::Sphere; gas.role = Role::Gas; gas.fluid = d.fluids[1].id; gas.dims = {{"radius", "0.3"}};
    d.features = {tank, gas}; d.angles = {{gas.fluid, tank.id, "0"}};
    return d;
}
}

UNIT_SUITE(signedBond)
{
    const auto base = bondBubble();
    for (double bo : {-0.5, 0.0, 0.5}) {
        QString why; const auto d = withSignedBond(base, bo, &why);
        u.check(d && d->gravity.bond == exactDecimal(bo) && d->gravity.direction.z == "-1", "A2: Bo " + exactDecimal(bo) + " sets only the Bond expression");
        if (!d) continue;
        const auto study = generate(*d);
        u.check(study.errors.isEmpty(), "A2: Bo " + exactDecimal(bo) + " generates: " + study.errors.join("; "));
        const auto bonds = generatedBondParameters(study);
        u.check(bonds.size() == 1 && bonds.contains("bond_Gas") && bonds.value("bond_Gas").toDouble() == -bo, "A2: gas bond parameter is -Bo for Bo " + exactDecimal(bo));
        const auto record = signedBondRecord(*d, study, bo);
        u.check(record.value("bond").toString() == exactDecimal(bo) && record.value("bond_parameters").toObject().value("bond_Gas").toString() == bonds.value("bond_Gas"), "A2: mapping record for Bo " + exactDecimal(bo));
        QJsonObject state{{"parameters", QJsonArray{QJsonObject{{"name", "bond_Gas"}, {"value", exactDecimal(-bo)}}}}};
        u.check(verifyAppliedBond(study, state).isEmpty(), "A2: applied engine value verified for Bo " + exactDecimal(bo));
        state["parameters"] = QJsonArray{QJsonObject{{"name", "bond_Gas"}, {"value", exactDecimal(-bo + 1e-9)}}};
        u.check(!verifyAppliedBond(study, state).isEmpty(), "A2: mismatched applied value refused for Bo " + exactDecimal(bo));
        u.check(!verifyAppliedBond(study, {}).isEmpty() && !verifyAppliedBond(GeneratedStudy{}, state).isEmpty(), "A2: missing engine parameter or generated load refused");
    }
    QString why;
    u.check(!withSignedBond(base, NAN, &why) && why.contains("finite"), "A2: non-finite Bo refused");
    auto si = base; si.units.system = "si";
    u.check(!withSignedBond(si, 0.1, &why) && why.contains("dimensionless"), "A2: SI design refused");
    auto off = base; off.gravity.enabled = false;
    u.check(!withSignedBond(off, 0.1, &why) && why.contains("disabled"), "A2: disabled gravity refused");
    auto gradient = base; gradient.acceleration.model = "gradient"; gradient.acceleration.omega = "2";
    u.check(!withSignedBond(gradient, 0.1, &why) && why.contains("no uniform Bond load"), "A2: gradient-only acceleration refused (generator clears uniform load)");
    auto both = base; both.acceleration.model = "both"; both.acceleration.omega = "2";
    const auto combined = withSignedBond(both, -0.25, &why);
    const auto combinedStudy = combined ? generate(*combined) : GeneratedStudy{};
    u.check(combined && combinedStudy.errors.isEmpty() && generatedBondParameters(combinedStudy).value("bond_Gas").toDouble() == 0.25 && signedBondRecord(*combined, combinedStudy, -0.25).value("acceleration_model") == "both",
            "A2: uniform plus gradient keeps the signed load");
    u.check(exactDecimal(0.1).toDouble() == 0.1 && exactDecimal(-1e-300).toDouble() == -1e-300, "A2: exact decimal round-trips");
}

UNIT_SUITE(gasVolume)
{
    const auto base = bondBubble();
    const double pi = 3.14159265358979323846;
    QString why;
    const auto state = [](const QString &target, const QString &volume, bool fixed = true) {
        return QJsonObject{{"bodies", QJsonArray{QJsonObject{{"ordinal", "1"}, {"target_volume", target}, {"volume", volume}, {"fixed_volume", fixed}}}}};
    };
    QStringList models;
    for (double v : {0.01, 4 * pi * 0.027 / 3, 0.2}) {
        const auto d = withGasVolume(base, "bubble", v, &why); const auto name = exactDecimal(v);
        u.check(d && d->gravity.bond == base.gravity.bond && d->features[0].dims == base.features[0].dims && base.features[1].dims.value("radius") == "0.3",
                "volume " + name + " changes only the copied sphere: " + why);
        if (!d) continue;
        const auto study = generate(*d);
        u.check(study.errors.isEmpty() && verifyGeneratedVolume(study, "1", v).isEmpty(), "volume " + name + " regenerates with its target: " + study.errors.join("; ") + verifyGeneratedVolume(study, "1", v));
        if (!study.errors.isEmpty()) continue;
        models << QString::fromUtf8(emitDatafile(study));
        const auto target = *study.model.bodies[0].targetVolume;
        const auto record = gasVolumeRecord(*d, study, "bubble", "1", v);
        u.check(record.value("gas_volume") == name && record.value("generated_target") == target && record.value("radius") == d->features[1].dims.value("radius"), "volume " + name + " mapping record");
        const double t = target.toDouble();
        u.check(verifyAppliedVolume(study, "1", v, state(target, exactDecimal(t * (1 + 1e-10)))).isEmpty(), "volume " + name + " applied target and solved volume accepted");
        u.check(verifyAppliedVolume(study, "1", v, state(exactDecimal(t * (1 + 1e-9)), target)).contains("differs from generated"), "volume " + name + " other engine target refused");
        u.check(verifyAppliedVolume(study, "1", v, state(target, exactDecimal(t * (1 + 1e-6)))).contains("misses its target")
                    && verifyAppliedVolume(study, "1", v, state(target, "nan")).contains("misses its target"), "volume " + name + " unmet or non-finite solved volume refused");
        u.check(verifyAppliedVolume(study, "1", v, state(target, target, false)).contains("no fixed volume")
                    && verifyAppliedVolume(study, "1", v, {}).contains("does not list") && verifyAppliedVolume(study, "1", v * 1.001, state(target, target)).contains("differs from requested"),
                "volume " + name + " unfixed, missing or stale body refused");
    }
    u.check(models.size() == 3 && models[0] != models[1] && models[1] != models[2], "each volume emits its own geometry");
    auto scaled = base; scaled.units.lengthScale = "2";
    const auto twice = withGasVolume(scaled, "bubble", 0.01, &why);
    u.check(twice && verifyGeneratedVolume(generate(*twice), "1", 0.01).isEmpty()
                && std::abs(twice->features[1].dims.value("radius").toDouble() - 2 * std::cbrt(0.03 / (4 * pi))) < 1e-15, "L0 = 2 keeps the volume in L0^3");
    for (double bad : {0.0, -0.1, double(NAN), double(INFINITY)}) u.check(!withGasVolume(base, "bubble", bad, &why) && why.contains("finite and positive"), "nonpositive or non-finite volume refused");
    const auto refused = [&](std::function<void(FluidDesign &)> edit, const QString &text) { auto d = base; edit(d); return !withGasVolume(d, "bubble", 0.1, &why) && why.contains(text); };
    u.check(refused([](FluidDesign &d) { d.units.system = "si"; }, "dimensionless"), "SI design refused");
    u.check(refused([](FluidDesign &d) { d.features[1].suppressed = true; }, "active gas") && !withGasVolume(base, "tank", 0.1, &why), "suppressed gas or wall refused");
    u.check(refused([](FluidDesign &d) { d.features[1].kind = FeatureKind::Box; }, "sphere"), "non-spherical gas refused");
    u.check(refused([](FluidDesign &d) { d.features[1].gasModel = "ideal_gas"; }, "fixed-volume"), "ideal gas refused");
    u.check(refused([](FluidDesign &d) { d.features[1].dims["seed_mesh"] = "cube"; }, "seed shape"), "separate seed shape refused");
    u.check(refused([](FluidDesign &d) { d.units.lengthScale = "0"; }, "Length scale"), "nonpositive length scale refused");
    auto off = base; off.gravity.enabled = false;
    u.check(withGasVolume(off, "bubble", 0.1, &why).has_value(), "volume search needs no gravity");
    // The pure search keeps its rules in the positive domain.
    namespace L = Fluid::Limit; L::Spec s; s.domain = L::Domain::gasVolume(); s.lo = 0.1; s.hi = 0.2; s.width = 0.01; s.specDigest = "x";
    u.check(L::validate(s).empty(), "positive volume bracket valid"); s.lo = 0;
    u.check(!L::validate(s).empty(), "zero lower volume refused"); s.lo = -0.1;
    u.check(!L::validate(s).empty(), "negative lower volume refused");
}

UNIT_SUITE(runtimeSearchParameter)
{
    auto base = bondBubble(); QString why;
    base.parameters = {{"p1", "Bubble_r", "0.3", true}, {"p2", "fixed_r", "0.3", false}, {"p3", "half", "bubble_r/2", false}};
    base.features[1].dims["radius"] = "2*half";   // reached through a dependent parameter
    const auto declare = [](const QString &name, const QString &unit = "L0", QJsonValue domain = QJsonArray{-0.5, 0.5}) { return QJsonObject{{"name", name}, {"unit", unit}, {"domain", domain}}; };
    const auto p = runtimeParameter(base, declare("bubble_R"), &why);
    u.check(p && p->name == "Bubble_r" && p->unit == "L0" && p->lo == -0.5 && p->hi == 0.5, "runtime parameter resolved with its unit and domain: " + why);
    if (!p) return;
    const auto state = [](const QString &value, bool readOnly = false, bool optimizing = false, const QString &type = "real") {
        return QJsonObject{{"parameters", QJsonArray{QJsonObject{{"name", "bubble_r"}, {"type", type}, {"value", value}, {"read_only", readOnly}, {"optimizing", optimizing}}}}};
    };
    QStringList models;
    for (double x : {0.1, 1.0 / 3, 0.4}) {
        const auto name = exactDecimal(x); const auto d = withRuntimeParameter(base, *p, x, &why);
        u.check(d && d->parameters[0].expression == name && d->parameters[1].expression == "0.3" && d->features[1].dims == base.features[1].dims && base.parameters[0].expression == "0.3", "value " + name + " changes only the copied parameter: " + why);
        if (!d) continue;
        const auto study = generate(*d); const auto generated = verifyGeneratedRuntime(study, *p, x);
        u.check(study.errors.isEmpty() && generated.isEmpty(), "value " + name + " generated exactly: " + study.errors.join("; ") + generated);
        const double volume = 4 * 3.14159265358979323846 * x * x * x / 3;
        u.check(!study.model.bodies.isEmpty() && std::abs(study.model.bodies[0].targetVolume.value_or("0").toDouble() - volume) < 1e-12, "value " + name + " regenerates dependent geometry");
        models << QString::fromUtf8(emitDatafile(study));
        const auto record = runtimeRecord(*d, study, *p, x);
        u.check(record["runtime_parameter"] == "Bubble_r" && record["value"] == name && record["unit"] == "L0" && record["domain"].toArray() == QJsonArray{"-0.5", "0.5"}, "value " + name + " mapping record");
        u.check(verifyAppliedRuntime(study, *p, x, state(name)).isEmpty(), "value " + name + " applied value accepted");
        u.check(verifyAppliedRuntime(study, *p, x, state(exactDecimal(std::nextafter(x, 1)))).contains("differs from requested") && verifyAppliedRuntime(study, *p, x, state("nan")).contains("differs"), "value " + name + " changed engine value refused");
        u.check(verifyAppliedRuntime(study, *p, x, state(name, true)).contains("read-only") && verifyAppliedRuntime(study, *p, x, state(name, false, true)).contains("optimizing")
                    && verifyAppliedRuntime(study, *p, x, state(name, false, false, "string")).contains("not numeric") && verifyAppliedRuntime(study, *p, x, {}).contains("does not list"), "value " + name + " unwritable or missing engine parameter refused");
        u.check(verifyGeneratedRuntime(study, *p, 0.2).contains("differs from requested"), "value " + name + " stale study refused");
    }
    u.check(models.size() == 3 && models[0] != models[1] && models[1] != models[2], "each value emits its own model");
    const auto refused = [&](const FluidDesign &d, const QJsonObject &declared, const QString &text) { const bool ok = !runtimeParameter(d, declared, &why) && why.contains(text); if (!ok) u.check(false, "unexpected reason: " + why); return ok; };
    u.check(refused(base, declare("fixed_r"), "not marked runtime") && refused(base, declare("bond_Gas"), "no parameter") && refused(base, declare(""), "name"), "ordinary, generated and unnamed parameters refused");
    u.check(refused(base, declare("Bubble_r", ""), "unit") && refused(base, declare("Bubble_r", "mm"), "unit"), "missing or unknown unit refused");
    u.check(refused(base, declare("Bubble_r", "L0", {}), "domain") && refused(base, declare("Bubble_r", "L0", QJsonArray{1, 0}), "ordered") && refused(base, declare("Bubble_r", "L0", QJsonArray{0, "1"}), "two numbers"), "missing or unordered domain refused");
    auto extra = declare("Bubble_r"); extra["scale"] = 2; u.check(refused(base, extra, "Unknown"), "unknown metadata refused");
    auto si = base; si.units.system = "si"; u.check(refused(si, declare("Bubble_r"), "dimensionless"), "SI design refused");
    auto angle = base; angle.angles = {{base.fluids[1].id, "tank", "Bubble_r"}};
    u.check(refused(angle, declare("Bubble_r"), "contact angle") && runtimeParameter(angle, declare("Bubble_r", "deg"), &why), "a contact angle must be declared in deg");
    u.check(!withRuntimeParameter(base, *p, 0.6, &why) && why.contains("outside") && !withRuntimeParameter(base, *p, NAN, &why) && why.contains("finite"), "value outside the declared domain refused");
    namespace L = Fluid::Limit; L::Spec s; s.domain = L::Domain::runtime(p->lo, p->hi); s.lo = -0.5; s.hi = 0.5; s.width = 0.01; s.specDigest = "x";
    u.check(L::validate(s).empty(), "declared bounds may cross zero"); s.hi = 0.51;
    u.check(!L::validate(s).empty(), "bracket beyond the declared domain refused");
}

UNIT_SUITE(familyOrientation)
{
    const auto base = bondBubble();
    QString why;
    const auto zero = withOrientation(base, 1, 0, &why);
    u.check(zero && zero->gravity.direction.x == "0" && zero->gravity.direction.y == "0" && zero->gravity.direction.z == "-1" && zero->gravity.bond == base.gravity.bond,
            "A5: 0 deg keeps the authored direction and Bo");
    const auto quarter = withOrientation(base, 1, 90, &why);   // about y: z -> x
    u.check(quarter && quarter->gravity.direction.x == "-1" && quarter->gravity.direction.y == "0" && quarter->gravity.direction.z == "0",
            "A5: 90 deg about y is exact (0,0,-1) -> (-1,0,0)");
    const auto aboutX = withOrientation(base, 0, 90, &why);   // about x: y -> z
    u.check(aboutX && aboutX->gravity.direction.x == "0" && aboutX->gravity.direction.y == "1" && aboutX->gravity.direction.z == "0",
            "A5: 90 deg about x is exact (0,0,-1) -> (0,1,0)");
    const auto tilt = withOrientation(base, 1, 45, &why);
    const auto tiltStudy = tilt ? generate(*tilt) : GeneratedStudy{};
    u.check(tilt && std::abs(tilt->gravity.direction.x.toDouble() + std::sqrt(0.5)) < 1e-15 && std::abs(tilt->gravity.direction.z.toDouble() + std::sqrt(0.5)) < 1e-15
                && tiltStudy.errors.isEmpty(),
            "A5: 45 deg tilt is a unit direction and the copy generates");
    u.check(!withOrientation(base, 1, NAN, &why) && why.contains("finite"), "A5: non-finite orientation refused");
    u.check(!withOrientation(base, 3, 15, &why) && why.contains("axis"), "A5: bad rotation axis refused");
    auto expr = base; expr.gravity.direction.x = "cos(1)";
    u.check(!withOrientation(expr, 1, 15, &why) && why.contains("not a number"), "A5: expression direction refused");
    auto off = base; off.gravity.enabled = false;
    u.check(!withOrientation(off, 1, 15, &why) && why.contains("disabled"), "A5: disabled gravity refused");
}
