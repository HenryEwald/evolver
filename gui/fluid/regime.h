#pragma once
#include "fluiddesign.h"
namespace Fluid {
// "a:b:c" (from a, step b, to c inclusive within 1e-9) or "a, b, c".
std::optional<QVector<double>> parseNumberList(const QString &, QString *why);
struct RegimePoint { QString geometry, family, cls, signature, runId, dump; double theta = 0, v = 0, energy = 0, freeArea = 0, wettedArea = 0, pressure = 0, lambdaMin = 0; int negative = 0, neutral = 0; QStringList events; };
struct RegimeBoundary { QString geometry, family, cause, from, to; double theta = 0, vOk = 0, vFail = 0; bool terminal = true; };
struct RegimeWinner { QString geometry, cls, family, runnerUp; double theta = 0, v = 0, margin = 0; bool tie = false; int candidates = 0; };
// Branch = points with the same geometry, family and theta, sorted by v.
// At each grid v inside a branch's accepted range, its energy is the linear
// interpolation of its neighbours (exact at a point) and its class the
// nearest point's. Least energy wins; tie when E2 - E1 <= rel*max(1,|E1|) + abs.
QVector<RegimeWinner> regimeWinners(const QVector<RegimePoint> &, const QVector<double> &grid,
                                    double tieRelative, double tieAbsolute = 1e-9);
// CC-22: split sleeve from one family's points. For each accepted point p of
// `family` (per geometry and theta) without the event "mirror_touch": a point
// with family = name, cls "Split sleeve", v = 2 p.v, energy, freeArea and
// wettedArea doubled, other fields copied. Boundaries: the family's upper
// boundary at v (or its first mirror_touch point) becomes one at 2v with the
// same cause, or "mirror_touch".
QVector<RegimePoint> splitBranch(const QVector<RegimePoint> &, const QString &family, const QString &name);
QVector<RegimeBoundary> splitBoundaries(const QVector<RegimePoint> &, const QVector<RegimeBoundary> &,
                                        const QString &family, const QString &name);
QByteArray regimePointsCsv(const QVector<RegimePoint> &);       // "name [unit]" headers, 17 digits
QByteArray regimeBoundariesCsv(const QVector<RegimeBoundary> &);
QByteArray regimeWinnersCsv(const QVector<RegimeWinner> &);
// Inverses of the tables above, for the energy stage.
QVector<RegimePoint> regimePointsFromCsv(const QByteArray &);
QVector<RegimeBoundary> regimeBoundariesFromCsv(const QByteArray &);
QVector<RegimeWinner> regimeWinnersFromCsv(const QByteArray &);   // Task 43: the Map view
QJsonObject regimeSidecar(const QString &table, const FluidDesign &, const RegimeSettings &);  // provenance (design sha256, settings, units)
}
