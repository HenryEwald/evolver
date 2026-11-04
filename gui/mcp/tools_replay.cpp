#include "tools_replay.h"
#include "sessions.h"
#include "jobs.h"
#include "runstore.h"
#include "schema.h"
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QProcess>
#include <QRegularExpression>
#include <cmath>
#include <limits>
namespace Mcp {
QString replayVerdict(const QByteArray &output,const QString &expected)
{
    const QRegularExpression marker("(?:^|\\n)[^\\r\\n]*?EVOLVER_REPLAY_ENERGY\\s+([+-]?(?:[0-9]+(?:\\.[0-9]*)?|\\.[0-9]+)(?:[eE][+-]?[0-9]+)?)[^\\S\\r\\n]*(?=\\r?\\n|$)");
    auto matches=marker.globalMatch(QString::fromUtf8(output)); QString value;
    while(matches.hasNext()) value=matches.next().captured(1);
    bool a=false,b=false; const double x=value.toDouble(&a),y=expected.toDouble(&b);
    if(!a || !b || !std::isfinite(x) || !std::isfinite(y)) return "error missing or non-finite replay energy";
    const double relative=std::abs(x-y)/std::max(std::abs(y),1e-30);
    return relative<=1e-12?"pass":"fail "+QString::number(relative,'g',17);
}
namespace {
ToolResult failure(const QString &why) { return {{{"error",why},{"needs_confirmation",why=="over_budget"},{"kind",why}},why,{},true}; }
}
void registerReplayTools(ToolRegistry &tools,SessionManager &sessions,EnginePool &pool,JobManager &jobs,const QString &cli)
{
    ToolSpec spec; spec.name="replay_cli"; spec.title="Replay CLI"; spec.toolset="jobs";
    spec.description="Replay a recorded owned run in a fresh CLI and record energy agreement at relative 1e-12.";
    spec.inputSchema=objectSchema({{"run",prop("string","Owned run id")}}, {"run"}); spec.outputSchema={{"type","object"}};
    spec.handler=[&sessions,&pool,&jobs,cli](const QJsonObject &a,ToolContext ctx,ToolReply reply) {
        const auto id=jobs.start("replay_cli",{},[&sessions,&pool,&jobs,cli,a](JobHandle &h) {
            auto store=std::make_shared<RunStore>(sessions.project); store->diskGb=sessions.policy.budget.diskGb;
            const QString run=a.value("run").toString(); auto status=store->readJson(run,"status.json");
            std::optional<RunRecord> record;
            for(const auto &r:store->query({},{},std::numeric_limits<int>::max())) if(r.id==run) { record=r; break; }
            if(!record || !status || status->value("kind")!="evolver-mcp-run" || status->value("id")!=run || status->value("status")!="ok" || status->value("replay")=="running") { h.fail("Unavailable, foreign or already replaying run"); return; }
            QString why;
            for(const auto &name:{"model.fe","run.cmd","results.json","transcript.txt"}) {
                const auto path=store->artifactPath(run,name),hash=store->artifactHash(run,name);
                if(!sessions.policy.canRead(path,&why) || hash.isEmpty() || hash!=status->value(QString(name)+"_sha256").toString()) { h.fail("Run evidence hash or policy mismatch"); return; }
            }
            QFile executable(cli); QCryptographicHash hash(QCryptographicHash::Sha256);
            if(!executable.open(QIODevice::ReadOnly) || !hash.addData(&executable)) { h.fail("CLI executable unavailable; use --cli"); return; }
            if(!pool.reserveProcess(&why)) { const auto r=failure(why); h.fail(r.summary,r.structured); return; }
            auto reserved=std::make_shared<bool>(true); QPointer<EnginePool> engines(&pool);
            auto release=[reserved,engines] { if(*reserved && engines) engines->releaseProcess(); *reserved=false; };
            QString folder; const auto work=store->create("replay_cli",&folder);
            if(work.isEmpty()) { release(); const auto r=failure(store->error()); h.fail(r.summary,r.structured); return; }
            auto refuse=[store,work,release,&h](const QString &error) {
                release(); auto s=store->readJson(work,"status.json");
                if(s) { (*s)["status"]="failed"; (*s)["elapsed_s"]=h.elapsedSeconds(); store->writeArtifact(work,"status.json",QJsonDocument(*s).toJson(),true); }
                h.fail(error);
            };
            for(const auto &name:{"model.fe","run.cmd"}) if(!store->copyArtifact(work,name,store->artifactPath(run,name)) || store->artifactHash(work,name)!=status->value(QString(name)+"_sha256").toString()) { refuse("Cannot freeze intact replay evidence"); return; }
            (*status)["replay"]="running";
            if(!store->writeArtifact(run,"status.json",QJsonDocument(*status).toJson(),true)) { refuse(store->error()); return; }
            store->markReplayLive(run);
            auto *process=new QProcess(&jobs); process->setWorkingDirectory(folder);
            QObject::connect(process,&QObject::destroyed,&pool,release);
            auto output=std::make_shared<QByteArray>(),errors=std::make_shared<QByteArray>();
            auto done=std::make_shared<bool>(false); QPointer<SessionManager> owner(&sessions); QPointer<JobManager> manager(&jobs);
            const auto cliHash=QString::fromLatin1(hash.result().toHex());
            auto finish=[store,record,work,process,output,errors,done,owner,manager,&h,cliHash,release](QString error) mutable {
                if(*done || !owner || !manager) return;
                *done=true;
                release();
                QString verdict=error.isEmpty()?replayVerdict(*output,record->energy):"error "+error;
                if(h.cancelled()) verdict="error cancelled";
                auto current=store->readJson(record->id,"status.json");
                if(!current || current->value("replay")!="running") { h.fail("Replay status changed or unavailable"); process->deleteLater(); return; }
                (*current)["replay"]=verdict; (*current)["replay_cli_sha256"]=cliHash;
                (*current)["elapsed_s"]=current->value("elapsed_s").toDouble()+h.elapsedSeconds();
                auto workStatus=store->readJson(work,"status.json"); QString why;
                if(workStatus) { (*workStatus)["status"]=verdict=="pass"?"ok":"failed"; (*workStatus)["elapsed_s"]=0; }
                record->replay=verdict;
                const bool saved=store->writeArtifact(work,"transcript.txt",*output+"\nSTDERR\n"+*errors) && workStatus && store->writeArtifact(work,"status.json",QJsonDocument(*workStatus).toJson(),true) && store->writeArtifact(record->id,"status.json",QJsonDocument(*current).toJson(),true) && store->append(*record,&why);
                if(!saved) h.fail(why.isEmpty()?store->error():why);
                else h.finish({{"run",record->id},{"replay",verdict},{"evidence",store->artifactPath(work,"transcript.txt")}});
                process->deleteLater();
            };
            auto drain=[process,output,errors] { *output+=process->readAllStandardOutput(); *errors+=process->readAllStandardError(); if(output->size()+errors->size()>1024*1024) process->kill(); };
            QObject::connect(process,&QProcess::readyReadStandardOutput,process,drain);
            QObject::connect(process,&QProcess::readyReadStandardError,process,drain);
            // Older producers (including existence points) have no energy marker.
            // Read it after the intact recorded command file, without changing it.
            QObject::connect(process,&QProcess::started,process,[process] { process->write("printf \"EVOLVER_REPLAY_ENERGY %21.17g\\n\", total_energy\nq\nq\n"); process->closeWriteChannel(); });
            QObject::connect(process,&QProcess::errorOccurred,process,[finish](QProcess::ProcessError e) mutable { if(e==QProcess::FailedToStart) finish("CLI failed to start"); });
            QObject::connect(process,qOverload<int,QProcess::ExitStatus>(&QProcess::finished),process,[finish,drain](int code,QProcess::ExitStatus state) mutable { drain(); finish(code==0 && state==QProcess::NormalExit?QString():"CLI exit "+QString::number(code)); });
            h.setCancelHandler([p=QPointer<QProcess>(process)] { if(p) p->kill(); });
            process->start(cli,{"-x","-f","run.cmd","model.fe"});
        });
        auto *watch=new QTimer(&jobs); watch->setInterval(20);
        QObject::connect(watch,&QTimer::timeout,&jobs,[&jobs,id,ctx,watch] { if(ctx.cancelled()) jobs.cancel(id); const auto r=jobs.status(id); if(!r || jobTerminal(r->state)) { watch->stop(); watch->deleteLater(); } }); watch->start();
        jobs.wait(id,15000,[reply](JobRecord r) { reply(jobTerminal(r.state)?ToolResult{r.result,"Replay "+r.state,{},r.state=="failed"}:ToolResult{jobJson(r,true),"Replay running; use job_wait",{},false}); });
    }; tools.add(spec);
}
}
