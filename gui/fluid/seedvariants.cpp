#include "seedvariants.h"
#include <QSet>
namespace Fluid {
namespace {
bool same(const SeedState &a, const SeedState &b)
{
    return a.keep == b.keep && a.open == b.open;
}
FluidDesign withDim(const FluidDesign &d, const Id &gas, const QString &key, const QString &value)
{
    auto after = d;
    for (auto &f : after.features) {
        if (f.id != gas)
            continue;
        if (value.isEmpty())
            f.dims.remove(key);
        else
            f.dims[key] = value;
    }
    return after;
}
}

SavedSeed savedSeed(const Feature &gas, int count)
{
    SavedSeed out;
    const QString text = gas.dims.value("seed_state");
    if (text.isEmpty()) {
        out.state = ringState(count);
        return out;
    }
    out.state = parseSeedState(text, count);
    if (!out.state) {
        const int length = int(text.trimmed().section(';', 0, 0).size()) - 5;
        out.error = length > 0 && length != count && parseSeedState(text, length)
            ? QString("The saved starting shape describes %1 copies, not %2. Choose a preset, or Reset presets.").arg(length).arg(count)
            : QString("The saved starting shape \"%1\" is malformed. Choose a preset, or Reset presets.").arg(text);
    }
    return out;
}

SavedVariants savedVariants(const Feature &gas, int count)
{
    SavedVariants out;
    const QString text = gas.dims.value("seed_variants");
    if (text.isEmpty()) {
        out.variants = standardSeeds(count);
        return out;
    }
    // Strict, unlike parseSeedVariants: a record that does not read is an error, never dropped.
    QSet<QString> names;
    for (const auto &line : text.split('\n')) {
        const auto parts = line.split('|');
        const auto state = parts.size() == 3 ? parseSeedState(parts[1], count) : std::nullopt;
        const QString name = parts.value(0).trimmed();
        if (parts.size() != 3 || parts.value(0) != name || !variantNameProblem(name, out.variants).isEmpty() ||
            names.contains(name) || (parts[2] != "0" && parts[2] != "1") || !state) {
            // A well-formed state for another copy count is a length mismatch, not a typo.
            const int length = parts.size() == 3 ? int(parts[1].trimmed().section(';', 0, 0).size()) - 5 : -1;
            const bool mismatch = !state && length > 0 && length != count && parseSeedState(parts[1], length);
            out.variants.clear();
            out.error = mismatch ? QString("The saved sweep variants describe %1 copies, not %2. Reset presets to rebuild them for %2 copies.").arg(length).arg(count)
                                 : QString("A saved sweep variant is malformed: \"%1\". Reset presets to start again.").arg(line);
            return out;
        }
        names.insert(name);
        out.variants.append({name, *state, parts[2] == "1"});
    }
    return out;
}

QString seedPresetName(const SeedState &state, int count)
{
    for (const auto &v : standardSeeds(count))
        if (same(v.state, state))
            return v.name;
    return "Custom";
}
QString seedSweepProblem(const QVector<SeedVariant> &variants, int count)
{
    bool selected=false;
    for(int i=0;i<variants.size();++i) {
        const auto &v=variants[i];
        const auto nameProblem=variantNameProblem(v.name,variants,i);
        if(!nameProblem.isEmpty())return v.name+": "+nameProblem;
        if(!v.sweep)continue;
        selected=true;
        const auto summary=summarizeSeed(v.state,count);
        if(!summary.valid)return v.name+": "+summary.why;
    }
    return selected?QString():QString("Select at least one valid starting shape.");
}

FluidDesign withSeedState(const FluidDesign &d, const Id &gas, const SeedState &state, int count)
{
    return withDim(d, gas, "seed_state", same(state, ringState(count)) ? QString() : seedStateText(state));
}

FluidDesign withSeedVariants(const FluidDesign &d, const Id &gas, const QVector<SeedVariant> &variants, int count)
{
    const auto standard = standardSeeds(count);
    bool isStandard = standard.size() == variants.size();
    for (int i = 0; isStandard && i < variants.size(); ++i)
        isStandard = standard[i].name == variants[i].name && same(standard[i].state, variants[i].state) && standard[i].sweep == variants[i].sweep;
    return withDim(d, gas, "seed_variants", isStandard ? QString() : seedVariantsText(variants));
}

FluidDesign withResetPresets(const FluidDesign &d, const Id &gas)
{
    return withDim(withDim(d, gas, "seed_state", {}), gas, "seed_variants", {});
}

QString variantNameProblem(const QString &name, const QVector<SeedVariant> &variants, int except)
{
    if (name.trimmed().isEmpty())
        return "Enter a name";
    if (name != name.trimmed())
        return "Remove leading and trailing spaces";
    for (const QChar c : name)
        if (c == '|' || c == ',' || c == '"' || c == '\'' || c == '\n' || c.category() == QChar::Other_Control)
            return "Names cannot contain | , quotes, line breaks or control characters";
    if (name.size() > 48)
        return "Use at most 48 characters";
    if (name.toUtf8().size() > 64)
        return "Use at most 64 bytes of UTF-8";
    for (int i = 0; i < variants.size(); ++i)
        if (i != except && variants[i].name == name)
            return "A variant named " + name + " already exists";
    return {};
}

QString nextVariantName(const QVector<SeedVariant> &variants)
{
    for (int n = 1;; ++n) {
        const QString name = "Variant " + QString::number(n);
        if (variantNameProblem(name, variants).isEmpty())
            return name;
    }
}
}
