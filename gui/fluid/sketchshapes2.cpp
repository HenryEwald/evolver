// gui/fluid/sketchshapes2.cpp
// R4 (RD-9) create tools: centre rectangle, two- and three-point circles,
// three-point and tangent arcs, and points.
#include "sketchcontroller.h"
#include "sketchgeom.h"
#include <cmath>

namespace Fluid {
namespace {
double distanceOf(QPointF a, QPointF b)
{
    return std::hypot(a.x() - b.x(), a.y() - b.y());
}

double crossOf(QPointF a, QPointF b)
{
    return a.x() * b.y() - a.y() * b.x();
}

double dotOf(QPointF a, QPointF b)
{
    return a.x() * b.x() + a.y() * b.y();
}

QPointF unitOf(QPointF v)
{
    const double l = std::hypot(v.x(), v.y());
    return l > 0 ? v / l : QPointF();
}

// The centre of the circle through three points; false when collinear.
bool circumcentre(QPointF a, QPointF b, QPointF c, QPointF *centre)
{
    const double d = 2 * (a.x() * (b.y() - c.y()) + b.x() * (c.y() - a.y()) + c.x() * (a.y() - b.y()));
    const double scale = std::max({distanceOf(a, b), distanceOf(b, c), distanceOf(a, c), 1e-300});
    if (std::fabs(d) <= 1e-12 * scale * scale)
        return false;
    const double a2 = dotOf(a, a);
    const double b2 = dotOf(b, b);
    const double c2 = dotOf(c, c);
    const double x = (a2 * (b.y() - c.y()) + b2 * (c.y() - a.y()) + c2 * (a.y() - b.y())) / d;
    const double y = (a2 * (c.x() - b.x()) + b2 * (a.x() - c.x()) + c2 * (b.x() - a.x())) / d;
    *centre = QPointF(x, y);
    return true;
}

double angleAbout(QPointF p, QPointF c)
{
    const double a = std::atan2(p.y() - c.y(), p.x() - c.x());
    return a < 0 ? a + 2 * M_PI : a;
}

// True when going counterclockwise from `start` about `c` meets `through`
// before `end`.
bool counterclockwiseThrough(QPointF start, QPointF through, QPointF end, QPointF c)
{
    const double a0 = angleAbout(start, c);
    double toEnd = angleAbout(end, c) - a0;
    double toMid = angleAbout(through, c) - a0;
    if (toEnd < 0)
        toEnd += 2 * M_PI;
    if (toMid < 0)
        toMid += 2 * M_PI;
    return toMid < toEnd;
}

// Existing points clicked on stay on the new circle.
void holdOnCurve(Sketch &s, const QVector<Snap> &snaps, int curve)
{
    for (const Snap &snap : snaps)
        if ((snap.kind == SnapKind::Endpoint || snap.kind == SnapKind::Centre) && snap.pointId >= 0)
            s.constraints.append({nextConstraintId(s), ConstraintKind::PointOnEntity, {snap.pointId, curve}, {}});
}
}

bool SketchController::shapeClick2(const Snap &snap)
{
    switch (active) {
    case SketchTool::CentreRectangle:
    case SketchTool::Circle2:
    case SketchTool::Polygon:
        if (clicks.isEmpty()) {
            clicks << snap;
            return true;
        }
        if (active == SketchTool::CentreRectangle)
            commitCentreRectangle(snap);
        else if (active == SketchTool::Circle2)
            commitCircle2(snap);
        else
            commitPolygon(snap);
        return true;
    case SketchTool::Circle3:
    case SketchTool::Arc3:
    case SketchTool::Slot:
    case SketchTool::Ellipse:
        if (clicks.size() < 2) {
            Snap placed = snap;
            if (active == SketchTool::Ellipse && clicks.size() == 1)
                placed.point = ellipseAxisEnd(clicks.first().point, snap.point);
            clicks << placed;
            return true;
        }
        if (active == SketchTool::Circle3)
            commitCircle3(snap);
        else if (active == SketchTool::Arc3)
            commitArc3(snap);
        else if (active == SketchTool::Ellipse)
            commitEllipse(snap);
        else
            commitSlot(snap);
        return true;
    case SketchTool::TangentArc:
        if (clicks.isEmpty())
            startTangentArc(snap);
        else
            commitTangentArc(snap);
        return true;
    case SketchTool::Point:
        commitPoint(snap);
        return true;
    case SketchTool::Spline: {
        if (clicks.size() >= 3 && distanceOf(snap.point, clicks.first().point) <= radius()) {
            commitSpline(true);
            return true;
        }
        if (clicks.size() >= 2 && distanceOf(snap.point, clicks.last().point) <= radius()) {
            commitSpline(false);
            return true;
        }
        if (!clicks.isEmpty() && distanceOf(snap.point, clicks.last().point) <= radius())
            return true;
        clicks << snap;
        return true;
    }
    default:
        return false;
    }
}

bool SketchController::keyCommit()
{
    if (active == SketchTool::CentreRectangle && clicks.size() == 1)
        return commitCentreRectangle(hoverSnap);
    if (active == SketchTool::Circle2 && clicks.size() == 1)
        return commitCircle2(hoverSnap);
    if (active == SketchTool::Polygon && clicks.size() == 1)
        return commitPolygon(hoverSnap);
    if (active == SketchTool::Slot && clicks.size() == 2)
        return commitSlot(hoverSnap);
    if (active == SketchTool::Ellipse && clicks.size() == 2)
        return commitEllipse(hoverSnap);
    if (active == SketchTool::Spline && clicks.size() >= 2)
        return commitSpline(false);
    return false;
}

bool SketchController::commitCentreRectangle(const Snap &corner)
{
    if (clicks.isEmpty())
        return false;
    const Snap centre = clicks.first();
    double w = corner.point.x() - centre.point.x();
    double h = corner.point.y() - centre.point.y();
    QString why;
    NewParameters added;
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
        w = (w < 0 ? -v : v) / 2;
    }
    if (heightText) {
        double v = 0;
        NewParameters p;
        if (!parseValue(*heightText, &heightExpression, &p, &v, &why)) {
            shown.message = why;
            return false;
        }
        added += p;
        h = (h < 0 ? -v : v) / 2;
    }
    if (std::fabs(w) < 1e-12 || std::fabs(h) < 1e-12) {
        shown.message = "A rectangle needs a width and a height";
        return false;
    }
    Sketch after = current;
    const QPointF o = centre.point;
    const double x = std::fabs(w);
    const double y = std::fabs(h);
    const QPointF corners[] = {o + QPointF(-x, -y), o + QPointF(x, -y), o + QPointF(x, y), o + QPointF(-x, y)};
    const int cursorCorner = w > 0 ? (h > 0 ? 2 : 1) : (h > 0 ? 3 : 0);
    const bool typed = widthText || heightText;
    const int c = pointForSnap(after, centre);
    int p[4];
    for (int i = 0; i < 4; ++i) {
        if (i == cursorCorner && !typed)
            p[i] = pointForSnap(after, corner);
        else
            p[i] = addPoint(after, corners[i]);
    }
    int e = nextEntityId(after);
    int lines[4];
    for (int i = 0; i < 4; ++i) {
        lines[i] = e++;
        after.entities.append({lines[i], EntityKind::Line, p[i], p[(i + 1) % 4], -1, 0, construction});
    }
    const int diagonal = e++;
    after.entities.append({diagonal, EntityKind::Line, p[0], p[2], -1, 0, true});
    after.entities.append({e++, EntityKind::Line, p[1], p[3], -1, 0, true});
    int k = nextConstraintId(after);
    after.constraints.append({k++, ConstraintKind::Horizontal, {lines[0]}, {}});
    after.constraints.append({k++, ConstraintKind::Vertical, {lines[1]}, {}});
    after.constraints.append({k++, ConstraintKind::Horizontal, {lines[2]}, {}});
    after.constraints.append({k++, ConstraintKind::Vertical, {lines[3]}, {}});
    after.constraints.append({k++, ConstraintKind::Midpoint, {c, diagonal}, {}});
    if (widthText)
        after.constraints.append({k++, ConstraintKind::HorizontalDistance, {p[0], p[1]}, widthExpression});
    if (heightText)
        after.constraints.append({k++, ConstraintKind::VerticalDistance, {p[1], p[2]}, heightExpression});
    if (!solveAndCommit(after, "Draw centre rectangle", 0, added, false, &why)) {
        shown.message = why;
        return false;
    }
    endGesture();
    return true;
}

