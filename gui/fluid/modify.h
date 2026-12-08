#pragma once
// D-259 Phase C7 (Tasks 24-27): Modify commands on design features.
//  Combine:     the selected feature becomes a Join, Cut or Intersect tool of
//               a target body (the operation of Tasks 17-18 on any feature).
//  Pattern:     linear, circular or mirror copies (featuremods.h).
//  Split:       the selected body cut by a plane (featuremods.h).
//  Offset face: a new Patch feature, the selected Patch face moved along its
//               outward normal by a distance (exact for every surface type).
// Each command is one design edit (one Undo step through applyCommand).
#include "designcommandinternal.h"
namespace Fluid {
std::optional<FluidDesign> applyCombine(const FluidDesign &, const cmd::Values &, const CommandContext &, QString *why);
std::optional<FluidDesign> applyPattern(const FluidDesign &, const cmd::Values &, const CommandContext &, QString *why);
std::optional<FluidDesign> applySplit(const FluidDesign &, const cmd::Values &, const CommandContext &, QString *why);
std::optional<FluidDesign> applyOffsetFace(const FluidDesign &, const cmd::Values &, const CommandContext &, QString *why);
QVector<CommandField> modifyFields(CommandKind, const FluidDesign &, const CommandContext &);
}
