#include "unit.h"
#include "fluid/fluiddesign.h"
#include <QJsonArray>
using namespace Fluid;
UNIT_SUITE(fluidDesignJson)
{
    FluidDesign d = FluidDesign::empty();
    u.check(d.ambient() && d.ambient()->name == "Air", "empty design has an Air ambient");
    Feature plate; plate.id = Authoring::newAuthorId(); plate.name = "Plate"; plate.kind = FeatureKind::Plate;
    plate.role = Role::Wall; plate.dims = {{"width", "10"}, {"depth", "10"}, {"thickness", "1"}};
    plate.origin = {"0", "0", "-1"};
    d.features.append(plate);
    QString error;
    const auto back = FluidDesign::fromJson(d.toJson(), &error);
    u.check(back.has_value() && error.isEmpty(), "round trip parses");
    u.check(back && back->serialize() == d.serialize(), "round trip is byte-identical");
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
