// gui/fluid/sketchinfer.cpp
#include "sketchinfer.h"
#include <algorithm>
#include <cmath>

namespace Fluid {
namespace {
const SketchEntity *entityOf(const Sketch &s, int id)
{
    for (const auto &e : s.entities)
        if (e.id == id)
            return &e;
    return nullptr;
}

double crossOf(QPointF p, QPointF q)
{
    return p.x() * q.y() - p.y() * q.x();
}

QString side(const Sketch &s, const SketchEntity &line, const SketchEntity &curve)
{
    const QPointF a = pointPosition(s, line.a);
    const QPointF b = pointPosition(s, line.b);
    const QPointF c = pointPosition(s, curve.centre);
    return crossOf(b - a, c - a) >= 0 ? "+" : "-";
}
}

int nextPointId(const Sketch &s)
{
    int id = 0;
    for (const auto &p : s.points)
        id = std::max(id, p.id + 1);
    return id;
}

int nextEntityId(const Sketch &s)
{
    int id = 0;
    for (const auto &e : s.entities)
        id = std::max(id, e.id + 1);
    return id;
}

int nextConstraintId(const Sketch &s)
{
    int id = 0;
    for (const auto &c : s.constraints)
        id = std::max(id, c.id + 1);
    return id;
}

QVector<SketchConstraint> inferLine(const Sketch &s, int lineId, const Snap &startSnap, const Snap &endSnap,
                                    int previousLine, int firstId, double tolerance)
{
    QVector<SketchConstraint> result;
    int next = firstId;
    const SketchEntity *line = entityOf(s, lineId);
    if (!line || line->kind != EntityKind::Line)
        return result;
    const QPointF a = pointPosition(s, line->a);
    const QPointF b = pointPosition(s, line->b);
    const double angle = std::atan2(b.y() - a.y(), b.x() - a.x()) * 180 / M_PI;
    bool aligned = false;
    if (std::fabs(std::remainder(angle, 180.0)) <= tolerance) {
        result << SketchConstraint{next++, ConstraintKind::Horizontal, {lineId}, {}};
        aligned = true;
    } else if (std::fabs(std::remainder(angle - 90, 180.0)) <= tolerance) {
        result << SketchConstraint{next++, ConstraintKind::Vertical, {lineId}, {}};
        aligned = true;
    }
    auto attach = [&](const Snap &snap, int pointId) {
        if (snap.kind == SnapKind::OnCurve) {
            result << SketchConstraint{next++, ConstraintKind::PointOnEntity, {pointId, snap.entityId}, {}};
        } else if (snap.kind == SnapKind::Midpoint) {
            result << SketchConstraint{next++, ConstraintKind::Midpoint, {pointId, snap.entityId}, {}};
        } else if (snap.kind == SnapKind::Intersection) {
            result << SketchConstraint{next++, ConstraintKind::PointOnEntity, {pointId, snap.entityId}, {}};
            result << SketchConstraint{next++, ConstraintKind::PointOnEntity, {pointId, snap.otherEntityId}, {}};
        } else if (snap.kind == SnapKind::Tangent) {
            const SketchEntity *curve = entityOf(s, snap.entityId);
            if (!curve)
                return;
            result << SketchConstraint{next++, ConstraintKind::Tangent, {lineId, snap.entityId}, side(s, *line, *curve)};
            result << SketchConstraint{next++, ConstraintKind::PointOnEntity, {pointId, snap.entityId}, {}};
        }
    };
    attach(startSnap, line->a);
    attach(endSnap, line->b);
    const SketchEntity *previous = entityOf(s, previousLine);
    if (!aligned && tolerance >= 0 && previous && previous->kind == EntityKind::Line) {
        const QPointF d1 = pointPosition(s, previous->b) - pointPosition(s, previous->a);
        const QPointF d2 = b - a;
        const double cosine = std::fabs(d1.x() * d2.x() + d1.y() * d2.y()) / (std::hypot(d1.x(), d1.y()) * std::hypot(d2.x(), d2.y()));
        const double between = std::acos(std::clamp(cosine, 0.0, 1.0)) * 180 / M_PI;
        if (std::fabs(between - 90) <= tolerance)
            result << SketchConstraint{next++, ConstraintKind::Perpendicular, {previousLine, lineId}, {}};
    }
    return result;
}

QVector<SketchConstraint> constraintsForSelection(const Sketch &s, ConstraintKind kind, const SketchSelection &selection,
                                                  int firstId, QString *why)
{
    QVector<SketchConstraint> result;
    int next = firstId;
    QVector<int> lines;
    QVector<int> curves;
    for (int id : selection.entities) {
        const SketchEntity *e = entityOf(s, id);
        if (!e)
            continue;
        if (e->kind == EntityKind::Line)
            lines << id;
        else
            curves << id;
    }
    const QVector<int> &points = selection.points;
    const int count = int(points.size() + lines.size() + curves.size());
    auto refuse = [&](const QString &text) {
        if (why)
            *why = text;
        return QVector<SketchConstraint>();
    };
    auto add = [&](ConstraintKind k, QVector<int> refs, const QString &expression = {}) {
        result << SketchConstraint{next++, k, refs, expression};
    };
    switch (kind) {
    case ConstraintKind::Horizontal:
    case ConstraintKind::Vertical:
        if (!lines.isEmpty() && count == lines.size()) {
            for (int line : lines)
                add(kind, {line});
            return result;
        }
        if (points.size() == 2 && count == 2) {
            add(kind == ConstraintKind::Horizontal ? ConstraintKind::VerticalDistance : ConstraintKind::HorizontalDistance, {points[0], points[1]}, "0");
            return result;
        }
        return refuse("Select lines, or two points");
    case ConstraintKind::Coincident:
        if (points.size() == 2 && count == 2) {
            add(kind, {points[0], points[1]});
            return result;
        }
        if (points.size() == 1 && count == 2) {
            add(ConstraintKind::PointOnEntity, {points[0], lines.isEmpty() ? curves[0] : lines[0]});
            return result;
        }
        return refuse("Select two points, or a point and a curve");
    case ConstraintKind::Parallel:
    case ConstraintKind::Perpendicular:
    case ConstraintKind::Collinear:
        if (lines.size() == 2 && count == 2) {
            add(kind, {lines[0], lines[1]});
            return result;
        }
        return refuse("Select two lines");
    case ConstraintKind::Tangent:
        if (count == 2 && lines.size() == 1 && curves.size() == 1) {
            add(kind, {lines[0], curves[0]}, side(s, *entityOf(s, lines[0]), *entityOf(s, curves[0])));
            return result;
        }
        if (count == 2 && curves.size() == 2) {
            const SketchEntity *c0 = entityOf(s, curves[0]);
            const SketchEntity *c1 = entityOf(s, curves[1]);
            const QPointF d = pointPosition(s, c0->centre) - pointPosition(s, c1->centre);
            const bool inside = std::hypot(d.x(), d.y()) < std::max(c0->radius, c1->radius);
            add(kind, {curves[0], curves[1]}, inside ? "internal" : "external");
            return result;
        }
        return refuse("Select a line and a circle or arc, or two circles or arcs");
    case ConstraintKind::Equal:
        if (count == 2 && lines.size() == 2) {
            add(kind, {lines[0], lines[1]});
            return result;
        }
        if (count == 2 && curves.size() == 2) {
            add(kind, {curves[0], curves[1]});
            return result;
        }
        return refuse("Select two lines, or two circles or arcs");
    case ConstraintKind::Concentric:
        if (count == 2 && curves.size() == 2) {
            add(kind, {curves[0], curves[1]});
            return result;
        }
        return refuse("Select two circles or arcs");
    case ConstraintKind::Midpoint:
        if (count == 2 && points.size() == 1 && lines.size() == 1) {
            add(kind, {points[0], lines[0]});
            return result;
        }
        return refuse("Select a point and a line");
    case ConstraintKind::Symmetric:
        if (count == 3 && points.size() == 2 && lines.size() == 1) {
            add(kind, {points[0], points[1], lines[0]});
            return result;
        }
        return refuse("Select two points and a line");
    case ConstraintKind::Fixed:
        if (!points.isEmpty() && count == points.size()) {
            for (int id : points) {
                const QPointF p = pointPosition(s, id);
                add(kind, {id}, QString::number(p.x(), 'g', 17) + "," + QString::number(p.y(), 'g', 17));
            }
            return result;
        }
        return refuse("Select points");
    default:
        return refuse("Use the Dimension tool");
    }
}

bool constraintApplicable(const Sketch &s, ConstraintKind kind, const SketchSelection &selection)
{
    QString why;
    return !constraintsForSelection(s, kind, selection, 0, &why).isEmpty();
}
}
