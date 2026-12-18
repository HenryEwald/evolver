#include "sweepplan.h"
#include "interactive.h"
#include "tools_study.h"
#include "tools_core.h"
#include "sessions.h"
#include "jobs.h"
#include "../jobstate.h"
#include "runstore.h"
#include "schema.h"
#include "../actions.h"
#include "../fluid/generator.h"
#include <QCryptographicHash>
#include <QJsonDocument>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QUrl>
#include <cmath>
namespace Mcp {
std::optional<SweepPlan> planSweep(const Fluid::FluidDesign &design,const QJsonObject &spec,int maximum,QString *error,const ToolContext &ctx)
{
    auto fail=[&](const QString &why)->std::optional<SweepPlan> { *error=why; return {}; };
    if(maximum<1) return fail("over_budget");
    SweepPlan p; const auto combine=spec.value("combine").toString("grid"),start=spec.value("start").toString("cold");
    if(!QStringList{"grid","zip"}.contains(combine) || !QStringList{"cold","warm"}.contains(start)) return fail("Invalid combine or start");
    p.warm=start=="warm"; const auto parallel=spec.value("parallel");
    if(!parallel.isUndefined() && (!parallel.isDouble() || parallel.toDouble()!=parallel.toInt() || parallel.toInt()<1)) return fail("parallel must be a positive integer");
    // A serial executor respects every requested concurrency ceiling, including warm order.
    p.parallel=1;
    QVector<QVector<double>> axes; const auto parameters=spec.value("parameters").toArray();
    if(parameters.isEmpty()) return fail("At least one parameter is required");
    for(const auto &entry:parameters) {
        if(!entry.isObject()) return fail("Expected parameter object");
        const auto axis=entry.toObject(); const auto name=axis.value("name").toString();
        if(p.names.contains(name)) return fail("Duplicate parameter: "+name);
        const Fluid::DesignParameter *parameter=nullptr; for(const auto &v:design.parameters) if(v.name==name) parameter=&v;
        if(!parameter || !QRegularExpression("^[A-Za-z_][A-Za-z0-9_]*$").match(name).hasMatch()) return fail("Unknown design parameter: "+name);
        if(p.warm && !parameter->runtime) return fail("Warm sweeps require runtime parameters only");
        const int forms=int(axis.contains("values"))+int(axis.contains("linspace"))+int(axis.contains("logspace"));
        if(forms!=1) return fail("Choose exactly one values, linspace or logspace");
        QVector<double> values;
        if(axis.contains("values")) {
            if(!axis.value("values").isArray()) return fail("values must be an array");
            for(const auto &v:axis.value("values").toArray()) { if(!v.isDouble() || !std::isfinite(v.toDouble())) return fail("Expected finite numeric values"); values.append(v.toDouble()); if(values.size()>maximum) return fail("over_budget"); }
        } else {
            const bool log=axis.contains("logspace"); const auto range=axis.value(log?"logspace":"linspace").toArray();
            if(range.size()!=3 || !range[0].isDouble() || !range[1].isDouble() || !range[2].isDouble() || !std::isfinite(range[0].toDouble()) || !std::isfinite(range[1].toDouble()) || range[2].toDouble()!=range[2].toInt() || range[2].toInt()<1) return fail("Expected [a,b,positive integer n]");
            const int n=range[2].toInt(); if(n>maximum) return fail("over_budget");
            for(int i=0;i<n;++i) { const double fraction=n==1?0:double(i)/(n-1),a=range[0].toDouble(),b=range[1].toDouble(); const double x=(1-fraction)*a+fraction*b,value=log?std::pow(10.0,x):x; if(!std::isfinite(value)) return fail("Non-finite expanded value"); values.append(value); }
        }
        if(values.isEmpty()) return fail("Parameter values cannot be empty");
        axes.append(values); p.names.append(name); p.runtime.append(parameter->runtime);
    }
    qint64 count=combine=="zip"?axes[0].size():1;
    for(const auto &axis:axes) { if(combine=="zip") { if(axis.size()!=count) return fail("Zip axes must have equal lengths"); } else { if(count>maximum/axis.size()) return fail("over_budget"); count*=axis.size(); } }
    if(count>maximum) return fail("over_budget");
    for(int i=0;i<count;++i) { QVector<double> row(axes.size()); qint64 remainder=i; for(int j=axes.size()-1;j>=0;--j) { row[j]=axes[j][combine=="zip"?i:remainder%axes[j].size()]; if(combine=="grid") remainder/=axes[j].size(); } p.points.append(row); }
    const auto generated=toolStudy(design,ctx); if(!generated.errors.isEmpty()) return fail(generated.errors.join("; "));
    const auto schedule=spec.value("schedule").toString("fluid_solve"); const auto *v=generated.program.variableNamed(schedule);
    if(v && QRegularExpression("^[A-Za-z_][A-Za-z0-9_]*$").match(schedule).hasMatch()) { if(v->role=="command") p.command=schedule; else if(v->role=="procedure") { const auto *d=generated.program.definitionOf(v->authorId); if(d && d->parameters.isEmpty()) p.command=schedule+"()"; } }
    if(p.command.isEmpty()) return fail("Unknown or parameterized solve schedule");
    if(spec.contains("outputs") && !spec.value("outputs").isArray()) return fail("outputs must be an array");
    p.outputs=spec.value("outputs").toArray();
    for(const auto &v:p.outputs) if(!v.isString() || !QStringList{"energy","body_volumes","body_pressures"}.contains(v.toString())) return fail("Unknown output selector");
    return p;
}
namespace {
ToolResult errorResult(const QString &why) { return {{{"error",why}},why,{},true}; }
QJsonObject fileLink(const QString &path,const QString &mime) { return {{"type","resource_link"},{"uri",QUrl::fromLocalFile(path).toString()},{"name",QFileInfo(path).fileName()},{"mimeType",mime}}; }
QByteArray csvRow(const QStringList &row) { QStringList cells; for(auto x:row) { x.replace('"',"\"\""); cells.append('"'+x+'"'); } return (cells.join(',')+"\r\n").toUtf8(); }
struct SweepExecution:std::enable_shared_from_this<SweepExecution> {
    ToolRegistry &tools; SessionManager &sessions; EnginePool &pool; JobManager &jobs; JobHandle &job;
    QPointer<SessionManager> owner; QPointer<JobManager> manager; QPointer<Workspace> worker;
    Fluid::FluidDesign original,current; SweepPlan plan; QJsonObject spec; ToolContext context;
    RunStore store; QString sweepId,workerId,commands; RunRecord record; QByteArray model,csv;
    QJsonArray rows; int point=0,failed=0,stopped=0; double began=0; bool closing=false;
    SweepExecution(ToolRegistry &t,SessionManager &s,EnginePool &p,JobManager &j,JobHandle &h):tools(t),sessions(s),pool(p),jobs(j),job(h),owner(&s),manager(&j),store(s.project) {}
    bool live() const { return owner && manager; }
    bool cancelled() const { return !live() || job.cancelled(); }
    void failJob(const QString &why) { job.fail(why,why=="over_budget" || why.startsWith("budget:")?QJsonObject{{"needs_confirmation",true},{"kind","over_budget"}}:QJsonObject{}); }
    void call(const QString &name,QJsonObject args,ToolReply done) {
        if(!live()) return;
        const auto *tool=tools.find(name); if(!tool) { done(errorResult("Enable design/core toolsets for sweeps")); return; }
        QString why; if(!validateArgs(tool->inputSchema,args,&why)) { done(errorResult(why)); return; }
        tool->handler(args,context,done);
    }
    void close(std::function<void()> done) {
        if(!live()) return;
        if(!worker) { done(); return; }
        auto self=shared_from_this(); closing=true;
        QObject::connect(worker.data(),&QObject::destroyed,owner.data(),[self,done] { if(self->live()) { self->closing=false; self->worker=nullptr; self->workerId.clear(); done(); } });
        sessions.close(workerId);
    }
    void stop(const QString &error={}) {
        auto self=shared_from_this(); close([self,error] {
            if(!self->live()) return;
            const int finished=int(self->rows.size())-self->stopped;
            QJsonObject meta{{"spec",self->spec},{"design_sha256",self->original.sha256Hex()},{"engine_build",self->record.engineBuild},{"columns",self->columns()},
                {"parallel_actual",1},{"points",self->plan.points.size()},{"completed",finished},{"failed",self->failed},{"stopped",self->stopped},{"cancelled",self->job.cancelled()},{"error",error},{"rows",self->rows}};
            const bool ok=self->store.writeArtifact(self->sweepId,"sweep.json",QJsonDocument(meta).toJson(),true) && self->store.writeArtifact(self->sweepId,"sweep.csv",self->csv,true);
            if(!ok) { self->failJob(self->store.error()); return; }
            auto status=self->store.readJson(self->sweepId,"status.json");
            if(!status) { self->failJob(self->store.error()); return; }
            // U3: one rule for the run folder and the job (D-272).
            const auto terminal=Jobs::classifyParts(self->job.cancelled(),!error.isEmpty(),self->failed,finished);
            (*status)["status"]=Jobs::persistedWord(terminal);
            // Point records account for execution; this container adds no duplicate charge.
            (*status)["elapsed_s"]=0;
            if(!self->store.writeArtifact(self->sweepId,"status.json",QJsonDocument(*status).toJson(),true)) { self->failJob(self->store.error()); return; }
            QJsonObject result{{"sweep_id",self->sweepId},{"points",self->plan.points.size()},{"completed",finished},{"failed",self->failed},{"stopped",self->stopped},{"partial",terminal==Jobs::Terminal::Partial},
                {"error",error},{"artifacts",QJsonArray{fileLink(self->store.artifactPath(self->sweepId,"sweep.csv"),"text/csv"),fileLink(self->store.artifactPath(self->sweepId,"sweep.json"),"application/json")}}};
            if(error=="over_budget" || error.startsWith("budget:")) { result["needs_confirmation"]=true; result["kind"]="over_budget"; }
            self->job.finish(result);
        });
    }
    QJsonObject columns() const {
        QJsonObject c{{"status","1"},{"energy","engine_energy"},{"converged","1"},{"convergence_known","1"},{"run_id","1"},{"body_volumes","m^3"},{"body_pressures","Pa"}};
        if(original.units.system=="dimensionless") { c["body_volumes"]="1"; c["body_pressures"]="1"; }
        for(const auto &name:plan.names) c[name]="unspecified";
        return c;
    }
    void next() {
        if(!live()) return;
        if(cancelled() || point>=plan.points.size()) { stop(); return; }
        began=job.elapsedSeconds(); QString folder; record={}; record.id=store.create("sweep_point",&folder);
        if(record.id.isEmpty()) { stop(store.error()); return; }
        record.kind="sweep_point"; record.target=spec.value("target").toString(); record.time=QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs); record.schedule=plan.command; record.replay="not_run";
        QJsonObject values; current=original;
        for(int i=0;i<plan.names.size();++i) { const auto text=QString::number(plan.points[point][i],'g',17); values[plan.names[i]]=text; if(!plan.runtime[i]) for(auto &p:current.parameters) if(p.name==plan.names[i]) p.expression=text; }
        record.designSha256=current.sha256Hex(); record.paramsJson=QString::fromUtf8(QJsonDocument(values).toJson(QJsonDocument::Compact));
        auto self=shared_from_this();
        if(plan.warm && worker) { execute(); return; }
        QString why; auto *raw=pool.acquire(&why);
        if(!raw) { failPoint(errorResult(why)); return; }
        worker=raw; workerId=sessions.addWorkspace(raw); commands.clear();
        awaitStudyReady(sessions,raw,context,[self](QString why) {
            if(!self->live()) return;
            if(!why.isEmpty()) { self->failPoint(errorResult(why)); return; }
            if(!self->worker || !self->worker->replaceDesign(self->current,"Agent sweep",&why)) { self->failPoint(errorResult(why.isEmpty()?"Worker closed":why)); return; }
            self->call("design_generate",{{"session",self->workerId},{"path",self->store.artifactPath(self->record.id,"model.fe")}},[self](const ToolResult &r) {
            if(!self->live()) return;
            if(r.isError) { self->failPoint(r); return; }
            self->call("design_apply",{{"session",self->workerId}},[self](const ToolResult &r) { if(!self->live()) return; if(r.isError) self->failPoint(r); else self->execute(); });
            });
        });
    }
    void execute() {
        if(!live()) return;
        if(!worker || cancelled()) { failPoint(errorResult("Cancelled or closed worker")); return; }
        record.engineBuild=worker->engineBuild(); QString why;
        if(plan.warm && point>0 && !store.writeArtifact(record.id,"model.fe",model)) { failPoint(errorResult(store.error())); return; }
        if(model.isEmpty() || !plan.warm) { QFile f(store.artifactPath(record.id,"model.fe")); if(!sessions.policy.canRead(f.fileName(),&why) || !f.open(QIODevice::ReadOnly)) { failPoint(errorResult("Cannot read generated source")); return; } model=f.readAll(); }
        for(int i=0;i<plan.names.size();++i) if(plan.runtime[i]) commands+=plan.names[i]+" := "+QString::number(plan.points[point][i],'g',17)+";\n";
        const auto step=commands.size(); commands+=plan.command+"\nprintf \"EVOLVER_REPLAY_ENERGY %21.17g\\n\", total_energy\n";
        if(!store.writeArtifact(record.id,"run.cmd",commands.toUtf8())) { failPoint(errorResult(store.error())); return; }
        auto status=store.readJson(record.id,"status.json"); if(!status) { failPoint(errorResult(store.error())); return; }
        (*status)["status"]="running"; if(!store.writeArtifact(record.id,"status.json",QJsonDocument(*status).toJson(),true)) { failPoint(errorResult(store.error())); return; }
        // Warm executes only this point; replay contains the full preceding history.
        QString launch;
        if(plan.warm && point>0) {
            QString assignments; for(int i=0;i<plan.names.size();++i) assignments+=plan.names[i]+" := "+QString::number(plan.points[point][i],'g',17)+";\n";
            launch=assignments+commands.mid(step);
        } else launch="read "+Actions::quoteString(store.artifactPath(record.id,"run.cmd"));
        auto self=shared_from_this();
        runWorkspaceCommand(sessions,workerId,launch,context,[self](const ToolResult &r) {
            if(!self->live()) return;
            if(r.isError || !self->worker) { self->failPoint(r.isError?r:errorResult("Worker closed")); return; }
            self->call("results_get",{{"session",self->workerId},{"precision","full"}},[self](const ToolResult &r) {
                if(!self->live()) return;
                if(r.isError || !self->worker) { self->failPoint(r.isError?r:errorResult("Worker closed")); return; }
                self->worker->queryNumericalState([self,r](QJsonObject state,QString why) { if(!self->live()) return; if(!why.isEmpty()) self->failPoint(errorResult(why)); else self->savePoint(r,state); });
            });
        },sessions.policy.budget.jobHours*3600);
    }
    void failPoint(ToolResult r) { r.isError=true; if(cancelled()) r.structured["cancelled"]=true; savePoint(r,{}); }
    void savePoint(ToolResult r,QJsonObject state) {
        if(!live()) return;
        bool energyOk=false; const double energy=state.value("total_energy").toString().toDouble(&energyOk);
        if(!r.isError && (!energyOk || !std::isfinite(energy))) r=errorResult("Engine energy unavailable or non-finite");
        const bool error=r.isError; auto self=shared_from_this(); const auto transcript=worker?worker->transcriptPath():QString();
        auto publish=[self,r,state,error,transcript]() mutable {
            if(!self->live()) return;
            // Failed setup still leaves a complete, inspectable artifact set.
            if(!QFileInfo::exists(self->store.artifactPath(self->record.id,"model.fe"))) self->store.writeArtifact(self->record.id,"model.fe",{});
            if(!QFileInfo::exists(self->store.artifactPath(self->record.id,"run.cmd"))) self->store.writeArtifact(self->record.id,"run.cmd",{});
            auto provenance=r.structured.value("provenance").toObject(); provenance["commands_sha256"]=self->store.artifactHash(self->record.id,"run.cmd"); r.structured["provenance"]=provenance;
            const auto saved=recordStudyRun(self->sessions,self->store,self->record,{},transcript,state,r,self->job.elapsedSeconds()-self->began);
            if(saved.structured.value("run_id")!=self->record.id) { self->stop(saved.summary); return; }
            QStringList row; for(const auto v:self->plan.points[self->point]) row.append(QString::number(v,'g',17));
            QJsonObject volumes,pressures;
            for(const auto &v:r.structured.value("bodies").toObject().value("rows").toArray()) { const auto b=v.toArray(); if(b.size()<4) continue; volumes[b[0].toString()]=b[1]; pressures[b[0].toString()]=b[3]; }
            // U3: a point the user stopped is recorded as cancelled, not as a failed part.
            const bool stopped=error && r.structured.value("cancelled").toBool();
            const QString word=stopped?"cancelled":error?"failed":"ok";
            row.append({word,state.value("total_energy").toString(),QString::fromUtf8(QJsonDocument(volumes).toJson(QJsonDocument::Compact)),QString::fromUtf8(QJsonDocument(pressures).toJson(QJsonDocument::Compact)),"false","false",self->record.id}); self->csv+=csvRow(row);
            self->rows.append(QJsonObject{{"point",self->point},{"run_id",self->record.id},{"status",word}}); if(stopped) ++self->stopped; else if(error) ++self->failed;
            ++self->point; self->job.setProgress(self->point,self->plan.points.size(),"Sweep points completed");
            if(!self->store.writeArtifact(self->sweepId,"sweep.csv",self->csv,true)) { self->stop(self->store.error()); return; }
            if(error) self->stop(r.summary); else QTimer::singleShot(0,self->owner.data(),[self] { self->next(); });
        };
        if(!plan.warm || error || point+1==plan.points.size()) close(publish); else publish();
    }
};
}
void registerSweepTools(ToolRegistry &tools,SessionManager &sessions,EnginePool &pool,JobManager &jobs)
{
    ToolSpec t; t.name="sweep_run"; t.title=t.name; t.toolset="jobs"; t.destructive=true;
    t.description="Run a cold or ordered warm parameter sweep as a job and retain per-point evidence.";
    t.inputSchema=objectSchema({{"session",prop("string",{})},{"design",prop("object",{})},{"parameters",prop("array",{})},{"combine",enumProp({"grid","zip"},{})},{"start",enumProp({"cold","warm"},{})},{"schedule",prop("string",{})},{"parallel",prop("integer",{})},{"outputs",prop("array",{})},{"target",prop("string",{})}}, {"parameters"}); t.outputSchema=jobSchema();
    t.handler=[&tools,&sessions,&pool,&jobs](const QJsonObject &a,ToolContext ctx,ToolReply reply) {
        if(a.contains("session")==a.contains("design")) { reply(errorResult("Choose exactly one design or session")); return; }
        QString why; std::optional<Fluid::FluidDesign> design;
        if(a.contains("session")) { const auto *w=sessions.find(a.value("session").toString()); if(w && !w->busy()) design=w->design(); else why="Unknown or busy session"; }
        else design=Fluid::FluidDesign::fromJson(a.value("design").toObject(),&why);
        if(!design) { reply(errorResult(why.isEmpty()?"Session has no design":why)); return; }
        const auto plan=planSweep(*design,a,sessions.policy.budget.sweepPoints,&why,ctx);
        if(!plan) { if(why=="over_budget") reply({{{"needs_confirmation",true},{"kind","over_budget"}},"Sweep point budget exceeded",{},true}); else reply(errorResult(why)); return; }
        const auto id=jobs.start("sweep_run",a.value("session").toString(),[&tools,&sessions,&pool,&jobs,a,ctx,design,plan](JobHandle &h) {
            auto run=std::make_shared<SweepExecution>(tools,sessions,pool,jobs,h); run->original=*design; run->plan=*plan; run->spec=a; run->store.diskGb=sessions.policy.budget.diskGb;
            QString folder; run->sweepId=run->store.create("sweep",&folder); if(run->sweepId.isEmpty()) { h.fail(run->store.error()); return; }
            auto columns=plan->names; columns.append({"status","energy","body_volumes","body_pressures","converged","convergence_known","run_id"}); run->csv=csvRow(columns);
            run->context=ctx; run->context.jobUsage=true; std::weak_ptr<SweepExecution> weak=run;
            run->context.cancelled=[weak] { const auto r=weak.lock(); return !r || r->cancelled(); };
            h.setCancelHandler([weak] { if(const auto r=weak.lock()) if(r->worker) r->worker->cancel(); });
            run->next();
        });
        reply({jobJson(*jobs.status(id),true),"Sweep queued",{},false});
    }; t.handler=interactiveGeneration(t.handler,sessions,t.name); tools.add(t);
}
}
