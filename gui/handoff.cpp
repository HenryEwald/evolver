// gui/handoff.cpp
// D-244: the combined "Apply and open Evolve" request (handoff.h).
#include "handoff.h"

namespace Handoff {

quint64 Tracker::begin(const QString &origin,const QString &path,const QString &session,
                       quint64 generation,int modelLoadRecord,int navigationEpoch)
{
    if(pending()) return 0;
    request=Request();
    request.id=nextId++;
    request.origin=origin;
    request.path=path;
    request.session=session;
    request.generationBefore=generation;
    request.modelLoadBefore=modelLoadRecord;
    request.navigationEpoch=navigationEpoch;
    phase=Phase::Validating;
    why.clear();
    return request.id;
}

bool Tracker::loadSent(quint64 id,const QByteArray &hash,int loadRecord)
{
    if(phase!=Phase::Validating || id!=request.id || loadRecord<0) return false;
    request.hash=hash;
    request.loadRecord=loadRecord;
    phase=Phase::Loading;
    return true;
}

Outcome Tracker::finish(Outcome outcome,const QString &reason)
{
    finished=request;
    why=reason;
    phase=Phase::Idle;
    request=Request();
    return outcome;
}

Outcome Tracker::fail(quint64 id,const QString &reason)
{
    if(!pending() || id!=request.id) return Outcome::None;
    return finish(Outcome::Failed,reason);
}

Outcome Tracker::cancel(const QString &reason)
{
    if(!pending()) return Outcome::None;
    return finish(Outcome::Cancelled,reason);
}

Outcome Tracker::observe(const EngineFacts &facts,int navigationEpoch)
{
    if(!pending()) return Outcome::None;
    if(facts.failed)
        return finish(Outcome::Cancelled,QStringLiteral("The engine stopped before the load finished."));
    if(facts.session!=request.session)
        return finish(Outcome::Cancelled,QStringLiteral("The engine restarted before the load finished."));
    if(phase==Phase::Validating) {
        // Another model was opened while this document was validated: that
        // newer load wins, and this request loads nothing.
        if(facts.modelLoadRecord!=request.modelLoadBefore)
            return finish(Outcome::Superseded,QStringLiteral("Another model was opened while the document was validated."));
        return Outcome::None;
    }
    if(facts.modelLoadRecord!=request.loadRecord) {
        if(facts.modelLoadRecord>request.loadRecord)
            return finish(Outcome::Superseded,QStringLiteral("Another model load replaced this one."));
        return Outcome::None;
    }
    // A history record reads "sent" until the engine starts it, then
    // "running", then its result.
    if(facts.loadOutcome.isEmpty() || facts.loadOutcome==QLatin1String("sent") ||
       facts.loadOutcome==QLatin1String("running"))
        return Outcome::None;
    if(facts.loadOutcome!=QLatin1String("ok")) {
        QString reason=QStringLiteral("The engine reported %1 for the load.").arg(facts.loadOutcome);
        if(!facts.modelPresent) reason+=QStringLiteral(" No live model.");
        return finish(Outcome::Failed,reason);
    }
    // The load finished; wait for the state it publishes.
    if(!facts.ready || facts.generation<=request.generationBefore)
        return Outcome::None;
    if(!facts.modelPresent)
        return finish(Outcome::Failed,QStringLiteral("The load finished without a model. No live model."));
    if(facts.loadedHash!=request.hash)
        return finish(Outcome::Failed,QStringLiteral("The engine holds other bytes than the applied document."));
    return finish(navigationEpoch==request.navigationEpoch?Outcome::Applied:Outcome::AppliedStay,QString());
}

} // namespace Handoff
