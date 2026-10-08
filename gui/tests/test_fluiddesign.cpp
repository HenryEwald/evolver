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
UNIT_SUITE(constructionJson)
{
    FluidDesign d = FluidDesign::empty();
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
