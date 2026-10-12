#pragma once
#include <QStringList>
#include <QVector>
namespace Fluid {
struct Units;
Units effectiveUnits(const Units &);
enum class Quantity { Length, Tension, Density, Pressure, Force, Acceleration, Energy, Area, Volume };
double toSI(Quantity, const QString &unit, double value);       // throws nothing; NaN on unknown unit
double fromSI(Quantity, const QString &unit, double value);
QStringList unitsFor(Quantity);
struct LibraryFluid { QString name; double tension, density; QString temperature, source; };
QVector<LibraryFluid> library();                                 // from :/fluid/fluids.json
struct Scales { double sigma0, L0, g; bool capillary; };
Scales scales(double sigma0, double rhoLiquid, double rhoAmbient, double g, bool gravityOn, double totalVolume);
double bond(double deltaRho, double g, double L0, double sigma0);
QStringList bondWarnings(double bond);                           // > 100 or < 1e-6
}
