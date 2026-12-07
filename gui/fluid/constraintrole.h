#pragma once
#include "geometry.h"
#include <optional>
namespace Fluid {
// RD-13 Constraint role: a surface feature that becomes a level-set
// CONSTRAINT (or, for liquid contacts, a parametric BOUNDARY) with optional
// user energy (dims e1..e3) and content (dims c1..c3) integrands. The text of
// the integrands is passed through to the datafile; the GUI never evaluates it.
bool insideFace(Vec3 point, const Face &face, double tolerance);      // inside the face's loops (D-259: every Patch surface type)
// D-259 (CAD import, plan 4.5): the (u, v) chart of a plane, cylinder, cone,
// sphere or torus. Plane: in-plane coordinates about point and axis;
// cylinder, cone and sphere: u the angle about the axis, v the axial
// distance from point; torus: u about the axis and v about the tube. The
// chart's du x dv is the surface's own normal: the plane's axis, else away
// from the axis or centre (cone: e_r - k a; torus: away from the tube centre).
struct ChartPoint { double u = 0, v = 0; };
bool hasChart(SurfaceType);
ChartPoint surfaceChart(const Surface &, Vec3 point);
Vec3 chartPoint(const Surface &, ChartPoint);
// +1 when the loops run counter-clockwise about the surface's own normal
// around the face they bound (the face's outward side is that normal), -1
// when about its opposite, 0 when the loops bound nothing. A loop around a
// sphere or torus bounds two faces: the smaller is the one meant.
int loopOrientation(const Surface &, const QVector<Loop> &);
// Display triangles of a curved trimmed face: chart grid cells whose centre is inside.
QVector<std::array<Vec3, 3>> chartTriangles(const Face &, int columns, int rows);
bool onFaceSurface(Vec3 point, const Face &face, double tolerance);   // on the face's infinite surface
bool onConstraintFace(Vec3 point, const Face &face, double tolerance);   // a plane also needs insideFace
bool constraintApplies(const Feature &constraint, const Id &target);   // dims["applies_to"]; empty = every target
// Task 62a (I3): applies_to holds feature ids of Liquid, Gas or Film features.
bool appliesToTarget(const Feature &feature);   // a Liquid, Gas or Film feature
QStringList appliesToErrors(const FluidDesign &d);   // one error per unresolved applies_to token
// Names (comma separated, as typed in Properties) to the stored id list; empty
// text is "" (every target). Refuses a name that matches no target feature.
std::optional<QString> resolveAppliesTo(const FluidDesign &d, const QString &names, QString *why);
// Deleting `deleted` removes its id from every applies_to. A Constraint whose
// list becomes empty is suppressed: an empty list would mean every target.
void stripAppliesTo(FluidDesign &d, const Id &deleted);
QVector<QString> constraintIntegrand(const Feature &constraint, const QString &prefix, QStringList *errors);   // prefix "e" or "c"; empty or three components
// Level-set equality text in model units for one face of a Constraint feature.
// representation: auto | exact | levelset (boundary is handled by the caller).
std::optional<QString> constraintFormula(const Face &face, const QString &representation, double lengthUnit, QStringList *errors);
}
