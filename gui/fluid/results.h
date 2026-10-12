#pragma once
#include "report.h"
#include <QJsonObject>
#include <cmath>
namespace Fluid {
struct PhysicalResults {
    struct Body { QString name; double volume=NAN,target=NAN,pressure=NAN,height=NAN; Vec3 centroid{NAN,NAN,NAN}; };
    struct Complement { QString container; double volume=NAN; Vec3 centroid{NAN,NAN,NAN}; Id containerId; QString phase="Liquid"; };
    struct ObstacleEstimate { double halfThickness=NAN, volume=NAN; };
    struct Wall { QString name; double wettedArea=NAN,contactLength=NAN,angleMean=NAN,angleMin=NAN,angleMax=NAN,normalForce=NAN,inputAngle=NAN; bool planar=true; };
    QVector<Body> bodies; QVector<Wall> walls; QMap<QString,double> bond;
    QVector<Complement> complements;
    QVector<ObstacleEstimate> obstacleEstimates;
    int obstacleCrossings = -1;
    double obstacleDeepest = NAN;
    double capillaryLength=NAN,energy=NAN,energyConstant=NAN,sigma0=NAN,L0=NAN;
    QMap<QString,double> virtualForces;QStringList warnings;QString stability;
};
struct ResultRow { QString quantity,value,unit; };
PhysicalResults toPhysical(const GeneratedStudy &,const QJsonObject &,const ReportResult &);
QVector<ResultRow> resultRows(const PhysicalResults &,const Units &);
QByteArray toCsv(const PhysicalResults &,const Units &);
QString virtualWorkCommand(const QString &parameter);
QString stabilityCommand();
struct StabilityResult { bool valid=false; int negative=0; QVector<double> values; };
StabilityResult parseStability(const QString &);
}
