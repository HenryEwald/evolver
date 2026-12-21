#pragma once
// SE-FIT A2 signed-load adapter (planning/gui/SE-FIT-PLAN.md "Search rules").
// The search varies the dimensionless design Bond number Bo (D-186, D-270).
// Bo may cross zero: Bo > 0 loads along the authored gravity direction (the
// direction liquid settles), Bo < 0 reverses it, Bo = 0 removes the load.
// Each probe is a structural regeneration of a design copy, never a GUI-side
// recomputation of the generator's mapping; the applied engine value is then
// verified against the generated parameter before a sample is accepted.
#include "fluiddesign.h"
#include <QJsonObject>
#include <QMap>
#include <optional>

namespace Fluid {
struct GeneratedStudy;
// A 17-significant-digit decimal ("%.17g") that parses back to exactly x.
QString exactDecimal(double x);
// A copy with gravity.bond = exactDecimal(bo). Requires a dimensionless design
// with gravity enabled, a uniform load (acceleration model unset, uniform or
// both) and a direct Bond expression; refuses non-finite Bo.
std::optional<FluidDesign> withSignedBond(const FluidDesign &, double bo, QString *why);
// SE-FIT A5 family orientation: a copy whose authored gravity direction is
// rotated right-handed by degrees about model axis 0 (x), 1 (y) or 2 (z).
// Requires gravity enabled and numeric, nonzero direction components; whole
// multiples of 90 degrees are exact. Bo and everything else are unchanged.
std::optional<FluidDesign> withOrientation(const FluidDesign &, int axis, double degrees, QString *why);
// The generated bond_* parameters (name -> exact emitted decimal). Every body
// load the generator emits is one of these; none is recomputed here.
QMap<QString, QString> generatedBondParameters(const GeneratedStudy &);
// Mapping evidence recorded with every probe: Bo, L0, direction, every
// emitted bond parameter and the sign convention.
QJsonObject signedBondRecord(const FluidDesign &, const GeneratedStudy &, double bo);
// Empty when the engine's numerical state reports exactly the generated value
// of every bond parameter; otherwise the reason the sample is refused.
QString verifyAppliedBond(const GeneratedStudy &, const QJsonObject &numericalState);
}
