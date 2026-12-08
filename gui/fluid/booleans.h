#pragma once
// D-259 Task 18 (plan 4.6): Cut and Intersect of an Extrude or Revolve tool
// against target bodies, applied at the end of evaluate(). The tool must be a
// convex extrusion (caps and lateral faces). For each target face, every
// sample of the tool's profile is followed along the extrusion line; the
// roots of the face surface's level function on that line (bisection to
// round-off) lie on both surfaces, so the hole curve is exact at its samples.
// A curve wholly inside the face becomes an inner loop with its rim record;
// a face wholly inside the tool is removed. A curve that crosses the face's
// edge, a grazing or tangent line, or a tool that is not a convex extrusion
// is refused with the feature name and reason, and that operation changes
// nothing. Intersect keeps the target only when it lies inside the tool.
#include "geometry.h"
namespace Fluid {
struct CutResult {
    QVector<Solid> solids;
    QStringList refused;
};
// solids still hold the Cut and Intersect tools; the result does not.
CutResult applyBooleans(const FluidDesign &, QVector<Solid> solids);
// The level function of a primitive surface: zero on it, positive on the
// side its own normal points to (plane axis; away from the axis or centre;
// away from the tube centre). NaN for surfaces without one.
double surfaceLevel(const Surface &, const Vec3 &p);
}