bool SketchController::commitCircle2(const Snap &second)
{
    if (clicks.isEmpty())
        return false;
    const Snap first = clicks.first();
    QPointF b = second.point;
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
        QPointF along = unitOf(b - first.point);
        if (along.isNull())
            along = QPointF(1, 0);
        b = first.point + along * v;
    }
    const double r = distanceOf(first.point, b) / 2;
    if (!(r > 1e-12)) {
        shown.message = "A circle needs two different points";
        return false;
    }
    Sketch after = current;
    const int c = addPoint(after, (first.point + b) / 2);
    const int id = nextEntityId(after);
    after.entities.append({id, EntityKind::Circle, -1, -1, c, r, construction});
    QVector<Snap> held = {first};
    if (!diameterText)
        held << second;
    holdOnCurve(after, held, id);
    if (diameterText)
        after.constraints.append({nextConstraintId(after), ConstraintKind::Diameter, {id}, expression});
    if (!solveAndCommit(after, "Draw circle", 0, added, false, &why)) {
        shown.message = why;
        return false;
    }
    endGesture();
    return true;
}

bool SketchController::commitCircle3(const Snap &third)
{
    if (clicks.size() < 2)
        return false;
    QPointF centre;
    if (!circumcentre(clicks[0].point, clicks[1].point, third.point, &centre)) {
        shown.message = "Three points on a line make no circle";
        return false;
    }
    Sketch after = current;
    const int c = addPoint(after, centre);
    const int id = nextEntityId(after);
    after.entities.append({id, EntityKind::Circle, -1, -1, c, distanceOf(centre, third.point), construction});
    holdOnCurve(after, {clicks[0], clicks[1], third}, id);
    QString why;
    if (!solveAndCommit(after, "Draw circle", 0, {}, false, &why)) {
        shown.message = why;
        return false;
    }
    endGesture();
    return true;
}

