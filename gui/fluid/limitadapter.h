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

// SE-FIT A2 positive bubble volume (unit L0^3, model units). The search varies
// the fixed volume of one free spherical gas body. Each probe is a copy whose
// sphere radius is exactDecimal(L0*cbrt(3V/(4 pi))), regenerated from scratch;
// the volume target of a solved surface is never edited.
// The copy requires a dimensionless design, a finite V > 0 and an active,
// fixed-volume Gas sphere without a separate seed shape.
std::optional<FluidDesign> withGasVolume(const FluidDesign &, const Id &gas, double volume, QString *why);
// Relative rounding allowed between V and the volume of the regenerated
// sphere (cube root, decimal radius and 4 pi r^3/3): a few units in the last place.
constexpr double kGasVolumeRounding = 1e-14;
// Relative difference allowed between the solved and the target body volume,
// the fixed limit the critical-fill search already uses.
constexpr double kGasVolumeSolved = 1e-8;
// Empty when the generated body (source label) has a volume target equal to V
// within kGasVolumeRounding; enclosed bodies or feature modifiers fail here.
QString verifyGeneratedVolume(const GeneratedStudy &, const QString &body, double volume);
QJsonObject gasVolumeRecord(const FluidDesign &, const GeneratedStudy &, const Id &gas, const QString &body, double volume);
// Empty when the engine reports the body as fixed-volume, with exactly the
// generated target, and its solved volume meets the target.
QString verifyAppliedVolume(const GeneratedStudy &, const QString &body, double volume, const QJsonObject &numericalState);

// SE-FIT A2 explicitly writable runtime parameter. The search varies one design
// parameter that its author marked runtime; other design parameters, generated
// controls (bond_*, gx, ...) and measurements are never searchable. The engine
// has no units or domains, so the caller declares both and they are frozen with
// the spec. Each probe replaces the parameter's expression by exactDecimal(value)
// and regenerates, so geometry and dependent parameters that use it follow.
struct RuntimeParameter {
    QString name;            // as spelled in the design
    QString unit;            // one of runtimeUnits(), model units
    double lo = 0, hi = 0;   // declared legal domain, finite, lo < hi
};
const QStringList &runtimeUnits();
// Resolves {name, unit, domain: [lo, hi]} against the design. Requires a
// dimensionless design and, for a parameter used as a contact angle, "deg".
std::optional<RuntimeParameter> runtimeParameter(const FluidDesign &, const QJsonObject &declared, QString *why);
std::optional<FluidDesign> withRuntimeParameter(const FluidDesign &, const RuntimeParameter &, double value, QString *why);
// Empty when the generated study declares the parameter once, as a runtime
// parameter, with exactly this value and not as an optimizing parameter.
QString verifyGeneratedRuntime(const GeneratedStudy &, const RuntimeParameter &, double value);
QJsonObject runtimeRecord(const FluidDesign &, const GeneratedStudy &, const RuntimeParameter &, double value);
// Empty when, after the solve, the engine reports a writable, non-optimizing
// real parameter that still holds exactly this value.
QString verifyAppliedRuntime(const GeneratedStudy &, const RuntimeParameter &, double value, const QJsonObject &numericalState);
}
