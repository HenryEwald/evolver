// gui/tests/test_splinesketch.cpp
#include "unit.h"
#include "fluid/sketchcontroller.h"
#include "fluid/sketchgeom.h"
#include "fluid/profiles.h"
#include "fluid/geometry.h"
#include "fluid/units.h"
#include "fluid/generator.h"
#include <cmath>
using namespace Fluid;

namespace {
SketchEntity spline(int id, QVector<int> fit, QVector<int> handles = {})
{
    SketchEntity e{id, EntityKind::Spline};
    e.fit = fit;
    e.handles = handles.isEmpty() ? QVector<int>(fit.size(), -1) : handles;
    e.a = fit.first();
    e.b = fit.last();
    return e;
}

double cross(QPointF a, QPointF b)
{
    return a.x() * b.y() - a.y() * b.x();
}

QPointF endTangent(const Sketch &s, int entity, bool atEnd)
{
    const auto segments = splineSegments(s, *findEntity(s, entity));
    return atEnd ? cubicDerivative(segments.last(), 1) : cubicDerivative(segments.first(), 0);
}

double endCurvature(const Sketch &s, int entity, bool atEnd)
{
    const auto segments = splineSegments(s, *findEntity(s, entity));
    const CubicSegment &piece = atEnd ? segments.last() : segments.first();
    const double t = atEnd ? 1 : 0;
    const QPointF d1 = cubicDerivative(piece, t);
    const QPointF d2 = cubicSecond(piece, t);
    return cross(d1, d2) / std::pow(std::hypot(d1.x(), d1.y()), 3);
}
}

