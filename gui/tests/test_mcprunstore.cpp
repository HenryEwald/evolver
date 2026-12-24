#include "unit.h"
#include "junction.h"
#include "mcp/runstore.h"
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDateTime>
#include <QFile>
#include <QJsonDocument>
#include <QJsonArray>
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
    {
        // N5: a cache hit reports the run's current replay verdict, the frozen result stays unchanged.
        QTemporaryDir evidenceTmp; RunStore evidence(evidenceTmp.path()); QString evidenceFolder;
        const auto id=evidence.create("design_solve",&evidenceFolder);
        RunRecord row; row.id=id; row.time="2026-12-15T00:00:00Z"; row.kind="design_solve"; row.paramsJson="{}"; row.energy="1"; row.status="ok"; row.replay="not_run";
        const QByteArray frozen="{\"replay\":\"not_run\",\"energy\":\"1\"}\n";
        auto status=*evidence.readJson(id,"status.json"); status["status"]="ok"; status["replay"]="not_run";
        auto setStatus=[&](const QString &replay,const QString &cli) { status["replay"]=replay; if(cli.isEmpty()) status.remove("replay_cli_sha256"); else status["replay_cli_sha256"]=cli; return evidence.writeArtifact(id,"status.json",QJsonDocument(status).toJson(),true); };
        u.check(evidence.writeArtifact(id,"results.json",frozen) && setStatus("not_run",{}) && evidence.append(row,&error),"replay evidence fixture");
        auto latest=[&] { return evidence.query({},{},1).value(0); };
        auto e=evidence.replayEvidence(latest());
        u.check(e.value("replay")=="not_run" && !e.contains("replay_conflict"),"unverified run reports not_run");
        u.check(setStatus("pass","cli-hash"),"status records a later pass");
        e=evidence.replayEvidence(latest());
        u.check(e.value("replay")=="conflict" && e.value("replay_conflict").toObject().value("reason")=="ledger_incomplete" && e.value("replay_status")=="pass","status ahead of the ledger is an explicit incomplete write, not a pass");
        row.replay="pass"; u.check(evidence.append(row,&error),"ledger records the pass");
        e=evidence.replayEvidence(latest());
        u.check(e.value("replay")=="pass" && e.value("replay_cli_sha256")=="cli-hash" && !e.contains("replay_conflict"),"agreeing status and ledger project the latest verdict and CLI identity");
        u.check(*evidence.readJson(id,"results.json")==QJsonDocument::fromJson(frozen).object(),"historical result bytes unchanged");
        u.check(setStatus("running",{}) && evidence.replayEvidence(latest()).value("replay")=="running","a replay in progress is reported as running");
        u.check(setStatus("fail 0.001",{}),"status records a later failure");
        e=evidence.replayEvidence(latest());
        u.check(e.value("replay")=="conflict" && e.value("replay_conflict").toObject().value("reason")=="status_ledger_differ" && e.value("replay_conflict").toObject().value("ledger")=="pass","status and ledger verdicts that differ block the claim");
        RunRecord orphan=row; orphan.id="20261215-000000-99"; orphan.replay="pass";
        e=evidence.replayEvidence(orphan);
        u.check(e.value("replay")=="pass" && e.value("replay_source")=="ledger","a ledger row without a run folder keeps its own verdict");
        u.check(evidence.writeArtifact(id,"status.json","not json",true),"corrupt status");
        e=evidence.replayEvidence(latest());
        u.check(e.value("replay")=="unknown" && e.value("replay_conflict").toObject().value("reason")=="status_unreadable" && evidence.error().isEmpty(),"unreadable status is unknown and leaves the store diagnostic alone");
    }
    u.near(reopened.recordedSeconds(),2.5,0,"durable elapsed time includes successful and failed runs");
    {
        QTemporaryDir usageTmp; RunStore usage(usageTmp.path());
        u.near(usage.recordedSeconds(),0,0,"missing usage adds zero");
        u.check(usage.appendUsage("engine,\"command\"\nline","session",1.25,&error) && usage.appendUsage("action_run","session",2,&error),"usage appends RFC quoted rows");
        u.near(RunStore(usageTmp.path()).recordedSeconds(),3.25,0,"usage survives store restart");
        QFile file(QDir(usageTmp.path()).filePath("runs/usage.csv")); file.open(QIODevice::ReadOnly); const auto original=file.readAll(); file.close();
        u.check(original.contains("\"engine,\"\"command\"\"\nline\""),"usage quoting preserves commas quotes and newlines");
        usage.diskGb=0; u.check(!usage.appendUsage("tool","s",1,&error) && error=="over_budget","usage enforces disk budget"); usage.diskGb=2;
        for(const auto &bad:QList<QByteArray>{"bad header\n","time,tool,session,elapsed_s\r\nnow,tool,s,1\r\n","time,tool,session,elapsed_s\r\n2026-10-24T00:00:00.000Z,tool,s,-1\r\n","time,tool,session,elapsed_s\r\n\"unterminated"}) {
            file.open(QIODevice::WriteOnly|QIODevice::Truncate); file.write(bad); file.close();
            u.check(!std::isfinite(usage.recordedSeconds()) && usage.error()=="Invalid usage ledger","malformed usage conservatively blocks compute");
            u.check(!usage.appendUsage("tool","s",1,&error) && error=="Invalid usage ledger","append refuses malformed usage");
        }
    }
    u.check(store.appendUsage("results_get","s",0.5,&error),"usage beside run records");
    u.near(reopened.recordedSeconds(),3,0,"durable total combines runs and usage");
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

    QTemporaryDir recovery; RunStore repair(recovery.path());
    const auto start=QDateTime::fromString("2030-01-01T00:00:00.000Z",Qt::ISODateWithMs);
    RunRecovery request; request.reason="Observed host exit"; request.now=start.addSecs(60); request.endedBefore=start.addMSecs(30123);
    bool alive=true; request.alive=[&](qint64 pid) { u.check(pid==123,"recovery checks recorded owner"); return alive; };
    auto readBytes=[&](const QString &id,const QString &name) { QFile file(repair.artifactPath(id,name)); file.open(QIODevice::ReadOnly); return file.readAll(); };
    auto prepare=[&](const QString &id,bool owner=true,const QString &state="running",const QString &replayState="not_run") {
        QJsonObject meta{{"kind","evolver-mcp-run"},{"id",id},{"run_kind","solve"},{"time",start.toString(Qt::ISODateWithMs)},
            {"status",state},{"replay",replayState},{"target","R-test"},{"design_sha256","sha"},{"engine_build","engine"},{"schedule","fluid_solve"}};
        if(owner) meta["owner"]=QJsonObject{{"pid",123}};
        if(state=="ok") meta["elapsed_s"]=2.5;
        u.check(repair.writeArtifact(id,"status.json",QJsonDocument(meta).toJson()),"prepare recovery fixture");
        for(const auto &name:{"status.json","model.fe","run.cmd","transcript.txt","results.json"}) {
            if(QString(name)!="status.json") u.check(repair.writeArtifact(id,name,"untouched\n"),"prepare protected artifact");
            QFile file(repair.artifactPath(id,name));
            u.check(file.open(QIODevice::ReadWrite) && file.setFileTime(start.addSecs(5),QFileDevice::FileModificationTime),"fix fixture activity timestamp");
        }
        return readBytes(id,"status.json");
    };
    prepare("previous",true,"ok"); const double previous=repair.recordedSeconds();
    const auto original=prepare("dead");
    u.check(!repair.recoverInterrupted("dead",request,&error) && error=="Owning host 123 is still running","live owner refused");
    u.check(!QFileInfo::exists(repair.artifactPath("dead","status.original.json")),"refusal does not create backup");
    alive=false; request.evidence={"runs/dead/model.fe"};
    const auto recovered=repair.recoverInterrupted("dead",request,&error);
    u.check(recovered && error.isEmpty(),"dead owner recovers");
    const auto audit=recovered?recovered->value("recovery").toObject():QJsonObject();
    u.near(audit.value("charged_s").toDouble(-1),30.123,0,"dead owner charges millisecond upper bound");
    u.near(repair.recordedSeconds(),previous+30.123,0,"durable time equals previous finite total plus charge");
    u.check(audit.value("owner_check")=="recorded_owner_exited" && audit.value("end_basis")=="ended_before" && audit.value("activity").toArray().size()==5,"recovery provenance and complete run activity");
    const auto originalSha=QString::fromLatin1(QCryptographicHash::hash(original,QCryptographicHash::Sha256).toHex());
    u.check(readBytes("dead","status.original.json")==original && audit.value("original_status_sha256")==originalSha,"original status preserved byte for byte and hashed");
    const auto evidence=audit.value("evidence").toArray();
    const auto protectedSha=QString::fromLatin1(QCryptographicHash::hash("untouched\n",QCryptographicHash::Sha256).toHex());
    u.check(evidence.size()==1 && evidence[0].toObject().value("path")=="runs/dead/model.fe" && evidence[0].toObject().value("sha256")==protectedSha,"project evidence has path and SHA256");
    for(const auto &name:{"model.fe","run.cmd","transcript.txt","results.json"}) u.check(readBytes("dead",name)=="untouched\n","recovery preserves scientific artifacts");
    const auto recoveryRows=repair.query({},{},10);
    u.check(recoveryRows.size()==1 && recoveryRows[0].id=="dead" && recoveryRows[0].status=="interrupted" && recoveryRows[0].target=="R-test" && recoveryRows[0].kind=="solve" && recoveryRows[0].energy.isEmpty() && !recoveryRows[0].converged,"fallback ledger records interruption without result");
    u.check(!repair.recoverInterrupted("dead",request,&error) && readBytes("dead","status.original.json")==original,"second recovery refused with original backup intact");
    request.evidence.clear(); const auto legacy=prepare("legacy",false);
    u.check(!repair.recoverInterrupted("legacy",request,&error) && error.contains("--legacy-owner-exited"),"legacy owner requires explicit attestation");
    request.legacyOwnerExited=true; request.endedBefore={};
    const auto legacyRecovered=repair.recoverInterrupted("legacy",request,&error);
    u.check(legacyRecovered && legacyRecovered->value("elapsed_s")==60 && legacyRecovered->value("recovery").toObject().value("owner_check")=="legacy_owner_attested" && legacyRecovered->value("recovery").toObject().value("end_basis")=="recovery_time","attested legacy run charges through recovery time");
    u.check(readBytes("legacy","status.original.json")==legacy,"legacy status bytes preserved");
    prepare("bounds"); request.endedBefore=start.addSecs(4); request.activity={"runs/bounds/transcript.txt"};
    u.check(!repair.recoverInterrupted("bounds",request,&error) && error.startsWith("ended-before precedes recorded activity"),"end before file modification refused");
    request.endedBefore=start.addSecs(62);
    u.check(!repair.recoverInterrupted("bounds",request,&error) && error=="Invalid recovery interval","future upper bound refused");
    request.endedBefore=start.addSecs(-1);
    u.check(!repair.recoverInterrupted("bounds",request,&error) && error=="Invalid recovery interval","end before start refused");
    QFile extraActivity(QDir(recovery.path()).filePath("worker.txt"));
    u.check(extraActivity.open(QIODevice::ReadWrite) && extraActivity.write("worker activity")==15 && extraActivity.flush() && extraActivity.setFileTime(start.addSecs(40),QFileDevice::FileModificationTime),"prepare additional project activity"); extraActivity.close();
    request.endedBefore=start.addSecs(30); request.activity={"worker.txt"};
    u.check(!repair.recoverInterrupted("bounds",request,&error) && error.contains("worker.txt"),"additional activity sets the end lower bound");
    request.endedBefore=start.addSecs(30); request.activity={"../escape"};
    u.check(!repair.recoverInterrupted("bounds",request,&error) && error.contains("inside the project"),"activity escape refused");
    request.activity={"missing.txt"};
    u.check(!repair.recoverInterrupted("bounds",request,&error),"missing activity refused");
    request.activity.clear(); request.evidence={"../escape"};
    u.check(!repair.recoverInterrupted("bounds",request,&error),"evidence escape refused");
    request.evidence.clear(); request.reason=QString(1001,'x');
    u.check(!repair.recoverInterrupted("bounds",request,&error),"oversized reason refused");
    request.reason=" "; u.check(!repair.recoverInterrupted("bounds",request,&error),"blank reason refused"); request.reason="Observed exit";
    u.check(repair.writeArtifact("bounds","status.original.json","existing"),"prepare prior recovery attempt");
    u.check(!repair.recoverInterrupted("bounds",request,&error) && error=="Recovery already attempted for bounds" && readBytes("bounds","status.original.json")=="existing","existing backup is never replaced");
    prepare("replay",true,"ok","running");
    RunRecord oldRow; oldRow.id="replay"; oldRow.time="original ledger time"; oldRow.target="old target"; oldRow.kind="solve"; oldRow.paramsJson="{\"p\":1}"; oldRow.status="ok"; oldRow.energy="-0.98374198608388331"; oldRow.converged=true;
    u.check(repair.append(oldRow,&error),"prepare existing ledger row");
    const auto replayRecovered=repair.recoverInterrupted("replay",request,&error);
    u.check(replayRecovered && replayRecovered->value("status")=="ok" && replayRecovered->value("replay")=="interrupted" && replayRecovered->value("elapsed_s")==2.5 && replayRecovered->value("recovery").toObject().value("charged_s")==0,"replay-only recovery keeps solve time and charges zero");
    const auto latest=repair.query("old target",{},1);
    u.check(latest.size()==1 && latest[0].time==oldRow.time && latest[0].paramsJson==oldRow.paramsJson && latest[0].replay=="interrupted","recovery uses latest ledger provenance");
    u.check(latest.size()==1 && latest[0].status=="ok" && latest[0].energy==oldRow.energy && latest[0].converged,"replay-only recovery keeps the solve result for a later replay");
    {
        // N5 step 2: a replay names its own owner; recovery checks it, not the legacy attestation.
        prepare("replayOwned",false,"ok","running");
        auto owned=*repair.readJson("replayOwned","status.json"); owned["replay_owner"]=QJsonObject{{"pid",456}}; owned["replay_work"]="work-1";
        QFile ownedFile(repair.artifactPath("replayOwned","status.json"));
        u.check(repair.writeArtifact("replayOwned","status.json",QJsonDocument(owned).toJson(),true) && ownedFile.open(QIODevice::ReadWrite) && ownedFile.setFileTime(start.addSecs(5),QFileDevice::FileModificationTime),"prepare owned replay"); ownedFile.close();
        alive=true; request.alive=[&](qint64 pid) { u.check(pid==456,"recovery checks the replay owner"); return alive; };
        u.check(!repair.recoverInterrupted("replayOwned",request,&error) && error=="Owning host 456 is still running","live replay owner refused even with legacy attestation");
        alive=false;
        const auto ownedRecovered=repair.recoverInterrupted("replayOwned",request,&error);
        u.check(ownedRecovered && ownedRecovered->value("replay")=="interrupted" && ownedRecovered->value("recovery").toObject().value("owner_check")=="recorded_owner_exited" && !ownedRecovered->contains("replay_owner") && !ownedRecovered->contains("replay_work"),"exited replay owner recovers and its live registration is retired");
    }
    u.check(processAlive(QCoreApplication::applicationPid()),"real process check recognizes current host");
