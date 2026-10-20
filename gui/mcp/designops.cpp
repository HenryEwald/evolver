#include "designops.h"
#include "../fluid/units.h"
#include <cmath>
#include <limits>

namespace Mcp {
namespace {
bool applyOne(Fluid::FluidDesign &d, const QJsonObject &o, QString &error)
{
    using namespace Fluid;
    const auto fail = [&](const QString &why) { error = why; return false; };
    const auto text = [&](const QString &key, QString &out, bool required = false, bool allowEmpty = false) {
        if (!o.contains(key)) return !required || fail("Missing " + key);
        if (!o[key].isString() || (!allowEmpty && o[key].toString().trimmed().isEmpty())) return fail("Expected string: " + key);
        out = o[key].toString(); return true;
    };
    const auto boolean = [&](const QString &key, bool &out) {
        if (!o.contains(key)) return true;
        if (!o[key].isBool()) return fail("Expected boolean: " + key);
        out = o[key].toBool(); return true;
    };
    const auto count = [&](const QString &key, int &out) {
        if (!o.contains(key)) return true;
        const double n = o[key].toDouble(-1);
        if (!o[key].isDouble() || !std::isfinite(n) || n < 0 || n > std::numeric_limits<int>::max() || std::floor(n) != n)
            return fail("Expected non-negative integer: " + key);
        out = static_cast<int>(n); return true;
    };
    const auto fluidId = [&](const QString &key, Id &id) {
        QString name; if (!text(key, name, true)) return false;
        int matches = 0;
        for (const auto &f : d.fluids) if (f.name == name) { id = f.id; ++matches; }
        return matches == 1 || fail("Unknown or ambiguous fluid name: " + name);
    };
    QString op; if (!text("op", op, true)) return false;
    // Reject misspelled/unsupported fields instead of silently reporting success.
    static const QMap<QString, QStringList> fields{
        {"set_units", {"length","tension","density","pressure","force","system","length_scale"}},
        {"set_parameter", {"name","value","runtime"}},
        {"add_fluid", {"name","density","ambient","tension","source"}},
        {"set_tension", {"a","b","sigma"}}, {"set_contact_angle", {"fluid","wall","degrees"}},
        {"set_gravity", {"enabled","magnitude","direction","bond"}},
        {"set_mesh", {"target_length","order"}}, {"set_study", {"refinements","iterations","tolerance"}}
    };
    if (!fields.contains(op)) return fail("Unknown design op: " + op);
    for (auto it = o.begin(); it != o.end(); ++it)
        if (it.key() != "op" && !fields[op].contains(it.key())) return fail("Unknown field for " + op + ": " + it.key());
    if (op == "set_units") {
        const auto unit = [&](const QString &key, QString &dest, Quantity q) {
            return text(key, dest) && (!o.contains(key) || unitsFor(q).contains(dest) || fail("Unknown unit: " + dest));
        };
        if (!unit("length",d.units.length,Quantity::Length) || !unit("tension",d.units.tension,Quantity::Tension)
            || !unit("density",d.units.density,Quantity::Density) || !unit("pressure",d.units.pressure,Quantity::Pressure)
            || !unit("force",d.units.force,Quantity::Force) || !text("system",d.units.system) || !text("length_scale",d.units.lengthScale)) return false;
        return d.units.system == "si" || d.units.system == "dimensionless" || fail("Unknown unit system");
    }
    if (op == "set_parameter") {
        QString name, value; if (!text("name",name,true) || !text("value",value,true)) return false;
        DesignParameter *found = nullptr;
        for (auto &p : d.parameters) if (p.name == name) {
            if (found) return fail("Ambiguous parameter name: " + name);
            found = &p;
        }
        if (!found) { d.parameters.append({Authoring::newAuthorId(),name,value,false}); found = &d.parameters.last(); }
        found->expression = value; return boolean("runtime",found->runtime);
    }
    if (op == "add_fluid") {
        FluidSpec f; f.id = Authoring::newAuthorId(); f.tension = "0";
        if (!text("name",f.name,true) || !text("density",f.density,true) || !text("tension",f.tension)
            || !text("source",f.source,false,true) || !boolean("ambient",f.ambient)) return false;
        for (const auto &existing : d.fluids) {
            if (existing.name == f.name) return fail("Duplicate fluid name: " + f.name);
            if (existing.ambient && f.ambient) return fail("Design already has an ambient fluid");
        }
        d.fluids.append(f); return true;
    }
    if (op == "set_tension") {
        Id a,b; QString sigma;
        if (!fluidId("a",a) || !fluidId("b",b) || !text("sigma",sigma,true)) return false;
        if (a == b) return fail("Interface requires two different fluids");
        for (auto &t : d.tensions) if ((t.a == a && t.b == b) || (t.a == b && t.b == a)) { t.tension = sigma; return true; }
        d.tensions.append({a,b,sigma}); return true;
    }
    if (op == "set_contact_angle") {
        Id fluid,wall; QString name,degrees;
        if (!fluidId("fluid",fluid) || !text("wall",name,true) || !text("degrees",degrees,true)) return false;
        int matches = 0;
        for (const auto &f : d.features) if (f.name == name) {
            ++matches; wall = f.id;
            if (f.role != Role::Wall) return fail("Feature is not a wall: " + name);
        }
        if (matches != 1) return fail("Unknown or ambiguous wall name: " + name);
        for (auto &a : d.angles) if (a.fluid == fluid && a.wall == wall) { a.degrees = degrees; return true; }
        d.angles.append({fluid,wall,degrees}); return true;
    }
    if (op == "set_gravity") {
        if (!boolean("enabled",d.gravity.enabled) || !text("magnitude",d.gravity.magnitude) || !text("bond",d.gravity.bond,false,true)) return false;
        if (o.contains("direction")) {
            if (!o["direction"].isObject()) return fail("Expected direction object with x, y, z expressions");
            const auto v = o["direction"].toObject();
            if (v.size() != 3) return fail("Direction requires exactly x, y, z");
            for (const QString key : {"x","y","z"})
                if (!v[key].isString() || v[key].toString().trimmed().isEmpty()) return fail("Expected direction expression: " + key);
            d.gravity.direction = {v["x"].toString(),v["y"].toString(),v["z"].toString()};
        }
        return true;
    }
    if (op == "set_mesh") {
        if (!text("target_length",d.mesh.targetLength) || !text("order",d.mesh.order)) return false;
        return QStringList{"linear","quadratic","lagrange"}.contains(d.mesh.order) || fail("Unknown mesh order");
    }
    return count("refinements",d.study.refinements) && count("iterations",d.study.iterations) && text("tolerance",d.study.tolerance);
}
}
OpResult applyDesignOps(Fluid::FluidDesign &design, const QJsonArray &ops)
{
    Fluid::FluidDesign copy = design;
    OpResult result;
    for (qsizetype i = 0; i < ops.size(); ++i) {
        const QByteArray before = copy.serialize();
        if (!ops[i].isObject() || !applyOne(copy, ops[i].toObject(), result.error)) {
            result.ok = false; result.failedIndex = static_cast<int>(i); result.changed.clear();
            if (result.error.isEmpty()) result.error = "Expected design operation object";
            return result;
        }
        if (copy.serialize() != before) result.changed.append(ops[i].toObject()["op"].toString());
    }
    design = std::move(copy);
    return result;
}
}
