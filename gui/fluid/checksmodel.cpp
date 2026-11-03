// gui/fluid/checksmodel.cpp
#include "checksmodel.h"
#include "fluidshape.h"
#include "placefluid.h"
#include "prismwall.h"
#include <algorithm>
namespace Fluid {
std::optional<FluidDesign> applyRowFix(const FluidDesign &d, const DesignCheck &c)
{
    if (c.fix != "move_anchor" && c.fix != "pick_host") return applyCheckFix(d, c);
    const auto *f = d.feature(c.feature);
    if (!f || f->kind != FeatureKind::FluidShape) return std::nullopt;
    auto after = d;
    // Non-const access detaches the shared feature list; a const_cast on
    // feature() would write into the caller's design.
    Feature *g = nullptr;
    for (auto &x : after.features) if (x.id == c.feature) g = &x;
    if (!g) return std::nullopt;
    if (c.fix == "pick_host") {
        const auto hosts = tubeWallHosts(d);
        if (hosts.size() != 1) return std::nullopt;
        g->dims["host"] = hosts.first();
        return after;
    }
    // move_anchor: the nearest wall point to the blob's centre, then half a radius inside.
    if (f->dims.value("shape") != "blob") return std::nullopt;
    const auto host = fluidShapeHost(d, *f, nullptr);
    const Evaluator e(d);
    QStringList parts = f->dims.value("centre").split(',');
    if (!host || parts.size() != 3) return std::nullopt;
    Vec3 centre;
    double *xyz[3] = {&centre.x, &centre.y, &centre.z};
    for (int i = 0; i < 3; ++i) { const auto v = e.length(parts[i], nullptr); if (!v) return std::nullopt; *xyz[i] = *v; }
    PlaceRequest r; r.shape = "blob"; r.host = f->dims.value("host"); r.radius = f->dims.value("radius");
    if (!anchorFromPoint(d, r, centre, nullptr) || r.centre.isEmpty()) return std::nullopt;
    g->dims["centre"] = r.centre;
    return after;
}
QVector<CheckRow> checkRows(const FluidDesign &d)
{
    QVector<CheckRow> rows;
    for (const auto &c : designChecks(d)) {
        CheckRow row;
        row.check = c;
        if (const auto *f = d.feature(c.feature)) row.featureName = f->name;
        // fillet_corners opens the sketch tool instead of editing the design.
        row.fixEnabled = !c.fix.isEmpty() && (c.fix == "fillet_corners" || applyRowFix(d, c).has_value());
        rows << row;
    }
    std::stable_sort(rows.begin(), rows.end(), [](const CheckRow &a, const CheckRow &b) { return int(a.check.severity) > int(b.check.severity); });
    return rows;
}
CheckCounts checkCounts(const QVector<CheckRow> &rows)
{
    CheckCounts n;
    for (const auto &r : rows) {
        if (r.check.severity == DesignCheck::Error) ++n.errors;
        else if (r.check.severity == DesignCheck::Warning) ++n.warnings;
        else ++n.infos;
    }
    return n;
}
QString checkChipText(const CheckCounts &n)
{
    QStringList parts;
    const auto plural = [](int k, const QString &word) { return QString::number(k) + " " + word + (k == 1 ? "" : "s"); };
    if (n.errors) parts << plural(n.errors, "error");
    if (n.warnings) parts << plural(n.warnings, "warning");
    if (n.infos && parts.isEmpty()) parts << QString::number(n.infos) + " info";
    return parts.isEmpty() ? QString("No issues") : parts.join(QString::fromUtf8(" · "));
}
QString generateBlock(const QVector<CheckRow> &rows)
{
    for (const auto &r : rows) if (r.check.severity == DesignCheck::Error) return r.check.message;
    return {};
}
}
