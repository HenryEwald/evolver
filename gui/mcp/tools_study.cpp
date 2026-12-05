#include "tools_study.h"
#include "interactive.h"
#include "tools_core.h"
#include "sessions.h"
#include "schema.h"
#include "jobs.h"
#include "runstore.h"
#include "../actions.h"
#include "../fluid/datafiledoc.h"
#include "../fluid/results.h"
#include <QCryptographicHash>
#include <QDateTime>
#include <QDirIterator>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QSaveFile>
#include <QUuid>
#include <QUrl>
namespace Mcp {
namespace {
ToolResult failure(const QString &why) { return {{{"error",why}},why,{},true}; }
QJsonObject link(const QString &path,const QString &mime)
{ return {{"type","resource_link"},{"uri",QUrl::fromLocalFile(path).toString()},{"name",QFileInfo(path).fileName()},{"mimeType",mime}}; }
bool store(SessionManager &s,const QString &path,const QByteArray &bytes,bool overwrite,QString *why,const QString &budgetRoot={})
{
    if(!s.policy.canWrite(path,why)) return false;
    if(QFileInfo::exists(path) && !overwrite) { *why="overwrite"; return false; }
    qint64 used=0; QDirIterator files(budgetRoot.isEmpty()?s.project:budgetRoot,QDir::Files|QDir::Hidden|QDir::NoSymLinks,QDirIterator::Subdirectories);
    while(files.hasNext()) { files.next(); used+=files.fileInfo().size(); }
    if(double(used)+bytes.size()-(QFileInfo::exists(path)?QFileInfo(path).size():0)>s.policy.budget.diskGb*1024*1024*1024) { *why="over_budget"; return false; }
    if(!QDir().mkpath(QFileInfo(path).absolutePath())) { *why="Cannot create output directory"; return false; }
    if(overwrite) {
        QSaveFile file(path); if(file.open(QIODevice::WriteOnly) && file.write(bytes)==bytes.size() && file.commit()) return true;
    } else {
        QFile file(path);
        if(file.open(QIODevice::WriteOnly|QIODevice::NewOnly)) {
            if(file.write(bytes)==bytes.size() && file.flush()) return true;
            file.close(); file.remove();
        }
    }
    *why="Cannot write output file"; return false;
}
ToolResult fileFailure(const QString &why)
{
    if(why=="overwrite" || why=="over_budget") return {{{"needs_confirmation",true},{"kind",why}},"File operation requires confirmation",{},true};
    return failure(why);
}
QString uniquePath(SessionManager &s,const QString &leaf)
{ return QDir(s.project).filePath("runs/mcp-"+QUuid::createUuid().toString(QUuid::Id128)+"/"+leaf); }
struct Applied { Fluid::FluidDesign design; Fluid::GeneratedStudy study; qint64 generation=-1; QString file,datafileHash; };
using AppliedMap=QMap<QString,Applied>;
QJsonObject compactRun(QJsonObject result)
{
    result.remove("engine_state");
    for(const auto &key:{"energy","energy_constant","engine_energy"}) if(result.value(key).isString()) result[key]=compactNumber(result.value(key).toString(),false);
    for(const auto &key:{"bodies","walls","moments"}) { if(!result.contains(key)) continue; auto t=result.value(key).toObject(); QJsonArray rows;
        for(const auto &value:t.value("rows").toArray()) { auto row=value.toArray(); for(int i=1;i<row.size();++i) if(row[i].isString()) row[i]=compactNumber(row[i].toString(),false); rows.append(row); }
        t["rows"]=rows; result[key]=t;
    }
    if(result.contains("bond")) { auto bond=result.value("bond").toObject(); for(const auto &key:bond.keys()) if(bond.value(key).isString()) bond[key]=compactNumber(bond.value(key).toString(),false); result["bond"]=bond; } return result;
}
bool runInputs(const QJsonObject &state,QJsonObject *params,QString *commands,QString *why)
{
    if(state.value("detail_truncated").toBool()) { *why="Published parameter detail is truncated"; return false; }
    for(const auto &value:state.value("parameters").toArray()) { const auto p=value.toObject(); const auto name=p.value("name").toString();
        if(!QRegularExpression("^[A-Za-z_][A-Za-z0-9_]*$").match(name).hasMatch()) { *why="Unsupported published parameter name"; return false; }
        QString expression;
        if(p.value("type")==QJsonValue("string")) expression=Actions::quoteString(p.value("text").toString());
        else { bool ok=false; const auto text=p.value("value").toString(); const double number=text.toDouble(&ok); if(!ok || !std::isfinite(number)) { *why="Non-finite published parameter: "+name; return false; } expression=text; }
        (*params)[name]=p.value("type")==QJsonValue("string")?p.value("text"):p.value("value"); *commands+=name+" := "+expression+";\n";
    } return true;
}
// Publish all five required artifacts before indexing a successful run.
ToolResult recordRun(SessionManager &sessions,RunStore &runs,RunRecord record,const QString &key,const QString &transcript,const QJsonObject &state,ToolResult output,double elapsed)
{
    QString why; auto result=output.structured; QJsonArray artifacts; QJsonObject hashes;
    if(!transcript.isEmpty()) {
        if(!sessions.policy.canRead(transcript,&why) || !runs.copyArtifact(record.id,"transcript.txt",transcript)) return fileFailure(why.isEmpty()?runs.error():why);
    } else if(!runs.writeArtifact(record.id,"transcript.txt",{})) return fileFailure(runs.error());
    for(const auto &value:output.extraContent) { auto item=value.toObject(); const QUrl url(item.value("uri").toString()); const auto source=url.toLocalFile(),name=QFileInfo(source).fileName();
        if(!url.isLocalFile() || !sessions.policy.canRead(source,&why) || (name!="transcript.txt" && !runs.copyArtifact(record.id,name,source))) return fileFailure(why.isEmpty()?runs.error():why);
        item["uri"]=QUrl::fromLocalFile(runs.artifactPath(record.id,name)).toString(); artifacts.append(item); hashes[name]=runs.artifactHash(record.id,name);
    }
    record.energy=state.value("total_energy").toString(); record.status=output.structured.value("cancelled").toBool() || output.structured.value("outcome")==QJsonValue("cancelled")?"cancelled":output.isError?"failed":"ok";
    const bool convergenceKnown=result.value("converged").isBool() && result.value("convergence_known").toBool(true); record.converged=convergenceKnown && result.value("converged").toBool();
    record.coefficient=result.value("provenance").toObject().value("coefficient").toString();
    result["run_id"]=record.id; result["target"]=record.target; result["cached"]=false; result["engine_state"]=state;
    result["engine_energy"]=record.energy.isEmpty()?QJsonValue(QJsonValue::Null):QJsonValue(record.energy); result["engine_energy_unit"]="engine_energy"; result["converged"]=record.converged; result["convergence_known"]=convergenceKnown; result["replay"]="not_run"; result["artifacts"]=artifacts;
    const QJsonObject metaBase{{"kind","evolver-mcp-run"},{"format_version",1},{"id",record.id},{"time",record.time},{"run_kind",record.kind},{"status",record.status},{"cache_key",key},{"elapsed_s",elapsed},
        {"units",QJsonObject{{"energy","engine_energy"},{"elapsed_s","s"}}},{"artifacts_sha256",hashes},{"cacheable",!key.isEmpty()},
        {"target",record.target},{"design_sha256",record.designSha256},{"engine_build",record.engineBuild},{"schedule",record.schedule},{"replay",record.replay},{"converged",record.converged},{"convergence_known",convergenceKnown}};
    auto meta=metaBase;
    if(!runs.writeArtifact(record.id,"results.json",QJsonDocument(result).toJson())) return fileFailure(runs.error());
    for(const auto &name:{"model.fe","run.cmd","transcript.txt","results.json"}) { const auto hash=runs.artifactHash(record.id,name); if(hash.isEmpty()) return failure(runs.error()); meta[QString(name)+"_sha256"]=hash; }
    if(!output.isError && (meta.value("model.fe_sha256")!=result.value("provenance").toObject().value("datafile_sha256") || meta.value("run.cmd_sha256")!=result.value("provenance").toObject().value("commands_sha256"))) return failure("Recorded source or commands changed during the run");
    if(!runs.writeArtifact(record.id,"status.json",QJsonDocument(meta).toJson(),true) || !runs.append(record,&why)) return fileFailure(why.isEmpty()?runs.error():why);
    artifacts.append(link(runs.artifactPath(record.id,"results.json"),"application/json"));
    output.structured=compactRun(result); output.extraContent=artifacts; return output;
}
// Await a load at real engine boundaries without nesting the application's event loop.
void loaded(SessionManager &s,Workspace *workspace,ToolContext ctx,std::function<void(QString)> done)
{
    auto *timer=new QTimer(&s); timer->setInterval(20); QPointer<Workspace> w(workspace);
    QElapsedTimer elapsed; elapsed.start();
    QObject::connect(timer,&QTimer::timeout,&s,[timer,w,ctx,done,elapsed] {
        QString why;
        if(!w) why="Session closed";
        else if(ctx.cancelled()) { w->cancel(); why="Cancelled"; }
        // 120 s: a dozen engines parsing 3 MB models at once took longer than the
        // former 10 s (Task 49 batches, 2026-11-15); cancellation still ends it early.
        else if(elapsed.elapsed()>120000) { w->cancel(); why="Model load timed out"; }
        else if(!w->error().isEmpty()) why=w->error();
        else if(w->busy()) return;
        timer->stop(); timer->deleteLater(); done(why);
    }); timer->start();
}
QJsonObject physical(const Fluid::PhysicalResults &p,bool full,bool dimensionless)
{
    auto n=[full](double value) { return std::isfinite(value)?compactNumber(QString::number(value,'g',17),full):QJsonValue(QJsonValue::Null); };
    QVector<QJsonArray> bodies,walls; QJsonObject bond;
    for(const auto &b:p.bodies) bodies.append({b.name,n(b.volume),n(b.target),n(b.pressure),n(b.height),n(b.freeArea),n(b.centroid.x),n(b.centroid.y),n(b.centroid.z)});
    for(const auto &w:p.walls) walls.append({w.name,n(w.wettedArea),n(w.contactLength),n(w.angleMean),n(w.angleMin),n(w.angleMax),n(w.normalForce),
        w.secondOrder.method.isEmpty()?QJsonValue(QJsonValue::Null):QJsonValue(w.secondOrder.method),n(w.secondOrder.mean),n(w.secondOrder.min),n(w.secondOrder.max),
        w.secondOrder.unavailable.isEmpty()?QJsonValue(QJsonValue::Null):QJsonValue(w.secondOrder.unavailable)});
    for(auto it=p.bond.begin();it!=p.bond.end();++it) bond[it.key()]=n(it.value());
    const int bodyCount=bodies.size(),wallCount=walls.size();
    if(bodyCount+wallCount>200) { bodies.clear(); walls.clear(); }
    QJsonObject result{{"bodies",table({"name","volume","target","pressure","height","free_area","centroid_x","centroid_y","centroid_z"},{{"name","1"},{"volume","m^3"},{"target","m^3"},{"pressure","Pa"},{"height","m"},{"free_area","m^2"},{"centroid_x","m"},{"centroid_y","m"},{"centroid_z","m"}},bodies)},
        {"walls",table({"name","wetted_area","contact_length","angle_mean","angle_min","angle_max","normal_force","angle2_method","angle2_mean","angle2_min","angle2_max","angle2_unavailable"},{{"name","1"},{"wetted_area","m^2"},{"contact_length","m"},{"angle_mean","deg"},{"angle_min","deg"},{"angle_max","deg"},{"normal_force","N"},{"angle2_method","1"},{"angle2_mean","deg"},{"angle2_min","deg"},{"angle2_max","deg"},{"angle2_unavailable","1"}},walls)},
        {"body_count",bodyCount},{"wall_count",wallCount},{"tables_in_file",bodyCount+wallCount>200},{"energy",n(p.energy)},{"energy_constant",n(p.energyConstant)},
        {"bond",bond},{"units",QJsonObject{{"energy","J"},{"energy_constant","J"},{"bond","1"}}},{"warnings",QJsonArray::fromStringList(p.warnings)}};
    // Plan 2026-12-05 step 2 (catalog 1.34): how the generated solve ended, in
    // model units; "unknown" for datafiles generated before the record.
    const auto outcome=Fluid::solveOutcome(p.solve);
    result["solve"]=QJsonObject{{"outcome",outcome.kind},{"text",outcome.text},{"reason",p.solve.recorded?QJsonValue(p.solve.reason):QJsonValue(QJsonValue::Null)},
        {"iterations",n(p.solve.iterations)},{"limit",n(p.solve.limit)},{"tolerance",n(p.solve.tolerance)},{"change",n(p.solve.change)},{"window",p.solve.window},
        {"start_energy",n(p.solve.start)},{"end_energy",n(p.solve.energy)},{"scale_start",n(p.solve.scale0)},{"scale_end",n(p.solve.scale)}};
    // Plan 2026-12-05 step 3 (catalog 1.35): the opt-in Hessian polish; null
    // when the datafile has none. reason 5 is a rejected Newton step.
    if(p.solve.recorded&&p.solve.polishState>=0) {
        static const QMap<int,QString> states{{-1,"not_run"},{0,"incomplete"},{1,"accepted"},{2,"rejected"},{4,"nonfinite"}};
        auto solve=result["solve"].toObject();
        solve["polish"]=QJsonObject{{"state",states.value(p.solve.polishState,"unknown")},{"newton_accepted",p.solve.polishNewton},{"newton_rejected",p.solve.polishRejected},
            {"start_energy",n(p.solve.polishStart)},{"seek_energy",n(p.solve.polishSeek)},{"end_energy",n(p.solve.polishEnergy)},{"guard_pending",p.solve.guardPending}};
        result["solve"]=solve;
    } else {
        auto solve=result["solve"].toObject();solve["polish"]=QJsonValue(QJsonValue::Null);result["solve"]=solve;
    }
    result["volume_residual"]=n(p.volumeResidual);
    if(dimensionless) {
        for(const auto &key:{"bodies","walls"}) { auto t=result.value(key).toObject(); auto units=t.value("units").toObject(); for(const auto &column:units.keys()) if(!column.startsWith("angle_")) units[column]="1"; t["units"]=units; result[key]=t; }
        result["units"]=QJsonObject{{"energy","1"},{"energy_constant","1"},{"bond","1"}};
    }
    return result;
}
}
QJsonObject bodyMomentTable(const Fluid::GeneratedStudy &study,const QJsonObject &state,bool full,bool dimensionless)
{
    const double L=study.scales.L0;
    QMap<QString,QJsonObject> quantities,bodies;
    for(const auto &v:state["quantities"].toArray()) { const auto q=v.toObject(); quantities[q["name"].toString().toCaseFolded()]=q; }
    for(const auto &v:state["bodies"].toArray()) { const auto b=v.toObject(); bodies[b["ordinal"].toString()]=b; }
    auto number=[](QJsonValue value) { bool ok=false; const double n=value.toString().toDouble(&ok); return ok && std::isfinite(n)?n:NAN; };
    auto converted=[full](double n) { return std::isfinite(n)?compactNumber(QString::number(n,'g',17),full):QJsonValue(QJsonValue::Null); };
    QVector<QJsonArray> rows;
    for(auto b=study.bodyNames.cbegin();b!=study.bodyNames.cend();++b) {
        const auto body=bodies.value(b.key());
        const bool validScale=std::isfinite(L) && L>0;
        const double volume=validScale && !state["detail_truncated"].toBool() && state["volumes_current"].toBool(true)?number(body["volume"]):NAN;
        const auto names=study.bodyMomentQuantities.value(b.key());
        QJsonArray row{b.value(),converted(volume*L*L*L)}; QVector<double> moments;
        for(int i=0;i<3;++i) {
            const auto q=quantities.value(names.value(i).toCaseFolded());
            const double m=validScale && !state["detail_truncated"].toBool() && !q["stale"].toBool()?number(q["value"]):NAN;
            moments.append(m); row.append(converted(m*L*L*L*L));
        }
        for(double m:moments) row.append(converted(volume>0?m*L/volume:NAN));
        rows.append(row);
    }
    const QString volume=dimensionless?"1":"m^3",moment=dimensionless?"1":"m^4",length=dimensionless?"1":"m";
    return table({"name","volume","M_x","M_y","M_z","centroid_x","centroid_y","centroid_z"},
                 {{"name","1"},{"volume",volume},{"M_x",moment},{"M_y",moment},{"M_z",moment},{"centroid_x",length},{"centroid_y",length},{"centroid_z",length}},rows);
}
ToolResult recordStudyRun(SessionManager &s,RunStore &runs,RunRecord record,const QString &key,const QString &transcript,const QJsonObject &state,ToolResult output,double elapsed)
{ return recordRun(s,runs,record,key,transcript,state,output,elapsed); }
void awaitStudyReady(SessionManager &s,Workspace *w,ToolContext ctx,std::function<void(QString)> done)
{ loaded(s,w,ctx,done); }
bool writeStudyFile(SessionManager &s,const QString &path,const QByteArray &bytes,bool overwrite,QString *why,const QString &budgetRoot)
{ return store(s,path,bytes,overwrite,why,budgetRoot); }
void registerStudyTools(ToolRegistry &tools,SessionManager &sessions,EnginePool &pool,JobManager &jobs)
{
    auto applied=std::make_shared<AppliedMap>(),generated=std::make_shared<AppliedMap>(); const auto session=prop("string","Session id");
    auto runs=std::make_shared<RunStore>(sessions.project); jobs.previousSeconds=runs->recordedSeconds();
    for(const auto &name:QStringList{"design_generate","design_apply","results_get","design_solve"}) {
        ToolSpec s; s.name=name; s.title=name; s.toolset="design";
        s.description=name=="design_generate"?"Generate a design datafile with diagnostics and scales.":name=="design_apply"?"Validate a generated design in a disposable engine, then load it into the session.":name=="design_solve"?"Run an applied design's named solve schedule as a cancellable job.":"Run the generated report and return authoritative physical results with provenance.";
        s.inputSchema=name=="design_generate"?objectSchema({{"session",session},{"path",prop("string","Generated .fe path")},{"overwrite",prop("boolean","Explicit replacement approval")}}, {"session"}):
            name=="results_get"?objectSchema({{"session",session},{"precision",enumProp({"compact","full"},"Number precision")}}, {"session"}):objectSchema({{"session",session}}, {"session"});
        if(name=="design_solve") { s.toolset="jobs"; s.inputSchema=objectSchema({{"session",session},{"schedule",prop("string","Applied command or zero-argument procedure")},{"wait_s",prop("number","Initial wait, zero to twenty seconds")},{"target",prop("string","Optional research target label")}}, {"session"}); }
        if(name=="design_generate") s.outputSchema=objectSchema({{"path",prop("string",{})},{"design_sha256",prop("string",{})},{"diagnostics",prop("object",{})},{"scales",prop("object",{})},{"bond",prop("object",{})}}, {"path","design_sha256","diagnostics","scales","bond"});
        else if(name=="design_apply") s.outputSchema=objectSchema({{"applied",prop("boolean",{})},{"design_sha256",prop("string",{})},{"model_generation",prop("string",{})}}, {"applied","design_sha256","model_generation"});
        else {
            const QJsonObject real{{"type",QJsonArray{"number","string","null"}}};
            s.outputSchema=objectSchema({{"bodies",prop("object",{})},{"walls",prop("object",{})},{"moments",prop("object",{})},{"body_count",prop("integer",{})},{"wall_count",prop("integer",{})},{"tables_in_file",prop("boolean",{})},
                {"energy",real},{"energy_constant",real},{"bond",prop("object",{})},{"units",prop("object",{})},{"warnings",prop("array",{})},{"provenance",prop("object",{})},{"usage_recorded",prop("boolean",{})},
                {"solve",prop("object","How the generated solve ended (model units): outcome tolerance, slow, collapsed, limit, limit_collapsed, rejected (reason 5: a guarded Newton step of the opt-in Hessian polish was rejected), stopped, incomplete, nonfinite, not_run or unknown; polish is null or state not_run, incomplete, accepted, rejected or nonfinite with Newton step counts and energies")},{"volume_residual",real}},
                {"bodies","walls","body_count","wall_count","tables_in_file","energy","energy_constant","bond","units","warnings","provenance"});
        }
        if(name=="design_solve") s.outputSchema=jobSchema();
        s.destructive=name=="design_apply" || name=="design_solve";
        s.handler=[&tools,&sessions,&pool,&jobs,applied,generated,runs,name](const QJsonObject &a,ToolContext ctx,ToolReply reply) {
            const auto id=a.value("session").toString(); QPointer<Workspace> w=sessions.find(id); QString why;
            if(!w) { reply(failure("Unknown session")); return; }
            if(w->busy()) { reply(failure("busy")); return; }
            if(ctx.cancelled()) { reply(failure("Cancelled")); return; }
            const auto d=w->design();
            if(!d) { reply(failure("Session has no design")); return; }
            if(name=="design_solve") {
                const double wait=a.value("wait_s").toDouble(15);
                if(!std::isfinite(wait) || wait<0 || wait>20) { reply(failure("wait_s must be between 0 and 20")); return; }
                if(!applied->contains(id) || applied->value(id).generation<0 || applied->value(id).generation!=w->generation() || !applied->value(id).design.sameDocument(*d)) { reply(failure("Apply this design before Solve")); return; }
                const auto source=applied->value(id); const QString schedule=a.value("schedule").toString("fluid_solve");
                const auto *variable=source.study.program.variableNamed(schedule); QString command;
                if(variable && QRegularExpression("^[A-Za-z_][A-Za-z0-9_]*$").match(schedule).hasMatch()) {
                    if(variable->role=="command") command=schedule;
                    else if(variable->role=="procedure") { const auto *definition=source.study.program.definitionOf(variable->authorId); if(definition && definition->parameters.isEmpty()) command=schedule+"()"; }
                }
                if(command.isEmpty()) { reply(failure("Unknown or parameterized solve schedule")); return; }
                if(jobs.runtimeSeconds()>=sessions.policy.budget.jobHours*3600) { reply({{{"needs_confirmation",true},{"kind","over_budget"},{"error",runs->error()}},"Project job-hour budget exhausted or unknown",{},true}); return; }
                runs->diskGb=sessions.policy.budget.diskGb;
                QPointer<JobManager> manager(&jobs); QPointer<SessionManager> owner(&sessions);
                const QString target=a.value("target").toString();
                const QString job=jobs.start("design_solve",id,[&tools,&sessions,&pool,manager,owner,w,id,source,command,ctx,target,runs,applied](JobHandle &h) {
                    if(!manager || !owner || !w) { h.fail("Session closed"); return; }
                    if(w->busy() || w->generation()!=source.generation || !w->design() || !w->design()->sameDocument(source.design)) { h.fail("Applied design changed or session busy"); return; }
                    ToolContext run=ctx; run.jobUsage=true; run.cancelled=[manager,&h] { return !manager || h.cancelled(); };
                    w->queryNumericalState([&tools,&sessions,&pool,manager,owner,w,id,source,command,run,target,runs,applied,&h,ctx](QJsonObject inputs,QString error) {
                        if(!manager || !owner) return;
                        if(!error.isEmpty() || !w || run.cancelled()) { h.fail(error.isEmpty()?"Cancelled or closed session":error); return; }
                        QString why,commands; QJsonObject params; QFile model(source.file);
                        if(w->generation()!=source.generation || !w->design() || !w->design()->sameDocument(source.design)) { h.fail("Applied source changed during input read"); return; }
                        if(!runInputs(inputs,&params,&commands,&why) || !sessions.policy.canRead(source.file,&why) || !model.open(QIODevice::ReadOnly) || model.size()>32*1024*1024) { h.fail(why.isEmpty()?"Cannot read applied source":why); return; }
                        const auto bytes=model.readAll();
                        if(QString::fromLatin1(QCryptographicHash::hash(bytes,QCryptographicHash::Sha256).toHex())!=source.datafileHash) { h.fail("Applied source file changed; Apply again"); return; }
                        const auto key=RunStore::cacheKey(bytes,params,w->engineBuild(),command); const bool cacheable=source.design.userText.trimmed().isEmpty();
                        runs->query({},{},0); if(!runs->error().isEmpty()) { h.fail(runs->error()); return; }
                        if(cacheable) if(const auto cached=runs->findCached(key)) {
                            auto result=runs->readJson(cached->id,"results.json");
                            if(!result) { h.fail(runs->error()); return; }
                            (*result)["cached"]=true; (*result)["requested_target"]=target;
                            auto artifacts=result->value("artifacts").toArray(); artifacts.append(link(runs->artifactPath(cached->id,"results.json"),"application/json"));
                            (*result)["artifacts"]=artifacts; h.finish(compactRun(*result)); return;
                        }
                        if(!runs->error().isEmpty()) { h.fail(runs->error()); return; }
                        QString folder; auto record=std::make_shared<RunRecord>(); record->id=runs->create("design_solve",&folder);
                        if(record->id.isEmpty()) { const auto r=fileFailure(runs->error()); h.fail(r.summary,r.structured); return; }
                        record->kind="design_solve"; record->target=target; record->time=QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs); record->designSha256=source.design.sha256Hex();
                        record->paramsJson=QString::fromUtf8(QJsonDocument(params).toJson(QJsonDocument::Compact)); record->engineBuild=w->engineBuild(); record->schedule=command; record->replay="not_run";
                        commands+=command+"\nprintf \"EVOLVER_REPLAY_ENERGY %21.17g\\n\", total_energy\n";
                        const auto commandsHash=QString::fromLatin1(QCryptographicHash::hash(commands.toUtf8(),QCryptographicHash::Sha256).toHex());
                        auto finish=[&sessions,manager,owner,runs,record,key,cacheable,commandsHash,&h](QPointer<Workspace> worker,const QString &workerId,ToolResult r,QJsonObject state) {
                            if(!manager || !owner) { if(owner && !workerId.isEmpty()) sessions.close(workerId); return; }
                            const QString transcript=worker?worker->transcriptPath():QString();
                            auto publish=[&sessions,manager,owner,runs,record,key,cacheable,commandsHash,transcript,r,state,&h]() mutable {
                                if(!manager || !owner) return;
                                if(h.cancelled()) r.structured["cancelled"]=true;
                                auto provenance=r.structured.value("provenance").toObject(); provenance["commands_sha256"]=commandsHash; r.structured["provenance"]=provenance;
                                auto saved=recordRun(sessions,*runs,*record,cacheable?key:QString(),transcript,state,r,h.elapsedSeconds());
                                if(saved.isError) h.fail(saved.structured.value("error").toString(saved.summary),saved.structured);
                                else { auto result=saved.structured; result["artifacts"]=saved.extraContent; h.finish(result); }
                            };
                            if(worker) { QObject::connect(worker.data(),&QObject::destroyed,&sessions,publish); sessions.close(workerId); }
                            else publish();
                        };
                        if(!runs->writeArtifact(record->id,"model.fe",bytes) || !runs->writeArtifact(record->id,"run.cmd",commands.toUtf8())) { finish({}, {},fileFailure(runs->error()),{}); return; }
                        auto status=runs->readJson(record->id,"status.json");
                        if(!status) { finish({}, {},failure(runs->error()),{}); return; }
                        (*status)["status"]="running"; (*status)["cache_key"]=cacheable?key:QString();
                        if(!runs->writeArtifact(record->id,"status.json",QJsonDocument(*status).toJson(),true)) { finish({}, {},fileFailure(runs->error()),{}); return; }
                        auto *raw=pool.acquire(&why);
                        if(!raw) { finish({}, {},why.startsWith("budget")?fileFailure("over_budget"):failure(why),{}); return; }
                        QPointer<Workspace> worker(raw); const auto workerId=sessions.addWorkspace(raw);
                        h.setCancelHandler([worker] { if(worker) worker->cancel(); });
                        if(!raw->loadModel(runs->artifactPath(record->id,"model.fe"),&why)) { finish(worker,workerId,failure(why),{}); return; }
                        loaded(sessions,raw,run,[&tools,&sessions,manager,owner,worker,workerId,source,commands,run,finish,applied,runs,record,&h,ctx](QString error) {
                            if(!manager || !owner) return;
                            if(!error.isEmpty() || !worker) { finish(worker,workerId,failure(error.isEmpty()?"Worker closed":error),{}); return; }
                            QString why;
                            if(worker->engineBuild()!=record->engineBuild || !worker->replaceDesign(source.design,"Research run",&why)) { finish(worker,workerId,failure(why.isEmpty()?"Worker engine build differs":why),{}); return; }
                            (*applied)[workerId]={source.design,source.study,worker->generation(),runs->artifactPath(record->id,"model.fe"),source.datafileHash};
                            worker->appliedStudy=std::make_shared<Fluid::GeneratedStudy>(source.study);
                            worker->appliedDesign=source.design; worker->appliedGeneration=worker->generation();
                            QObject::connect(worker.data(),&QObject::destroyed,&sessions,[applied,workerId] { applied->remove(workerId); });
                            auto connection=std::make_shared<QMetaObject::Connection>();
                            *connection=QObject::connect(worker.data(),&Workspace::boundaryPublished,manager.data(),[&h,ctx](qint64 revision) { if(!h.cancelled()) { const auto message="Engine boundary revision "+QString::number(revision); h.setProgress(double(revision),0,message); ctx.progress(double(revision),0,message); } });
                            const QString launch="read "+Actions::quoteString(runs->artifactPath(record->id,"run.cmd"));
                            runWorkspaceCommand(sessions,workerId,launch,run,[&tools,manager,owner,worker,workerId,run,finish,connection](const ToolResult &r) {
                                QObject::disconnect(*connection); if(!manager || !owner) return;
                                if(r.isError || !worker) { finish(worker,workerId,r.isError?r:failure("Worker closed"),{}); return; }
                                const auto *results=tools.find("results_get"); if(!results) { finish(worker,workerId,failure("Enable design toolset for results"),{}); return; }
                                results->handler({{"session",workerId},{"precision","full"}},run,[manager,owner,worker,workerId,finish](const ToolResult &r) {
                                    if(!manager || !owner) return;
                                    if(r.isError || !worker) { finish(worker,workerId,r.isError?r:failure("Worker closed"),{}); return; }
                                    worker->queryNumericalState([manager,owner,worker,workerId,finish,r](QJsonObject state,QString error) {
                                        if(!manager || !owner) return;
                                        bool ok=false; const auto energy=state.value("total_energy").toString().toDouble(&ok);
                                        finish(worker,workerId,!error.isEmpty()?failure(error):!ok || !std::isfinite(energy)?failure("Engine energy is unavailable or non-finite"):r,state);
                                    });
                                });
                            },sessions.policy.budget.jobHours*3600);
                        });
                    });
                });
                auto *watch=new QTimer(&jobs); watch->setInterval(20);
                QObject::connect(watch,&QTimer::timeout,&jobs,[&jobs,job,ctx] { if(ctx.cancelled()) jobs.cancel(job); }); watch->start();
                jobs.wait(job,int(wait*1000),[reply,watch](JobRecord r) { watch->stop(); watch->deleteLater(); reply({jobJson(r,true),"Job "+r.id+": "+r.state,r.result.value("artifacts").toArray(),false}); }); return;
            }
            if(name=="results_get") {
                if(!applied->contains(id) || applied->value(id).generation<0 || applied->value(id).generation!=w->generation() || !applied->value(id).design.sameDocument(*d)) { reply(failure("Apply this design before requesting results")); return; }
                if(w->engineBuild().isEmpty()) { reply(failure("Engine build provenance unavailable")); return; }
                const auto source=applied->value(id); const QString path=uniquePath(sessions,"report.txt");
                if(!store(sessions,path,{},false,&why) || !sessions.policy.canRead(path,&why)) { reply(fileFailure(why)); return; }
                const bool full=a.value("precision")==QJsonValue("full");
                QPointer<SessionManager> owner(&sessions);
                // Plan 2026-12-05 R7 (catalog 1.36): the second-order angle listing
                // follows the report in the same block, for the published model type.
                w->queryState([&sessions,owner,w,source,path,full,reply,id,ctx](QJsonObject published,QString stateError) mutable {
                if(!owner) return;
                if(!stateError.isEmpty()) { reply(failure(stateError)); return; }
                const QString model=published.value("model_type").toString();
                QString command="{ "+Actions::find("fluid.report")->commandTemplate;
                if(!source.study.reportWalls.isEmpty()&&(model=="linear"||model=="quadratic")) command+="; "+Fluid::contactAngleCommand(source.study,model=="quadratic");
                command+="; } >>> "+Actions::quoteString(path);
                runWorkspaceCommand(sessions,id,command,ctx,[&sessions,owner,w,source,path,full,reply,id,ctx,model](const ToolResult &run) mutable {
                    if(!owner) return;
                    const auto originalReply=reply;
                    reply=[originalReply,run](ToolResult result) { if(run.structured.value("usage_recorded")==QJsonValue(false)) result.structured["usage_recorded"]=false; originalReply(result); };
                    if(run.isError) { reply(run); return; }
                    if(ctx.cancelled()) { reply(failure("Cancelled")); return; }
                    if(!w || w->generation()!=source.generation) { reply(failure("Model changed during report")); return; }
                    QString why; QFile file(path);
                    if(!sessions.policy.canRead(path,&why) || !file.open(QIODevice::ReadOnly) || file.size()>16*1024*1024) { reply(failure("Cannot read bounded report file: "+why)); return; }
                    const auto reportText=QString::fromUtf8(file.readAll());
                    const auto report=Fluid::parseReport(reportText);
                    QString angleError; const auto angles=Fluid::parseContactAngles(reportText,source.study,&angleError);
                    if(!report.errors.isEmpty() || report.bodies.size()!=source.study.bodyNames.size()) { reply(failure("Incomplete generated report: "+report.errors.join("; "))); return; }
                    w->queryNumericalState([&sessions,owner,w,source,report,full,path,reply,id,ctx,angles,angleError,model](QJsonObject state,QString error) {
                        if(!owner) return;
                        if(ctx.cancelled()) { reply(failure("Cancelled")); return; }
                        if(!error.isEmpty() || !w || w->generation()!=source.generation) { reply(failure(error.isEmpty()?"Model changed during report":error)); return; }
                        auto p=Fluid::toPhysical(source.study,state,report); p.warnings.append(source.study.warnings); p.warnings.removeDuplicates();
                        Fluid::addContactAngles(p,source.study,angles,model,angles.isEmpty()?angleError:QString());
                        if(state.value("detail_truncated").toBool()) p.warnings.append("Published state detail was truncated; unavailable values are null.");
                        auto result=physical(p,full,source.design.units.system=="dimensionless");
                        const auto moments=bodyMomentTable(source.study,state,true,source.design.units.system=="dimensionless");
                        auto inlineMoments=bodyMomentTable(source.study,state,full,source.design.units.system=="dimensionless");
                        if(moments["rows"].toArray().size()>200) { inlineMoments["rows"]=QJsonArray{}; result["tables_in_file"]=true; }
                        result["moments"]=inlineMoments;
                        const Fluid::ReportSource provenance{source.design.id,source.design.name,source.design.sha256Hex(),source.design.units,QDateTime::currentDateTimeUtc(),id,quint64(source.generation),quint64(w->revision())};
                        const QString csv=path+".csv",sidecar=csv+".json"; QString why;
                        QJsonObject meta{{"design_sha256",provenance.designHash},{"datafile_sha256",source.datafileHash},{"engine_build",w->engineBuild()},{"model_generation",QString::number(source.generation)},{"state_revision",QString::number(w->revision())},{"session",id},{"state",state}};
                        meta["moments"]=moments;
                        // CC-16: wetting, content and gap on Tube walls come from the prism wall fields.
                        for(const auto &f:source.design.features) if(!f.suppressed && f.kind==Fluid::FeatureKind::Extrude && f.role==Fluid::Role::Wall && f.dims.value("tube")=="inside") { meta["wall_contacts"]="prism wall fields (CC-4)"; break; }
                        if(source.study.accelerationModel=="gradient" || source.study.accelerationModel=="both") {
                            meta["acceleration_model"]=source.study.accelerationModel;
                            meta["design_omega_rad_s"]=QString::number(source.study.omega,'g',17);
                            meta["design_coefficient"]=source.study.coefficient; meta["design_tidal"]=source.study.tidal;
                            meta["coefficient"]="unknown"; meta["tidal"]="unknown";
                            for(const auto &item:state.value("parameters").toArray()) {
                                const auto p=item.toObject(); bool valid=false; const double value=p.value("value").toString().toDouble(&valid);
                                if(p.value("name")=="gg_k" && valid) meta["coefficient"]=value==0.5?"hydrostatic":value==1?"published":"custom";
                                if(p.value("name")=="gg_t" && valid) meta["tidal"]=value==0?"radial":value==1?"full":"custom";
                            }
                        }
                        QByteArray csvBytes=Fluid::toCsv(p,provenance);
                        auto quote=[](QString text) { text.replace('"',"\"\""); return '"'+text+'"'; };
                        const auto columns=moments["columns"].toArray(); const auto units=moments["units"].toObject();
                        for(const auto &v:moments["rows"].toArray()) { const auto row=v.toArray();
                            for(int i=1;i<row.size();++i) csvBytes+=(quote(row[0].toString()+" "+columns[i].toString())+","+quote(row[i].isNull()?QString():row[i].toString())+","+quote(units[columns[i].toString()].toString())+"\n").toUtf8();
                        }
                        if(!store(sessions,csv,csvBytes,false,&why) || !store(sessions,sidecar,QJsonDocument(meta).toJson(),false,&why)) { reply(fileFailure(why)); return; }
                        auto compact=meta; compact.remove("state"); compact.remove("moments"); result["provenance"]=compact;
                        reply({result,"Generated fluid report",QJsonArray{link(csv,"text/csv"),link(sidecar,"application/json"),link(path,"text/plain")},false});
                    });
                },20,"results_get");
                }); return;
            }
            if(!generated->contains(id) || !generated->value(id).design.sameDocument(*d)) {
                (*generated)[id]={*d,toolStudy(*d,ctx),-1,{},{}};
                QObject::connect(w.data(),&QObject::destroyed,&sessions,[generated,id] { generated->remove(id); });
            }
            const auto study=generated->value(id).study;
            const auto diag=QJsonObject{{"errors",QJsonArray::fromStringList(study.errors)},{"warnings",QJsonArray::fromStringList(study.warnings)}};
            if(!study.errors.isEmpty()) { auto result=failure(study.errors.join("; ")); result.structured["diagnostics"]=diag; reply(result); return; }
            QStringList problems; const bool hasDesign=!d->features.isEmpty() || !d->sketches.isEmpty();
            const auto bytes=Fluid::writeDesignFile(d->userText,Fluid::emitDatafile(study),hasDesign?&*d:nullptr,&problems);
            if(!problems.isEmpty()) { reply(failure(problems.join("; "))); return; }
            QString stem=d->name; stem.replace(QRegularExpression("[^A-Za-z0-9._-]"),"_"); if(stem.isEmpty()) stem="design";
            const QString path=name=="design_apply"?uniquePath(sessions,"model.fe"):sessions.policy.resolve(a.value("path").toString("designs/"+stem+".generated.fe"),sessions.project);
            if(!path.endsWith(".fe",Qt::CaseInsensitive)) { reply(failure("Expected a .fe output path")); return; }
            if(!store(sessions,path,bytes,a.value("overwrite").toBool(),&why)) { reply(fileFailure(why)); return; }
            if(name=="design_generate") {
                auto number=[](double v) { return compactNumber(QString::number(v,'g',17),false); };
                QJsonObject bond; for(const auto &p:study.model.parameters) if(p.name.startsWith("bond_")) bond[p.name.mid(5)]=compactNumber(p.value,false);
                const bool dimensionless=d->units.system=="dimensionless";
                reply({{{"path",path},{"design_sha256",d->sha256Hex()},{"diagnostics",diag},{"scales",QJsonObject{{"L0",number(study.scales.L0)},{"sigma0",number(study.scales.sigma0)},{"g",number(study.scales.g)},{"units",QJsonObject{{"L0",dimensionless?"1":"m"},{"sigma0",dimensionless?"1":"N/m"},{"g",dimensionless?"1":"m/s^2"},{"bond","1"}}}}},{"bond",bond}},"Design generated",QJsonArray{link(path,"text/plain")},false}); return;
            }
            auto *worker=pool.acquire(&why);
            if(!worker) { reply(why.startsWith("budget")?fileFailure("over_budget"):failure(why)); return; }
            if(!worker->loadModel(path,&why)) { pool.release(worker); reply(failure(why)); return; }
            QPointer<SessionManager> owner(&sessions);
            loaded(sessions,worker,ctx,[&sessions,owner,&pool,worker,w,id,d,study,path,bytes,ctx,reply,applied](QString why) {
                if(!owner) { pool.release(worker); return; }
                if(!why.isEmpty() || !w) { pool.release(worker); reply(failure(why.isEmpty()?"Session closed":why)); return; }
                worker->queryNumericalState([&sessions,owner,&pool,worker,w,id,d,study,path,bytes,ctx,reply,applied](QJsonObject state,QString error) {
                    pool.release(worker);
                    if(!owner) return;
                    if(!error.isEmpty()) { reply(failure(error)); return; }
                    if(!state.value("model_present").toBool()) { reply(failure("Disposable validation found no model")); return; }
                    for(const auto &value:state.value("bodies").toArray()) { const auto b=value.toObject(); if(b.value("volume").toString().toDouble()*b.value("target_volume").toString().toDouble()<0) { reply(failure("Apply refused: generated facets face inward")); return; } }
                    QString why; QFile file(path);
                    if(!w || w->busy() || !w->design() || !w->design()->sameDocument(*d)) { reply(failure("Design changed or session busy during validation")); return; }
                    if(ctx.cancelled()) { reply(failure("Cancelled")); return; }
                    if(!sessions.policy.canRead(path,&why) || !file.open(QIODevice::ReadOnly) || file.readAll()!=bytes) { reply(failure("Generated file changed during validation")); return; }
                    if(!w->loadModel(path,&why)) { reply(failure(why)); return; }
                    const QString command="load "+Actions::quoteString(path),origin="Agent ("+sessions.clientName+")";
                    const auto datafileHash=QString::fromLatin1(QCryptographicHash::hash(bytes,QCryptographicHash::Sha256).toHex());
                    loaded(sessions,w,ctx,[&sessions,w,id,d,study,path,datafileHash,reply,applied,command,origin](QString error) {
                        sessions.record(id,{{"command",command},{"origin",origin},{"ok",error.isEmpty()},{"outcome",error.isEmpty()?"ok":"error"}});
                        if(!error.isEmpty() || !w) { applied->remove(id); if(w) sessions.close(id); reply(failure(error.isEmpty()?"Session closed":error)); return; }
                        (*applied)[id]={*d,study,w->generation(),path,datafileHash};
                        w->appliedStudy=std::make_shared<Fluid::GeneratedStudy>(study);
                        w->appliedDesign=*d; w->appliedGeneration=w->generation();
                        QObject::connect(w.data(),&QObject::destroyed,&sessions,[applied,id] { applied->remove(id); });
                        reply({{{"applied",true},{"design_sha256",d->sha256Hex()},{"model_generation",QString::number(w->generation())}},"Design applied",{},false});
                    });
                });
            });
        };
        if(name=="design_generate" || name=="design_apply") s.handler=interactiveGeneration(s.handler,sessions,name);
        tools.add(s);
    }
    ToolSpec moments; moments.name="moments_get"; moments.title="Body volume moments"; moments.toolset="design";
    moments.description="Report each body's authoritative volume, first moments and centroid in physical units. Unavailable values are null; full precision returns decimal strings.";
    moments.inputSchema=objectSchema({{"session",session},{"precision",enumProp({"compact","full"},"Number precision")}}, {"session"});
    moments.outputSchema=objectSchema({{"moments",prop("object",{})},{"body_count",prop("integer",{})},{"tables_in_file",prop("boolean",{})},{"provenance",prop("object",{})}}, {"moments","body_count","tables_in_file","provenance"});
    const auto reportHandler=tools.find("results_get")->handler;
    moments.handler=[reportHandler](const QJsonObject &a,ToolContext ctx,ToolReply reply) {
        reportHandler(a,ctx,[reply](ToolResult r) { if(!r.isError) { QJsonObject result; for(const auto &key:{"moments","body_count","tables_in_file","provenance"}) result[key]=r.structured[key]; r.structured=result; r.summary="Body volume moments"; } reply(r); });
    }; tools.add(moments);
}
}
