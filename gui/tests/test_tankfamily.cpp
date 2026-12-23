#include "unit.h"
#include "fluid/evaluator.h"
#include "fluid/freebody.h"
#include "fluid/generator.h"
#include "fluid/obstacleprojection.h"
#include "fluid/obstacleunion.h"
#include "fluid/tankfamily.h"
#include <QDir>
#include <QFile>
#include <cmath>
using namespace Fluid;
namespace {
FluidDesign tankFamilyDesign(bool mm = false)
{
    auto d = FluidDesign::empty();
    if (mm) {
        d.units = Units();
        d.gravity = Gravity();
        d.gravity.enabled = false;
    }
    d.study.refinements = 0;
    return d;
}
QMap<QString, QString> with(QMap<QString, QString> v, const QMap<QString, QString> &changes)
{
    for (auto it = changes.cbegin(); it != changes.cend(); ++it)
        v[it.key()] = it.value();
    return v;
}
void saveCase(Unit &u, const QString &name, const GeneratedStudy &study)
{
    const auto directory = qEnvironmentVariable("EVOLVER_TANK_FAMILY_EVIDENCE_DIR");
    if (directory.isEmpty())
        return;
    QDir().mkpath(directory);
    QFile file(QDir(directory).filePath(name + ".fe"));
    const auto bytes = emitDatafile(study);
    u.check(!bytes.isEmpty() && file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size(), "export " + name);
}
}
UNIT_SUITE(tankFamilyRing)
{
    const auto ring = ringPlate(0.6, 1);
    u.near(plateDistance(ring, {0.8, 0, 0.3}), 0.3, 1e-15, "above the ring");
    u.near(plateDistance(ring, {0, 0, 0.8}), 1, 1e-15, "on the axis the opening rim is nearest");
    u.near(plateDistance(ring, {0, 1.3, 0.4}), 0.5, 1e-15, "outside the outer rim");
    u.near(plateDistance(ring, {0.3, 0.3, 0}), 0.6 - 0.3 * std::sqrt(2), 1e-15, "exact between the polygon's corners");
    u.near(crossingDepth(ring, {0.7, 0, -1}, {0.7, 0, 1}), 0.1, 1e-14, "crossing in the ring");
    u.near(crossingDepth(ring, {0, 0, -1}, {0, 0, 1}), -0.6, 1e-14, "a crossing through the opening is outside");
    double area = 0;
    for (const auto &piece : ring.pieces)
        for (int i = 0; i < piece.size(); ++i)
            area += (piece[i].x() * piece[(i + 1) % 4].y() - piece[i].y() * piece[(i + 1) % 4].x()) / 2;
    u.near(area, M_PI * (1 - 0.36), 0.01, "counter-clockwise polygon area");
    const auto moved = rotatedCopy(ring, {}, {1, 0, 0}, M_PI / 2);
    u.near(plateDistance(moved, {0, 0.8, 0}), 1, 1e-12, "a rotated ring keeps its exact rims");
    const auto groups = obstacleCrossingGroups({ring});
    u.check(groups.size() == 1 && groups[0].ringOuter == 1 && plateFormula(groups[0]).size() < 400, "one ring stays an exact, short formula");
    auto edge = ring;
    edge.halfThickness = 0.05;
    const auto rim = obstacleRimPoint(edge, {0.59, 0.01, 0.01});
    u.check(rim && std::fabs(plateDistance(edge, *rim) - 0.05) < 1e-14 && std::hypot(rim->x, rim->y) < 0.59, "a point in the opening rim moves inward onto it");
    const auto text = plateFormula(ring);
    u.check(!text.contains("nan") && text.contains("sqrt"), "formula " + text);
}
UNIT_SUITE(tankFamilyModel)
{
    const QStringList ids{"tank", "ring", "gas"};
    const auto base = tankFamilyDesign();
    const auto defaults = tankFamilyValues(base, {});
    const auto made = tankFamily(base, defaults, {}, ids);
    u.check(made.design.has_value(), "the default baffled tank is valid: " + made.why);
    if (!made.design)
        return;
    const auto &d = *made.design;
    u.check(d.features.size() == 3 && d.features[0].kind == FeatureKind::DomedTank && d.features[1].kind == FeatureKind::Ring
            && d.features[1].role == Role::Obstacle && d.features[2].role == Role::Gas, "wall, ring and gas from the existing primitives");
    u.check(d.ambient() && d.ambient()->name == "Water" && d.fluid(d.feature("gas")->fluid)->name == "Air" && made.note.contains("Water"), "an unused design's liquid becomes the ambient fluid: " + made.note);
    u.near(made.report.wallClear, 0.65, 1e-12, "wall clearance");
    u.near(made.report.baffleClear, std::hypot(0.25, 0.6) - 0.025 - 0.35, 1e-12, "baffle clearance");

    // Capacity without a baffle: pi R^2 L + 2 pi R^2 (a1+a2)/3 for end heights a1, a2.
    struct Case { const char *name, *R, *L, *high, *low; };
    for (const Case &c : {Case{"equal ends", "2", "3", "0.6", "0.6"}, Case{"unequal ends", "1.5", "2", "0.4", "1.25"},
                          Case{"flat above", "1", "1.2", "0", "0.5"}, Case{"flat cylinder", "1.3", "0.7", "0", "0"}, Case{"zero-length sphere", "1.1", "0", "1", "1"}}) {
        const double R = QString(c.R).toDouble(), L = QString(c.L).toDouble(), a1 = R * QString(c.high).toDouble(), a2 = R * QString(c.low).toDouble();
        auto v = with(defaults, {{"baffle", "false"}, {"radius", c.R}, {"length", c.L}, {"seed_radius", "0.3"}});
        for (const auto &side : {QPair<QString, QString>{"high", c.high}, {"low", c.low}}) {
            v[side.first + "_end"] = side.second == "0" ? "Flat" : "Spheroidal";
            if (side.second != "0")
                v[side.first + "_aspect"] = side.second;
        }
        const auto r = tankFamily(base, v, {}, ids);
        const double expected = M_PI * R * R * L + 2 * M_PI * R * R * (a1 + a2) / 3;
        u.check(r.design.has_value(), QString(c.name) + " " + r.why);
        u.near(r.report.capacity, expected, 1e-13 * expected, QString(c.name) + " capacity formula");
        if (!r.design)
            continue;
        u.check(r.design->features.size() == 2, QString(c.name) + " has no baffle");
        // Independent of the closed form: integrate the outline the generator contains bodies with.
        const auto fields = freeBodyConstraints(*r.design, evaluate(*r.design, nullptr), 1, [&](const QString &t) { return Evaluator(*r.design).value(t, nullptr).value_or(NAN); });
        u.check(fields.errors.isEmpty() && fields.containers.size() == 1, QString(c.name) + " containment");
        if (fields.containers.size() == 1) {
            const auto &tank = fields.containers[0];
            double sum = 0;
            for (const auto &piece : tank.pieces) {
                const int n = 2000;
                for (int k = 0; k < n; ++k) {
                    const double s = piece.sFrom + (piece.sTo - piece.sFrom) * (k + 0.5) / n - piece.polynomialOrigin;
                    double r2 = 0;
                    for (int j = piece.r2.size() - 1; j >= 0; --j)
                        r2 = r2 * s + piece.r2[j];
                    sum += M_PI * r2 * (piece.sTo - piece.sFrom) / n;
                }
            }
            u.near(sum, expected, 1e-6 * expected, QString(c.name) + " volume of the generated containment");
        }
        const auto study = generate(*r.design);
        u.check(study.errors.isEmpty(), QString(c.name) + " generates: " + study.errors.join("; "));
        saveCase(u, QString(c.name).replace(' ', '-'), study);
    }

    // Refusals name the row and leave nothing to apply.
    auto refused = [&](const QMap<QString, QString> &changes, const QString &field, const QString &words, const QString &name) {
        const auto before = base.serialize();
        const auto r = tankFamily(base, with(defaults, changes), {}, ids);
        u.check(!r.design && r.field == field && r.why.contains(words) && base.serialize() == before, name + ": " + r.field + ", " + r.why);
    };
    refused({{"radius", "0"}}, "radius", "positive", "zero radius");
    refused({{"radius", "-1"}}, "radius", "positive", "negative radius");
    refused({{"radius", "1/0"}}, "radius", "", "infinite radius");
    refused({{"radius", "nothing"}}, "radius", "Radius", "unknown name");
    refused({{"length", "-0.1"}}, "length", "negative", "negative length");
    refused({{"high_aspect", "0"}}, "high_aspect", "flat end", "zero spheroidal aspect");
    refused({{"low_aspect", "-0.5"}}, "low_aspect", "positive", "negative aspect");
    refused({{"length", "0"}, {"high_end", "Flat"}, {"low_end", "Flat"}}, "length", "no height", "two flat ends without a cylinder");
    refused({{"opening_radius", "0.02"}}, "opening_radius", "blocks", "blocked opening");
    refused({{"opening_radius", "0"}}, "opening_radius", "positive", "no opening");
    refused({{"opening_radius", "1"}}, "opening_radius", "smaller than the tank radius", "opening as wide as the tank");
    refused({{"half_thickness", "0"}}, "half_thickness", "positive", "zero thickness");
    refused({{"baffle_offset", "1.3"}}, "baffle_offset", "outside the tank", "baffle above the tank");
    refused({{"baffle_offset", "1.0"}, {"opening_radius", "0.8"}}, "opening_radius", "smaller than the tank radius", "opening wider than the dome there");
    refused({{"seed_radius", "1"}}, "seed_radius", "wall", "seed touches the wall");
    refused({{"seed_radius", "0.63"}}, "seed_radius", "baffle", "seed meets the baffle");
    refused({{"start", "Bubble in the opening"}, {"seed_radius", "0.58"}}, "seed_radius", "does not fit the opening", "seed in a narrow opening");
    refused({{"seed_offset", "2"}}, "seed_offset", "outside the tank", "seed outside");
    refused({{"start", "Bubble in the opening"}, {"baffle", "false"}}, "start", "needs the ring baffle", "opening start without a baffle");
    refused({{"start", "Upper bubble"}, {"high_end", "Flat"}, {"seed_radius", "0.45"}}, "seed_radius", "wall", "seed meets a flat end");

    // Each gas start, the generated start volume and orientation.
    for (const QString start : {"Interior bubble", "Upper bubble", "Lower bubble", "Bubble in the opening"}) {
        const auto r = tankFamily(base, with(defaults, {{"start", start}}), {}, ids);
        u.check(r.design.has_value(), start + " " + r.why);
        if (!r.design)
            continue;
        const auto study = generate(*r.design);
        u.check(study.errors.isEmpty(), start + " generates: " + study.errors.join("; "));
        u.check(study.obstacles.size() == 1 && study.obstacles[0].ringOuter > 0, start + " keeps the exact ring");
        QStringList errors;
        double volume = 0;
        for (const auto &s : evaluate(*r.design, &errors))
            if (s.feature == "gas")
                volume = s.volume;
        u.near(volume, 4 * M_PI * std::pow(0.35, 3) / 3, 1e-12, start + " start volume is positive");
        saveCase(u, start.toLower().replace(' ', '-'), study);
    }
    const auto none = tankFamily(base, with(defaults, {{"start", "None"}}), {}, ids);
    u.check(none.design && none.design->features.size() == 2 && none.note.isEmpty() && none.design->ambient()->name == "Air", "no gas start leaves the fluids alone");

    // The form reads back what it wrote; an edit keeps ids, names and other values.
    u.check(tankFamilyOf(d, "ring") == "tank" && tankFamilyOf(d, "gas") == "tank" && tankFamilyOf(d, "tank") == "tank" && tankFamilyOf(d, "x").isEmpty(), "members find their tank");
    u.check(tankFamilyValues(d, "tank") == defaults, "values read back");
    const auto same = tankFamily(d, tankFamilyValues(d, "tank"), "tank", {});
    u.check(same.design && same.design->sameDocument(d), "unchanged values give the same document");
    const auto saved = FluidDesign::fromJson(d.toJson(), nullptr);
    u.check(saved && tankFamily(*saved, tankFamilyValues(*saved, "tank"), "tank", {}).design.has_value(), "a saved design still configures");
    const auto edited = tankFamily(d, with(defaults, {{"radius", "2"}, {"baffle", "false"}, {"high_end", "Flat"}}), "tank", {});
    u.check(edited.design && edited.design->features.size() == 2 && edited.design->features[0].id == "tank" && edited.design->features[1].id == "gas"
            && edited.design->features[0].dims["high_aspect"] == "0", "an edit removes the baffle and flattens an end: " + edited.why);

    // A baffle inside an end reaches the spheroid there; a turned, moved tank carries its members.
    const auto dome = tankFamily(base, with(defaults, {{"baffle_offset", "0.9"}, {"opening_radius", "0.4"}, {"seed_offset", "-0.2"}}), {}, ids);
    u.check(dome.design.has_value(), "baffle in the upper end: " + dome.why);
    if (dome.design)
        u.near(Evaluator(*dome.design).value(dome.design->feature("ring")->dims["radius"], nullptr).value_or(0), std::sqrt(0.75), 1e-12, "ring reaches the spheroid");
    auto turned = d;
    turned.features[0].rotationAxis = {"0", "1", "0"};
    turned.features[0].rotationDegrees = "90";
    turned.features[0].origin = {"3", "0", "1"};
    const auto along = tankFamily(turned, with(defaults, {{"seed_offset", "0.1"}}), "tank", {});
    u.check(along.design.has_value(), "turned tank " + along.why);
    if (along.design) {
        const Evaluator e(*along.design);
        const auto &ring = along.design->feature("ring")->origin, &gas = along.design->feature("gas")->origin;
        u.near(e.value(ring.x, nullptr).value_or(0), 2.75, 1e-12, "baffle follows the axis");
        u.near(e.value(ring.z, nullptr).value_or(0), 1, 1e-12, "baffle stays on the axis");
        u.near(e.value(gas.x, nullptr).value_or(0), 3.1, 1e-12, "bubble follows the axis");
        const auto study = generate(*along.design);
        u.check(study.errors.isEmpty(), "turned tank generates: " + study.errors.join("; "));
        saveCase(u, "turned", study);
    }
    // Templates.
    for (const auto &name : tankTemplates()) {
        auto v = defaults;
        setTankTemplate(v, name);
        const auto r = tankFamily(base, v, {}, ids);
        u.check(tankTemplateOf(base, v) == name && r.design.has_value(), name + " template " + r.why);
    }
    const auto mm = tankFamilyDesign(true);
    const auto metric = tankFamilyValues(mm, {});
    u.check(metric["radius"] == "20" && metric["length"] == "24" && metric["opening_radius"] == "12" && metric["baffle_offset"] == "-5" && metric["seed_radius"] == "7", "millimetre defaults are Screen 09's");
    const auto applied = tankFamily(mm, metric, {}, ids);
    u.check(applied.design.has_value(), "millimetre tank " + applied.why);
    if (applied.design) {
        u.near(applied.report.baffleClear, 5.5, 1e-9, "clearance in millimetres");
        const auto study = generate(*applied.design);
        u.check(study.errors.isEmpty(), "millimetre tank generates: " + study.errors.join("; "));
        saveCase(u, "millimetre", study);
    }
    auto busy = base;
    Feature drop;
    drop.id = "drop"; drop.name = "Drop"; drop.kind = FeatureKind::Sphere; drop.fluid = busy.fluids[1].id; drop.dims = {{"radius", "0.1"}};
    busy.features = {drop};
    const auto clash = tankFamily(busy, defaults, {}, ids);
    u.check(!clash.design && clash.field == "start" && clash.why.contains("lighter"), "a design in use keeps its fluids: " + clash.why);
}
