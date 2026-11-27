#pragma once
// D-244: the combined "Apply and open Evolve" request.
//
// Design's document strip and the Editor offer one action that applies the
// document through the existing Apply route (disposable-engine validation,
// then the live load through the shared dispatcher) and shows Evolve once
// that exact load has produced a new engine generation. The tracker below is
// the pure decision logic: it holds one request at a time and resolves every
// asynchronous completion against the request's identity (request id, engine
// session, generation before the load, the load's history record, the
// document hash), so a failed, cancelled, superseded or stale completion can
// never switch the user to Evolve.
#include <QByteArray>
#include <QString>

namespace Handoff {

enum class Phase { Idle, Validating, Loading };

enum class Outcome {
    None,        // nothing to report yet
    Applied,     // the load produced the document's generation: show Evolve
    AppliedStay, // applied, but the user chose another workspace meanwhile
    Failed,      // refused or failed; the draft is kept and reason() says why
    Cancelled,   // stopped, restarted or replaced before the load completed
    Superseded,  // another model load replaced the request's load
};

struct Request {
    quint64 id=0;
    QString origin;           // "Design" or "Editor"
    QString path;             // the file the load reads
    QString session;          // the engine instance the request started on
    quint64 generationBefore=0;
    int navigationEpoch=0;    // the user's workspace choices at the click
    int modelLoadBefore=-1;   // the load that made the live model at the click
    QByteArray hash;          // identity of the validated, written bytes
    int loadRecord=-1;        // the command-history index of the load
};

// A published fact about the engine, read when it changes.
struct EngineFacts {
    QString session;
    quint64 generation=0;
    bool ready=false;
    bool failed=false;        // the engine process ended or failed
    QString loadedPath;       // the shell's record of the loaded file
    int modelLoadRecord=-1;   // the history index of the load that made it
    QString loadOutcome;      // that record's outcome ("ok", "error", ...)
    QByteArray loadedHash;    // the document hash the engine now holds
    bool modelPresent=false;
};

class Tracker {
public:
    // Starts a request. Returns 0, and changes nothing, while one is pending:
    // a second click submits nothing.
    quint64 begin(const QString &origin,const QString &path,const QString &session,
                  quint64 generation,int modelLoadRecord,int navigationEpoch);
    bool pending() const { return phase!=Phase::Idle; }
    Phase currentPhase() const { return phase; }
    const Request &current() const { return request; }
    // The validated bytes were written and their load was sent as history
    // record loadRecord. False for an unknown or finished request.
    bool loadSent(quint64 id,const QByteArray &hash,int loadRecord);
    // Validation refused, the write failed, or the load could not be sent.
    Outcome fail(quint64 id,const QString &reason);
    // Stop, a restart, closing the document or the user's cancel.
    Outcome cancel(const QString &reason);
    // A published engine state or a finished command. Resolves the pending
    // request at most once; later calls return None.
    Outcome observe(const EngineFacts &facts,int navigationEpoch);
    // Why the last request ended as it did (empty while pending).
    QString reason() const { return why; }
    // The request that last resolved, for the caller's message.
    const Request &last() const { return finished; }
private:
    Outcome finish(Outcome outcome,const QString &reason);
    Phase phase=Phase::Idle;
    Request request,finished;
    quint64 nextId=1;
    QString why;
};

} // namespace Handoff
