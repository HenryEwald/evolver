#pragma once
#include <QStringList>
#include <QVector>
#include <optional>
namespace Fluid {
struct ContinuationSettings { double v0 = 1, vMin = 0, vMax = 10, step = 0.1, minStep = 0.01; bool locateClassChanges = true; };
struct StepOutcome { bool converged = false; QString cls; int negative = 0; double lambdaMin = 0; QStringList events; double energy = 0; QString dump; };
struct ContinuationPoint { double v = 0; StepOutcome outcome; };
struct ContinuationBoundary { double vOk = 0, vFail = 0; QString cause; bool terminal = true; QString from, to; };
// "" when the outcome may be accepted; else the first of: solve_failed,
// unstable, contact_fold, wall_touch, self_proximity, loop_proximity.
QString terminalCause(const StepOutcome &);
class ContinuationBranch {
public:
    ContinuationBranch(const ContinuationSettings &, int direction);   // +1 up, -1 down
    void start(const StepOutcome &seed);       // the accepted seed at v0
    std::optional<double> next() const;        // the next volume to try; nothing when finished
    QString restoreFrom() const;               // dump to load before trying next(); empty: continue in place
    void record(double v, const StepOutcome &);
    bool finished() const { return done; }
    QVector<ContinuationPoint> points() const { return accepted; }
    QVector<ContinuationBoundary> boundaries() const { return found; }
private:
    enum Mode { Advancing, BisectTerminal, BisectClass };
    ContinuationSettings s; int dir; Mode mode = Advancing; bool done = false, retried = false, retrying = false;
    double good = 0, fail = 0, step = 0; QString goodDump, goodCls, failDump, failCls, cause, restore;
    StepOutcome failOutcome;                   // BisectClass: becomes the accepted point
    QVector<ContinuationPoint> accepted; QVector<ContinuationBoundary> found;
    void accept(double v, const StepOutcome &);
    void boundary(double vOk, double vFail, const QString &cause, bool terminal, const QString &to = {});
    void failTerminal(double v, const QString &cause);
    void closeBracket();
    void checkRange();
};
}
