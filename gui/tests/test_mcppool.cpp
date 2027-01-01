#include "unit.h"
#include "mcp/enginepool.h"
#include "mcp/sessions.h"
#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QPointer>
#include <QTemporaryDir>
#include <QTextStream>
UNIT_SUITE(mcpPool)
{
    Mcp::Policy policy; policy.budget.engines=1;
    int launched=0; Mcp::EnginePool pool(policy,[&] { ++launched; return new Mcp::HeadlessWorkspace; });
    QString why; auto *first=pool.acquire(&why);
    u.check(first && why.isEmpty() && pool.inUse()==1 && launched==1,"fake launcher acquired once");
    u.check(!pool.acquire(&why) && why=="budget: engines" && launched==1,"budget refuses before launch");
    pool.release(first); u.check(pool.inUse()==0,"release accounting");
    auto *second=pool.acquire(&why); u.check(second && launched==2,"reacquire after release");
    pool.release(second); pool.release(second); u.check(pool.inUse()==0,"duplicate release ignored");
    QPointer<Mcp::HeadlessWorkspace> released;
    {
        Mcp::EnginePool owner(policy,[] { return new Mcp::HeadlessWorkspace; });
        released=owner.acquire(&why); owner.release(released);
    }
    u.check(released.isNull(),"pool destruction owns released objects awaiting deferred deletion");
}

// FIX-464: an engine that never started has no exit to wait for.
UNIT_SUITE(mcpPoolLaunchFailure)
{
    QTemporaryDir tmp; Mcp::Policy policy; policy.addRoot(tmp.path(),true); policy.budget.engines=1;
    const auto closes=[&](const QString &engine,const QString &what) {
        Mcp::EnginePool pool(engine,tmp.path(),policy); QString why; auto *worker=pool.acquire(&why);
        u.check(worker,what+": the worker is created: "+why); if(!worker) return;
        const auto until=[](auto condition) {
            QElapsedTimer clock; clock.start();
            while(!condition() && clock.elapsed()<8000) QCoreApplication::processEvents(QEventLoop::AllEvents,5);
            return condition();
        };
        u.check(until([&] { return !worker->error().isEmpty(); }),what+": the worker reports the failure");
        bool closed=false; pool.release(worker,[&] { closed=true; });
        u.check(until([&] { return closed; }) && pool.inUse()==0 && !pool.settling(),what+": the worker closes and frees its slot");
    };
    closes(tmp.filePath("missing-engine.exe"),"missing engine");
    QFile broken(tmp.filePath("broken-engine.exe")); u.check(broken.open(QIODevice::WriteOnly) && broken.write("not a program")>0,"unstartable engine written"); broken.close();
    closes(broken.fileName(),"unstartable engine");
    // FIX-474: the timing that failed now and then, forced. The event loop runs
    // inside the launch, long enough for the workspace's timer.
    Mcp::HeadlessWorkspace::duringLaunch=[] {
        QElapsedTimer clock; clock.start();
        while(clock.elapsed()<100) QCoreApplication::processEvents(QEventLoop::AllEvents,5);
    };
    closes(broken.fileName(),"unstartable engine with events during the launch");
    Mcp::HeadlessWorkspace::duringLaunch=nullptr;
}

// FIX-407: the slot of a closed session, on the real engine with a budget of one.
UNIT_SUITE(mcpSessionSlot)
{
    QString engine;
    QDir up(QCoreApplication::applicationDirPath());
    do {
        for(const char *name:{"bin/evolver-engine.exe","bin/evolver-engine"}) if(engine.isEmpty() && QFile::exists(up.filePath(name))) engine=up.filePath(name);
    } while(engine.isEmpty() && up.cdUp());
    if(engine.isEmpty()) { QTextStream(stdout)<<"NOT RUN mcpSessionSlot: no bin/evolver-engine above this program\n"; return; }
    QTemporaryDir tmp; Mcp::Policy policy; policy.addRoot(tmp.path(),true); policy.budget.engines=1;
    Mcp::EnginePool pool(engine,tmp.path(),policy); Mcp::SessionManager sessions(pool,policy,tmp.path());
    Mcp::ToolRegistry tools; Mcp::registerSessionTools(tools,sessions);
    auto call=[&](const char *tool,const QJsonObject &args) {
        bool done=false; Mcp::ToolResult result; Mcp::ToolContext ctx; ctx.cancelled=[] { return false; };
        tools.find(tool)->handler(args,ctx,[&](const Mcp::ToolResult &r) { result=r; done=true; });
        QElapsedTimer clock; clock.start();
        while(!done && clock.elapsed()<20000) QCoreApplication::processEvents(QEventLoop::AllEvents,5);
        u.check(done,QString(tool)+" answers"); return result;
    };
    auto opened=call("session_open",{});
    u.check(!opened.isError,"the first session opens: "+opened.summary);
    const auto refused=call("session_open",{});
    u.check(refused.isError && refused.summary=="budget: engines","a second session is refused at once while the first is in use: "+refused.summary);
    const auto closed=call("session_close",{{"session",opened.structured.value("session")}});
    u.check(!closed.isError && closed.structured.value("closed")==true && !pool.settling() && pool.available()==1,"session_close answers when the slot is free");
    opened=call("session_open",{});
    u.check(!opened.isError,"session_open right after session_close: "+opened.summary);
    // A job closes its workers without waiting.
    u.check(sessions.close(opened.structured.value("session").toString()) && pool.settling(),"a closed worker still holds its slot");
    opened=call("session_open",{});
    u.check(!opened.isError,"session_open waits for an engine that is closing: "+opened.summary);
    const auto unknown=call("session_close",{{"session","none"}});
    u.check(unknown.isError && unknown.structured.value("closed")==false,"an unknown session is refused");
    call("session_close",{{"session",opened.structured.value("session")}});
}
