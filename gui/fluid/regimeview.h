#pragma once
#include "regime.h"
#include <QPointF>
class QWidget;
class Shell;
namespace Fluid {
// Task 43: the pure part of RESULTS > REPORT > Map (plan 5.2).
// Existence table: family x theta for one geometry value; causes from the
// boundaries below the lowest and above the highest accepted point
// ("range_end" when the range ended without a terminal event, "no_seed" when
// the family never started).
struct RegimeExistenceRow { QString family; double theta = 0, vLow = 0, vHigh = 0; QString lowCause, highCause; int points = 0; bool exists = false; };
QVector<RegimeExistenceRow> regimeExistenceRows(const QVector<RegimePoint> &, const QVector<RegimeBoundary> &, const QString &geometry);
QStringList regimeGeometryValues(const QVector<RegimePoint> &, const QVector<RegimeBoundary> &, const QVector<RegimeWinner> &);
// An approved trace.csv (research figures) in map coordinates: x = V*, y = theta.
// Columns are found by header ("V", "volume" for x; "theta", "angle", "deg"
// for y), else the first two columns; a "curve", "series", "branch" or
// "label" column splits polylines, and so does a row without two numbers.
struct RegimeTrace { QVector<QVector<QPointF>> lines; QString why; };
RegimeTrace regimeTraceFromCsv(const QByteArray &);
// The accepted point nearest (v, theta) among those of `family` (any family when empty).
int regimeNearestPoint(const QVector<RegimePoint> &, const QString &geometry, const QString &family, double theta, double v);
}
bool showRegimeMap(Shell &);   // design.show_regime
