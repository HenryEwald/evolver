#include "unit.h"
#include "fluid/designcommandmodel.h"
#include "fluid/commandsession.h"
#include "fluid/fluidshape.h"
#include "fluid/evaluator.h"
#include "fluidfixture.h"
using namespace Fluid;
namespace {
using Values = QMap<QString, QString>;
Feature box(const FluidDesign &d, const QString &name, const QString &z = "0")
{
    Feature f;
    f.id = Authoring::newAuthorId();
    f.name = name;
    f.kind = FeatureKind::Box;
    f.fluid = d.fluids[1].id;
    f.dims = { { "width", "2" }, { "depth", "2" }, { "height", "3" } };
    f.origin.z = z;
    return f;
}
const Face *faceFacing(const QVector<Solid> &solids, const Id &feature, double nz)
{
    for (const auto &s : solids) {
        for (const auto &f : s.faces) {
            if (f.feature == feature && f.outward.z * nz > 0.9) {
                return &f;
            }
        }
    }
    return nullptr;
}
double value(const FluidDesign &d, const QString &expression)
{
    QString why;
    return Evaluator(d).length(expression, &why).value_or(-1);
}
FluidDesign squareSketchDesign(Id *sketchId, bool withAxisLine)
{
    auto d = siDesignFixture();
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
    d.sketches = { s };
    *sketchId = s.id;
    return d;
}
}

