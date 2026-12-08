#include "unit.h"
#include "fluid/commandsession.h"
#include "fluid/profiles.h"
#include "fluid/tankvolume.h"
#include "fluid/units.h"
#include <limits>
using namespace Fluid;
namespace {
FluidDesign extentFixture()
{
    auto d = FluidDesign::empty();
    d.units.system = "dimensionless";
    d.gravity.enabled = false;
    d.mesh.targetLength = "0.5";
    Sketch sketch;
    sketch.id = Authoring::newAuthorId();
    sketch.points = {{0, 0, 0}, {1, 2, 0}, {2, 2, 1}, {3, 0, 1}};
    for (int i = 0; i < 4; ++i) {
        SketchEntity line;
        line.id = i;
        line.kind = EntityKind::Line;
        line.a = i;
        line.b = (i + 1) % 4;
        sketch.entities.append(line);
    }
    d.sketches.append(sketch);
    Feature f;
    f.id = Authoring::newAuthorId();
    f.name = "Gas annulus";
    f.kind = FeatureKind::Extrude;
    f.role = Role::Gas;
    f.sketch = sketch.id;
    f.fluid = d.fluids[1].id;
    f.distance = "3";
    d.features.append(f);
    return d;
}
Feature extentTank()
{
    Feature tank;
    tank.id = Authoring::newAuthorId();
    tank.name = "Tank";
    tank.kind = FeatureKind::DomedTank;
    tank.role = Role::Wall;
    tank.dims = {{"radius", "1"}, {"length", "1.2"}, {"low_aspect", "0.5"}, {"high_aspect", "0.5"}};
    return tank;
}
std::optional<Solid> extentSolid(const FluidDesign &d, QStringList *errors)
{
    Evaluator e(d);
    return sketchSolid(d, d.features[0], e, errors);
}
std::optional<double> extent(const FluidDesign &d, double area, QString *error)
{
    Evaluator e(d);
    return extrudeExtentLength(d, d.features[0], e, area, error);
}
}
UNIT_SUITE(fluidZeroExtent)
{
    const double pi = std::acos(-1.0);
    auto d = extentFixture();
    QString error;
    QStringList errors;
    const auto bytes = d.serialize();
    const auto legacy = extentSolid(d, &errors);
    u.check(legacy && errors.isEmpty(), "default distance geometry evaluates");
    u.check(d.serialize() == bytes && !d.features[0].dims.contains("extent"), "default evaluation preserves every document byte");
    if (!legacy)
        return;
    u.near(legacy->volume, 6, 0, "default distance retains exact volume");
    auto explicitDistance = d;
    explicitDistance.features[0].dims["extent"] = "distance";
    const auto explicitSolid = extentSolid(explicitDistance, &errors);
    bool same = explicitSolid && explicitSolid->faces.size() == legacy->faces.size() && explicitSolid->volume == legacy->volume;
    if (same) {
        for (int i = 0; i < legacy->faces.size(); ++i)
            for (int j = 0; j < legacy->faces[i].loops.size(); ++j)
                for (int k = 0; k < legacy->faces[i].loops[j].points.size(); ++k) {
                    const auto a = legacy->faces[i].loops[j].points[k];
                    const auto b = explicitSolid->faces[i].loops[j].points[k];
                    same = same && a.x == b.x && a.y == b.y && a.z == b.z;
                }
    }
    u.check(same, "explicit/default distance have identical face points and volume");
    d.features[0].dims = {{"extent", "volume"}, {"extent_value", "8"}};
    d.features[0].distance = "unused_invalid";
    auto solid = extentSolid(d, &errors);
    u.check(solid && errors.isEmpty(), "volume ignores unused distance expression");
    if (solid) {
        u.near(solid->volume, 8, 1e-14, "volume equals area times derived length");
        u.near(solid->faces[1].surface.point.z, 4, 1e-14, "rectangle volume gives length four");
    }
    d.features[0].symmetric = true;
    solid = extentSolid(d, &errors);
    u.check(solid && solid->faces[0].surface.point.z == -2 && solid->faces[1].surface.point.z == 2, "symmetric caps use full derived length");

    auto annulus = d;
    annulus.features[0].symmetric = false;
    auto &sketch = annulus.sketches[0];
    sketch.points = {{0, 0, 0}};
    sketch.entities.clear();
    for (int i = 0; i < 2; ++i) {
        SketchEntity circle;
        circle.id = i;
        circle.kind = EntityKind::Circle;
        circle.centre = 0;
        circle.radius = i ? 1 : 2;
        sketch.entities.append(circle);
    }
    solid = extentSolid(annulus, &errors);
    u.check(solid && errors.isEmpty(), "circular annulus volume extent evaluates");
    if (solid)
        u.near(solid->faces[1].surface.point.z, 8 / (3 * pi), 1e-14, "exact circle areas subtract the hole");
    auto arc = d;
    arc.features[0].symmetric = false;
    arc.sketches[0].points = {{0, 0, 0}, {1, 1, 0}, {2, 0, 1}};
    SketchEntity a, b, c;
    a.id = 0; a.kind = EntityKind::Line; a.a = 0; a.b = 1;
    b.id = 1; b.kind = EntityKind::Arc; b.a = 1; b.b = 2; b.centre = 0; b.radius = 1;
    c.id = 2; c.kind = EntityKind::Line; c.a = 2; c.b = 0;
    arc.sketches[0].entities = {a, b, c};
    solid = extentSolid(arc, &errors);
    u.check(solid && errors.isEmpty(), "arc sector volume extent evaluates");
    if (solid)
        u.near(solid->faces[1].surface.point.z, 32 / pi, 1e-13, "quarter-circle area is exact, independent of sampling");

    d.features[0].dims = {{"extent", "fill"}, {"extent_value", "0.8"}};
    d.features.append(extentTank());
    const double vTank = pi * (1.2 + 2.0 / 3);
    u.near(extent(d, 2, &error).value_or(NAN), 0.2 * vTank / 2, 1e-15, "reference fill .8 gas volume");
    d.features[0].dims["seed_state"] = "keep=1101;open=1100";
    u.near(extent(d, 2, &error).value_or(NAN), 0.2 * vTank / 2, 1e-15, "seed keep fraction never stretches base annulus");
    d.features[1].dims["length"] = "2.4";
    u.near(extent(d, 2, &error).value_or(NAN), 0.2 * pi * (2.4 + 2.0 / 3) / 2, 1e-15, "tank dimension change updates derived length");
    d.features[1].dims["low_aspect"] = "0";
    d.features[1].dims["high_aspect"] = "1";
    d.features[1].origin = {"2", "3", "4"};
    d.features[1].rotationAxis = {"0", "1", "0"};
    d.features[1].rotationDegrees = "90";
    const auto moments = domedTankMoments(1, 2.4, 0, 1, {2, 3, 4}, {1, 0, 0});
    u.check(moments && moments->moment.x > 2 * moments->volume, "asymmetric placed tank has expected noncentral first moment");
    u.near(extent(d, 2, &error).value_or(NAN), 0.2 * moments->volume / 2, 1e-15, "asymmetric placed tank uses exact inner volume");
    for (const auto &unit : QStringList{"mm", "m", "dimensionless"}) {
        auto scaled = extentFixture();
        scaled.units.system = unit == "dimensionless" ? "dimensionless" : "si";
        scaled.units.length = unit == "dimensionless" ? "mm" : unit;
        scaled.units.lengthScale = "7";
        const double factor = unit == "mm" ? 1e-3 : 1;
        scaled.features[0].dims = {{"extent", "volume"}, {"extent_value", "8"}};
        u.near(extent(scaled, 2 * factor * factor, &error).value_or(NAN), 4 * factor, 1e-15, unit + " volume converted once");
        scaled.features[0].dims = {{"extent", "fill"}, {"extent_value", "0.8"}};
        scaled.features.append(extentTank());
        u.near(extent(scaled, 2 * factor * factor, &error).value_or(NAN), 0.2 * vTank / 2 * factor, 1e-15, unit + " tank fill converted once");
    }
    for (double area : {0.0, -1.0, std::numeric_limits<double>::infinity(), double(NAN)})
        u.check(!extent(d, area, &error), "invalid net area refused");
    for (const auto &value : QStringList{"0", "1", "-0.1", "1.1", "bad", "1e300"}) {
        auto invalid = d;
        invalid.features[0].dims["extent_value"] = value;
        u.check(!extent(invalid, 2, &error) && !error.isEmpty(), "invalid fill refused: " + value);
    }
    auto invalid = d;
    invalid.features.append(extentTank());
    u.check(!extent(invalid, 2, &error) && error.contains("exactly one"), "ambiguous tank refused");
    invalid.features.last().suppressed = true;
    u.check(extent(invalid, 2, &error).has_value(), "suppressed tank excluded");
    invalid.features[1].role = Role::Ghost;
    u.check(!extent(invalid, 2, &error), "ghost does not supply physical tank fill volume");
    invalid = d;
    invalid.features[1].dims["radius"] = "-1";
    u.check(!extent(invalid, 2, &error) && error.contains("Tank:"), "invalid tank dimensions named");
    invalid = d;
    invalid.features[1].rotationAxis = {"0", "0", "0"};
    u.check(!extent(invalid, 2, &error), "invalid tank placement refused");
    invalid.features[1].rotationAxis = {"0", "0", "1e-320"};
    u.check(extent(invalid, 2, &error).has_value(), "finite tiny rotation axis normalizes without reciprocal overflow");
    invalid.features[1].origin.x = "bad";
    u.check(!extent(invalid, 2, &error), "nonfinite tank origin refused");
    for (const auto &value : QStringList{"0", "-1", "bad", "1e300"}) {
        invalid = d;
        invalid.features[0].dims = {{"extent", "volume"}, {"extent_value", value}};
        u.check(!extent(invalid, 1e-300, &error), "invalid or overflowing volume extent refused: " + value);
    }
    invalid = d;
    invalid.features[0].dims["extent"] = "unknown";
    u.check(!extent(invalid, 2, &error) && error.contains("unknown"), "unknown mode refused");
    invalid = d;
    invalid.features[0].profileOpen = true;
    u.check(!extent(invalid, 2, &error), "fill extent cannot use an open profile");
    invalid.features[0].dims.clear();
    invalid.features[0].distance = "3";
    u.near(extent(invalid, 0, &error).value_or(NAN), 3, 0, "legacy open-profile distance does not require area");
    invalid.features[0].profileOpen = false;
    u.check(!extent(invalid, 0, &error), "closed distance profile rejects invalid area");

    // Task 11: the Extrude dialog's Extent choice through the production session.
    auto doc = extentFixture();
    doc.features.append(extentTank());
    const auto docBytes = doc.serialize();
    CommandContext edit;
    edit.edited = doc.features[0].id;
    CommandSession s(CommandKind::Extrude, doc, edit);
    auto row = [&](const QString &key) {
        for (const auto &f : s.fields())
            if (f.key == key)
                return f;
        return CommandField{};
    };
    QStringList order;
    for (const auto &f : s.fields())
        order << f.key;
    u.check(order.indexOf("extent") > order.indexOf("fluid") && order.indexOf("extent") + 1 == order.indexOf("distance")
            && row("extent").type == CommandField::Choice
            && row("extent").choices == QStringList{"Distance", "Volume", "Liquid fill fraction", "Through all (infinite)", "Two sides", "Up to face", "Up to next"},
            "closed Gas Extrude offers Extent after role/fluid and before the value row: " + order.join(","));
    u.check(row("extent").value == "Distance" && row("distance").label == "Distance" && row("distance").value == "3",
            "a document without extent opens as Distance 3");
    const auto unchanged = s.proposed(&error);
    u.check(unchanged && unchanged->serialize() == docBytes, "OK on an unchanged old document keeps every byte: " + error);
    s.setValue("extent", "Volume");
    u.check(row("distance").label == "Gas volume" && row("distance").value == "1", "Volume relabels the value row");
    s.setValue("distance", "8");
    s.setValue("extent", "Liquid fill fraction");
    u.check(row("distance").label == "Liquid fill fraction" && row("distance").value == "0.5", "Liquid fill fraction relabels the value row");
    s.setValue("distance", "0.8");
    s.setValue("extent", "Volume");
    u.check(row("distance").value == "8", "Volume keeps its typed value across mode changes");
    s.setValue("extent", "Distance");
    u.check(row("distance").value == "3", "Distance keeps the saved distance");
    s.setValue("extent", "Volume");
    auto proposal = s.proposed(&error);
    u.check(proposal && proposal->features[0].dims.value("extent") == "volume" && proposal->features[0].dims.value("extent_value") == "8"
            && proposal->features[0].distance == "3", "Volume saves extent keys and leaves Feature::distance: " + error);
    if (proposal) {
        Evaluator e(*proposal);
        QStringList problems;
        const auto solid = sketchSolid(*proposal, proposal->features[0], e, &problems);
        const auto handles = commandHandles(CommandKind::Extrude, *proposal, edit);
        const bool found = handles.size() == 1 && handles[0].key == "distance";
        u.check(found && solid, "volume extent keeps one distance handle");
        if (found && solid) {
            u.near(handles[0].value, solid->faces[1].surface.point.z - solid->faces[0].surface.point.z, 1e-12, "handle height equals geometry");
            u.near(handles[0].value, extent(*proposal, 2, &error).value_or(NAN), 1e-12, "handle height equals extrudeExtentLength");
            u.check(handles[0].minimum == handles[0].value && handles[0].maximum == handles[0].value
                    && handles[0].label == "Change the extent value in the dialog", "volume handle cannot move and says why");
        }
    }
    u.check(!s.beginHandle("distance"), "no inverse volume drag from the handle");
    s.setValue("extent", "Liquid fill fraction");
    proposal = s.proposed(&error);
    u.check(proposal && proposal->features[0].dims.value("extent") == "fill" && proposal->features[0].dims.value("extent_value") == "0.8",
            "fill saves its fraction: " + error);
    if (proposal) {
        const auto handles = commandHandles(CommandKind::Extrude, *proposal, edit);
        u.near(handles.value(0).value, 0.2 * vTank / 2, 1e-12, "fill handle height equals (1-fill) tank volume over area");
    }
    for (const auto &value : QStringList{"0", "1", "-0.2", "bad", ""}) {
        s.setValue("distance", value);
        u.check(!s.proposed(&error) && !error.isEmpty(), "invalid fill endpoint refused: [" + value + "] " + error);
    }
    s.setValue("extent", "Volume");
    for (const auto &value : QStringList{"0", "-1", "bad"}) {
        s.setValue("distance", value);
        u.check(!s.proposed(&error), "invalid gas volume refused: " + value);
    }
    s.setValue("distance", "8");
    s.setValue("role", "Liquid");
    u.check(row("extent").choices == QStringList{"Distance", "Two sides", "Up to face", "Up to next", "Volume"} && !s.proposed(&error) && error.contains("Gas role"),
            "away from Gas a selected Volume stays visible and refuses: " + error);
    s.setValue("extent", "Distance");
    u.check(row("extent").choices == QStringList{"Distance", "Two sides", "Up to face", "Up to next"} && s.proposed(&error), "away from Gas the distance and face extents are offered (D-259 Task 17)");
    s.setValue("role", "Gas");
    u.check(s.before().serialize() == docBytes, "no preview changes before()");

    // Return to Distance from a saved volume removes both keys and restores the distance.
    auto saved = doc;
    saved.features[0].dims = {{"extent", "volume"}, {"extent_value", "8"}};
    CommandSession back(CommandKind::Extrude, saved, edit);
    u.check(back.value("extent") == "Volume" && back.value("distance") == "8", "a saved volume opens as Volume 8");
    back.setValue("extent", "Distance");
    proposal = back.proposed(&error);
    u.check(proposal && !proposal->features[0].dims.contains("extent") && !proposal->features[0].dims.contains("extent_value")
            && proposal->features[0].distance == "3", "Distance removes extent keys and restores the saved distance");
    QMap<QString, QString> direct = back.values();
    direct.remove("distance");
    direct["extent"] = "Distance";
    proposal = applyCommand(saved, CommandKind::Extrude, direct, edit, &error);
    u.check(proposal && proposal->features[0].distance == "3" && !proposal->features[0].dims.contains("extent"),
            "applyCommand with only Extent uses that mode's value");
    auto open = doc;
    open.features[0].profileOpen = true;
    open.features[0].role = Role::Wall;
    CommandSession openSession(CommandKind::Extrude, open, edit);
    bool hasExtent = false;
    for (const auto &f : openSession.fields())
        hasExtent |= f.key == "extent";
    u.check(!hasExtent && openSession.value("distance") == "3", "an open profile keeps the Distance row only");
}
