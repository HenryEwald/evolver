#include "unit.h"
#include "fluid/commandwiring.h"
#include "fluid/commandsession.h"
#include "fluid/evaluator.h"
#include "fluidfixture.h"
using namespace Fluid;
namespace {
Id addSquareSketch(FluidDesign &d, bool withAxisLine)
{
    Sketch s;
    s.id = Authoring::newAuthorId();
    s.name = "Profile";
    const double xy[4][2] = { { 1, 0 }, { 2, 0 }, { 2, 1 }, { 1, 1 } };
    for (int j = 0; j < 4; ++j) {
        s.points.append({ j, xy[j][0], xy[j][1] });
        s.entities.append({ j, EntityKind::Line, j, (j + 1) % 4 });
    }
    if (withAxisLine) {
        s.points.append({ 4, 0, 0 });
        s.points.append({ 5, 0, 1 });
        SketchEntity axis{ 4, EntityKind::Line, 4, 5 };
        axis.construction = true;
        s.entities.append(axis);
    }
    d.sketches.append(s);
    return s.id;
}
}

UNIT_SUITE(commandWiring) {
    // Each ribbon action opens its own command; immediate actions open none.
    {
        const struct { const char *id; CommandKind kind; } map[] = {
            { "design.create_0", CommandKind::Box }, { "design.create_3", CommandKind::SphericalCap },
            { "design.create_8", CommandKind::BoxTank }, { "design.create_9", CommandKind::Extrude },
            { "design.create_10", CommandKind::Revolve }, { "design.move", CommandKind::Move },
            { "design.rotate", CommandKind::Rotate }, { "design.place", CommandKind::PlaceOnFace },
            { "design.fill_tank", CommandKind::FillTank }, { "design.offset_plane", CommandKind::OffsetPlane },
            { "design.axis", CommandKind::Axis }, { "design.measure", CommandKind::Measure } };
        for (const auto &m : map) {
            const auto kind = commandForAction(m.id);
            u.check(kind && *kind == m.kind, QString("%1 opens its command").arg(m.id));
        }
        u.check(commandForAction("design.create_domed_tank") == CommandKind::DomedTank,
                "domed tank action opens its command");
        u.check(commandForFeature(FeatureKind::DomedTank) == CommandKind::DomedTank,
                "domed tank History edit opens its command");
        for (const char *id : { "design.duplicate", "design.delete", "design.suppress", "design.sketch_new", "design.preview_mesh", "design.create_11" })
            u.check(!commandForAction(id), QString("%1 is not a command dialog").arg(id));
    }
    auto d = sessileDesign();
    const Id plate = d.features[0].id;
    const Id drop = d.features[1].id;
    {
        auto axisDesign = FluidDesign::empty();
        const auto sketchId = addSquareSketch(axisDesign, true);
        auto &sketch = axisDesign.sketches[0];
        sketch.points.append({6, -1, 0});
        sketch.points.append({7, -1, 1});
        SketchEntity secondAxis{5, EntityKind::Line, 6, 7};
        secondAxis.construction = true;
        sketch.entities.append(secondAxis);
        auto context = initialContext(CommandKind::Revolve, axisDesign, sketchId);
        QString why;
        const auto picked = routePick(CommandKind::Revolve, "axis", axisDesign, context, {sketchId, 5}, &why);
        u.check(picked && picked->axisEntity == 5 && picked->axisRef.isEmpty(), "viewport pick selects a non-first source-sketch axis line");
        u.check(!routePick(CommandKind::Revolve, "axis", axisDesign, context, {"other-sketch", 5}, &why), "axis pick refuses geometry from another sketch");
        CommandSession session(CommandKind::Revolve, axisDesign, picked.value_or(context));
        bool selectionBox = false;
        for (const auto &field : session.fields())
            selectionBox |= field.key == "axis" && field.type == CommandField::Selection;
        u.check(selectionBox, "Revolve axis is a selection box");
        const auto proposed = session.proposed(&why);
        u.check(proposed && proposed->features.last().axisEntity == 5, "the preview uses the picked non-first line");
        session.clearSelection("axis");
        u.check(session.value("axis").isEmpty() && !session.proposed(&why), "clearing the axis empties the box and refuses a revolve until re-picked");
        if (proposed) {
            CommandSession edit(CommandKind::Revolve, *proposed, editContext(*proposed, proposed->features.last().id));
            edit.clearSelection("axis");
            u.check(!edit.proposed(&why), "cleared edit-mode axis cannot fall back to the saved line");
            auto repicked = edit.context();
            repicked.axisEntity = 5;
            edit.setContext(repicked);
            u.check(edit.proposed(&why).has_value(), "re-picking the axis restores a valid edit proposal");
        }
    }
    // Initial context: the selected feature is the target of Move, Rotate and Place on face.
    {
        u.check(initialContext(CommandKind::Move, d, drop).feature == drop, "Move starts on the selected feature");
        u.check(initialContext(CommandKind::PlaceOnFace, d, drop).feature == drop, "Place starts on the selected feature");
        u.check(initialContext(CommandKind::Move, d, Id()).feature.isEmpty(), "no selection, no target");
        u.check(initialContext(CommandKind::Box, d, drop).feature.isEmpty(), "a new primitive needs no context");
    }
    // Place on face: the first pick fills Moving face, the second Target face.
    {
        auto c = initialContext(CommandKind::PlaceOnFace, d, drop);
        QString why;
        auto r = routePick(CommandKind::PlaceOnFace, "moving", d, c, { drop, 0 }, &why);
        u.check(r && r->faces.size() == 1 && r->faces[0].feature == drop && r->faces[0].index == 0, "pick fills the moving face");
        u.check(!routePick(CommandKind::PlaceOnFace, "moving", d, c, { plate, 0 }, &why) && why.contains("selected feature"), "moving face of another feature refused");
        u.check(!routePick(CommandKind::PlaceOnFace, "target", d, c, { plate, 1 }, &why) && why.contains("moving face first"), "target before moving refused");
        if (r) {
            auto t = routePick(CommandKind::PlaceOnFace, "target", d, *r, { plate, 1 }, &why);
            u.check(t && t->faces.size() == 2 && t->faces[1].feature == plate && t->faces[1].index == 1, "second pick fills the target face");
            u.check(!routePick(CommandKind::PlaceOnFace, "target", d, *r, { drop, 1 }, &why), "target on the moving feature refused");
            if (t) {
                CommandSession s(CommandKind::PlaceOnFace, d, *t);
                u.check(s.proposed(&why).has_value(), "the routed context proposes a placement: " + why);
            }
        }
        u.check(!routePick(CommandKind::PlaceOnFace, "moving", d, c, { drop, -1 }, &why), "a pick without a face is refused");
    }
    // Measure takes any two faces, in either box.
    {
        QString why;
        CommandContext c;
        auto second = routePick(CommandKind::Measure, "second", d, c, { plate, 1 }, &why);
        u.check(second && second->faces.size() == 2 && second->faces[0].index < 0 && second->faces[1].feature == plate, "second box fills before the first");
        u.check(!measureSelected(d, *second, &why) && why.contains("two faces"), "one face is not enough to measure");
        auto both = routePick(CommandKind::Measure, "first", d, *second, { drop, 1 }, &why);
        const auto m = both ? measureSelected(d, *both, &why) : std::nullopt;
        u.check(m && m->centroidDistance > 0, "two picked faces measure");
        u.check(m && describeMeasurement(*m, d).contains("Closest distance"), "the measurement is described");
        const auto fields = commandFields(CommandKind::Measure, d, both ? *both : CommandContext());
        u.check(fields.size() == 2 && !fields[0].value.isEmpty() && !fields[1].value.isEmpty(), "Measure shows both picked faces");
    }
    // Fill tank: the tank comes from a pick, the Browser, or the only tank.
    {
        QString why;
        auto withTank = applyCommand(d, CommandKind::CylinderTank, {}, {}, &why);
        u.check(withTank.has_value(), "tank fixture");
        if (withTank) {
            d = *withTank;
            const Id tank = d.features.last().id;
            u.check(initialContext(CommandKind::FillTank, d, drop).feature == tank, "Fill tank falls back to the tank");
            u.check(initialContext(CommandKind::FillTank, d, tank).feature == tank, "Fill tank starts on the selected tank");
            CommandContext c;
            auto r = routePick(CommandKind::FillTank, "tank", d, c, { tank, 0 }, &why);
            u.check(r && r->feature == tank, "a tank face pick selects the tank");
            u.check(!routePick(CommandKind::FillTank, "tank", d, c, { drop, 0 }, &why) && why.contains("tank"), "a non-tank face is refused");
            u.check(highlightedFaces(CommandKind::FillTank, *r).size() == 1 && highlightedFaces(CommandKind::FillTank, *r)[0].index == -1, "the tank is highlighted whole");
        }
    }
    // Extrude and Revolve take a Browser sketch; Revolve defaults to a construction line or takes a Browser axis.
    {
        Id sketch = addSquareSketch(d, true);
        auto e = routeBrowserSelection(CommandKind::Extrude, d, {}, sketch);
        u.check(e && e->sketch == sketch && !e->profileOpen && e->axisEntity < 0, "Extrude takes the Browser sketch");
        auto r = routeBrowserSelection(CommandKind::Revolve, d, {}, sketch);
        u.check(r && r->sketch == sketch && r->axisEntity == 4, "Revolve about the sketch's construction line by default");
        ConstructionAxis axis;
        axis.id = Authoring::newAuthorId();
        axis.name = "Spin";
        axis.point = { "0", "0", "0" };
        axis.direction = { "0", "1", "0" };
        d.axes.append(axis);
        u.check(!routeBrowserSelection(CommandKind::Revolve, d, *r, axis.id), "the Browser selects no axis");
        // The Axis choice lists the sketch line and each construction axis; the choice maps to the feature.
        QString why;
        bool listed = false;
        for (const auto &f : commandFields(CommandKind::Revolve, d, *r)) {
            if (f.key == "axis_source")
                listed = f.type == CommandField::Choice && f.choices == QStringList({ "Sketch line", "Global X", "Global Y", "Global Z", "Spin" }) && f.value == "Sketch line";
        }
        u.check(listed, "Revolve lists the sketch line, global axes, and named construction axis");
        auto byLine = applyCommand(d, CommandKind::Revolve, {}, *r, &why);
        u.check(byLine && byLine->features.last().axisEntity == 4 && byLine->features.last().axisRef.isEmpty(), "Sketch line maps to the construction line");
        auto byAxis = applyCommand(d, CommandKind::Revolve, { { "axis_source", "Spin" } }, *r, &why);
        u.check(byAxis && byAxis->features.last().axisRef == axis.id && byAxis->features.last().axisEntity < 0, "an axis name maps to axisRef");
        auto bare = d;
        bare.sketches.last().entities.removeLast();
        CommandContext none;
        none.sketch = sketch;
        auto noLine = applyCommand(bare, CommandKind::Revolve, {}, none, &why);
        u.check(!noLine && why.contains("axis"), "Sketch line without a construction line is refused");
        u.check(initialContext(CommandKind::Extrude, d, sketch).sketch == sketch, "a selected sketch starts Extrude");
        u.check(initialContext(CommandKind::Extrude, d, sketch, 1).profileIndex == 1, "the current sketch profile choice seeds Extrude");
        u.check(routeBrowserSelection(CommandKind::Revolve, d, {}, sketch, 2)->profileIndex == 2, "the profile choice seeds a Browser sketch");
        u.check(!routeBrowserSelection(CommandKind::Box, d, {}, drop), "a primitive takes no Browser selection");
    }
    // Revolve exposes the persisted wall representation choice.
    {
        Id sketch = addSquareSketch(d, true);
        CommandContext c;
        c.sketch = sketch;
        bool found = false;
        for (const auto &f : commandFields(CommandKind::Revolve, d, c))
            found = found || (f.key == "wall_representation" && f.type == CommandField::Choice && f.value == "Auto");
        u.check(found, "Revolve lists the wall representation row");
        CommandSession s(CommandKind::Revolve, d, routeBrowserSelection(CommandKind::Revolve, d, c, sketch).value_or(c));
        s.setValue("wall_representation", "Level-set");
        const auto proposal = s.proposed(nullptr);
        u.check(proposal && proposal->features.last().wallSurface == "levelset", "the wall representation row changes the proposal");
    }
    // Editing a feature in place.
    {
        auto d = polygonPinDesign();
        const auto c = editContext(d, d.features[1].id);
        u.check(c.edited == d.features[1].id && c.sketch == d.sketches[0].id, "an edit context names the feature and its sketch");
        u.check(commandForFeature(FeatureKind::Revolve) == CommandKind::Revolve && commandForFeature(FeatureKind::Box) == CommandKind::Box
                && commandForFeature(FeatureKind::BoxTank) == CommandKind::BoxTank, "a feature kind edits with its own command");
        u.check(editContext(d, "missing").edited.isEmpty(), "an unknown feature gives no edit context");
    }
}
