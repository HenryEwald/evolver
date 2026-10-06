#pragma once
#include "report.h"
#include <QJsonObject>
#include <cmath>
namespace Fluid {
struct PhysicalResults {
    struct Body { QString name; double volume=NAN,target=NAN,pressure=NAN,height=NAN; };
    struct Wall { QString name; double wettedArea=NAN,contactLength=NAN,angleMean=NAN,angleMin=NAN,angleMax=NAN,normalForce=NAN,inputAngle=NAN; bool planar=true; };
    QVector<Body> bodies; QVector<Wall> walls; QMap<QString,double> bond;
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
