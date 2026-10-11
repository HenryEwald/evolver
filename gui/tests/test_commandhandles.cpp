#include "unit.h"
#include "fluid/commandhandles.h"
#include "fluid/commandsession.h"
#include "fluid/commandwiring.h"
#include "fluid/designsketchscene.h"
#include "fluid/profiles.h"
#include "fluid/units.h"
#include "fluid/vecmath.h"
#include "fluidfixture.h"
using namespace Fluid;

namespace {
FluidDesign sweepFixture()
{
    auto design = FluidDesign::empty();
    design.gravity.enabled = false;
    Sketch sketch;
    sketch.id = Authoring::newAuthorId();
    sketch.name = "Square";
    sketch.points = {{0, 1, 0}, {1, 2, 0}, {2, 2, 1}, {3, 1, 1}, {4, 0, 0}, {5, 0, 1}};
    for (int i = 0; i < 4; ++i)
        sketch.entities.append({i, EntityKind::Line, i, (i + 1) % 4});
    SketchEntity axis{4, EntityKind::Line, 4, 5};
    axis.construction = true;
    sketch.entities.append(axis);
    design.sketches.append(sketch);
    return design;
}
}

UNIT_SUITE(designCommandHandles) {
    auto base = sweepFixture();
    base.parameters.append({Authoring::newAuthorId(), "height", "2", false});
    CommandContext context;
    context.sketch = base.sketches[0].id;
    context.axisEntity = 4;
    const double metre = toSI(Quantity::Length, base.units.length, 1);
    const auto original = base.serialize();
    CommandSession extrude(CommandKind::Extrude, base, context);
    extrude.setValue("distance", "height");
    u.check(extrude.beginHandle("distance"), "an expression-valued extrusion can be dragged");
    extrude.dragHandle(metre);
    u.near(extrude.value("distance").toDouble(), 3, 1e-12, "extrusion displacement is converted from SI to design length");
    extrude.dragHandle(2 * metre);
    u.near(extrude.value("distance").toDouble(), 4, 1e-12, "successive drag events use the press value");
    auto after = extrude.proposed(nullptr);
    u.check(after && extrude.before().serialize() == original, "drag leaves the opened document unchanged");
    auto handles = after ? commandHandles(CommandKind::Extrude, *after, extrude.context()) : QVector<CommandHandle>();
    u.check(handles.size() == 1, "extrusion has its distance handle");
    if (!handles.isEmpty()) {
        const auto end = handles[0].anchor + handles[0].direction * handles[0].value;
        QStringList errors;
        const auto solids = evaluate(*after, &errors);
        u.check(!solids.isEmpty() && errors.isEmpty(), "dragged extrusion evaluates normally");
        if (!solids.isEmpty())
            u.near(dot(end - solids.last().faces[1].surface.point, solids.last().faces[1].outward), 0, 1e-14, "distance endpoint is on the independently evaluated top cap");
    }
    extrude.setValue("symmetric", "true");
    u.check(extrude.beginHandle("distance"), "symmetric extrusion starts a handle drag");
    extrude.dragHandle(metre);
    u.near(extrude.value("distance").toDouble(), 6, 1e-12, "one unit at symmetric cap adds two units to total distance");
    extrude.dragHandle(-100 * metre);
    u.check(extrude.value("distance").toDouble() > 0 && extrude.proposed(nullptr), "distance cannot cross zero");
    extrude.setValue("distance", "bad_parameter");
    u.check(!extrude.beginHandle("distance"), "invalid expressions do not start drags");
    CommandSession revolve(CommandKind::Revolve, base, context);
    revolve.setValue("angle", "180");
    u.check(revolve.beginHandle("angle"), "revolve starts an angular handle");
    revolve.dragHandle(-45);
    u.near(revolve.value("angle").toDouble(), 135, 1e-12, "angular displacement edits the sweep portion");
    revolve.dragHandle(-90);
    u.near(revolve.value("angle").toDouble(), 90, 1e-12, "angular events are relative to the initial sweep");
    after = revolve.proposed(nullptr);
    handles = after ? commandHandles(CommandKind::Revolve, *after, revolve.context()) : QVector<CommandHandle>();
    u.check(handles.size() == 1 && handles[0].angular, "revolve exposes an angular handle");
    if (!handles.isEmpty()) {
        u.near(dot(handles[0].radial, handles[0].direction), 0, 1e-14, "ring lies perpendicular to the revolve axis");
        u.near(norm(handles[0].radial), 2 * metre, 1e-14, "ring uses the actual profile outer radius");
        u.near(handles[0].direction.y, 1, 1e-14, "revolve handle follows the source line direction");
    }
    revolve.dragHandle(500);
    u.near(revolve.value("angle").toDouble(), 360, 0, "revolve clamps at a full revolution");
    revolve.dragHandle(-500);
    u.check(revolve.value("angle").toDouble() > 0 && revolve.proposed(nullptr), "revolve cannot become an empty sweep");
    revolve.clearSelection("axis");
    u.check(!revolve.beginHandle("angle"), "clearing the axis disables the handle");

    for (auto kind : {CommandKind::Box, CommandKind::Cylinder, CommandKind::Sphere, CommandKind::SphericalCap,
                      CommandKind::Plate, CommandKind::Rod, CommandKind::Ring, CommandKind::CylinderTank, CommandKind::BoxTank}) {
        CommandSession session(kind, base, {});
        const auto proposal = session.proposed(nullptr);
        const auto dimensions = proposal ? commandHandles(kind, *proposal, session.context()) : QVector<CommandHandle>();
        u.check(!dimensions.isEmpty(), commandLabel(kind) + " exposes dimension handles");
        for (const auto &handle : dimensions) {
            u.check(session.beginHandle(handle.key), commandLabel(kind) + " starts " + handle.key);
            session.dragHandle(metre * 0.1);
            u.check(session.proposed(nullptr).has_value(), commandLabel(kind) + " previews dragged " + handle.key);
        }
    }
    auto design = sessileDesign();
    auto &box = design.features[1];
    box.rotationAxis = {"0", "1", "0"};
    box.rotationDegrees = "90";
    box.origin = {"5", "6", "7"};
    CommandSession edit(CommandKind::Box, design, editContext(design, box.id));
    after = edit.proposed(nullptr);
    handles = after ? commandHandles(CommandKind::Box, *after, edit.context()) : QVector<CommandHandle>();
    for (const auto &handle : handles)
        if (handle.key == "height") {
            u.near(handle.anchor.x, 5 * metre, 1e-14, "edited handle includes feature translation");
            u.near(handle.direction.x, 1, 1e-14, "edited height handle includes feature rotation");
        }
}

