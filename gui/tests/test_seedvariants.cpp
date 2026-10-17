#include "unit.h"
#include "fluid/seedvariants.h"
#include "fluid/zerovanegen.h"
#include "zerovanefixture.h"
using namespace Fluid;
namespace {
const Feature *gasOf(const FluidDesign &d)
{
    for (const auto &f : d.features)
        if (f.role == Role::Gas)
            return &f;
    return nullptr;
}
SeedState named(const QString &prefix)
{
    for (const auto &v : standardSeeds(4))
        if (v.name.startsWith(prefix))
            return v.state;
    return {};
}
}
UNIT_SUITE(fluidSeedVariants)
{
    FluidDesign d;
    u.check(ZeroVaneFixture::build(&d).isEmpty(), "fixture builds");
    const auto bytes = d.serialize();
    const Id gas = gasOf(d)->id;

    // Starting shape: the ring is the default and is never written.
    u.check(savedSeed(*gasOf(d), 4).state && savedSeed(*gasOf(d), 4).state->keep == ringState(4).keep, "missing seed_state reads as the ring");
    u.check(withSeedState(d, gas, ringState(4), 4).serialize() == bytes, "choosing the ring keeps old default bytes");
    auto w2 = withSeedState(d, gas, named("W2"), 4);
    u.check(gasOf(w2)->dims.value("seed_state") == seedStateText(named("W2")) && seedPresetName(named("W2"), 4) == "W2",
            "a preset saves its normalized text");
    u.check(withSeedState(w2, gas, ringState(4), 4).serialize() == bytes, "back to the ring clears the key");
    u.check(seedPresetName({{true, true, false, false}, {true, false, false, false}}, 4) == "Custom", "a non-standard state is Custom");
    auto bad = d;
    for (auto &f : bad.features) if (f.id == gas) f.dims["seed_state"] = "keep=11x1;open=0000";
    u.check(!savedSeed(*gasOf(bad), 4).state && savedSeed(*gasOf(bad), 4).error.contains("malformed"), "malformed saved state is an error");
    u.check(!zeroVaneLayout(bad).errors.isEmpty(), "malformed saved state blocks generation");
    for (auto &f : bad.features) if (f.id == gas) f.dims["seed_state"] = "keep=111;open=110";
    u.check(savedSeed(*gasOf(bad), 4).error.contains("describes 3 copies, not 4") && savedSeed(*gasOf(bad), 4).error.contains("Reset presets"),
            "a state for another copy count explains the mismatch: " + savedSeed(*gasOf(bad), 4).error);

    // Variants: standard list by default, strict reading, default omitted on save.
    const auto standard = savedVariants(*gasOf(d), 4);
    u.check(standard.error.isEmpty() && standard.variants.size() == standardSeeds(4).size(), "missing seed_variants reads as the presets");
    u.check(withSeedVariants(d, gas, standard.variants, 4).serialize() == bytes, "saving exactly the presets keeps old default bytes");
    auto list = standard.variants;
    const SeedState custom{{true, true, false, true}, {true, false, false, true}};
    list.append({nextVariantName(list), custom, true});
    auto saved = withSeedVariants(d, gas, list, 4);
    auto read = savedVariants(*gasOf(saved), 4);
    u.check(read.error.isEmpty() && read.variants.size() == list.size() && read.variants.last().name == "Variant 1"
            && read.variants.last().state.keep == custom.keep, "Save current round-trips in stable order");
    list.last().name = "Two lobes";
    list.last().sweep = false;
    saved = withSeedVariants(saved, gas, list, 4);
    read = savedVariants(*gasOf(saved), 4);
    u.check(read.variants.last().name == "Two lobes" && !read.variants.last().sweep, "rename and Use round-trip");
    list.removeLast();
    u.check(withSeedVariants(saved, gas, list, 4).serialize() == bytes, "removing the saved variant returns to default bytes");
    for (const QString &text : {QString("W4 ring|keep=1111;open=1111|1\nW4 ring|keep=1101;open=1100|1"),
                                QString("A|keep=1111;open=1111|2"), QString("A|keep=11;open=11"), QString("|keep=1111;open=1111|1")}) {
        auto broken = d;
        for (auto &f : broken.features) if (f.id == gas) f.dims["seed_variants"] = text;
        const auto r = savedVariants(*gasOf(broken), 4);
        u.check(r.variants.isEmpty() && r.error.contains("malformed") && !zeroVaneLayout(broken).errors.isEmpty(),
                "malformed variants are an error and block generation: " + text.left(30));
    }
    auto three = d;
    for (auto &f : three.features) if (f.id == gas) f.dims["seed_variants"] = seedVariantsText(standardSeeds(3));
    u.check(savedVariants(*gasOf(three), 4).error.contains("describe 3 copies, not 4"), "variants for another copy count explain the mismatch");
    auto reset = withResetPresets(three, gas);
    u.check(!gasOf(reset)->dims.contains("seed_variants") && !gasOf(reset)->dims.contains("seed_state") && reset.serialize() == bytes,
            "Reset presets removes both keys as one edit");

    // Names.
    for (const QString &name : {QString(""), QString(" lead"), QString("a|b"), QString("a,b"), QString("a\"b"), QString("a'b"),
                                QString("a\nb"), QString("a") + QChar(7), QString(49, 'n'), QString(33, QChar(0x00e9)), QString("W3")}) {
        u.check(!variantNameProblem(name, standard.variants).isEmpty(), "name refused: [" + name.left(12) + "] " + variantNameProblem(name, standard.variants));
    }
    u.check(variantNameProblem("W3", standard.variants, 1).isEmpty(), "renaming a row to its own name is accepted");
    u.check(variantNameProblem(QString(32, QChar(0x00e9)), standard.variants).isEmpty(), "64 bytes of UTF-8 accepted");
    QVector<SeedVariant> taken{{"Variant 1", ringState(4), true}};
    u.check(nextVariantName(taken) == "Variant 2", "next name is unique");
}
