// Plan 2026-12-05 step 4 (audit handoff R9): material-junction diagnostics.
#include "unit.h"
#include "fluid/designchecks.h"
#include "fluid/generator.h"
#include "fluid/junctionchecks.h"
#include "fluid/templates.h"
#include "authoring/testauthorids.h"
#include <cmath>
using namespace Fluid;
namespace {
// Two liquids A and B, both touching the ambient, with an A/B interface.
FluidDesign pair(const QString &a, const QString &b, const QString &ab)
{
    auto d = FluidDesign::empty();
    d.gravity.enabled = false;
    FluidSpec second;
    second.id = Authoring::newAuthorId();
    second.name = "Oil";
    second.density = "850";
    second.tension = b;
    d.fluids << second;
    d.fluids[1].tension = a;
    d.tensions = {{d.fluids[1].id, second.id, ab}};
    Feature x;
    x.id = Authoring::newAuthorId(); x.name = "Lower"; x.kind = FeatureKind::Cylinder; x.role = Role::Liquid; x.fluid = d.fluids[1].id;
    x.dims = {{"radius", "1"}, {"height", "1"}};
    Feature y = x;
    y.id = Authoring::newAuthorId(); y.name = "Upper"; y.fluid = second.id; y.origin.z = "1";
    d.features = {x, y};
    return d;
}
// Keeps every result alive for the suite, so the returned pointer stays valid.
const MaterialJunction *only(Unit &u, const QVector<MaterialJunction> &all, const QString &what)
{
    static QList<QVector<MaterialJunction>> kept;
    u.check(all.size() == 1, what + ": one junction, got " + QString::number(all.size()));
    kept.append(all);
    return kept.last().isEmpty() ? nullptr : &kept.last()[0];
}
double angleOf(const MaterialJunction &j, const QString &name)
{
    for (int i = 0; i < 3; ++i) if (j.name[i] == name) return j.neumann[i];
    return NAN;
}
double spreadingOf(const MaterialJunction &j, const QString &name)
{
    for (int i = 0; i < 3; ++i) if (j.name[i] == name) return j.spreading[i];
    return NAN;
}
QSet<QString> codes(const FluidDesign &d)
{
    QSet<QString> out;
    for (const auto &c : designChecks(d)) out.insert(c.code);
    return out;
}
}
UNIT_SUITE(fluidMaterialJunctions)
{
    Authoring::ScopedTestAuthorIds ids;
    u.check(declaredPrecision("72.75", 72.75) == 0.005 && declaredPrecision("30", 30) == 0.5 && declaredPrecision("1.5e-2", 0.015) == 0.0005,
            "declared precision is half a unit in the last written digit");
    u.check(std::fabs(declaredPrecision("2*s", 4) - 4e-12) < 1e-24, "an expression carries a relative 1e-12");
    {
        const auto j = only(u, materialJunctions(pair("50", "50", "50")), "equal tensions");
        u.check(j && j->kind == MaterialJunction::Triangle, "equal tensions are a strict triangle");
        for (int i = 0; j && i < 3; ++i) u.check(std::fabs(j->neumann[i] - 120) < 1e-12, "equal tensions give 120 degrees through " + j->name[i]);
    }
    // Template 10's tensions: water/air 72.75, oil/air 30, water/oil 50 mN/m.
    const auto ten = pair("72.75", "30", "50");
    {
        const auto j = only(u, materialJunctions(ten), "template 10 tensions");
        u.check(j && j->kind == MaterialJunction::Triangle, "template 10 tensions are a strict triangle");
        if (j) {
            u.check(j->label() == "Water / Oil / Air", "phases are labelled by fluid: " + j->label());
            u.check(std::fabs(angleOf(*j, "Water") - 161.34) < 0.005 && std::fabs(angleOf(*j, "Oil") - 50.89) < 0.005 && std::fabs(angleOf(*j, "Air") - 147.77) < 0.005,
                    QString("Neumann angles %1/%2/%3").arg(angleOf(*j, "Water"), 0, 'f', 4).arg(angleOf(*j, "Oil"), 0, 'f', 4).arg(angleOf(*j, "Air"), 0, 'f', 4));
            u.check(std::fabs(angleOf(*j, "Water") + angleOf(*j, "Oil") + angleOf(*j, "Air") - 360) < 1e-10, "angles close the circle");
            u.check(std::fabs(spreadingOf(*j, "Oil") + 7.25) < 1e-12, "S_oil = -7.25 mN/m");
        }
        bool info = false;
        for (const auto &c : designChecks(ten))
            if (c.code == "material_junction") info = c.severity == DesignCheck::Info && c.message.contains("161.34° (Water)") && c.message.contains("S_Oil = -7.25.");
        QStringList seen;
        for (const auto &c : designChecks(ten)) seen << c.code + ": " + c.message;
        u.check(info, "designChecks reports the Neumann angles as information: " + seen.join(" | "));
    }
    // Permuting fluid order and the tension's a/b keeps the labels on the angles.
    {
        auto p = ten;
        std::swap(p.fluids[1], p.fluids[2]);
        std::swap(p.tensions[0].a, p.tensions[0].b);
        std::swap(p.features[0], p.features[1]);
        const auto j = only(u, materialJunctions(p), "permuted");
        u.check(j && std::fabs(angleOf(*j, "Water") - 161.34) < 0.005 && std::fabs(angleOf(*j, "Oil") - 50.89) < 0.005 && std::fabs(angleOf(*j, "Air") - 147.77) < 0.005,
                "permuting IDs preserves the phase labels");
    }
    // 1:1:2 around the degeneracy (the A/B interface against two unit ones).
    {
        const auto inside = only(u, materialJunctions(pair("1.000", "1.000", "1.990")), "just inside");
        u.check(inside && inside->kind == MaterialJunction::Triangle && std::fabs(angleOf(*inside, "Air") - 2 * std::acos(0.995) * 180 / M_PI) < 1e-9,
                "a triangle just inside the threshold is strict, with a small air angle");
        const auto at = only(u, materialJunctions(pair("1.000", "1.000", "2.000")), "at");
        u.check(at && at->kind == MaterialJunction::Marginal && spreadingOf(*at, "Air") == 0, "1:1:2 is marginal");
        const auto within = only(u, materialJunctions(pair("1.000", "1.000", "1.999")), "within precision");
        u.check(within && within->kind == MaterialJunction::Marginal, "S = -0.001 is marginal within the declared ±0.0015");
        const auto beyond = only(u, materialJunctions(pair("1.000", "1.000", "2.010")), "beyond");
        u.check(beyond && beyond->kind == MaterialJunction::Spreading && std::fabs(spreadingOf(*beyond, "Air") - 0.01) < 1e-12, "beyond the threshold the ambient spreads");
        u.check(codes(pair("1.000", "1.000", "2.010")).contains("material_spreading") && codes(pair("1.000", "1.000", "2.000")).contains("material_marginal"),
                "designChecks warns on spreading and marginal junctions");
        const auto oil = only(u, materialJunctions(pair("1.000", "3.000", "1.000")), "oil spreads");
        u.check(oil && oil->kind == MaterialJunction::Spreading && spreadingOf(*oil, "Water") > 0, "a liquid phase can be the spreading one");
    }
    // Missing, nonfinite and nonpositive tensions are unresolved, never a triangle.
    for (const auto &bad : {QString("-1"), QString("0"), QString(""), QString("undefined_name")}) {
        const auto j = only(u, materialJunctions(pair("72.75", "30", bad)), "bad " + bad);
        u.check(j && j->kind == MaterialJunction::Unresolved && !j->why.isEmpty(), "tension '" + bad + "' is unresolved: " + (j ? j->why : QString()));
    }
    u.check(codes(pair("72.75", "30", "-1")).contains("material_unresolved"), "designChecks warns on an unresolved junction");
    {
        auto single = FluidDesign::empty();
        Feature x;
        x.id = Authoring::newAuthorId(); x.kind = FeatureKind::Sphere; x.fluid = single.fluids[1].id; x.dims = {{"radius", "1"}};
        single.features = {x};
        u.check(materialJunctions(single).isEmpty(), "one liquid has no material junction");
    }
    // A runtime tension swept across the threshold.
    {
        auto d = pair("1.000", "1.000", "s_ab");
        d.parameters = {{Authoring::newAuthorId(), "s_ab", "1.5", true}};
        d.sweep.body = d.features[0].id;
        d.sweep.variable = "s_ab"; d.sweep.from = "1.5"; d.sweep.to = "2.5"; d.sweep.step = "0.5";
        const auto base = only(u, materialJunctions(d), "sweep base");
        u.check(base && base->kind == MaterialJunction::Triangle, "the design value is a triangle");
        const auto points = sweepJunctions(d);
        QStringList kinds;
        for (const auto &j : points) kinds << j.sweepValue + ":" + QString::number(int(j.kind));
        u.check(kinds == QStringList{"2:2", "2.5:1"}, "sweep points that alter the tension are re-evaluated: " + kinds.join(", "));
        const auto all = designChecks(d);
        bool marginal = false, spreading = false;
        for (const auto &c : all) {
            marginal |= c.code == "material_marginal" && c.message.contains("at s_ab = 2");
            spreading |= c.code == "material_spreading" && c.message.contains("at s_ab = 2.5");
        }
        u.check(marginal && spreading, "designChecks names the sweep values");
        d.sweep.variable = "fill";
        u.check(sweepJunctions(d).isEmpty(), "a fill sweep alters no tension");
    }
}
UNIT_SUITE(fluidSeedJunctionSectors)
{
    QString why;
    const auto layers = loadTemplate(":/fluid/templates/10-two-layer.fe", &why);
    u.check(layers.has_value(), "two-layer template loads " + why);
    if (!layers) return;
    bool info = false;
    for (const auto &c : designChecks(*layers))
        info |= c.code == "material_junction" && c.severity == DesignCheck::Info && c.message.contains("S_Light oil = -7.25 mN/m");
    u.check(info, "template 10 reports S_oil in its own tension unit");
    // Template 10 itself is seeded on its solved lens (fluidLensSeed). The
    // stacked-cylinder seed the audit measured is what generation keeps when
    // the lens does not apply; oblique gravity leaves its geometry unchanged.
    auto stacked = *layers;
    stacked.gravity.direction = {"1", "0", "-1"};
    const auto study = generate(stacked);
    u.check(study.errors.isEmpty() && !study.lensSeed.applied, "template 10 with oblique gravity generates the stacked seed: " + study.lensSeed.why);
    const auto seed = seedJunctionSectors(stacked, study);
    u.check(seed.available && seed.junctions.size() == 1 && seed.unresolvedEdges == 0, "one measured junction, no unresolved edges");
    if (seed.junctions.size() == 1) {
        const auto &j = seed.junctions[0];
        auto mean = [&](const QString &n) { for (int i = 0; i < 3; ++i) if (j.name[i] == n) return j.mean[i]; return double(NAN); };
        u.check(j.edges == 38, "38 triple edges, got " + QString::number(j.edges));
        // The audit's independent measurement (handoff section 15).
        u.check(std::fabs(mean("Water layer") - 92.93) < 0.005 && std::fabs(mean("Oil layer") - 92.93) < 0.005 && std::fabs(mean("Air") - 174.13) < 0.005,
                QString("seed sectors %1/%2/%3").arg(mean("Water layer"), 0, 'f', 4).arg(mean("Oil layer"), 0, 'f', 4).arg(mean("Air"), 0, 'f', 4));
        u.check(std::fabs(j.mean[0] + j.mean[1] + j.mean[2] - 360) < 1e-9, "length-weighted sectors close the circle");
        u.check(std::fabs(j.imbalance - 0.405) < 0.0005, "normalized imbalance " + QString::number(j.imbalance, 'f', 5));
    }
    bool warned = false;
    for (const auto &w : study.warnings) warned |= w.startsWith("Seed junction Water layer / Oil layer / Air") || w.startsWith("Seed junction");
    u.check(warned, "generation warns that the seed is far from the Neumann angles");
    // The double bubble seed: two same-fluid-equivalent gas bodies and the ambient.
    const auto bubbles = loadTemplate(":/fluid/templates/12-double-bubble.fe", &why);
    if (bubbles) {
        const auto s12 = generate(*bubbles);
        const auto j12 = seedJunctionSectors(*bubbles, s12);
        u.check(j12.available && j12.junctions.size() == 1, "double bubble has one measured junction");
        if (j12.junctions.size() == 1) {
            const auto &j = j12.junctions[0];
            u.check(std::fabs(j.mean[0] + j.mean[1] + j.mean[2] - 360) < 1e-9, QString("double bubble sectors %1/%2/%3, imbalance %4")
                    .arg(j.mean[0], 0, 'f', 3).arg(j.mean[1], 0, 'f', 3).arg(j.mean[2], 0, 'f', 3).arg(j.imbalance, 0, 'f', 4));
        }
    }
    // A single body has no junction to measure.
    const auto drop = loadTemplate(":/fluid/templates/01-sessile-drop.fe", &why);
    if (drop) {
        const auto s01 = generate(*drop);
        const auto none = seedJunctionSectors(*drop, s01);
        u.check(none.available && none.junctions.isEmpty(), "a sessile drop has no material junction");
    }
}