UNIT_SUITE(designCommandModel) {
    const auto base = siDesignFixture();

    {   // CC-5 (Task 36): Extrude as Tube wall.
        auto d = base;
        Sketch s; s.id = Authoring::newAuthorId(); s.name = "Round"; s.points = {{0, 0, 0}};
        SketchEntity circle; circle.id = 0; circle.kind = EntityKind::Circle; circle.centre = 0; circle.radius = 0.5; s.entities = {circle}; d.sketches = {s};
        CommandContext c; c.sketch = s.id;
        auto keys = [](const QVector<CommandField> &rows) { QStringList k; for (const auto &r : rows) k << r.key; return k; };
        const auto modelRows = commandFields(CommandKind::Extrude, d, c);
        u.check(keys(modelRows).contains("result") && keys(modelRows).indexOf("result") < keys(modelRows).indexOf("role"), "a closed profile offers a Result row before Role");
        CommandSession session(CommandKind::Extrude, d, c);
        auto rows = keys(session.fields());
        u.check(rows.contains("result") && !rows.contains("contact_angle") && !rows.contains("gap_energy") && !rows.contains("display_length"), "Solid shows no Tube wall rows");
        session.setValue("result", "Tube wall (fluid inside)");
        auto fields = session.fields(); rows = keys(fields);
        QStringList extentChoices, roleChoices;
        for (const auto &f : fields) { if (f.key == "extent") extentChoices = f.choices; if (f.key == "role") roleChoices = f.choices; }
        u.check(rows.contains("contact_angle") && rows.contains("gap_energy") && rows.contains("gap_constant") && !rows.contains("display_length") && rows.contains("distance"),
                "Tube wall shows angle and gap rows with the distance row");
        u.check(extentChoices == QStringList{"Distance", "Through all (infinite)"} && roleChoices == QStringList{"Wall"}, "Tube wall offers Through all and locks the role to Wall");
        u.check(!rows.contains("fluid"), "a Tube wall shows no Fluid row");
        QString why;
        auto after = session.proposed(&why);
        const Feature *wall = after && !after->features.isEmpty() ? &after->features.last() : nullptr;
        u.check(wall && wall->role == Role::Wall && wall->kind == FeatureKind::Extrude && wall->dims.value("tube") == "inside" && !wall->dims.contains("gap_constant") && wall->fluid.isEmpty(),
                "Tube wall writes tube=inside, role Wall and no default gap constant: " + why);
        bool angle = false;
        if (after && wall) for (const auto &a : after->angles) angle |= a.wall == wall->id && a.fluid == base.fluids[1].id && a.degrees == "90";
        u.check(angle, "the default 90 degree contact angle is written for the liquid");
        session.setValue("extent", "Through all (infinite)");
        rows = keys(session.fields());
        u.check(rows.contains("display_length") && !rows.contains("distance"), "Through all hides the value row and shows Display length");
        session.setValue("display_length", "3");
        session.setValue("contact_angle", "30");
        session.setValue("gap_energy", "false");
        rows = keys(session.fields());
        u.check(!rows.contains("gap_constant"), "clearing Gap energy hides the constant");
        after = session.proposed(&why); wall = after && !after->features.isEmpty() ? &after->features.last() : nullptr;
        u.check(wall && wall->dims.value("extent") == "infinite" && wall->dims.value("display_length") == "3" && wall->dims.value("gap_constant") == "0", "infinite writes extent=infinite; unchecked gap writes gap_constant=0: " + why);
        angle = false;
        if (after && wall) for (const auto &a : after->angles) angle |= a.wall == wall->id && a.degrees == "30";
        u.check(angle && after->angles.size() == 1, "typed contact angle replaces the default");
        if (wall) { Feature probe; probe.dims["host"] = wall->id; u.check(fluidShapeHost(*after, probe, &why).has_value(), "the result is a valid Tube wall host: " + why); }
        session.setValue("gap_energy", "true"); session.setValue("gap_constant", "2");
        after = session.proposed(&why); wall = after && !after->features.isEmpty() ? &after->features.last() : nullptr;
        u.check(wall && wall->dims.value("gap_constant") == "2", "a non-default gap constant is written");
        u.check(!applyCommand(d, CommandKind::Extrude, {{"extent", "Through all (infinite)"}}, c, &why) && why.contains("Tube wall"), "Through all is refused for a Solid");
        u.check(!applyCommand(d, CommandKind::Extrude, {{"result", "Tube wall (fluid inside)"}, {"extent", "Volume"}}, c, &why), "a Tube wall refuses a volume extent");
        u.check(d.features.isEmpty() && d.angles.isEmpty(), "cancel (no commit) leaves the design unchanged");
        // Editing the wall back to Solid removes the tube keys.
        if (after && wall) {
            CommandContext edit; edit.edited = wall->id;
            auto solid = applyCommand(*after, CommandKind::Extrude, {{"result", "Solid"}, {"extent", "Distance"}, {"distance", "1"}, {"role", "Wall"}}, edit, &why);
            const Feature *made = solid ? solid->feature(wall->id) : nullptr;
            u.check(made && !made->dims.contains("tube") && !made->dims.contains("gap_constant") && !made->dims.contains("extent"), "Solid removes the Tube wall keys: " + why);
            CommandSession reopened(CommandKind::Extrude, *after, edit);
            u.check(reopened.value("result") == "Tube wall (fluid inside)" && reopened.value("extent") == "Through all (infinite)" && reopened.value("gap_constant") == "2", "editing reopens the Tube wall with its extent and gap constant");
        }
    }
    // Every primitive builds its feature from the dialog defaults.
    const struct { CommandKind kind; FeatureKind feature; Role role; } primitives[] = {
        { CommandKind::Box, FeatureKind::Box, Role::Liquid }, { CommandKind::Cylinder, FeatureKind::Cylinder, Role::Liquid },
        { CommandKind::Sphere, FeatureKind::Sphere, Role::Liquid }, { CommandKind::SphericalCap, FeatureKind::SphericalCap, Role::Liquid },
        { CommandKind::Plate, FeatureKind::Plate, Role::Wall }, { CommandKind::Rod, FeatureKind::Rod, Role::Liquid },
        { CommandKind::Ring, FeatureKind::Ring, Role::PinnedEdge }, { CommandKind::CylinderTank, FeatureKind::CylinderTank, Role::Wall },
        { CommandKind::BoxTank, FeatureKind::BoxTank, Role::Wall },
        { CommandKind::DomedTank, FeatureKind::DomedTank, Role::Wall } };
    for (const auto &p : primitives) {
        QString why;
        const auto after = applyCommand(base, p.kind, {}, {}, &why);
        const bool ok = after && after->features.size() == 1 && after->features[0].kind == p.feature && after->features[0].role == p.role;
        u.check(ok, QString("primitive kind %1 builds its feature (%2)").arg(int(p.kind)).arg(why));
        if (ok && p.role == Role::Liquid) {
            u.check(after->features[0].fluid == base.fluids[1].id, QString("kind %1 takes the first liquid").arg(int(p.kind)));
        }
        // D-270: only new curved tank walls start CONVEX; an edit keeps the saved choice.
        if (ok) {
            const bool curved = p.kind == CommandKind::CylinderTank || p.kind == CommandKind::DomedTank;
            u.check(after->features[0].convex == curved, QString("kind %1 new CONVEX default").arg(int(p.kind)));
            if (curved) {
                auto saved = *after;
                saved.features[0].convex = false;
                CommandContext edit;
                edit.edited = saved.features[0].id;
                const auto changed = applyCommand(saved, p.kind, {{"radius", "2"}}, edit, &why);
                u.check(changed && !changed->features[0].convex, QString("kind %1 edit keeps a saved non-CONVEX wall").arg(int(p.kind)));
            }
        }
    }
    {
        u.check(commandLabel(CommandKind::DomedTank) == "Domed tank", "domed tank command label");
        u.check(int(CommandKind::Measure) == 17 && int(CommandKind::DomedTank) == 18, "domed command appends without renumbering");
        Values defaults;
        for (const auto &field : commandFields(CommandKind::DomedTank, base, {}))
            defaults[field.key] = field.value;
        u.check(defaults["radius"] == "1" && defaults["length"] == "1.2"
                && defaults["low_aspect"] == "0.5" && defaults["high_aspect"] == "0.5"
                && defaults["wall"] == "0.05", "domed tank has required Create defaults");
        u.check(!defaults.contains("fluid") && defaults["role"] == "Wall", "domed tank command shows the fixed wall role");
        QString why;
        u.check(applyCommand(base, CommandKind::DomedTank, {{"length", "0"}, {"low_aspect", "0"}, {"high_aspect", "2"}}, {}, &why).has_value(),
                "domed command allows zero cylinder length, flat end and prolate dome: " + why);
        u.check(!applyCommand(base, CommandKind::DomedTank, {{"low_aspect", "-0.5"}}, {}, &why) && why.contains("aspect"),
                "negative dome aspect is refused");
        auto plate = applyCommand(base, CommandKind::Plate, {}, {}, &why);
        if (plate) {
            plate->features[0].role = Role::Obstacle;
            CommandContext edit;
            edit.edited = plate->features[0].id;
            const auto changed = applyCommand(*plate, CommandKind::Plate, {{"width", "3"}}, edit, &why);
            u.check(changed && changed->features[0].role == Role::Obstacle, "editing a Plate preserves its Obstacle role");
        }
    }
    {
        const auto after = applyCommand(base, CommandKind::Box, { { "width", "4" }, { "depth", "5" }, { "height", "6" }, { "origin_z", "1" }, { "name", "Slab" } }, {}, nullptr);
        u.check(after && after->features[0].dims["width"] == "4" && after->features[0].dims["height"] == "6" && after->features[0].origin.z == "1"
                    && after->features[0].name == "Slab", "box takes typed dimensions, origin and name");
        QString why;
        u.check(!applyCommand(base, CommandKind::Box, { { "width", "-1" } }, {}, &why) && why.contains("width"), "negative width refused with a reason");
        why.clear();
        u.check(!applyCommand(base, CommandKind::Box, { { "height", "nonsense(" } }, {}, &why) && !why.isEmpty(), "unparseable expression refused with a reason");
        why.clear();
        u.check(!applyCommand(base, CommandKind::SphericalCap, { { "contact_angle", "200" } }, {}, &why) && why.contains("contact"), "cap contact angle out of range refused");
        why.clear();
        u.check(applyCommand(base, CommandKind::Box, { { "role", "Wall" }, { "fluid", "nowhere" } }, {}, &why).has_value(), "a wall ignores the fluid choice");
        why.clear();
        u.check(!applyCommand(base, CommandKind::Box, { { "fluid", "nowhere" } }, {}, &why) && why.contains("fluid"), "unknown fluid refused");
        why.clear();
        u.check(!applyCommand(base, CommandKind::Measure, {}, {}, &why) && !why.isEmpty(), "Measure never returns a design");
    }
    // Editing replaces in place.
    {
        auto d = base;
        const auto first = box(d, "First");
        const auto second = box(d, "Second");
        const auto third = box(d, "Third");
        d.features = { first, second, third };
        CommandContext c;
        c.edited = second.id;
        const auto fields = commandFields(CommandKind::Box, d, c);
        bool seen = false;
        for (const auto &f : fields) {
            seen = seen || (f.key == "width" && f.value == "2");
        }
        u.check(seen, "edit fields start from the feature");
        const auto after = applyCommand(d, CommandKind::Box, { { "width", "9" } }, c, nullptr);
        u.check(after && after->features.size() == 3 && after->features[1].id == second.id && after->features[1].dims["width"] == "9"
                    && after->features[0].id == first.id && after->features[2].id == third.id && after->features[1].dims["height"] == "3",
                "edit keeps id, position and untouched dims");
        auto suppressed = d;
        suppressed.features[1].suppressed = true;
        suppressed.features[1].convex = true;
        const auto kept = applyCommand(suppressed, CommandKind::Box, {}, c, nullptr);
        u.check(kept && kept->features[1].suppressed && kept->features[1].convex, "edit keeps attributes the dialog does not show");
        c.edited = Authoring::newAuthorId();
        QString why;
        u.check(!applyCommand(d, CommandKind::Box, {}, c, &why) && why.contains("no longer"), "edit of a deleted feature refused");
    }
    // Idempotence: the same values with the same id give the same document; re-applying them as an edit changes nothing.
    {
        CommandContext c;
        c.newId = Authoring::newAuthorId();
        const Values v{ { "radius", "0.7" }, { "height", "2" } };
        const auto one = applyCommand(base, CommandKind::Cylinder, v, c, nullptr);
        const auto two = applyCommand(base, CommandKind::Cylinder, v, c, nullptr);
        u.check(one && two && one->sameDocument(*two), "same values twice give the same document");
        CommandContext edit;
        edit.edited = c.newId;
        const auto again = applyCommand(*one, CommandKind::Cylinder, v, edit, nullptr);
        u.check(again && again->sameDocument(*one), "re-applying as an edit is a no-op");
        CommandContext planeCtx;
        planeCtx.newId = Authoring::newAuthorId();
        const auto p1 = applyCommand(base, CommandKind::OffsetPlane, { { "offset", "2" } }, planeCtx, nullptr);
        const auto p2 = applyCommand(base, CommandKind::OffsetPlane, { { "offset", "2" } }, planeCtx, nullptr);
        u.check(p1 && p2 && p1->sameDocument(*p2), "plane twice is the same document");
    }
    // Move adds to the origin expressions.
    {
        auto d = base;
        auto f = box(d, "Box", "1");
        f.origin.x = "2";
        d.features = { f };
        CommandContext c;
        c.feature = f.id;
        const auto after = applyCommand(d, CommandKind::Move, { { "dx", "3" }, { "dy", "4" }, { "dz", "-1" } }, c, nullptr);
        u.check(after && value(*after, after->features[0].origin.x) == value(*after, "5") && value(*after, after->features[0].origin.y) == value(*after, "4")
                    && value(*after, after->features[0].origin.z) == 0, "move adds to origin x, y, z");
        u.check(after && after->features[0].origin.y == "4", "move into a zero origin keeps the typed text");
        const auto none = applyCommand(d, CommandKind::Move, {}, c, nullptr);
        u.check(none && none->sameDocument(d), "a zero move changes nothing");
        QString why;
        u.check(!applyCommand(d, CommandKind::Move, { { "dx", "1/" } }, c, &why) && !why.isEmpty(), "bad move refused");
        u.check(!applyCommand(d, CommandKind::Move, { { "dx", "1" } }, {}, &why) && why.contains("Select"), "move with no feature refused");
    }
    // Rotate sets, then composes.
    {
        auto d = base;
        auto f = box(d, "Box");
        d.features = { f };
        CommandContext c;
        c.feature = f.id;
        const auto turned = applyCommand(d, CommandKind::Rotate, { { "axis_x", "0" }, { "axis_y", "0" }, { "axis_z", "1" }, { "degrees", "30" } }, c, nullptr);
        u.check(turned && turned->features[0].rotationDegrees == "30", "first rotation is stored as typed");
        const auto twice = applyCommand(*turned, CommandKind::Rotate, { { "axis_z", "1" }, { "degrees", "60" } }, c, nullptr);
        QString why;
        const auto degrees = twice ? Evaluator(*twice).value(twice->features[0].rotationDegrees, &why).value_or(0) : 0;
        u.near(degrees, 90, 1e-9, "two turns about z compose to 90 degrees");
        u.check(!applyCommand(d, CommandKind::Rotate, { { "axis_z", "0" } }, c, &why) && why.contains("nonzero"), "zero axis refused");
    }
    // Fill tank equals tankFill.
    {
        auto d = base;
        Feature tank;
        tank.id = Authoring::newAuthorId();
        tank.name = "Tank";
        tank.kind = FeatureKind::CylinderTank;
        tank.role = Role::Wall;
        tank.dims = { { "radius", "2" }, { "height", "4" }, { "wall", "0.2" } };
        d.features = { tank };
        CommandContext c;
        c.feature = tank.id;
        c.newId = Authoring::newAuthorId();
        QString why;
        const auto expected = tankFill(d, tank.id, d.fluids[1].id, "1/3", true, &why);
        const auto after = applyCommand(d, CommandKind::FillTank, { { "fluid", d.fluids[1].name }, { "height", "1/3" }, { "fraction", "true" } }, c, &why);
        const bool same = expected && after && after->features.size() == 2 && after->features[1].dims == expected->dims
            && after->features[1].kind == expected->kind && after->features[1].fluid == expected->fluid && after->features[1].role == Role::Liquid
            && after->features[1].name == expected->name && after->features[1].id == c.newId;
        u.check(same, "fill tank builds exactly what tankFill builds");
        u.check(!applyCommand(d, CommandKind::FillTank, { { "height", "1" }, { "fraction", "true" } }, c, &why) && why.contains("rim"), "fill to the rim refused");
        u.check(!applyCommand(d, CommandKind::FillTank, { { "fluid", d.fluids[0].name }, { "height", "1" } }, c, &why) && !why.isEmpty(), "filling with the ambient fluid refused");
    }
    // Offset plane and axis add their records.
    {
        QString why;
        const auto plane = applyCommand(base, CommandKind::OffsetPlane, { { "name", "Top" }, { "base", "xz" }, { "offset", "2.5" } }, {}, &why);
        u.check(plane && plane->planes.size() == 1 && plane->planes[0].base == "xz" && plane->planes[0].offset == "2.5" && plane->planes[0].name == "Top"
                    && !plane->planes[0].id.isEmpty() && plane->features.isEmpty(), "offset plane adds a plane record");
        u.check(!applyCommand(base, CommandKind::OffsetPlane, { { "base", "ab" } }, {}, &why) && why.contains("xy"), "plane base refused");
        u.check(!applyCommand(base, CommandKind::OffsetPlane, { { "offset", "x+" } }, {}, &why).has_value(), "plane offset expression refused");
        CommandContext edit;
        edit.edited = plane->planes[0].id;
        const auto moved = applyCommand(*plane, CommandKind::OffsetPlane, { { "offset", "3" } }, edit, &why);
        u.check(moved && moved->planes.size() == 1 && moved->planes[0].id == edit.edited && moved->planes[0].offset == "3" && moved->planes[0].name == "Top",
                "plane edit keeps its id and name");
        const auto axis = applyCommand(base, CommandKind::Axis, { { "point_x", "1" }, { "direction_x", "1" }, { "direction_z", "0" } }, {}, &why);
        u.check(axis && axis->axes.size() == 1 && axis->axes[0].point.x == "1" && axis->axes[0].direction.x == "1" && axis->axes[0].direction.z == "0",
                "axis adds an axis record");
        u.check(!applyCommand(base, CommandKind::Axis, { { "direction_z", "0" } }, {}, &why) && why.contains("nonzero"), "zero direction refused");
    }
    // Extrude and Revolve from a sketch.
    {
        Id sketch;
        auto d = squareSketchDesign(&sketch, true);
        const Id firstSketch = sketch;
        CommandContext c;
        c.sketch = sketch;
        QString why;
        const auto extruded = applyCommand(d, CommandKind::Extrude, { { "distance", "2" }, { "symmetric", "true" } }, c, &why);
        u.check(extruded && extruded->features.size() == 1 && extruded->features[0].kind == FeatureKind::Extrude && extruded->features[0].sketch == sketch
                    && extruded->features[0].distance == "2" && extruded->features[0].symmetric && extruded->features[0].dims["profile_index"] == "0",
                QString("extrude builds the feature (%1)").arg(why));
        u.check(!applyCommand(d, CommandKind::Extrude, { { "distance", "0" } }, c, &why) && why.contains("zero"), "zero distance refused");
        CommandContext none;
        u.check(!applyCommand(d, CommandKind::Extrude, {}, none, &why) && why.contains("sketch"), "extrude with no sketch refused");
        u.check(!applyCommand(d, CommandKind::Extrude, { { "role", "Liquid" } }, [&] { auto o = c; o.profileOpen = true; return o; }(), &why).has_value(),
                "an open profile cannot be a liquid");
        CommandContext around = c;
        u.check(!applyCommand(d, CommandKind::Revolve, {}, around, &why) && why.contains("axis"), "revolve without an axis refused");
        around.axisEntity = 4;
        const auto revolved = applyCommand(d, CommandKind::Revolve, { { "angle", "180" } }, around, &why);
        u.check(revolved && revolved->features[0].kind == FeatureKind::Revolve && revolved->features[0].axisEntity == 4 && revolved->features[0].revolveDegrees == "180",
                QString("revolve about a sketch line (%1)").arg(why));
        const auto boundary = applyCommand(d, CommandKind::Revolve, {{"wall_representation", "Boundary (experimental)"}}, around, &why);
        u.check(boundary && boundary->features[0].wallSurface == "boundary", "Revolve maps Boundary to the persisted wall representation");
        CommandContext editRepresentation;
        editRepresentation.edited = boundary->features[0].id;
        bool selected = false;
        for (const auto &field : commandFields(CommandKind::Revolve, *boundary, editRepresentation))
            selected |= field.key == "wall_representation" && field.value == "Boundary (experimental)" && field.choices.size() == 4;
        u.check(selected, "editing Revolve restores its representation and exposes four choices");
        u.check(!applyCommand(d, CommandKind::Revolve, {{"wall_representation", "invalid"}}, around, &why), "unknown Revolve representation is refused");
        u.check(!applyCommand(d, CommandKind::Revolve, { { "angle", "400" } }, around, &why) && why.contains("360"), "revolve angle limit");
        auto withAxis = squareSketchDesign(&sketch, false);
        ConstructionAxis axis;
        axis.id = Authoring::newAuthorId();
        axis.name = "Spin";
        axis.direction = { "0", "1", "0" };
        withAxis.axes = { axis };
        CommandContext ref;
        ref.sketch = sketch;
        ref.axisRef = axis.id;
        const auto about = applyCommand(withAxis, CommandKind::Revolve, {}, ref, &why);
        u.check(about && about->features[0].axisRef == axis.id && about->features[0].axisEntity < 0, QString("revolve about a construction axis (%1)").arg(why));
        for (const auto &choice : {QString("Global X"), QString("Global Y"), QString("Global Z")}) {
            auto globalDesign = withAxis;
            globalDesign.axes.clear();
            if (choice == "Global Z")
                globalDesign.sketches[0].plane = SketchPlane::XZ;
            auto context = ref;
            context.axisRef.clear();
            CommandSession session(CommandKind::Revolve, globalDesign, context);
            session.setValue("axis_source", choice);
            const auto proposed = session.proposed(&why);
            const auto saved = proposed ? FluidDesign::fromJson(proposed->toJson(), &why) : std::nullopt;
            u.check(saved && saved->axes.isEmpty() && saved->features[0].axisRef == session.context().axisRef,
                    choice + " builds and saves without a construction-axis record (" + why + ")");
            if (saved) {
                QStringList errors;
                const auto solids = evaluate(*saved, &errors);
                u.check(errors.isEmpty() && solids.size() == 1 && solids[0].volume > 0,
                        choice + " evaluates after reload");
            }
        }
        const auto edited = applyCommand(*extruded, CommandKind::Extrude, { { "distance", "5" } }, [&] { CommandContext e; e.edited = extruded->features[0].id; return e; }(), &why);
        u.check(edited && edited->features.size() == 1 && edited->features[0].distance == "5" && edited->features[0].sketch == firstSketch, "extrude edit keeps its sketch");
    }
    // Place on face.
    {
        auto d = base;
        auto lower = box(d, "Lower");
        auto upper = box(d, "Upper", "10");
        d.features = { lower, upper };
        const auto solids = evaluate(d, nullptr);
        const auto *top = faceFacing(solids, lower.id, 1);
        const auto *bottom = faceFacing(solids, upper.id, -1);
        CommandContext c;
        c.feature = upper.id;
        c.faces = { { upper.id, bottom ? bottom->index : -1 }, { lower.id, top ? top->index : -1 } };
        QString why;
        const auto after = applyCommand(d, CommandKind::PlaceOnFace, {}, c, &why);
        u.check(top && bottom && after, QString("place on face applies (%1)").arg(why));
        if (after) {
            const auto placed = evaluate(*after, nullptr);
            const auto *a = faceFacing(placed, lower.id, 1);
            const auto *b = faceFacing(placed, upper.id, -1);
            u.check(a && b, "placed solids evaluate");
            if (a && b) {
                const auto m = measureFaces(*a, *b);
                u.near(m.closestDistance, 0, 1e-12, "placed face touches its target");
                u.near(m.angleDegrees, 180, 1e-9, "placed face opposes its target");
            }
        }
        c.faces[1].feature = upper.id;
        u.check(!applyCommand(d, CommandKind::PlaceOnFace, {}, c, &why) && !why.isEmpty(), "placing a feature on itself refused");
        c.faces.clear();
        u.check(!applyCommand(d, CommandKind::PlaceOnFace, {}, c, &why) && why.contains("Pick"), "place without faces refused");
    }
    // Measure of two parallel box faces gives their separation.
    {
        auto d = base;
        auto lower = box(d, "Lower");
        auto upper = box(d, "Upper", "5");
        d.features = { lower, upper };
        const auto solids = evaluate(d, nullptr);
        const auto *top = faceFacing(solids, lower.id, 1);
        const auto *bottom = faceFacing(solids, upper.id, -1);
        u.check(top && bottom, "box faces found");
        if (top && bottom) {
            const auto m = measureFaces(*top, *bottom);
            const double mm = 1e-3;
            u.near(m.centroidDistance, 2 * mm, 1e-12, "centroid distance is the separation");
            u.near(m.closestDistance, 2 * mm, 1e-12, "closest distance is the separation");
            u.near(m.angleDegrees, 180, 1e-9, "opposed outward normals");
            u.near(m.areaA, 4 * mm * mm, 1e-15, "area A");
            u.near(m.areaB, 4 * mm * mm, 1e-15, "area B");
            const auto same = measureFaces(*top, *top);
            u.near(same.closestDistance, 0, 1e-15, "a face is at distance zero from itself");
            u.near(same.angleDegrees, 0, 1e-9, "a face is parallel to itself");
        }
    }
}

