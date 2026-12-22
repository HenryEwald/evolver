#pragma once
#include <QJsonArray>
#include <QJsonObject>
#include <QMap>
#include <cmath>
#include <optional>

namespace Fluid {
struct FamilyPlotPoint {
    int row;
    QString caseKey, geometry, trace;
    double angle;
    struct Bounds { double lower, upper; };
    std::optional<Bounds> bounds;
    int previousRow = -1;
    bool flagged = false;
};

inline QList<FamilyPlotPoint> familyPlot(const QJsonArray &rows)
{
    // family.json is scheduled in trace order. Links refer to source rows,
    // even when two markers coincide or a malformed angle cannot be drawn.
    QList<FamilyPlotPoint> points;
    QMap<QPair<QString, QString>, int> last;
    for (int i = 0; i < rows.size(); ++i) {
        const auto row = rows.at(i).toObject();
        const auto geometry = row.value("geometry").toString();
        const auto trace = row.value("trace").toString();
        const auto key = qMakePair(geometry, trace);
        const int previous = last.value(key, -1);
        last.remove(key);
        bool ok;
        const double angle = row.value("angle").toString().toDouble(&ok);
        if (!ok || !std::isfinite(angle)) continue;
        FamilyPlotPoint point{i, row.value("case").toString(), geometry, trace, angle, std::nullopt};
        bool hasLower, hasUpper;
        const double lo = row.value("lower").toString().toDouble(&hasLower);
        const double hi = row.value("upper").toString().toDouble(&hasUpper);
        if (row.value("status") == "done" && hasLower && hasUpper
            && std::isfinite(lo) && std::isfinite(hi) && lo <= hi) {
            point.bounds = FamilyPlotPoint::Bounds{lo, hi};
            if (previous >= 0 && rows.at(previous).toObject().value("branch") == row.value("branch")) {
                point.previousRow = previous;
                point.flagged = !row.value("span_step").toObject().value("flags").toArray().isEmpty();
            }
            last.insert(key, i);
        }
        points.append(point);
    }
    return points;
}

struct TracePair {
    QJsonObject forward, reverse;
    bool disjoint;
    int oppositeRow;
};

inline std::optional<TracePair> selectedTracePair(const QJsonArray &rows, int selected,
                                                 int *gapOpposite = nullptr)
{
    if (gapOpposite) *gapOpposite = -1;
    const auto points = familyPlot(rows);
    const FamilyPlotPoint *source = nullptr, *forward = nullptr, *reverse = nullptr;
    for (const auto &point : points)
        if (point.row == selected) source = &point;
    if (!source || source->geometry.trimmed().isEmpty()
        || (source->trace != "forward" && source->trace != "reverse")) return std::nullopt;

    // Count gaps too. A second branch makes this angle ambiguous.
    for (const auto &point : points) {
        if (point.geometry != source->geometry || point.angle != source->angle) continue;
        if (point.trace != "forward" && point.trace != "reverse") continue;
        auto &slot = point.trace == "forward" ? forward : reverse;
        if (slot) return std::nullopt;
        slot = &point;
    }
    if (!forward || !reverse) return std::nullopt;
    const auto f = rows.at(forward->row).toObject();
    const auto r = rows.at(reverse->row).toObject();
    // Current records share family metadata. Honor row overrides when present.
    for (const auto key : {"event", "parameter", "angle_unit", "parameter_unit"})
        if (f.value(key) != r.value(key)) return std::nullopt;
    const int opposite = source == forward ? reverse->row : forward->row;
    if (!forward->bounds || !reverse->bounds) {
        if (gapOpposite && !rows.at(opposite).toObject().value("status").toString().isEmpty())
            *gapOpposite = opposite;
        return std::nullopt;
    }
    if (f.value("branch").toString().trimmed().isEmpty()
        || r.value("branch").toString().trimmed().isEmpty()) return std::nullopt;
    return TracePair{f, r, forward->bounds->upper < reverse->bounds->lower
                           || reverse->bounds->upper < forward->bounds->lower,
                     opposite};
}
}
