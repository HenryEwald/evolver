// gui/fluid/seedvariants.h
// Document edits behind the Gas "Starting shape" Properties (D-207): the saved
// seed_state and seed_variants keys of the Gas Extrude, read strictly and
// written only when they differ from the defaults. Pure; no widget, no engine.
#pragma once
#include "fluiddesign.h"
#include "seamseed.h"
#include <optional>
namespace Fluid {
// The saved starting shape: ringState(count) when seed_state is absent.
struct SavedSeed {
    std::optional<SeedState> state;   // nothing when the saved text is malformed or the wrong length
    QString error;                    // why, with the remedy
};
SavedSeed savedSeed(const Feature &gas, int count);
// The saved sweep variants: standardSeeds(count) when seed_variants is absent.
struct SavedVariants {
    QVector<SeedVariant> variants;
    QString error;                    // a malformed or mismatched record blocks generation; variants is then empty
};
SavedVariants savedVariants(const Feature &gas, int count);
// The preset name of a state ("W4 ring", "W3", ...), or "Custom".
QString seedPresetName(const SeedState &, int count);
// The design with the Gas starting shape set: the ring clears the key.
FluidDesign withSeedState(const FluidDesign &, const Id &gas, const SeedState &, int count);
// The design with the variants saved: exactly the standard list clears the key.
FluidDesign withSeedVariants(const FluidDesign &, const Id &gas, const QVector<SeedVariant> &, int count);
// Both keys removed: the presets for the current copy count (an explicit Reset).
FluidDesign withResetPresets(const FluidDesign &, const Id &gas);
// Empty when acceptable; otherwise why a variant name is refused. `except` skips one row when renaming.
QString variantNameProblem(const QString &name, const QVector<SeedVariant> &, int except = -1);
QString nextVariantName(const QVector<SeedVariant> &);
// Configure Sweep refuses empty selection and selected invalid states; no drop.
QString seedSweepProblem(const QVector<SeedVariant> &, int count);
}
