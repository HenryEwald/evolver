// R4 edit tools: canvas input and transaction glue for the pure edit APIs.
#include "sketchcontroller.h"
#include "sketchedit.h"
#include "sketchgeom.h"
#include <cmath>
#include <limits>

namespace Fluid {
namespace {
// Match the core's forward-first traversal to translate a picked line's
// stored a-to-b side into the chain's ordered left side.
std::optional<bool> offsetReversed(const Sketch &s, const QVector<int> &ids, int clicked, bool reverse)
{
    if (ids.isEmpty())
        return std::nullopt;
    const SketchEntity *first = findEntity(s, ids.first());
    int end = reverse ? first->a : first->b;
    bool clickedReverse = reverse;
    QSet<int> used = {first->id};
    while (used.size() < ids.size()) {
        const SketchEntity *next = nullptr;
        for (int id : ids) {
            const SketchEntity *candidate = findEntity(s, id);
            if (!used.contains(id) && (candidate->a == end || candidate->b == end)) {
                if (next)
                    return std::nullopt;
                next = candidate;
            }
        }
        if (!next)
            return std::nullopt;
        const bool reversed = next->b == end;
        if (next->id == clicked)
            clickedReverse = reversed;
        end = reversed ? next->a : next->b;
        used.insert(next->id);
    }
    return clickedReverse;
}
}

int SketchController::editEntityAt(QPointF p) const
{
    int id = -1;
    double best = radius();
    for (const auto &e : current.entities) {
        const double d = distanceToEntity(current, e.id, p);
        if (d <= best) {
            best = d;
            id = e.id;
        }
    }
    return id;
}

QVector<int> SketchController::editChain(int id) const
{
    QVector<int> chain;
    const SketchEntity *first = findEntity(current, id);
    if (!first)
        return chain;
    chain.append(id);
    if (first->kind == EntityKind::Circle)
        return chain;
    QSet<int> ends = {first->a, first->b};
    for (int i = 0; i < chain.size(); ++i) {
        for (const auto &e : current.entities) {
            if (e.kind == EntityKind::Circle || e.construction != first->construction || chain.contains(e.id))
                continue;
            if (ends.contains(e.a) || ends.contains(e.b)) {
                chain.append(e.id);
                ends.insert(e.a);
                ends.insert(e.b);
            }
        }
    }
    QMap<int, int> degree;
    for (int entity : chain) {
        const SketchEntity *e = findEntity(current, entity);
        ++degree[e->a];
        ++degree[e->b];
    }
    // The core walks outward from its first edge. An open chain must
    // start with an end edge even when the user picks an interior edge.
    for (int i = 0; i < chain.size(); ++i) {
        const SketchEntity *e = findEntity(current, chain[i]);
        if (degree.value(e->a) == 1 || degree.value(e->b) == 1) {
            chain.swapItemsAt(0, i);
            break;
        }
    }
    return chain;
}

bool SketchController::finishEdit(const std::optional<Sketch> &after, const QString &what, const NewParameters &added, QString why)
{
    if (!after) {
        shown.message = why;
        return false;
    }
    const QStringList dangling = danglingReferences(*after);
    if (!dangling.isEmpty()) {
        shown.message = dangling.join("; ");
        return false;
    }
    if (!solveAndCommit(*after, what, 0, added, false, &why)) {
        shown.message = why;
        return false;
    }
    shown.selection = {};
    endGesture();
    return true;
}

void SketchController::editClick(QPointF p)
{
    QString why;
    if (active == SketchTool::Project)
        return;
    if (active == SketchTool::Trim || active == SketchTool::Extend || active == SketchTool::Break) {
        const int entity = editEntityAt(p);
        std::optional<Sketch> after;
        QString what;
        if (active == SketchTool::Trim) {
            after = trimEntity(current, entity, p, &why);
            what = "Trim sketch";
        } else if (active == SketchTool::Extend) {
            after = extendEntity(current, entity, p, &why);
            what = "Extend sketch";
        } else {
            after = breakEntity(current, entity, p, &why);
            what = "Break sketch";
        }
        finishEdit(after, what, {}, why);
        return;
    }
    if (active == SketchTool::Mirror) {
        const int axis = editEntityAt(p);
        const auto after = mirrorEntities(current, shown.selection.entities, axis, &why);
        finishEdit(after, "Mirror sketch", {}, why);
        return;
    }
    if (!clicks.isEmpty())
        return;
    if (active == SketchTool::Fillet || active == SketchTool::CircularPattern) {
        editPoint = pickAt(p).point;
        if (editPoint < 0) {
            shown.message = active == SketchTool::Fillet ? "Click a corner point" : "Click a centre point";
            return;
        }
    } else if (active == SketchTool::Offset) {
        editEntity = editEntityAt(p);
        if (editEntity < 0) {
            shown.message = "Click an entity to offset its chain";
            return;
        }
        editEntities = editChain(editEntity);
    }
    if (active == SketchTool::CircularPattern && shown.selection.entities.isEmpty()) {
        shown.message = "Select geometry before creating a circular pattern";
        return;
    }
    Snap clicked;
    clicked.point = p;
    clicks.append(clicked);
    shown.message.clear();
}

double SketchController::offsetDistance() const
{
    const SketchEntity *e = findEntity(current, editEntity);
    if (!e)
        return 0;
    if (e->kind == EntityKind::Arc || e->kind == EntityKind::Circle) {
        const QPointF d = cursor - pointAt(current, e->centre);
        const double outward = std::hypot(d.x(), d.y()) - e->radius;
        if (e->kind == EntityKind::Circle)
            return outward;
        // Positive distance is the traversal's left: inward for a
        // counter-clockwise arc, outward for a clockwise one.
        auto arcReversed = offsetReversed(current, editEntities, editEntity, false);
        if (!arcReversed)
            arcReversed = offsetReversed(current, editEntities, editEntity, true);
        return arcReversed.value_or(false) ? outward : -outward;
    }
    const QPointF a = pointAt(current, e->a);
    const QPointF d = pointAt(current, e->b) - a;
    const double length = std::hypot(d.x(), d.y());
    const QPointF v = cursor - a;
    auto reversed = offsetReversed(current, editEntities, editEntity, false);
    if (!reversed)
        reversed = offsetReversed(current, editEntities, editEntity, true);
    const double side = length > 0 ? (d.x() * v.y() - d.y() * v.x()) / length : 0;
    return reversed.value_or(false) ? -side : side;
}

bool SketchController::commitEdit()
{
    if (active != SketchTool::Pattern && clicks.isEmpty())
        return false;
    QString why;
    NewParameters added;
    auto value = [&](SketchInputKind kind, double fallback, QString *expression = nullptr) -> std::optional<double> {
        if (rejectedInputs.contains(int(kind))) {
            why = "Correct the invalid value before committing";
            return std::nullopt;
        }
        const auto text = lockedText(kind);
        QString expr = QString::number(fallback, 'g', 17);
        double v = fallback;
        if (text) {
            NewParameters extra;
            if (!parseValue(*text, &expr, &extra, &v, &why))
                return std::nullopt;
            added += extra;
        }
        if (expression)
            *expression = expr;
        return v;
    };
    std::optional<Sketch> after;
    QString what;
    if (active == SketchTool::Fillet) {
        QString expression;
        const auto r = value(SketchInputKind::Radius, radius(), &expression);
        if (r)
            after = filletCorner(current, editPoint, *r, expression, &why);
        what = "Fillet sketch";
    } else if (active == SketchTool::Offset) {
        const double side = offsetDistance();
        const auto d = value(SketchInputKind::Distance, std::fabs(side));
        if (d)
            after = offsetChain(current, editEntities, (side < 0 ? -1 : 1) * std::fabs(*d), &why);
        what = "Offset sketch";
    } else if (active == SketchTool::Pattern || active == SketchTool::CircularPattern) {
        auto count = [&](SketchInputKind kind, int fallback) -> std::optional<int> {
            const auto n = value(kind, fallback);
            if (!n)
                return std::nullopt;
            if (*n < 1 || *n > std::numeric_limits<int>::max() || std::floor(*n) != *n) {
                why = "Pattern counts must be positive whole numbers within the integer range";
                return std::nullopt;
            }
            return int(*n);
        };
        const auto n1 = count(SketchInputKind::Count, 2);
        if (active == SketchTool::Pattern) {
            const auto n2 = count(SketchInputKind::Count2, 1);
            QString dxExpression;
            QString dyExpression;
            const auto dx = value(SketchInputKind::Spacing, 10, &dxExpression);
            const auto dy = value(SketchInputKind::Spacing2, 10, &dyExpression);
            if (n1 && n2 && dx && dy)
                after = rectangularPattern(current, shown.selection.entities, *n1, *n2, {*dx, *dy}, dxExpression, dyExpression, &why);
            what = "Pattern sketch";
        } else {
            const auto angle = value(SketchInputKind::Angle, 360);
            if (n1 && angle)
                after = circularPattern(current, shown.selection.entities, editPoint, *n1, *angle, &why);
            what = "Circular pattern sketch";
        }
    } else {
        return false;
    }
    return finishEdit(after, what, added, why);
}

bool SketchController::projectLoops(const QVector<QVector<QPointF>> &loops)
{
    QString why;
    const auto after = Fluid::projectLoops(current, loops, &why);
    const bool done = finishEdit(after, "Project sketch", {}, why);
    rebuildView();
    return done;
}

bool SketchController::projectPolylines(const QVector<QVector<QPointF>> &polylines)
{
    QString why;
    const auto after = Fluid::projectPolylines(current, polylines, &why);
    const bool done = finishEdit(after, "Project sketch", {}, why);
    rebuildView();
    return done;
}

void SketchController::previewEdits(SketchView &v) const
{
    const QPointF anchor = clicks.isEmpty() ? cursor : clicks.first().point;
    const QPointF step(18 / ppu, 18 / ppu);
    if (active == SketchTool::Pattern && !v.selection.entities.isEmpty()) {
        addInput(v, SketchInputKind::Count, anchor + step, "2");
        addInput(v, SketchInputKind::Spacing, anchor + step * 2, "10");
        addInput(v, SketchInputKind::Count2, anchor + step * 3, "1");
        addInput(v, SketchInputKind::Spacing2, anchor + step * 4, "10");
    }
    if (clicks.isEmpty())
        return;
    if (active == SketchTool::Fillet)
        addInput(v, SketchInputKind::Radius, anchor + step, QString::number(radius(), 'g', 6));
    else if (active == SketchTool::Offset)
        addInput(v, SketchInputKind::Distance, cursor + step, QString::number(std::fabs(offsetDistance()), 'g', 6));
    else if (active == SketchTool::CircularPattern) {
        addInput(v, SketchInputKind::Count, anchor + step, "2");
        addInput(v, SketchInputKind::Angle, anchor + step * 2, "360");
    }
}
}
