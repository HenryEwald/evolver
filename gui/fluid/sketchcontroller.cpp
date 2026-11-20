// gui/fluid/sketchcontroller.cpp
#include "sketchcontroller.h"
#include <QHash>
#include <QRegularExpression>
#include <cmath>

namespace Fluid {

QStringList sketchToolNames()
{
    return {"select", "line", "rectangle", "circle", "arc", "dimension",
            "centre_rectangle", "circle_2point", "circle_3point", "arc_3point", "arc_tangent", "point",
            "polygon", "slot", "spline", "trim", "extend", "break", "offset", "fillet", "mirror",
            "pattern", "circular_pattern", "project", "ellipse"};
}

int addPoint(Sketch &s, QPointF p)
{
    const int id = nextPointId(s);
    s.points.append({id, p.x(), p.y()});
    return id;
}

int pointForSnap(Sketch &s, const Snap &snap)
{
    if ((snap.kind == SnapKind::Endpoint || snap.kind == SnapKind::Centre) && snap.pointId >= 0)
        return snap.pointId;
    return addPoint(s, snap.point);
}

SketchController::SketchController(const Sketch &sketch, EvaluatorFor evaluator, Commit sink)
    : current(sketch), evaluatorFor(std::move(evaluator)), commit(std::move(sink))
{
    Sketch probe = current;
    lastSolve = solve(probe, evaluatorFor({}));
    rebuildView();
}

void SketchController::reset(const Sketch &sketch)
{
    current = sketch;
    endGesture();
    shown.selection = {};
    Sketch probe = current;
    lastSolve = solve(probe, evaluatorFor({}));
    rebuildView();
}

void SketchController::setTool(SketchTool tool)
{
    endGesture();
    active = tool;
    rebuildView();
}

void SketchController::setPixelsPerUnit(double value)
{
    if (value > 0 && std::isfinite(value))
        ppu = value;
    rebuildView();
}

void SketchController::setSnapSettings(const SnapSettings &settings)
{
    snaps = settings;
}

double SketchController::radius() const
{
    return snaps.radiusPixels / ppu;
}

Snap SketchController::snapAt(QPointF at, std::optional<QPointF> from) const
{
    SnapQuery query;
    query.cursor = at;
    query.pixelsPerUnit = ppu;
    query.from = from;
    SnapSettings settings = snaps;
    if (modifiers & Qt::ShiftModifier)
        settings.enabled = false;
    return findSnap(current, query, settings);
}

bool SketchController::busy() const
{
    return pendingConstraint.has_value() || !clicks.isEmpty() || !locked.isEmpty() || !rejectedInputs.isEmpty() || !dimensionPoints.isEmpty() || !dimensionEntities.isEmpty() || dimensionLabel.has_value() || dragPoint >= 0;
}

void SketchController::endGesture()
{
    if (pendingConstraint)
        shown.message.clear();
    pendingConstraint.reset();
    clicks.clear();
    editEntity = -1;
    editPoint = -1;
    editEntities.clear();
    locked.clear();
    rejectedInputs.clear();
    chainStartPoint = -1;
    chainPreviousLine = -1;
    chainKey = 0;
    dimensionPoints.clear();
    dimensionEntities.clear();
    dimensionLabel.reset();
    editingDimension = -1;
    refusedDimension.reset();
    refusedParameters.clear();
    pressAt.reset();
    dragCandidate = -1;
    dragPoint = -1;
    dragKey = 0;
    shown.window.reset();
}

std::optional<QString> SketchController::lockedText(SketchInputKind kind) const
{
    if (!locked.contains(int(kind)))
        return std::nullopt;
    return locked.value(int(kind));
}

bool SketchController::parseValue(const QString &text, QString *expression, NewParameters *added, double *value, QString *why) const
{
    static const QRegularExpression assignment(R"(^\s*([A-Za-z_][A-Za-z0-9_]*)\s*=\s*(.+)$)");
    const QRegularExpressionMatch match = assignment.match(text);
    NewParameters extra;
    QString expr = text.trimmed();
    if (match.hasMatch()) {
        extra.append({match.captured(1), match.captured(2).trimmed()});
        expr = match.captured(1);
    }
    QString problem;
    const std::optional<double> v = evaluatorFor(extra).value(expr, &problem);
    if (!v || !std::isfinite(*v)) {
        if (why)
            *why = problem.isEmpty() ? "Not a value: " + text : problem;
        return false;
    }
    *expression = expr;
    *added = extra;
    *value = *v;
    return true;
}

bool SketchController::solveAndCommit(const Sketch &after, const QString &what, int key, const NewParameters &added, bool dimension, QString *why)
{
    Sketch solved = after;
    SolveOptions options;
    // D-177: canvas driving dimensions request absolute precision without changing defaults.
    if (dimension)
        options.absoluteResidualTolerance = 1e-12;
    const SolveResult result = solve(solved, evaluatorFor(added), options);
    const bool refused = result.status == SketchStatus::Conflicting || (dimension && result.status == SketchStatus::Redundant);
    if (refused) {
        if (why)
            *why = result.status == SketchStatus::Redundant ? "Over-constrained: the dimension repeats existing constraints"
                                                            : "Over-constrained: these constraints cannot all hold";
        return false;
    }
    current = solved;
    lastSolve = result;
    shown.message.clear();
    commit(current, what, key, added);
    return true;
}

void SketchController::move(QPointF p, Qt::KeyboardModifiers m)
{
    modifiers = m;
    cursor = p;
    if (active == SketchTool::Select) {
        selectMove(p);
        rebuildView();
        return;
    }
    std::optional<QPointF> from;
    if (!clicks.isEmpty())
        from = clicks.last().point;
    hoverSnap = snapAt(p, from);
    rebuildView();
}

void SketchController::press(QPointF p, Qt::KeyboardModifiers m)
{
    modifiers = m;
    cursor = p;
    pressAt = p;
    if (active == SketchTool::Select)
        selectPress(p);
    else if (active == SketchTool::Dimension)
        dimensionClick(p);
}

void SketchController::release(QPointF p, Qt::KeyboardModifiers m)
{
    modifiers = m;
    cursor = p;
    if (active == SketchTool::Select) {
        selectRelease(p);
        if (pendingConstraint && !shown.window) {
            const auto kind = *pendingConstraint;
            QString why;
            const auto made = constraintsForSelection(current, kind, shown.selection, nextConstraintId(current), &why);
            if (!made.isEmpty() && applyConstraint(kind)) {
                pendingConstraint.reset();
                shown.selection = {};
            } else if (made.isEmpty()) {
                shown.message = why;
            }
        }
        pressAt.reset();
        rebuildView();
        return;
    }
    if (active == SketchTool::Dimension) {
        if (pressAt && !dimensionLabel && QLineF(*pressAt,p).length() > 3 / ppu && dimensionConstraint("0"))
            dimensionLabel = p;
        pressAt.reset();
        rebuildView();
        return;
    }
    pressAt.reset();
    std::optional<QPointF> from;
    if (!clicks.isEmpty())
        from = clicks.last().point;
    hoverSnap = snapAt(p, from);
    if (active == SketchTool::Line)
        lineClick(hoverSnap);
    else if (active >= SketchTool::Trim && active <= SketchTool::Project)
        editClick(p);
    else
        shapeClick(hoverSnap);
    rebuildView();
}

bool SketchController::key(int qtKey, Qt::KeyboardModifiers m)
{
    modifiers = m;
    if (qtKey == Qt::Key_Escape) {
        // R4: Esc finishes an open spline of two or more fit points.
        if (active == SketchTool::Spline && clicks.size() >= 2) {
            if (!commitSpline(false))
                endGesture();
            rebuildView();
            return true;
        }
        if (busy())
            endGesture();
        else if (active != SketchTool::Select)
            active = SketchTool::Select;
        else
            shown.selection = {};
        rebuildView();
        return true;
    }
    if (qtKey == Qt::Key_Return || qtKey == Qt::Key_Enter) {
        if (active == SketchTool::Dimension && rejectedInputs.contains(int(SketchInputKind::Value)))
            return false;
        bool done = false;
        if (active == SketchTool::Line && !clicks.isEmpty())
            done = commitLine(hoverSnap);
        else if (active == SketchTool::Rectangle && clicks.size() == 1)
            done = commitRectangle(hoverSnap);
        else if (active == SketchTool::Circle && clicks.size() == 1)
            done = commitCircle(hoverSnap);
        else if (active == SketchTool::Dimension && dimensionLabel)
            done = commitDimension(false);
        else if (active >= SketchTool::Trim && active <= SketchTool::Project)
            done = commitEdit();
        else
            done = keyCommit();
        rebuildView();
        return done;
    }
    if (qtKey == Qt::Key_Delete || qtKey == Qt::Key_Backspace) {
        const bool done = deleteSelection();
        rebuildView();
        return done;
    }
    static const QHash<int, SketchTool> letters = {
        {Qt::Key_L, SketchTool::Line}, {Qt::Key_R, SketchTool::Rectangle}, {Qt::Key_C, SketchTool::Circle},
        {Qt::Key_A, SketchTool::Arc}, {Qt::Key_D, SketchTool::Dimension},
        {Qt::Key_T, SketchTool::Trim}, {Qt::Key_O, SketchTool::Offset}, {Qt::Key_P, SketchTool::Project}};
    if (m == Qt::NoModifier && letters.contains(qtKey)) {
        setTool(letters.value(qtKey));
        return true;
    }
    if (m == Qt::NoModifier && qtKey == Qt::Key_X)
        return toggleConstruction();
    return false;
}

bool SketchController::setInput(int index, const QString &text)
{
    if (index < 0 || index >= shown.inputs.size())
        return false;
    const SketchInputKind kind = shown.inputs[index].kind;
    if (kind == SketchInputKind::Value) {
        refusedDimension.reset();
        refusedParameters.clear();
    }
    QString expression;
    QString why;
    NewParameters added;
    double value = 0;
    if (!parseValue(text, &expression, &added, &value, &why)) {
        locked.remove(int(kind));
        rejectedInputs.insert(int(kind));
        shown.message = why;
        rebuildView();
        return false;
    }
    if (kind == SketchInputKind::Value) {
        const auto constraint = dimensionConstraint(expression);
        if (constraint && value <= 0 && (constraint->kind == ConstraintKind::Radius || constraint->kind == ConstraintKind::Diameter)) {
            locked.remove(int(kind));
            rejectedInputs.insert(int(kind));
            shown.message = "Radius and diameter must be positive";
            rebuildView();
            return false;
        }
    }
    rejectedInputs.remove(int(kind));
    locked.insert(int(kind), text.trimmed());
    shown.message.clear();
    rebuildView();
    return true;
}

void SketchController::lineClick(const Snap &snap)
{
    if (clicks.isEmpty()) {
        clicks << snap;
        chainKey = nextKey++;
        chainPreviousLine = -1;
        chainStartPoint = snap.pointId;
        return;
    }
    commitLine(snap);
}

bool SketchController::commitLine(Snap end)
{
    if (clicks.isEmpty())
        return false;
    const Snap start = clicks.last();
    QString why;
    NewParameters added;
    QString lengthExpression;
    QString angleExpression;
    double lengthValue = 0;
    double angleValue = 0;
    const auto lengthText = lockedText(SketchInputKind::Length);
    const auto angleText = lockedText(SketchInputKind::Angle);
    if (lengthText && !parseValue(*lengthText, &lengthExpression, &added, &lengthValue, &why)) {
        shown.message = why;
        return false;
    }
    NewParameters angleAdded;
    if (angleText && !parseValue(*angleText, &angleExpression, &angleAdded, &angleValue, &why)) {
        shown.message = why;
        return false;
    }
    added += angleAdded;
    QPointF direction = end.point - start.point;
    double distance = std::hypot(direction.x(), direction.y());
    if (angleText) {
        double base = 0;
        for (const auto &e : current.entities)
            if (e.id == chainPreviousLine) {
                const QPointF d = pointPosition(current, e.b) - pointPosition(current, e.a);
                base = std::atan2(d.y(), d.x());
            }
        const double radians = base + angleValue * M_PI / 180;
        direction = QPointF(std::cos(radians), std::sin(radians));
    } else if (distance > 0) {
        direction /= distance;
    }
    if (lengthText)
        distance = lengthValue;
    if (lengthText || angleText) {
        Snap typed;
        typed.point = start.point + direction * distance;
        end = typed;
    }
    Sketch after = current;
    const int a = pointForSnap(after, start);
    const int b = pointForSnap(after, end);
    if (a == b) {
        shown.message = "A line needs two different points";
        return false;
    }
    const int line = nextEntityId(after);
    after.entities.append({line, EntityKind::Line, a, b, -1, 0, construction});
    const double tolerance = angleText ? -1 : 3;
    after.constraints += inferLine(after, line, start, end, chainPreviousLine, nextConstraintId(after), tolerance);
    if (lengthText)
        after.constraints.append({nextConstraintId(after), ConstraintKind::Distance, {a, b}, lengthExpression});
    if (angleText && chainPreviousLine >= 0)
        after.constraints.append({nextConstraintId(after), ConstraintKind::Angle, {chainPreviousLine, line}, angleExpression});
    if (!solveAndCommit(after, "Draw line", chainKey, added, false, &why)) {
        shown.message = why;
        return false;
    }
    if (chainStartPoint < 0)
        chainStartPoint = a;
    chainPreviousLine = line;
    locked.clear();
    if (end.pointId >= 0 && end.pointId == chainStartPoint) {
        endGesture();
        return true;
    }
    Snap next;
    next.kind = SnapKind::Endpoint;
    next.pointId = b;
    next.point = pointPosition(current, b);
    clicks = {next};
    return true;
}
}
