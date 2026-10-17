#pragma once
#include "generator.h"
#include "seamprogram.h"
#include <QSet>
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
    QString seed, state;
    bool seam = false, postPush = false;
    std::optional<SeamAudit> audit;
    int expectedEuler = 0, meshTarget = 0;
    QString runId;
};
struct SeamRowContext {
    QString runId, seed;
    QSet<QString> postPushStarts;
    int expectedEuler = 0, meshTarget = 0;
    double bond = 0, tankVolume = 0;
    Vec3 acceleration, tankMoment;
};
class SeamRowCollector {
public:
    explicit SeamRowCollector(const SeamRowContext &context) : context(context) {}
    void append(const QString &chunk);
    void finish();
    QVector<SweepRow> rows() const { return collected; }
    QStringList diagnostics() const { return messages; }
    bool hasEndMarker() const { return receivedEnd; }
private:
    void line(const QString &);
    void missing();
    SeamRowContext context;
    QVector<SweepRow> collected;
    QStringList messages;
    QString buffer;
    int pending = -1;
    bool started = false, ended = false, discarding = false;
    bool receivedEnd = false;
};
QVector<SweepRow> parseSweep(const QString &transcript);
void integrateSweepProcedures(GeneratedStudy &, const FluidDesign &);
}
