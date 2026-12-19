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
#include <QHash>
#include <QSet>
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
// T5: a bounded write group. Every path passes its policy and overwrite checks
// before anything is written, the budget root is enumerated once, and the
// group's net growth (new bytes minus the files they replace) is reserved as
// a whole. Each replaced size is read again just before its write, so a file
// that grew or appeared after the scan is charged at commit without a second
// enumeration. Exclusive creation still refuses a file created meanwhile. If a
// later write fails, files this group created are removed; a replaced file
// keeps its new bytes, as a single overwrite always did.
bool storeGroup(SessionManager &s,const QList<StudyWrite> &group,bool overwrite,QString *why,const QString &budgetRoot={})
{
    QSet<QString> seen; qint64 growth=0; QHash<QString,qint64> replaced;
    for(const auto &w:group) {
        if(!s.policy.canWrite(w.path,why)) return false;
        const QString key=QFileInfo(w.path).absoluteFilePath();
        if(seen.contains(key)) { *why="Duplicate path in one write group"; return false; } seen.insert(key);
        const QFileInfo info(w.path);
        if(info.exists() && !overwrite) { *why="overwrite"; return false; }
        replaced[key]=info.exists()?info.size():0; growth+=w.bytes.size()-replaced[key];
    }
    const double limit=s.policy.budget.diskGb*1024*1024*1024;
    double used=double(projectUsage(budgetRoot.isEmpty()?s.project:budgetRoot));
    if(used+growth>limit) { *why="over_budget"; return false; }
    QStringList created;
    auto undo=[&created] { for(const auto &path:created) QFile::remove(path); };
    for(const auto &w:group) {
        const QString key=QFileInfo(w.path).absoluteFilePath(); const QFileInfo now(w.path);
        const bool existed=now.exists(); const qint64 current=existed?now.size():0;
        if(current!=replaced[key]) { used+=current-replaced[key]; if(used+growth>limit) { undo(); *why="over_budget"; return false; } }
        if(!QDir().mkpath(now.absolutePath())) { undo(); *why="Cannot create output directory"; return false; }
        bool ok=false;
        if(overwrite) { QSaveFile file(w.path); ok=file.open(QIODevice::WriteOnly) && file.write(w.bytes)==w.bytes.size() && file.commit(); if(ok && !existed) created.append(w.path); }
        else {
            QFile file(w.path);
            if(file.open(QIODevice::WriteOnly|QIODevice::NewOnly)) {
                ok=file.write(w.bytes)==w.bytes.size() && file.flush();
                if(ok) created.append(w.path); else { file.close(); file.remove(); }
            }
        }
        if(!ok) { undo(); *why="Cannot write output file"; return false; }
    }
    return true;
}
bool store(SessionManager &s,const QString &path,const QByteArray &bytes,bool overwrite,QString *why,const QString &budgetRoot={})
{ return storeGroup(s,{{path,bytes}},overwrite,why,budgetRoot); }
ToolResult fileFailure(const QString &why)
{
    // FIX-159: over_budget also comes from the engine pool, so the summary names the budget.
    if(why=="overwrite") return {{{"needs_confirmation",true},{"kind",why}},"File operation requires confirmation (overwrite)",{},true};
    if(why=="over_budget") return {{{"needs_confirmation",true},{"kind",why}},"Project budget reached (engines, disk or job hours); confirm or raise the budget",{},true};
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
ToolResult recordRun(SessionManager &sessions,RunStore &runs,RunRecord record,const QString &key,const QString &transcript,const QJsonObject &state,ToolResult output,double elapsed,StudyReceipt *receipt=nullptr)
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
    const auto resultBytes=QJsonDocument(result).toJson();
    if(!runs.writeArtifact(record.id,"results.json",resultBytes)) return fileFailure(runs.error());
    for(const auto &name:{"model.fe","run.cmd","transcript.txt","results.json"}) { const auto hash=runs.artifactHash(record.id,name); if(hash.isEmpty()) return failure(runs.error()); meta[QString(name)+"_sha256"]=hash; }
    if(!output.isError && (meta.value("model.fe_sha256")!=result.value("provenance").toObject().value("datafile_sha256") || meta.value("run.cmd_sha256")!=result.value("provenance").toObject().value("commands_sha256"))) return failure("Recorded source or commands changed during the run");
    const auto statusBytes=QJsonDocument(meta).toJson();
    if(receipt) {
        // Bind intended bytes independently of subsequent filesystem reads.
        auto hash=[](const QByteArray &bytes) { return QString::fromLatin1(QCryptographicHash::hash(bytes,QCryptographicHash::Sha256).toHex()); };
        *receipt={hash(statusBytes),hash(resultBytes)};
        if(meta.value("results.json_sha256")!=receipt->resultHash) return failure("Study result changed during publication");
    }
    if(!runs.writeArtifact(record.id,"status.json",statusBytes,true) || !runs.append(record,&why)) return fileFailure(why.isEmpty()?runs.error():why);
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
// N3 (FIX-089): per body coefficient, tension and signed Bo, null where unavailable.
QJsonObject bondDetailJson(const QMap<QString,Fluid::BondDetail> &details,bool full)
{
    auto n=[full](double value) { return std::isfinite(value)?compactNumber(QString::number(value,'g',17),full):QJsonValue(QJsonValue::Null); };
    QJsonObject out; for(auto it=details.begin();it!=details.end();++it) out[it.key()]=QJsonObject{{"coefficient",n(it->coefficient)},{"tension",n(it->tension)},{"signed",n(it->signedBond)}};
    return out;
}
const QString bondDetailText=QStringLiteral("Per body: coefficient (emitted bond_<body>), tension (emitted tension_<body>) and signed "
    "(coefficient/tension, the density-adjusted Bo by the body's own tension, negative for a body lighter than the ambient). "
    "null where unavailable; signed need not equal a typed Bo");
QJsonObject physical(const Fluid::PhysicalResults &p,bool full,bool dimensionless)
{
    auto n=[full](double value) { return std::isfinite(value)?compactNumber(QString::number(value,'g',17),full):QJsonValue(QJsonValue::Null); };
    QVector<QJsonArray> bodies,walls; QJsonObject bond;
    for(const auto &b:p.bodies) bodies.append({b.name,n(b.volume),n(b.target),n(b.pressure),n(b.height),n(b.freeArea),n(b.centroid.x),n(b.centroid.y),n(b.centroid.z)});
    for(const auto &w:p.walls) walls.append({w.name,n(w.wettedArea),n(w.contactLength),n(w.angleMean),n(w.angleMin),n(w.angleMax),n(w.normalForce)});
    for(auto it=p.bond.begin();it!=p.bond.end();++it) bond[it.key()]=n(it.value());
    const QJsonObject bondDetail=bondDetailJson(p.bondDetail,full);
    const int bodyCount=bodies.size(),wallCount=walls.size();
    if(bodyCount+wallCount>200) { bodies.clear(); walls.clear(); }
    QJsonObject result{{"bodies",table({"name","volume","target","pressure","height","free_area","centroid_x","centroid_y","centroid_z"},{{"name","1"},{"volume","m^3"},{"target","m^3"},{"pressure","Pa"},{"height","m"},{"free_area","m^2"},{"centroid_x","m"},{"centroid_y","m"},{"centroid_z","m"}},bodies)},
        {"walls",table({"name","wetted_area","contact_length","angle_mean","angle_min","angle_max","normal_force"},{{"name","1"},{"wetted_area","m^2"},{"contact_length","m"},{"angle_mean","deg"},{"angle_min","deg"},{"angle_max","deg"},{"normal_force","N"}},walls)},
        {"body_count",bodyCount},{"wall_count",wallCount},{"tables_in_file",bodyCount+wallCount>200},{"energy",n(p.energy)},{"energy_constant",n(p.energyConstant)},
        {"bond",bond},{"bond_detail",bondDetail},{"units",QJsonObject{{"energy","J"},{"energy_constant","J"},{"bond","1"}}},{"warnings",QJsonArray::fromStringList(p.warnings)}};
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
    // N1 step 3 (D-278): the field-level reading shared with the desktop report.
    const Fluid::StateFields fields=Fluid::stateFields(state);
    auto converted=[full](double n) { return std::isfinite(n)?compactNumber(QString::number(n,'g',17),full):QJsonValue(QJsonValue::Null); };
    QVector<QJsonArray> rows;
    for(auto b=study.bodyNames.cbegin();b!=study.bodyNames.cend();++b) {
        const bool validScale=std::isfinite(L) && L>0;
        const double volume=validScale?fields.volume(b.key()):NAN;
        const auto names=study.bodyMomentQuantities.value(b.key());
        QJsonArray row{b.value(),converted(volume*L*L*L)}; QVector<double> moments;
        for(int i=0;i<3;++i) {
            const QString name=names.value(i);
            const double m=validScale && !name.isEmpty()?fields.quantity(name):NAN;
            moments.append(m); row.append(converted(m*L*L*L*L));
        }
        for(double m:moments) row.append(converted(volume>0?m*L/volume:NAN));
        rows.append(row);
    }
    const QString volume=dimensionless?"1":"m^3",moment=dimensionless?"1":"m^4",length=dimensionless?"1":"m";
    return table({"name","volume","M_x","M_y","M_z","centroid_x","centroid_y","centroid_z"},
                 {{"name","1"},{"volume",volume},{"M_x",moment},{"M_y",moment},{"M_z",moment},{"centroid_x",length},{"centroid_y",length},{"centroid_z",length}},rows);
}
ToolResult recordStudyRun(SessionManager &s,RunStore &runs,RunRecord record,const QString &key,const QString &transcript,const QJsonObject &state,ToolResult output,double elapsed,StudyReceipt *receipt)
{ return recordRun(s,runs,record,key,transcript,state,output,elapsed,receipt); }
void awaitStudyReady(SessionManager &s,Workspace *w,ToolContext ctx,std::function<void(QString)> done)
{ loaded(s,w,ctx,done); }
bool writeStudyFile(SessionManager &s,const QString &path,const QByteArray &bytes,bool overwrite,QString *why,const QString &budgetRoot)
{ return store(s,path,bytes,overwrite,why,budgetRoot); }
bool writeStudyFiles(SessionManager &s,const QList<StudyWrite> &group,bool overwrite,QString *why,const QString &budgetRoot)
{ return storeGroup(s,group,overwrite,why,budgetRoot); }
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
        if(name=="design_generate") s.outputSchema=objectSchema({{"path",prop("string",{})},{"design_sha256",prop("string",{})},{"diagnostics",prop("object",{})},{"scales",prop("object",{})},{"bond",prop("object","Emitted bond_<body> coefficients (gravity energy coefficient; D-270 scales a direct dimensionless Bo by the body tension)")},{"bond_detail",prop("object",bondDetailText)},{"bond_requested",QJsonObject{{"type",QJsonArray{"number","string","null"}},{"description","The design's typed dimensionless Bond number; null when gravity is off or Bond is not given directly"}}}}, {"path","design_sha256","diagnostics","scales","bond"});
        else if(name=="design_apply") s.outputSchema=objectSchema({{"applied",prop("boolean",{})},{"datafile_sha256",prop("string",{})},{"design_sha256",prop("string",{})},{"model_generation",prop("string",{})}}, {"applied","design_sha256","model_generation"});
        else {
            const QJsonObject real{{"type",QJsonArray{"number","string","null"}}};
            s.outputSchema=objectSchema({{"bodies",prop("object",{})},{"walls",prop("object",{})},{"moments",prop("object",{})},{"body_count",prop("integer",{})},{"wall_count",prop("integer",{})},{"tables_in_file",prop("boolean",{})},
                {"energy",real},{"energy_constant",real},{"bond",prop("object","Signed density-adjusted Bo per body: coefficient over the body tension (tension 1 when absent)")},{"bond_detail",prop("object",bondDetailText)},{"units",prop("object",{})},{"warnings",prop("array",{})},{"provenance",prop("object",{})},{"usage_recorded",prop("boolean",{})}},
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
            // In an attached window, a design applied with the window's own
            // Apply is applied for these tools too.
            if(name=="results_get" || name=="design_solve") {
                const auto current=applied->value(id);
                if(!applied->contains(id) || current.generation!=w->generation() || !current.design.sameDocument(*d)) {
                    const auto file=w->adoptHostApply(); QFile loaded(file);
                    if(!file.isEmpty() && w->appliedStudy && w->appliedDesign && loaded.open(QIODevice::ReadOnly))
                        (*applied)[id]={*w->appliedDesign,*w->appliedStudy,w->appliedGeneration,file,
                                        QString::fromLatin1(QCryptographicHash::hash(loaded.readAll(),QCryptographicHash::Sha256).toHex())};
                }
            }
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
                            // The frozen results.json keeps the solve-time replay field; project the current verdict (N5).
                            const auto evidence=runs->replayEvidence(*cached); for(auto e=evidence.begin();e!=evidence.end();++e) (*result)[e.key()]=e.value();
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
                const auto source=applied->value(id);
                // A film study (no fluid body) generates no fluid_report; calling it is a syntax error.
                if(source.study.bodyNames.isEmpty()) { reply(failure("The applied design has no fluid body, so its model defines no fluid_report; read energy and area with state_get")); return; }
                const QString path=uniquePath(sessions,"report.txt");
                if(!store(sessions,path,{},false,&why) || !sessions.policy.canRead(path,&why)) { reply(fileFailure(why)); return; }
                const auto command="{ "+Actions::find("fluid.report")->commandTemplate+"; } >>> "+Actions::quoteString(path);
                const bool full=a.value("precision")==QJsonValue("full");
                QPointer<SessionManager> owner(&sessions);
                runWorkspaceCommand(sessions,id,command,ctx,[&sessions,owner,w,source,path,full,reply,id,ctx](const ToolResult &run) mutable {
                    if(!owner) return;
                    const auto originalReply=reply;
                    reply=[originalReply,run](ToolResult result) { if(run.structured.value("usage_recorded")==QJsonValue(false)) result.structured["usage_recorded"]=false; originalReply(result); };
                    if(run.isError) { reply(run); return; }
                    if(ctx.cancelled()) { reply(failure("Cancelled")); return; }
                    if(!w || w->generation()!=source.generation) { reply(failure("Model changed during report")); return; }
                    QString why; QFile file(path);
                    if(!sessions.policy.canRead(path,&why) || !file.open(QIODevice::ReadOnly) || file.size()>16*1024*1024) { reply(failure("Cannot read bounded report file: "+why)); return; }
                    const auto report=Fluid::parseReport(QString::fromUtf8(file.readAll()));
                    const auto coverage=Fluid::reportCoverage(report,source.study);
                    if(!report.errors.isEmpty() || !coverage.isEmpty()) { reply(failure("Incomplete generated report: "+(report.errors.isEmpty()?coverage:report.errors.join("; ")))); return; }
                    w->queryNumericalState([&sessions,owner,w,source,report,full,path,reply,id,ctx](QJsonObject state,QString error) {
                        if(!owner) return;
                        if(ctx.cancelled()) { reply(failure("Cancelled")); return; }
                        if(!error.isEmpty() || !w || w->generation()!=source.generation) { reply(failure(error.isEmpty()?"Model changed during report":error)); return; }
                        auto p=Fluid::toPhysical(source.study,state,report); p.warnings.append(source.study.warnings); p.warnings.removeDuplicates();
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
                        if(!storeGroup(sessions,{{csv,csvBytes},{sidecar,QJsonDocument(meta).toJson()}},false,&why)) { reply(fileFailure(why)); return; }
                        auto compact=meta; compact.remove("state"); compact.remove("moments"); result["provenance"]=compact;
                        reply({result,"Generated fluid report",QJsonArray{link(csv,"text/csv"),link(sidecar,"application/json"),link(path,"text/plain")},false});
                    });
                },20,"results_get"); return;
            }
            if(!generated->contains(id) || !generated->value(id).design.sameDocument(*d)) {
                (*generated)[id]={*d,toolStudy(*d,ctx),-1,{},{}};
                QObject::connect(w.data(),&QObject::destroyed,&sessions,[generated,id] { generated->remove(id); });
            }
            const auto study=generated->value(id).study;
            const auto diag=QJsonObject{{"errors",QJsonArray::fromStringList(study.errors)},{"warnings",QJsonArray::fromStringList(study.warnings)}};
            if(!study.errors.isEmpty()) { auto result=failure(study.errors.join("; ")); result.structured["diagnostics"]=diag; reply(result); return; }
            QStringList problems; const bool hasDesign=d->hasGeometry();
            const auto bytes=Fluid::writeDesignFile(d->userText,Fluid::emitDatafile(study),hasDesign?&*d:nullptr,&problems);
            if(!problems.isEmpty()) { reply(failure(problems.join("; "))); return; }
            QString stem=d->name; stem.replace(QRegularExpression("[^A-Za-z0-9._-]"),"_"); if(stem.isEmpty()) stem="design";
            const QString path=name=="design_apply"?uniquePath(sessions,"model.fe"):sessions.policy.resolve(a.value("path").toString("designs/"+stem+".generated.fe"),sessions.project);
            if(!path.endsWith(".fe",Qt::CaseInsensitive)) { reply(failure("Expected a .fe output path")); return; }
            if(!store(sessions,path,bytes,a.value("overwrite").toBool(),&why)) { reply(fileFailure(why)); return; }
            if(name=="design_generate") {
                auto number=[](double v) { return compactNumber(QString::number(v,'g',17),false); };
                QJsonObject bond; for(const auto &p:study.model.parameters) if(p.name.startsWith("bond_")) bond[p.name.mid(5)]=compactNumber(p.value,false);
                QMap<QString,double> parameters; for(const auto &p:study.model.parameters) { bool ok=false; const double v=p.value.toDouble(&ok); parameters[p.name]=ok?v:NAN; }
                const bool direct=d->units.system=="dimensionless"&&d->gravity.enabled&&!d->gravity.bond.trimmed().isEmpty();
                const bool dimensionless=d->units.system=="dimensionless";
                reply({{{"path",path},{"design_sha256",d->sha256Hex()},{"diagnostics",diag},{"scales",QJsonObject{{"L0",number(study.scales.L0)},{"sigma0",number(study.scales.sigma0)},{"g",number(study.scales.g)},{"units",QJsonObject{{"L0",dimensionless?"1":"m"},{"sigma0",dimensionless?"1":"N/m"},{"g",dimensionless?"1":"m/s^2"},{"bond","1"}}}}},{"bond",bond},{"bond_detail",bondDetailJson(Fluid::bondDetails(parameters),false)},{"bond_requested",direct?QJsonValue(compactNumber(d->gravity.bond.trimmed(),false)):QJsonValue(QJsonValue::Null)}},"Design generated",QJsonArray{link(path,"text/plain")},false}); return;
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
                    if(ctx.cancelled() || (ctx.admission->current && !ctx.admission->current())) { reply(failure("Cancelled")); return; }
                    if(!sessions.policy.canRead(path,&why) || !file.open(QIODevice::ReadOnly) || file.readAll()!=bytes) { reply(failure("Generated file changed during validation")); return; }
                    if(!w->loadModel(path,&why)) { reply(failure(why)); return; }
                    const QString command="load "+Actions::quoteString(path),origin="Agent ("+sessions.clientName+")";
                    const auto datafileHash=QString::fromLatin1(QCryptographicHash::hash(bytes,QCryptographicHash::Sha256).toHex());
                    loaded(sessions,w,ctx,[&sessions,w,id,d,study,path,datafileHash,reply,applied,command,origin](QString error) {
                        QFile loadedFile(path);
                        QString problem;
                        QCryptographicHash hash(QCryptographicHash::Sha256);
                        if(error.isEmpty() && (!sessions.policy.canRead(path,&problem)
                            || !loadedFile.open(QIODevice::ReadOnly) || !hash.addData(&loadedFile)
                            || QString::fromLatin1(hash.result().toHex())!=datafileHash))
                            error="Generated file changed during Apply";
                        sessions.record(id,{{"command",command},{"origin",origin},{"ok",error.isEmpty()},{"outcome",error.isEmpty()?"ok":"error"}});
                        if(!error.isEmpty() || !w) { applied->remove(id); if(w) sessions.close(id); reply(failure(error.isEmpty()?"Session closed":error)); return; }
                        (*applied)[id]={*d,study,w->generation(),path,datafileHash};
                        w->appliedStudy=std::make_shared<Fluid::GeneratedStudy>(study);
                        w->appliedDesign=*d; w->appliedGeneration=w->generation();
                        QObject::connect(w.data(),&QObject::destroyed,&sessions,[applied,id] { applied->remove(id); });
                        reply({{{"applied",true},{"datafile_sha256",datafileHash},{"design_sha256",d->sha256Hex()},{"model_generation",QString::number(w->generation())}},"Design applied",{},false});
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
    moments.outputSchema=objectSchema({{"moments",prop("object",{})},{"body_count",prop("integer",{})},{"tables_in_file",prop("boolean",{})},{"warnings",prop("array",{})},{"provenance",prop("object",{})}}, {"moments","body_count","tables_in_file","provenance"});
    const auto reportHandler=tools.find("results_get")->handler;
    moments.handler=[reportHandler](const QJsonObject &a,ToolContext ctx,ToolReply reply) {
        reportHandler(a,ctx,[reply](ToolResult r) {
            if(!r.isError) {
                QJsonObject result; for(const auto &key:{"moments","body_count","tables_in_file","provenance"}) result[key]=r.structured[key];
                // FIX-171: a null moment carries its reason. Info-only moment quantities are
                // evaluated by a top-level v (show_volumes), not by g or recalc (D-278).
                auto warnings=r.structured["warnings"].toArray();
                bool stale=false; for(const auto &w:warnings) stale|=w.toString().contains("stale",Qt::CaseInsensitive);
                if(stale) warnings.append("Volume moments are info-only quantities: g and recalc do not evaluate them. Send a top-level v command, then call moments_get again.");
                result["warnings"]=warnings; r.structured=result; r.summary="Body volume moments";
            }
            reply(r);
        });
    }; tools.add(moments);
}
}
