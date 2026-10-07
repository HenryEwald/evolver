// gui/tests/test_sketchinfer.cpp
#include "unit.h"
#include "fluid/sketchinfer.h"
#include "fluid/sketchsolver.h"
#include <cmath>
using namespace Fluid;

static Sketch withLine(QPointF a, QPointF b)
{
    Sketch s;
    s.points = {{0, a.x(), a.y()}, {1, b.x(), b.y()}};
    s.entities = {{0, EntityKind::Line, 0, 1}};
    return s;
}

static bool has(const QVector<SketchConstraint> &list, ConstraintKind kind)
{
    for (const auto &c : list)
        if (c.kind == kind)
            return true;
    return false;
}

UNIT_SUITE(sketchInfer)
{
    const Snap none;
    auto r = inferLine(withLine({0, 0}, {10, 0.2}), 0, none, none, -1, 7);
    u.check(r.size() == 1 && r[0].kind == ConstraintKind::Horizontal && r[0].id == 7, "nearly horizontal infers Horizontal with the next id");
    r = inferLine(withLine({0, 0}, {0.1, 10}), 0, none, none, -1, 0);
    u.check(has(r, ConstraintKind::Vertical), "nearly vertical infers Vertical");
    r = inferLine(withLine({0, 0}, {10, 10}), 0, none, none, -1, 0);
    u.check(r.isEmpty(), "a diagonal infers nothing");
    r = inferLine(withLine({0, 0}, {10, 0.2}), 0, none, none, -1, 0, -1);
    u.check(r.isEmpty(), "negative tolerance disables alignment inference");

    Snap onCurve;
    onCurve.kind = SnapKind::OnCurve;
    onCurve.entityId = 5;
    r = inferLine(withLine({0, 0}, {10, 10}), 0, onCurve, none, -1, 0);
    u.check(r.size() == 1 && r[0].kind == ConstraintKind::PointOnEntity && r[0].refs == QVector<int>({0, 5}), "on-curve start infers point-on-entity");

    Sketch chain;
    chain.points = {{0, 0, 0}, {1, 8.660254, 5}, {2, 8.660254 - 5.15, 5 + 8.57}};
    chain.entities = {{0, EntityKind::Line, 0, 1}, {1, EntityKind::Line, 1, 2}};
    r = inferLine(chain, 1, none, none, 0, 0);
    u.check(r.size() == 1 && r[0].kind == ConstraintKind::Perpendicular && r[0].refs == QVector<int>({0, 1}), "perpendicular to the previous line");

    Sketch tangent;
    tangent.points = {{0, 10, 0}, {1, 0, 0}, {2, 0, 5}};
    tangent.entities = {{0, EntityKind::Circle, -1, -1, 2, 5}, {1, EntityKind::Line, 0, 1}};
    Snap touch;
    touch.kind = SnapKind::Tangent;
    touch.entityId = 0;
    r = inferLine(tangent, 1, none, touch, -1, 0);
    u.check(has(r, ConstraintKind::Tangent) && has(r, ConstraintKind::PointOnEntity) && has(r, ConstraintKind::Horizontal), "tangent end infers tangent, on-circle and horizontal");
    tangent.constraints = r;
    tangent.constraints.append({10, ConstraintKind::Fixed, {2}, "0,5"});
    tangent.constraints.append({11, ConstraintKind::Radius, {0}, "5"});
    FluidDesign d = FluidDesign::empty();
    const auto solved = solve(tangent, Evaluator(d));
    u.check(solved.residual < 1e-10, "inferred constraints agree with the drawn geometry");

    Sketch box;
    box.points = {{0, 0, 0}, {1, 4, 0}, {2, 4, 3}, {3, 0, 3}};
    box.entities = {{0, EntityKind::Line, 0, 1}, {1, EntityKind::Line, 1, 2}, {2, EntityKind::Line, 2, 3}, {3, EntityKind::Line, 3, 0}};
    QString why;
    SketchSelection two;
    two.entities = {0, 1};
    auto made = constraintsForSelection(box, ConstraintKind::Perpendicular, two, 3, &why);
    u.check(made.size() == 1 && made[0].refs == QVector<int>({0, 1}) && made[0].id == 3, "two lines: perpendicular");
    SketchSelection lines;
    lines.entities = {0, 2};
    made = constraintsForSelection(box, ConstraintKind::Horizontal, lines, 0, &why);
    u.check(made.size() == 2, "Horizontal applies to each selected line");
    SketchSelection points;
    points.points = {0, 2};
    made = constraintsForSelection(box, ConstraintKind::Horizontal, points, 0, &why);
    u.check(made.size() == 1 && made[0].kind == ConstraintKind::VerticalDistance && made[0].expression == "0", "two points: horizontal alignment");
    SketchSelection pointLine;
    pointLine.points = {2};
    pointLine.entities = {0};
    made = constraintsForSelection(box, ConstraintKind::Midpoint, pointLine, 0, &why);
    u.check(made.size() == 1 && made[0].refs == QVector<int>({2, 0}), "point and line: midpoint");
    made = constraintsForSelection(box, ConstraintKind::Parallel, pointLine, 0, &why);
    u.check(made.isEmpty() && !why.isEmpty(), "refusal says why");
    u.check(!constraintApplicable(box, ConstraintKind::Concentric, two), "button disabled when the selection does not fit");
    SketchSelection fix;
    fix.points = {1};
    made = constraintsForSelection(box, ConstraintKind::Fixed, fix, 0, &why);
    u.check(made.size() == 1 && made[0].expression == "4,0", "Fixed stores the current position");
    u.check(nextConstraintId(box) == 0 && nextPointId(box) == 4 && nextEntityId(box) == 4, "next ids");
}
