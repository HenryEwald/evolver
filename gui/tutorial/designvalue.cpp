// Guided tutorials: Design document values for try-it criteria (see designvalue.h).
#include "tutorial/designvalue.h"

namespace Tutorial {

std::optional<QString> designValue(const Fluid::FluidDesign &design, const QString &path)
{
    if (path.startsWith(QLatin1String("parameters."))) {
        const QString name = path.mid(11);
        for (const auto &p : design.parameters)
            if (p.name == name) return p.expression.trimmed();
        return std::nullopt;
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

} // namespace Tutorial
