#include "fluiddesign.h"
#include "newtonsolve.h"
#include "evaluator.h"
#include <QJsonArray>
#include <QSet>
#include <QJsonDocument>
#include <QCryptographicHash>
#include <cmath>

namespace Fluid {
static const QStringList roles{"liquid", "gas", "wall", "pinned_edge", "ghost", "film", "boundary_curve", "constraint", "obstacle"};
static const QStringList kinds{"box", "cylinder", "sphere", "spherical_cap", "plate", "rod", "ring", "cylinder_tank", "box_tank", "extrude", "revolve", "domed_tank", "fluid_shape", "patch"};
// D-259 vocabularies; the first entry of each is the default and is never written.
static const QStringList operations{"new", "join", "cut", "intersect"};
static const QStringList rims{"seal", "pinned", "bore"};
static const QStringList patchSurfaces{"plane", "cylinder", "cone", "sphere", "torus"};
static QJsonObject vec(const Vec3Expr &v) { return {{"x",v.x},{"y",v.y},{"z",v.z}}; }
static Vec3Expr readVec(const QJsonValue &v) {
    auto o=v.toObject(); return {o["x"].toString("0"),o["y"].toString("0"),o["z"].toString("0")};
}
bool SteadySpin::isDefault() const {
    return !enabled && speed=="0" && unit=="rad/s" && axis.x=="0" && axis.y=="0" && axis.z=="1" &&
      origin.x=="0" && origin.y=="0" && origin.z=="0";
}
bool Acceleration::isDefault() const {
    return spin.isDefault() && model.isEmpty() && body=="Earth" && mu.isEmpty() && bodyRadius.isEmpty() && altitude=="320e3" && omega.isEmpty() &&
      axis.x=="0" && axis.y=="0" && axis.z=="1" && normal.x=="0" && normal.y=="1" && normal.z=="0" &&
      cm.x=="0" && cm.y=="0" && cm.z=="0" && coefficient=="hydrostatic" && tidal=="radial";
}

// D-259: the additive feature keys. Returns the name of the bad field, or "".
static bool isVec(const QJsonValue &v) {
    const auto o = v.toObject();
    return v.isObject() && o["x"].isString() && o["y"].isString() && o["z"].isString();
}
static QString readFeatureExtras(const QJsonObject &f, Feature *x) {
    if (f.contains("operation")) {
        if (!f["operation"].isString() || !operations.contains(f["operation"].toString()))
            return "operation";
        x->operation = f["operation"].toString();
    }
    if (f.contains("rim")) {
        if (!f["rim"].isString() || !rims.contains(f["rim"].toString()))
            return "rim";
        x->rim = f["rim"].toString();
    }
    if (f.contains("extent_to")) {
        if (!f["extent_to"].isString())
            return "extent_to";
        x->extentTo = f["extent_to"].toString();
    }
    if (f.contains("targets")) {
        if (!f["targets"].isArray())
            return "targets";
        for (const auto &t : f["targets"].toArray()) {
            if (!t.isString() || t.toString().isEmpty())
                return "targets";
            x->targets.append(t.toString());
        }
    }
    if (f.contains("link")) {
        const auto l = f["link"].toObject();
        if (!f["link"].isObject() || !l["reference"].isString() || !l["face"].isString() || !l["key"].isString())
            return "link";
        x->link = {l["reference"].toString(), l["face"].toString(), l["key"].toString()};
    }
    if (f.contains("loops")) {
        if (!f["loops"].isArray())
            return "loops";
        for (const auto &v : f["loops"].toArray()) {
            const auto l = v.toObject();
            if (!v.isObject() || !l["points"].isArray() || !l["kinds"].isArray())
                return "loops";
            PatchLoop loop;
            for (const auto &p : l["points"].toArray()) {
                if (!isVec(p))
                    return "loops (points)";
                loop.points.append(readVec(p));
            }
            for (const auto &k : l["kinds"].toArray()) {
                if (!k.isDouble() || (k.toDouble() != 0 && k.toDouble() != 1))
                    return "loops (kinds)";
                loop.kinds.append(k.toInt());
            }
            if (loop.points.size() < 2 || loop.kinds.size() != loop.points.size())
                return "loops (shape)";
            x->loops.append(loop);
        }
    }
    if (x->kind == FeatureKind::Patch) {
        if (!patchSurfaces.contains(x->dims.value("surface")))
            return "surface";
        if (x->loops.isEmpty())
            return "loops";
    }
    return {};
}
static QString readReference(const QJsonValue &v, ReferenceBody *r) {
    const auto o = v.toObject();
    if (!v.isObject() || !o["id"].isString() || o["id"].toString().isEmpty())
        return "id";
    r->id = o["id"].toString();
    const QMap<QString, QString *> text{{"name", &r->name}, {"up", &r->up}, {"scale", &r->scale},
        {"rotation_degrees", &r->rotationDegrees}, {"cache", &r->cache}};
    for (auto i = text.cbegin(); i != text.cend(); ++i) {
        if (!o.contains(i.key()))
            continue;
        if (!o[i.key()].isString())
            return i.key();
        *i.value() = o[i.key()].toString();
    }
    if (!QStringList{"+x", "-x", "+y", "-y", "+z", "-z"}.contains(r->up))
        return "up";
    const auto source = o["source"].toObject();
    if (!o["source"].isObject())
        return "source";
    for (const QString key : {"path", "sha256", "format", "units"})
        if (!source[key].isString())
            return "source." + key;
    r->source = {source["path"].toString(), source["sha256"].toString(), source["format"].toString(), source["units"].toString()};
    const auto triple = [&](const QString &key, Vec3Expr *out) -> bool {
        if (!o.contains(key))
            return true;
        const auto a = o[key].toArray();
        if (!o[key].isArray() || a.size() != 3 || !a[0].isString() || !a[1].isString() || !a[2].isString())
            return false;
        *out = {a[0].toString(), a[1].toString(), a[2].toString()};
        return true;
    };
    if (!triple("origin", &r->origin))
        return "origin";
    if (!triple("rotation_axis", &r->rotationAxis))
        return "rotation_axis";
    if (o.contains("hidden") && !o["hidden"].isBool())
        return "hidden";
    r->hidden = o["hidden"].toBool();
    return {};
}
FluidDesign FluidDesign::empty() {
    FluidDesign d; d.id=Authoring::newAuthorId(); d.name="Untitled design";
    const QString source="CRC Handbook of Chemistry and Physics";
    d.fluids={{Authoring::newAuthorId(),"Air","0","1.204",source,true},
              {Authoring::newAuthorId(),"Water","72.75","998.21",source+", 84th ed., Properties of Water, p. 6-3",false}};
    d.units.system="dimensionless"; d.gravity.bond="0";   // same state as picking Dimensionless in the Units panel
    return d;
}
FluidDesign FluidDesign::created() {
    auto d=empty(); d.study.solver="newton"; return d;
}
bool FluidDesign::sameDocument(const FluidDesign &other) const {
    return serialize()==other.serialize() && userText==other.userText;
}
QJsonObject FluidDesign::toJson() const {
    QJsonArray ps,fs,ts,featuresJson,ss,as;
    for(const auto &p:parameters) ps.append(QJsonObject{{"id",p.id},{"name",p.name},{"expression",p.expression},{"runtime",p.runtime}});
    for(const auto &f:fluids) fs.append(QJsonObject{{"id",f.id},{"name",f.name},{"tension",f.tension},{"density",f.density},{"source",f.source},{"ambient",f.ambient}});
    for(const auto &t:tensions) ts.append(QJsonObject{{"a",t.a},{"b",t.b},{"tension",t.tension}});
    for(const auto &f:features) {
        QJsonObject dims;
        for (auto i = f.dims.cbegin(); i != f.dims.cend(); ++i) {
            if (f.role == Role::Film && i.key() == "tension" && i.value() == "1")
                continue;
            if (f.role == Role::Obstacle) {
                const QMap<QString, QString> defaults{
                    {"half_thickness", units.system == "dimensionless" ? "0.02*L"
                        : units.length == "mm" ? "0.5" : units.length == "cm" ? "0.05" : "0.0005"},
                    {"copies", "1"}, {"copy_axis_point", "0,0,0"}, {"copy_axis_dir", "0,0,1"}};
                if (defaults.contains(i.key()) && i.value() == defaults.value(i.key()))
                    continue;
            }
            dims[i.key()] = i.value();
        }
        QJsonObject feature{{"id",f.id},{"name",f.name},{"kind",kinds[int(f.kind)]},{"role",roles[int(f.role)]},
          {"fluid",f.fluid},{"dims",dims},{"origin",vec(f.origin)},{"rotation_axis",vec(f.rotationAxis)},
          {"rotation_degrees",f.rotationDegrees},{"sketch",f.sketch},{"distance",f.distance},{"symmetric",f.symmetric},
          {"revolve_degrees",f.revolveDegrees},{"axis_entity",f.axisEntity},{"suppressed",f.suppressed},
          {"mesh_length",f.meshLength},{"gas_model",f.gasModel},{"convex",f.convex},{"variable_offset",f.variableOffset}};
        // R5: written only when set, so earlier features keep their bytes.
        if(!f.axisRef.isEmpty())feature["axis_ref"]=f.axisRef;
        if(f.profileOpen)feature["profile_open"]=true;
        if (f.fixed)
            feature["fixed"] = true;
        if (f.wallSurface != "auto")
            feature["wall_surface"] = f.wallSurface;
        // D-259: written only when non-default, so earlier features keep their bytes.
        if (!f.loops.isEmpty()) {
            QJsonArray loopsJson;
            for (const auto &loop : f.loops) {
                QJsonArray points, segmentKinds;
                for (const auto &p : loop.points)
                    points.append(vec(p));
                for (int k : loop.kinds)
                    segmentKinds.append(k);
                loopsJson.append(QJsonObject{{"points", points}, {"kinds", segmentKinds}});
            }
            feature["loops"] = loopsJson;
        }
        if (f.operation != "new")
            feature["operation"] = f.operation;
        if (!f.targets.isEmpty()) {
            QJsonArray targetsJson;
            for (const auto &t : f.targets)
                targetsJson.append(t);
            feature["targets"] = targetsJson;
        }
        if (f.rim != "seal")
            feature["rim"] = f.rim;
        if (!f.extentTo.isEmpty())
            feature["extent_to"] = f.extentTo;
        if (!f.link.isEmpty())
            feature["link"] = QJsonObject{{"reference", f.link.reference}, {"face", f.link.face}, {"key", f.link.key}};
        featuresJson.append(feature);
    }
    for(const auto &s:sketches) ss.append(s.toJson());
    for(const auto &a:angles) as.append(QJsonObject{{"fluid",a.fluid},{"wall",a.wall},{"degrees",a.degrees}});
    QJsonObject out{{"kind","evolver-fluid-design"},{"format_version",FormatVersion},{"id",id},{"name",name},
      {"units",QJsonObject{{"length",units.length},{"tension",units.tension},{"density",units.density},{"pressure",units.pressure},{"force",units.force}}},
      {"parameters",ps},{"fluids",fs},{"tensions",ts},{"features",featuresJson},{"sketches",ss},{"angles",as},
      {"gravity",QJsonObject{{"enabled",gravity.enabled},{"magnitude",gravity.magnitude},{"direction",vec(gravity.direction)}}},
      {"mesh",QJsonObject{{"target_length",mesh.targetLength},{"order",mesh.order}}},
      {"study",QJsonObject{{"refinements",study.refinements},{"iterations",study.iterations},{"tolerance",study.tolerance}}}};
    if(study.convergenceIterations!=2000) {
        auto settings=out["study"].toObject();settings["convergence_iterations"]=study.convergenceIterations;out["study"]=settings;
    }
    if(study.conjugateGradient) {
        auto settings=out["study"].toObject();settings["conjugate_gradient"]=true;out["study"]=settings;
    }
    if(study.hessianInterleave) {
        auto settings=out["study"].toObject();settings["hessian_interleave"]=true;out["study"]=settings;
    }
    if(study.fixedScaleWindow) {
        auto settings=out["study"].toObject();settings["fixed_scale_window"]=true;out["study"]=settings;
    }
    if(study.solver!="gradient") {
        auto settings=out["study"].toObject();settings["solver"]=study.solver;out["study"]=settings;
    }
    // D-186/D-188: defaults add no keys to existing documents or design blocks.
    QJsonObject unitsJson = out["units"].toObject();
    if (units.system != "si")
        unitsJson["system"] = units.system;
    if (units.lengthScale != "1")
        unitsJson["length_scale"] = units.lengthScale;
    out["units"] = unitsJson;
    if (!gravity.bond.isEmpty()) {
        QJsonObject gravityJson = out["gravity"].toObject();
        gravityJson["bond"] = gravity.bond;
        out["gravity"] = gravityJson;
    }
    if(!acceleration.isDefault()) {
        const Acceleration defaults; QJsonObject a;
        const auto text=[&](const QString &key,const QString &value,const QString &fallback) { if(value!=fallback) a[key]=value; };
        text("model",acceleration.model,defaults.model); text("body",acceleration.body,defaults.body);
        text("mu",acceleration.mu,defaults.mu); text("body_radius",acceleration.bodyRadius,defaults.bodyRadius);
        text("altitude",acceleration.altitude,defaults.altitude); text("omega",acceleration.omega,defaults.omega);
        text("coefficient",acceleration.coefficient,defaults.coefficient); text("tidal",acceleration.tidal,defaults.tidal);
        const auto vector=[&](const QString &key,const Vec3Expr &value,const Vec3Expr &fallback) { if(vec(value)!=vec(fallback)) a[key]=vec(value); };
        vector("axis",acceleration.axis,defaults.axis); vector("normal",acceleration.normal,defaults.normal); vector("cm",acceleration.cm,defaults.cm);
        if(!acceleration.spin.isDefault()) {
            const auto &s=acceleration.spin;
            a["spin"]=QJsonObject{{"enabled",s.enabled},{"speed",s.speed},{"unit",s.unit},{"axis",vec(s.axis)},{"origin",vec(s.origin)}};
        }
        out["acceleration"]=a;
    }
    if(!regime.isDefault())out["regime"]=regime.toJson();
    if(!reportScales.isDefault()) {
        QJsonObject scales;scales["length"]=reportScales.length;
        if(!reportScales.label.isEmpty())scales["label"]=reportScales.label;
        out["report_scales"]=scales;
    }
    const SweepSettings defaults;
    QJsonObject sweepJson;
    if (sweep.body != defaults.body)
        sweepJson["body"] = sweep.body;
    if (sweep.variable != defaults.variable)
        sweepJson["variable"] = sweep.variable;
    if (sweep.from != defaults.from)
        sweepJson["from"] = sweep.from;
    if (sweep.to != defaults.to)
        sweepJson["to"] = sweep.to;
    if (sweep.step != defaults.step)
        sweepJson["step"] = sweep.step;
    if (!sweep.pushes.isEmpty()) {
        QJsonArray pushes;
        for (const auto &push : sweep.pushes)
            pushes.append(vec(push));
        sweepJson["pushes"] = pushes;
    }
    if (sweep.pushBond != defaults.pushBond)
        sweepJson["push_bond"] = sweep.pushBond;
    if (sweep.pushSteps != defaults.pushSteps)
        sweepJson["push_steps"] = sweep.pushSteps;
    if (sweep.maxIterations != defaults.maxIterations)
        sweepJson["max_iterations"] = sweep.maxIterations;
    if (sweep.tolerance != defaults.tolerance)
        sweepJson["tolerance"] = sweep.tolerance;
    if (!sweepJson.isEmpty())
        out["sweep"] = sweepJson;
    if(!planes.isEmpty()){
        QJsonArray array;
        for(const auto &p:planes)array.append(QJsonObject{{"id",p.id},{"name",p.name},{"base",p.base},{"offset",p.offset}});
        out["planes"]=array;
    }
    if(!axes.isEmpty()){
        QJsonArray array;
        for(const auto &a:axes)array.append(QJsonObject{{"id",a.id},{"name",a.name},{"point",vec(a.point)},{"direction",vec(a.direction)}});
        out["axes"]=array;
    }
    if (!references.isEmpty()) {
        QJsonArray array;
        for (const auto &r : references) {
            QJsonObject source{{"path", r.source.path}, {"sha256", r.source.sha256}, {"format", r.source.format}, {"units", r.source.units}};
            QJsonObject reference{{"id", r.id}, {"name", r.name}, {"source", source}, {"up", r.up}, {"scale", r.scale},
                {"origin", QJsonArray{r.origin.x, r.origin.y, r.origin.z}},
                {"rotation_axis", QJsonArray{r.rotationAxis.x, r.rotationAxis.y, r.rotationAxis.z}},
                {"rotation_degrees", r.rotationDegrees}, {"cache", r.cache}, {"hidden", r.hidden}};
            array.append(reference);
        }
        out["references"] = array;
    }
    return out;
}
std::optional<FluidDesign> FluidDesign::fromJson(const QJsonObject &o,QString *error) {
    if(error) error->clear();
    auto fail=[&](const QString &s)->std::optional<FluidDesign>{if(error)*error=s; return std::nullopt;};
    if(o["kind"].toString()!="evolver-fluid-design") return fail("Expected kind evolver-fluid-design");
    if(o["format_version"].toInt()>FormatVersion) return fail(QString("This design was made by a newer version (format %1)").arg(o["format_version"].toInt()));
    if(o["format_version"].toDouble()!=FormatVersion) return fail("Invalid format_version");
    for(const QString key:{"parameters","fluids","tensions","features","sketches","angles"}) {
        if(!o[key].isArray()) return fail("Malformed array: "+key);
        for(const auto &v:o[key].toArray()) if(!v.isObject()) return fail("Malformed array: "+key);
    }
    const QMap<QString,QStringList> required{{"parameters",{"id","name","expression"}},
      {"fluids",{"id","name","tension","density","source"}},{"tensions",{"a","b","tension"}},
      {"features",{"id","name","kind","role","fluid"}},{"sketches",{"id"}},
      {"angles",{"fluid","wall","degrees"}}};
    for(auto i=required.cbegin();i!=required.cend();++i)for(const auto &v:o[i.key()].toArray()) {
        const auto item=v.toObject();
        for(const auto &key:i.value())if(!item[key].isString())return fail("Malformed array: "+i.key()+" ("+key+")");
    }
    FluidDesign d; d.id=o["id"].toString(); d.name=o["name"].toString();
    auto un=o["units"].toObject();
    d.units={un["length"].toString("mm"),un["tension"].toString("mN/m"),un["density"].toString("kg/m^3"),un["pressure"].toString("Pa"),un["force"].toString("uN")};
    if (un.contains("system") && !un["system"].isString())
        return fail("Malformed units.system: expected a string");
    d.units.system = un["system"].toString("si");
    if (d.units.system != "si" && d.units.system != "dimensionless")
        return fail("Unknown units.system: " + d.units.system);
    d.units.lengthScale = un["length_scale"].toString("1");
    for(const auto &v:o["parameters"].toArray()) {auto p=v.toObject(); d.parameters.append({p["id"].toString(),p["name"].toString(),p["expression"].toString(),p["runtime"].toBool()});}
    for(const auto &v:o["fluids"].toArray()) {auto f=v.toObject(); d.fluids.append({f["id"].toString(),f["name"].toString(),f["tension"].toString(),f["density"].toString(),f["source"].toString(),f["ambient"].toBool()});}
    for(const auto &v:o["tensions"].toArray()) {auto t=v.toObject();d.tensions.append({t["a"].toString(),t["b"].toString(),t["tension"].toString()});}
    for(const auto &v:o["features"].toArray()) {
        auto f=v.toObject(); Feature x;
        const int k=kinds.indexOf(f["kind"].toString()),r=roles.indexOf(f["role"].toString());
        if(k<0||r<0) return fail("Malformed array: features (unknown kind or role)");
        x.id=f["id"].toString(); x.name=f["name"].toString(); x.kind=FeatureKind(k);x.role=Role(r);x.fluid=f["fluid"].toString();
        if(!f["dims"].isObject())return fail("Malformed array: features (dims)");
        auto dims=f["dims"].toObject();for(auto i=dims.begin();i!=dims.end();++i) {if(!i.value().isString())return fail("Malformed array: features (dims)");x.dims[i.key()]=i.value().toString();}
        if(f.contains("origin"))x.origin=readVec(f["origin"]);
        if(f.contains("rotation_axis"))x.rotationAxis=readVec(f["rotation_axis"]);
        x.rotationDegrees=f["rotation_degrees"].toString("0");
        x.sketch=f["sketch"].toString();x.distance=f["distance"].toString();x.symmetric=f["symmetric"].toBool();
        x.revolveDegrees=f["revolve_degrees"].toString("360");x.axisEntity=f["axis_entity"].toInt(-1);x.suppressed=f["suppressed"].toBool();
        x.axisRef=f["axis_ref"].toString();x.profileOpen=f["profile_open"].toBool();
        if (f.contains("fixed") && !f["fixed"].isBool())
            return fail("Malformed array: features (fixed)");
        x.fixed = f["fixed"].toBool();
        if (f.contains("wall_surface") && !f["wall_surface"].isString())
            return fail("Malformed array: features (wall_surface)");
        x.wallSurface = f["wall_surface"].toString("auto");
        if (!QStringList{"auto", "exact", "boundary", "levelset"}.contains(x.wallSurface))
            return fail("Malformed array: features (unknown wall_surface)");
        x.meshLength=f["mesh_length"].toString();x.gasModel=f["gas_model"].toString("fixed_volume");x.convex=f["convex"].toBool();x.variableOffset=f["variable_offset"].toString();
        if (const QString why = readFeatureExtras(f, &x); !why.isEmpty())
            return fail("Malformed array: features (" + x.name + ": " + why + ")");
        d.features.append(x);
    }
    for(const auto &v:o["sketches"].toArray()){
        QString why;auto object=v.toObject();
        // D-166: FM3 emitted the declared-line subset without entity IDs or
        // a constraints array. Migrate only that subset, retaining expressions.
        bool legacy=!object.contains("constraints")&&object["entities"].isArray()&&!object["entities"].toArray().isEmpty();
        for(auto entry:object["entities"].toArray()){auto line=entry.toObject();legacy&=line["kind"].toString()=="line"&&!line.contains("id");}
        if(legacy){Evaluator evaluator(d);QJsonArray points,entities,constraints;int eid=0,cid=0;
            if(!object["points"].isArray())return fail("Sketch: malformed points");
            for(auto entry:object["points"].toArray()){auto point=entry.toObject();QStringList xy;
                for(QString key:{"x","y"}){auto coordinate=point[key];QString expression=coordinate.isString()?coordinate.toString():coordinate.isDouble()?QString::number(coordinate.toDouble(),'g',17):QString();auto value=evaluator.value(expression,&why);if(!value)return fail("Sketch coordinate: "+why);point[key]=*value;xy.append(expression);}
                points.append(point);constraints.append(QJsonObject{{"id",cid++},{"kind","fixed"},{"refs",QJsonArray{point["id"]}},{"expression",xy.join(',')}});
            }
            for(auto entry:object["entities"].toArray()){auto line=entry.toObject();line["id"]=eid++;entities.append(line);}
            object["points"]=points;object["entities"]=entities;object["constraints"]=constraints;
            if(object["offset"].isDouble())object["offset"]=QString::number(object["offset"].toDouble(),'g',17);
            if(!object.contains("name"))object["name"]="Sketch";
        }
        auto s=Sketch::fromJson(object,&why);if(!s)return fail(why);d.sketches.append(*s);
    }
    for(const auto &v:o["angles"].toArray()){auto a=v.toObject();d.angles.append({a["fluid"].toString(),a["wall"].toString(),a["degrees"].toString()});}
    for(const QString key:{"planes","axes"})if(o.contains(key)){
        if(!o[key].isArray())return fail("Malformed array: "+key);
        for(const auto &v:o[key].toArray()){
            if(!v.isObject()||!v.toObject()["id"].isString())return fail("Malformed array: "+key);
        }
    }
    for(const auto &v:o["planes"].toArray()){
        auto p=v.toObject();
        const QString base=p["base"].toString("xy");
        if(base!="xy"&&base!="xz"&&base!="yz")return fail("Construction plane: unknown base "+base);
        d.planes.append({p["id"].toString(),p["name"].toString(),base,p["offset"].toString("0")});
    }
    for(const auto &v:o["axes"].toArray()){
        auto a=v.toObject();
        ConstructionAxis axis{a["id"].toString(),a["name"].toString(),{},{"0","0","1"}};
        if(a.contains("point"))axis.point=readVec(a["point"]);
        if(a.contains("direction"))axis.direction=readVec(a["direction"]);
        d.axes.append(axis);
    }
    if (o.contains("references")) {
        if (!o["references"].isArray())
            return fail("Malformed array: references");
        QSet<QString> referenceIds;
        for (const auto &v : o["references"].toArray()) {
            ReferenceBody r;
            if (const QString why = readReference(v, &r); !why.isEmpty())
                return fail("Malformed array: references (" + why + ")");
            if (referenceIds.contains(r.id))
                return fail("Malformed array: references (duplicate id " + r.id + ")");
            referenceIds.insert(r.id);
            d.references.append(r);
        }
    }
    auto g=o["gravity"].toObject();d.gravity.enabled=g["enabled"].toBool(true);d.gravity.magnitude=g["magnitude"].toString("9.80665");if(g.contains("direction"))d.gravity.direction=readVec(g["direction"]);
    d.gravity.bond = g["bond"].toString();
    if(o.contains("regime")) {
        if(!o["regime"].isObject())return fail("Malformed regime: expected object");
        QString why;auto settings=RegimeSettings::fromJson(o["regime"].toObject(),&why);if(!settings)return fail(why);d.regime=*settings;
    }
    if(o.contains("report_scales")) {
        const auto scales=o["report_scales"].toObject();
        if(!o["report_scales"].isObject()||!scales["length"].isString()||scales["length"].toString().isEmpty()||(scales.contains("label")&&!scales["label"].isString()))return fail("Malformed report_scales: expected length and optional label strings");
        d.reportScales={scales["length"].toString(),scales["label"].toString()};
    }
    if(o.contains("acceleration")) {
        if(!o["acceleration"].isObject()) return fail("Malformed acceleration: expected object");
        const auto a=o["acceleration"].toObject(); auto &out=d.acceleration;
        QMap<QString,QString*> fields{{"model",&out.model},{"body",&out.body},{"mu",&out.mu},{"body_radius",&out.bodyRadius},{"altitude",&out.altitude},{"omega",&out.omega},{"coefficient",&out.coefficient},{"tidal",&out.tidal}};
        for(auto it=fields.begin();it!=fields.end();++it) if(a.contains(it.key())) {
            if(!a[it.key()].isString()) return fail("Acceleration expression must be a string: "+it.key());
            *it.value()=a[it.key()].toString();
        }
        if(!QStringList{"","off","uniform","gradient","both"}.contains(out.model) || !QStringList{"Earth","Moon","Mars","custom"}.contains(out.body) ||
          !QStringList{"hydrostatic","published"}.contains(out.coefficient) || !QStringList{"radial","full"}.contains(out.tidal)) return fail("Unknown acceleration enum value");
        for(const auto &entry:QVector<QPair<QString,Vec3Expr*>>{{"axis",&out.axis},{"normal",&out.normal},{"cm",&out.cm}}) if(a.contains(entry.first)) {
            const auto v=a[entry.first].toObject();
            if(!a[entry.first].isObject() || v.size()!=3 || !v["x"].isString() || !v["y"].isString() || !v["z"].isString()) return fail("Malformed acceleration vector: "+entry.first);
            *entry.second=readVec(v);
        }
        if(a.contains("spin")) {
            const auto s=a["spin"].toObject();
            const auto vector=[](const QJsonValue &j){const auto v=j.toObject();return j.isObject()&&v.size()==3&&v["x"].isString()&&v["y"].isString()&&v["z"].isString();};
            if(!a["spin"].isObject() || !s["enabled"].isBool() || !s["speed"].isString() || !QStringList{"rad/s","rpm","deg/s"}.contains(s["unit"].toString()) || !vector(s["axis"]) || !vector(s["origin"]))
                return fail("Malformed acceleration spin: expected enabled, speed, unit (rad/s, rpm or deg/s), axis and origin");
            out.spin={s["enabled"].toBool(),s["speed"].toString(),s["unit"].toString(),readVec(s["axis"]),readVec(s["origin"])};
        }
    }
    auto m=o["mesh"].toObject();d.mesh={m["target_length"].toString("0.25"),m["order"].toString("linear")};
    auto s=o["study"].toObject();d.study={s["refinements"].toInt(3),s["iterations"].toInt(20),s["tolerance"].toString("1e-7")};
    if(s.contains("convergence_iterations")) {
        const auto value=s["convergence_iterations"];const double n=value.toDouble(-1);
        if(!value.isDouble()||!std::isfinite(n)||std::floor(n)!=n||n<1||n>1000000)
            return fail("study convergence_iterations must be an integer in 1..1000000");
        d.study.convergenceIterations=static_cast<int>(n);
    }
    if(s.contains("conjugate_gradient")) {
        if(!s["conjugate_gradient"].isBool())return fail("study conjugate_gradient must be a boolean");
        d.study.conjugateGradient=s["conjugate_gradient"].toBool();
    }
    if(s.contains("hessian_interleave")) {
        if(!s["hessian_interleave"].isBool())return fail("study hessian_interleave must be a boolean");
        d.study.hessianInterleave=s["hessian_interleave"].toBool();
    }
    if(d.study.hessianInterleave&&d.study.conjugateGradient)
        return fail("study hessian_interleave cannot be combined with conjugate_gradient");
    if(s.contains("fixed_scale_window")) {
        if(!s["fixed_scale_window"].isBool())return fail("study fixed_scale_window must be a boolean");
        d.study.fixedScaleWindow=s["fixed_scale_window"].toBool();
    }
    if(d.study.fixedScaleWindow&&(d.study.conjugateGradient||d.study.hessianInterleave))
        return fail("study fixed_scale_window cannot be combined with conjugate_gradient or hessian_interleave");
    if(s.contains("solver")) {
        if(!s["solver"].isString())return fail("study solver must be gradient or newton");
        d.study.solver=s["solver"].toString();
    }
    if(const auto conflict=solverConflict(d.study);!conflict.isEmpty())return fail(conflict);
    if (o.contains("sweep") && !o["sweep"].isObject())
        return fail("Malformed sweep: expected an object");
    const auto sweepJson = o["sweep"].toObject();
    d.sweep.body = sweepJson["body"].toString();
    d.sweep.variable = sweepJson["variable"].toString("fill");
    d.sweep.from = sweepJson["from"].toString("0.8");
    d.sweep.to = sweepJson["to"].toString("0.2");
    d.sweep.step = sweepJson["step"].toString("0.05");
    d.sweep.pushBond = sweepJson["push_bond"].toString("1");
    if (sweepJson.contains("push_steps")) {
        const auto steps = sweepJson["push_steps"];
        const double value = steps.toDouble(-1);
        if (!steps.isDouble() || !std::isfinite(value) || value < 1 || value > 1000000 || std::floor(value) != value)
            return fail("Malformed sweep.push_steps: expected an integer in 1..1000000");
        d.sweep.pushSteps = int(value);
    }
    d.sweep.maxIterations = sweepJson["max_iterations"].toInt(600);
    d.sweep.tolerance = sweepJson["tolerance"].toString("1e-7");
    if (sweepJson.contains("pushes") && !sweepJson["pushes"].isArray())
        return fail("Malformed sweep.pushes: expected an array");
    for (const auto &push : sweepJson["pushes"].toArray()) {
        if (!push.isObject())
            return fail("Malformed sweep.pushes: expected vector objects");
        const auto pushJson = push.toObject();
        for (const QString key : {"x", "y", "z"}) {
            if (!pushJson[key].isString())
                return fail("Malformed sweep.pushes: expected expression strings");
        }
        d.sweep.pushes.append(readVec(push));
    }
    return d;
}
QByteArray FluidDesign::serialize() const {return QJsonDocument(toJson()).toJson(QJsonDocument::Indented);}
QString FluidDesign::sha256Hex() const {return QString::fromLatin1(QCryptographicHash::hash(serialize(),QCryptographicHash::Sha256).toHex());}
const FluidSpec *FluidDesign::fluid(const Id &v) const {for(const auto &f:fluids)if(f.id==v)return &f;return nullptr;}
const Feature *FluidDesign::feature(const Id &v) const {for(const auto &f:features)if(f.id==v)return &f;return nullptr;}
const ReferenceBody *FluidDesign::reference(const Id &v) const {for(const auto &r:references)if(r.id==v)return &r;return nullptr;}
const FluidSpec *FluidDesign::ambient() const {for(const auto &f:fluids)if(f.ambient)return &f;return nullptr;}
}