bool SketchController::commitArc3(const Snap &through)
{
    if (clicks.size() < 2)
        return false;
    const Snap start = clicks[0];
    const Snap end = clicks[1];
    QPointF centre;
    if (!circumcentre(start.point, through.point, end.point, &centre)) {
        shown.message = "Three points on a line make no arc";
        return false;
    }
    if (distanceOf(start.point, end.point) < 1e-12) {
        shown.message = "An arc needs two different ends";
        return false;
    }
    Sketch after = current;
    int a = pointForSnap(after, start);
    int b = pointForSnap(after, end);
    if (a == b) {
        shown.message = "An arc needs two different ends";
        return false;
    }
    if (!counterclockwiseThrough(start.point, through.point, end.point, centre))
        std::swap(a, b);
    const int c = addPoint(after, centre);
    const int id = nextEntityId(after);
    after.entities.append({id, EntityKind::Arc, a, b, c, distanceOf(centre, start.point), construction});
    holdOnCurve(after, {through}, id);
    QString why;
    if (!solveAndCommit(after, "Draw arc", 0, {}, false, &why)) {
        shown.message = why;
        return false;
    }
    endGesture();
    return true;
}

bool SketchController::startTangentArc(const Snap &snap)
{
    const QString refuse = "Start a tangent arc on the end of a line, arc or spline";
    if (snap.kind != SnapKind::Endpoint || snap.pointId < 0) {
        shown.message = refuse;
        return false;
    }
    for (const auto &e : current.entities) {
        if (e.kind == EntityKind::Circle || (e.a != snap.pointId && e.b != snap.pointId) || e.a == e.b)
            continue;
        const bool atEnd = e.b == snap.pointId;
        QPointF leaving;
        if (e.kind == EntityKind::Line) {
            leaving = atEnd ? pointPosition(current, e.b) - pointPosition(current, e.a) : pointPosition(current, e.a) - pointPosition(current, e.b);
        } else if (e.kind == EntityKind::Arc) {
            const QPointF radial = pointPosition(current, snap.pointId) - pointPosition(current, e.centre);
            const QPointF ccw(-radial.y(), radial.x());
            leaving = atEnd ? ccw : -ccw;
        } else {
            const QVector<CubicSegment> segments = splineSegments(current, e);
            leaving = atEnd ? cubicDerivative(segments.last(), 1) : -cubicDerivative(segments.first(), 0);
        }
        if (leaving.isNull())
            continue;
        tangentArcEntity = e.id;
        tangentArcDirection = unitOf(leaving);
        clicks << snap;
        return true;
    }
    shown.message = refuse;
    return false;
}

