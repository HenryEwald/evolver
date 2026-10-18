#include "historymodel.h"
#include "constraintrole.h"
namespace Fluid {
QString roleIcon(Role role)
{
    static const QStringList icons = { "ev-liquid", "ev-bubble", "ev-wall", "ev-pinned", "ev-ghost", "ev-film", "ev-boundary-curve", "ev-constraint", "ev-obstacle" };
    return icons.value(int(role));
}
namespace {
bool hasSketch(const FluidDesign &d, const Id &id)
{
    for (const auto &s : d.sketches) {
        if (s.id == id)
            return true;
    }
    return false;
}
}

QVector<HistoryItem> historyItems(const FluidDesign &d)
{
    QVector<HistoryItem> out;
    for (const auto &s : d.sketches) {
        HistoryItem item;
        item.id = s.id;
        item.name = s.name;
        item.icon = "ev-sketch";
        item.isSketch = true;
        out.append(item);
    }
    for (int i = 0; i < d.features.size(); ++i) {
        const auto &f = d.features[i];
        HistoryItem item;
        item.id = f.id;
        item.name = f.name;
        item.icon = roleIcon(f.role);
        item.suppressed = f.suppressed;
        item.featureIndex = i;
        const bool sweep = f.kind == FeatureKind::Extrude || f.kind == FeatureKind::Revolve;
        item.error = sweep && !hasSketch(d, f.sketch);
        out.append(item);
    }
    return out;
}

FluidDesign moveFeature(const FluidDesign &d, int from, int to)
{
    const int count = int(d.features.size());
    if (from < 0 || to < 0 || from >= count || to >= count || from == to)
        return d;
    auto after = d;
    after.features.move(from, to);
    return after;
}

FluidDesign toggleSuppressed(const FluidDesign &d, const Id &feature)
{
    auto after = d;
    for (auto &f : after.features) {
        if (f.id == feature)
            f.suppressed = !f.suppressed;
    }
    return after;
}

FluidDesign deleteFeature(const FluidDesign &d, const Id &feature)
{
    auto after = d;
    after.features.removeIf([&](const Feature &f) { return f.id == feature; });
    after.angles.removeIf([&](const ContactAngle &a) { return a.wall == feature; });
    stripAppliesTo(after, feature);
    return after;
}
}
