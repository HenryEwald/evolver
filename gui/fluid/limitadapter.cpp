#include "limitadapter.h"
#include "generator.h"
#include <QJsonArray>
#include <cmath>

namespace Fluid {
QString exactDecimal(double x) { return QString::number(x, 'g', 17); }
std::optional<FluidDesign> withSignedBond(const FluidDesign &d, double bo, QString *why)
{
    const auto refuse = [why](const QString &reason) { if (why) *why = reason; return std::optional<FluidDesign>(); };
    if (!std::isfinite(bo)) return refuse("Bond number must be finite");
    if (d.units.system != "dimensionless") return refuse("Signed Bond search requires a dimensionless design (D-186)");
    if (!d.gravity.enabled) return refuse("Gravity is disabled; no load to map");
    // generator.cpp generate(): a gradient-only acceleration model clears the
    // uniform load, so Bo would be ignored rather than applied.
    const auto model = d.acceleration.model;
    if (!model.isEmpty() && model != "uniform" && model != "both") return refuse("Acceleration model " + model + " applies no uniform Bond load");
    if (d.gravity.bond.isEmpty()) return refuse("Design has no direct Bond expression");
    auto copy = d; copy.gravity.bond = exactDecimal(bo);
    return copy;
}
QMap<QString, QString> generatedBondParameters(const GeneratedStudy &study)
{
    QMap<QString, QString> out;
    for (const auto &p : study.model.parameters) if (p.name.startsWith("bond_", Qt::CaseInsensitive)) out.insert(p.name, p.value);
    return out;
}
QJsonObject signedBondRecord(const FluidDesign &d, const GeneratedStudy &study, double bo)
{
    QJsonObject parameters; const auto bonds = generatedBondParameters(study);
    for (auto it = bonds.begin(); it != bonds.end(); ++it) parameters[it.key()] = it.value();
    return {{"bond", exactDecimal(bo)}, {"length_scale", d.units.lengthScale}, {"L0", exactDecimal(study.scales.L0)}, {"sigma0", exactDecimal(study.scales.sigma0)},
            {"direction", QJsonArray{d.gravity.direction.x, d.gravity.direction.y, d.gravity.direction.z}}, {"bond_parameters", parameters},
            {"acceleration_model", d.acceleration.model.isEmpty() ? QString("uniform") : d.acceleration.model},
            {"convention", "D-186/D-270: bond_<fluid> = Bo*(rho_fluid-rho_ambient)/rho_max*tension; Bo>0 loads along the authored settling direction, Bo<0 reverses it"}};
}
QString verifyAppliedBond(const GeneratedStudy &study, const QJsonObject &state)
{
    const auto bonds = generatedBondParameters(study);
    if (bonds.isEmpty()) return "Generated study emits no Bond parameter";
    QMap<QString, QString> engine;
    for (const auto &v : state.value("parameters").toArray()) { const auto p = v.toObject(); engine.insert(p.value("name").toString().toLower(), p.value("value").toString()); }
    for (auto it = bonds.begin(); it != bonds.end(); ++it) {
        bool ok = false, good = false; const double expected = it.value().toDouble(&ok);
        if (!ok || !std::isfinite(expected)) return "Generated Bond parameter " + it.key() + " unavailable";
        if (!engine.contains(it.key().toLower())) return "Engine state does not list " + it.key();
        const QString text = engine.value(it.key().toLower()); const double applied = text.toDouble(&good);
        if (!good || applied != expected) return "Engine " + it.key() + " = " + text + " differs from generated " + it.value();
    }
    return {};
}
}