bool SketchController::commitTangentArc(const Snap &endSnap)
{
    if (clicks.isEmpty() || tangentArcEntity < 0)
        return false;
    const QPointF p = clicks.first().point;
    const QPointF v = endSnap.point - p;
    const QPointF n(-tangentArcDirection.y(), tangentArcDirection.x());
    const double k = dotOf(v, n);
    if (std::fabs(k) <= 1e-9 * std::max(1e-300, std::hypot(v.x(), v.y()))) {
        shown.message = "The end of a tangent arc must be off its tangent line";
        return false;
    }
    const double signedRadius = dotOf(v, v) / (2 * k);
    const QPointF centre = p + n * signedRadius;
    Sketch after = current;
    int a = clicks.first().pointId;
    int b = pointForSnap(after, endSnap);
    if (a == b) {
        shown.message = "A tangent arc needs a different end";
        return false;
    }
    if (k < 0)
        std::swap(a, b);
    const int c = addPoint(after, centre);
    const int id = nextEntityId(after);
    after.entities.append({id, EntityKind::Arc, a, b, c, std::fabs(signedRadius), construction});
    SketchSelection pair;
    pair.entities = {tangentArcEntity, id};
    QString why;
    const auto tangent = constraintsForSelection(after, ConstraintKind::Tangent, pair, nextConstraintId(after), &why);
    after.constraints += tangent;
    if (!solveAndCommit(after, "Draw tangent arc", 0, {}, false, &why)) {
        shown.message = why;
        return false;
    }
    endGesture();
    return true;
}

bool SketchController::commitPoint(const Snap &snap)
{
    if ((snap.kind == SnapKind::Endpoint || snap.kind == SnapKind::Centre) && snap.pointId >= 0) {
        shown.message = "A point is already there";
        return false;
    }
    Sketch after = current;
    const int id = addPoint(after, snap.point);
    auto onCurve = [&](int entity) {
        const SketchEntity *curve = findEntity(after, entity);
        if (curve && curve->kind != EntityKind::Spline)
            after.constraints.append({nextConstraintId(after), ConstraintKind::PointOnEntity, {id, entity}, {}});
    };
    if (snap.kind == SnapKind::OnCurve) {
        onCurve(snap.entityId);
    } else if (snap.kind == SnapKind::Intersection) {
        onCurve(snap.entityId);
        onCurve(snap.otherEntityId);
    } else if (snap.kind == SnapKind::Midpoint) {
        after.constraints.append({nextConstraintId(after), ConstraintKind::Midpoint, {id, snap.entityId}, {}});
    }
    QString why;
    if (!solveAndCommit(after, "Draw point", 0, {}, false, &why)) {
        shown.message = why;
        return false;
    }
    endGesture();
    return true;
}

void SketchController::addInput(SketchView &v, SketchInputKind kind, QPointF anchor, const QString &measured) const
{
    SketchInput in;
    in.kind = kind;
    in.anchor = anchor;
    const auto text = lockedText(kind);
    in.locked = text.has_value();
    in.text = text.value_or(measured);
    v.inputs << in;
}

