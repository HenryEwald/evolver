// gui/fluid/sketchpick.cpp
#include "sketchcontroller.h"
#include <cmath>

namespace Fluid {

SketchController::Pick SketchController::pickAt(QPointF p) const
{
    Pick pick;
    const double r = radius();
    double best = r;
    for (const auto &q : current.points) {
        const double d = std::hypot(q.x - p.x(), q.y - p.y());
        if (d <= best) {
            best = d;
            pick.point = q.id;
        }
    }
    if (pick.point >= 0)
        return pick;
    best = r;
    for (const auto &g : shown.glyphs) {
        const double d = std::hypot(g.anchor.x() - p.x(), g.anchor.y() - p.y());
        if (d <= best) {
            best = d;
            pick.constraint = g.constraintId;
        }
    }
    for (const auto &v : shown.dimensions) {
        const double d = std::hypot(v.label.x() - p.x(), v.label.y() - p.y());
        if (d <= best) {
            best = d;
            pick.constraint = v.constraintId;
        }
    }
    if (pick.constraint >= 0)
        return pick;
    best = r;
    for (const auto &e : current.entities) {
        const double d = distanceToEntity(current, e.id, p);
        if (d <= best) {
            best = d;
            pick.entity = e.id;
        }
    }
    return pick;
}

void SketchController::rebuildView()
{
    SketchView v;
    v.cursor = hoverSnap.point;
    v.snap = hoverSnap;
    v.selection = shown.selection;
    v.message = shown.message;
    v.window = shown.window;
    v.crossing = shown.crossing;
    v.glyphs = shown.glyphs;
    v.dimensions = shown.dimensions;
    v.offerDriven = refusedDimension.has_value();
    const Pick hover = pickAt(cursor);
    v.hoverPoint = hover.point;
    v.hoverEntity = hover.entity;
    v.hoverConstraint = hover.constraint;
    auto input = [&](SketchInputKind kind, QPointF anchor, const QString &measured) {
        SketchInput in;
        in.kind = kind;
        in.anchor = anchor;
        const auto text = lockedText(kind);
        in.locked = text.has_value();
        in.text = text.value_or(measured);
        v.inputs << in;
    };
    auto number = [](double x) {
        return QString::number(x, 'g', 6);
    };
    const QPointF end = hoverSnap.point;
    const double offset = 18 / ppu;
    if (!clicks.isEmpty()) {
        if (active == SketchTool::Line) {
            const QPointF start = clicks.last().point;
            v.pendingLines << QLineF(start, end);
            const QPointF d = end - start;
            const double l = std::hypot(d.x(), d.y());
            const QPointF n = l > 0 ? QPointF(-d.y() / l, d.x() / l) : QPointF(0, 1);
            input(SketchInputKind::Length, (start + end) / 2 + n * offset, number(l));
            input(SketchInputKind::Angle, start + QPointF(offset, offset), number(std::atan2(d.y(), d.x()) * 180 / M_PI));
            Sketch probe = current;
            const int a = pointForSnap(probe, clicks.last());
            const int b = pointForSnap(probe, hoverSnap);
            if (a != b) {
                const int line = nextEntityId(probe);
                probe.entities.append({line, EntityKind::Line, a, b, -1, 0, construction});
                v.inferred = inferLine(probe, line, clicks.last(), hoverSnap, chainPreviousLine, nextConstraintId(probe));
            }
        } else if (active == SketchTool::Rectangle) {
            const QPointF a = clicks.first().point;
            const QPointF b(end.x(), a.y());
            const QPointF d(a.x(), end.y());
            v.pendingLines << QLineF(a, b) << QLineF(b, end) << QLineF(end, d) << QLineF(d, a);
            input(SketchInputKind::Width, (a + b) / 2 + QPointF(0, -offset), number(std::fabs(end.x() - a.x())));
            input(SketchInputKind::Height, (b + end) / 2 + QPointF(offset, 0), number(std::fabs(end.y() - a.y())));
        } else if (active == SketchTool::Circle) {
            const QPointF centre = clicks.first().point;
            const double r = std::hypot(end.x() - centre.x(), end.y() - centre.y());
            v.pendingCurves << PendingCurve{centre, end, end, r, true};
            input(SketchInputKind::Diameter, centre + QPointF(r + offset, 0), number(2 * r));
        } else if (active == SketchTool::Arc) {
            const QPointF centre = clicks.first().point;
            if (clicks.size() == 1) {
                v.pendingLines << QLineF(centre, end);
            } else {
                const QPointF s = clicks[1].point;
                const double r = std::hypot(s.x() - centre.x(), s.y() - centre.y());
                v.pendingCurves << PendingCurve{centre, s, end, r, false};
            }
        }
    }
    if (active == SketchTool::Dimension && dimensionLabel)
        input(SketchInputKind::Value, *dimensionLabel, number(measuredDimension()));
    previewTools(v);
    previewEdits(v);
    shown = v;
    annotate();
}
}
