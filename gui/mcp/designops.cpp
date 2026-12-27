#include "../fluid/studytransaction.h"
#include "designops.h"
#include "../fluid/units.h"
#include "../fluid/newtonsolve.h"
#include "../fluid/geometry.h"
#include "../fluid/evaluator.h"
#include "../fluid/historymodel.h"
#include "../fluid/constraintrole.h"
#include "../fluid/convexpieces.h"
#include "../fluid/fluidshape.h"
#include "../fluid/regime.h"
#include "../fluid/designcommandmodel.h"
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
        {"update_fluid", {"name","rename","density","tension","source"}},
        {"set_tension", {"a","b","sigma"}}, {"set_contact_angle", {"fluid","wall","degrees"}},
        {"set_gravity", {"enabled","magnitude","direction","bond"}},
        {"set_acceleration", {"model","body","mu","body_radius","altitude","omega","axis","normal","cm","coefficient","tidal"}},
        {"set_mesh", {"target_length","order"}}, {"set_study", {"refinements","iterations","tolerance","convergence_iterations","conjugate_gradient","hessian_interleave","fixed_scale_window","solver"}},
        {"add_sketch", {"name","plane","offset","loops","circle","ellipse"}}, {"update_sketch", {"name","plane","offset","loops","circle","ellipse"}},
        {"add_feature", {"kind","name","role","fluid","dims","origin","rotation","sketch","distance","symmetric","gas_model"}},
        {"update_feature", {"kind","name","role","fluid","dims","origin","rotation","sketch","distance","symmetric","gas_model"}},
        {"delete_feature", {"name"}}, {"suppress_feature", {"name","suppressed"}},
        {"set_role", {"name","role","fluid"}}, {"set_fill", {"tank","fluid","fill"}}, {"move_seed", {"name","origin"}},
        {"tube_wall", {"sketch","name","extent","display_length","contact_angle","symmetric"}},
        {"place_fluid", {"shape","host","anchor_s","anchor_w","volume","volume_mode","thickness","centre","radius","name","suppress_others"}},
        {"report_scales", {"length","label"}}, {"regime_settings", {"settings"}},
        {"modify", {"command","feature","values"}}   // D-259 Tasks 24-27
    };
    if (!fields.contains(op)) return fail("Unknown design op: " + op);
    for (auto it = o.begin(); it != o.end(); ++it)
        if (it.key() != "op" && !fields[op].contains(it.key())) return fail("Unknown field for " + op + ": " + it.key());
    const auto vector = [&](const QJsonValue &value, Vec3Expr &out) {
        if (!value.isObject()) return fail("Expected x, y, z expression object");
        const auto v = value.toObject();
        if (v.size() != 3) return fail("Vector requires exactly x, y, z");
        for (const QString key : {"x","y","z"})
            if (!v[key].isString() || v[key].toString().trimmed().isEmpty()) return fail("Expected vector expression: " + key);
        out = {v["x"].toString(),v["y"].toString(),v["z"].toString()}; return true;
    };
    const auto featureIndex = [&](const QString &name) {
        int index = -1;
        for (qsizetype i = 0; i < d.features.size(); ++i) if (d.features[i].name == name) {
            if (index >= 0) return -2;
            index = static_cast<int>(i);
        }
        return index;
    };
    if(op=="update_fluid") {
        QString name; if(!text("name",name,true))return false;
        int index=-1;
        for(int i=0;i<d.fluids.size();++i)if(d.fluids[i].name==name) {
            if(index>=0)return fail("Ambiguous fluid name: "+name);
            index=i;
        }
        if(index<0)return fail("Unknown fluid name: "+name);
        auto &f=d.fluids[index];QString rename;
        if(!text("rename",rename)||!text("density",f.density)||!text("tension",f.tension)||!text("source",f.source,false,true))return false;
        if(!rename.isEmpty()) {
            for(int i=0;i<d.fluids.size();++i)if(i!=index&&d.fluids[i].name==rename)return fail("Duplicate fluid name: "+rename);
            f.name=rename;
        }
        return true;
    }
    if(op=="add_sketch" || op=="update_sketch") {
        QString name,plane; if(!text("name",name,true) || !text("plane",plane,true))return false;
        const QStringList planes{"xy","xz","yz"};
        if(!planes.contains(plane))return fail("Sketch plane must be xy, xz or yz");
        int index=-1;
        for(int i=0;i<d.sketches.size();++i)if(d.sketches[i].name==name) {
            if(index>=0)return fail("Ambiguous sketch name: "+name);
            index=i;
        }
        if(op=="add_sketch"?index>=0:index<0)return fail("Duplicate or unknown sketch name: "+name);
        // CC-16: one closed circle or ellipse profile, the Tube wall cross-sections.
        if(o.contains("circle") || o.contains("ellipse")) {
            if(int(o.contains("circle"))+int(o.contains("ellipse"))+int(o.contains("loops"))!=1)return fail("Give exactly one of loops, circle or ellipse");
            const bool circle=o.contains("circle");const auto shape=o[circle?"circle":"ellipse"].toObject();
            const auto point=[&](const QString &key,QPointF &out) {
                const auto pair=shape[key].toArray();
                if(pair.size()!=2 || !pair[0].isDouble() || !pair[1].isDouble() || !std::isfinite(pair[0].toDouble()) || !std::isfinite(pair[1].toDouble()))
                    return fail("Expected finite [x,y] numbers: "+key);
                out={pair[0].toDouble(),pair[1].toDouble()};return true;
            };
            const auto positive=[&](const QString &key,double &out) {
                out=shape[key].toDouble(NAN);
                return (shape[key].isDouble() && std::isfinite(out) && out>0) || fail("Expected a positive number: "+key);
            };
            if(!o[circle?"circle":"ellipse"].isObject() || shape.size()!=(circle?2:3))return fail(circle?"circle needs centre and radius":"ellipse needs centre, major and minor");
            QPointF centre,major;double radius=0;
            if(!point("centre",centre) || (circle?!positive("radius",radius):(!point("major",major) || !positive("minor",radius))))return false;
            Sketch sketch;sketch.id=index>=0?d.sketches[index].id:Authoring::newAuthorId();sketch.name=name;
            sketch.plane=static_cast<SketchPlane>(planes.indexOf(plane));if(!text("offset",sketch.offset))return false;
            sketch.points={{0,centre.x(),centre.y()}};
            SketchEntity e{};e.id=0;e.centre=0;e.radius=radius;e.kind=circle?EntityKind::Circle:EntityKind::Ellipse;
            if(!circle) {
                const double A=std::hypot(major.x()-centre.x(),major.y()-centre.y());
                if(!(radius<=A))return fail("the minor radius must not exceed the major radius");
                sketch.points.append({1,major.x(),major.y()});e.a=1;
            }
            sketch.entities={e};
            if(index<0)d.sketches.append(sketch);else d.sketches[index]=sketch;
            return true;
        }
        if(!o["loops"].isArray() || o["loops"].toArray().isEmpty())return fail("Sketch requires closed polygon loops");
        QVector<QVector<QPointF>> loops;int points=0;
        for(const auto &value:o["loops"].toArray()) {
            if(!value.isArray() || value.toArray().size()<3)return fail("Each sketch loop needs three points");
            QVector<QPointF> loop;
            for(const auto &item:value.toArray()) {
                const auto pair=item.toArray();
                if(!item.isArray() || pair.size()!=2 || !pair[0].isDouble() || !pair[1].isDouble()
                    || !std::isfinite(pair[0].toDouble()) || !std::isfinite(pair[1].toDouble()))
                    return fail("Sketch points must be finite [x,y] numbers");
                loop.append({pair[0].toDouble(),pair[1].toDouble()});
                if(++points>128)return fail("Sketch operation exceeds 128 points");
            }
            for(int i=0;i<loop.size();++i)if(loop[i]==loop[(i+1)%loop.size()])return fail("Sketch loops must not repeat adjacent or closing points");
            loops.append(loop);
        }
        QString why;const auto outline=loops.takeFirst();
        if(convexPieces(outline,loops,&why).isEmpty())return fail("Invalid sketch loops: "+why);
        loops.prepend(outline);
        Sketch sketch;sketch.id=index>=0?d.sketches[index].id:Authoring::newAuthorId();sketch.name=name;
        sketch.plane=static_cast<SketchPlane>(planes.indexOf(plane));
        if(!text("offset",sketch.offset))return false;
        for(const auto &loop:loops) {
            const int start=sketch.points.size();
            for(int j=0;j<loop.size();++j) {
                const int id=sketch.points.size();sketch.points.append({id,loop[j].x(),loop[j].y()});
                SketchEntity edge{};edge.id=sketch.entities.size();edge.kind=EntityKind::Line;
                edge.a=id;edge.b=start+(j+1)%loop.size();sketch.entities.append(edge);
            }
        }
        if(index<0)d.sketches.append(sketch);else d.sketches[index]=sketch;
        return true;
    }
    if (op == "set_fill") {
        QString tankName, fluidName, fraction;
        if (!text("tank",tankName,true) || !text("fluid",fluidName,true)) return false;
        if (o["fill"].isDouble() && std::isfinite(o["fill"].toDouble())) fraction = QString::number(o["fill"].toDouble(),'g',17);
        else if (!text("fill",fraction,true)) return false;
        const int index = featureIndex(tankName);
        if (index == -2) return fail("Ambiguous feature name: " + tankName);
        Id material; int matches = 0;
        for (const auto &f : d.fluids) if (f.name == fluidName) { material = f.id; ++matches; }
        if (matches > 1) return fail("Ambiguous fluid name: " + fluidName);
        const auto *tank = index >= 0 ? &d.features[index] : nullptr;
        // The GUI helper consumes chosen-material fraction; MCP names liquid fraction.
        if (tank && tank->kind == FeatureKind::DomedTank && d.fluid(material) && d.ambient()) {
            Evaluator e(d); QString why;
            const auto rho = e.value(d.fluid(material)->density,&why), ambient = e.value(d.ambient()->density,&why);
            if (rho && ambient && *rho < *ambient) fraction = "1-(" + fraction + ")";
        }
        auto fill = tankFill(d,tank ? tank->id : Id{},material,fraction,true,&error);
        if (!fill) return false;
        const int previous = featureIndex(fill->name);
        if (previous == -2) return fail("Ambiguous feature name: " + fill->name);
        if (previous >= 0) {
            auto &old = d.features[previous];
            if ((old.role != Role::Liquid && old.role != Role::Gas) || old.fluid != material)
                return fail("Fill feature name already in use: " + fill->name);
            fill->id = old.id; old = *fill;
        } else d.features.append(*fill);
        return true;
    }
    if (op == "add_feature" || op == "update_feature" || op == "delete_feature" || op == "suppress_feature" || op == "set_role" || op == "move_seed") {
        QString name; if (!text("name",name,true)) return false;
        const int index = featureIndex(name);
        if (index == -2) return fail("Ambiguous feature name: " + name);
        if (op == "add_feature" ? index >= 0 : index < 0) return fail("Duplicate or unknown feature name: " + name);
        if (op == "delete_feature") {
            const Id id = d.features[index].id;
            d = deleteFeature(d,id);
            if (d.sweep.body == id) d.sweep.body.clear();
            return true;
        }
        if (op == "suppress_feature") {
            if (!o.contains("suppressed")) return fail("Missing suppressed");
            bool value=false;
            if(!boolean("suppressed",value)) return false;
            const auto next=setSuppressed(d,d.features[index].id,value);
            if(!next) return fail("Unknown or ambiguous feature identity");
            d=*next;
            return true;
        }
        if (op == "move_seed") {
            auto &f = d.features[index];
            if (f.role != Role::Gas) return fail("Choose a Gas feature to move its seed");
            return vector(o["origin"],f.origin);
        }
        Feature f = index >= 0 ? d.features[index] : Feature{};
        f.name = name;
        if (index < 0) f.id = Authoring::newAuthorId();
        const QStringList kinds{"Box","Cylinder","Sphere","SphericalCap","Plate","Rod","Ring","CylinderTank","BoxTank","Extrude","Revolve","DomedTank"};
        const QStringList roles{"Liquid","Gas","Wall","PinnedEdge","Ghost","Film","BoundaryCurve","Constraint","Obstacle"};
        QString kind, role;
        if (!text("kind",kind,index < 0) || !text("role",role,index < 0 || op == "set_role")) return false;
        if (!kind.isEmpty()) {
            if (!kinds.contains(kind)) return fail("Unknown feature kind: " + kind);
            f.kind = static_cast<FeatureKind>(kinds.indexOf(kind));
        }
        // Same default as the Design commands: new curved tank walls are CONVEX.
        if (index < 0 && (f.kind == FeatureKind::CylinderTank || f.kind == FeatureKind::DomedTank)) f.convex = true;
        if (!role.isEmpty()) {
            if (!roles.contains(role)) return fail("Unknown feature role: " + role);
            f.role = static_cast<Role>(roles.indexOf(role));
        }
        if (o.contains("fluid") && !fluidId("fluid",f.fluid)) return false;
        if(!text("distance",f.distance)||!boolean("symmetric",f.symmetric)||!text("gas_model",f.gasModel))return false;
        if(!QStringList{"fixed_volume","ideal_gas"}.contains(f.gasModel))return fail("Unknown gas model");
        if(o.contains("sketch")) {
            QString sketch; if(!text("sketch",sketch,true))return false;
            int matches=0;
            for(const auto &s:d.sketches)if(s.name==sketch){f.sketch=s.id;++matches;}
            if(matches!=1)return fail("Unknown or ambiguous sketch name: "+sketch);
        }
        if (f.role == Role::Liquid || f.role == Role::Gas) {
            if (!d.fluid(f.fluid)) return fail("Liquid and Gas features require a known fluid");
        } else f.fluid.clear();
        if (o.contains("dims") || index < 0) {
            if (!o["dims"].isObject()) return fail("Expected dims expression object");
            const auto dims = o["dims"].toObject();
            for (auto it = dims.begin(); it != dims.end(); ++it) {
                if (!it.value().isString() || it.value().toString().trimmed().isEmpty()) return fail("Expected dimension expression: " + it.key());
                f.dims[it.key()] = it.value().toString();
            }
        }
        if (o.contains("origin") && !vector(o["origin"],f.origin)) return false;
        if (o.contains("rotation")) {
            if (!o["rotation"].isObject()) return fail("Expected rotation {axis, degrees}");
            const auto rotation = o["rotation"].toObject();
            if (rotation.size() != 2 || !vector(rotation["axis"],f.rotationAxis) || !rotation["degrees"].isString()
                || rotation["degrees"].toString().trimmed().isEmpty()) return fail("Expected rotation {axis, degrees} expressions");
            f.rotationDegrees = rotation["degrees"].toString();
        }
        if (index < 0) d.features.append(f); else {
            const bool wasTarget = appliesToTarget(d.features[index]);
            d.features[index] = f;
            if (f.role != Role::Wall) d.angles.removeIf([&](const ContactAngle &a) { return a.wall == f.id; });
            if (wasTarget && !appliesToTarget(f)) {
                stripAppliesTo(d,f.id);
                if (d.sweep.body == f.id) d.sweep.body.clear();
            }
        }
        return true;
    }
    // CC-16: channel authoring. The design's liquid is its one non-ambient fluid.
    const auto liquid = [&](Id &id) {
        int matches = 0;
        for (const auto &f : d.fluids) if (!f.ambient) { id = f.id; ++matches; }
        return matches == 1 || fail("The design needs exactly one liquid; use add_feature and set_contact_angle instead");
    };
    const auto byNameOrId = [&](const QString &key, auto &list, auto *&found) {
        QString wanted; if (!text(key, wanted, true)) return false;
        int matches = 0;
        for (auto &item : list) if (item.name == wanted || item.id == wanted) { found = &item; ++matches; }
        return matches == 1 || fail("Unknown or ambiguous " + key + ": " + wanted);
    };
    if (op == "modify") {
        // D-259 Tasks 24-27: the Modify commands with the dialog's field keys
        // and choice labels; unspecified fields take the dialog's defaults.
        static const QMap<QString, CommandKind> kinds{{"combine", CommandKind::Combine}, {"pattern", CommandKind::Pattern},
                                                      {"split", CommandKind::Split}, {"offset_face", CommandKind::OffsetFace}};
        QString command, name;
        if (!text("command", command, true) || !text("feature", name, true)) return false;
        if (!kinds.contains(command)) return fail("Unknown modify command: " + command + " (combine, pattern, split, offset_face)");
        const int index = featureIndex(name);
        if (index < 0) return fail("Unknown or ambiguous feature name: " + name);
        CommandContext c; c.feature = d.features[index].id;
        const CommandKind kind = kinds.value(command);
        QMap<QString, QString> values;
        QStringList keys;
        for (const auto &f : commandFields(kind, d, c)) { values[f.key] = f.value; keys << f.key; }
        if (o.contains("values")) {
            if (!o["values"].isObject()) return fail("Expected values object");
            const auto v = o["values"].toObject();
            for (auto it = v.begin(); it != v.end(); ++it) {
                if (!keys.contains(it.key())) return fail("Unknown field for " + command + ": " + it.key() + " (" + keys.join(", ") + ")");
                if (!it.value().isString()) return fail("Expected string value: " + it.key());
                values[it.key()] = it.value().toString();
            }
        }
        QString why;
        const auto after = applyCommand(d, kind, values, c, &why);
        if (!after) return fail(why);
        d = *after;
        return true;
    }
    if (op == "tube_wall") {
        QString name, extent = "infinite"; Sketch *sketch = nullptr;
        if (!text("name", name, true) || !byNameOrId("sketch", d.sketches, sketch) || !text("extent", extent)) return false;
        if (featureIndex(name) != -1) return fail("Duplicate feature name: " + name);
        Feature f; f.id = Authoring::newAuthorId(); f.name = name; f.kind = FeatureKind::Extrude; f.role = Role::Wall; f.sketch = sketch->id;
        f.dims["tube"] = "inside";
        if (extent.trimmed() == "infinite") f.dims["extent"] = "infinite"; else f.distance = extent;
        QString length; if (!text("display_length", length)) return false;
        if (!length.isEmpty()) f.dims["display_length"] = length;
        if (!boolean("symmetric", f.symmetric)) return false;
        d.features.append(f);
        // The profile check is the generator's: one closed profile with no holes.
        QString why; Feature probe; probe.dims["host"] = f.id;
        if (!fluidShapeHost(d, probe, &why)) return fail("Invalid tube wall: " + why);
        QString degrees; if (!text("contact_angle", degrees)) return false;
        if (!degrees.isEmpty()) { Id fluid; if (!liquid(fluid)) return false; d.angles.append({fluid, f.id, degrees}); }
        return true;
    }
    if (op == "place_fluid") {
        QString shape; if (!text("shape", shape, true)) return false;
        if (!QStringList{"drop","plug","sleeve","bridge","blob"}.contains(shape)) return fail("Unknown fluid shape: " + shape);
        Feature *host = nullptr; if (!byNameOrId("host", d.features, host)) return false;
        Feature f; f.id = Authoring::newAuthorId(); f.kind = FeatureKind::FluidShape; f.role = Role::Liquid;
        if (!liquid(f.fluid)) return false;
        f.dims["shape"] = shape; f.dims["host"] = host->id;
        for (const QString key : {"anchor_s","anchor_w","volume","thickness","radius"}) {
            QString value; if (!text(key, value)) return false;
            if (!value.isEmpty()) f.dims[key] = value;
        }
        QString mode; if (!text("volume_mode", mode)) return false;
        if (!mode.isEmpty()) {
            if (mode != "physical" && mode != "normalized") return fail("volume_mode must be physical or normalized");
            f.dims["volume_mode"] = mode;
        }
        if (o.contains("centre")) {
            Vec3Expr c; if (!vector(o["centre"], c)) return false;
            f.dims["centre"] = c.x + "," + c.y + "," + c.z;
        }
        if (shape == "blob" ? !f.dims.contains("centre") || !f.dims.contains("radius") : !f.dims.contains("volume"))
            return fail(shape == "blob" ? "A blob needs centre and radius" : "A " + shape + " needs volume");
        if (!text("name", f.name)) return false;
        if (f.name.isEmpty()) {
            const QString base = QString(shape[0].toUpper()) + shape.mid(1);
            for (int k = 1; f.name.isEmpty(); ++k) if (featureIndex(base + " " + QString::number(k)) == -1) f.name = base + " " + QString::number(k);
        } else if (featureIndex(f.name) != -1) return fail("Duplicate feature name: " + f.name);
        QString why; if (!fluidShapeHost(d, f, &why)) return fail(why);
        bool suppress = true; if (!boolean("suppress_others", suppress)) return false;
        // CC-20: one active starting shape per host.
        if (suppress) for (auto &other : d.features)
            if (other.kind == FeatureKind::FluidShape && other.dims.value("host") == f.dims["host"]) other.suppressed = true;
        d.features.append(f);
        return true;
    }
    if (op == "report_scales") {
        ReportScales s;
        if (!text("length", s.length, true, true) || !text("label", s.label, false, true)) return false;
        if (s.length.trimmed().isEmpty()) s = {};
        d.reportScales = s; return true;
    }
    if (op == "regime_settings") {
        if (!o["settings"].isObject()) return fail("Expected settings object");
        QString why; auto s = RegimeSettings::fromJson(o["settings"].toObject(), &why);
        if (!s) return fail(why);
        // Lists the runner parses as numbers; the volume range stays expressions.
        if (!parseNumberList(s->angles, &why)) return fail("Malformed regime: angles: " + why);
        if (!s->geometryValues.trimmed().isEmpty() && !parseNumberList(s->geometryValues, &why)) return fail("Malformed regime: geometry_values: " + why);
        for (auto it = s->seedVolumes.cbegin(); it != s->seedVolumes.cend(); ++it)
            if (!parseNumberList(it.value(), &why)) return fail("Malformed regime: seed_volumes " + it.key() + ": " + why);
        for (const auto &family : s->families) {
            const auto *f = d.feature(family);
            if (!f || f->kind != FeatureKind::FluidShape) return fail("Regime family is not a FluidShape id: " + family);
        }
        d.regime = *s; return true;
    }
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
    if (op == "set_acceleration") {
        auto &a = d.acceleration;
        if (!text("model",a.model,false,true) || !text("body",a.body) || !text("mu",a.mu,false,true)
            || !text("body_radius",a.bodyRadius,false,true) || !text("altitude",a.altitude)
            || !text("omega",a.omega,false,true) || !text("coefficient",a.coefficient) || !text("tidal",a.tidal)) return false;
        if (!QStringList{"","uniform","gradient","both","off"}.contains(a.model)
            || !QStringList{"Earth","Moon","Mars","custom"}.contains(a.body)
            || !QStringList{"hydrostatic","published"}.contains(a.coefficient)
            || !QStringList{"radial","full"}.contains(a.tidal)) return fail("Unknown acceleration enum value");
        for (const auto &entry : QVector<QPair<QString,Vec3Expr*>>{{"axis",&a.axis},{"normal",&a.normal},{"cm",&a.cm}})
            if (o.contains(entry.first) && !vector(o[entry.first],*entry.second)) return false;
        return true;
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
    return count("refinements",d.study.refinements) && count("iterations",d.study.iterations) && text("tolerance",d.study.tolerance)
        && count("convergence_iterations",d.study.convergenceIterations)
        && boolean("conjugate_gradient",d.study.conjugateGradient)
        && boolean("hessian_interleave",d.study.hessianInterleave)
        && boolean("fixed_scale_window",d.study.fixedScaleWindow) && text("solver",d.study.solver)
        && (!(d.study.hessianInterleave&&d.study.conjugateGradient) || fail("study hessian_interleave cannot be combined with conjugate_gradient"))
        && (!(d.study.fixedScaleWindow&&(d.study.conjugateGradient||d.study.hessianInterleave)) || fail("study fixed_scale_window cannot be combined with conjugate_gradient or hessian_interleave"))
        && (Fluid::solverConflict(d.study).isEmpty() || fail(Fluid::solverConflict(d.study)))
        && ((d.study.convergenceIterations>=1 && d.study.convergenceIterations<=1000000) || fail("convergence_iterations must be in 1..1000000"));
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
