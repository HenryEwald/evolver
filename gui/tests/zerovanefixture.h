#pragma once
// The AAE518 homework zero-vane tank (fe/vanetank-zero-thickness.fe) as a
// dimensionless Design document, built through the production Design command
// model and sketch records with stable identities. Tank R1, L1.2, aspects .5
// on the z axis; one vane outline in XZ copied four times; a Gas diamond
// annulus (outer .9, hole .3) extruded symmetrically by 2*SH, so the gas is
// (1-0.8) of the tank volume. Uses only interfaces that predate the zero-vane
// work, so the finite variant can be emitted by older builds as well.
#include "../fluid/designcommandmodel.h"
#include "../fluid/fluiddesign.h"
#include <QUuid>
namespace ZeroVaneFixture {
inline Fluid::Id stableId(const QString &name)
{
    static const QUuid space("6f3c2a4e-58b1-4d0a-9f35-2c7e1b0d9a41");
    return QUuid::createUuidV5(space, "zero-vane-fixture/" + name.toUtf8()).toString(QUuid::WithoutBraces);
}
inline Fluid::Sketch polygonSketch(const QString &name, Fluid::SketchPlane plane, const QVector<QVector<QPointF>> &loops)
{
    Fluid::Sketch s;
    s.id = stableId("sketch/" + name);
    s.name = name;
    s.plane = plane;
    for (const auto &loop : loops) {
        const int first = s.points.size();
        for (int i = 0; i < loop.size(); ++i) {
            s.points.append({first + i, loop[i].x(), loop[i].y()});
            Fluid::SketchEntity edge;
            edge.id = first + i;
            edge.kind = Fluid::EntityKind::Line;
            edge.a = first + i;
            edge.b = first + (i + 1) % loop.size();
            s.entities.append(edge);
        }
    }
    return s;
}
struct Options {
    QString bond = "0";          // dimensionless Bond along +y
    QString from = "0.8";        // sweep start fill (the geometry stays seeded at .8)
    QString to = "0.75";
    bool finite = false;         // an older finite-plate obstacle instead of Zero (vane)
};
// Empty on success; otherwise the command refusal.
inline QString build(Fluid::FluidDesign *out, const Options &o = {})
{
    using namespace Fluid;
    auto d = FluidDesign::empty();
    d.id = stableId("design");
    d.name = "Zero-vane homework tank";
    d.units.system = "dimensionless";
    d.fluids[0].id = stableId("fluid/liquid");
    d.fluids[0].name = "Liquid";
    d.fluids[0].density = "1";
    d.fluids[1].id = stableId("fluid/gas");
    d.fluids[1].name = "Gas";
    d.fluids[1].density = "0";
    d.fluids[1].tension = "1";
    d.gravity.enabled = true;
    d.gravity.bond = o.bond;
    d.gravity.direction = {"0", "1", "0"};
    d.parameters = {{stableId("parameter/VTANK"), "VTANK", "2*pi*0.6+4/3*pi*0.5", false},
                    {stableId("parameter/SH"), "SH", "(1-0.8)*VTANK/(4*(0.9^2-0.3^2))", false}};
    const QVector<QPointF> outer{{0.9, 0}, {0, 0.9}, {-0.9, 0}, {0, -0.9}};
    const QVector<QPointF> hole{{0.3, 0}, {0, 0.3}, {-0.3, 0}, {0, -0.3}};
    const QVector<QPointF> vane{{0, -1.3}, {1.3, -1.3}, {1.3, -0.6}, {0.15, -0.6},
                                {0.15, 0.95}, {1.3, 0.95}, {1.3, 1.3}, {0, 1.3}};
    d.sketches = {polygonSketch("Gas annulus", SketchPlane::XY, {outer, hole}),
                  polygonSketch("Vane outline", SketchPlane::XZ, {vane})};
    QString why;
    CommandContext tankContext;
    tankContext.newId = stableId("feature/tank");
    auto next = applyCommand(d, CommandKind::DomedTank,
        {{"name", "Tank"}, {"radius", "1"}, {"length", "1.2"}, {"low_aspect", "0.5"}, {"high_aspect", "0.5"}, {"wall", "0.05"}},
        tankContext, &why);
    if (!next)
        return "Domed tank: " + why;
    d = *next;
    // The homework baseline predates D-270's CONVEX default for new tanks.
    for (auto &f : d.features)
        if (f.id == tankContext.newId)
            f.convex = false;
    CommandContext gasContext;
    gasContext.newId = stableId("feature/gas");
    gasContext.sketch = d.sketches[0].id;
    next = applyCommand(d, CommandKind::Extrude,
        {{"name", "Gas"}, {"role", "Gas"}, {"fluid", "Gas"}, {"distance", "2*SH"}, {"symmetric", "true"}},
        gasContext, &why);
    if (!next)
        return "Extrude: " + why;
    d = *next;
    // Shell's role_obstacle operation on a selected sketch makes this record.
    Feature obstacle;
    obstacle.id = stableId("feature/vanes");
    obstacle.name = "Vanes";
    obstacle.kind = FeatureKind::Plate;
    obstacle.role = Role::Obstacle;
    obstacle.sketch = d.sketches[1].id;
    obstacle.dims = {{"profile_index", "0"}, {"copies", "4"}};
    if (o.finite)
        obstacle.dims["half_thickness"] = "0.02";
    else
        obstacle.dims["thickness"] = "zero";
    d.features.append(obstacle);
    d.angles = {{d.fluids[1].id, tankContext.newId, "0"}};
    d.sweep.body = gasContext.newId;
    d.sweep.from = o.from;
    d.sweep.to = o.to;
    d.sweep.step = "0.05";
    d.sweep.pushes = {{"1", "0", "0"}};
    d.sweep.pushBond = "0.1";
    d.sweep.maxIterations = 2000;
    *out = d;
    return {};
}
}
