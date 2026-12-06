#pragma once
// Guided tutorials, try it yourself (overlay-coach-plan.md section 2,
// "Sources"; D-251): a value of the open Design document, for a criterion's
// design: path. A lesson can read the learner's parameter expression or
// ask the existing Design evaluator for its numeric value.
//
//   parameters.NAME           the expression of design parameter NAME
//   parameterValues.NAME      its numeric value in the Design document
//   activeShape               the name of the only fluid shape that is not
//                             suppressed (empty when there is none or several)
//   features.NAME.suppressed  "true" or "false"
#include "fluid/fluiddesign.h"
#include <QString>
#include <optional>

namespace Tutorial {

std::optional<QString> designValue(const Fluid::FluidDesign &, const QString &path);

} // namespace Tutorial
