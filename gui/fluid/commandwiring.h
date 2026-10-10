// gui/fluid/commandwiring.h
// Pure rules that connect the ribbon and the viewport to the Design command
// dialogs (R5): which action opens which command, what the dialog starts
// with, where a viewport pick or a Browser selection lands, which faces to
// highlight and what Measure reports. No widget, no engine.
#pragma once
#include "designcommandmodel.h"
#include <QString>
#include <optional>
namespace Fluid {
// The command a ribbon ActionSpec id opens, or nothing for an immediate action.
std::optional<CommandKind> commandForAction(const QString &actionId);
// The command that edits a feature of this kind in place, and the context that opens it on the feature.
CommandKind commandForFeature(FeatureKind);
CommandContext editContext(const FluidDesign &, const Id &feature);
// The dialog's starting context from the selected Design item.
// `profileIndex` is the sketch profile the user last chose (Shell::sketchProfileIndex).
CommandContext initialContext(CommandKind, const FluidDesign &, const Id &selection, int profileIndex = 0);
// A viewport face pick for the selection box `key`; nothing, with the reason in `why`, when it does not fit.
std::optional<CommandContext> routePick(CommandKind, const QString &key, const FluidDesign &, const CommandContext &,
                                        const PickedFace &, QString *why);
// A Browser selection (sketch or feature) for whichever box it fits; nothing when none does.
std::optional<CommandContext> routeBrowserSelection(CommandKind, const FluidDesign &, const CommandContext &, const Id &selected,
                                                    int profileIndex = 0);
// The faces (feature, index) or whole features (index -1) the viewport highlights for this context.
QVector<PickedFace> highlightedFaces(CommandKind, const CommandContext &);
// Measure over the two picked faces, in the design's length unit; nothing with the reason in `why`.
std::optional<Measurement> measureSelected(const FluidDesign &, const CommandContext &, QString *why);
QString describeMeasurement(const Measurement &, const FluidDesign &);
QString sketchLineDescription(const Sketch &, int entity);
}
