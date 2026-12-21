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
}
