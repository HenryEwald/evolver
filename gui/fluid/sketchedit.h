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
}
