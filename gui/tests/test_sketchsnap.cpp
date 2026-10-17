// gui/tests/test_sketchsnap.cpp
#include "unit.h"
#include "fluid/sketchsnap.h"
#include <cmath>
using namespace Fluid;

static Sketch sample()
{
    Sketch s;
    s.points = {{0, 0, 0}, {1, 10, 0}, {2, 20, 0}, {3, 17, -10}, {4, 17, 10}};
    s.entities = {{0, EntityKind::Line, 0, 1}, {1, EntityKind::Circle, -1, -1, 2, 5}, {2, EntityKind::Line, 3, 4}};
    return s;
}

UNIT_SUITE(sketchSnap)
{
    const SnapSettings all;
    auto at = [&](QPointF p, double ppu) {
        SnapQuery q;
        q.cursor = p;
        q.pixelsPerUnit = ppu;
        return findSnap(sample(), q, all);
    };
    Snap s = at({0.3, 0.2}, 10);
    u.check(s.kind == SnapKind::Endpoint && s.pointId == 0, "endpoint within 10 px");
    s = at({5, 0.5}, 10);
    u.check(s.kind == SnapKind::Midpoint && s.entityId == 0, "line midpoint");
    u.near(s.point.x(), 5, 1e-12, "midpoint x");
    s = at({20.2, -0.3}, 10);
    u.check(s.kind == SnapKind::Centre && s.pointId == 2, "circle centre");
    s = at({17.3, 4.2}, 10);
    u.check(s.kind == SnapKind::Intersection && s.otherEntityId >= 0, "line-circle intersection");
    u.near(s.point.x(), 17, 1e-12, "intersection x");
    u.near(s.point.y(), 4, 1e-12, "intersection y");
    s = at({7.3, 0.6}, 10);
    u.check(s.kind == SnapKind::OnCurve && s.entityId == 0, "on-curve beats the grid");
    u.near(s.point.y(), 0, 1e-12, "on-curve projects onto the line");
    s = at({30.4, 7.6}, 10);
    u.check(s.kind == SnapKind::Grid, "grid when nothing is near");
    u.near(s.point.x(), 30, 1e-12, "grid x");
    u.near(s.point.y(), 8, 1e-12, "grid y");
    s = at({5, 5}, 1);
    u.check(s.kind == SnapKind::Midpoint, "nearest point snap wins at a 10-unit radius");
    s = at({0.3, 0.2}, 1000);
    u.check(s.kind == SnapKind::Grid, "the radius shrinks as zoom grows");
    // Decimal grid values are the nearest doubles (zero-vane fixture corners on the 0.05 grid).
    for (const double value : {0.15, 0.95, -0.6, 1.3, 0.3, 0.9}) {
        s = at({value + 0.004, -value - 0.004}, 200);
        u.check(s.kind == SnapKind::Grid && s.point.x() == value && s.point.y() == -value,
                QString("0.05 grid lands exactly on %1").arg(value, 0, 'g', 17));
    }

    SnapSettings off;
    off.enabled = false;
    SnapQuery q;
    q.cursor = {0.3, 0.2};
    q.pixelsPerUnit = 10;
    s = findSnap(sample(), q, off);
    u.check(s.kind == SnapKind::None && s.point == QPointF(0.3, 0.2), "Shift suspends snapping");
    q.ignorePoint = 0;
    s = findSnap(sample(), q, all);
    u.check(!(s.kind == SnapKind::Endpoint && s.pointId == 0), "a dragged point does not snap to itself");

    Sketch circle;
    circle.points = {{0, 20, 0}};
    circle.entities = {{0, EntityKind::Circle, -1, -1, 0, 5}};
    SnapQuery t;
    t.cursor = {17.6, 4.5};
    t.pixelsPerUnit = 10;
    t.from = QPointF(10, 0);
    s = findSnap(circle, t, all);
    u.check(s.kind == SnapKind::Tangent && s.entityId == 0, "tangent from the pending start");
    u.near(s.point.x(), 17.5, 1e-12, "tangent x");
    u.near(s.point.y(), 2.5 * std::sqrt(3.0), 1e-12, "tangent y");

    u.near(adaptiveGridStep(10), 1, 1e-12, "10 px per unit: step 1");
    u.near(adaptiveGridStep(4), 2, 1e-12, "4 px per unit: step 2");
    u.near(adaptiveGridStep(3), 5, 1e-12, "3 px per unit: step 5");
    u.near(adaptiveGridStep(1000), 0.01, 1e-15, "1000 px per unit: step 0.01");
    u.near(adaptiveGridStep(0.001), 10000, 1e-8, "0.001 px per unit: step 10000");
    u.check(adaptiveGridStep(0) == 1 && adaptiveGridStep(NAN) == 1, "degenerate zoom falls back to 1");
    u.near(distanceToEntity(sample(), 1, {20, 8}), 3, 1e-12, "distance to a circle");
}
