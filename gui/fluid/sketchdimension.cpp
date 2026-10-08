// gui/fluid/sketchdimension.cpp
#include "sketchcontroller.h"
#include <algorithm>
#include <cmath>

namespace Fluid {
namespace {
const SketchEntity *entityIn(const Sketch &s, int id)
{
    for (const auto &e : s.entities)
        if (e.id == id)
            return &e;
    return nullptr;
}
}

void SketchController::dimensionClick(QPointF p)
{
    shown.offerDriven = false;
    if (dimensionLabel)
        return;
    const Pick pick = pickAt(p);
    const int picked = int(dimensionPoints.size() + dimensionEntities.size());
    if (picked == 0) {
        for (const auto &dimension : shown.dimensions) {
            if (dimension.constraintId != pick.constraint)
                continue;
            for (const auto &constraint : current.constraints) {
                if (constraint.id != dimension.constraintId)
                    continue;
                if (constraint.driven) {
                    shown.message = "Driven dimensions measure geometry; edit a driving dimension";
                    return;
                }
                editingDimension = constraint.id;
                dimensionLabel = dimension.label;
                locked.insert(int(SketchInputKind::Value), constraint.expression);
                return;
            }
        }
        const SketchEntity *picked = pick.entity >= 0 ? entityIn(current, pick.entity) : nullptr;
        if (pick.point >= 0)
            dimensionPoints << pick.point;
        else if (picked && picked->kind == EntityKind::Spline)
            shown.message = "Dimension a spline through its fit points";
        else if (pick.entity >= 0)
            dimensionEntities << pick.entity;
        else
            shown.message = "Pick a point, line, circle or arc";
        return;
    }
    if (dimensionPoints.size() == 1 && dimensionEntities.isEmpty()) {
        if (pick.point >= 0 && pick.point != dimensionPoints[0])
            dimensionPoints << pick.point;
        else
            shown.message = "Pick a second point";
        return;
    }
    const SketchEntity *first = dimensionEntities.size() == 1 ? entityIn(current, dimensionEntities[0]) : nullptr;
    const SketchEntity *second = pick.entity >= 0 ? entityIn(current, pick.entity) : nullptr;
    if (first && dimensionPoints.isEmpty() && first->kind == EntityKind::Line && second && second->id != first->id && second->kind == EntityKind::Line) {
        dimensionEntities << second->id;
        return;
    }
    dimensionLabel = p;
}

std::optional<SketchConstraint> SketchController::dimensionConstraint(const QString &expression) const
{
    if (editingDimension >= 0) {
        for (auto constraint : current.constraints) {
            if (constraint.id != editingDimension)
                continue;
            constraint.expression = expression;
            return constraint;
        }
        return std::nullopt;
    }
    SketchConstraint c{nextConstraintId(current), ConstraintKind::Distance, {}, expression};
    c.label = dimensionLabel;
    if (dimensionPoints.size() == 2) {
        const int i = dimensionPoints[0];
        const int j = dimensionPoints[1];
        const QPointF p = pointPosition(current, i);
        const QPointF q = pointPosition(current, j);
        const QPointF l = dimensionLabel.value_or((p + q) / 2);
        const bool outsideY = l.y() > std::max(p.y(), q.y()) || l.y() < std::min(p.y(), q.y());
        const bool outsideX = l.x() > std::max(p.x(), q.x()) || l.x() < std::min(p.x(), q.x());
        if (outsideY && !outsideX) {
            c.kind = ConstraintKind::HorizontalDistance;
            c.refs = q.x() >= p.x() ? QVector<int>{i, j} : QVector<int>{j, i};
        } else if (outsideX && !outsideY) {
            c.kind = ConstraintKind::VerticalDistance;
            c.refs = q.y() >= p.y() ? QVector<int>{i, j} : QVector<int>{j, i};
        } else {
            c.refs = {i, j};
        }
        return c;
    }
    if (dimensionEntities.size() == 2) {
        c.kind = ConstraintKind::Angle;
        c.refs = {dimensionEntities[0], dimensionEntities[1]};
        return c;
    }
    if (dimensionEntities.size() == 1) {
        const SketchEntity *e = entityIn(current, dimensionEntities[0]);
        if (!e || e->kind == EntityKind::Spline)
            return std::nullopt;
        if (e->kind == EntityKind::Line) {
            c.refs = {e->a, e->b};
        } else {
            c.kind = e->kind == EntityKind::Circle ? ConstraintKind::Diameter : ConstraintKind::Radius;
            c.refs = {e->id};
        }
        return c;
    }
    return std::nullopt;
}

double SketchController::measuredDimension() const
{
    const auto c = dimensionConstraint("0");
    if (!c)
        return 0;
    auto at = [&](int id) {
        return pointPosition(current, id);
    };
    switch (c->kind) {
    case ConstraintKind::HorizontalDistance:
        return at(c->refs[1]).x() - at(c->refs[0]).x();
    case ConstraintKind::VerticalDistance:
        return at(c->refs[1]).y() - at(c->refs[0]).y();
    case ConstraintKind::Distance: {
        const QPointF d = at(c->refs[1]) - at(c->refs[0]);
        return std::hypot(d.x(), d.y());
    }
    case ConstraintKind::Radius:
    case ConstraintKind::Diameter: {
        const SketchEntity *e = entityIn(current, c->refs[0]);
        const double r = e ? e->radius : 0;
        return c->kind == ConstraintKind::Diameter ? 2 * r : r;
    }
    case ConstraintKind::Angle: {
        const SketchEntity *a = entityIn(current, c->refs[0]);
        const SketchEntity *b = entityIn(current, c->refs[1]);
        if (!a || !b)
            return 0;
        const QPointF u = at(a->b) - at(a->a);
        const QPointF v = at(b->b) - at(b->a);
        return std::atan2(u.x() * v.y() - u.y() * v.x(), u.x() * v.x() + u.y() * v.y()) * 180 / M_PI;
    }
    default:
        return 0;
    }
}

bool SketchController::commitDimension(bool driven)
{
    QString expression;
    QString why;
    NewParameters added;
    double value = 0;
    const auto text = lockedText(SketchInputKind::Value);
    if (text) {
        if (!parseValue(*text, &expression, &added, &value, &why)) {
            shown.message = why;
            return false;
        }
    } else {
        expression = QString::number(measuredDimension(), 'g', 12);
    }
    auto c = dimensionConstraint(expression);
    if (!c)
        return false;
    c->driven = driven;
    Sketch after = current;
    if (editingDimension >= 0)
        after.constraints.removeIf([this](const SketchConstraint &constraint) {
            return constraint.id == editingDimension;
        });
    after.constraints.append(*c);
    if (!solveAndCommit(after, driven ? "Driven dimension" : "Dimension", 0, added, !driven, &why)) {
        refusedDimension = c;
        refusedParameters = added;
        shown.message = why;
        return false;
    }
    endGesture();
    return true;
}

bool SketchController::makeDriven()
{
    if (!refusedDimension || rejectedInputs.contains(int(SketchInputKind::Value)))
        return false;
    SketchConstraint c = *refusedDimension;
    c.driven = true;
    Sketch after = current;
    if (editingDimension >= 0)
        after.constraints.removeIf([this](const SketchConstraint &constraint) {
            return constraint.id == editingDimension;
        });
    after.constraints.append(c);
    QString why;
    if (!solveAndCommit(after, "Driven dimension", 0, refusedParameters, false, &why)) {
        shown.message = why;
        return false;
    }
    endGesture();
    rebuildView();
    return true;
}

bool SketchController::makeDriven(const QString &text)
{
    if (!refusedDimension)
        return false;
    for (int i = 0; i < shown.inputs.size(); ++i) {
        if (shown.inputs[i].kind != SketchInputKind::Value)
            continue;
        if (!setInput(i, text))
            return false;
        const bool committed = commitDimension(true);
        rebuildView();
        return committed;
    }
    return false;
}
}
