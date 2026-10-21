#include "unit.h"
#include "mcp/runstore.h"
#include <QCryptographicHash>
#include <QFile>
#include <QJsonDocument>
#include <QTemporaryDir>
UNIT_SUITE(mcpRunStore)
{
    using namespace Mcp; QTemporaryDir tmp; RunStore store(tmp.path()); QString folder,error;
    const auto first=store.create("solve",&folder),second=store.create("solve",&folder);
    u.check(!first.isEmpty() && first!=second && QFileInfo::exists(folder+"/status.json"),"unique run folders and queued status");
    u.check(!std::isfinite(store.recordedSeconds()),"unfinished run cannot silently reset a durable budget");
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
}
