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
//   checks.errors, .warnings  how many rows of that kind Design > Checks lists
//   checks.CODE               how many rows have that code (guard_missing); 0
//                             for a code that no check uses, too
#include "fluid/fluiddesign.h"
#include <QString>
#include <optional>

class Shell;

namespace Tutorial {

std::optional<QString> designValue(const Fluid::FluidDesign &, const QString &path);

// Results the Design panels hold (D-297 Task 26); they are not in the document.
//   limitSearch.result        "none", "crossing" or "unresolved"
//   limitSearch.parameter     "signed_bond", "gas_volume" or "runtime_parameter"
//   limitSearch.lower, .upper, .width   the bracket of a crossing
//   limitFamily.result        "none", "running", "done" or how the job ended
//   limitFamily.cases, .bracketed, .unresolved   counts of a finished family
//   sequence.folder, .file, .state      names, "none" without a folder
//   sequence.frames, .missing           counts
//   sequence.curvature        mean curvature of the shown frame
// A search on another design than the open one reads as "none".
std::optional<QString> studyValue(Shell &, const QString &path);

} // namespace Tutorial
