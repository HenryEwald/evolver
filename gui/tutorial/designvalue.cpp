// Guided tutorials: Design document values for try-it criteria (see designvalue.h).
#include "tutorial/designvalue.h"
#include "fluid/designchecks.h"
#include "fluid/evaluator.h"
#include "fluid/profiles.h"
#include "fluid/regime.h"
#include <QMap>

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
    if (path.startsWith(QLatin1String("runtime."))) {
        for (const auto &p : design.parameters)
            if (p.name == path.mid(8)) return QString(p.runtime ? "true" : "false");
        return std::nullopt;
    }
    if (path.startsWith(QLatin1String("sweepSetup."))) {
        const auto &s = design.sweep;
        const auto *body = design.feature(s.body);
        if (!body) return path == "sweepSetup.body" ? std::optional<QString>("none") : std::nullopt;
        const QMap<QString, QString> fields{{"body", body->name}, {"variable", s.variable}, {"from", s.from}, {"to", s.to}, {"step", s.step}};
        const auto field = fields.constFind(path.mid(11));
        return field == fields.constEnd() ? std::nullopt : std::optional<QString>(field->trimmed());
    }
    if (path.startsWith(QLatin1String("regimeSetup."))) {
        const auto &r = design.regime;
        if (path == "regimeSetup.shapes") {
            QStringList names;
            for (const auto &id : r.families)
                if (const auto *f = design.feature(id)) names << f->name;
            return names.isEmpty() ? QString("none") : names.join(", ");
        }
        if (path == "regimeSetup.angles") {
            const auto list = Fluid::parseNumberList(r.angles, nullptr);
            if (!list) return std::nullopt;
            QStringList angles;
            for (double a : *list) angles << QString::number(a);
            return angles.join(", ");
        }
        return path == "regimeSetup.stage" ? std::optional<QString>(r.stage) : std::nullopt;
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
    if (path.startsWith("liquid.")) {
        for (const auto &f : design.features) {
            if (f.name != path.mid(7)) continue;
            const auto *fluid = design.fluid(f.fluid);
            return !f.suppressed && f.role == Fluid::Role::Liquid && fluid && !fluid->ambient
                ? fluid->name : QString();
        }
    }
    if (path.startsWith("wallAngle.")) {
        for (const auto &a : design.angles) {
            const auto *wall = design.feature(a.wall);
            const auto *fluid = design.fluid(a.fluid);
            if (!wall || wall->suppressed || wall->role != Fluid::Role::Wall || !fluid
                || path != "wallAngle." + wall->name + "." + fluid->name) continue;
            const auto angle = Fluid::Evaluator(design).value(a.degrees, nullptr);
            if (angle) return QString::number(*angle, 'g', 17);
        }
    }
    if (path == "convertedWalls") {
        int count = 0;
        for (const auto &f : design.features) {
            if (f.suppressed) continue;
            if (f.role == Fluid::Role::Wall && !f.link.reference.isEmpty()
                       && design.reference(f.link.reference)) ++count;
        }
        return QString::number(count);
    }
    if (path == "stepReferences") {
        int count = 0;
        for (const auto &r : design.references)
            if (r.source.format == "step" && r.source.units == "mm") ++count;
        return QString::number(count);
    }
    if (path == "accelerationModel")
        return design.acceleration.model.isEmpty() ? QString(design.gravity.enabled ? "uniform" : "off")
                                                   : design.acceleration.model;
    if (path == "uniformGravity" && design.gravity.enabled) {
        const auto g = Fluid::Evaluator(design).value(design.gravity.magnitude, nullptr);
        if (g) return QString::number(*g, 'g', 17);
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
    if (!design.references.isEmpty()) list << "stepReferences" << "convertedWalls";
    if (list.isEmpty() && design.features.isEmpty() && design.parameters.isEmpty()) return list;
    for (const auto &f : design.features)
        if (!designValue(design, "liquid." + f.name).value_or(QString()).isEmpty()) list << "liquid." + f.name;
    for (const auto &a : design.angles) {
        const auto *wall = design.feature(a.wall);
        const auto *fluid = design.fluid(a.fluid);
        if (!wall || !fluid) continue;
        const QString path = "wallAngle." + wall->name + "." + fluid->name;
        if (designValue(design, path)) list << path;
    }
    if (designValue(design, "sweepSetup.from"))
        for (const char *field : {"body", "variable", "from", "to", "step"}) list << QString("sweepSetup.") + field;
    if (!design.regime.families.isEmpty()) list << "regimeSetup.shapes" << "regimeSetup.angles" << "regimeSetup.stage";
    list << "accelerationModel";
    if (designValue(design, "uniformGravity")) list << "uniformGravity";
    for (const auto &p : design.parameters)
        if (const QString path = "parameterValues." + p.name; designValue(design, path)) list << path;
    if (!designValue(design, "activeShape")->isEmpty()) list << "activeShape";
    list << "checks.errors" << "checks.warnings";
    for (const auto &f : design.features) list << "features." + f.name + ".suppressed";
    return list;
}

} // namespace Tutorial