UNIT_SUITE(splineSketch)
{
    const Evaluator evaluator(FluidDesign::empty());
    {
        for (const QVector<int> &handles : {QVector<int>{3, -1, -1, -1}, QVector<int>{-1, -1, -1, 4}, QVector<int>{3, -1, -1, 4}}) {
            Sketch s;
            s.points = {{0, 0, 0}, {1, 4, 0}, {2, 0, 4}, {3, 1, 0}, {4, 1, -1}};
            s.entities = {spline(0, {0, 1, 2, 0}, handles)};
            const QPointF t = endTangent(s, 0, true);
            const double k = endCurvature(s, 0, true);
            const double r = 1 / std::fabs(k);
            const QPointF centre = QPointF(-t.y(), t.x()) * (r / std::hypot(t.x(), t.y()));
            s.points.append({5, centre.x(), centre.y()});
            s.entities.append({1, EntityKind::Circle, -1, -1, 5, r});
            for (const auto &point : s.points)
                s.constraints.append({nextConstraintId(s), ConstraintKind::Fixed, {point.id}, QString::number(point.x, 'g', 17) + "," + QString::number(point.y, 'g', 17)});
            s.constraints.append({nextConstraintId(s), ConstraintKind::Radius, {1}, QString::number(r, 'g', 17)});
            s.constraints.append({nextConstraintId(s), ConstraintKind::Curvature, {0, 1}, "end,start,+"});
            const auto result = solve(s, evaluator);
            u.check(result.status != SketchStatus::Conflicting && result.residual < 1e-12, "closed solver end derivatives agree with sampled geometry for separate endpoint handles");
            u.near(std::fabs(endCurvature(s, 0, true)), 1 / r, 1e-9, "sampled closed end curvature satisfies solved circle constraint");
        }
    }
    {
        Sketch s;
        s.points = {{0, 0, 0}, {1, 4, 2}, {2, 8, 0}};
        s.entities = {spline(0, {0, 1, 2})};
        SketchController controller(s, [](const NewParameters &) { return Evaluator(FluidDesign::empty()); },
            [](const Sketch &, const QString &, int, const NewParameters &) {});
        controller.setPixelsPerUnit(10);
        controller.press({-3, -3}, Qt::NoModifier);
        controller.move({11, 5}, Qt::NoModifier);
        controller.release({11, 5}, Qt::NoModifier);
        u.check(controller.view().selection.entities == QVector<int>{0}, "window select picks a spline fully inside");
    }
    {
        // A line ending where a spline starts; Tangent turns the spline's
        // start toward the line while the line stays horizontal.
        Sketch s;
        s.points = {{0, 0, 0}, {1, -10, 0}, {2, 5, 4}, {3, 10, 1}};
        s.entities = {{0, EntityKind::Line, 1, 0}, spline(1, {0, 2, 3})};
        s.constraints = {{0, ConstraintKind::Fixed, {0}, "0,0"}, {1, ConstraintKind::Fixed, {1}, "-10,0"},
                         {2, ConstraintKind::Fixed, {3}, "10,1"}};
        QString why;
        auto made = constraintsForSelection(s, ConstraintKind::Tangent, {{}, {1, 0}, {}}, 3, &why);
        u.check(made.size() == 1 && made[0].expression == "start,end,+", "tangent between a spline and a line names the shared ends: " + why + made.value(0).expression);
        s.constraints += made;
        const auto result = solve(s, evaluator);
        u.check(result.status != SketchStatus::Conflicting && result.residual < 1e-12, "spline end tangent to a line solves");
        const QPointF t = endTangent(s, 1, false);
        u.check(std::fabs(t.y()) < 1e-10 * std::hypot(t.x(), t.y()), "the spline leaves the shared point along the line");
        u.check(danglingReferences(s).isEmpty(), "no dangling references after the tangent");
    }
    {
        // Curvature with an arc: the spline's end curvature becomes 1/r.
        Sketch s;
        s.points = {{0, 0, 0}, {1, 0, -4}, {2, 4, 0}, {3, 7, 3}, {4, 10, 3}};
        SketchEntity arc{0, EntityKind::Arc, 2, 0, 1, 4};
        s.entities = {arc, spline(1, {2, 3, 4})};
        s.constraints = {{0, ConstraintKind::Fixed, {0}, "0,0"}, {1, ConstraintKind::Fixed, {1}, "0,-4"},
                         {2, ConstraintKind::Fixed, {4}, "10,3"}, {3, ConstraintKind::Radius, {0}, "4"}};
        QString why;
        auto made = constraintsForSelection(s, ConstraintKind::Curvature, {{}, {1, 0}, {}}, 4, &why);
        u.check(made.size() == 1 && made[0].kind == ConstraintKind::Curvature, "curvature between a spline and an arc is offered: " + why);
        s.constraints += made;
        const auto result = solve(s, evaluator);
        u.check(result.status != SketchStatus::Conflicting && result.residual < 1e-10, "curvature continuity with an arc solves");
        u.near(std::fabs(endCurvature(s, 1, false)), 0.25, 1e-9, "spline start curvature equals 1/r");
        const QPointF radial = pointPosition(s, 2) - pointPosition(s, 1);
        const QPointF t = endTangent(s, 1, false);
        u.check(std::fabs(radial.x() * t.x() + radial.y() * t.y()) < 1e-9 * std::hypot(t.x(), t.y()) * 4, "spline start is tangent to the arc");
    }
    {
        Sketch s;
        s.points = {{0, 0, 0}, {1, 4, 2}, {2, 8, 0}, {3, 3, 0}};
        s.entities = {spline(0, {0, 1, 2})};
        QString why;
        auto refused = constraintsForSelection(s, ConstraintKind::Equal, {{}, {0}, {}}, 0, &why);
        u.check(refused.isEmpty() && why.contains("Splines"), "splines refuse constraints other than tangent and curvature");
        u.check(why.contains("Constrain a fit point instead"), "the selection refusal tells the user to constrain a fit point: " + why);
        {
            Sketch onSpline = s;
            onSpline.constraints.append({nextConstraintId(onSpline), ConstraintKind::PointOnEntity, {3, 0}, {}});
            const auto onResult = solve(onSpline, evaluator);
            u.check(onResult.status == SketchStatus::Conflicting, "the solver refuses a point on a spline");
        }
        {
            Sketch noSpline;
            noSpline.points = {{0, 0, 0}, {1, 4, 0}, {2, 0, 0}, {3, 2, 2}, {4, 0, 2}};
            noSpline.entities = {{0, EntityKind::Line, 0, 1}, {1, EntityKind::Arc, 3, 4, 2, 0}};
            noSpline.constraints.append({nextConstraintId(noSpline), ConstraintKind::Curvature, {0, 1}, "end,start,+"});
            const auto curveResult = solve(noSpline, evaluator);
            u.check(curveResult.status == SketchStatus::Conflicting, "a curvature constraint without a spline is refused, not read out of bounds");
        }
        refused = constraintsForSelection(s, ConstraintKind::Coincident, {{3}, {0}, {}}, 0, &why);
        u.check(refused.isEmpty(), "a point cannot be put on a spline");
        SnapQuery query;
        query.cursor = QPointF(4.05, 1.97);
        query.pixelsPerUnit = 10;
        const Snap fitSnap = findSnap(s, query, {});
        u.check(fitSnap.kind == SnapKind::Endpoint && fitSnap.pointId == 1, "an interior fit point snaps as an endpoint");
        query.cursor = splinePoint(splineSegments(s, s.entities[0]), 0.3) + QPointF(0, 0.3);
        const Snap curveSnap = findSnap(s, query, {});
        u.check(curveSnap.kind == SnapKind::OnCurve && curveSnap.entityId == 0, "a spline offers on-curve snaps");
        Sketch withLine = s;
        withLine.points.append({4, 0, 5});
        withLine.entities.append({1, EntityKind::Line, 3, 4});
        const auto inferred = inferLine(withLine, 1, curveSnap, Snap{}, -1, 0);
        bool onSpline = false;
        for (const auto &c : inferred)
            onSpline |= c.kind == ConstraintKind::PointOnEntity;
        u.check(!onSpline, "an on-curve snap to a spline infers no point-on-entity");
    }
    {
        // Deleting a handle resets it; deleting a fit point deletes the spline.
        Sketch s;
        s.points = {{0, 0, 0}, {1, 4, 2}, {2, 8, 0}, {3, 5, 3}};
        s.entities = {spline(0, {0, 1, 2}, {-1, 3, -1})};
        SketchController controller(s, [](const NewParameters &) { return Evaluator(FluidDesign::empty()); },
                                    [](const Sketch &, const QString &, int, const NewParameters &) {});
        controller.setPixelsPerUnit(10);
        controller.move({5, 3}, Qt::NoModifier);
        controller.press({5, 3}, Qt::NoModifier);
        controller.release({5, 3}, Qt::NoModifier);
        controller.key(Qt::Key_Delete, Qt::NoModifier);
        u.check(controller.sketch().entities.size() == 1 && controller.sketch().entities[0].handles[1] == -1, "deleting a handle makes the tangent automatic");
        u.check(!findPoint(controller.sketch(), 3), "the handle point is removed");
        controller.move({4, 2}, Qt::NoModifier);
        controller.press({4, 2}, Qt::NoModifier);
        controller.release({4, 2}, Qt::NoModifier);
        controller.key(Qt::Key_Delete, Qt::NoModifier);
        u.check(controller.sketch().entities.isEmpty() && controller.sketch().points.size() == 1, "deleting a fit point deletes the spline and its orphan points");
    }
    {
        // This narrow excursion above y=0 is between the 32-step samples,
        // but is sampled at t=1/64 and crosses the profile's horizontal edge.
        const double peak = 1.0 / 64;
        const double y0 = 0.0001 - peak * peak;
        const double y1 = 0.0001 - (1 - peak) * (1 - peak);
        Sketch s;
        s.points = {{0, 0, y0}, {1, 1, y1}, {2, 1, 0}, {3, 0, 0},
            {4, 1.0 / 3, y0 + 2 * peak / 3}, {5, 4.0 / 3, y1 - 2 * (1 - peak) / 3}};
        s.entities = {spline(0, {0, 1}, {4, 5}), {1, EntityKind::Line, 1, 2},
            {2, EntityKind::Line, 2, 3}, {3, EntityKind::Line, 3, 0}};
        QStringList errors;
        u.check(profiles(s, &errors).isEmpty() && errors.contains("profile crosses itself"), "64-per-piece crossing samples refuse an excursion missed by 32 intervals");
    }
    {
        // A closed four-point spline is a profile; its area is the exact
        // Bezier area; extruded, its volume is area x distance.
        Sketch s;
        s.id = "sk";
        s.points = {{0, 0, 0}, {1, 4, 0}, {2, 4, 3}, {3, 0, 3}};
        auto closed = spline(0, {0, 1, 2, 3, 0});
        s.entities = {closed};
        QStringList errors;
        const auto ps = profiles(s, &errors);
        u.check(ps.size() == 1 && errors.isEmpty(), "a closed spline is a profile: " + errors.join(';'));
        // Independent power-basis antiderivative of (x y' - y x') / 2.
        double exact = 0;
        for (const auto &piece : splineSegments(s, closed)) {
            const QVector<QPointF> coefficients = {piece.p0, (piece.c0 - piece.p0) * 3,
                (piece.c1 - piece.c0 * 2 + piece.p0) * 3,
                piece.p1 - piece.c1 * 3 + piece.c0 * 3 - piece.p0};
            for (int i = 0; i < 4; ++i)
                for (int j = 1; j < 4; ++j)
                    exact += cross(coefficients[i], coefficients[j]) * j / (2 * (i + j));
        }
        double polygon = 0;
        const auto samples = entitySamples(s, closed, 2000);
        for (int i = 0; i + 1 < samples.size(); ++i)
            polygon += cross(samples[i], samples[i + 1]) / 2;
        u.check(std::fabs(polygon - exact) < 1e-6 * std::fabs(exact), QString("closed spline area matches a fine polygon (%1 vs %2)").arg(polygon, 0, 'g', 12).arg(exact, 0, 'g', 12));
        FluidDesign d = FluidDesign::empty();
        d.units.length = "m";
        d.sketches = {s};
        Feature f;
        f.id = "f";
        f.name = "Spline drop";
        f.kind = FeatureKind::Extrude;
        f.role = Role::Liquid;
        f.sketch = "sk";
        f.distance = "2";
        f.dims["profile_index"] = "0";
        d.features = {f};
        QStringList diagnostics;
        const auto solids = evaluate(d, &diagnostics);
        u.check(solids.size() == 1 && diagnostics.isEmpty(), "extruded closed spline evaluates: " + diagnostics.join(';'));
        if (!solids.isEmpty()) {
            u.near(solids[0].volume, std::fabs(exact) * 2, 1e-12 * std::fabs(exact), "extruded spline volume is area x distance");
            int freeform = 0;
            for (const auto &face : solids[0].faces)
                freeform += face.surface.type == SurfaceType::Freeform;
            u.check(freeform == 1 && solids[0].faces.size() == 3, QString("a closed spline makes one freeform side face and two caps (%1 freeform of %2)").arg(freeform).arg(solids[0].faces.size()));
        }
    }
    {
        Sketch s;
        s.id = "wallSketch";
        s.points = {{0, 0, 0}, {1, 4, 0}, {2, 4, 3}, {3, 0, 3}};
        s.entities = {spline(0, {0, 1, 2, 3, 0})};
        FluidDesign d = FluidDesign::empty();
        d.units.length = "m";
        d.sketches = {s};
        Feature wall;
        wall.id = "wall";
        wall.kind = FeatureKind::Extrude;
        wall.role = Role::Wall;
        wall.sketch = s.id;
        wall.distance = "2";
        wall.dims["profile_index"] = "0";
        Feature liquid = wall;
        liquid.id = "liquid";
        liquid.role = Role::Liquid;
        liquid.fluid = d.fluids[1].id;
        d.features = {wall, liquid};
        const auto generated = generate(d);
        u.check(generated.errors.contains("spline walls need the R6 wall representation"), "Freeform wetted walls are explicitly refused before generation");
    }
    {
        // Revolve a profile with a spline side about the y axis line and
        // compare the volume with Simpson integration of pi rho^2 ds.
        Sketch s;
        s.id = "rv";
        s.points = {{0, 0, 0}, {1, 0, 4}, {2, 2, 0}, {3, 3, 1.5}, {4, 2.5, 4}, {5, 1.5, 2.5}};
        s.entities = {{0, EntityKind::Line, 1, 0}, {1, EntityKind::Line, 0, 2}, spline(2, {2, 3, 5, 4}), {3, EntityKind::Line, 4, 1}};
        FluidDesign d = FluidDesign::empty();
        d.units.length = "m";
        d.sketches = {s};
        Feature f;
        f.id = "r";
        f.name = "Revolved spline";
        f.kind = FeatureKind::Revolve;
        f.role = Role::Liquid;
        f.sketch = "rv";
        f.axisEntity = 0;
        f.dims["profile_index"] = "0";
        d.features = {f};
        QStringList diagnostics;
        const auto solids = evaluate(d, &diagnostics);
        u.check(solids.size() == 1 && diagnostics.isEmpty(), "revolved spline profile evaluates: " + diagnostics.join(';'));
        // Volume = sweep/2 integral rho^2 ds along the boundary (Pappus/Green),
        // checked with Simpson on the spline plus the exact line parts.
        const auto segments = splineSegments(s, s.entities[2]);
        const int n = 20000;
        double spl = 0;
        for (const auto &piece : segments) {
            for (int i = 0; i <= n; ++i) {
                const double t = double(i) / n;
                const double w = (i == 0 || i == n) ? 1 : (i % 2 ? 4 : 2);
                const QPointF p = cubicPoint(piece, t);
                const QPointF dp = cubicDerivative(piece, t);
                spl += w * p.x() * p.x() * dp.y();
            }
        }
        spl /= 3.0 * n;
        // Line from (0,0) to (2,0): ds = 0 contributes nothing; line (2.5,4) to (0,4) likewise.
        const double expected = std::fabs(M_PI * spl);
        if (!solids.isEmpty())
            u.check(std::fabs(solids[0].volume - expected) < 1e-9 * expected, QString("revolved spline volume matches Simpson (%1 vs %2)").arg(solids[0].volume, 0, 'g', 17).arg(expected, 0, 'g', 17));
    }
}
