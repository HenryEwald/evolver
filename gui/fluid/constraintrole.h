#pragma once
#include "geometry.h"
#include <optional>
namespace Fluid {
// RD-13 Constraint role: a surface feature that becomes a level-set
// CONSTRAINT (or, for liquid contacts, a parametric BOUNDARY) with optional
// user energy (dims e1..e3) and content (dims c1..c3) integrands. The text of
// the integrands is passed through to the datafile; the GUI never evaluates it.
bool insideFace(Vec3 point, const Face &face, double tolerance);      // inside a planar face's loops
bool onFaceSurface(Vec3 point, const Face &face, double tolerance);   // on the face's infinite surface
bool onConstraintFace(Vec3 point, const Face &face, double tolerance);   // a plane also needs insideFace
bool constraintApplies(const Feature &constraint, const Id &target);   // dims["applies_to"]; empty = every target
QVector<QString> constraintIntegrand(const Feature &constraint, const QString &prefix, QStringList *errors);   // prefix "e" or "c"; empty or three components
// Level-set equality text in model units for one face of a Constraint feature.
// representation: auto | exact | levelset (boundary is handled by the caller).
std::optional<QString> constraintFormula(const Face &face, const QString &representation, double lengthUnit, QStringList *errors);
}
