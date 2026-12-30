#pragma once
// Guided tutorials, try it yourself (overlay-coach-plan.md section 2,
// "Sources"; D-251): a value of the open Design document, for a criterion's
// design: path. A lesson can read the learner's parameter expression or
// ask the existing Design evaluator for its numeric value.
//
//   parameters.NAME           the expression of design parameter NAME
//   parameterValues.NAME      its numeric value in the Design document
//   runtime.NAME              "true" when NAME is a runtime parameter
//   sweepSetup.body, .variable, .from, .to, .step   the sweep the design holds;
//                             body is "none" before one is configured
//   regimeSetup.shapes, .angles, .stage   the regime map's shapes ("none", or
//                             names with commas), angles and stage
//   activeShape               the name of the only fluid shape that is not
//                             suppressed (empty when there is none or several)
//   features.NAME.suppressed  "true" or "false"
//   checks.errors, .warnings  how many rows of that kind Design > Checks lists
//   checks.CODE               how many rows have that code (guard_missing); 0
//                             for a code that no check uses, too
#include "fluid/fluiddesign.h"
#include <QString>
#include <QStringList>
#include <optional>

class Shell;

namespace Tutorial {

std::optional<QString> designValue(const Fluid::FluidDesign &, const QString &path);
// The paths above that have a value in the design now; none for an empty design.
QStringList designPaths(const Fluid::FluidDesign &);

// Results the Design panels hold (D-297 Task 26); they are not in the document.
//   limitSearch.result        "none", "crossing" or "unresolved"
//   limitSearch.parameter     "signed_bond", "gas_volume" or "runtime_parameter"
//   limitSearch.lower, .upper, .width   the bracket of a crossing
//   limitFamily.result        "none", "running", "done" or how the job ended
//   limitFamily.cases, .bracketed, .unresolved   counts of a finished family
//   sequence.folder, .file, .state      names, "none" without a folder
//   sequence.frames, .missing           counts
//   sequence.curvature        mean curvature of the shown frame
//   stability.verdict         "none", "outdated", "minimum", "saddle", "marginal",
//                             "not critical" or "unknown"
//   stability.negative, .lowest, .newton   of a verdict that is not outdated: the
//                             count of negative eigenvalues, the lowest eigenvalue,
//                             the last Newton step in mean edge lengths
//   stability.mode            the mode Show mode shows, 0 for none
//   stability.surface         "own", or "moved" while a mode or a pushed side shows
//   stability.perturb         "none" or "done"
//   stability.plusEnergy, .minusEnergy     energy of each relaxed side
//   report.state              "none" or "current": Results holds a report of this
//                             design and of the engine's surface as it is now
//   report.force.WALL         normal force on the flat wall WALL (_ for each space), out of the liquid,
//                             in units of tension times length (negative: a pull)
//   report.workForce.OFFSET   force of Virtual work for the offset parameter OFFSET
//   report.row.QUANTITY       a number of the table in Results, in the unit shown there; QUANTITY
//                             is its first column with _ for everything between words
//   sweep.result              "none", "running", "done" or "stopped", of a sweep of
//                             this design and the model the engine holds
//   sweep.rows                its number of rows
//   sweep.first.COLUMN, .last.COLUMN   value, energy, liquidZ or gasZ of that row
//   regimeMap.result          "none", "running", "partial", "existence" or "energy"
//                             (both stages), of a map of this design
//   regimeMap.points, .cells  engine states, and cells with a winner
//   regimeMap.low.SHAPE.ANGLE, .high., .lowCause., .highCause.   a row of the
//                             existence table (_ for each space)
//   regimeMap.winners         the shapes that win a cell, with commas
//   agent.state               "none" or "attached"
//   agent.client, .project    the attached client and its project folder's name, or "none"
//   agent.level               "explain", "ask" or "edit"
//   agent.messages, .replies  your messages and the agent's finished ones in the Chat tab
//   research.project          the open research project's folder name, or "none"
//   research.selected         the target selected in the scoreboard
//   research.status.ID, .review.ID   a target's saved status; "open" or "approved"
//   research.report           "none", "outdated" (older than research.json) or "current"
// A search on another design than the open one reads as "none".
std::optional<QString> studyValue(Shell &, const QString &path);
QStringList studyPaths(Shell &);   // those of the panels that hold a result

} // namespace Tutorial
