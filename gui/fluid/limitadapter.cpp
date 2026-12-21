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
static void sinCosDegrees(double degrees, double &sn, double &cs)
{
    const double r = std::fmod(degrees, 360.0);
    const double quarter = r / 90.0;
    if (quarter == std::floor(quarter)) {   // exact at whole multiples of 90 degrees
        static const double s4[] = {0, 1, 0, -1}, c4[] = {1, 0, -1, 0};
        const int k = (int(quarter) % 4 + 4) % 4; sn = s4[k]; cs = c4[k]; return;
    }
    const double a = r * (3.14159265358979323846 / 180.0); sn = std::sin(a); cs = std::cos(a);
}
std::optional<FluidDesign> withOrientation(const FluidDesign &d, int axis, double degrees, QString *why)
{
    const auto refuse = [why](const QString &reason) { if (why) *why = reason; return std::optional<FluidDesign>(); };
    if (!std::isfinite(degrees)) return refuse("Orientation must be finite");
    if (axis < 0 || axis > 2) return refuse("Rotation axis must be x, y or z");
    if (!d.gravity.enabled) return refuse("Gravity is disabled; no direction to orient");
    double v[3]; const QString text[3] = {d.gravity.direction.x, d.gravity.direction.y, d.gravity.direction.z};
    for (int i = 0; i < 3; ++i) {
        bool ok = false; v[i] = text[i].trimmed().toDouble(&ok);
        if (!ok || !std::isfinite(v[i])) return refuse("Gravity direction component " + text[i] + " is not a number");
    }
    if (v[0] == 0 && v[1] == 0 && v[2] == 0) return refuse("Gravity direction is zero");
    double sn = 0, cs = 1; sinCosDegrees(degrees, sn, cs);
    const int i = (axis + 1) % 3, j = (axis + 2) % 3;   // right-handed: i -> j
    double out[3] = {v[0], v[1], v[2]};
    out[i] = v[i] * cs - v[j] * sn; out[j] = v[i] * sn + v[j] * cs;
    auto text3 = [](double x) { return exactDecimal(x == 0 ? 0.0 : x); };   // never "-0"
    auto copy = d; copy.gravity.direction = {text3(out[0]), text3(out[1]), text3(out[2])};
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