UNIT_SUITE(designSketchDisplay) {
    auto design = sweepFixture();
    DesignScene scene;
    QStringList errors;
    appendSketchScene(scene, design, {}, {}, &errors);
    u.check(errors.isEmpty() && !scene.sketchEdges.isEmpty() && scene.triangles.isEmpty(), "finished sketch renders as 2D curves without creating surfaces");
    u.check(scene.pickEdges.size() == scene.sketchEdges.size(), "finished curves keep their sketch and entity identities");
    u.check(scene.sketchEdges.last().construction, "construction geometry stays distinguishable");
    u.near(scene.high[0], 0.002, 1e-9, "sketch bounds contribute to Fit in SI");
    DesignScene hidden;
    appendSketchScene(hidden, design, {design.sketches[0].id}, {}, nullptr);
    u.check(hidden.sketchEdges.isEmpty(), "hidden sketches have no display or pick geometry");
    appendSketchScene(hidden, design, {}, design.sketches[0].id, nullptr);
    u.check(hidden.sketchEdges.isEmpty(), "active sketch is drawn once by its controller");
    design = sessileDesign();
    design.features[1].rotationAxis = {"1", "1", "0"};
    design.features[1].rotationDegrees = "35";
    QStringList diagnostics;
    const auto solids = evaluate(design, &diagnostics);
    u.check(diagnostics.isEmpty() && solids.size() == 2, "rotated box fixture evaluates");
    if (solids.size() == 2) {
        for (const auto &face : solids[1].faces) {
            Sketch sketch;
            sketch.id = Authoring::newAuthorId();
            sketch.plane = SketchPlane::Face;
            sketch.faceFeature = design.features[1].id;
            sketch.faceIndex = face.index;
            const auto basis = sketchPlaneFrame(design, sketch, nullptr);
            u.check(basis.has_value(), "each planar box face supports a sketch");
            if (basis) {
                u.near(dot(basis->origin - face.surface.point, face.outward), 0, 1e-14, "sketch origin lies on its rotated support face");
                u.near(dot(basis->n, face.outward), 1, 1e-14, "sketch normal follows its support face");
            }
        }
    }
}
