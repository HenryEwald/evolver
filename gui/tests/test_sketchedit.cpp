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
    Sketch rectangle;
    rectangle.points = {{0, 0, 0}, {1, 0, 20}, {2, 40, 20}, {3, 40, 0}};
    rectangle.entities = {{0, EntityKind::Line, 0, 1}, {1, EntityKind::Line, 1, 2}, {2, EntityKind::Line, 2, 3}, {3, EntityKind::Line, 3, 0}};
    rectangle.constraints = {{0, ConstraintKind::Fixed, {2}, "40,20"}, {1, ConstraintKind::Horizontal, {1}, {}}};
    const auto rectangleBytes = QJsonDocument(rectangle.toJson()).toJson();
    auto fillet = valid(filletCorner(rectangle, 2, 4, "2 * 2", &why), "fillet rectangle");
    if (fillet) {
        const auto &arc = fillet->entities.last();
        u.check(arc.kind == EntityKind::Arc && !findPoint(*fillet, 2), "corner replaced by tangent points and arc");
        u.near(pointAt(*fillet, arc.centre).x(), 36, 1e-12, "fillet centre x");
        u.near(pointAt(*fillet, arc.centre).y(), 16, 1e-12, "fillet centre y");
        u.near(arcSweep(*fillet, arc), M_PI / 2, 1e-12, "fillet uses minor CCW arc");
        for (int id : {1, 2}) {
            const auto &line = *findEntity(*fillet, id);
            const QPointF delta = pointAt(*fillet, line.b) - pointAt(*fillet, line.a);
            u.near(std::hypot(delta.x(), delta.y()), id == 1 ? 36 : 16, 1e-12, "fillet line length");
            const int tangent = line.a == arc.a || line.a == arc.b ? line.a : line.b;
            u.near(QPointF::dotProduct(delta, pointAt(*fillet, tangent) - pointAt(*fillet, arc.centre)), 0, 1e-12, "fillet tangency residual");
        }
        int tangencies = 0;
        bool radiusExpression = false;
        bool removedConstraint = true;
        for (const auto &c : fillet->constraints) {
            tangencies += c.kind == ConstraintKind::Tangent;
            radiusExpression |= c.kind == ConstraintKind::Radius && c.expression == "2 * 2" && c.refs == QVector<int>{arc.id};
            removedConstraint &= c.id != 0;
        }
        u.check(tangencies == 2 && radiusExpression && removedConstraint, "fillet tangency radius expression and corner cleanup");
        Sketch probe = *fillet;
        u.check(solve(probe, Evaluator(FluidDesign::empty())).status != SketchStatus::Redundant, "a fillet is not Redundant");
    }
    u.check(!filletCorner(rectangle, 2, 20, "20", &why), "fillet equal to short line refused");
    u.check(!filletCorner(rectangle, 2, 30, "30", &why), "oversized fillet refused");
    u.check(!filletCorner(rectangle, 2, -1, "-1", &why), "negative fillet refused");
    u.check(QJsonDocument(rectangle.toJson()).toJson() == rectangleBytes, "fillet input unchanged");
    auto offset = valid(offsetChain(rectangle, {0, 2, 1, 3}, 2, &why), "offset clockwise rectangle");
    if (offset) {
        u.check(offset->entities.size() == 8, "offset adds copied chain");
        double minX = 0;
        double maxX = 40;
        double minY = 0;
        double maxY = 20;
        for (int i = 4; i < 8; ++i) {
            const auto &line = offset->entities[i];
            const auto &next = offset->entities[4 + (i - 3) % 4];
            u.check(line.b == next.a, "offset rectangle shared corners");
            const QPointF p = pointAt(*offset, line.a);
            minX = std::min(minX, p.x());
            maxX = std::max(maxX, p.x());
            minY = std::min(minY, p.y());
            maxY = std::max(maxY, p.y());
        }
        u.near(maxX - minX, 44, 1e-12, "offset rectangle width");
        u.near(maxY - minY, 24, 1e-12, "offset rectangle height");
        int parallels = 0;
        for (const auto &c : offset->constraints)
            parallels += c.kind == ConstraintKind::Parallel;
        u.check(parallels == 4, "offset lines parallel to originals");
        Sketch originals = *offset;
        originals.points.resize(rectangle.points.size());
        originals.entities.resize(rectangle.entities.size());
        originals.constraints.resize(rectangle.constraints.size());
        u.check(QJsonDocument(originals.toJson()).toJson() == rectangleBytes, "offset retains original geometry and constraints byte for byte");
    }
    for (const bool clockwise : {true, false}) {
        Sketch plain;
        if (clockwise) {
            plain.points = {{0, 0, 0}, {1, 0, 20}, {2, 40, 20}, {3, 40, 0}};
        } else {
            plain.points = {{0, 0, 0}, {1, 40, 0}, {2, 40, 20}, {3, 0, 20}};
        }
        plain.entities = {{0, EntityKind::Line, 0, 1}, {1, EntityKind::Line, 1, 2}, {2, EntityKind::Line, 2, 3}, {3, EntityKind::Line, 3, 0}};
        auto rounded = valid(filletCorner(plain, 2, 4, "4", &why), "fillet winding rectangle");
        if (!rounded)
            continue;
        const QVector<int> chain = {0, 1, 2, 3, 4};
        const auto roundedBytes = QJsonDocument(rounded->toJson()).toJson();
        for (const double outward : {2.0, -2.0}) {
            // The left of a clockwise traversal is outward; of a counter-clockwise one, inward.
            const double distance = clockwise ? outward : -outward;
            const QString label = QString(clockwise ? "clockwise" : "counter-clockwise") + (outward > 0 ? " outward" : " inward");
            auto result = valid(offsetChain(*rounded, chain, distance, &why), "offset filleted rectangle " + label);
            if (!result)
                continue;
            u.check(result->entities.size() == 10 && danglingReferences(*result).isEmpty(), "filleted offset has no dangling refs " + label);
            QMap<int, int> uses;
            double minX = 1e9;
            double maxX = -1e9;
            double minY = 1e9;
            double maxY = -1e9;
            for (int i = 5; i < 10; ++i) {
                const auto &e = result->entities[i];
                ++uses[e.a];
                ++uses[e.b];
                if (e.kind == EntityKind::Arc) {
                    u.near(e.radius, 4 + outward, 1e-12, "filleted offset arc radius " + label);
                    const QPointF radial = pointAt(*result, e.a) - pointAt(*result, e.centre);
                    u.near(std::hypot(radial.x(), radial.y()), 4 + outward, 1e-9, "filleted offset arc end on circle " + label);
                    u.near(arcSweep(*result, e), M_PI / 2, 1e-9, "filleted offset arc sweep " + label);
                    continue;
                }
                for (int point : {e.a, e.b}) {
                    const QPointF p = pointAt(*result, point);
                    minX = std::min(minX, p.x());
                    maxX = std::max(maxX, p.x());
                    minY = std::min(minY, p.y());
                    maxY = std::max(maxY, p.y());
                }
            }
            bool shared = uses.size() == 5;
            for (auto it = uses.begin(); it != uses.end(); ++it)
                shared &= it.value() == 2;
            u.check(shared, "filleted offset ring shares every end " + label);
            u.near(maxX - minX, 40 + 2 * outward, 1e-9, "filleted offset width " + label);
            u.near(maxY - minY, 20 + 2 * outward, 1e-9, "filleted offset height " + label);
        }
        u.check(QJsonDocument(rounded->toJson()).toJson() == roundedBytes, "filleted offset input unchanged");
    }
    {
        const QString before = QJsonDocument(rectangle.toJson()).toJson();
        u.check(!offsetChain(rectangle, {0, 2, 1, 3}, -12, &why) && why.contains("reverse"), "large inward offset that would flip the short sides refused");
        u.check(QJsonDocument(rectangle.toJson()).toJson() == before, "reversed offset leaves input unchanged");
        u.check(offsetChain(rectangle, {0, 2, 1, 3}, -9, &why).has_value(), "inward offset that stays valid is accepted");
    }
    Sketch circle;
    circle.points = {{0, 3, 5}};
    circle.entities = {{0, EntityKind::Circle, -1, -1, 0, 6}};
    auto circleOffset = valid(offsetChain(circle, {0}, -1, &why), "offset circle");
    if (circleOffset) {
        u.near(circleOffset->entities.last().radius, 5, 1e-12, "circle offset signed radius");
        u.check(pointAt(*circleOffset, circleOffset->entities.last().centre) == QPointF(3, 5), "offset circle centre unchanged");
        u.check(circleOffset->constraints.last().kind == ConstraintKind::Concentric, "circle offset concentric constraint");
    }
    u.check(!offsetChain(circle, {0}, -6, &why), "collapsed circle offset refused");
    u.check(!offsetChain(rectangle, {0, 2}, 2, &why), "disconnected offset refused");
    u.check(!offsetChain(rectangle, {0, 0}, 2, &why), "duplicate offset refused");
    u.check(!offsetChain(farSpline, {1}, 2, &why), "spline offset refused");
    u.check(QJsonDocument(rectangle.toJson()).toJson() == rectangleBytes, "offset input unchanged");
    Sketch mixed;
    mixed.points = {{0, 0, 0}, {1, 2, 0}, {2, 0, 2}};
    mixed.entities = {{0, EntityKind::Line, 0, 1}, {1, EntityKind::Arc, 1, 2, 0, 2}};
    auto mixedOffset = valid(offsetChain(mixed, {0, 1}, -1, &why), "offset line arc chain");
    if (mixedOffset) {
        const auto &line = mixedOffset->entities[2];
        const auto &arc = mixedOffset->entities[3];
        u.check(line.b == arc.a, "offset line arc has shared end");
        u.near(pointAt(*mixedOffset, line.a).y(), -1, 1e-12, "offset open line moves along the left normal");
        u.near(pointAt(*mixedOffset, arc.a).x(), std::sqrt(8.0), 1e-12, "offset line arc nearest intersection");
        const QPointF radial = pointAt(*mixedOffset, arc.a) - pointAt(*mixedOffset, arc.centre);
        u.near(std::hypot(radial.x(), radial.y()), 3, 1e-12, "offset arc shared end remains on circle");
        u.near(arc.radius, 3, 1e-12, "offset arc moved to the left of a counter-clockwise traversal changes radius by -d");
        u.check(mixedOffset->constraints.size() == 2 && mixedOffset->constraints.last().kind == ConstraintKind::Concentric, "offset mixed constraints");
    }
    const auto mixedBytes = QJsonDocument(mixed.toJson()).toJson();
    u.check(!offsetChain(mixed, {0, 1}, 1.5, &why) && why.contains("shared end"), "impossible line arc offset join refused");
    u.check(QJsonDocument(mixed.toJson()).toJson() == mixedBytes, "impossible mixed offset leaves input unchanged");
    Sketch arcChain;
    arcChain.points = {{0, 0, 0}, {1, 2, 0}, {2, 0, 2}, {3, -2, 4}, {4, 0, 4}};
    arcChain.entities = {{0, EntityKind::Arc, 1, 2, 0, 2}, {1, EntityKind::Arc, 3, 2, 4, 2}};
    auto arcOffset = valid(offsetChain(arcChain, {0, 1}, 1, &why), "offset reversed arc chain");
    if (arcOffset) {
        const auto &first = arcOffset->entities[2];
        const auto &second = arcOffset->entities[3];
        u.check(first.b == second.b, "reversed offset arc retains orientation and shared end");
        u.near(first.radius, 1, 1e-12, "counter-clockwise arc shrinks by d");
        u.near(second.radius, 3, 1e-12, "clockwise (reversed) arc grows by d");
        u.near(pointAt(*arcOffset, first.b).y(), 1, 1e-12, "offset concentric arcs shared end");
        u.near(arcSweep(*arcOffset, second), arcSweep(arcChain, arcChain.entities[1]), 1e-12, "offset preserves reversed arc CCW sweep");
    }
    Sketch openChain;
    openChain.points = {{0, 0, 0}, {1, 5, 0}, {2, 10, 0}};
    openChain.entities = {{0, EntityKind::Line, 1, 0}, {1, EntityKind::Line, 1, 2}};
    auto openOffset = valid(offsetChain(openChain, {0, 1}, 2, &why), "offset traverses reversed first line");
    if (openOffset) {
        u.check(openOffset->entities[2].a == openOffset->entities[3].a, "collinear reversed lines share offset endpoint");
        u.near(pointAt(*openOffset, openOffset->entities[2].a).y(), 2, 1e-12, "left normal follows chain traversal");
    }
    auto ccw = rectangle;
    for (auto &e : ccw.entities)
        std::swap(e.a, e.b);
    auto inwardOffset = valid(offsetChain(ccw, {0, 1, 2, 3}, 2, &why), "offset counterclockwise rectangle");
    if (inwardOffset) {
        double minX = 40;
        double maxX = 0;
        double minY = 20;
        double maxY = 0;
        for (int i = 4; i < 8; ++i) {
            const QPointF p = pointAt(*inwardOffset, inwardOffset->entities[i].a);
            minX = std::min(minX, p.x());
            maxX = std::max(maxX, p.x());
            minY = std::min(minY, p.y());
            maxY = std::max(maxY, p.y());
        }
        u.near(maxX - minX, 36, 1e-12, "counterclockwise positive offset width");
        u.near(maxY - minY, 16, 1e-12, "counterclockwise positive offset height");
    }
    auto branched = rectangle;
    branched.points.append({4, 50, 30});
    branched.entities.append({4, EntityKind::Line, 2, 4});
    u.check(!filletCorner(branched, 2, 4, "4", &why), "fillet refuses three incident lines");
    u.check(!offsetChain(branched, {0, 1, 2, 3, 4}, 2, &why), "offset refuses branched chain");
    u.check(!filletCorner(openChain, 1, 1, "1", &why), "fillet refuses collinear lines");
    auto malformed = rectangle;
    malformed.entities[0].a = 100;
    u.check(!filletCorner(malformed, 2, 4, "4", &why), "fillet refuses dangling input");
    u.check(!offsetChain(malformed, {0}, 2, &why), "offset refuses dangling input");
    Sketch shortMiddle;
    shortMiddle.points = {{0, 0, 0}, {1, 2, 0}, {2, 2, 1}, {3, 4, 1}};
    shortMiddle.entities = {{0, EntityKind::Line, 0, 1}, {1, EntityKind::Line, 1, 2}, {2, EntityKind::Line, 2, 3}};
    auto shortOffset = valid(offsetChain(shortMiddle, {0, 1, 2}, 1, &why), "offset short middle support");
    if (shortOffset) {
        const auto &first = shortOffset->entities[3];
        const auto &middle = shortOffset->entities[4];
        const auto &last = shortOffset->entities[5];
        u.check(first.b == middle.a && middle.b == last.a, "short middle offset shares both joined ends");
        u.check(pointAt(*shortOffset, middle.a) == QPointF(1, 1), "short middle offset first join is (1,1)");
        u.check(pointAt(*shortOffset, middle.b) == QPointF(1, 2), "short middle offset second join is (1,2)");
    }
}
