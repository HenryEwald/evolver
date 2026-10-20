// gui/fluid/sketchannotate.cpp
#include "sketchcontroller.h"
#include "sketchgeom.h"
#include <QHash>
#include <cmath>

namespace Fluid {
namespace {
bool isDimension(const SketchConstraint &c)
{
    switch (c.kind) {
    case ConstraintKind::HorizontalDistance:
    case ConstraintKind::VerticalDistance:
        return c.expression.trimmed() != "0";
    case ConstraintKind::Distance:
    case ConstraintKind::Radius:
    case ConstraintKind::Diameter:
    case ConstraintKind::Angle:
        return true;
    default:
        return false;
    }
}

ConstraintKind glyphKind(const SketchConstraint &c)
{
    if (c.kind == ConstraintKind::VerticalDistance)
        return ConstraintKind::Horizontal;
    if (c.kind == ConstraintKind::HorizontalDistance)
        return ConstraintKind::Vertical;
    return c.kind;
}

struct Frame {
    QPointF anchor;
    QPointF tangent;
    QPointF normal;
};

Frame frameOf(const Sketch &s, int entityId)
{
    Frame f{QPointF(), QPointF(1, 0), QPointF(0, 1)};
    for (const auto &e : s.entities) {
        if (e.id != entityId)
            continue;
        if (e.kind == EntityKind::Line) {
            const QPointF a = pointPosition(s, e.a);
            const QPointF b = pointPosition(s, e.b);
            const QPointF d = b - a;
            const double l = std::hypot(d.x(), d.y());
            f.anchor = (a + b) / 2;
            if (l > 0) {
                f.tangent = d / l;
                f.normal = QPointF(-f.tangent.y(), f.tangent.x());
            }
        } else if (e.kind == EntityKind::Circle) {
            f.anchor = pointPosition(s, e.centre) + QPointF(0, e.radius);
        } else if (e.kind == EntityKind::Spline) {
            const QVector<CubicSegment> segments = splineSegments(s, e);
            const QPointF d = splineDerivative(segments, 0.5);
            const double l = std::hypot(d.x(), d.y());
            f.anchor = splinePoint(segments, 0.5);
            if (l > 0) {
                f.tangent = d / l;
                f.normal = QPointF(-f.tangent.y(), f.tangent.x());
            }
        } else {
            const QPointF c = pointPosition(s, e.centre);
            const QPointF a = pointPosition(s, e.a) - c;
            const QPointF b = pointPosition(s, e.b) - c;
            const double start = std::atan2(a.y(), a.x());
            double sweep = std::atan2(b.y(), b.x()) - start;
            if (sweep <= 0)
                sweep += 2 * M_PI;
            const double mid = start + sweep / 2;
            f.normal = QPointF(std::cos(mid), std::sin(mid));
            f.tangent = QPointF(-f.normal.y(), f.normal.x());
            f.anchor = c + f.normal * e.radius;
        }
    }
    return f;
}

const SketchEntity *entityOf(const Sketch &s, int id)
{
    for (const auto &e : s.entities)
        if (e.id == id)
            return &e;
    return nullptr;
}

double measured(const Sketch &s, const SketchConstraint &c)
{
    switch (c.kind) {
    case ConstraintKind::Radius:
    case ConstraintKind::Diameter: {
        const SketchEntity *e = entityOf(s, c.refs[0]);
        const double r = e ? e->radius : 0;
        return c.kind == ConstraintKind::Diameter ? 2 * r : r;
    }
    case ConstraintKind::Angle: {
        const SketchEntity *a = entityOf(s, c.refs[0]);
        const SketchEntity *b = entityOf(s, c.refs[1]);
        if (!a || !b)
            return 0;
        const QPointF u = pointPosition(s, a->b) - pointPosition(s, a->a);
        const QPointF v = pointPosition(s, b->b) - pointPosition(s, b->a);
        return std::atan2(u.x() * v.y() - u.y() * v.x(), u.x() * v.x() + u.y() * v.y()) * 180 / M_PI;
    }
    default: {
        const QPointF d = pointPosition(s, c.refs[1]) - pointPosition(s, c.refs[0]);
        if (c.kind == ConstraintKind::HorizontalDistance)
            return d.x();
        if (c.kind == ConstraintKind::VerticalDistance)
            return d.y();
        return std::hypot(d.x(), d.y());
    }
    }
}
}

bool drawnAsDimension(const SketchConstraint &c, const Evaluator &evaluator)
{
    if (!isDimension(c))
        return false;
    if (c.driven)
        return true;
    if (c.kind != ConstraintKind::HorizontalDistance && c.kind != ConstraintKind::VerticalDistance)
        return true;
    // An axis distance that evaluates to zero is an alignment: it is drawn
    // with the Horizontal/Vertical glyph, never as a "0" dimension label.
    QString why;
    const auto value = evaluator.value(c.expression, &why);
    return !value || std::abs(*value) >= 1e-12;
}

void SketchController::annotate()
{
    shown.glyphs.clear();
    shown.dimensions.clear();
    shown.dimensionPreview.reset();
    shown.dimensionPoints = dimensionPoints;
    shown.dimensionEntities = dimensionEntities;
    QHash<int, int> stacked;
    const Evaluator evaluator = evaluatorFor({});
    auto constraints = current.constraints;
    if (active == SketchTool::Dimension && editingDimension < 0) {
        auto preview = dimensionConstraint(QString::number(measuredDimension(), 'g', 6));
        if (preview) {
            preview->id = -1;
            preview->label = dimensionLabel.value_or(cursor);
            constraints.append(*preview);
        }
    }
    for (const auto &c : constraints) {
        if (c.refs.isEmpty())
            continue;
        if (c.id < 0 || drawnAsDimension(c, evaluator)) {
            SketchDimensionView view;
            view.constraintId = c.id;
            view.kind = c.kind;
            view.driven = c.driven;
            if (c.kind == ConstraintKind::Radius || c.kind == ConstraintKind::Diameter) {
                for (const auto &e : current.entities)
                    if (e.id == c.refs[0]) {
                        view.from = pointPosition(current, e.centre);
                        view.to = view.from + QPointF(e.radius, 0);
                        view.label = c.label.value_or(view.from + QPointF(e.radius + 24 / ppu, 0));
                    }
            } else if (c.kind == ConstraintKind::Angle) {
                view.from = frameOf(current, c.refs[0]).anchor;
                view.to = frameOf(current, c.refs[1]).anchor;
            } else {
                view.from = pointPosition(current, c.refs[0]);
                view.to = pointPosition(current, c.refs[1]);
            }
            if (c.kind != ConstraintKind::Radius && c.kind != ConstraintKind::Diameter) {
                const QPointF d = view.to - view.from;
                const double l = std::hypot(d.x(), d.y());
                const QPointF n = l > 0 ? QPointF(-d.y() / l, d.x() / l) : QPointF(0, 1);
                view.label = c.label.value_or((view.from + view.to) / 2 + n * (24 / ppu));
            }
            bool plain = false;
            c.expression.toDouble(&plain);
            QString why;
            const auto value = evaluator.value(c.expression, &why);
            view.text = plain || !value ? c.expression : c.expression + " = " + QString::number(*value, 'g', 6);
            if (c.driven)
                view.text = "(" + QString::number(measured(current, c), 'g', 6) + ")";
            if (c.id < 0)
                shown.dimensionPreview = view;
            else
                shown.dimensions << view;
            continue;
        }
        if (c.driven)
            continue;
        const bool pointFirst = constraintRefIsPoint(c.kind, 0);
        const int key = pointFirst ? -1 - c.refs[0] : c.refs[0];
        int &slot = stacked[key];
        const int n = slot++;
        QPointF anchor;
        if (pointFirst) {
            anchor = pointPosition(current, c.refs[0]) + QPointF(10, -10) / ppu + QPointF(16 * n / ppu, 0);
        } else {
            const Frame f = frameOf(current, c.refs[0]);
            anchor = f.anchor + f.normal * (14 / ppu) + f.tangent * (16 * n / ppu);
        }
        shown.glyphs << SketchGlyph{c.id, glyphKind(c), anchor};
    }
    switch (active) {
    case SketchTool::Line:
        shown.hint = "Click to place end point · Tab: type length / angle · Shift: suspend snaps · Esc: end chain";
        break;
    case SketchTool::Rectangle:
        shown.hint = "Click the opposite corner · Tab: type width / height · Esc: cancel";
        break;
    case SketchTool::Circle:
        shown.hint = "Click to set the radius · Tab: type the diameter · Esc: cancel";
        break;
    case SketchTool::Arc:
        shown.hint = "Click centre, start, then end (counterclockwise) · Esc: cancel";
        break;
    case SketchTool::Dimension:
        shown.hint = dimensionLabel ? "Type a dimension, then Enter to apply · Esc: cancel"
            : shown.dimensionPreview ? "Move to position the dimension · Click to place · Esc: cancel"
            : dimensionPoints.size() == 1 ? "Pick a second point · Esc: cancel"
            : "Pick points, a line, two lines, a circle or an arc · Esc: cancel";
        break;
    case SketchTool::Select:
        shown.hint = "Click to select · Shift adds · drag a window · drag free geometry · Delete removes";
        break;
    default:
        shown.hint = toolHint();
        break;
    }
}
}
