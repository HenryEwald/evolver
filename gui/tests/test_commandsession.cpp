#include "unit.h"
#include "fluid/commandsession.h"
#include "fluidfixture.h"
using namespace Fluid;

UNIT_SUITE(commandSession) {
    const auto base = sessileDesign();
    const QByteArray baseBytes = base.serialize();
    // Field-to-values mapping: every non-selection field, typed text over defaults.
    {
        CommandSession s(CommandKind::Box, base, {});
        u.check(s.title() == "Box" && s.iconName() == "ev-box", "title and icon of a new box");
        auto v = s.values();
        const QStringList keys = { "name", "width", "depth", "height", "role", "fluid", "origin_x", "origin_y", "origin_z" };
        bool all = true;
        for (const auto &k : keys)
            all = all && v.contains(k);
        u.check(all && v.size() == keys.size(), "values hold exactly the box fields");
        u.check(v.value("width") == "1" && v.value("role") == "Liquid", "untyped fields take their defaults");
        s.setValue("width", "3");
        u.check(s.values().value("width") == "3" && s.value("width") == "3", "typed text replaces the default");
        const auto after = s.proposed(nullptr);
        u.check(after && after->features.last().dims.value("width") == "3", "the proposal uses the typed value");
        u.check(after && after->features.last().id == s.context().newId && !s.context().newId.isEmpty(), "a created feature takes the session's fixed id");
        const auto again = s.proposed(nullptr);
        u.check(after && again && after->sameDocument(*again), "every proposal of the same values is the same document");
        s.setValue("width", "-1");
        QString why;
        u.check(!s.proposed(&why) && !why.isEmpty(), "an invalid value proposes nothing and gives a reason");
    }
    // Selections are not values; a pick keeps typed text; x forgets the pick.
    {
        auto d = base;
        Sketch sketch;
        sketch.id = Authoring::newAuthorId();
        sketch.name = "Profile";
        d.sketches = { sketch };
        CommandContext c;
        c.sketch = sketch.id;
        CommandSession s(CommandKind::Extrude, d, c);
        u.check(!s.values().contains("sketch") && !s.values().contains("profile"), "selection fields are not passed as values");
        u.check(s.value("sketch") == "Profile", "the sketch box shows the picked sketch");
        s.setValue("distance", "2.5");
        const Id fixed = s.context().newId;
        CommandContext picked = s.context();
        picked.newId.clear();
        picked.profileIndex = 0;
        s.setContext(picked);
        u.check(s.value("distance") == "2.5", "a new pick keeps typed values");
        u.check(s.context().newId == fixed, "a new pick keeps the created id");
        s.clearSelection("sketch");
        u.check(s.context().sketch.isEmpty() && s.value("sketch").isEmpty(), "x clears the sketch box");
        u.check(s.title() == "Extrude", "new extrude title");
    }
    {
        auto d = base;
        CommandContext c;
        c.feature = d.features[0].id;
        c.faces = { { d.features[0].id, 0 }, { d.features[1].id, 1 } };
        CommandSession s(CommandKind::PlaceOnFace, d, c);
        s.clearSelection("target");
        u.check(s.context().faces.size() == 1, "x on the target keeps the moving face");
        s.clearSelection("moving");
        u.check(s.context().faces.isEmpty(), "x on the moving face clears both faces");
        CommandContext edit;
        edit.edited = d.features[1].id;
        CommandSession e(CommandKind::Box, d, edit);
        u.check(e.editing() && e.title() == "Edit Box" && e.context().newId.isEmpty(), "editing keeps the record's id");
    }
    // Edit mode: x on a sweep's sketch shows an empty box and OK needs a re-pick.
    {
        auto d = polygonPinDesign();
        auto other = d.sketches[0];
        other.id = Authoring::newAuthorId();
        other.name = "Other";
        d.sketches.append(other);
        d.features[1].distance = "1";
        CommandContext c;
        c.edited = d.features[1].id;
        c.sketch = d.features[1].sketch;
        CommandSession s(CommandKind::Extrude, d, c);
        QString first;
        u.check(!s.value("sketch").isEmpty() && s.proposed(&first), "an edit opens with its sketch and a valid proposal: " + first);
        s.clearSelection("sketch");
        u.check(s.value("sketch").isEmpty() && s.value("profile").isEmpty(), "x in edit mode empties the sketch and profile boxes");
        QString why;
        u.check(!s.proposed(&why) && !why.isEmpty(), "an emptied sketch box proposes nothing until it is picked again");
        CommandContext picked = s.context();
        picked.sketch = other.id;
        s.setContext(picked);
        u.check(s.value("sketch") == "Other", "a re-pick fills the box");
        const auto after = s.proposed(nullptr);
        u.check(after && after->features[1].sketch == other.id && after->features[1].id == c.edited, "the re-pick replaces the sketch of the edited feature");
        CommandSession keep(CommandKind::Extrude, d, c);
        keep.clearSelection("profile");
        u.check(!keep.proposed(nullptr), "x on the profile box also needs a re-pick");
    }
    // Proposals never change the session's opened copy. Dialog-level purity
    // (Shell::design, Design Undo, clean state) is verified by Task 48's route.
    {
        CommandSession s(CommandKind::Cylinder, base, {});
        for (const auto &r : { "0.2", "0.3", "0.4" }) {
            s.setValue("radius", r);
            s.proposed(nullptr);
        }
        u.check(s.before().serialize() == baseBytes, "proposals leave the session's opened document byte for byte");
    }
}
