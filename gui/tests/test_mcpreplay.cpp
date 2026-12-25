#include "unit.h"
#include "mcp/tools_replay.h"
#include "mcp/enginepool.h"
#include "mcp/jobs.h"
#include "mcp/runstore.h"
#include <QFile>
#include <QJsonDocument>
#include <QTemporaryDir>
UNIT_SUITE(mcpReplay)
{
    using Mcp::replayVerdict;
    u.check(replayVerdict("Enter command: EVOLVER_REPLAY_ENERGY 1.2345678901234567\r\n","1.2345678901234567")=="pass","engine decimals compare at full precision");
    u.check(replayVerdict("EVOLVER_REPLAY_ENERGY 1.0000000000005\n","1")=="pass","fixed relative tolerance accepts close energy");
    u.check(replayVerdict("EVOLVER_REPLAY_ENERGY 1.000000000002\n","1").startsWith("fail "),"relative mismatch fails");
    u.check(replayVerdict("EVOLVER_REPLAY_ENERGY 1\nEVOLVER_REPLAY_ENERGY 2\n","2")=="pass","warm replay compares final marker");
    for(const auto &s:{"no marker","EVOLVER_REPLAY_ENERGY nan\n","printf \"EVOLVER_REPLAY_ENERGY %g\\n\",x\n"}) u.check(replayVerdict(s,"1").startsWith("error "),"missing or nonnumeric marker refused");
    u.check(replayVerdict("EVOLVER_REPLAY_ENERGY 0\n","0")=="pass","zero energy comparison");
    for(const auto *last:{"nan","-nan(ind)","inf","-INF","1.#QNAN0","1.#INF00"}) u.check(replayVerdict(QByteArray("EVOLVER_REPLAY_ENERGY 1\nEVOLVER_REPLAY_ENERGY ")+last+"\n","1").startsWith("error "),"non-finite final marker cannot fall back to an earlier finite marker");
    u.check(replayVerdict("EVOLVER_REPLAY_ENERGY nan\nEVOLVER_REPLAY_ENERGY 1\n","1")=="pass","warm replay with an earlier non-finite marker still compares the final one");
    Mcp::Policy policy; policy.budget.engines=1; Mcp::EnginePool pool(policy,[] { return new Mcp::HeadlessWorkspace; }); QString why;
    u.check(pool.reserveProcess(&why) && !pool.acquire(&why),"CLI reservation counts against shared engine budget");
    pool.releaseProcess(); auto *worker=pool.acquire(&why);
    u.check(worker && !pool.reserveProcess(&why),"engine worker excludes CLI beyond budget"); pool.release(worker);
    {
        // FIX-403: the first reply names the job and its state, and only a finished replay is a success.
        Mcp::JobRecord job; job.id="job-7"; job.kind="replay_cli";
        auto ended=[&](const QString &state,const QString &message,const QJsonObject &result) { job.state=state; job.message=message; job.result=result; return Mcp::replayReply(job); };
        const auto stopped=ended("cancelled","Cancelled",{});
        u.check(stopped.isError && stopped.structured.value("id")=="job-7" && stopped.structured.value("state")=="cancelled" && stopped.structured.value("error")=="Cancelled","FIX-403 a cancelled replay is an error with its id and state");
        const auto failed=ended("failed","CLI failed to start",{{"error","CLI failed to start"}});
        u.check(failed.isError && failed.structured.value("state")=="failed" && failed.summary.contains("CLI failed to start"),"FIX-403 a failed replay gives its reason");
        const auto done=ended("done",{},{{"run","r"},{"replay","pass"}});
        u.check(!done.isError && done.structured.value("replay")=="pass" && done.structured.value("id")=="job-7" && done.structured.value("state")=="done","FIX-403 a finished replay keeps its verdict");
        const auto running=ended("running",{},{});
        u.check(!running.isError && running.structured.value("state")=="running" && running.summary.contains("job_wait"),"FIX-403 a running replay points to job_wait");
    }
    {
        QJsonObject paths;
        const QString commands="// dump \"leave-comment\"\nprintf \"literal dump \\\"leave-string\\\"\";\n"
            "g 3; dump \"C:/source/end.dmp\";\nfluid_report() >>> \"C:/source/report.txt\"\n"
            "/* >>> \"leave-block\" */\nprintf \"next\" >> \"C:/source/report.txt\"\n";
        const auto isolated=Mcp::isolateReplayOutputs(commands,&paths);
        u.check(paths.size()==2 && isolated.contains("dump \"replay-output-0.dat\"") && isolated.count("\"replay-output-1.dat\"")==2,"dump and repeated redirects use isolated working files");
        u.check(isolated.startsWith(commands.left(commands.indexOf("g 3"))) && isolated.contains("/* >>> \"leave-block\" */"),"quoted strings and comments are unchanged");
        u.check(isolated.contains("g 3;") && !isolated.contains("C:/source/"),"numerical command retained and original output paths removed");
    }
    {
        QTemporaryDir tmp; Mcp::RunStore store(tmp.path()); QString folder; const auto run=store.create("replay_cli",&folder);
        Mcp::ReplayLog log(store,run); bool saved=log.error().isEmpty();
        for(int i=0;i<24;++i) saved&=log.append(QByteArray(65536,'x')+'\n');
        saved&=log.append("\nEVOLVER_REPLAY_ENER"); saved&=log.append("GY 1.2345678901234567\n");
        saved&=log.append("EVOLVER_REPLAY_ENERGY 9\n",true);
        u.check(saved && log.finish(),"verbose replay streams beyond the old1MiB limit");
        u.check(log.energyTail().size()<=65536 && replayVerdict(log.energyTail(),"1.2345678901234567")=="pass","bounded stdout tail retains a split final energy marker");
        u.check(replayVerdict(log.energyTail(),"2").startsWith("fail "),"verbose replay still rejects a numerical mismatch");
        QFile transcript(store.artifactPath(run,"transcript.txt")); transcript.open(QIODevice::ReadOnly); const auto bytes=transcript.readAll();
        u.check(bytes.size()>1024*1024 && bytes.endsWith("\nSTDERR\nEVOLVER_REPLAY_ENERGY 9\n"),"full stdout and stderr evidence retained without stderr overriding comparison"); transcript.close();
        store.writeArtifact(run,"warm-start.dmp","mesh");
        const QJsonObject hashes{{"warm-start.dmp",store.artifactHash(run,"warm-start.dmp")}};
        u.check(Mcp::verifyReplayArtifacts(store,run,hashes,&why),"intact additional frozen input accepted");
        u.check(!Mcp::verifyReplayArtifacts(store,run,{},&why,true)&&why.contains("regenerate"),"legacy warm fallback without frozen inputs is refused explicitly");
        store.writeArtifact(run,"model.fe","mesh");store.writeArtifact(run,"cold-model.fe","cold");store.writeArtifact(run,"cold-run.cmd","g 5;");
        QJsonObject warmHashes=hashes;
        for(const auto &name:{"cold-model.fe","cold-run.cmd"}) warmHashes[name]=store.artifactHash(run,name);
        u.check(Mcp::verifyReplayArtifacts(store,run,warmHashes,&why,true),"complete warm-start provenance matches the frozen replay model");
        store.writeArtifact(run,"model.fe","different start",true);
        u.check(!Mcp::verifyReplayArtifacts(store,run,warmHashes,&why,true),"warm model cannot differ from the frozen accepted starting mesh");
        store.writeArtifact(run,"warm-start.dmp","changed",true);
        u.check(!Mcp::verifyReplayArtifacts(store,run,hashes,&why),"changed frozen input rejected before replay");
        QFile::remove(store.artifactPath(run,"warm-start.dmp"));
        u.check(!Mcp::verifyReplayArtifacts(store,run,hashes,&why),"missing frozen input rejected before replay");
        const auto limited=store.create("replay_cli",&folder); Mcp::ReplayLog bounded(store,limited); store.diskGb=0;
        u.check(!bounded.append(QByteArray(65536,'x')) && bounded.error()=="over_budget","streaming refuses the fixed disk limit explicitly");
    }
}
