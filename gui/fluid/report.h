#pragma once
#include "generator.h"
#include <limits>
namespace Fluid {
QString reportProcedureText(const GeneratedStudy &);
struct WallReport { QString wall, body; double angleMean=0, angleMin=0, angleMax=0, length=0, sinWeightedLength=0; };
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
// Session-2 triage (2026-11-14): a folded contact-line mesh shows as local
// contact angles far from the prescribed one (0-180 degrees around a 79 degree
// mean at theta 80). True when any wall's fluid_report minimum or maximum angle
// is more than ContactFoldDegrees from theta.
constexpr double ContactFoldDegrees = 30;
bool contactFolded(const ReportResult &, double thetaDegrees);
}