void SketchController::previewTools(SketchView &v) const
{
    const QPointF end = hoverSnap.point;
    const double offset = 18 / ppu;
    auto number = [](double x) {
        return QString::number(x, 'g', 6);
    };
    if (clicks.isEmpty())
        return;
    const QPointF first = clicks.first().point;
    if (active == SketchTool::CentreRectangle) {
        const double x = std::fabs(end.x() - first.x());
        const double y = std::fabs(end.y() - first.y());
        const QPointF c[] = {first + QPointF(-x, -y), first + QPointF(x, -y), first + QPointF(x, y), first + QPointF(-x, y)};
        for (int i = 0; i < 4; ++i)
            v.pendingLines << QLineF(c[i], c[(i + 1) % 4]);
        addInput(v, SketchInputKind::Width, (c[0] + c[1]) / 2 + QPointF(0, -offset), number(2 * x));
        addInput(v, SketchInputKind::Height, (c[1] + c[2]) / 2 + QPointF(offset, 0), number(2 * y));
    } else if (active == SketchTool::Circle2) {
        const double r = distanceOf(first, end) / 2;
        const QPointF centre = (first + end) / 2;
        v.pendingCurves << PendingCurve{centre, end, end, r, true};
        addInput(v, SketchInputKind::Diameter, centre + QPointF(r + offset, 0), number(2 * r));
    } else if (active == SketchTool::Circle3 || active == SketchTool::Arc3) {
        QPointF centre;
        if (clicks.size() == 1) {
            v.pendingLines << QLineF(first, end);
        } else if (active == SketchTool::Circle3 && circumcentre(first, clicks[1].point, end, &centre)) {
            v.pendingCurves << PendingCurve{centre, end, end, distanceOf(centre, end), true};
        } else if (active == SketchTool::Arc3 && circumcentre(first, end, clicks[1].point, &centre)) {
            const bool ccw = counterclockwiseThrough(first, end, clicks[1].point, centre);
            const QPointF a = ccw ? first : clicks[1].point;
            const QPointF b = ccw ? clicks[1].point : first;
            v.pendingCurves << PendingCurve{centre, a, b, distanceOf(centre, first), false};
        } else {
            v.pendingLines << QLineF(first, clicks[1].point);
        }
    } else if (active == SketchTool::TangentArc) {
        const QPointF d = end - first;
        const QPointF n(-tangentArcDirection.y(), tangentArcDirection.x());
        const double k = dotOf(d, n);
        if (std::fabs(k) > 1e-12) {
            const double signedRadius = dotOf(d, d) / (2 * k);
            const QPointF centre = first + n * signedRadius;
            const QPointF a = k > 0 ? first : end;
            const QPointF b = k > 0 ? end : first;
            v.pendingCurves << PendingCurve{centre, a, b, std::fabs(signedRadius), false};
        } else {
            v.pendingLines << QLineF(first, end);
        }
    }
    previewTools3(v);
}

QString SketchController::toolHint() const
{
    switch (active) {
    case SketchTool::CentreRectangle:
        return "Click the centre, then a corner · Tab: type width / height · Esc: cancel";
    case SketchTool::Circle2:
        return "Click two ends of a diameter · Tab: type the diameter · Esc: cancel";
    case SketchTool::Circle3:
        return "Click three points on the circle · Esc: cancel";
    case SketchTool::Arc3:
        return "Click the start, the end, then a point on the arc · Esc: cancel";
    case SketchTool::TangentArc:
        return "Click the end of a line, arc or spline, then the arc's end · Esc: cancel";
    case SketchTool::Point:
        return "Click to place a point · snaps add on-curve and midpoint constraints";
    case SketchTool::Polygon:
        return "Click the centre, then a vertex · Tab: type the number of sides · Esc: cancel";
    case SketchTool::Slot:
        return "Click the two arc centres, then the width · Tab: type the width · Esc: cancel";
    case SketchTool::Ellipse:
        return "Click the centre, the end of the major axis, then the minor radius · Shift: axis in 15° steps · Tab: type the minor radius · Esc: cancel";
    case SketchTool::Spline:
        return "Click fit points · click the last point or Enter to finish · click the first to close";
    case SketchTool::Trim:
        return "Click the piece to remove";
    case SketchTool::Extend:
        return "Click near the end to extend";
    case SketchTool::Break:
        return "Click a curve to break it at its nearest crossings";
    case SketchTool::Offset:
        return "Click a curve or chain · Tab: type the distance · Enter";
    case SketchTool::Fillet:
        return "Click a corner where two lines meet · Tab: type the radius · Enter";
    case SketchTool::Mirror:
        return "Select geometry, then click the mirror line";
    case SketchTool::Pattern:
        return "Select geometry · Tab: counts and spacings · Enter";
    case SketchTool::CircularPattern:
        return "Select geometry, click the centre point · Tab: count and angle · Enter";
    case SketchTool::Project:
        return "Click a face of the design to project its edges";
    default:
        return {};
    }
}
}
