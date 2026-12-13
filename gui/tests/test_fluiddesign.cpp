#include "fluid/studytransaction.h"
#include "unit.h"
#include "sidesignfixture.h"
#include "fluid/fluiddesign.h"
#include "fluid/datafiledoc.h"
#include <QJsonArray>
#include <QJsonDocument>
#include <QDir>
#include <QFile>
using namespace Fluid;
UNIT_SUITE(studyWindowJson) {
    auto d=siDesignFixture();QString error;
    u.check(!d.study.fixedScaleWindow&&!d.toJson()["study"].toObject().contains("fixed_scale_window"),"F1 default is off and omitted");
    d.study.fixedScaleWindow=true;const auto back=FluidDesign::fromJson(d.toJson(),&error);
    u.check(back&&back->study.fixedScaleWindow&&back->serialize()==d.serialize(),"F1 round trips exactly");
    auto json=d.toJson();auto settings=json["study"].toObject();settings["fixed_scale_window"]=false;json["study"]=settings;
    const auto off=FluidDesign::fromJson(json,&error);u.check(off&&!off->study.fixedScaleWindow&&!off->toJson()["study"].toObject().contains("fixed_scale_window"),"explicit false restores omitted default");
    for(const auto &bad:QVector<QJsonValue>{0,1,"true",QJsonValue::Null,QJsonArray{},QJsonObject{}}) {
        json=d.toJson();settings=json["study"].toObject();settings["fixed_scale_window"]=bad;json["study"]=settings;
        u.check(!FluidDesign::fromJson(json,&error)&&error=="study fixed_scale_window must be a boolean","F1 rejects nonboolean values");
    }
    for(int which=0;which<2;++which) {
        auto conflict=d;conflict.study.conjugateGradient=which==0;conflict.study.hessianInterleave=which==1;
        u.check(!FluidDesign::fromJson(conflict.toJson(),&error)&&error.contains("fixed_scale_window cannot be combined"),"F1 refuses either alternative solver on read");
    }
}
UNIT_SUITE(studyHessianJson)
{
    auto d=siDesignFixture();QString error;
    u.check(!d.study.hessianInterleave&&!d.toJson()["study"].toObject().contains("hessian_interleave"),"H1 is off and omitted by default");
    d.study.hessianInterleave=true;const auto enabled=FluidDesign::fromJson(d.toJson(),&error);
    u.check(enabled&&enabled->study.hessianInterleave&&enabled->serialize()==d.serialize(),"H1 true round trips byte-identically");
    auto json=d.toJson();auto settings=json["study"].toObject();settings["hessian_interleave"]=false;json["study"]=settings;
    const auto disabled=FluidDesign::fromJson(json,&error);
    u.check(disabled&&!disabled->study.hessianInterleave&&!disabled->toJson()["study"].toObject().contains("hessian_interleave"),"explicit H1 false returns to omitted default");
    for(const auto &bad:QVector<QJsonValue>{0,1,"true",QJsonValue::Null,QJsonArray{},QJsonObject{}}) {
        auto invalid=d.toJson();auto study=invalid["study"].toObject();study["hessian_interleave"]=bad;invalid["study"]=study;
        u.check(!FluidDesign::fromJson(invalid,&error)&&error=="study hessian_interleave must be a boolean","nonboolean H1 refused on load");
    }
    d.study.conjugateGradient=true;
    u.check(!FluidDesign::fromJson(d.toJson(),&error)&&error=="study hessian_interleave cannot be combined with conjugate_gradient","H1 plus conjugate gradients refused on load");
    d.study.hessianInterleave=false;
    const auto cg=FluidDesign::fromJson(d.toJson(),&error);
    u.check(cg&&cg->study.conjugateGradient&&!cg->study.hessianInterleave,"existing conjugate option remains independently usable");
}
UNIT_SUITE(fluidDesignJson)
{
    FluidDesign d = siDesignFixture();
    u.check(d.ambient() && d.ambient()->name == "Air", "empty design has an Air ambient");
    Feature plate; plate.id = Authoring::newAuthorId(); plate.name = "Plate"; plate.kind = FeatureKind::Plate;
    plate.role = Role::Wall; plate.dims = {{"width", "10"}, {"depth", "10"}, {"thickness", "1"}};
    plate.origin = {"0", "0", "-1"};
    d.features.append(plate);
    const StudyRequest request(d);
    const auto changed=setSuppressed(d,plate.id,true);
    u.check(changed && changed->feature(plate.id)->suppressed && !d.feature(plate.id)->suppressed,
            "suppression edits only the returned document");
    u.check(!setSuppressed(d,"missing",true),"stale selection refused");
    u.check(request.matches(d) && !request.matches(d,{true}) && changed && !request.matches(*changed),
            "study identity includes document and closed-wall option");

    QString error;
    const auto back = FluidDesign::fromJson(d.toJson(), &error);
    u.check(back.has_value() && error.isEmpty(), "round trip parses");
    u.check(back && back->serialize() == d.serialize(), "round trip is byte-identical");
    u.check(!d.study.conjugateGradient&&!d.toJson()["study"].toObject().contains("conjugate_gradient"),"default conjugate approach adds no JSON key");
    auto approach=d;approach.study.conjugateGradient=true;
    const auto approachBack=FluidDesign::fromJson(approach.toJson(),&error);
    u.check(approachBack&&approachBack->study.conjugateGradient&&approachBack->serialize()==approach.serialize(),"conjugate approach true round trips");
    auto disabled=d.toJson();auto settings=disabled["study"].toObject();settings["conjugate_gradient"]=false;disabled["study"]=settings;
    const auto disabledBack=FluidDesign::fromJson(disabled,&error);
    u.check(disabledBack&&!disabledBack->study.conjugateGradient&&!disabledBack->toJson()["study"].toObject().contains("conjugate_gradient"),"explicit false returns to omitted default");
    for(const auto &bad:QVector<QJsonValue>{0,1,"true",QJsonValue::Null,QJsonArray{},QJsonObject{}}) {
        auto invalid=d.toJson();auto study=invalid["study"].toObject();study["conjugate_gradient"]=bad;invalid["study"]=study;
        u.check(!FluidDesign::fromJson(invalid,&error)&&error=="study conjugate_gradient must be a boolean","nonboolean conjugate approach refused");
    }
    u.check(!d.toJson()["study"].toObject().contains("convergence_iterations") && d.study.convergenceIterations==2000,"default convergence cap adds no JSON key");
    auto longer=d;longer.study.convergenceIterations=10000;
    auto longerBack=FluidDesign::fromJson(longer.toJson(),&error);
    u.check(longerBack && longerBack->study.convergenceIterations==10000 && longerBack->serialize()==longer.serialize(),"nondefault convergence cap round trips");
    for(const auto &bad:QVector<QJsonValue>{0,-1,1.5,1000001,"10000",QJsonValue::Null}) {
        auto invalid=d.toJson();auto settings=invalid["study"].toObject();settings["convergence_iterations"]=bad;invalid["study"]=settings;
        u.check(!FluidDesign::fromJson(invalid,&error) && error.contains("convergence_iterations"),"invalid convergence cap rejected on file load");
    }
    u.check(d.toJson().value("kind").toString() == "evolver-fluid-design", "kind key");
    u.check(d.toJson().value("format_version").toInt() == 1, "format version 1");
    QJsonObject future = d.toJson(); future["format_version"] = 2;
    u.check(!FluidDesign::fromJson(future, &error) && error.contains("newer version"), "future format refused");
    QJsonObject wrong = d.toJson(); wrong["kind"] = "evolver-gui-workspace";
    u.check(!FluidDesign::fromJson(wrong, &error), "other kinds refused");
    u.check(d.sha256Hex().size() == 64, "sha256 hex");
    for(const QString key:{"parameters","fluids","tensions","features","sketches","angles"}) {
        auto malformed=d.toJson();malformed[key]=QJsonArray{QJsonObject{}};
        u.check(!FluidDesign::fromJson(malformed,&error)&&error.contains(key),"malformed array item names "+key);
    }
}
UNIT_SUITE(constructionJson)
{
    FluidDesign d = siDesignFixture();
    Feature box; box.id = Authoring::newAuthorId(); box.name = "Box"; box.dims = {{"width", "1"}, {"depth", "1"}, {"height", "1"}};
    d.features.append(box);
    Sketch s; s.id = Authoring::newAuthorId(); s.name = "S";
    d.sketches.append(s);
    const QByteArray plain = d.serialize();
    const QJsonObject plainJson = d.toJson();
    u.check(!plainJson.contains("planes") && !plainJson.contains("axes"), "no planes or axes keys when empty");
    u.check(!plainJson["sketches"].toArray()[0].toObject().contains("plane_ref"), "no plane_ref when unset");
    const QJsonObject feature = plainJson["features"].toArray()[0].toObject();
    u.check(!feature.contains("axis_ref") && !feature.contains("profile_open"), "no axis_ref or profile_open by default");
    QString error;
    const auto back = FluidDesign::fromJson(plainJson, &error);
    u.check(back && back->serialize() == plain && back->planes.isEmpty() && back->axes.isEmpty(), "document without the new keys reads and writes the same bytes");
    ConstructionPlane plane{Authoring::newAuthorId(), "Mid", "xz", "2*h"};
    ConstructionAxis axis{Authoring::newAuthorId(), "Spin", {"1", "0", "0"}, {"0", "1", "0"}};
    d.planes = {plane};
    d.axes = {axis};
    d.sketches[0].planeRef = plane.id;
    d.features[0].axisRef = axis.id;
    d.features[0].profileOpen = true;
    const auto round = FluidDesign::fromJson(d.toJson(), &error);
    u.check(round && round->serialize() == d.serialize(), "construction document round trip is byte-identical");
    u.check(round && round->planes.size() == 1 && round->planes[0].base == "xz" && round->planes[0].offset == "2*h", "plane fields read back");
    u.check(round && round->axes.size() == 1 && round->axes[0].direction.y == "1" && round->axes[0].point.x == "1", "axis fields read back");
    u.check(round && round->sketches[0].planeRef == plane.id && round->features[0].axisRef == axis.id && round->features[0].profileOpen, "references read back");
    auto bad = d.toJson();
    QJsonArray planes = bad["planes"].toArray();
    QJsonObject first = planes[0].toObject();
    first["base"] = "uv";
    planes[0] = first;
    bad["planes"] = planes;
    u.check(!FluidDesign::fromJson(bad, &error) && error.contains("base"), "unknown plane base refused");
}
UNIT_SUITE(tankDocumentJson)
{
    // Captured from the pre-PT document writer with only random IDs fixed.
    const QByteArray emptyBefore = R"json({
    "angles": [
    ],
    "features": [
    ],
    "fluids": [
        {
            "ambient": true,
            "density": "1.204",
            "id": "ambient-air",
            "name": "Air",
            "source": "CRC Handbook of Chemistry and Physics",
            "tension": "0"
        },
        {
            "ambient": false,
            "density": "998.21",
            "id": "liquid-water",
            "name": "Water",
            "source": "CRC Handbook of Chemistry and Physics, 84th ed., Properties of Water, p. 6-3",
            "tension": "72.75"
        }
    ],
    "format_version": 1,
    "gravity": {
        "direction": {
            "x": "0",
            "y": "0",
            "z": "-1"
        },
        "enabled": true,
        "magnitude": "9.80665"
    },
    "id": "empty-design",
    "kind": "evolver-fluid-design",
    "mesh": {
        "order": "linear",
        "target_length": "0.25"
    },
    "name": "Untitled design",
    "parameters": [
    ],
    "sketches": [
    ],
    "study": {
        "iterations": 20,
        "refinements": 3,
        "tolerance": "1e-7"
    },
    "tensions": [
    ],
    "units": {
        "density": "kg/m^3",
        "force": "uN",
        "length": "mm",
        "pressure": "Pa",
        "tension": "mN/m"
    }
}
)json";
    auto empty = siDesignFixture();
    empty.id = "empty-design";
    empty.fluids[0].id = "ambient-air";
    empty.fluids[1].id = "liquid-water";
    u.check(empty.serialize() == emptyBefore, "empty design retains fixed prechange bytes");
    const auto emptyJson = empty.toJson();
    u.check(!emptyJson["units"].toObject().contains("system"), "default SI system is omitted");
    u.check(!emptyJson["units"].toObject().contains("length_scale"), "default length scale is omitted");
    u.check(!emptyJson["gravity"].toObject().contains("bond"), "unset Bond is omitted");
    u.check(!emptyJson.contains("sweep"), "default sweep is omitted");
    QString error;
    const auto emptyBack = FluidDesign::fromJson(QJsonDocument::fromJson(emptyBefore).object(), &error);
    u.check(emptyBack && emptyBack->serialize() == emptyBefore, "prechange empty fixture reads without new keys");
    u.check(emptyBack && emptyBack->units.system == "si" && emptyBack->units.lengthScale == "1"
            && emptyBack->gravity.bond.isEmpty(), "absent units and Bond keys retain defaults");
    u.check(emptyBack && emptyBack->sweep.variable == "fill" && emptyBack->sweep.from == "0.8"
            && emptyBack->sweep.to == "0.2" && emptyBack->sweep.step == "0.05"
            && emptyBack->sweep.pushBond == "1" && emptyBack->sweep.maxIterations == 600
            && emptyBack->sweep.tolerance == "1e-7" && emptyBack->sweep.pushes.isEmpty(),
            "absent sweep retains all defaults");
    const Units aggregate{"m", "N/m", "kg/m^3", "Pa", "N"};
    u.check(aggregate.system == "si" && aggregate.lengthScale == "1", "legacy Units aggregate retains appended defaults");
    u.check(int(Role::Obstacle) == 8 && int(FeatureKind::DomedTank) == 11, "new enums append to existing values");

    // Read actual resource metadata, preserving its IDs rather than loadTemplate's fresh ID.
    // Git checks out CRLF here; the unchanged Qt JSON writer emits repository LF bytes.
    const QDir templates(":/fluid/templates");
    const auto names = templates.entryList({"*.fe", "*.evfd"}, QDir::Files, QDir::Name);
    u.check(names.size() == 17, "all seventeen actual template documents are present");
    for (const auto &name : names) {
        QFile file(templates.filePath(name));
        u.check(file.open(QIODevice::ReadOnly), name + " template bytes open");
        const auto bytes = file.readAll().replace("\r\n", "\n");
        QByteArray metadata = bytes;
        if (name.endsWith(".fe")) {
            const QByteArray marker = "/* evolver-design 1\n";
            const auto begin = bytes.lastIndexOf(marker);
            const auto end = bytes.indexOf("*/", begin);
            u.check(begin >= 0 && end > begin, name + " has original design metadata");
            if (begin < 0 || end <= begin)
                continue;
            metadata = bytes.mid(begin + marker.size(), end - begin - marker.size());
        }
        const auto doc = QJsonDocument::fromJson(metadata);
        const auto back = FluidDesign::fromJson(doc.object(), &error);
        u.check(back && error.isEmpty(), name + " original metadata parses: " + error);
        u.check(back && back->serialize() == metadata, name + " retains original metadata bytes and IDs");
        if (name.endsWith(".fe")) {
            const auto imported = readDesignFile(bytes);
            u.check(imported.design && imported.design->serialize() == metadata,
                    name + " real datafile import retains metadata bytes");
        }
    }
    const QDir oldTemplates(":/old-templates");
    const auto oldNames = oldTemplates.entryList({"*.evfd"}, QDir::Files, QDir::Name);
    u.check(oldNames.size() == 12, "all twelve historical JSON templates are present");
    for (const auto &name : oldNames) {
        QFile file(oldTemplates.filePath(name));
        u.check(file.open(QIODevice::ReadOnly), name + " historical bytes open");
        const auto bytes = file.readAll().replace("\r\n", "\n");
        const auto back = FluidDesign::fromJson(QJsonDocument::fromJson(bytes).object(), &error);
        u.check(back && back->serialize() == bytes, name + " historical JSON round-trips byte for byte");
    }

    FluidDesign d = empty;
    d.units.system = "dimensionless";
    d.units.lengthScale = "RD";
    d.gravity.bond = "0.3*scale";
    Feature tank;
    tank.id = "tank";
    tank.kind = FeatureKind::DomedTank;
    tank.role = Role::Wall;
    tank.dims = {{"radius", "RD"}, {"length", "1.2*RD"}, {"low_aspect", "0.5"},
                 {"high_aspect", "1"}, {"wall", "0.03"}};
    Feature obstacle;
    obstacle.id = "vane";
    obstacle.kind = FeatureKind::Plate;
    obstacle.role = Role::Obstacle;
    obstacle.dims = {{"half_thickness", "0.03*L"}, {"copies", "4"},
                     {"copy_axis_point", "cx,cy,cz"}, {"copy_axis_dir", "0,1,0"}};
    d.features = {tank, obstacle};
    d.sweep.body = "bubble";
    d.sweep.variable = "bond_water";
    d.sweep.from = "0.1";
    d.sweep.to = "0.9";
    d.sweep.step = "0.1";
    d.sweep.pushes = {{"1", "0", "0"}, {"0", "-1", "0"}};
    d.sweep.pushBond = "2*Bo";
    d.sweep.maxIterations = 1234;
    d.sweep.tolerance = "2e-8";
    const auto json = d.toJson();
    const auto features = json["features"].toArray();
    u.check(features[0].toObject()["kind"] == "domed_tank", "DomedTank JSON name");
    u.check(features[1].toObject()["role"] == "obstacle", "Obstacle JSON name");
    u.check(json["units"].toObject()["system"] == "dimensionless"
            && json["units"].toObject()["length_scale"] == "RD", "dimensionless unit keys use specified names");
    u.check(json["gravity"].toObject()["bond"] == "0.3*scale", "gravity Bond expression is written");
    u.check(json["sweep"].toObject().size() == 9, "all nondefault sweep fields are written");
    const auto back = FluidDesign::fromJson(json, &error);
    u.check(back && back->serialize() == d.serialize(), "all new document keys round-trip byte for byte");
    u.check(back && back->features[0].dims == tank.dims && back->features[1].dims == obstacle.dims,
            "tank and obstacle expressions retain every dimension");
    u.check(back && back->sweep.pushes.size() == 2 && back->sweep.pushes[1].y == "-1"
            && back->sweep.maxIterations == 1234, "push vectors and iteration limit read back");

    auto bad = json;
    auto units = bad["units"].toObject();
    units["system"] = "furlongs";
    bad["units"] = units;
    u.check(!FluidDesign::fromJson(bad, &error) && error.contains("furlongs"), "unknown units system error names its value");
    units["system"] = 1;
    bad["units"] = units;
    u.check(!FluidDesign::fromJson(bad, &error) && error.contains("units.system"), "nonstring units system is refused");
    bad = json;
    bad["sweep"] = QJsonArray{};
    u.check(!FluidDesign::fromJson(bad, &error) && error.contains("sweep"), "nonobject sweep is refused");
    auto sweep = json["sweep"].toObject();
    sweep["pushes"] = QJsonArray{QJsonObject{{"x", "1"}, {"y", 0}, {"z", "0"}}};
    bad["sweep"] = sweep;
    u.check(!FluidDesign::fromJson(bad, &error) && error.contains("pushes"), "nonexpression push coordinate is refused");

    d.sweep = {};
    d.sweep.body = "bubble";
    u.check(d.toJson()["sweep"].toObject() == QJsonObject{{"body", "bubble"}}, "partial sweep writes only its nondefault body");
    const auto partial = FluidDesign::fromJson(d.toJson(), &error);
    u.check(partial && partial->sweep.step == "0.05" && partial->sweep.maxIterations == 600,
            "partial sweep fills omitted fields from defaults");
    for (const QString system : {"si", "dimensionless"}) {
        d.units.system = system;
        d.features[1].dims = {{"half_thickness", system == "si" ? "0.5" : "0.02*L"},
                             {"copies", "1"}, {"copy_axis_point", "0,0,0"}, {"copy_axis_dir", "0,0,1"}};
        const auto defaultJson = d.toJson();
        u.check(defaultJson["features"].toArray()[1].toObject()["dims"].toObject().isEmpty(),
                system + " obstacle dimension defaults are omitted");
        const auto defaultsBack = FluidDesign::fromJson(defaultJson, &error);
        u.check(defaultsBack && defaultsBack->serialize() == d.serialize(), system + " omitted obstacle defaults round-trip");
    }
}

UNIT_SUITE(fluidNewDesignDefaults)
{
    const auto d=FluidDesign::empty();
    u.check(d.units.system=="dimensionless" && d.gravity.bond=="0","new design starts dimensionless at Bond zero");
    const auto json=d.toJson();
    u.check(json.value("units").toObject().value("system")=="dimensionless" && json.value("gravity").toObject().value("bond")=="0","new default is explicit in saved documents");
    QString why; const auto back=FluidDesign::fromJson(json,&why);
    u.check(back && why.isEmpty() && back->serialize()==d.serialize(),"new default round trip preserves document bytes");
}
