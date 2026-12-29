// Guided tutorials: Design document values for try-it criteria (see designvalue.h).
#include "tutorial/designvalue.h"
#include "fluid/designchecks.h"
#include "fluid/evaluator.h"
#include "fluid/profiles.h"

namespace Tutorial {

std::optional<QString> designValue(const Fluid::FluidDesign &design, const QString &path)
{
    const bool numeric = path.startsWith(QLatin1String("parameterValues."));
    if (numeric || path.startsWith(QLatin1String("parameters."))) {
        const QString name = path.section('.', 1);
        for (const auto &p : design.parameters) {
            if (p.name != name) continue;
            if (!numeric) return p.expression.trimmed();
            const auto value = Fluid::Evaluator(design).value(p.name, nullptr);
            if (value) return QString::number(*value, 'g', 17);
            break;
        }
        return std::nullopt;
    }
    if (path.startsWith(QLatin1String("checks."))) {
        const QString what = path.mid(7);
        int count = 0;
        for (const auto &c : Fluid::designChecks(design))
            count += what == "errors" ? c.severity == Fluid::DesignCheck::Error
                     : what == "warnings" ? c.severity == Fluid::DesignCheck::Warning : c.code == what;
        return QString::number(count);
    }
    if (path == "closedProfiles" || path == "openChains") {
        int count = 0;
        for (const auto &sketch : design.sketches) {
            QStringList errors;
            count += path == "closedProfiles" ? Fluid::profiles(sketch, &errors).size()
                                              : Fluid::openChains(sketch, &errors).size();
        }
        return QString::number(count);
    }
    if (path == "extrusions" || path == "revolutions") {
        const auto kind = path == "extrusions" ? Fluid::FeatureKind::Extrude : Fluid::FeatureKind::Revolve;
        int count = 0;
        for (const auto &f : design.features) {
            if (f.suppressed || f.kind != kind) continue;
            QStringList errors;
            const auto solid = Fluid::sketchSolid(design, f, Fluid::Evaluator(design), &errors);
            if (solid && !f.profileOpen && solid->volume > 0) ++count;
        }
        return QString::number(count);
    }
    if (path == "activeShape") {
        // Template 17 keeps one starting shape active (End drop); the others are suppressed.
        QString active;
        int count = 0;
        for (const auto &f : design.features)
            if (f.kind == Fluid::FeatureKind::FluidShape && !f.suppressed) {
                active = f.name;
                ++count;
            }
        return count == 1 ? active : QString();
    }
    if (path.startsWith(QLatin1String("features.")) && path.endsWith(QLatin1String(".suppressed"))) {
        const QString name = path.mid(9, path.size() - 9 - 11);
        for (const auto &f : design.features)
            if (f.name == name) return QString(f.suppressed ? "true" : "false");
        return std::nullopt;
    }
    return std::nullopt;
}

QStringList designPaths(const Fluid::FluidDesign &design)
{
    QStringList list;
    if (!design.sketches.isEmpty()) list << "openChains" << "closedProfiles" << "extrusions" << "revolutions";
    if (list.isEmpty() && design.features.isEmpty() && design.parameters.isEmpty()) return list;
    for (const auto &p : design.parameters)
        if (const QString path = "parameterValues." + p.name; designValue(design, path)) list << path;
    if (!designValue(design, "activeShape")->isEmpty()) list << "activeShape";
    list << "checks.errors" << "checks.warnings";
    for (const auto &f : design.features) list << "features." + f.name + ".suppressed";
    return list;
}

} // namespace Tutorial
