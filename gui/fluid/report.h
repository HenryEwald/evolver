#pragma once
#include "generator.h"
namespace Fluid {
QString reportProcedureText(const GeneratedStudy &);
struct WallReport { QString wall, body; double angleMean=0, angleMin=0, angleMax=0, length=0, sinWeightedLength=0; };
struct BodyReport { QString body; double heightUp=0; };
struct ContactVertex { QString wall, body; Vec3 point; };
struct ReportResult {
    QVector<WallReport> walls; QVector<BodyReport> bodies;
    QVector<ContactVertex> vertices; QMap<QString,int> guards; QStringList errors;
    QMap<QString,double> quantities;
};
ReportResult parseReport(const QString &);
}
