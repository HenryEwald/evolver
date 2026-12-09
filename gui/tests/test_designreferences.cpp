// D-259 Task 1: the design model keys for CAD references, Patch features,
// design operations and sketch sources. Every key is additive and written
// only when non-default, so a design without them keeps its exact bytes.
#include "unit.h"
#include "sidesignfixture.h"
#include "fluid/fluiddesign.h"
#include "fluid/templates.h"
#include "fluid/datafiledoc.h"
#include "fluid/datafilescene.h"
#include "fluid/designchecks.h"
#include <algorithm>
#include <QCryptographicHash>
#include <QJsonArray>
#include <QJsonDocument>
using namespace Fluid;
namespace {
FluidDesign withEveryKey()
{
    auto d = siDesignFixture();
    ReferenceBody r;
    r.id = "11111111-2222-3333-4444-555555555555";
    r.name = "vessel.stl";
    r.source = {"parts/vessel.stl", QString(64, 'a'), "stl", "mm"};
    r.up = "+y"; r.scale = "0.5"; r.origin = {"1", "2", "3"};
    r.rotationAxis = {"1", "0", "0"}; r.rotationDegrees = "90";
    r.cache = "design.refs/11111111-2222-3333-4444-555555555555.evref"; r.hidden = true;
    d.references.append(r);
    Feature port;
    port.id = "99999999-0000-0000-0000-000000000000";
    port.name = "Port";
    port.kind = FeatureKind::Extrude;
    port.role = Role::Wall;
    port.distance = "20";
    d.features.append(port);
    Feature patch;
    patch.id = "aaaaaaaa-bbbb-cccc-dddd-eeeeeeeeeeee";
    patch.name = "Shell";
    patch.kind = FeatureKind::Patch;
    patch.role = Role::Wall;
    patch.dims = {{"surface", "cylinder"}, {"px", "0"}, {"py", "0"}, {"pz", "0"}, {"ax", "0"}, {"ay", "0"}, {"az", "1"}, {"radius", "60"}};
    patch.loops = {PatchLoop{{{"60", "0", "0"}, {"-60", "0", "0"}, {"-60", "0", "186"}, {"60", "0", "186"}}, {1, 0, 1, 0}},
                   PatchLoop{{{"60", "0", "90"}, {"59", "10", "90"}}, {0, 0}}};
    patch.link = {r.id, "3", "radius"};
    d.features.append(patch);
    {
        auto &f = d.features.first();
        f.operation = "cut";
        f.targets = {patch.id};
        f.rim = "pinned";
        f.extentTo = patch.id + "#0";
    }
    if (!d.sketches.isEmpty())
        d.sketches.first().source = {r.id, "section", "xz"};
    else {
        Sketch s;
        s.id = "cccccccc-0000-0000-0000-000000000000";
        s.name = "Section";
        s.source = {r.id, "section", "xz"};
        d.sketches.append(s);
    }
    return d;
}
QString loadError(QJsonObject json)
{
    QString why;
    FluidDesign::fromJson(json, &why);
    return why;
}
QJsonObject editFeature(QJsonObject json, int index, const QString &key, const QJsonValue &value)
{
    auto features = json["features"].toArray();
    auto f = features[index].toObject();
    f[key] = value;
    features[index] = f;
    json["features"] = features;
    return json;
}
}

UNIT_SUITE(designReferencesRoundTrip)
{
    const auto d = withEveryKey();
    QString why;
    const auto back = FluidDesign::fromJson(d.toJson(), &why);
    u.check(back.has_value(), "every D-259 key loads: " + why);
    if (!back)
        return;
    u.check(back->serialize() == d.serialize(), "every D-259 key round trips to the same bytes");
    u.check(back->references.size() == 1, "one reference");
    const auto *r = back->reference("11111111-2222-3333-4444-555555555555");
    u.check(r && r->source.path == "parts/vessel.stl" && r->source.format == "stl" && r->source.units == "mm"
                && r->up == "+y" && r->scale == "0.5" && r->origin.z == "3" && r->rotationAxis.x == "1"
                && r->rotationDegrees == "90" && r->hidden && r->cache.endsWith(".evref"),
            "reference fields survive");
    u.check(back->reference("missing") == nullptr, "reference() returns null for an unknown id");
    const auto *p = back->feature("aaaaaaaa-bbbb-cccc-dddd-eeeeeeeeeeee");
    u.check(p && p->kind == FeatureKind::Patch && p->dims.value("surface") == "cylinder", "patch kind and surface survive");
    u.check(p && p->loops.size() == 2 && p->loops[0].points.size() == 4 && p->loops[0].kinds == QVector<int>{1, 0, 1, 0}
                && p->loops[1].points[1].y == "10",
            "patch loops survive with inner loop and segment kinds");
    u.check(p && p->link.reference == "11111111-2222-3333-4444-555555555555" && p->link.face == "3" && p->link.key == "radius",
            "link survives");
    const auto &f = back->features.first();
    u.check(f.operation == "cut" && f.targets.size() == 1 && f.rim == "pinned" && f.extentTo.endsWith("#0"),
            "operation, targets, rim and extent_to survive");
    u.check(back->sketches.first().source.kind == "section" && back->sketches.first().source.plane == "xz"
                && back->sketches.first().source.reference == "11111111-2222-3333-4444-555555555555",
            "sketch source survives");
    const auto json = d.toJson();
    u.check(json["features"].toArray().last().toObject()["kind"].toString() == "patch", "Patch is written as kind patch");
}

