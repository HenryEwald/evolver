#include "unit.h"
#include "fluid/sketchedit.h"
#include "fluid/sketchgeom.h"
#include "fluid/sketchsolver.h"
#include <QJsonDocument>
using namespace Fluid;

static Sketch crossed()
{
    Sketch s;
    s.points = {{0, 0, 0}, {1, 10, 0}, {2, 3, -2}, {3, 3, 2}, {4, 7, -2}, {5, 7, 2}};
    s.entities = {{0, EntityKind::Line, 0, 1}, {1, EntityKind::Line, 2, 3}, {2, EntityKind::Line, 4, 5}};
    return s;
}

UNIT_SUITE(sketchedit)
{
    QString why;
    const auto s = crossed();
    const auto cuts = curveIntersections(s, 0);
    u.check(cuts.size() == 2, "line has two intersections");
    if (cuts.size() == 2) {
        u.near(cuts[0], 0.3, 1e-12, "first parameter");
        u.near(cuts[1], 0.7, 1e-12, "second parameter");
    }
    auto valid = [&](std::optional<Sketch> result, const QString &name) {
        u.check(result.has_value(), name + " succeeds: " + why);
        if (result) {
            u.check(danglingReferences(*result).isEmpty(), name + " has no dangling refs");
            Sketch solved = *result;
            u.check(solve(solved, Evaluator(FluidDesign::empty())).status != SketchStatus::Conflicting, name + " solves");
        }
        return result;
    };
    auto trimmed = valid(trimEntity(s, 0, {5, 0}, &why), "trim middle");
    if (trimmed) {
        u.check(trimmed->entities.size() == 4, "two remaining line pieces");
        u.near(pointAt(*trimmed, findEntity(*trimmed, 0)->b).x(), 3, 1e-10, "first piece ends exactly at cutter");
        const auto &last = trimmed->entities.last();
        u.near(pointAt(*trimmed, last.a).x(), 7, 1e-10, "second piece starts exactly at cutter");
        u.check(trimmed->constraints.size() == 3, "collinear and two incidence constraints");
    }
    auto shortLine = valid(trimEntity(s, 0, {1, 0}, &why), "trim free side");
    if (shortLine)
        u.near(pointAt(*shortLine, findEntity(*shortLine, 0)->a).x(), 3, 1e-10, "free side shortened");
    auto isolated = s;
    isolated.entities.resize(1);
    auto deleted = valid(trimEntity(isolated, 0, {5, 0}, &why), "isolated trim");
    if (deleted)
        u.check(deleted->entities.isEmpty() && deleted->points.isEmpty(), "isolated entity and orphan points deleted");
    auto broken = valid(breakEntity(s, 0, {5, 0}, &why), "break middle");
    if (broken) {
        u.check(broken->entities.size() == 5, "break retains three pieces");
        QVector<QPair<double, double>> spans;
        for (const auto &entity : broken->entities)
            if (entity.id != 1 && entity.id != 2)
                spans.append({pointAt(*broken, entity.a).x(), pointAt(*broken, entity.b).x()});
        std::sort(spans.begin(), spans.end());
        u.check(spans == QVector<QPair<double, double>>{{0, 3}, {3, 7}, {7, 10}}, "break retains all exact intervals");
    }
    Sketch far;
    far.points = {{0, 0, 0}, {1, 2, 0}, {2, 5, -2}, {3, 5, 2}};
    far.entities = {{0, EntityKind::Line, 0, 1}, {1, EntityKind::Line, 2, 3}};
    auto extended = valid(extendEntity(far, 0, {2, 0}, &why), "extend line");
    if (extended)
        u.near(pointAt(*extended, 1).x(), 5, 1e-10, "extension reaches far line exactly");
    Sketch ring;
    ring.points = {{0, 0, 0}, {1, 0, -3}, {2, 0, 3}};
    ring.entities = {{0, EntityKind::Circle, -1, -1, 0, 2}, {1, EntityKind::Line, 1, 2}};
    auto arc = valid(trimEntity(ring, 0, {2, 0}, &why), "trim circle");
    if (arc) {
        u.check(findEntity(*arc, 0)->kind == EntityKind::Arc, "circle becomes remaining arc");
        u.near(arcSweep(*arc, *findEntity(*arc, 0)), M_PI, 1e-10, "remaining semicircle");
        u.near(pointAt(*arc, findEntity(*arc, 0)->a).y(), 2, 1e-10, "remaining arc starts at top");
    }
    auto spline = s;
    spline.entities[0].kind = EntityKind::Spline;
    spline.entities[0].fit = {0, 1};
    spline.entities[0].handles = {-1, -1};
    u.check(!trimEntity(spline, 0, {5, 0}, &why) && why == "Break a spline at a fit point", "trim spline refused");
    u.check(!extendEntity(spline, 0, {5, 0}, &why) && why == "Break a spline at a fit point", "extend spline refused");
    u.check(!breakEntity(spline, 0, {5, 0}, &why) && why == "Break a spline at a fit point", "break spline refused");
    u.check(curveIntersections(spline, 0).size() == 2, "sampled spline intersections queryable");
    auto splineCutter = s;
    splineCutter.entities[1].kind = EntityKind::Spline;
    splineCutter.entities[1].fit = {2, 3};
    splineCutter.entities[1].handles = {-1, -1};
    const QByteArray original = QJsonDocument(splineCutter.toJson()).toJson();
    u.check(curveIntersections(splineCutter, 0).size() == 2, "spline cutter hits queryable");
    u.check(!trimEntity(splineCutter, 0, {5, 0}, &why) && why == "Constrain a fit point instead", "spline trim cut refused");
    u.check(!breakEntity(splineCutter, 0, {5, 0}, &why) && why == "Constrain a fit point instead", "spline break cut refused");
    u.check(QJsonDocument(splineCutter.toJson()).toJson() == original, "refused edits leave input bytes unchanged");
    auto shared = far;
    shared.entities[1].a = 1;
    u.check(!extendEntity(shared, 0, {2, 0}, &why) && why.contains("shared"), "shared endpoint extension refused");
    auto linked = far;
    linked.points.append({4, 2, 0});
    linked.points.append({5, 2, 0});
    linked.entities.append({2, EntityKind::Line, 5, 3});
    linked.constraints = {{0, ConstraintKind::Coincident, {1, 4}, {}}, {1, ConstraintKind::Coincident, {4, 5}, {}}};
    const QByteArray linkedBefore = QJsonDocument(linked.toJson()).toJson();
    u.check(!extendEntity(linked, 0, {2, 0}, &why) && why.contains("shared"), "coincident point chain endpoint extension refused");
    u.check(QJsonDocument(linked.toJson()).toJson() == linkedBefore, "coincident refusal preserves input bytes");
    linked.constraints.clear();
    auto unrelated = valid(extendEntity(linked, 0, {2, 0}, &why), "equal coordinates without identity may extend");
    if (unrelated)
        u.near(pointAt(*unrelated, 5).x(), 2, 1e-12, "unlinked neighbor stays in place");
    auto duplicate = s;
    duplicate.entities.append({3, EntityKind::Line, 2, 3});
    u.check(curveIntersections(duplicate, 0).size() == 2, "coincident cutter hits unique");
    auto endpoints = s;
    endpoints.points[2].x = 0;
    endpoints.points[3].x = 0;
    endpoints.points[4].x = 10;
    endpoints.points[5].x = 10;
    u.check(curveIntersections(endpoints, 0).isEmpty(), "target endpoints excluded");

    auto constrained = s;
    constrained.entities.append({3, EntityKind::Line, 1, 5});
    constrained.constraints = {{0, ConstraintKind::Distance, {0, 1}, "10"},
        {1, ConstraintKind::Equal, {0, 1}, {}},
        {2, ConstraintKind::Midpoint, {2, 0}, {}},
        {3, ConstraintKind::Horizontal, {0}, {}},
        {4, ConstraintKind::PointOnEntity, {1, 0}, {}}};
    auto mapped = valid(trimEntity(constrained, 0, {5, 0}, &why), "constraint mapping");
    if (mapped) {
        bool obsolete = false;
        bool horizontal = false;
        bool rehomed = false;
        for (const auto &c : mapped->constraints) {
            obsolete |= c.id <= 2;
            horizontal |= c.id == 3 && c.refs == QVector<int>{0};
            rehomed |= c.id == 4 && c.refs == QVector<int>{1, 4};
        }
        u.check(!obsolete, "changed length distance equal midpoint dropped");
        u.check(horizontal, "other constraint retained on first piece");
        u.check(rehomed, "endpoint incidence rehomed to surviving piece");
    }
    for (ConstraintKind kind : {ConstraintKind::Tangent, ConstraintKind::Curvature}) {
        auto joined = s;
        joined.points.append({6, 12, 0});
        SketchEntity splineEnd;
        splineEnd.id = 3;
        splineEnd.kind = EntityKind::Spline;
        splineEnd.a = 1;
        splineEnd.b = 6;
        splineEnd.fit = {1, 6};
        splineEnd.handles = {-1, -1};
        joined.entities << splineEnd;
        joined.constraints = {{0, kind, {3, 0}, {}}};
        Sketch initial = joined;
        u.check(solve(initial, Evaluator(FluidDesign::empty())).status != SketchStatus::Conflicting, constraintName(kind) + " shared-end fixture solves");
        for (bool trimming : {true, false}) {
            const QString name = (trimming ? "trim " : "break ") + constraintName(kind) + " at spline end";
            auto result = valid(trimming ? trimEntity(joined, 0, {5, 0}, &why) : breakEntity(joined, 0, {5, 0}, &why), name);
            if (result) {
                bool mappedEnd = false;
                for (const auto &constraint : result->constraints)
                    if (constraint.id == 0 && constraint.kind == kind) {
                        const auto *piece = findEntity(*result, constraint.refs[1]);
                        mappedEnd = piece && piece->id != 0 && piece->b == 1 && constraint.refs[0] == 3;
                    }
                u.check(mappedEnd, name + " follows retained shared point identity");
            }
        }
        auto removedJoin = valid(trimEntity(joined, 0, {9, 0}, &why), "trim away " + constraintName(kind) + " join");
        if (removedJoin) {
            bool retainedJoin = false;
            for (const auto &constraint : removedJoin->constraints)
                retainedJoin |= constraint.kind == kind;
            u.check(!retainedJoin && findPoint(*removedJoin, 1), "removed implicit join dropped while spline endpoint remains");
        }
        auto reversedJoin = joined;
        reversedJoin.entities.last().a = 6;
        reversedJoin.entities.last().b = 1;
        reversedJoin.entities.last().fit = {6, 1};
        reversedJoin.constraints[0].refs = {0, 3};
        auto reversedResult = valid(trimEntity(reversedJoin, 0, {5, 0}, &why), "trim reversed " + constraintName(kind) + " join");
        if (reversedResult) {
            bool mappedEnd = false;
            for (const auto &constraint : reversedResult->constraints)
                if (constraint.id == 0 && constraint.kind == kind) {
                    const auto *piece = findEntity(*reversedResult, constraint.refs[0]);
                    mappedEnd = piece && piece->id != 0 && piece->b == 1 && constraint.refs[1] == 3;
                }
            u.check(mappedEnd, "reversed relation follows spline end identity");
        }
        reversedJoin.constraints[0].expression = ",end";
        auto explicitEnd = valid(trimEntity(reversedJoin, 0, {5, 0}, &why), "trim explicitly selected " + constraintName(kind) + " end");
        if (explicitEnd) {
            bool preserved = false;
            for (const auto &constraint : explicitEnd->constraints)
                preserved |= constraint.id == 0 && constraint.kind == kind && constraint.refs == QVector<int>{0, 3} && constraint.expression == ",end";
            u.check(preserved, "explicit end selection remains on first piece");
        }
    }
    auto removed = s;
    removed.constraints = {{0, ConstraintKind::Fixed, {0}, "0,0"}};
    auto removePoint = valid(trimEntity(removed, 0, {1, 0}, &why), "remove constrained endpoint");
    if (removePoint)
        u.check(!findPoint(*removePoint, 0), "constraint on removed point dropped with orphan");
    auto brokenRing = valid(breakEntity(ring, 0, {2, 0}, &why), "break circle");
    if (brokenRing) {
        u.check(brokenRing->entities.size() == 3, "circle break keeps both arcs");
        int concentric = 0;
        int equal = 0;
        for (const auto &c : brokenRing->constraints) {
            concentric += c.kind == ConstraintKind::Concentric;
            equal += c.kind == ConstraintKind::Equal;
        }
        u.check(concentric == 1 && equal == 1, "circle pieces concentric and equal");
    }
    auto loneRing = ring;
    loneRing.entities.resize(1);
    auto deletedRing = valid(trimEntity(loneRing, 0, {2, 0}, &why), "isolated circle trim");
    if (deletedRing)
        u.check(deletedRing->entities.isEmpty() && deletedRing->points.isEmpty(), "isolated circle and orphan centre deleted");
    auto tangentRing = ring;
    tangentRing.points[1].x = 2;
    tangentRing.points[2].x = 2;
    u.check(curveIntersections(tangentRing, 0).size() == 1, "circle tangent gives one unique intersection");
    u.check(!trimEntity(tangentRing, 0, {2, 0}, &why) && why.contains("two"), "one circle hit refused");
    auto dimensionalRing = ring;
    dimensionalRing.constraints = {{0, ConstraintKind::Radius, {0}, "2"}, {1, ConstraintKind::Diameter, {0}, "4"}};
    auto radiusPieces = valid(breakEntity(dimensionalRing, 0, {2, 0}, &why), "break dimensioned circle");
    if (radiusPieces) {
        int dimensions = 0;
        bool originals = true;
        for (const auto &c : radiusPieces->constraints)
            if (c.kind == ConstraintKind::Radius || c.kind == ConstraintKind::Diameter) {
                ++dimensions;
                originals &= c.refs == QVector<int>{0};
            }
        u.check(dimensions == 2 && originals, "radius diameter kept only on first piece");
    }
    auto equalRings = dimensionalRing;
    equalRings.points.append({3, 5, 0});
    equalRings.entities.append({2, EntityKind::Circle, -1, -1, 3, 2});
    equalRings.constraints.append({2, ConstraintKind::Equal, {0, 2}, {}});
    auto retainedEqual = valid(breakEntity(equalRings, 0, {2, 0}, &why), "break equal radius circle");
    if (retainedEqual) {
        bool originalEqual = false;
        for (const auto &c : retainedEqual->constraints)
            originalEqual |= c.id == 2 && c.kind == ConstraintKind::Equal && c.refs == QVector<int>{0, 2};
        u.check(originalEqual, "unchanged radius equality retained on first piece");
    }
    Sketch arcExtend;
    arcExtend.points = {{0, 0, 0}, {1, 2, 0}, {2, 0, 2}, {3, -1, -3}, {4, -1, 3}};
    arcExtend.entities = {{0, EntityKind::Arc, 1, 2, 0, 2}, {1, EntityKind::Line, 3, 4}};
    auto longerArc = valid(extendEntity(arcExtend, 0, {0, 2}, &why), "extend arc end");
    if (longerArc) {
        u.near(pointAt(*longerArc, 2).x(), -1, 1e-10, "arc extension reaches cutter exactly");
        u.near(pointAt(*longerArc, 2).y(), std::sqrt(3.0), 1e-10, "arc extension chooses nearest beyond end");
    }
    auto arcStart = valid(extendEntity(arcExtend, 0, {2, 0}, &why), "extend arc start");
    if (arcStart)
        u.near(pointAt(*arcStart, 1).y(), -std::sqrt(3.0), 1e-10, "arc start extends clockwise");
    auto shortFar = far;
    shortFar.points[1].x = 10;
    shortFar.points[2].x = -5;
    shortFar.points[3].x = -5;
    auto left = valid(extendEntity(shortFar, 0, {0, 0}, &why), "extend line start");
    if (left)
        u.near(pointAt(*left, 0).x(), -5, 1e-10, "line extends along backward ray");

    Sketch rings;
    rings.points = {{0, 0, 0}, {1, 2, 0}};
    rings.entities = {{0, EntityKind::Circle, -1, -1, 0, 2}, {1, EntityKind::Circle, -1, -1, 1, 2}};
    auto ringCuts = curveIntersections(rings, 0);
    u.check(ringCuts.size() == 2, "analytic circle circle intersections");
    if (ringCuts.size() == 2) {
        u.near(ringCuts[0], M_PI / 3, 1e-12, "first circle circle angle");
        u.near(ringCuts[1], 5 * M_PI / 3, 1e-12, "second circle circle angle");
    }
    auto arcTrim = arcExtend;
    arcTrim.points[3].x = 1;
    arcTrim.points[4].x = 1;
    auto quarterTrim = valid(trimEntity(arcTrim, 0, {2, 0}, &why), "trim arc free side");
    if (quarterTrim)
        u.near(arcSweep(*quarterTrim, *findEntity(*quarterTrim, 0)), M_PI / 6, 1e-10, "arc shortened with correct orientation");
    auto arcBreak = valid(breakEntity(arcTrim, 0, {2, 0}, &why), "break arc");
    if (arcBreak)
        u.check(arcBreak->entities.size() == 3, "arc break preserves both pieces");
    auto zeroAngle = ring;
    zeroAngle.points[1] = {1, -3, 0};
    zeroAngle.points[2] = {2, 3, 0};
    auto seamCuts = curveIntersections(zeroAngle, 0);
    u.check(seamCuts.size() == 2 && seamCuts.first() == 0, "circle angle zero is a valid cut");
    auto seamTrim = valid(trimEntity(zeroAngle, 0, {0, -2}, &why), "circle seam trim");
    if (seamTrim)
        u.near(pointAt(*seamTrim, findEntity(*seamTrim, 0)->a).x(), 2, 1e-10, "circle seam keeps CCW upper half");
    auto arcCutter = rings;
    arcCutter.points.append({2, 4, 0});
    arcCutter.points.append({3, 2, 2});
    arcCutter.entities[1].kind = EntityKind::Arc;
    arcCutter.entities[1].a = 2;
    arcCutter.entities[1].b = 3;
    u.check(curveIntersections(arcCutter, 0).isEmpty(), "arc cutter excludes intersections beyond its sweep");
    auto noHit = far;
    noHit.points[2].x = 1;
    noHit.points[3].x = 1;
    u.check(!extendEntity(noHit, 0, {2, 0}, &why) && why.contains("beyond"), "extend refuses cutters within current span");
    auto farSpline = far;
    farSpline.entities[1].kind = EntityKind::Spline;
    farSpline.entities[1].fit = {2, 3};
    farSpline.entities[1].handles = {-1, -1};
    u.check(!extendEntity(farSpline, 0, {2, 0}, &why) && why == "Constrain a fit point instead", "spline extension cut refused");
}
