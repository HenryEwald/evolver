#include "unit.h"
#include "fluid/seedsweeprunner.h"
using namespace Fluid;
namespace {
SeedSweepState at(SeedSweepState::Phase phase)
{
    SeedSweepState s;
    if(phase==SeedSweepState::Idle)return s;
    s.start();
    if(phase==SeedSweepState::Generating)return s;
    s.generated(true);
    if(phase==SeedSweepState::Loading)return s;
    s.loaded(true);
    if(phase==SeedSweepState::Running)return s;
    s.boundary(s.token,true);
    if(phase==SeedSweepState::Draining)return s;
    s.end(s.token);
    if(phase==SeedSweepState::StoppingChild)return s;
    s.childExited(s.token,phase==SeedSweepState::Next);
    return s;
}
}
UNIT_SUITE(fluidSeedSweepState)
{
    using S=SeedSweepState;
    S s;u.check(!s.active()&&!s.cancel()&&!s.generated(true)&&!s.loaded(true),"idle guards");
    u.check(s.start()&&s.phase==S::Generating&&!s.start(),"one active runner only");
    const auto first=s.token;
    u.check(!s.end(first)&&!s.boundary(first,true)&&!s.childExited(first,true),"no running callbacks during generation");
    u.check(s.generated(true)&&s.phase==S::Loading&&!s.generated(true),"generation to loading once");
    u.check(s.loaded(true)&&s.phase==S::Running&&!s.loaded(true),"loading to running once");
    u.check(s.end(first)&&s.phase==S::Running&&!s.end(first),"END before boundary drains exactly once");
    u.check(s.boundary(first,true)&&s.phase==S::StoppingChild,"END plus boundary permits stopping child");
    u.check(!s.next(),"never next while previous child owned");
    u.check(s.childExited(first,true)&&s.phase==S::Next&&!s.childExited(first,true),"child exit permits Next exactly once");
    u.check(s.next()&&s.token!=first&&s.phase==S::Generating,"next run has distinct identity");
    s.generated(true);s.loaded(true);
    u.check(!s.end(first)&&!s.boundary(first,true)&&!s.fail(first)&&!s.childExited(first,true),"late callbacks cannot affect new seed");
    u.check(s.boundary(s.token,true)&&s.phase==S::Draining,"boundary before stdout waits for END");
    u.check(!s.boundary(s.token,true)&&s.end(s.token)&&s.phase==S::StoppingChild,"duplicate boundary ignored, drained END accepted");
    u.check(s.childExited(s.token,false)&&s.phase==S::Finished&&!s.active(),"last child completes run");
    u.check(!s.end(s.token)&&!s.cancel()&&!s.next(),"completed state ignores late callbacks");
    u.check(s.start()&&s.phase==S::Generating,"completed owner can explicitly restart with new identity");

    for(const auto phase:{S::Generating,S::Loading,S::Running,S::Draining,S::StoppingChild,S::Next}) {
        auto cancel=at(phase);const auto token=cancel.token;
        u.check(cancel.cancel()&&cancel.cancelled&&cancel.phase==S::StoppingChild,"Stop in phase "+QString::number(phase));
        u.check(!cancel.end(token)&&!cancel.boundary(token,true)&&!cancel.generated(true)&&!cancel.loaded(true),"Stop rejects late state advance "+QString::number(phase));
        u.check(cancel.childExited(token,true)&&cancel.phase==S::Finished&&!cancel.next(),"no next seed after Stop "+QString::number(phase));
        auto timeout=at(phase);
        u.check(timeout.fail(timeout.token)&&timeout.failed&&!timeout.cancelled&&timeout.phase==S::StoppingChild,"timeout failure in phase "+QString::number(phase));
        u.check(timeout.childExited(timeout.token,true)&&timeout.phase==S::Next&&timeout.next(),"failed seed can advance after teardown "+QString::number(phase));
    }
    auto badGenerate=at(S::Generating);
    u.check(badGenerate.generated(false)&&badGenerate.failed&&badGenerate.phase==S::StoppingChild,"bad generation requires cleanup before next");
    auto badLoad=at(S::Loading);
    u.check(badLoad.loaded(false)&&badLoad.failed&&badLoad.phase==S::StoppingChild,"bad load cannot execute sweep");
    auto badCommand=at(S::Running);
    u.check(badCommand.boundary(badCommand.token,false)&&badCommand.failed&&badCommand.phase==S::StoppingChild,"failed boundary never certifies completion");
    auto missingEnd=at(S::Draining);
    u.check(missingEnd.fail(missingEnd.token)&&!missingEnd.end(missingEnd.token),"drain timeout cannot become successful END");
    auto exit=at(S::Running);
    u.check(exit.childExited(exit.token,true)&&exit.failed&&exit.phase==S::Next,"unexpected child exit retains failure and permits next");
    auto cancelledTimeout=at(S::Draining);cancelledTimeout.fail(cancelledTimeout.token);cancelledTimeout.cancel();
    u.check(cancelledTimeout.childExited(cancelledTimeout.token,true)&&cancelledTimeout.phase==S::Finished,"Stop after timeout still prevents next");

    auto context=SeamRowContext{};context.runId="one";
    SeamRowCollector collector(context);collector.append("SWEEP_BEGIN_one\nSWEEP_END_other\n");
    u.check(!collector.hasEndMarker(),"foreign END never certifies owned drain");
    SeamRowCollector owned(context);owned.append("SWEEP_BEGIN_one\nSWEEP_END_one\nSWEEP_END_one\n");
    u.check(owned.hasEndMarker(),"matching END visible to lifecycle owner");
    u.check(SeedSweepRequest{}.timeoutMs==5400000,"per-seed default timeout remains90 minutes");
    auto document=FluidDesign::empty();auto sourceEdit=document;sourceEdit.userText="// source-only edit\n";
    u.check(document.sha256Hex()==sourceEdit.sha256Hex()&&!document.sameDocument(sourceEdit),
            "snapshot identity must include userText beyond JSON provenance hash");
    SeedSweepRequest snapshot;snapshot.design=sourceEdit;sourceEdit.userText="changed again";
    u.check(snapshot.design.userText=="// source-only edit\n","request owns immutable document copy across later edits");
}