UNIT_SUITE(designReferencesDefaultsKeepBytes)
{
    // The fixture and a template: no D-259 key appears and the bytes are unchanged
    // by a load and save.
    QVector<QPair<QString, FluidDesign>> designs{{"SI fixture", siDesignFixture()}};
    QString why;
    for (const QString resource : {":/old-templates/01-sessile-drop.evfd", ":/old-templates/09-tank-ring.evfd"}) {
        const auto t = loadTemplate(resource, &why);
        u.check(t.has_value(), resource + " loads: " + why);
        if (t)
            designs.append({resource, *t});
    }
    for (const auto &[name, d] : designs) {
        const QByteArray bytes = d.serialize();
        const auto back = FluidDesign::fromJson(d.toJson(), &why);
        u.check(back && back->serialize() == bytes, name + ": load and save keeps the bytes");
        const auto json = d.toJson();
        u.check(!json.contains("references"), name + ": no references key");
        bool clean = true;
        for (const auto &v : json["features"].toArray())
            for (const QString key : {"loops", "operation", "targets", "rim", "extent_to", "link"})
                clean &= !v.toObject().contains(key);
        u.check(clean, name + ": no D-259 feature key");
        bool sketchesClean = true;
        for (const auto &v : json["sketches"].toArray())
            sketchesClean &= !v.toObject().contains("source");
        u.check(sketchesClean, name + ": no sketch source key");
    }
    // Explicit defaults read back to the omitted form.
    auto d = siDesignFixture();
    Feature wall;
    wall.id = "99999999-0000-0000-0000-000000000001";
    wall.name = "Wall";
    wall.kind = FeatureKind::Cylinder;
    wall.role = Role::Wall;
    d.features.append(wall);
    auto json = editFeature(d.toJson(), 0, "operation", "new");
    json = editFeature(json, 0, "rim", "seal");
    json = editFeature(json, 0, "targets", QJsonArray{});
    json["references"] = QJsonArray{};
    const auto back = FluidDesign::fromJson(json, &why);
    u.check(back && back->serialize() == d.serialize(), "explicit default values return to the omitted bytes");
}

