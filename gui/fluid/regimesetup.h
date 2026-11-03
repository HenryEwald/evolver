#pragma once
#include "regime.h"
namespace Fluid {
// Task 41: the pure part of the Regime map panel (plan 5.2), apart from the
// widget so the unit suite can test it.
// Event switches of CC-10 shown as regimeEvent_<name>; range_end is not one.
QStringList regimeEventNames();
// FluidShape features a map can use, in document order.
QVector<const Feature *> regimeFamilyShapes(const FluidDesign &);
// Non-runtime design parameters (CC-12 geometry parameter candidates).
QStringList regimeGeometryCandidates(const FluidDesign &);
// One panel field into the settings. Fields: angles, stage, v_from, v_to,
// v_step, v_min_step, geometry_parameter, geometry_values, tie,
// family:<id> ("1"|"0"), seeds:<id>, derived:<id> ("1"|"0"), event:<name>
// ("1"|"0"). False with the reason when the value is invalid; the settings
// are then unchanged.
bool setRegimeField(RegimeSettings &, const FluidDesign &, const QString &field, const QString &value, QString *why);
QString regimeDerivedName(const QString &family);   // "split_<family id>"
// The design the panel sends with a run: its regime block reset to the
// default, so the sidecar hash names the geometry and editing the stage,
// derived families or tie keeps a finished existence output usable.
FluidDesign regimeRunDesign(const FluidDesign &);
struct RegimeRunEstimate { int jobs = 0; double points = 0; bool overBudget = false; QString why; };
RegimeRunEstimate regimeRunEstimate(const RegimeSettings &, int budgetPoints);
// regimeProgress rows. The driver reports "<geometry> <family> theta <t> V* <v> points <n>"
// while a job runs and "<geometry> <family> theta <t> done points <p> boundaries <b>"
// when it ends (Mcp::driveRegimeMap); finished tables replace both.
struct RegimeProgressRow { QString geometry, family; double theta = 0, v = 0; bool haveV = false, done = false; int points = 0, boundaries = 0; };
bool regimeProgressUpdate(QVector<RegimeProgressRow> &, const QString &message);
QVector<RegimeProgressRow> regimeProgressFromTables(const QVector<RegimePoint> &, const QVector<RegimeBoundary> &);
}
