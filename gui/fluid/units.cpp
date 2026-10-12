#include "units.h"
#include "fluiddesign.h"
#include <QFile>
#include <QJsonDocument>
#include <QJsonArray>
#include <QJsonObject>
#include <QMap>
#include <cmath>
#include <limits>
namespace Fluid {
Units effectiveUnits(const Units &stored)
{
    Units result = stored;
    if (stored.system == "dimensionless") {
        result.length = "1";
        result.tension = "1";
        result.density = "1";
        result.pressure = "1";
        result.force = "1";
    }
    return result;
}
static QMap<QString,double> factors(Quantity q) {
    switch(q) {
    case Quantity::Length: case Quantity::Area: case Quantity::Volume: return {{"mm",1e-3},{"cm",1e-2},{"m",1}};
    case Quantity::Tension: return {{"mN/m",1e-3},{"dyn/cm",1e-3},{"N/m",1}};
    case Quantity::Density: return {{"kg/m^3",1},{"g/cm^3",1000}};
    case Quantity::Pressure: return {{"Pa",1},{"kPa",1000},{"dyn/cm^2",0.1}};
    case Quantity::Force: return {{"uN",1e-6},{"mN",1e-3},{"N",1},{"dyn",1e-5}};
    case Quantity::Acceleration: return {{"m/s^2",1},{"cm/s^2",0.01}};
    case Quantity::Energy: return {{"J",1},{"uJ",1e-6},{"erg",1e-7}};
    }
    return {};
}
static double factor(Quantity q,const QString &unit) {
    if (unit == "1")
        return 1;
    const double f=factors(q).value(unit,std::numeric_limits<double>::quiet_NaN());
    return q==Quantity::Area ? f*f : q==Quantity::Volume ? f*f*f : f;
}
double toSI(Quantity q,const QString &unit,double value) {return value*factor(q,unit);}
double fromSI(Quantity q,const QString &unit,double value) {return value/factor(q,unit);}
QStringList unitsFor(Quantity q) {
    auto result = factors(q).keys();
    result.append("1");
    return result;
}
QVector<LibraryFluid> library() {
    QFile file(":/fluid/fluids.json"); if(!file.open(QIODevice::ReadOnly))return {};
    QVector<LibraryFluid> result;
    for(const auto &v:QJsonDocument::fromJson(file.readAll()).array()) {
        auto o=v.toObject(); result.append({o["name"].toString(),o["tension"].toDouble(),o["density"].toDouble(),o["temperature"].toString(),o["source"].toString()});
    }
    return result;
}
QStringList bondWarnings(double b) {
    if(b>100) return {"Bond number exceeds 100; check density and length units"};
    if(b<1e-6) return {"Bond number is below 1e-6; check density and length units"};
    return {};
}
}
