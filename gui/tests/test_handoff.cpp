// D-244: the combined "Apply and open Evolve" request resolves every
// asynchronous completion against its own identity (handoff.h).
#include "unit.h"
#include "handoff.h"

using namespace Handoff;

namespace {
EngineFacts facts(quint64 generation,int loadRecord,const QString &outcome,const QByteArray &hash=QByteArray("h1"))
{
    EngineFacts f;
    f.session=QStringLiteral("s1");
    f.generation=generation;
    f.ready=true;
    f.loadedPath=QStringLiteral("/tmp/drop.fe");
    f.modelLoadRecord=loadRecord;
    f.loadOutcome=outcome;
    f.loadedHash=hash;
    f.modelPresent=true;
    return f;
}
}

UNIT_SUITE(handoff)
{
    {
        Tracker t;
        const auto id=t.begin("Editor","/tmp/drop.fe","12",4,2,7);
        t.loadSent(id,"h1",9);
        auto f=facts(5,9,"ok");
        f.session="13";
        u.check(t.observe(f,7)==Outcome::Cancelled && !t.pending(),
                "replacement session cannot complete the previous Editor load at the same path");
    }
    {
        Tracker t;
        const auto id=t.begin("Design","/tmp/drop.fe","s1",4,2,7);
        u.check(id!=0 && t.pending() && t.currentPhase()==Phase::Validating,"a click starts one request");
        u.check(t.begin("Design","/tmp/drop.fe","s1",4,2,7)==0 && t.current().id==id,"a second click while it is pending submits nothing");
        u.check(t.observe(facts(4,2,"ok"),7)==Outcome::None,"validation in progress resolves nothing");
        u.check(t.loadSent(id,"h1",9) && t.currentPhase()==Phase::Loading,"the load is sent once");
        u.check(!t.loadSent(id,"h1",10),"the load cannot be sent twice");
        u.check(t.observe(facts(5,9,"sent"),7)==Outcome::None,"a load the engine has not started yet resolves nothing");
        u.check(t.observe(facts(4,9,"running"),7)==Outcome::None,"a running load resolves nothing");
        u.check(t.observe(facts(4,9,"ok"),7)==Outcome::None,"a finished load waits for its published generation");
        u.check(t.observe(facts(5,9,"ok"),7)==Outcome::Applied && !t.pending(),"the new generation of the same load and bytes shows Evolve");
        u.check(t.observe(facts(6,9,"ok"),7)==Outcome::None,"a later state after completion is stale and does nothing");
        u.check(!t.loadSent(id,"h1",11),"a stale load notice for a finished request is refused");
    }
    {
        Tracker t;
        const auto id=t.begin("Design","/tmp/drop.fe","s1",4,2,7);
        t.loadSent(id,"h1",9);
        u.check(t.observe(facts(5,9,"ok"),8)==Outcome::AppliedStay,"a workspace chosen during the load is honoured: applied, no switch");
    }
    {
        Tracker t;
        const auto id=t.begin("Design","/tmp/drop.fe","s1",4,2,7);
        t.loadSent(id,"h1",9);
        auto f=facts(5,9,"error");
        f.modelPresent=false;
        u.check(t.observe(f,7)==Outcome::Failed && t.reason().contains("No live model"),"a load error fails and says that no live model remains");
        u.check(t.last().id==id,"the failed request is reported as the last one");
    }
    {
        Tracker t;
        const auto id=t.begin("Design","/tmp/drop.fe","s1",4,2,7);
        u.check(t.fail(id+1,"wrong")==Outcome::None && t.pending(),"a failure for another request id is ignored");
        u.check(t.fail(id,"Preview rejected")==Outcome::Failed && t.reason()=="Preview rejected","validation refused: the request fails with its reason");
        u.check(t.begin("Design","/tmp/drop.fe","s1",4,2,7)!=0,"after a failure the next click starts a new request");
    }
    {
        Tracker t;
        const auto id=t.begin("Design","/tmp/drop.fe","s1",4,2,7);
        t.loadSent(id,"h1",9);
        u.check(t.observe(facts(5,10,"ok"),7)==Outcome::Superseded,"a later model load supersedes the request");
    }
    {
        Tracker t;
        t.begin("Design","/tmp/drop.fe","s1",4,2,7);
        u.check(t.observe(facts(5,3,"ok"),7)==Outcome::Superseded && !t.pending(),"a model opened during validation supersedes the request before its load");
    }
    {
        Tracker t;
        const auto id=t.begin("Editor","/tmp/drop.fe","s1",4,2,7);
        t.loadSent(id,"h1",9);
        auto f=facts(1,9,"ok");
        f.session="s2";
        u.check(t.observe(f,7)==Outcome::Cancelled,"a restarted engine cancels the request");
    }
    {
        Tracker t;
        const auto id=t.begin("Editor","/tmp/drop.fe","s1",4,2,7);
        t.loadSent(id,"h1",9);
        auto f=facts(4,9,"running");
        f.failed=true;
        u.check(t.observe(f,7)==Outcome::Cancelled,"an engine that ends cancels the request");
    }
    {
        Tracker t;
        t.begin("Design","/tmp/drop.fe","s1",4,2,7);
        u.check(t.cancel("Stopped")==Outcome::Cancelled && t.reason()=="Stopped" && !t.pending(),"Stop releases the pending request");
        u.check(t.cancel("again")==Outcome::None,"cancel without a request does nothing");
    }
    {
        Tracker t;
        const auto id=t.begin("Design","/tmp/drop.fe","s1",4,2,7);
        t.loadSent(id,"h1",9);
        u.check(t.observe(facts(5,9,"ok","h2"),7)==Outcome::Failed,"other bytes in the engine than the applied document fail the request");
    }
    {
        Tracker t;
        const auto id=t.begin("Design","/tmp/drop.fe","s1",4,2,7);
        t.loadSent(id,"h1",9);
        auto f=facts(5,9,"ok");
        f.modelPresent=false;
        u.check(t.observe(f,7)==Outcome::Failed && t.reason().contains("No live model"),"a load that leaves no model fails");
    }
}
