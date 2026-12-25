#include "tools_replay.h"
#include "sessions.h"
#include "jobs.h"
#include "runstore.h"
#include "schema.h"
#include <QCoreApplication>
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
QString isolateReplayOutputs(const QString &commands,QJsonObject *paths)
{
    QString result; QMap<QString,QString> outputs;
    auto quotedEnd=[&](int start) { int end=start+1; while(end<commands.size()) { if(commands[end]=='\\') end+=2; else if(commands[end++]=='"') break; } return std::min(end,int(commands.size())); };
    for(int i=0;i<commands.size();) {
        if(commands.mid(i,2)=="//" || commands.mid(i,2)=="/*") {
            const bool block=commands.mid(i,2)=="/*"; int end=commands.indexOf(block?"*/":"\n",i+2);
            end=end<0?commands.size():end+(block?2:1); result+=commands.mid(i,end-i); i=end; continue;
        }
        if(commands[i]=='"') { const int end=quotedEnd(i); result+=commands.mid(i,end-i); i=end; continue; }
        int argument=-1;
        if(commands[i]=='>') { argument=i+1; while(argument<commands.size() && commands[argument]=='>') ++argument; }
        else if(commands.mid(i,4).compare("dump",Qt::CaseInsensitive)==0 && (i==0 || (!commands[i-1].isLetterOrNumber() && commands[i-1]!='_')) &&
                (i+4==commands.size() || commands[i+4].isSpace())) argument=i+4;
        if(argument>=0) {
            while(argument<commands.size() && commands[argument].isSpace()) ++argument;
            if(argument<commands.size() && commands[argument]=='"') {
                const int end=quotedEnd(argument); const auto original=commands.mid(argument,end-argument);
                if(!outputs.contains(original)) {
                    const auto name=QString("replay-output-%1.dat").arg(outputs.size()); outputs[original]=name;
                    if(paths) (*paths)[name]=original;
                }
                result+=commands.mid(i,argument-i)+'"'+outputs[original]+'"'; i=end; continue;
            }
        }
        result+=commands[i++];
    }
    return result;
}
bool verifyReplayArtifacts(RunStore &store,const QString &run,const QJsonObject &hashes,QString *why,bool warmStart)
{
    if(warmStart && (hashes.value("warm-start.dmp").toString().isEmpty() || hashes.value("warm-start.dmp").toString()!=store.artifactHash(run,"model.fe") ||
                    !hashes.contains("cold-model.fe") || !hashes.contains("cold-run.cmd"))) {
        if(why) *why="Warm fallback lacks a frozen replay start; regenerate the run";
        return false;
    }
    for(auto it=hashes.begin();it!=hashes.end();++it) {
        if(it.value().toString().isEmpty() || store.artifactHash(run,it.key())!=it.value().toString()) { if(why) *why="Run artifact hash or policy mismatch: "+it.key(); return false; }
    }
    return true;
}
ReplayLog::ReplayLog(RunStore &s,QString id):store(s),work(std::move(id))
{
    if(!store.writeArtifact(work,"transcript.txt",{}) || !store.writeArtifact(work,"stderr.txt",{})) diagnostic=store.error();
}
bool ReplayLog::flush(QByteArray &bytes,const QString &name)
{
    if(!diagnostic.isEmpty()) return false;
    if(!bytes.isEmpty() && !store.appendArtifact(work,name,bytes,1024*1024)) { diagnostic=store.error(); return false; }
    bytes.clear(); return true;
}
bool ReplayLog::append(const QByteArray &bytes,bool stderrStream)
{
    if(!diagnostic.isEmpty()) return false;
    if(!stderrStream) { tail+=bytes; if(tail.size()>65536) tail=tail.right(65536); }
    auto &buffer=stderrStream?errors:output; buffer+=bytes;
    return buffer.size()<65536 || flush(buffer,stderrStream?"stderr.txt":"transcript.txt");
}
bool ReplayLog::finish()
{
    if(!flush(output,"transcript.txt") || !flush(errors,"stderr.txt")) return false;
    QByteArray separator="\nSTDERR\n"; if(!flush(separator,"transcript.txt")) return false;
    QFile errorFile(store.artifactPath(work,"stderr.txt"));
    if(!errorFile.open(QIODevice::ReadOnly)) { diagnostic=errorFile.errorString(); return false; }
    while(!errorFile.atEnd()) { auto bytes=errorFile.read(65536); if(bytes.isEmpty() && errorFile.error()!=QFileDevice::NoError) { diagnostic=errorFile.errorString(); return false; } if(!flush(bytes,"transcript.txt")) return false; }
    return true;
}
QString replayVerdict(const QByteArray &output,const QString &expected)
{
    // The final marker decides. A later non-finite marker (nan, inf, -nan(ind),
    // 1.#QNAN) must not fall back to an earlier finite one (N5 step 3).
    const QRegularExpression marker("(?:^|\\n)[^\\r\\n]*?EVOLVER_REPLAY_ENERGY\\s+([+-]?(?:[0-9]+(?:\\.[0-9]*)?|\\.[0-9]+)(?:[eE][+-]?[0-9]+)?|[+-]?(?:nan(?:\\([^)\\r\\n]*\\))?|inf(?:inity)?|[0-9]\\.#[A-Za-z]+[0-9]*))[^\\S\\r\\n]*(?=\\r?\\n|$)",
                                    QRegularExpression::CaseInsensitiveOption);
    auto matches=marker.globalMatch(QString::fromUtf8(output)); QString value;
    while(matches.hasNext()) value=matches.next().captured(1);
    bool a=false,b=false; const double x=value.contains('#')?std::numeric_limits<double>::quiet_NaN():value.toDouble(&a),y=expected.toDouble(&b);
    if(!a || !b || !std::isfinite(x) || !std::isfinite(y)) return "error missing or non-finite replay energy";
    const double relative=std::abs(x-y)/std::max(std::abs(y),1e-30);
    return relative<=1e-12?"pass":"fail "+QString::number(relative,'g',17);
}
namespace {
ToolResult failure(const QString &why) { return {{{"error",why},{"needs_confirmation",why=="over_budget"},{"kind",why}},why,{},true}; }
}
// FIX-403: as for export_data (FIX-242), a replay that ends inside the first
// wait names its id and state, and one that was stopped is not a success.
ToolResult replayReply(const JobRecord &r)
{
    if(!jobTerminal(r.state)) return {jobJson(r,true),"Replay running; use job_wait",{},false};
    auto result=r.result; result["id"]=r.id; result["state"]=r.state;
    if(r.state=="done") return {result,"Replay done",{},false};
    if(!result.contains("error")) result["error"]=r.message;
    return {result,"Replay "+r.state+": "+result.value("error").toString(),{},true};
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
            const auto extraHashes=status->value("artifacts_sha256").toObject();
            const auto result=store->readJson(run,"results.json");
            if(!result || !verifyReplayArtifacts(*store,run,extraHashes,&why,result->value("start")==QJsonValue("warm_fallback"))) { h.fail(why.isEmpty()?store->error():why); return; }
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
            for(auto it=extraHashes.begin();it!=extraHashes.end();++it) {
                if(QStringList{"model.fe","run.cmd","results.json","transcript.txt","status.json"}.contains(it.key())) continue;
                if(!store->copyArtifact(work,it.key(),store->artifactPath(run,it.key())) || store->artifactHash(work,it.key())!=it.value().toString()) { refuse("Cannot freeze additional replay input"); return; }
            }
            QFile commandFile(store->artifactPath(work,"run.cmd"));
            if(!commandFile.open(QIODevice::ReadOnly) || commandFile.size()>32*1024*1024) { refuse("Cannot read frozen replay commands"); return; }
            QJsonObject paths; const auto commands=isolateReplayOutputs(QString::fromUtf8(commandFile.readAll()),&paths);
            if(!store->writeArtifact(work,"replay.cmd",commands.toUtf8()) || !store->writeArtifact(work,"replay-paths.json",QJsonDocument(paths).toJson())) { refuse(store->error()); return; }
            auto log=std::make_shared<ReplayLog>(*store,work);
            if(!log->error().isEmpty()) { refuse(log->error()); return; }
            // Name the replay attempt and its owner while it runs; completion clears both (N5 step 2).
            (*status)["replay"]="running"; (*status)["replay_work"]=work;
            (*status)["replay_owner"]=QJsonObject{{"pid",QCoreApplication::applicationPid()},{"host",QFileInfo(QCoreApplication::applicationFilePath()).fileName()}};
            if(!store->writeArtifact(run,"status.json",QJsonDocument(*status).toJson(),true)) { refuse(store->error()); return; }
            store->markReplayLive(run);
            auto *process=new QProcess(&jobs); process->setWorkingDirectory(folder);
            QObject::connect(process,&QObject::destroyed,&pool,release);
            auto done=std::make_shared<bool>(false); QPointer<SessionManager> owner(&sessions); QPointer<JobManager> manager(&jobs);
            const auto cliHash=QString::fromLatin1(hash.result().toHex());
            auto finish=[store,record,work,process,log,done,owner,manager,&h,cliHash,release](QString error) mutable {
                if(*done || !owner || !manager) return;
                *done=true;
                release();
                if(!log->finish()) error=log->error();
                QString verdict=error.isEmpty()?replayVerdict(log->energyTail(),record->energy):"error "+error;
                if(h.cancelled()) verdict="error cancelled";
                auto current=store->readJson(record->id,"status.json");
                if(!current || current->value("replay")!="running" || (current->contains("replay_work") && current->value("replay_work")!=work)) { h.fail("Replay status changed or unavailable"); process->deleteLater(); return; }
                current->remove("replay_work"); current->remove("replay_owner");
                (*current)["replay"]=verdict; (*current)["replay_cli_sha256"]=cliHash;
                (*current)["elapsed_s"]=current->value("elapsed_s").toDouble()+h.elapsedSeconds();
                auto workStatus=store->readJson(work,"status.json"); QString why;
                if(workStatus) { (*workStatus)["status"]=verdict=="pass"?"ok":"failed"; (*workStatus)["elapsed_s"]=0; (*workStatus)["replay.cmd_sha256"]=store->artifactHash(work,"replay.cmd"); }
                record->replay=verdict;
                const bool saved=workStatus && store->writeArtifact(work,"status.json",QJsonDocument(*workStatus).toJson(),true) && store->writeArtifact(record->id,"status.json",QJsonDocument(*current).toJson(),true) && store->append(*record,&why);
                if(!saved) h.fail(why.isEmpty()?store->error():why);
                else h.finish({{"run",record->id},{"replay",verdict},{"evidence",store->artifactPath(work,"transcript.txt")}});
                process->deleteLater();
            };
            auto drain=[process,log] {
                for(const auto channel:{QProcess::StandardOutput,QProcess::StandardError}) {
                    process->setReadChannel(channel);
                    while(process->bytesAvailable()>0) if(!log->append(process->read(65536),channel==QProcess::StandardError)) { process->kill(); return; }
                }
            };
            QObject::connect(process,&QProcess::readyReadStandardOutput,process,drain);
            QObject::connect(process,&QProcess::readyReadStandardError,process,drain);
            // Older producers (including existence points) have no energy marker.
            // Read it after the intact recorded command file, without changing it.
            QObject::connect(process,&QProcess::started,process,[process] { process->write("printf \"EVOLVER_REPLAY_ENERGY %21.17g\\n\", total_energy\nq\nq\n"); process->closeWriteChannel(); });
            QObject::connect(process,&QProcess::errorOccurred,process,[finish](QProcess::ProcessError e) mutable { if(e==QProcess::FailedToStart) finish("CLI failed to start"); });
            QObject::connect(process,qOverload<int,QProcess::ExitStatus>(&QProcess::finished),process,[finish,drain](int code,QProcess::ExitStatus state) mutable { drain(); finish(code==0 && state==QProcess::NormalExit?QString():"CLI exit "+QString::number(code)); });
            h.setCancelHandler([p=QPointer<QProcess>(process)] { if(p) p->kill(); });
            process->start(cli,{"-x","-f","replay.cmd","model.fe"});
        });
        // The request context reads as cancelled once the reply is sent (McpServer marks the call
        // finished). Watch it only until then, as design_solve does; a replay that outlasts the
        // 15 s reply keeps running for job_wait (FIX-142).
        auto *watch=new QTimer(&jobs); watch->setInterval(20);
        QObject::connect(watch,&QTimer::timeout,&jobs,[&jobs,id,ctx] { if(ctx.cancelled()) jobs.cancel(id); }); watch->start();
        jobs.wait(id,15000,[reply,watch](JobRecord r) { watch->stop(); watch->deleteLater(); reply(replayReply(r)); });
    }; tools.add(spec);
}
}
