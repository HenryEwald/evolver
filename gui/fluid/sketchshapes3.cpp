// gui/fluid/sketchshapes3.cpp
// R4 (RD-9) create tools: polygon, slot and spline; CC-19 ellipse.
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
    for (int line : {top, bottom})
        for (int arc : {endArc, startArc}) {
            SketchSelection pair;
            pair.entities = {line, arc};
            after.constraints += constraintsForSelection(after, ConstraintKind::Tangent, pair, nextConstraintId(after), &why);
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

// Shift turns the major axis in 15 degree steps about the centre.
QPointF SketchController::ellipseAxisEnd(QPointF centre, QPointF cursor) const
{
    if (!(modifiers & Qt::ShiftModifier))
        return cursor;
    const QPointF d = cursor - centre;
    const double length = std::hypot(d.x(), d.y());
    const double step = M_PI / 12;
    const double angle = std::round(std::atan2(d.y(), d.x()) / step) * step;
    return centre + QPointF(std::cos(angle), std::sin(angle)) * length;
}

bool SketchController::commitEllipse(const Snap &minor)
{
    if (clicks.size() < 2)
        return false;
    const QPointF centre = clicks[0].point, axisEnd = clicks[1].point;
    const double major = distanceOf(centre, axisEnd);
    if (!(major > 1e-12)) {
        shown.message = "An ellipse needs a major axis";
        return false;
    }
    const QPointF u = unitOf(axisEnd - centre), n(-u.y(), u.x());
    QString why;
    QString radiusExpression;
    NewParameters added;
    double b = std::fabs(QPointF::dotProduct(minor.point - centre, n));
    const auto radiusText = lockedText(SketchInputKind::Radius);
    if (radiusText) {
        if (!parseValue(*radiusText, &radiusExpression, &added, &b, &why)) {
            shown.message = why;
            return false;
        }
    }
    if (!(b > 1e-12)) {
        shown.message = "An ellipse needs a minor radius";
        return false;
    }
    if (b > major) {
        shown.message = "The minor radius must not exceed the major radius";
        return false;
    }
    Sketch after = current;
    const int c = pointForSnap(after, clicks[0]);
    const int a = pointForSnap(after, clicks[1]);
    if (c == a) {
        shown.message = "An ellipse needs a major axis";
        return false;
    }
    const int id = nextEntityId(after);
    after.entities.append({id, EntityKind::Ellipse, a, -1, c, b, construction});
    if (radiusText)
        after.constraints.append({nextConstraintId(after), ConstraintKind::Radius, {id}, radiusExpression});
    if (!solveAndCommit(after, "Draw ellipse", 0, added, false, &why)) {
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
    } else if (active == SketchTool::Ellipse) {
        if (clicks.size() == 1) {
            v.pendingLines << QLineF(first, ellipseAxisEnd(first, end));
            return;
        }
        const QPointF axisEnd = clicks[1].point;
        const double major = distanceOf(first, axisEnd);
        if (!(major > 0))
            return;
        const QPointF u = unitOf(axisEnd - first), n(-u.y(), u.x());
        const double b = std::fabs(QPointF::dotProduct(end - first, n));
        QPointF previous = first + u * major;
        for (int i = 1; i <= 96; ++i) {
            const double t = 2 * M_PI * i / 96;
            const QPointF next = first + u * (major * std::cos(t)) + n * (b * std::sin(t));
            v.pendingLines << QLineF(previous, next);
            previous = next;
        }
        v.pendingLines << QLineF(first, axisEnd);
        const double sideSign = QPointF::dotProduct(end - first, n) >= 0 ? 1.0 : -1.0;
        addInput(v, SketchInputKind::Radius, first - n * sideSign * (b + offset), QString::number(b, 'g', 6));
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
