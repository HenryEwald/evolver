// gui/fluid/sketchshapes3.cpp
// R4 (RD-9) create tools: polygon, slot and spline.
#include "sketchcontroller.h"
#include "sketchgeom.h"
#include <cmath>

namespace Fluid {
namespace {
double distanceOf(QPointF a, QPointF b)
{
    return std::hypot(a.x() - b.x(), a.y() - b.y());
}

QPointF unitOf(QPointF v)
{
    const double l = std::hypot(v.x(), v.y());
    return l > 0 ? v / l : QPointF();
}

QVector<QPointF> polygonVertices(QPointF centre, QPointF first, int sides)
{
    QVector<QPointF> out;
    const double r = distanceOf(centre, first);
    const double start = std::atan2(first.y() - centre.y(), first.x() - centre.x());
    for (int i = 0; i < sides; ++i) {
        const double t = start + 2 * M_PI * i / sides;
        out << centre + QPointF(std::cos(t), std::sin(t)) * r;
    }
    return out;
}
}

bool SketchController::commitPolygon(const Snap &vertex)
{
    if (clicks.isEmpty())
        return false;
    const Snap centre = clicks.first();
    int sides = 6;
    QString why;
    if (const auto text = lockedText(SketchInputKind::Sides)) {
        QString expression;
        NewParameters added;
        double v = 0;
        if (!parseValue(*text, &expression, &added, &v, &why)) {
            shown.message = why;
            return false;
        }
        sides = int(std::lround(v));
    }
    if (sides < 3 || sides > 64) {
        shown.message = "A polygon has 3 to 64 sides";
        return false;
    }
    const double r = distanceOf(centre.point, vertex.point);
    if (!(r > 1e-12)) {
        shown.message = "A polygon needs a size";
        return false;
    }
    Sketch after = current;
    const int c = pointForSnap(after, centre);
    const QVector<QPointF> corners = polygonVertices(centre.point, vertex.point, sides);
    QVector<int> ids;
    for (int i = 0; i < sides; ++i) {
        if (i == 0)
            ids << pointForSnap(after, vertex);
        else
            ids << addPoint(after, corners[i]);
    }
    if (ids[0] == c) {
        shown.message = "A polygon needs a size";
        return false;
    }
    int e = nextEntityId(after);
    const int circle = e++;
    after.entities.append({circle, EntityKind::Circle, -1, -1, c, r, true});
    QVector<int> lines;
    for (int i = 0; i < sides; ++i) {
        lines << e;
        after.entities.append({e++, EntityKind::Line, ids[i], ids[(i + 1) % sides], -1, 0, construction});
    }
    int k = nextConstraintId(after);
    for (int i = 0; i < sides; ++i)
        after.constraints.append({k++, ConstraintKind::PointOnEntity, {ids[i], circle}, {}});
    for (int i = 1; i < sides; ++i)
        after.constraints.append({k++, ConstraintKind::Equal, {lines[0], lines[i]}, {}});
    if (!solveAndCommit(after, "Draw polygon", 0, {}, false, &why)) {
        shown.message = why;
        return false;
    }
    endGesture();
    return true;
}

bool SketchController::commitSlot(const Snap &side)
{
    if (clicks.size() < 2)
        return false;
    const Snap first = clicks[0];
    const Snap second = clicks[1];
    const QPointF d = unitOf(second.point - first.point);
    if (d.isNull()) {
        shown.message = "A slot needs two different centres";
        return false;
    }
    const QPointF n(-d.y(), d.x());
    QString why;
    QString widthExpression;
    NewParameters added;
    double r = std::fabs(QPointF::dotProduct(side.point - first.point, n));
    const auto widthText = lockedText(SketchInputKind::Width);
    if (widthText) {
        double v = 0;
        if (!parseValue(*widthText, &widthExpression, &added, &v, &why)) {
            shown.message = why;
            return false;
        }
        r = v / 2;
    }
    if (!(r > 1e-12)) {
        shown.message = "A slot needs a width";
        return false;
    }
    Sketch after = current;
    const int c1 = pointForSnap(after, first);
    const int c2 = pointForSnap(after, second);
    if (c1 == c2) {
        shown.message = "A slot needs two different centres";
        return false;
    }
    const int p1 = addPoint(after, first.point + n * r);
    const int p2 = addPoint(after, second.point + n * r);
    const int p3 = addPoint(after, second.point - n * r);
    const int p4 = addPoint(after, first.point - n * r);
    int e = nextEntityId(after);
    const int top = e++;
    const int bottom = e++;
    const int endArc = e++;
    const int startArc = e++;
    after.entities.append({top, EntityKind::Line, p1, p2, -1, 0, construction});
    after.entities.append({bottom, EntityKind::Line, p3, p4, -1, 0, construction});
    after.entities.append({endArc, EntityKind::Arc, p3, p2, c2, r, construction});
    after.entities.append({startArc, EntityKind::Arc, p1, p4, c1, r, construction});
    after.entities.append({e++, EntityKind::Line, c1, c2, -1, 0, true});
    // A Tangent row between a side line and an arc that share their end point
    // repeats the arc's own end-point-on-circle row (|p - c| >= distance(c,
    // line), equal at the join), so the Jacobian loses rank and the sketch
    // reads Redundant. A construction radius at each join, perpendicular to
    // the side, states the same tangency with independent rows.
    struct Join {
        int centre;
        int point;
        int side;
    };
    const Join joins[] = {{c2, p2, top}, {c2, p3, bottom}, {c1, p1, top}, {c1, p4, bottom}};
    for (const Join &join : joins) {
        const int radial = e++;
        after.entities.append({radial, EntityKind::Line, join.centre, join.point, -1, 0, true});
        after.constraints.append({nextConstraintId(after), ConstraintKind::Perpendicular, {radial, join.side}, {}});
    }
    after.constraints.append({nextConstraintId(after), ConstraintKind::Equal, {endArc, startArc}, {}});
    if (widthText)
        after.constraints.append({nextConstraintId(after), ConstraintKind::Diameter, {startArc}, widthExpression});
    if (!solveAndCommit(after, "Draw slot", 0, added, false, &why)) {
        shown.message = why;
        return false;
    }
    endGesture();
    return true;
}

bool SketchController::commitSpline(bool closed)
{
    Sketch after = current;
    QVector<int> fit;
    QVector<Snap> used;
    for (const Snap &snap : clicks) {
        const int id = pointForSnap(after, snap);
        if (fit.contains(id))
            continue;
        fit << id;
        used << snap;
    }
    if (closed && fit.size() >= 2 && fit.last() == fit.first())
        fit.removeLast();
    if (fit.size() < 2 || (closed && fit.size() < 3)) {
        shown.message = closed ? "A closed spline needs three fit points" : "A spline needs two fit points";
        return false;
    }
    if (closed)
        fit << fit.first();
    SketchEntity spline{nextEntityId(after), EntityKind::Spline};
    spline.fit = fit;
    spline.handles = QVector<int>(fit.size(), -1);
    spline.a = fit.first();
    spline.b = fit.last();
    spline.construction = construction;
    after.entities.append(spline);
    for (int i = 0; i < used.size(); ++i) {
        const Snap &snap = used[i];
        const SketchEntity *curve = findEntity(after, snap.entityId);
        if (snap.kind == SnapKind::OnCurve && curve && curve->kind != EntityKind::Spline)
            after.constraints.append({nextConstraintId(after), ConstraintKind::PointOnEntity, {fit[i], snap.entityId}, {}});
        if (snap.kind == SnapKind::Intersection) {
            for (int entity : {snap.entityId, snap.otherEntityId}) {
                const SketchEntity *intersectionCurve = findEntity(after, entity);
                if (intersectionCurve && intersectionCurve->kind != EntityKind::Spline)
                    after.constraints.append({nextConstraintId(after), ConstraintKind::PointOnEntity, {fit[i], entity}, {}});
            }
        }
        if (snap.kind == SnapKind::Midpoint)
            after.constraints.append({nextConstraintId(after), ConstraintKind::Midpoint, {fit[i], snap.entityId}, {}});
    }
    QString why;
    if (!solveAndCommit(after, "Draw spline", 0, {}, false, &why)) {
        shown.message = why;
        return false;
    }
    endGesture();
    return true;
}

void SketchController::previewTools3(SketchView &v) const
{
    const QPointF end = hoverSnap.point;
    const double offset = 18 / ppu;
    if (clicks.isEmpty())
        return;
    const QPointF first = clicks.first().point;
    if (active == SketchTool::Polygon) {
        int sides = 6;
        if (const auto text = lockedText(SketchInputKind::Sides)) {
            bool ok = false;
            const int typed = text->trimmed().toInt(&ok);
            if (ok && typed >= 3 && typed <= 64)
                sides = typed;
        }
        const QVector<QPointF> corners = polygonVertices(first, end, sides);
        for (int i = 0; i < sides; ++i)
            v.pendingLines << QLineF(corners[i], corners[(i + 1) % sides]);
        addInput(v, SketchInputKind::Sides, first + QPointF(offset, -offset), QString::number(sides));
    } else if (active == SketchTool::Slot) {
        if (clicks.size() == 1) {
            v.pendingLines << QLineF(first, end);
            return;
        }
        const QPointF second = clicks[1].point;
        const QPointF d = unitOf(second - first);
        if (d.isNull())
            return;
        const QPointF n(-d.y(), d.x());
        const double r = std::fabs(QPointF::dotProduct(end - first, n));
        v.pendingLines << QLineF(first + n * r, second + n * r) << QLineF(second - n * r, first - n * r);
        v.pendingCurves << PendingCurve{second, second - n * r, second + n * r, r, false};
        v.pendingCurves << PendingCurve{first, first + n * r, first - n * r, r, false};
        // The box sits on the side of the axis opposite the cursor, so it never
        // lies on the path from the second click toward the cursor.
        const double sideSign = QPointF::dotProduct(end - first, n) >= 0 ? 1.0 : -1.0;
        addInput(v, SketchInputKind::Width, (first + second) / 2 - n * sideSign * (r + offset), QString::number(2 * r, 'g', 6));
    } else if (active == SketchTool::Spline) {
        QVector<QPointF> fit;
        for (const Snap &snap : clicks)
            fit << snap.point;
        if (distanceOf(fit.last(), end) > 1e-12)
            fit << end;
        if (fit.size() < 2)
            return;
        const auto segments = splineSegments(fit, QVector<std::optional<QPointF>>(fit.size()), false);
        for (const auto &piece : segments) {
            QPointF previous = piece.p0;
            for (int i = 1; i <= 24; ++i) {
                const QPointF next = cubicPoint(piece, i / 24.0);
                v.pendingLines << QLineF(previous, next);
                previous = next;
            }
        }
    }
}
}
