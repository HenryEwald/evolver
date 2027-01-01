#pragma once
#include "prismwall.h"
#include "mesher.h"
#include "evaluator.h"
namespace Fluid {
struct ShapeMesh {
    SurfaceMesh mesh;
    QVector<QVector<int>> loops;
    double seedVolume = 0;
    QStringList errors, warnings;
};
bool isTube(const Feature &); // an extruded wall with the Tube option: liquid inside
std::optional<PrismProfile> fluidShapeHost(const FluidDesign &, const Feature &, QString *why);
std::optional<Solid> fluidShapeSolid(const FluidDesign &, const Feature &, const Evaluator &, QStringList *errors);
ShapeMesh fluidShapeMesh(const FluidDesign &, const Feature &, const Evaluator &, double h);
double shapeVolume(const ShapeMesh &, const PrismProfile &);
// First moment along unit d: the free-triangle flux of ((d.x)^2/2)d plus the Pin prism field on the loops.
double shapeMoment(const ShapeMesh &, const PrismProfile &, const Vec3 &d);
// Active seed-mesh overlaps, ordered by feature age for the suppress fix.
QVector<QPair<Id,Id>> fluidShapeOverlaps(const FluidDesign &, QStringList *errors = nullptr);
}
