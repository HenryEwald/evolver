#pragma once
#include "evaluator.h"
#include "sketch.h"
namespace Fluid {
enum class SketchStatus { UnderConstrained, FullyConstrained, Conflicting, Redundant };
struct SolveResult {
    SketchStatus status=SketchStatus::UnderConstrained; int freedoms=0;
    QVector<int> conflicting,freePoints; double residual=0; int iterations=0;
};
// Tangency expression: signed line side "+"/"-"; circles "external"/"internal".
// Angle dimensions are in degrees, as in the rest of the Design document.
struct SolveOptions {
    // Zero keeps the historical scale-dependent residual stopping threshold.
    double absoluteResidualTolerance = 0;
};
SolveResult solve(Sketch &, const Evaluator &, const SolveOptions & = {});
// Drag `pointId` towards `target` while keeping every constraint; see RD-8.
SolveResult solveDrag(Sketch &, const Evaluator &, int pointId, QPointF target);
QString sketchStatusName(SketchStatus);
}
