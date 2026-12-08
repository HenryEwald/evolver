#pragma once
#include "sketch.h"

namespace Fluid {
// Sorted unique interior parameters: line t, CCW angle, sampled spline u.
QVector<double> curveIntersections(const Sketch &, int entity);
std::optional<Sketch> trimEntity(const Sketch &, int entity, QPointF pick, QString *why);
std::optional<Sketch> extendEntity(const Sketch &, int entity, QPointF pick, QString *why);
std::optional<Sketch> breakEntity(const Sketch &, int entity, QPointF pick, QString *why);
std::optional<Sketch> filletCorner(const Sketch &, int point, double radius, const QString &expression, QString *why);
std::optional<Sketch> offsetChain(const Sketch &, const QVector<int> &entities, double distance, QString *why);
std::optional<Sketch> mirrorEntities(const Sketch &, const QVector<int> &entities, int axis, QString *why);
std::optional<Sketch> rectangularPattern(const Sketch &, const QVector<int> &entities, int n1, int n2, QPointF steps, const QString &dxExpression, const QString &dyExpression, QString *why);
// Counts include the source. Circular Equal constraints preserve size;
// angular placement remains free. Splines are refused (unsupported Equal).
std::optional<Sketch> circularPattern(const Sketch &, const QVector<int> &entities, int centre, int count, double totalAngleDegrees, QString *why);
std::optional<Sketch> projectLoops(const Sketch &, const QVector<QVector<QPointF>> &loops, QString *why);
// D-259 Task 16: closed polylines (first == last) as projectLoops; open ones
// become chains of fixed projected lines.
std::optional<Sketch> projectPolylines(const Sketch &, const QVector<QVector<QPointF>> &polylines, QString *why);
}