UNIT_SUITE(designReferencesRejectsBadValues)
{
    const auto d = withEveryKey();
    const QJsonObject good = d.toJson();
    const int patchIndex = good["features"].toArray().size() - 1;
    struct Case { QString name; QJsonObject json; QString field; };
    QVector<Case> cases;
    cases.append({"unknown operation", editFeature(good, 0, "operation", "subtract"), "operation"});
    cases.append({"non-string operation", editFeature(good, 0, "operation", 2), "operation"});
    cases.append({"unknown rim", editFeature(good, 0, "rim", "open"), "rim"});
    cases.append({"targets not an array", editFeature(good, 0, "targets", "x"), "targets"});
    cases.append({"empty target id", editFeature(good, 0, "targets", QJsonArray{""}), "targets"});
    cases.append({"link missing face", editFeature(good, 0, "link", QJsonObject{{"reference", "r"}, {"key", "k"}}), "link"});
    cases.append({"extent_to not a string", editFeature(good, 0, "extent_to", 1), "extent_to"});
    {
        auto json = good;
        auto features = json["features"].toArray();
        auto p = features[patchIndex].toObject();
        auto dims = p["dims"].toObject();
        dims["surface"] = "nurbs";
        p["dims"] = dims;
        features[patchIndex] = p;
        json["features"] = features;
        cases.append({"unknown patch surface", json, "surface"});
    }
    cases.append({"patch without loops", editFeature(good, patchIndex, "loops", QJsonArray{}), "loops"});
    cases.append({"loop kinds of the wrong length", editFeature(good, patchIndex, "loops",
        QJsonArray{QJsonObject{{"points", QJsonArray{QJsonObject{{"x", "0"}, {"y", "0"}, {"z", "0"}}, QJsonObject{{"x", "1"}, {"y", "0"}, {"z", "0"}}}}, {"kinds", QJsonArray{0}}}}),
        "loops (shape)"});
    cases.append({"loop kind 2", editFeature(good, patchIndex, "loops",
        QJsonArray{QJsonObject{{"points", QJsonArray{QJsonObject{{"x", "0"}, {"y", "0"}, {"z", "0"}}, QJsonObject{{"x", "1"}, {"y", "0"}, {"z", "0"}}}}, {"kinds", QJsonArray{0, 2}}}}),
        "loops (kinds)"});
    cases.append({"loop point not a vector", editFeature(good, patchIndex, "loops",
        QJsonArray{QJsonObject{{"points", QJsonArray{1, 2}}, {"kinds", QJsonArray{0, 0}}}}),
        "loops (points)"});
    const auto editReference = [&](const QString &key, const QJsonValue &value) {
        auto json = good;
        auto refs = json["references"].toArray();
        auto r = refs[0].toObject();
        if (value.isUndefined())
            r.remove(key);
        else
            r[key] = value;
        refs[0] = r;
        json["references"] = refs;
        return json;
    };
    cases.append({"reference without id", editReference("id", QJsonValue::Undefined), "references (id"});
    cases.append({"reference bad up", editReference("up", "+w"), "references (up"});
    cases.append({"reference origin of two", editReference("origin", QJsonArray{"0", "0"}), "references (origin"});
    cases.append({"reference source missing", editReference("source", QJsonValue::Undefined), "references (source"});
    cases.append({"reference source sha256 numeric", editReference("source", QJsonObject{{"path", "a"}, {"sha256", 1}, {"format", "stl"}, {"units", "mm"}}), "references (source.sha256"});
    cases.append({"reference hidden not bool", editReference("hidden", "yes"), "references (hidden"});
    {
        auto json = good;
        auto refs = json["references"].toArray();
        refs.append(refs[0]);
        json["references"] = refs;
        cases.append({"duplicate reference id", json, "duplicate id"});
    }
    {
        auto json = good;
        json["references"] = QJsonObject{};
        cases.append({"references not an array", json, "references"});
    }
    {
        auto json = good;
        auto sketches = json["sketches"].toArray();
        auto s = sketches[0].toObject();
        s["source"] = QJsonObject{{"kind", "scan"}};
        sketches[0] = s;
        json["sketches"] = sketches;
        cases.append({"unknown sketch source kind", json, "source kind"});
    }
    for (const auto &c : cases) {
        const QString why = loadError(c.json);
        u.check(!why.isEmpty() && why.contains(c.field), c.name + " is refused naming " + c.field + ": " + why);
    }
}

// A design whose only content is an imported reference is saved with its
// design block (it once wrote an empty .fe and lost the import), and Checks
// and Apply say the reference is never generated.
UNIT_SUITE(designReferencesOnlySaves)
{
    auto d = FluidDesign::empty();
    ReferenceBody r;
    r.id = "11111111-2222-3333-4444-555555555555";
    r.name = "bracket";
    r.source = {"bracket.stl", QString(64, 'a'), "stl", "mm"};
    r.cache = "x.refs/11111111-2222-3333-4444-555555555555.evref";
    d.references = {r};
    u.check(d.hasGeometry(), "a reference counts as design content");
    QStringList problems;
    const auto bytes = composeDatafile(d, generatedTextFor(d), &problems);
    u.check(!bytes.isEmpty() && problems.isEmpty(), "the saved file is not empty: " + problems.join("; "));
    const auto read = readDesignFile(bytes);
    u.check(read.design && read.design->references.size() == 1 && read.design->references[0].name == "bracket", "the reference survives Save and Open");
    const auto checks = designChecks(d);
    u.check(std::any_of(checks.cbegin(), checks.cend(), [](const DesignCheck &c) { return c.code == "reference_only" && c.severity == DesignCheck::Warning; }),
            "Checks warns the reference is not converted");
    u.check(referenceOnlyMessage(d).contains("bracket") && referenceOnlyMessage(d).contains("Convert body"), "the Apply refusal names the reference and the fix");
    auto converted = d;
    Feature wall;
    wall.id = "aaaaaaaa-bbbb-cccc-dddd-eeeeeeeeeeee";
    wall.name = "Floor";
    wall.kind = FeatureKind::Plate;
    wall.role = Role::Wall;
    wall.dims = {{"width", "1"}, {"depth", "1"}, {"thickness", "0.1"}};
    wall.link.reference = r.id;
    converted.features << wall;
    const auto after = designChecks(converted);
    u.check(std::none_of(after.cbegin(), after.cend(), [](const DesignCheck &c) { return c.code == "reference_only"; }), "a converted reference is not flagged");
}
