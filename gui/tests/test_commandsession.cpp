#include "unit.h"
#include "fluid/commandsession.h"
#include "fluid/designcommands.h"
#include "fluidfixture.h"
#include <QUndoStack>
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
    // Preview never changes the document, its Undo index or its clean state;
    // OK pushes exactly one entry whose document is the previewed one; Cancel
    // and Undo restore the opened bytes.
    {
        auto design = base;
        QUndoStack undo;
        undo.setClean();
        int renders = 0;
        CommandSession s(CommandKind::Cylinder, design, {});
        for (const auto &r : { "0.2", "0.3", "0.4" }) {
            s.setValue("radius", r);
            s.proposed(nullptr);
        }
        u.check(design.serialize() == baseBytes && s.before().serialize() == baseBytes, "previews leave the design byte for byte");
        u.check(undo.index() == 0 && undo.count() == 0 && undo.isClean(), "previews leave Undo and the clean state");
        const auto preview = s.proposed(nullptr);
        u.check(preview.has_value(), "the cylinder proposal is valid");
        if (!preview)
            return;
        undo.push(new SetDesignCommand(design, design, *preview, s.title(), [&] { ++renders; }));
        u.check(undo.count() == 1 && undo.index() == 1 && !undo.isClean(), "OK pushes exactly one Design Undo entry");
        u.check(design.serialize() == preview->serialize(), "the committed document is the previewed one");
        undo.undo();
        u.check(design.serialize() == baseBytes && undo.isClean(), "Undo restores the opened document byte for byte");
        CommandSession cancelled(CommandKind::Sphere, design, {});
        cancelled.setValue("radius", "2");
        cancelled.proposed(nullptr);
        u.check(design.serialize() == baseBytes && cancelled.before().serialize() == baseBytes, "Cancel leaves the opened bytes");
        u.check(renders == 2, "the commit and the undo each redraw once");
    }
}
