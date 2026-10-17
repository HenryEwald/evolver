#include "unit.h"
#include "fluid/seedvariants.h"
#include "fluid/zerovanegen.h"
#include "zerovanefixture.h"
#include <QJsonArray>
#include <QRegularExpression>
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

    u.check(seedSweepProblem(standard.variants,4).isEmpty(),"standard Sweep selection valid");
    auto none=standard.variants;for(auto &v:none)v.sweep=false;
    u.check(seedSweepProblem(none,4).contains("at least one"),"no selected shape refused");
    auto invalidSelection=none;invalidSelection[0].sweep=true;invalidSelection[0].state={{false,false,false,false},{false,false,false,false}};
    u.check(!seedSweepProblem(invalidSelection,4).isEmpty(),"all-invalid selection refused without dropping");
    none[2].sweep=true;
    auto selected=withSeedVariants(d,gas,none,4);selected.sweep.pushSteps=47;
    selected.sweep.pushes={{"1","0","0"}};
    const auto generated=generate(selected);
    u.check(generated.errors.isEmpty(),"selected variant design generates: "+generated.errors.join("; "));
    u.check(generated.seam.variants.size()==none.size()&&generated.seam.variants[2].sweep&&!generated.seam.variants[0].sweep,
            "selection flags reach generated seam metadata");
    const auto text=generated.program.emitReadSection(1).source;
    u.check(QString::fromUtf8(text).contains(QRegularExpression("fluid_pushrelax\\([^\\n]*,\\s*47\\s*,\\s*1500\\s*\\)")),"custom Push steps reaches typed procedure");
    const auto defaultSteps=d.serialize();d.sweep.pushSteps=30;
    u.check(d.serialize()==defaultSteps&&!d.toJson()["sweep"].toObject().contains("push_steps"),"default Push steps preserves JSON bytes");
    auto old=FluidDesign::fromJson(d.toJson(),nullptr);
    u.check(old&&old->sweep.pushSteps==30,"missing Push steps defaults to30");
    auto json=selected.toJson();const auto roundtrip=FluidDesign::fromJson(json,nullptr);
    u.check(roundtrip&&roundtrip->sweep.pushSteps==47&&roundtrip->serialize()==selected.serialize(),"nondefault Push steps roundtrip");
    for(const QJsonValue &value:QVector<QJsonValue>{0,-1,1000001,1.5,"30",true,QJsonValue(),QJsonArray{},QJsonObject{}}) {
        auto candidate=json;auto settings=candidate["sweep"].toObject();settings["push_steps"]=value;candidate["sweep"]=settings;
        QString why;u.check(!FluidDesign::fromJson(candidate,&why)&&why.contains("push_steps"),"invalid Push steps JSON refused");
    }
    for(int value:{1,1000000}) {
        auto settings=json["sweep"].toObject();settings["push_steps"]=value;json["sweep"]=settings;
        const auto readSteps=FluidDesign::fromJson(json,nullptr);
        u.check(readSteps&&readSteps->sweep.pushSteps==value,"Push steps boundary "+QString::number(value));
    }
    auto badSteps=selected;badSteps.sweep.pushSteps=0;
    u.check(!generate(badSteps).errors.isEmpty(),"programmatic invalid Push steps refused before emission");
    auto parameterSweep=selected;parameterSweep.sweep.variable="runtime_parameter";
    parameterSweep.parameters.append({ZeroVaneFixture::stableId("runtime_parameter"),"runtime_parameter","0.8",true});
    u.check(generate(parameterSweep).errors.join("; ").contains("Fill fraction only"),
            "unsupported parameter sweep cannot silently run a fill sweep");
    for(const auto &name:QStringList{" lead","bad,name","bad\"name",QString(49,'x')}) {
        auto namedBad=standard.variants;namedBad[0].name=name;
        auto badNames=withSeedVariants(d,gas,namedBad,4);
        u.check(!savedVariants(*gasOf(badNames),4).error.isEmpty(),"saved variant name validated for Sweep");
    }
}
