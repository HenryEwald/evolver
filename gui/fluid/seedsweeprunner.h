#pragma once
#include "sweep.h"
#include <QObject>
#include <functional>
#include <memory>
#include <optional>
class Engine;
namespace Fluid {
// Pure lifecycle, also used by the real process owner. Tokens reject callbacks
// from a previous seed; cancellation prevents Next from starting another child.
struct SeedSweepState {
    enum Phase { Idle, Generating, Loading, Running, Draining, StoppingChild, Next, Finished };
    Phase phase=Idle;
    bool cancelled=false, endSeen=false, boundarySeen=false, failed=false;
    quint64 token=0;
    bool active() const { return phase!=Idle && phase!=Finished; }
    bool start() { if(active())return false;cancelled=false;phase=Next;return next(); }
    bool next() {
        if(phase!=Next)return false;
        if(cancelled){phase=Finished;return false;}
        ++token;failed=endSeen=boundarySeen=false;phase=Generating;return true;
    }
    bool generated(bool ok) { if(phase!=Generating)return false;phase=ok?Loading:StoppingChild;failed=!ok;return true; }
    bool loaded(bool ok) { if(phase!=Loading)return false;phase=ok?Running:StoppingChild;failed=!ok;return true; }
    bool end(quint64 t) {
        if(t!=token || (phase!=Running&&phase!=Draining) || endSeen)return false;
        endSeen=true;if(boundarySeen)phase=StoppingChild;return true;
    }
    bool boundary(quint64 t,bool ok) {
        if(t!=token || (phase!=Running&&phase!=Draining) || boundarySeen)return false;
        boundarySeen=true;failed=!ok;phase=!ok||endSeen?StoppingChild:Draining;return true;
    }
    bool fail(quint64 t) { if(t!=token||!active())return false;failed=true;phase=StoppingChild;return true; }
    bool cancel() { if(!active())return false;cancelled=true;phase=StoppingChild;return true; }
    bool childExited(quint64 t,bool more) {
        if(t!=token || !active() || phase==Generating || phase==Next)return false;
        if(phase!=StoppingChild)failed=true;
        phase=more&&!cancelled?Next:Finished;return true;
    }
};
struct SeedSweepRequest {
    FluidDesign design;
    QVector<SeedVariant> seeds;
    QString executable, directory, designHash;
    int timeoutMs=5400000;
    // Verification-only observer at otherwise unobservable lifecycle boundaries.
    // Production requests leave it empty; it never supplies engine results.
    std::function<void(SeedSweepState::Phase)> testCheckpoint;
};
struct SeedSweepRecord {
    QString runId, seed, designHash, generatedHash, provenance, candidatePath, outcome, command;
    QString session,boundary;
    quint64 generation=0,requestId=0,executionId=0;
    qint64 pid=0;
    QByteArray source, stdoutBytes, stderrBytes;
    QStringList diagnostics;
};
// B5: what a running seed sweep can state about itself. The number of shapes is
// fixed at the start, so the time left can be estimated after the first one.
struct SeedSweepTiming { QString stage; double elapsed=0,idle=0; std::optional<double> remaining; };
class SeedSweepRunner : public QObject {
public:
    explicit SeedSweepRunner(QObject *parent=nullptr);
    ~SeedSweepRunner();
    void start(const SeedSweepRequest &);
    void cancel();
    bool active() const;
    QVector<SeedSweepRecord> records() const;
    SeedSweepState::Phase phase() const;
    SeedSweepTiming timing() const;
    std::function<void(const SweepRow &)> rowAdded;
    std::function<void(const QString &,const QString &)> historyCommand;
    std::function<void(const QString &)> finished;
    // D-243: each private child's printed text, for the convergence monitor (seed name, text).
    std::function<void(const QString &,const QString &)> childOutput;
private:
    struct Impl;
    std::unique_ptr<Impl> impl;
};
}
