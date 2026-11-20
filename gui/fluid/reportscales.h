#pragma once
#include "fluiddesign.h"

namespace Fluid {
// CC-13: total area (subtract holes) and outer perimeter of closed profiles,
// in design length units. Names are lower-case identifiers of sketch names.
QMap<QString,double> sketchMeasures(const FluidDesign &, QStringList *errors);
// Report expressions only; the original design and its dimensions stay unchanged.
FluidDesign withMeasureParameters(const FluidDesign &, const QMap<QString,double> &);
// SI metres; empty with a reason when unset or invalid. Measures are in scope.
std::optional<double> reportScaleLength(const FluidDesign &, QString *why);
}
