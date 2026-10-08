// gui/fluid/sketchshapes.cpp
#include "sketchcontroller.h"
#include <cmath>

namespace Fluid {

void SketchController::shapeClick(const Snap &snap)
{
    if (shapeClick2(snap))
        return;
    if (active == SketchTool::Arc) {
        if (clicks.size() < 2) {
            clicks << snap;
            return;
        }
        commitArc(snap);
        return;
    }
    if (clicks.isEmpty()) {
        clicks << snap;
        return;
    }
    if (active == SketchTool::Rectangle)
        commitRectangle(snap);
    else if (active == SketchTool::Circle)
        commitCircle(snap);
}

bool SketchController::commitRectangle(const Snap &cornerSnap)
{
    if (clicks.isEmpty())
        return false;
    const Snap first = clicks.first();
    QString why;
    NewParameters added;
    double w = cornerSnap.point.x() - first.point.x();
    double h = cornerSnap.point.y() - first.point.y();
    QString widthExpression;
    QString heightExpression;
    const auto widthText = lockedText(SketchInputKind::Width);
    const auto heightText = lockedText(SketchInputKind::Height);
    if (widthText) {
        double v = 0;
        NewParameters p;
        if (!parseValue(*widthText, &widthExpression, &p, &v, &why)) {
            shown.message = why;
            return false;
        }
        added += p;
        w = w < 0 ? -v : v;
    }
    if (heightText) {
        double v = 0;
        NewParameters p;
        if (!parseValue(*heightText, &heightExpression, &p, &v, &why)) {
            shown.message = why;
            return false;
        }
        added += p;
        h = h < 0 ? -v : v;
    }
    if (std::fabs(w) < 1e-12 || std::fabs(h) < 1e-12) {
        shown.message = "A rectangle needs a width and a height";
        return false;
    }
    Sketch after = current;
    const QPointF a = first.point;
    const QPointF c = a + QPointF(w, h);
    const int p0 = pointForSnap(after, first);
    const int p1 = addPoint(after, QPointF(c.x(), a.y()));
    const int p2 = (widthText || heightText) ? addPoint(after, c) : pointForSnap(after, cornerSnap);
    const int p3 = addPoint(after, QPointF(a.x(), c.y()));
    int e = nextEntityId(after);
    const int e0 = e++;
    const int e1 = e++;
    const int e2 = e++;
    const int e3 = e++;
    after.entities.append({e0, EntityKind::Line, p0, p1, -1, 0, construction});
    after.entities.append({e1, EntityKind::Line, p1, p2, -1, 0, construction});
    after.entities.append({e2, EntityKind::Line, p2, p3, -1, 0, construction});
    after.entities.append({e3, EntityKind::Line, p3, p0, -1, 0, construction});
    int k = nextConstraintId(after);
    after.constraints.append({k++, ConstraintKind::Horizontal, {e0}, {}});
    after.constraints.append({k++, ConstraintKind::Vertical, {e1}, {}});
    after.constraints.append({k++, ConstraintKind::Horizontal, {e2}, {}});
    after.constraints.append({k++, ConstraintKind::Vertical, {e3}, {}});
    if (widthText)
        after.constraints.append({k++, ConstraintKind::HorizontalDistance, w > 0 ? QVector<int>{p0, p1} : QVector<int>{p1, p0}, widthExpression});
    if (heightText)
        after.constraints.append({k++, ConstraintKind::VerticalDistance, h > 0 ? QVector<int>{p1, p2} : QVector<int>{p2, p1}, heightExpression});
    if (!solveAndCommit(after, "Draw rectangle", 0, added, false, &why)) {
        shown.message = why;
        return false;
    }
    endGesture();
    return true;
}

bool SketchController::commitCircle(const Snap &edge)
{
    if (clicks.isEmpty())
        return false;
    const Snap centre = clicks.first();
    double r = std::hypot(edge.point.x() - centre.point.x(), edge.point.y() - centre.point.y());
    QString why;
    QString expression;
    NewParameters added;
    const auto diameterText = lockedText(SketchInputKind::Diameter);
    if (diameterText) {
        double v = 0;
        if (!parseValue(*diameterText, &expression, &added, &v, &why)) {
            shown.message = why;
            return false;
        }
        r = v / 2;
    }
    if (!(r > 1e-12)) {
        shown.message = "A circle needs a radius";
        return false;
    }
    Sketch after = current;
    const int c = pointForSnap(after, centre);
    const int id = nextEntityId(after);
    after.entities.append({id, EntityKind::Circle, -1, -1, c, r, construction});
    if (diameterText)
        after.constraints.append({nextConstraintId(after), ConstraintKind::Diameter, {id}, expression});
    if (!solveAndCommit(after, "Draw circle", 0, added, false, &why)) {
        shown.message = why;
        return false;
    }
    endGesture();
    return true;
}

bool SketchController::commitArc(const Snap &endSnap)
{
    if (clicks.size() < 2)
        return false;
    const Snap centre = clicks[0];
    const Snap start = clicks[1];
    const double r = std::hypot(start.point.x() - centre.point.x(), start.point.y() - centre.point.y());
    const QPointF d = endSnap.point - centre.point;
    const double l = std::hypot(d.x(), d.y());
    if (!(r > 1e-12) || !(l > 1e-12)) {
        shown.message = "An arc needs a radius and an end";
        return false;
    }
    const QPointF end = centre.point + d * (r / l);
    Sketch after = current;
    const int c = pointForSnap(after, centre);
    const int a = pointForSnap(after, start);
    const int b = addPoint(after, end);
    after.entities.append({nextEntityId(after), EntityKind::Arc, a, b, c, r, construction});
    QString why;
    if (!solveAndCommit(after, "Draw arc", 0, {}, false, &why)) {
        shown.message = why;
        return false;
    }
    endGesture();
    return true;
}
}
