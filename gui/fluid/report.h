#pragma once
#include "generator.h"
#include <limits>
namespace Fluid {
QString reportProcedureText(const GeneratedStudy &);
// foldLength: contact length whose local angle is more than ContactFoldDegrees from
// the weighted mean (the "fluid_report fold" line); NaN when the report has none.
// wallFacets: free facets of the body with all three vertices on the wall ("facets N"
// on the same line); -1 when the line has none.
struct WallReport { QString wall, body; double angleMean=0, angleMin=0, angleMax=0, length=0, sinWeightedLength=0, foldLength=std::numeric_limits<double>::quiet_NaN(); int wallFacets=-1; };
struct BodyReport { QString body; double heightUp=0; };
struct ContactVertex { QString wall, body; Vec3 point; };
struct ReportResult {
    QVector<WallReport> walls; QVector<BodyReport> bodies;
    QVector<ContactVertex> vertices; QMap<QString,int> guards; QStringList errors;
    QMap<QString,double> quantities;
    QMap<QString,double> bodyVolumes; // explicit current engine content reads, keyed by ordinal
    QMap<QString,double> freeAreas; // body free areas keyed by ordinal
    int obstacleCrossings = -1; // absent until explicitly checked by the engine
    double obstacleDeepest = std::numeric_limits<double>::quiet_NaN();
};
ReportResult parseReport(const QString &);
// FIX-088: largest rounding excursion of a printed mean contact angle outside its
// printed extrema, for a wall with the given number of reported contact vertices.
double meanRoundingBound(double angleMax,int contactVertices);
// Empty when the report has exactly the study's bodies; otherwise the reason.
QString reportCoverage(const ReportResult &,const GeneratedStudy &);
// Session-2 triage (2026-11-14): a folded contact-line mesh shows as contact edges
// whose local angle is far from the rest (0 or 180 degrees around a 79 degree
// mean at theta 80). Extremes alone also catch the single inverted facet that
// accurate low-angle plugs carry (J-01 theta 10: max 178), so the test is the
// share of contact length more than ContactFoldDegrees from the weighted mean.
// Folded states measured 0.8-3.9%, clean ones at most 0.003%. Reports without
// the fold line are never folded. Any free facet lying on the wall is a fold too.
constexpr double ContactFoldDegrees = 30;
constexpr double ContactFoldFraction = 0.005;
bool contactFolded(const ReportResult &);
// A command block printing one "fluid_report fold wall K body B length L facets N" line per
// report wall; existence_find appends its output to the report file.
QString contactFoldCommand(const GeneratedStudy &);
}
