#include "tankfamily.h"
#include "evaluator.h"
#include "freebody.h"
#include "tankvolume.h"
#include "units.h"
#include <algorithm>
#include <cmath>
namespace Fluid {
namespace {
const QStringList ends{"Flat", "Spheroidal"};
const QStringList starts{"Interior bubble", "Upper bubble", "Lower bubble", "Bubble in the opening", "None"};
const QStringList startKeys{"interior", "upper", "lower", "opening", "none"};
const Feature *linked(const FluidDesign &d, const QString &key, const Id &tank)
{
    if (!tank.isEmpty())
        for (const auto &f : d.features)
            if (f.dims.value(key) == tank)
                return &f;
    return nullptr;
}
QString number(double x) { return QString::number(x, 'g', 15); }
QString paren(const QString &x) { return "(" + x + ")"; }
QString endOffset(const QString &length, const QString &aspect, const QString &radius)
{
    return paren(length) + "/2+" + paren(aspect) + "*" + paren(radius);
}
// The typed offset while it still places the feature; else where it stands on the axis now.
QString offsetOf(const FluidDesign &d, const Feature &tank, const Feature &f)
{
    const QString saved = f.dims.value("axial_offset", "0");
    const auto expected = axialPoint(tank, saved);
    if (expected.x == f.origin.x && expected.y == f.origin.y && expected.z == f.origin.z)
        return saved;
    const Evaluator e(d);
    auto point = [&](const Vec3Expr &v) {
        return Vec3{e.value(v.x, nullptr).value_or(NAN), e.value(v.y, nullptr).value_or(NAN), e.value(v.z, nullptr).value_or(NAN)};
    };
    const double offset = dot(point(f.origin) - point(tank.origin), point(axialPoint(tank, "1")) - point(tank.origin));
    return std::isfinite(offset) ? QString::number(offset, 'g', 10) : saved;
}
QString uniqueName(const FluidDesign &d, const QString &base)
{
    QString name = base;
    for (int k = 2; std::any_of(d.features.cbegin(), d.features.cend(), [&](const Feature &f) { return f.name == name; }); ++k)
        name = base + " " + QString::number(k);
    return name;
}
// Distance from a point on the axis to one end cap and the rim it joins, both measured from the straight part.
double endDistance(double toJoin, double R, double h)
{
    if (h == 0)
        return toJoin;
    auto squared = [&](double t) { return (toJoin + h * t) * (toJoin + h * t) + R * R * (1 - t * t); };
    double best = std::min(squared(0), squared(1));
    if (h > R) {
        const double t = toJoin * h / (R * R - h * h);
        if (t > 0 && t < 1)
            best = std::min(best, squared(t));
    }
    return std::sqrt(best);
}
}
// The gas start needs a gas inside a denser ambient liquid. A design that uses
// no fluid yet has its fluids exchanged; any other design is refused.
bool gasStartFluid(FluidDesign &d, Id *fluid, QString *why, QString *note)
{
    const Evaluator e(d);
    auto density = [&](const FluidSpec &f) { return e.value(f.density, nullptr).value_or(NAN); };
    const FluidSpec *ambient = d.ambient();
    if (!ambient) {
        *why = "Choose an ambient fluid first";
        return false;
    }
    const FluidSpec *gas = nullptr, *liquid = nullptr;
    for (const auto &f : d.fluids)
        if (!f.ambient) {
            if (density(f) < density(*ambient) && (!gas || density(f) < density(*gas)))
                gas = &f;
            if (density(f) > density(*ambient) && (!liquid || density(f) > density(*liquid)))
                liquid = &f;
        }
    if (gas) {
        *fluid = gas->id;
        return true;
    }
    const bool used = std::any_of(d.features.cbegin(), d.features.cend(), [](const Feature &f) { return !f.fluid.isEmpty(); });
    if (!liquid || used) {
        *why = "A gas start needs a fluid lighter than the ambient fluid (" + ambient->name + "); change the fluids first";
        return false;
    }
    const Id oldAmbient = ambient->id, newAmbient = liquid->id;
    *note = liquid->name + " becomes the ambient fluid and " + ambient->name + " the gas.";
    QString tension = liquid->tension;
    for (auto &f : d.fluids) {
        if (f.id == oldAmbient) {
            f.ambient = false;
            f.tension = tension;
        } else if (f.id == newAmbient) {
            f.ambient = true;
            f.tension = "0";
        }
    }
    *fluid = oldAmbient;
    return true;
}
Id tankFamilyOf(const FluidDesign &d, const Id &id)
{
    const auto *f = d.feature(id);
    if (!f)
        return {};
    for (const QString key : {"baffle_of", "start_of"})
        if (const auto *tank = d.feature(f->dims.value(key)))
            f = tank;
    return f->kind == FeatureKind::DomedTank && f->role == Role::Wall ? f->id : Id();
}
QMap<QString, QString> tankFamilyValues(const FluidDesign &d, const Id &id)
{
    // Lengths that suit the unit: 20 mm, or a unit radius.
    const bool mm = effectiveUnits(d.units).length == "mm";
    const double s = mm ? 20 : 1;
    QMap<QString, QString> v{{"radius", number(s)}, {"length", number(1.2 * s)}, {"high_end", ends[1]}, {"high_aspect", "0.6"},
        {"low_end", ends[1]}, {"low_aspect", "0.6"}, {"baffle", "true"}, {"opening_radius", number(0.6 * s)},
        {"baffle_offset", number(-0.25 * s)}, {"half_thickness", number(0.025 * s)}, {"start", starts[0]},
        {"seed_radius", number(0.35 * s)}, {"seed_offset", "0"}};
    const auto *tank = d.feature(id);
    if (!tank)
        return v;
    for (const QString key : {"radius", "length"})
        v[key] = tank->dims.value(key);
    const Evaluator e(d);
    for (const QString side : {"high", "low"}) {
        const QString aspect = tank->dims.value(side + "_aspect");
        const bool flat = e.value(aspect, nullptr) == 0.0;
        v[side + "_end"] = ends[flat ? 0 : 1];
        if (!flat)
            v[side + "_aspect"] = aspect;
    }
    const auto *ring = linked(d, "baffle_of", id);
    v["baffle"] = ring ? "true" : "false";
    if (ring) {
        v["opening_radius"] = ring->dims.value("opening_radius");
        v["baffle_offset"] = offsetOf(d, *tank, *ring);
        v["half_thickness"] = ring->dims.value("half_thickness", d.units.system == "dimensionless" ? "0.02*L"
            : d.units.length == "mm" ? "0.5" : d.units.length == "cm" ? "0.05" : "0.0005");
    }
    const auto *gas = linked(d, "start_of", id);
    v["start"] = starts[gas ? qMax(0, startKeys.indexOf(gas->dims.value("start"))) : 4];
    if (gas) {
        v["seed_radius"] = gas->dims.value("radius");
        v["seed_offset"] = offsetOf(d, *tank, *gas);
        // A bubble moved by hand is an interior bubble at its own offset.
        if (v["seed_offset"] != gas->dims.value("axial_offset", "0"))
            v["start"] = starts[0];
    }
    return v;
}
QStringList tankTemplates() { return {"Baffled tank", "Domed tank", "Sphere", "Flat cylinder"}; }
QString tankTemplateOf(const FluidDesign &d, const QMap<QString, QString> &v)
{
    if (v.value("baffle") == "true")
        return tankTemplates()[0];
    const bool high = v.value("high_end") == ends[1], low = v.value("low_end") == ends[1];
    if (!high && !low)
        return tankTemplates()[3];
    const Evaluator e(d);
    const bool sphere = high && low && e.value(v.value("length"), nullptr) == 0.0
        && e.value(v.value("high_aspect"), nullptr) == 1.0 && e.value(v.value("low_aspect"), nullptr) == 1.0;
    return tankTemplates()[sphere ? 2 : 1];
}
void setTankTemplate(QMap<QString, QString> &v, const QString &name)
{
    const int k = tankTemplates().indexOf(name);
    if (k < 0)
        return;
    v["baffle"] = k == 0 ? "true" : "false";
    if (k != 0 && v.value("start") == starts[3])
        v["start"] = starts[0];
    for (const QString side : {"high", "low"}) {
        v[side + "_end"] = ends[k == 3 ? 0 : 1];
        if (k != 3)
            v[side + "_aspect"] = k == 2 ? "1" : "0.6";
    }
    if (k == 2)
        v["length"] = "0";
    else if (v.value("length").trimmed() == "0")
        v["length"] = "1.2*" + paren(v.value("radius"));
}
QVector<CommandField> tankFamilyFields(const FluidDesign &d, const QMap<QString, QString> &v)
{
    QVector<CommandField> out;
    auto add = [&](const QString &key, const QString &label, CommandField::Type type = CommandField::Expression, const QStringList &choices = {}) {
        CommandField f;
        f.key = key;
        f.label = label;
        f.value = key == "template" ? tankTemplateOf(d, v) : v.value(key);
        f.type = type;
        f.choices = choices;
        out.append(f);
    };
    add("template", "Template", CommandField::Choice, tankTemplates());
    add("radius", "Radius");
    add("length", "Cylinder length");
    for (const QString side : {"high", "low"}) {
        add(side + "_end", side == "high" ? "Upper end" : "Lower end", CommandField::Choice, ends);
        if (v.value(side + "_end") == ends[1])
            add(side + "_aspect", "Aspect ratio");
    }
    add("baffle", "Ring baffle", CommandField::Check);
    const bool baffle = v.value("baffle") == "true";
    if (baffle) {
        add("opening_radius", "Opening radius");
        add("baffle_offset", "Axial offset");
        add("half_thickness", "Half thickness");
    }
    auto choices = starts;
    if (!baffle && v.value("start") != starts[3])
        choices.removeAt(3);
    add("start", "Ullage start", CommandField::Choice, choices);
    if (v.value("start") != starts[4])
        add("seed_radius", "Seed radius");
    if (v.value("start") == starts[0])
        add("seed_offset", "Seed offset");
    return out;
}
TankFamilyResult tankFamily(const FluidDesign &before, const QMap<QString, QString> &v, const Id &id, const QStringList &newIds)
{
    TankFamilyResult out;
    auto refuse = [&](const QString &field, const QString &why) {
        out.design.reset();
        out.field = field;
        out.why = why;
        return out;
    };
    auto d = before;
    const Feature *old = id.isEmpty() ? nullptr : before.feature(id);
    if (!id.isEmpty() && (!old || old->kind != FeatureKind::DomedTank || old->role != Role::Wall))
        return refuse("template", "The tank no longer exists");
    const Evaluator e(d);
    const bool baffle = v.value("baffle") == "true";
    const int start = starts.indexOf(v.value("start"));
    if (start < 0)
        return refuse("start", "Choose an ullage start");
    if (start == 3 && !baffle)
        return refuse("start", "A bubble in the opening needs the ring baffle");
    // All lengths below are in design units.
    QMap<QString, double> x;
    QMap<QString, QString> text = v;
    for (const QString side : {"high", "low"}) {
        const int end = ends.indexOf(v.value(side + "_end"));
        if (end < 0)
            return refuse(side + "_end", "Choose a flat or spheroidal end");
        if (end == 0)
            text[side + "_aspect"] = "0";
    }
    for (const auto &f : tankFamilyFields(d, v)) {
        if (f.type != CommandField::Expression)
            continue;
        QString why, expression = f.value;
        if (f.key == "half_thickness" && d.units.system == "dimensionless" && expression.trimmed() == "0.02*L")
            expression = "0.02*(" + d.units.lengthScale + ")";
        const auto value = e.value(expression, &why);
        if (!value || !std::isfinite(*value))
            return refuse(f.key, f.label + ": " + (why.isEmpty() ? QString("not a finite number") : why));
        x[f.key] = *value;
        const bool offset = f.key.endsWith("_offset");
        if (f.key == "length" ? *value < 0 : !offset && !(*value > 0))
            return refuse(f.key, f.label + (f.key == "length" ? " cannot be negative" : f.key.endsWith("aspect")
                ? " must be positive; choose a flat end for zero" : " must be positive"));
    }
    const double R = x["radius"], L = x["length"], high = x.value("high_aspect") * R, low = x.value("low_aspect") * R;
    const double top = L / 2 + high, bottom = -L / 2 - low, tolerance = 1e-6 * R;
    const QString unit = effectiveUnits(d.units).length == "1" ? QString() : " " + effectiveUnits(d.units).length;
    auto shown = [&](double value) { return QString::number(value, 'g', 4) + unit; };
    if (!(top > bottom))
        return refuse("length", "The tank has no height: give it a cylinder length or a spheroidal end");
    const auto moments = domedTankMoments(R, L, low / R, high / R, {}, {0, 0, 1});
    if (!moments)
        return refuse("radius", "The tank capacity is not finite");
    out.report.capacity = moments->volume;

    Feature tank = old ? *old : Feature();
    if (!old) {
        tank.id = newIds.value(0).isEmpty() ? Authoring::newAuthorId() : newIds[0];
        tank.name = uniqueName(d, "Tank");
        tank.kind = FeatureKind::DomedTank;
        tank.role = Role::Wall;
        tank.convex = true;
        tank.dims["wall"] = number(0.05 * R);
    }
    for (const QString key : {"radius", "length", "low_aspect", "high_aspect"})
        tank.dims[key] = text[key];
    out.tank = tank.id;
    const auto *oldRing = linked(before, "baffle_of", id);
    const auto *oldGas = linked(before, "start_of", id);
    auto put = [&](const Feature &f, bool exists) {
        if (exists) {
            for (auto &g : d.features)
                if (g.id == f.id)
                    g = f;
        } else
            d.features.append(f);
    };
    auto drop = [&](const Feature *f) {
        if (f)
            d.features.removeIf([target = f->id](const Feature &g) { return g.id == target; });
    };
    put(tank, old);
    auto follow = [&](Feature &f, const QString &offset) {
        f.origin = axialPoint(tank, offset);
        f.rotationAxis = tank.rotationAxis;
        f.rotationDegrees = tank.rotationDegrees;
        f.dims["axial_offset"] = offset;
    };

    const double zb = x.value("baffle_offset"), opening = x.value("opening_radius"), half = x.value("half_thickness");
    if (baffle) {
        if (zb - half <= bottom || zb + half >= top)
            return refuse("baffle_offset", "The baffle lies outside the tank: its axial offset must be between " + shown(bottom + half) + " and " + shown(top - half));
        // Inside an end the ring reaches the spheroid at its own height.
        const bool upper = zb > L / 2, lower = zb < -L / 2;
        const double depth = upper ? (zb - L / 2) / high : lower ? (-zb - L / 2) / low : 0;
        const double outer = R * std::sqrt(std::max(0.0, 1 - depth * depth));
        const QString radius = paren(v["radius"]), offset = paren(v["baffle_offset"]);
        const QString outerText = !upper && !lower ? v["radius"]
            : radius + "*sqrt(1-((" + (upper ? QString() : QString("-")) + offset + "-" + paren(v["length"]) + "/2)/("
                + paren(text[upper ? "high_aspect" : "low_aspect"]) + "*" + radius + "))^2)";
        if (opening <= half)
            return refuse("opening_radius", "The baffle blocks the tank: the opening radius must exceed the half thickness " + shown(half));
        if (opening >= outer - tolerance)
            return refuse("opening_radius", "The opening must be smaller than the tank radius at the baffle, " + shown(outer));
        Feature ring = oldRing ? *oldRing : Feature();
        if (!oldRing) {
            ring.id = newIds.value(1).isEmpty() ? Authoring::newAuthorId() : newIds[1];
            ring.name = uniqueName(d, "Ring baffle");
            ring.kind = FeatureKind::Ring;
            ring.role = Role::Obstacle;
        }
        ring.dims["radius"] = outerText;
        ring.dims["opening_radius"] = v["opening_radius"];
        ring.dims["half_thickness"] = v["half_thickness"];
        ring.dims["baffle_of"] = tank.id;
        follow(ring, v["baffle_offset"]);
        put(ring, oldRing);
        out.baffle = ring.id;
        out.report.openingClear = opening - half;
    } else
        drop(oldRing);

    if (startKeys[start] != "none") {
        const double r = x["seed_radius"];
        const QString middle = baffle ? paren(v["baffle_offset"]) : QString("0");
        const double from = baffle ? zb : 0;
        const double c = start == 0 ? x["seed_offset"] : start == 1 ? (from + top) / 2 : start == 2 ? (from + bottom) / 2 : zb;
        const QString offset = start == 0 ? v["seed_offset"] : start == 3 ? v["baffle_offset"]
            : start == 1 ? "(" + middle + "+" + endOffset(v["length"], text["high_aspect"], v["radius"]) + ")/2"
                         : "(" + middle + "-(" + endOffset(v["length"], text["low_aspect"], v["radius"]) + "))/2";
        const QString place = start == 0 ? QString("seed_offset") : QString("start");
        if (c <= bottom || c >= top)
            return refuse(place, "The seed centre lies outside the tank, which spans " + shown(bottom) + " to " + shown(top));
        double wall = std::min(endDistance(L / 2 - c, R, high), endDistance(L / 2 + c, R, low));
        // The straight wall counts only where it is beside the centre.
        if (std::fabs(c) <= L / 2)
            wall = std::min(wall, R);
        out.report.wallClear = wall - r;
        if (out.report.wallClear <= tolerance)
            return refuse("seed_radius", "The seed meets the tank wall: its radius must be less than " + shown(wall));
        if (baffle) {
            const double reach = std::hypot(c - zb, opening) - half;
            out.report.baffleClear = reach - r;
            if (out.report.baffleClear <= tolerance)
                return refuse("seed_radius", (std::fabs(c - zb) <= half ? QString("The seed does not fit the opening: its radius must be less than ")
                    : QString("The seed meets the baffle: its radius must be less than ")) + shown(reach));
        }
        Feature gas = oldGas ? *oldGas : Feature();
        const QString mesh = paren(v["seed_radius"]) + "/4";
        if (!oldGas) {
            QString why;
            if (!gasStartFluid(d, &gas.fluid, &why, &out.note))
                return refuse("start", why);
            gas.id = newIds.value(2).isEmpty() ? Authoring::newAuthorId() : newIds[2];
            gas.name = uniqueName(d, "Bubble");
            gas.kind = FeatureKind::Sphere;
            gas.role = Role::Gas;
            gas.meshLength = mesh;
        } else if (gas.meshLength == paren(oldGas->dims.value("radius")) + "/4")
            gas.meshLength = mesh;
        gas.dims["radius"] = v["seed_radius"];
        gas.dims["start_of"] = tank.id;
        gas.dims["start"] = startKeys[start];
        follow(gas, offset);
        put(gas, oldGas);
        out.gas = gas.id;
    } else {
        drop(oldGas);
        if (oldGas && d.sweep.body == oldGas->id)
            d.sweep.body.clear();
    }

    // The generator's own reading of the wall and ring must agree before Apply.
    FluidDesign family = d;
    family.features.removeIf([&](const Feature &f) { return f.id != out.tank && f.id != out.baffle; });
    for (auto &f : family.features)
        f.suppressed = false;
    QStringList errors;
    const Evaluator after(d);
    const auto fields = freeBodyConstraints(family, {}, 1, [&](const QString &expression) {
        QString why;
        const auto value = after.value(expression, &why);
        if (!value)
            errors.append(why);
        return value.value_or(NAN);
    });
    errors += fields.errors;
    evaluate(d, &errors);
    if (!errors.isEmpty())
        return refuse("template", errors.first());
    out.design = d;
    return out;
}
}
