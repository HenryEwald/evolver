#pragma once
#include <QPointF>
#include <QString>
#include <QVector>
namespace Fluid {
// PT-5: a simple polygon (no holes, either orientation, at least three
// corners) as convex pieces with counter-clockwise corners. Earcut
// triangles are merged across shared diagonals while the union stays
// convex (Hertel-Mehlhorn). Empty result and *error on refusal.
QVector<QVector<QPointF>> convexPieces(const QVector<QPointF> &polygon, QString *error);
// The same for an outline with holes, each hole a simple polygon strictly
// inside the outline and disjoint from the other holes.
QVector<QVector<QPointF>> convexPieces(const QVector<QPointF> &outline, const QVector<QVector<QPointF>> &holes,
    QString *error);
}
