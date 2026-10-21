#include "tools_study.h"
#include "tools_core.h"
#include "sessions.h"
#include "schema.h"
#include "jobs.h"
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
bool store(SessionManager &s,const QString &path,const QByteArray &bytes,bool overwrite,QString *why)
{
    if(!s.policy.canWrite(path,why)) return false;
    if(QFileInfo::exists(path) && !overwrite) { *why="overwrite"; return false; }
    qint64 used=0; QDirIterator files(s.project,QDir::Files|QDir::Hidden|QDir::NoSymLinks,QDirIterator::Subdirectories);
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
// Await a load at real engine boundaries without nesting the application's event loop.
void loaded(SessionManager &s,Workspace *workspace,ToolContext ctx,std::function<void(QString)> done)
{
    auto *timer=new QTimer(&s); timer->setInterval(20); QPointer<Workspace> w(workspace);
    QElapsedTimer elapsed; elapsed.start();
    QObject::connect(timer,&QTimer::timeout,&s,[timer,w,ctx,done,elapsed] {
        QString why;
        if(!w) why="Session closed";
        else if(ctx.cancelled()) { w->cancel(); why="Cancelled"; }
        else if(elapsed.elapsed()>10000) { w->cancel(); why="Model load timed out"; }
        else if(auto *h=dynamic_cast<HeadlessWorkspace*>(w.data()); h && !h->error().isEmpty()) why=h->error();
        else if(w->busy()) return;
        timer->stop(); timer->deleteLater(); done(why);
    }); timer->start();
}
QJsonObject physical(const Fluid::PhysicalResults &p,bool full,bool dimensionless)
{
    auto n=[full](double value) { return std::isfinite(value)?compactNumber(QString::number(value,'g',17),full):QJsonValue(QJsonValue::Null); };
    QVector<QJsonArray> bodies,walls; QJsonObject bond;
    for(const auto &b:p.bodies) bodies.append({b.name,n(b.volume),n(b.target),n(b.pressure),n(b.height),n(b.centroid.x),n(b.centroid.y),n(b.centroid.z)});
    for(const auto &w:p.walls) walls.append({w.name,n(w.wettedArea),n(w.contactLength),n(w.angleMean),n(w.angleMin),n(w.angleMax),n(w.normalForce)});
    for(auto it=p.bond.begin();it!=p.bond.end();++it) bond[it.key()]=n(it.value());
    const int bodyCount=bodies.size(),wallCount=walls.size();
    if(bodyCount+wallCount>200) { bodies.clear(); walls.clear(); }
    QJsonObject result{{"bodies",table({"name","volume","target","pressure","height","centroid_x","centroid_y","centroid_z"},{{"name","1"},{"volume","m^3"},{"target","m^3"},{"pressure","Pa"},{"height","m"},{"centroid_x","m"},{"centroid_y","m"},{"centroid_z","m"}},bodies)},
        {"walls",table({"name","wetted_area","contact_length","angle_mean","angle_min","angle_max","normal_force"},{{"name","1"},{"wetted_area","m^2"},{"contact_length","m"},{"angle_mean","deg"},{"angle_min","deg"},{"angle_max","deg"},{"normal_force","N"}},walls)},
        {"body_count",bodyCount},{"wall_count",wallCount},{"tables_in_file",bodyCount+wallCount>200},{"energy",n(p.energy)},{"energy_constant",n(p.energyConstant)},
        {"bond",bond},{"units",QJsonObject{{"energy","J"},{"energy_constant","J"},{"bond","1"}}},{"warnings",QJsonArray::fromStringList(p.warnings)}};
    if(dimensionless) {
        for(const auto &key:{"bodies","walls"}) { auto t=result.value(key).toObject(); auto units=t.value("units").toObject(); for(const auto &column:units.keys()) if(!column.startsWith("angle_")) units[column]="1"; t["units"]=units; result[key]=t; }
        result["units"]=QJsonObject{{"energy","1"},{"energy_constant","1"},{"bond","1"}};
    }
    return result;
}
}
void registerStudyTools(ToolRegistry &tools,SessionManager &sessions,EnginePool &pool,JobManager &jobs)
{
    auto applied=std::make_shared<AppliedMap>(),generated=std::make_shared<AppliedMap>(); const auto session=prop("string","Session id");
    for(const auto &name:QStringList{"design_generate","design_apply","results_get","design_solve"}) {
        ToolSpec s; s.name=name; s.title=name; s.toolset="design";
        s.description=name=="design_generate"?"Generate a design datafile with diagnostics and scales.":name=="design_apply"?"Validate a generated design in a disposable engine, then load it into the session.":name=="design_solve"?"Run an applied design's named solve schedule as a cancellable job.":"Run the generated report and return authoritative physical results with provenance.";
        s.inputSchema=name=="design_generate"?objectSchema({{"session",session},{"path",prop("string","Generated .fe path")},{"overwrite",prop("boolean","Explicit replacement approval")}}, {"session"}):
            name=="results_get"?objectSchema({{"session",session},{"precision",enumProp({"compact","full"},"Number precision")}}, {"session"}):objectSchema({{"session",session}}, {"session"});
        if(name=="design_solve") { s.toolset="jobs"; s.inputSchema=objectSchema({{"session",session},{"schedule",prop("string","Applied command or zero-argument procedure")},{"wait_s",prop("number","Initial wait, zero to twenty seconds")}}, {"session"}); }
        if(name=="design_generate") s.outputSchema=objectSchema({{"path",prop("string",{})},{"design_sha256",prop("string",{})},{"diagnostics",prop("object",{})},{"scales",prop("object",{})},{"bond",prop("object",{})}}, {"path","design_sha256","diagnostics","scales","bond"});
        else if(name=="design_apply") s.outputSchema=objectSchema({{"applied",prop("boolean",{})},{"design_sha256",prop("string",{})},{"model_generation",prop("string",{})}}, {"applied","design_sha256","model_generation"});
        else {
            const QJsonObject real{{"type",QJsonArray{"number","string","null"}}};
            s.outputSchema=objectSchema({{"bodies",prop("object",{})},{"walls",prop("object",{})},{"body_count",prop("integer",{})},{"wall_count",prop("integer",{})},{"tables_in_file",prop("boolean",{})},
                {"energy",real},{"energy_constant",real},{"bond",prop("object",{})},{"units",prop("object",{})},{"warnings",prop("array",{})},{"provenance",prop("object",{})}},
                {"bodies","walls","body_count","wall_count","tables_in_file","energy","energy_constant","bond","units","warnings","provenance"});
        }
        if(name=="design_solve") s.outputSchema=jobSchema();
        s.destructive=name=="design_apply" || name=="design_solve";
        s.handler=[&tools,&sessions,&pool,&jobs,applied,generated,name](const QJsonObject &a,ToolContext ctx,ToolReply reply) {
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
                if(jobs.runtimeSeconds()>=sessions.policy.budget.jobHours*3600) { reply({{{"needs_confirmation",true},{"kind","over_budget"}},"Project job-hour budget exhausted",{},true}); return; }
                QPointer<JobManager> manager(&jobs); QPointer<SessionManager> owner(&sessions);
                const QString job=jobs.start("design_solve",id,[&tools,&sessions,manager,owner,w,id,source,command,ctx](JobHandle &h) {
                    if(!manager || !owner || !w) { h.fail("Session closed"); return; }
                    if(w->busy() || w->generation()!=source.generation || !w->design() || !w->design()->sameDocument(source.design)) { h.fail("Applied design changed or session busy"); return; }
                    h.setCancelHandler([w] { if(w) w->cancel(); });
                    ToolContext run=ctx; run.cancelled=[manager,&h] { return !manager || h.cancelled(); };
                    auto connection=std::make_shared<QMetaObject::Connection>();
                    *connection=QObject::connect(w.data(),&Workspace::boundaryPublished,manager.data(),[&h,ctx](qint64 revision) { if(!h.cancelled()) { const auto message="Engine boundary revision "+QString::number(revision); h.setProgress(double(revision),0,message); ctx.progress(double(revision),0,message); } });
                    runWorkspaceCommand(sessions,id,command,run,[&tools,manager,&h,id,run,connection](const ToolResult &r) {
                        QObject::disconnect(*connection); if(!manager) return;
                        if(r.isError) { h.fail(r.structured.value("error").toString(r.summary),r.structured); return; }
                        if(h.cancelled()) { h.fail("Cancelled"); return; }
                        const auto *results=tools.find("results_get");
                        if(!results) { h.fail("Enable the design toolset for solve results"); return; }
                        results->handler({{"session",id}},run,[manager,&h](const ToolResult &r) {
                            if(!manager) return;
                            if(r.isError) { h.fail(r.structured.value("error").toString(r.summary),r.structured); return; }
                            auto result=r.structured; result["artifacts"]=r.extraContent; h.finish(result);
                        });
                    },sessions.policy.budget.jobHours*3600);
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
                const auto command="{ "+Actions::find("fluid.report")->commandTemplate+"; } >>> "+Actions::quoteString(path);
                const bool full=a.value("precision")==QJsonValue("full");
                QPointer<SessionManager> owner(&sessions);
                runWorkspaceCommand(sessions,id,command,ctx,[&sessions,owner,w,source,path,full,reply,id,ctx](const ToolResult &run) {
                    if(!owner) return;
                    if(run.isError) { reply(run); return; }
                    if(ctx.cancelled()) { reply(failure("Cancelled")); return; }
                    if(!w || w->generation()!=source.generation) { reply(failure("Model changed during report")); return; }
                    QString why; QFile file(path);
                    if(!sessions.policy.canRead(path,&why) || !file.open(QIODevice::ReadOnly) || file.size()>16*1024*1024) { reply(failure("Cannot read bounded report file: "+why)); return; }
                    const auto report=Fluid::parseReport(QString::fromUtf8(file.readAll()));
                    if(!report.errors.isEmpty() || report.bodies.size()!=source.study.bodyNames.size()) { reply(failure("Incomplete generated report: "+report.errors.join("; "))); return; }
                    w->queryState([&sessions,owner,w,source,report,full,path,reply,id,ctx](QJsonObject state,QString error) {
                        if(!owner) return;
                        if(ctx.cancelled()) { reply(failure("Cancelled")); return; }
                        if(!error.isEmpty() || !w || w->generation()!=source.generation) { reply(failure(error.isEmpty()?"Model changed during report":error)); return; }
                        auto p=Fluid::toPhysical(source.study,state,report); p.warnings.append(source.study.warnings); p.warnings.removeDuplicates();
                        if(state.value("detail_truncated").toBool()) p.warnings.append("Published state detail was truncated; unavailable values are null.");
                        auto result=physical(p,full,source.design.units.system=="dimensionless");
                        const Fluid::ReportSource provenance{source.design.id,source.design.name,source.design.sha256Hex(),source.design.units,QDateTime::currentDateTimeUtc(),id,quint64(source.generation),quint64(w->revision())};
                        const QString csv=path+".csv",sidecar=csv+".json"; QString why;
                        const QJsonObject meta{{"design_sha256",provenance.designHash},{"datafile_sha256",source.datafileHash},{"engine_build",w->engineBuild()},{"model_generation",QString::number(source.generation)},{"state_revision",QString::number(w->revision())},{"session",id},{"state",state}};
                        if(!store(sessions,csv,Fluid::toCsv(p,provenance),false,&why) || !store(sessions,sidecar,QJsonDocument(meta).toJson(),false,&why)) { reply(fileFailure(why)); return; }
                        auto compact=meta; compact.remove("state"); result["provenance"]=compact;
                        reply({result,"Generated fluid report",QJsonArray{link(csv,"text/csv"),link(sidecar,"application/json"),link(path,"text/plain")},false});
                    });
                }); return;
            }
            if(!generated->contains(id) || !generated->value(id).design.sameDocument(*d)) {
                (*generated)[id]={*d,Fluid::generate(*d),-1,{},{}};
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
                worker->queryState([&sessions,owner,&pool,worker,w,id,d,study,path,bytes,ctx,reply,applied](QJsonObject state,QString error) {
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
                        QObject::connect(w.data(),&QObject::destroyed,&sessions,[applied,id] { applied->remove(id); });
                        reply({{{"applied",true},{"design_sha256",d->sha256Hex()},{"model_generation",QString::number(w->generation())}},"Design applied",{},false});
                    });
                });
            });
        }; tools.add(s);
    }
}
}
