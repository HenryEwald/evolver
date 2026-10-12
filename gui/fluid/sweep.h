#pragma once
#include "generator.h"
namespace Fluid {
// The compatibility thickness argument does not override any obstacle's actual h.
QString obstacleProcedureText(const GeneratedStudy &, double halfThickness, int facetBudget = 40000);
QString sweepProcedureText(const GeneratedStudy &, const SweepSettings &, double containerVolume,
                          const QString &bodyLabel, const QVector<Vec3> &pushes);
struct SweepRow {
    double value = 0, bond = 0;
    QString start;
    double vGas = 0, energy = 0;
    Vec3 gasCentroid, liquidCentroid;
    int crossings = 0, iterations = 0;
};
QVector<SweepRow> parseSweep(const QString &transcript);
void integrateSweepProcedures(GeneratedStudy &, const FluidDesign &);
}
