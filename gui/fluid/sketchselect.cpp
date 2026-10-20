// gui/fluid/sketchselect.cpp
#include "sketchcontroller.h"
#include "sketchgeom.h"
#include <QSet>
#include <cmath>

namespace Fluid {
namespace {
// Window selection tests samples, so lines are subdivided like curves.
QVector<QPointF> samplesOf(const Sketch &s, const SketchEntity &e)
{
    const QVector<QPointF> samples = entitySamples(s, e, 32);
    if (e.kind != EntityKind::Line)
        return samples;
    QVector<QPointF> out;
    for (int i = 0; i <= 32; ++i)
        out << samples[0] + (samples[1] - samples[0]) * (i / 32.0);
    return out;
}
}

void SketchController::selectPress(QPointF p)
{
    dragCandidate = -1;
    if (pendingConstraint)
        return;
    const Pick pick = pickAt(p);
    int point = pick.point;
    if (point < 0 && pick.entity >= 0) {
        for (const auto &e : current.entities) {
            if (e.id != pick.entity)
                continue;
            double best = INFINITY;
            for (int id : entityPointIds(e)) {
                if (id < 0 || !lastSolve.freePoints.contains(id))
                    continue;
                const QPointF q = pointPosition(current, id);
                const double d = std::hypot(q.x() - p.x(), q.y() - p.y());
                if (d < best) {
                    best = d;
                    point = id;
                }
            }
        }
    }
    if (point >= 0 && lastSolve.freePoints.contains(point))
        dragCandidate = point;
    else if (pick.point >= 0)
        dragCandidate = -2;
}

void SketchController::selectMove(QPointF p)
{
    hoverSnap = Snap{};
    hoverSnap.point = p;
    if (!pressAt)
        return;
    const double moved = std::hypot(p.x() - pressAt->x(), p.y() - pressAt->y());
    if (dragPoint < 0 && moved <= 3 / ppu)
        return;
    if (dragPoint >= 0 || dragCandidate >= 0) {
        if (dragPoint < 0) {
            dragPoint = dragCandidate;
            dragKey = nextKey++;
        }
        Sketch after = current;
        const SolveResult result = solveDrag(after, evaluatorFor({}), dragPoint, p);
        if (result.status == SketchStatus::Conflicting)
            return;
        current = after;
        lastSolve = result;
        commit(current, "Drag", dragKey, {});
        return;
    }
    if (dragCandidate == -2) {
        shown.message = "Fully constrained";
        return;
    }
    shown.window = QRectF(*pressAt, p).normalized();
    shown.crossing = p.x() < pressAt->x();
}

void SketchController::selectRelease(QPointF p)
{
    if (dragPoint >= 0) {
        dragPoint = -1;
        dragCandidate = -1;
        dragKey = 0;
        return;
    }
    const bool additive = pendingConstraint.has_value() || (modifiers & (Qt::ShiftModifier | Qt::ControlModifier));
    SketchSelection &selection = shown.selection;
    if (shown.window) {
        const QRectF box = *shown.window;
        const bool crossing = shown.crossing;
        if (!additive)
            selection = {};
        QSet<int> fullyInside;
        for (const auto &e : current.entities) {
            const QVector<QPointF> samples = samplesOf(current, e);
            bool all = true;
            bool any = false;
            for (const QPointF &q : samples) {
                const bool inside = box.contains(q);
                all &= inside;
                any |= inside;
            }
            if (all)
                fullyInside.insert(e.id);
            if ((crossing ? any : all) && !selection.entities.contains(e.id))
                selection.entities << e.id;
        }
        QSet<int> heldOutside;
        if (!crossing) {
            for (const auto &e : current.entities) {
                if (fullyInside.contains(e.id))
                    continue;
                for (int id : entityPointIds(e))
                    heldOutside << id;
            }
        }
        for (const auto &q : current.points) {
            if (!box.contains(QPointF(q.x, q.y)))
                continue;
            if (heldOutside.contains(q.id))
                continue;
            if (!selection.points.contains(q.id))
                selection.points << q.id;
        }
        shown.window.reset();
        dragCandidate = -1;
        return;
    }
    dragCandidate = -1;
    const Pick pick = pickAt(p);
    auto toggle = [](QVector<int> &list, int id) {
        if (list.contains(id))
            list.removeAll(id);
        else
            list << id;
    };
    if (!additive)
        selection = {};
    if (pick.point >= 0)
        toggle(selection.points, pick.point);
    else if (pick.constraint >= 0)
        toggle(selection.constraints, pick.constraint);
    else if (pick.entity >= 0)
        toggle(selection.entities, pick.entity);
}

bool SketchController::applyConstraint(ConstraintKind kind)
{
    QString why;
    const auto made = constraintsForSelection(current, kind, shown.selection, nextConstraintId(current), &why);
    if (made.isEmpty()) {
        shown.message = why;
        rebuildView();
        return false;
    }
    Sketch after = current;
    after.constraints += made;
    const bool ok = solveAndCommit(after, "Constraint", 0, {}, false, &why);
    if (!ok)
        shown.message = why;
    rebuildView();
    return ok;
}

void SketchController::chooseConstraint(ConstraintKind kind)
{
    endGesture();
    active = SketchTool::Select;
    if (shown.selection.constraints.isEmpty() && constraintApplicable(current, kind, shown.selection)) {
        applyConstraint(kind);
        return;
    }
    shown.selection = {};
    pendingConstraint = kind;
    QString why;
    constraintsForSelection(current, kind, shown.selection, 0, &why);
    shown.message = why;
    rebuildView();
}

bool SketchController::deleteSelection()
{
    const SketchSelection selection = shown.selection;
    if (selection.isEmpty())
        return false;
    Sketch after = current;
    QSet<int> points(selection.points.begin(), selection.points.end());
    points.remove(0);
    QSet<int> entities(selection.entities.begin(), selection.entities.end());
    for (auto &e : after.entities) {
        // R4: a deleted handle makes its tangent automatic again; a deleted
        // fit point deletes its spline.
        for (int &handle : e.handles)
            if (points.contains(handle))
                handle = -1;
        bool uses = points.contains(e.a) || points.contains(e.b) || points.contains(e.centre);
        for (int id : e.fit)
            uses |= points.contains(id);
        if (uses)
            entities.insert(e.id);
    }
    QSet<int> orphans;
    for (const auto &e : after.entities)
        if (entities.contains(e.id))
            for (int id : entityPointIds(e))
                orphans << id;
    after.entities.removeIf([&](const SketchEntity &e) {
        return entities.contains(e.id);
    });
    QSet<int> stillUsed = {0};
    for (const auto &e : after.entities)
        for (int id : entityPointIds(e))
            stillUsed << id;
    for (int id : orphans)
        if (id >= 0 && !stillUsed.contains(id))
            points.insert(id);
    const QSet<int> constraints(selection.constraints.begin(), selection.constraints.end());
    after.constraints.removeIf([&](const SketchConstraint &c) {
        if (constraints.contains(c.id))
            return true;
        for (int j = 0; j < c.refs.size(); ++j)
            if (constraintRefIsPoint(c.kind, j) ? points.contains(c.refs[j]) : entities.contains(c.refs[j]))
                return true;
        return false;
    });
    after.points.removeIf([&](const SketchPoint &p) {
        return points.contains(p.id);
    });
    shown.selection = {};
    QString why;
    const bool ok = solveAndCommit(after, "Delete", 0, {}, false, &why);
    if (!ok)
        shown.message = why;
    return ok;
}

bool SketchController::toggleConstruction()
{
    if (shown.selection.entities.isEmpty()) {
        construction = !construction;
        rebuildView();
        return true;
    }
    Sketch after = current;
    for (auto &e : after.entities)
        if (shown.selection.entities.contains(e.id))
            e.construction = !e.construction;
    QString why;
    const bool ok = solveAndCommit(after, "Construction", 0, {}, false, &why);
    rebuildView();
    return ok;
}
}
