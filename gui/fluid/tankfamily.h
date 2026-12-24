// gui/fluid/tankfamily.h
// SE-FIT D1 (Screen 09): one form for a cylindrical tank with flat or
// spheroidal ends, an optional ring baffle and a gas start. It writes ordinary
// features (DomedTank wall, Ring obstacle, Sphere gas); no widget, no engine.
#pragma once
#include "designcommandmodel.h"
namespace Fluid {
// An end's aspect ratio is its axial semi-axis divided by the radius; 0 is flat.
struct TankReport {
    double capacity = 0;                       // inside the walls, baffle not subtracted; design length cubed
    double openingClear = NAN;                 // baffle opening radius less its rounded rim
    double wallClear = NAN, baffleClear = NAN; // from the gas surface; design length
};
struct TankFamilyResult {
    std::optional<FluidDesign> design;         // empty when refused; the input is never changed
    QString why, field, note;                  // reason and the row it belongs to; note: a change to the fluids
    Id tank, baffle, gas;
    TankReport report;
};
// The tank a feature belongs to: a DomedTank wall itself, or the tank its baffle or gas start was made for.
Id tankFamilyOf(const FluidDesign &, const Id &feature);
// The form's values for an existing tank, or a new baffled tank when `tank` is empty.
QMap<QString, QString> tankFamilyValues(const FluidDesign &, const Id &tank);
// The fluid of a gas start: one lighter than the ambient fluid. A design that
// uses no fluid yet has its fluids exchanged, and note says so.
bool gasStartFluid(FluidDesign &, Id *fluid, QString *why, QString *note);
QStringList tankTemplates();
QString tankTemplateOf(const FluidDesign &, const QMap<QString, QString> &values);
void setTankTemplate(QMap<QString, QString> &values, const QString &name);
// The rows for these values; rows that do not apply are left out.
QVector<CommandField> tankFamilyFields(const FluidDesign &, const QMap<QString, QString> &values);
// Every check runs before a design is returned. newIds names a new tank, baffle and gas.
TankFamilyResult tankFamily(const FluidDesign &, const QMap<QString, QString> &values, const Id &tank, const QStringList &newIds);
}
