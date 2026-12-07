#pragma once
// D-259 (CAD import, Task 15): polylines (sections, profiles) to sketch
// entities. Each polyline is walked from a corner; at every point the fit
// takes the longest run that a line or an arc (algebraic circle fit, then
// Gauss-Newton) follows within the tolerance; the line wins unless the arc
// reaches further and the line covers under half of the arc's length. A
// closed polyline on one circle becomes a Circle. Arcs need four points, at
// most 40 degrees per polyline edge and edge sagittas within twice the
// tolerance, so polygon corners and long lines stay lines.
// Consecutive pieces share their end point (coincident by identity).
// Lengths are the polylines' (design units for a sketch).
#include "../fluid/sketch.h"
#include <QPointF>
#include <QVector>
namespace Cad {
struct FitOptions {
    double tolerance = 0;                    // largest distance of a polyline point from its entity
    bool splines = false;                    // runs of short lines that turn smoothly become one spline
    double snap = 0;                         // round coordinates and radii to this step (0: off)
    bool constraints = true;                 // horizontal, vertical and tangent constraints
};
// A new sketch (id and name set, plane XY at offset 0: the caller places it)
// and a one-line report ("6 lines, 2 arcs, 1 circle; max error 0.012").
Fluid::Sketch fitSketch(const QVector<QVector<QPointF>> &polylines, const FitOptions &, QString *report);
}
