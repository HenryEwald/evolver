#include "unit.h"
#include "mcp/runstore.h"
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDateTime>
#include <QFile>
#include <QJsonDocument>
#include <QTemporaryDir>
UNIT_SUITE(mcpRunStore)
{
    using namespace Mcp; QTemporaryDir tmp; RunStore store(tmp.path()); QString folder,error;
    const auto first=store.create("solve",&folder),second=store.create("solve",&folder);
    u.check(!first.isEmpty() && first!=second && QFileInfo::exists(folder+"/status.json"),"unique run folders and queued status");
    u.check(!std::isfinite(store.recordedSeconds()),"unfinished run cannot silently reset a durable budget");
    const auto owner=store.readJson(first,"status.json")->value("owner").toObject();
    u.check(owner.value("pid").toInteger()==QCoreApplication::applicationPid() && owner.value("host")==QFileInfo(QCoreApplication::applicationFilePath()).fileName(),"new run records the owning host PID and executable");
    const QByteArray model="parameter v = 1\n",commands="printf \"EVOLVER_REPLAY_ENERGY %21.17g\\n\", total_energy\n";
    const QJsonObject params{{"v","1"}}; const auto key=RunStore::cacheKey(model,params,"build","fluid_solve");
    auto fixture=[&](const QString &id,const QString &target,const QString &kind,const QString &status) {
        RunRecord r; r.id=id; r.time="2026-10-20T12:00:00Z"; r.target=target; r.kind=kind; r.designSha256="design";
        r.paramsJson=QString::fromUtf8(QJsonDocument(params).toJson()); r.engineBuild="build"; r.schedule="fluid_solve"; r.coefficient="hydrostatic"; r.energy="1.2345678901234567"; r.status=status; r.replay="not_run";
        const QMap<QString,QByteArray> files{{"model.fe",model},{"run.cmd",commands},{"transcript.txt","engine output\n"},{"results.json","{\"energy\":\"1.2345678901234567\"}\n"}};
        QJsonObject meta{{"kind","evolver-mcp-run"},{"format_version",1},{"id",id},{"status",status},{"cache_key",key},{"elapsed_s",1.25}};
        for(auto it=files.begin();it!=files.end();++it) { u.check(store.writeArtifact(id,it.key(),it.value()),"new owned artifact"); meta[it.key()+"_sha256"]=QString::fromLatin1(QCryptographicHash::hash(it.value(),QCryptographicHash::Sha256).toHex()); }
        u.check(store.writeArtifact(id,"status.json",QJsonDocument(meta).toJson(),true) && store.append(r,&error),"status and ledger append"); return r;
    };
    const QString target="T, \"quoted\"\nsecond line";
    const auto a=fixture(first,target,"solve","ok"),b=fixture(second,"other","sweep","failed");
    RunStore reopened(tmp.path()); const auto all=reopened.query({},{},10);
    u.check(all.size()==2 && all[0].id==b.id && all[1].target==target && all[1].paramsJson==a.paramsJson,"RFC 4180 comma, quotes and multiline round trip; newest first");
    u.check(all[1].energy=="1.2345678901234567" && !all[1].converged,"full engine decimals and unknown convergence preserved");
    u.check(reopened.query(target,{},1).size()==1 && reopened.query({},"sweep",1)[0].id==second && reopened.query("missing",{},10).isEmpty() && reopened.query({},{},0).isEmpty(),"target/kind/last filters");
    const auto cached=reopened.findCached(key); u.check(cached && cached->id==first,"cache selects only intact successful run");
    for(const auto &miss:{RunStore::cacheKey("different",params,"build","fluid_solve"),RunStore::cacheKey(model,{{"v","2"}},"build","fluid_solve"),RunStore::cacheKey(model,params,"other","fluid_solve"),RunStore::cacheKey(model,params,"build","other")}) u.check(!reopened.findCached(miss),"cache validity axis miss");
    u.near(reopened.recordedSeconds(),2.5,0,"durable elapsed time includes successful and failed runs");
    u.check(!store.writeArtifact(first,"model.fe","overwrite") && store.error()=="overwrite","owned artifacts still require explicit replacement");
    u.check(store.artifactPath("../escape","model.fe").isEmpty() && store.artifactPath(first,"../escape").isEmpty(),"run and artifact traversal refused");
    u.check(store.writeArtifact(first,"results.json","{}",true) && !store.findCached(key),"modified result invalidates cached numerical evidence");
    auto changed=a; changed.status="failed"; u.check(store.append(changed,&error),"append revised run status");
    u.check(store.query({},{},10).size()==2 && store.query(target,{},1)[0].status=="failed" && !store.findCached(key),"latest failed record supersedes older successful entry");
    store.diskGb=0; u.check(!store.writeArtifact(first,"new.txt","x") && store.error()=="over_budget","disk budget enforced before new artifact");
    QFile ledger(QDir(tmp.path()).filePath("runs/ledger.csv")); ledger.open(QIODevice::ReadOnly); const auto bytes=ledger.readAll(); ledger.close();
    u.check(bytes.startsWith("run_id,time,target,kind,design_sha256,params,engine_build,schedule,coefficient,energy,converged,status,replay\r\n") && bytes.contains("\"T, \"\"quoted\"\"\nsecond line\""),"committed scaffold header and RFC quoting");
    ledger.open(QIODevice::WriteOnly|QIODevice::Truncate); ledger.write("bad header\n"); ledger.close();
    store.diskGb=2; u.check(!store.append(a,&error) && error.contains("ledger"),"malformed existing ledger is refused without repair");
    ledger.open(QIODevice::ReadOnly); u.check(ledger.readAll()=="bad header\n","failed append preserves malformed user bytes");
    ledger.close();

    QTemporaryDir live; RunStore active(live.path());
    const auto queued=active.create("solve",&folder),running=active.create("solve",&folder),terminal=active.create("solve",&folder),source=active.create("solve",&folder);
    auto set=[&](const QString &id,const QString &state,double seconds) {
        auto status=*active.readJson(id,"status.json"); status["status"]=state;
        if(seconds>=0) status["elapsed_s"]=seconds;
        u.check(active.writeArtifact(id,"status.json",QJsonDocument(status).toJson(),true),"prepare lifecycle status");
    };
    set(running,"running",60); set(terminal,"ok",2.5); set(source,"ok",3.25);
    auto replay=*active.readJson(source,"status.json"); replay["replay"]="running";
    u.check(active.writeArtifact(source,"status.json",QJsonDocument(replay).toJson(),true),"prepare running source replay");
    active.markReplayLive(source);
    auto statusBytes=[&](const QString &id) { QFile file(active.artifactPath(id,"status.json")); file.open(QIODevice::ReadOnly); return file.readAll(); };
    const auto completed=statusBytes(terminal);
    u.check(!std::isfinite(active.recordedSeconds()),"queued and running records block before shutdown marking");
    RunStore::markLiveRunsInterrupted();
    const auto pending=*active.readJson(queued,"status.json"),stopped=*active.readJson(running,"status.json"),replayed=*active.readJson(source,"status.json");
    u.check(pending.value("status")=="interrupted" && pending.value("elapsed_s").isDouble() && std::isfinite(pending.value("elapsed_s").toDouble()) && pending.value("elapsed_s").toDouble()>=0,"queued run gets finite measured shutdown time");
    u.check(stopped.value("status")=="interrupted" && stopped.value("elapsed_s").toDouble()>=60,"running run interruption keeps the larger recorded elapsed time");
    const auto interruption=stopped.value("interruption").toObject();
    u.check(interruption.value("basis")=="host_shutdown" && interruption.value("host_pid").toInteger()==QCoreApplication::applicationPid() && QDateTime::fromString(interruption.value("at").toString(),Qt::ISODateWithMs).isValid(),"interruption records UTC time, shutdown basis and host PID");
    u.check(statusBytes(terminal)==completed,"completed run remains byte identical");
    u.check(replayed.value("replay")=="interrupted" && replayed.value("elapsed_s")==replay.value("elapsed_s") && replayed.value("status")=="ok","interrupted source replay preserves solve status and elapsed time");
    u.check(std::isfinite(active.recordedSeconds()),"interrupted runs and replays permit finite durable accounting");
    u.near(active.recordedSeconds(),pending.value("elapsed_s").toDouble()+stopped.value("elapsed_s").toDouble()+5.75,0,"shutdown time is charged without changing recordedSeconds");
    const auto once=statusBytes(running); RunStore::markLiveRunsInterrupted();
    u.check(statusBytes(running)==once,"shutdown marking clears registry and is idempotent");
}
