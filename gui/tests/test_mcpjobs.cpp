#include "unit.h"
#include "mcp/jobs.h"
#include "mcp/schema.h"
#include <QCoreApplication>
#include <QEventLoop>
#include <stdexcept>
UNIT_SUITE(mcpJobs)
{
    using namespace Mcp; JobManager jobs;
    {
        JobManager parallel;
        const auto id=parallel.start("engine time",{},[](JobHandle &h) { h.engineSeconds=[] { return 100.; }; h.finish({}); });
        QCoreApplication::processEvents();
        u.check(parallel.status(id)->state=="done","engine charge fixture finishes");
        u.near(parallel.runtimeSeconds(),100,0,"engine seconds replace wall time after completion");
    }
    {
        JobManager shared;
        shared.hourBudget=10./3600;
        shared.previousSeconds=1;
        JobHandle *first=nullptr,*second=nullptr;
        const auto one=shared.start("sweep_run",{},[&](JobHandle &h) { first=&h; h.engineSeconds=[] { return 2.; }; });
        shared.start("sweep_run",{},[&](JobHandle &h) { second=&h; h.engineSeconds=[] { return 0.; }; });
        u.near(shared.sweepBalance(),9,1e-12,"queued sweeps hold no shutdown margin");
        QCoreApplication::processEvents();
        u.check(first && second,"both sweep jobs started");
        if(first && second) {
            u.near(shared.sweepBalance(),6,1e-12,"two reserves include an idle restart");
            int open=4; second->shutdownEngines=[&open] { return open; };
            u.near(shared.sweepBalance(),4.5,1e-12,"every engine of a parallel sweep holds shutdown time");
            open=0;
            shared.cancel(one);
            u.near(shared.sweepBalance(),6,1e-12,"Stop holds margin through cleanup");
            first->finish({});
            u.near(shared.sweepBalance(),6.5,1e-12,"terminal sweep releases only its margin");
            second->finish({});
            u.near(shared.sweepBalance(),7,1e-12,"settled charges survive both jobs");
            u.near(shared.runtimeSeconds(),3,1e-12,"shutdown reserves never become charges");
        }
    }
    auto pump=[](auto predicate,int limit=1000) { QElapsedTimer clock; clock.start(); while(!predicate() && clock.elapsed()<limit) QCoreApplication::processEvents(QEventLoop::AllEvents,5); return predicate(); };
    const auto id=jobs.start("sync","s1",[](JobHandle &h) { h.setProgress(1,3,"boundary"); h.setProgress(4,3,"invalid"); h.finish({{"answer",42}}); h.fail("late"); });
    u.check(jobs.status(id)->state=="queued" && !jobs.status(id)->started.isValid(),"body queued without blocking start");
    JobRecord completed; int replies=0; jobs.wait(id,100,[&](JobRecord r) { completed=r; ++replies; });
    u.check(pump([&] { return replies>0; }),"synchronous body completion wakes waiter");
    u.check(replies==1 && completed.state=="done" && completed.result.value("answer")==42 && completed.progress==1 && completed.total==3,"done result, valid progress and late completion ignored");
    u.check(completed.started.isValid() && completed.finished.isValid() && jobs.runtimeSeconds()>=0,"timestamps and monotonic runtime");
    QString why; u.check(validateArgs(jobSchema(),jobJson(completed,true),&why),"record output schema");
    bool immediate=false; jobs.wait(id,20000,[&](JobRecord r) { immediate=r.state=="done"; }); u.check(immediate,"completed wait returns immediately");
    JobHandle *pending=nullptr; const auto waiting=jobs.start("async","s1",[&](JobHandle &h) { pending=&h; });
    u.check(pump([&] { return pending!=nullptr; }) && jobs.status(waiting)->state=="running","asynchronous body remains running");
    int timeouts=0; jobs.wait(waiting,3,[&](JobRecord r) { ++timeouts; u.check(r.state=="running","wait timeout returns current state without cancelling work"); });
    u.check(pump([&] { return timeouts>0; }),"bounded timer wakes waiter"); pending->finish({{"done",true}});
    u.check(timeouts==1 && jobs.status(waiting)->state=="done","timed-out waiter is removed and never called twice");
    bool ran=false; const auto queued=jobs.start("queued","s1",[&](JobHandle &) { ran=true; });
    u.check(jobs.cancel(queued) && jobs.status(queued)->state=="cancelled","queued cancellation is terminal");
    QCoreApplication::processEvents(); u.check(!ran && jobs.cancel(queued),"cancelled queued body never executes; cancellation idempotent");
    int cancellations=0; JobHandle *active=nullptr;
    const auto running=jobs.start("running","s1",[&](JobHandle &h) { active=&h; h.setCancelHandler([&] { ++cancellations; QTimer::singleShot(0,&jobs,[&] { active->finish({}); }); }); });
    u.check(pump([&] { return active!=nullptr; }),"running fixture started");
    u.check(jobs.cancel(running) && jobs.status(running)->state=="running" && cancellations==1,"running cancel waits for cleanup acknowledgement");
    u.check(jobs.cancel(running) && cancellations==1,"running cancel hook runs once");
    u.check(pump([&] { return jobs.status(running)->state=="cancelled"; }),"cleanup acknowledgement finishes cancellation");
    u.check(active->cancelled() && jobs.status(running)->finished.isValid(),"cancel request and completion retained");
    const auto partial=jobs.start("partial","s1",[](JobHandle &h) { h.finish({{"partial",true},{"rows",2}}); });
    const auto failed=jobs.start("failed","s1",[](JobHandle &h) { h.fail("actual diagnostic"); });
    const auto exception=jobs.start("exception","s1",[](JobHandle &) { throw std::runtime_error("body exception"); });
    u.check(pump([&] { return jobTerminal(jobs.status(exception)->state); }),"terminal fixtures complete");
    u.check(jobs.status(partial)->state=="partial" && jobs.status(failed)->state=="failed" && jobs.status(failed)->result.value("error")=="actual diagnostic","partial and failed states preserve evidence");
    u.check(jobs.status(exception)->result.value("error")=="body exception","body exception recorded");
    const auto confirmation=jobs.start("confirmation","s1",[](JobHandle &h) { h.fail("disk budget",{{"needs_confirmation",true},{"kind","over_budget"}}); });
    pump([&] { return jobTerminal(jobs.status(confirmation)->state); });
    const auto confirmationJson=jobJson(*jobs.status(confirmation),true);
    u.check(confirmationJson.value("needs_confirmation").toBool() && confirmationJson.value("confirmation_kind")=="over_budget","nested tool failure preserves confirmation for job clients");
    bool unknown=false; jobs.wait("unknown",1,[&](JobRecord r) { unknown=r.state=="failed"; });
    u.check(unknown && !jobs.status("unknown") && !jobs.cancel("unknown") && !jobs.cancel(id),"unknown and terminal cancellation are explicit");
    {
        // B5: stage, elapsed time and last progress; an estimate only for a
        // schedule of known length, and never after Stop.
        JobManager timed; JobHandle *h=nullptr; qint64 bytes=0;
        const auto live=timed.start("timed",{},[&](JobHandle &job) { h=&job; job.watchOutput([&] { return bytes; }); });
        u.check(pump([&] { return h!=nullptr; }),"timed fixture started");
        auto wait=[&](int ms) { QElapsedTimer c; c.start(); pump([&] { return c.elapsed()>=ms; },ms+500); };
        h->setProgress(3,0,"3 points recorded, limit 200"); h->setStage("solving"); wait(60);
        auto r=*timed.status(live);
        u.check(r.total==0 && !r.remaining && r.idle>=0.05 && r.elapsed>=r.idle && jobTiming(r).contains("Stage: solving") && !jobTiming(r).contains("left") && !jobTiming(r).contains('%'),"adaptive job: stage and times, no total, estimate or percentage");
        h->setProgress(3,0,"3 points recorded, limit 200"); u.check(timed.status(live)->idle>=0.05,"a repeated report is not progress");
        bytes=9; u.check(pump([&] { return timed.status(live)->idle<0.04; },1500),"engine output is progress");
        h->setProgress(3,0,"probe",0.5); u.check(timed.status(live)->idle<=0.5,"a reported idle time never moves progress back");
        h->setSchedule(0,4); u.check(!timed.status(live)->remaining,"no estimate before the first unit finishes");
        wait(50); h->setSchedule(1,3); r=*timed.status(live);
        u.check(r.remaining && *r.remaining>2*r.elapsed*0.9 && *r.remaining<=3*r.elapsed,"bounded schedule: estimate from the finished units");
        h->setSchedule(1,1); wait(int(r.elapsed*1000)+60); u.check(!timed.status(live)->remaining,"an overdue last unit has no estimate");
        h->setSchedule(2,2); u.check(timed.status(live)->remaining.has_value(),"estimate returns with the next finished unit");
        h->holdProgress(1,3,"1 of 3 cases"); h->setProgress(7,0,"attempt solving"); r=*timed.status(live);
        u.check(r.progress==1 && r.total==3 && r.message=="1 of 3 cases\nattempt solving","an adaptive step keeps the outer count");
        timed.cancel(live); h->setProgress(2,3,"solving"); r=*timed.status(live);
        u.check(r.state=="running" && r.message=="Cancellation requested" && !r.remaining,"Stop keeps its notice and ends the estimate");
        h->finish({}); h->setStage("late"); h->setProgress(3,3,"late"); r=*timed.status(live); wait(30);
        u.check(r.state=="cancelled" && r.message=="Cancelled" && r.progress==2 && timed.status(live)->elapsed==r.elapsed && !jobTiming(r).contains("progress"),"a cancelled job stays cancelled with its final time");
        JobHandle *part=nullptr; const auto partial=timed.start("part",{},[&](JobHandle &job) { part=&job; });
        pump([&] { return part!=nullptr; }); timed.cancel(partial); part->finish({{"partial",true}});
        u.check(timed.status(partial)->state=="partial" && timed.status(partial)->message.startsWith("Cancelled"),"a stopped partial job says it was cancelled");
        u.check(durationText(59.4)=="59 s" && durationText(61)=="1 min 1 s" && durationText(3700)=="1 h 1 min","durations");
    }
    ToolRegistry tools; registerJobTools(tools,jobs);
    auto call=[&](const QString &name,QJsonObject args) { ToolResult r; bool done=false; tools.find(name)->handler(args,{},[&](const ToolResult &value) { r=value; done=true; }); u.check(done,"immediate job tool response"); if(!r.isError) u.check(validateArgs(tools.find(name)->outputSchema,r.structured,&why),"tool output schema"); return r; };
    auto r=call("job_result",{{"id",id}}); u.check(r.structured.value("ready").toBool() && r.structured.value("result").toObject().value("answer")==42,"job_result retains structured output");
    u.check(call("job_wait",{{"id",id},{"timeout_s",21}}).isError,"wait refuses over twenty seconds");
    u.check(call("job_status",{{"id","missing"}}).isError,"unknown job tool refuses");
    u.check(!call("job_cancel",{{"id",queued}}).isError,"job cancel tool is idempotent");
    JobManager exhausted; exhausted.hourBudget=0; bool overRan=false;
    const auto over=exhausted.start("budget","s1",[&](JobHandle &) { overRan=true; });
    u.check(pump([&] { return jobTerminal(exhausted.status(over)->state); }) && !overRan && exhausted.status(over)->result.value("needs_confirmation").toBool(),"exhausted project budget asks before work");
    JobManager limited; limited.hourBudget=0.01/3600; int stopped=0;
    const auto timed=limited.start("budget","s1",[&](JobHandle &h) { h.setCancelHandler([&h,&stopped] { ++stopped; h.finish({{"partial",true}}); }); });
    u.check(pump([&] { return jobTerminal(limited.status(timed)->state); }),"running cumulative budget triggers cancellation");
    u.check(stopped==1 && limited.status(timed)->state=="partial" && limited.status(timed)->result.value("needs_confirmation").toBool(),"budget cleanup preserves partial work and confirmation requirement");
    bool destroyed=false,started=false;
    { JobManager owned; owned.start("owned","s1",[&](JobHandle &h) { started=true; h.setCancelHandler([&] { destroyed=true; }); }); pump([&] { return started; }); }
    u.check(destroyed,"manager destruction cancels active owned work");
    JobManager revoking; int revocations=0;
    const auto activeJob=revoking.start("owned","s1",[&](JobHandle &h) { h.setCancelHandler([&] { ++revocations; }); });
    u.check(pump([&] { return revoking.status(activeJob)->state=="running"; }),"revoke fixture started");
    const auto queuedJob=revoking.start("queued","s1",[](JobHandle &) {});
    u.check(revoking.current()==queuedJob,"current job is latest unfinished submission");
    revoking.cancel(revoking.current());
    u.check(revoking.current()==activeJob && revocations==0,"stopping latest job preserves older active work");
    revoking.cancelAll(); revoking.cancelAll();
    u.check(revocations==1 && revoking.status(queuedJob)->state=="cancelled","revoke cancels owned running and queued jobs once");
}