#ifdef Q_OS_WIN
    {
        // FIX-194: neither the runs folder nor one run may lead out of the project.
        QTemporaryDir area; const QDir dir(area.path());
        for(const auto &name:{"project/runs","outside","moved"}) dir.mkpath(name);
        const TestJunction run(dir.filePath("project/runs/linked"),dir.filePath("outside")),runs(dir.filePath("moved/runs"),dir.filePath("outside")),
            alias(dir.filePath("alias"),dir.filePath("project"));
        u.check(run.made() && runs.made() && alias.made(),"disposable junctions");
        RunStore linked(dir.filePath("project")),moved(dir.filePath("moved")),behind(dir.filePath("alias")); QString made;
        u.check(!linked.writeArtifact("linked","model.fe","x") && linked.artifactPath("linked","model.fe").isEmpty(),"run folder leading outside refused");
        u.check(moved.create("solve",&made).isEmpty() && !moved.error().isEmpty() && QDir(dir.filePath("outside")).isEmpty(),"runs folder leading outside refused");
        const auto id=behind.create("solve",&made);
        u.check(!id.isEmpty() && behind.writeArtifact(id,"model.fe","x") && QFileInfo::exists(dir.filePath("project/runs/"+id+"/model.fe")),"project behind a junction keeps its runs");
    }
#endif
}