// D-259 Task 17: Operation, Target, Hole rim and the new extents.
UNIT_SUITE(designBooleansModel) {
    Id sketch;
    auto d = squareSketchDesign(&sketch, false);
    auto tank = box(d, "Tank");
    tank.dims = { { "width", "10" }, { "depth", "10" }, { "height", "3" } };
    tank.role = Role::Wall;
    tank.fluid = Id();
    d.features = { tank };
    // Cuts: a R 0.5 circle through the wall raised to z = 1 .. 4.
    auto dc = d;
    dc.features[0].origin.z = "1";
    Sketch round;
    round.id = Authoring::newAuthorId();
    round.name = "Port";
    round.points = { { 0, 1.5, 0.5 } };
    SketchEntity circle;
    circle.id = 0;
    circle.kind = EntityKind::Circle;
    circle.centre = 0;
    circle.radius = 0.5;
    round.entities = { circle };
    dc.sketches << round;
    CommandContext c;
    c.sketch = sketch;
    CommandContext cc;
    cc.sketch = round.id;
    auto keys = [](const QVector<CommandField> &rows) { QStringList k; for (const auto &r : rows) k << r.key; return k; };
    CommandSession session(CommandKind::Extrude, d, c);
    auto rows = keys(session.fields());
    u.check(rows.contains("operation") && !rows.contains("targets") && !rows.contains("rim") && !rows.contains("bore_angle") && !rows.contains("extent_to"),
            "New shows Operation only");
    session.setValue("operation", "Cut");
    rows = keys(session.fields());
    u.check(rows.contains("targets") && rows.contains("rim") && !rows.contains("bore_angle"), "Cut shows Target and Hole rim");
    session.setValue("rim", "Bore as wall");
    rows = keys(session.fields());
    u.check(rows.contains("bore_angle"), "a bored rim shows its contact angle");
    session.setValue("operation", "Join");
    rows = keys(session.fields());
    u.check(rows.contains("targets") && !rows.contains("rim"), "Join shows Target, no rim");
    QStringList extents;
    for (const auto &f : session.fields())
        if (f.key == "extent")
            extents = f.choices;
    u.check(extents == QStringList{"Distance", "Two sides", "Up to face", "Up to next"}, "a Liquid extrude offers Distance, Two sides, Up to face and Up to next: " + extents.join(", "));
    CommandSession revolve(CommandKind::Revolve, d, c);
    u.check(keys(revolve.fields()).contains("operation") && !keys(revolve.fields()).contains("extent_to"), "Revolve has Operation, no Up to face");

    QString why;
    auto cut = applyCommand(dc, CommandKind::Extrude, { { "distance", "5" }, { "operation", "Cut" }, { "targets", "Tank" }, { "rim", "Pinned edge" } }, cc, &why);
    const Feature *tool = cut ? &cut->features.last() : nullptr;
    u.check(tool && tool->operation == "cut" && tool->targets == QVector<Id>{ tank.id } && tool->rim == "pinned" && !tool->dims.contains("bore_angle"),
            "Cut writes operation, targets and rim: " + why);
    if (cut && tool) {
        const auto json = cut->toJson();
        const auto back = FluidDesign::fromJson(json, &why);
        u.check(back && back->serialize() == cut->serialize(), "operation, targets and rim round trip: " + why);
        CommandContext edit;
        edit.edited = tool->id;
        auto edited = applyCommand(*cut, CommandKind::Extrude, { { "distance", "2" } }, edit, &why);
        const Feature *again = edited ? edited->feature(tool->id) : nullptr;
        u.check(again && again->operation == "cut" && again->targets == tool->targets && again->rim == "pinned" && again->distance == "2",
                "editing keeps the id, operation, target and rim: " + why);
        QStringList errors;
        const auto solids = evaluate(*cut, &errors);
        u.check(errors.isEmpty() && solids.size() == 1 && solids[0].faces[1].rims.size() == 1, "the Cut tool is no body; it holes the top face: " + errors.join("; "));
    }
    auto bored = applyCommand(dc, CommandKind::Extrude, { { "distance", "5" }, { "operation", "Cut" }, { "rim", "Bore as wall" }, { "bore_angle", "30" } }, cc, &why);
    u.check(bored && bored->features.last().rim == "bore" && bored->features.last().dims.value("bore_angle") == "30", "a bored rim keeps a non-default angle: " + why);
    u.check(!applyCommand(d, CommandKind::Extrude, { { "distance", "1" }, { "operation", "Cut" }, { "targets", "Nothing" } }, c, &why) && why.contains("Nothing"),
            "an unknown target is refused: " + why);
    auto joined = applyCommand(d, CommandKind::Extrude, { { "distance", "1" }, { "operation", "Join" }, { "rim", "Pinned edge" }, { "role", "Wall" } }, c, &why);
    u.check(joined && joined->features.last().operation == "join" && joined->features.last().rim == "seal", "Join keeps the default rim: " + why);
    if (joined) {
        QStringList errors;
        const auto solids = evaluate(*joined, &errors);
        u.check(errors.isEmpty() && solids.size() == 1 && solids[0].feature == tank.id && solids[0].joined.contains(joined->features.last().id),
                "Join merges the extrusion into the body it touches: " + errors.join("; "));
    }

    // Two sides: the square of area 1 mm2 extends 0.5 mm each way (the fixture is in mm).
    auto two = applyCommand(d, CommandKind::Extrude, { { "distance", "0.5" }, { "extent", "Two sides" } }, c, &why);
    if (two) {
        QStringList errors;
        const auto solids = evaluate(*two, &errors);
        const Face *bottom = faceFacing(solids, two->features.last().id, -1);
        u.check(two->features.last().dims.value("extent") == "two" && errors.isEmpty() && solids.size() == 2 && bottom
                    && std::fabs(bottom->loops[0].points[0].z + 0.5e-3) < 1e-15 && std::fabs(solids[1].volume - 1e-9) < 1e-21,
                "Two sides runs from -0.5 to 0.5: " + errors.join("; "));
    } else {
        u.check(false, "Two sides applies: " + why);
    }
    // Up to face and Up to next end on the tank's top face at z = 3.
    QStringList errors;
    const auto tankSolids = evaluate(d, &errors);
    const Face *top = faceFacing(tankSolids, tank.id, 1);
    const QString topRef = top ? "Tank:" + QString::number(top->index) : QString();
    auto face = applyCommand(d, CommandKind::Extrude, { { "extent", "Up to face" }, { "extent_to", topRef } }, c, &why);
    if (face) {
        const auto solids = evaluate(*face, &errors);
        u.check(face->features.last().extentTo == tank.id + ":" + QString::number(top->index) && errors.isEmpty() && solids.size() == 2
                    && std::fabs(solids[1].volume - 3e-9) < 1e-21,
                "Up to face extends 3 to the top face: " + errors.join("; "));
        const auto back = FluidDesign::fromJson(face->toJson(), &why);
        u.check(back && back->serialize() == face->serialize(), "extent_to round trips");
    } else {
        u.check(false, "Up to face applies: " + why);
    }
    u.check(!applyCommand(d, CommandKind::Extrude, { { "extent", "Up to face" }, { "extent_to", "Tank" } }, c, &why) && why.contains("feature:index"),
            "Up to face without an index is refused: " + why);
    auto next = applyCommand(d, CommandKind::Extrude, { { "extent", "Up to next" } }, c, &why);
    if (next) {
        const auto solids = evaluate(*next, &errors);
        u.check(next->features.last().dims.value("extent") == "next" && errors.isEmpty() && solids.size() == 2 && std::fabs(solids[1].volume - 3e-9) < 1e-21,
                "Up to next stops at the first parallel face over the profile: " + errors.join("; "));
    } else {
        u.check(false, "Up to next applies: " + why);
    }
}
