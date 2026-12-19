#include "sweepplan.h"
#include "sweepattempts.h"
#include "interactive.h"
#include "tools_study.h"
#include "tools_core.h"
#include "sessions.h"
#include "jobs.h"
#include "headlessworkspace.h"
#include "../jobstate.h"
#include "runstore.h"
#include "schema.h"
#include "../actions.h"
#include "../fluid/generator.h"
#include "../fluid/datafiledoc.h"
#include "../fluid/templates.h"
#include <QCryptographicHash>
#include <QJsonDocument>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QUrl>
#include <algorithm>
#include <cmath>
namespace Mcp {
std::optional<SweepPlan> planSweep(const Fluid::FluidDesign &design,const QJsonObject &spec,int maximum,QString *error,const ToolContext &ctx)
{
    auto fail=[&](const QString &why)->std::optional<SweepPlan> { *error=why; return {}; };
    if(spec.contains("silence_s")) {
        const auto seconds=spec.value("silence_s").toDouble();
        if(!std::isfinite(seconds) || seconds<=0) return fail("silence_s must be positive");
    }
    if(maximum<1) return fail("over_budget");
    SweepPlan p; const auto combine=spec.value("combine").toString("grid"),start=spec.value("start").toString("cold");
    if(!QStringList{"grid","zip"}.contains(combine) || !QStringList{"cold","warm"}.contains(start)) return fail("Invalid combine or start");
    if(start=="warm" && spec.value("retry_once").toBool()) return fail("Retry requires cold start");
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
// The bundled plate example has no file dependencies. Rebuild from that
// document, admitting only numeric parameters and inert identifier tokens.
// A generated read section alone says nothing about dependency closure.
bool closedColdSource(const Fluid::FluidDesign &d,const SweepPlan &p,int point,const QByteArray &model,const QString &commands)
{
    if(p.warm || !d.userText.isEmpty() || !d.references.isEmpty() || model.isEmpty()
        || point<0 || point>=p.points.size() || p.names.isEmpty()
        || p.names.size()!=p.runtime.size() || p.names.size()!=p.points[point].size()
        || (p.command!="fluid_solve" && p.command!="fluid_report()")) return false;
    QString why;
    auto base=Fluid::loadTemplate(":/fluid/templates/01-sessile-drop.fe",&why);
    static const QRegularExpression token("\\A[A-Za-z0-9_-]+\\z"),name("\\A[A-Za-z_][A-Za-z0-9_]*\\z");
    if(!base || !token.match(d.id).hasMatch() || d.parameters.size()<base->parameters.size()) return false;
    base->id=d.id;
    base->userText.clear();
    QSet<QString> seen;
    for(int i=0;i<d.parameters.size();++i) {
        const auto &v=d.parameters[i];
        bool ok=false;
        const double value=v.expression.toDouble(&ok);
        if(!ok || !std::isfinite(value) || QString::number(value,'g',17)!=v.expression
            || !token.match(v.id).hasMatch() || !name.match(v.name).hasMatch()
            || seen.contains(v.name.toLower())) return false;
        seen.insert(v.name.toLower());
        if(i<base->parameters.size()) base->parameters[i].expression=v.expression;
        else base->parameters.append(v);
    }
    if(base->toJson()!=d.toJson()) return false;
    QString expected;
    for(int i=0;i<p.names.size();++i) {
        const double value=p.points[point][i];
        if(!std::isfinite(value) || p.names.indexOf(p.names[i])!=i) return false;
        const QString text=QString::number(value,'g',17);
        const auto &params=base->parameters;
        auto it=std::find_if(params.cbegin(),params.cend(),[&](const auto &v){return v.name==p.names[i];});
        if(it==params.cend() || it->runtime!=p.runtime[i]) return false;
        if(it->runtime) expected+=it->name+" := "+text+";\n";
        else if(it->expression!=text) return false;
    }
    expected+=p.command+"\nprintf \"EVOLVER_REPLAY_ENERGY %21.17g\\n\", total_energy\n";
    if(expected!=commands) return false;
    const auto study=Fluid::generate(*base);
    if(!study.errors.isEmpty()) return false;
    QStringList problems;
    const auto bytes=Fluid::writeDesignFile({},Fluid::emitDatafile(study),&*base,&problems);
    return problems.isEmpty() && bytes==model;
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
    SweepAttempts attempts;
    QString specHash,reservationHash,step,appliedHash,dispatchHash,engineHash;
    QString predecessor;
    QJsonObject priorHashes;
    QString evidenceHash(const QString &id,const QString &name) {
        QString why;
        if(!sessions.policy.canRead(store.artifactPath(id,name),&why)) return {};
        return store.artifactHash(id,name);
    }
    bool predecessorIntact() {
        if(!plan.warm || point==0) return true;
        if(predecessor.isEmpty() || predecessor!=rows.last().toObject().value("run_id").toString()) return false;
        for(auto it=priorHashes.begin();it!=priorHashes.end();++it)
            if(it.value().toString().isEmpty() || evidenceHash(predecessor,it.key())!=it.value().toString()) return false;
        return !priorHashes.isEmpty();
    }
    static QString digest(const QByteArray &bytes) {
        return QString::fromLatin1(QCryptographicHash::hash(bytes,QCryptographicHash::Sha256).toHex());
    }
    QString persist(const QString &id,const QString &name,const QJsonObject &object,QString &hash) {
        const auto bytes=QJsonDocument(object).toJson();
        hash=digest(bytes);
        if(!store.writeArtifact(id,name,bytes)) return store.error();
        if(evidenceHash(id,name)!=hash) return "Cannot verify "+name;
        return {};
    }
    QString freeze() {
        auto resolved=spec;
        resolved.remove("session");
        resolved["design"]=original.toJson();
        return persist(sweepId,"spec.json",{{"format_version",1},{"sweep_id",sweepId},
            {"spec",resolved},{"user_text_base64",QString::fromLatin1(original.userText.toBase64())},
            {"design_sha256",original.sha256Hex()},{"command",plan.command},
            {"points",plan.points.size()},{"parallel_actual",1}},specHash);
    }
    QJsonObject failureRecord;
    struct FailedAttempt {
        QJsonObject receipt, hashes;
        QString engine;
    };
    std::optional<FailedAttempt> previous;
    bool retryIntact() {
        if(!previous) return true;
        const auto id=previous->receipt.value("run_id").toString();
        const auto &hashes=previous->hashes;
        for(auto it=hashes.begin();it!=hashes.end();++it)
            if(it.value().toString().isEmpty() || evidenceHash(id,it.key())!=it.value().toString()) return false;
        return evidenceHash(sweepId,"spec.json")==specHash
            && engineHash==previous->engine && pool.matchesBuild(engineHash)
            && hashes.value("model.fe")==digest(model) && hashes.value("run.cmd")==digest(commands.toUtf8())
            && closedColdSource(current,plan,point,model,commands);
    }
    bool failureIntact() {
        return !failureRecord.value("status_sha256").toString().isEmpty()
            && !failureRecord.value("results_sha256").toString().isEmpty()
            && failureRecord.value("run_id")==record.id
            && failureRecord.value("attempt_id")==QString::fromStdString(attempts.ticket().id)
            && failureRecord.value("status_sha256")==evidenceHash(record.id,"status.json")
            && failureRecord.value("results_sha256")==evidenceHash(record.id,"results.json");
    }
    bool intact() {
        return !specHash.isEmpty() && !reservationHash.isEmpty() && !appliedHash.isEmpty()
            && evidenceHash(sweepId,"spec.json")==specHash
            && evidenceHash(record.id,"reservation.json")==reservationHash
            && evidenceHash(record.id,"run.cmd")==digest(commands.toUtf8())
            && evidenceHash(record.id,"model.fe")==appliedHash
            && !dispatchHash.isEmpty() && evidenceHash(record.id,"dispatch.json")==dispatchHash
            && predecessorIntact() && retryIntact();
    }
    bool live() const { return owner && manager; }
    bool take(const SweepAttempts::Ticket &ticket) { return live() && attempts.take(ticket); }
    bool cancelled() const { return !live() || job.cancelled(); }
    std::unique_ptr<Fluid::Limit::WorkerWatch> watch;
    QTimer *timer=nullptr;
    QString stage,reason;
    QJsonArray stages;
    qint64 bytes=0;
    double lastActivity=0;
    // JobManager keeps terminal charges after SweepExecution goes away.
    struct Charge {
        double settled=0, start=-1;
        double total(double now) const { return settled+(start<0 ? 0 : now-start); }
        double finish(double now) {
            const double elapsed=now-start;
            settled+=elapsed;
            start=-1;
            return elapsed;
        }
    };
    std::shared_ptr<Charge> charge=std::make_shared<Charge>();
    static constexpr double prepareSeconds=0.5;
    double remaining() const { return jobs.sweepBalance(); }
    void enter(const QString &name) {
        stage=name;
        lastActivity=job.elapsedSeconds();
        watch->enter(stage.toStdString(),lastActivity);
        stages.append(QJsonObject{{"stage",stage},{"elapsed_s",lastActivity-began}});
        job.setProgress(point,plan.points.size(),QString("Point %1: %2").arg(point+1).arg(stage));
    }
    QString verdict() {
        using namespace Fluid::Limit;
        const auto now=job.elapsedSeconds();
        // Preserve an explicit Stop even when teardown consumes the balance.
        if(cancelled() && !job.budgetCancelled()) return "stopped during "+stage;
        if(job.budgetCancelled() || remaining()<=0) return "hard_deadline during "+stage;
        else if(!closing && !workerId.isEmpty() && (!worker || worker->error()=="Engine exited or failed"))
            watch->exited(now,-1);
        const auto v=watch->poll(now);
        return v==Verdict::Live ? QString() : QString(verdictName(v))+" during "+stage;
    }
    bool resume(const SweepAttempts::Ticket &ticket) {
        if(!take(ticket)) return false;
        reason=verdict();
        if(reason.isEmpty()) return true;
        failPoint(errorResult(reason));
        return false;
    }
    void monitor() {
        using namespace Fluid::Limit;
        stages={}; reason.clear();
        bytes=worker ? QFileInfo(worker->transcriptPath()).size() : 0;
        const auto silence=spec.value("silence_s").toDouble(600);
        watch=std::make_unique<WorkerWatch>(began,remaining(),
            std::vector<StagePolicy>{{"prepare",300},{"apply",300},{"solve",silence},
                                     {"report",120},{"query",120},{"cleanup",120}});
        enter("prepare");
        timer=new QTimer(owner.data());
        QObject::connect(timer,&QTimer::timeout,timer,[self=shared_from_this()] {
            if(!self->live()) return;
            // Stop and silence can already be draining a stalled worker.
            if(self->closing && self->remaining()<=0) {
                if(auto *w=dynamic_cast<HeadlessWorkspace *>(self->worker.data())) w->expireShutdown();
                return;
            }
            if(!self->reason.isEmpty()) return;
            const auto now=self->job.elapsedSeconds();
            if(self->worker && !self->closing) {
                const auto size=QFileInfo(self->worker->transcriptPath()).size();
                if(size>self->bytes) {
                    self->bytes=size;
                    self->watch->activity(now);
                    self->lastActivity=now;
                }
            }
            self->reason=self->verdict();
            if(self->reason.isEmpty() || self->closing) return;
            // Invalidate the outstanding callback before shutdown can reenter.
            if(self->take(self->attempts.ticket())) self->failPoint(errorResult(self->reason));
        });
        timer->start(40);
    }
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
        QObject::connect(worker.data(),&QObject::destroyed,owner.data(),[self,done,ticket=attempts.ticket()] { if(self->take(ticket)) { self->closing=false; self->worker=nullptr; self->workerId.clear(); done(); } });
        sessions.close(workerId);
    }
    void stop(const QString &error={}) {
        auto self=shared_from_this(); close([self,error] {
            if(!self->live()) return;
            const int finished=int(self->rows.size())-self->stopped;
            QJsonObject meta{{"spec",self->spec},{"spec_sha256",self->specHash},{"design_sha256",self->original.sha256Hex()},{"engine_build",self->record.engineBuild},{"columns",self->columns()},
                {"parallel_actual",1},{"points",self->plan.points.size()},{"completed",finished},{"failed",self->failed},{"stopped",self->stopped},{"cancelled",self->job.cancelled()},{"error",error},{"rows",self->rows}};
            if(self->previous) meta["pending_failure"]=self->previous->receipt;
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
            if(error=="over_budget" || error.startsWith("budget:") || error.startsWith("hard_deadline ")) { result["needs_confirmation"]=true; result["kind"]="over_budget"; }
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
        if(job.budgetCancelled()) { stop("hard_deadline before prepare"); return; }
        if(cancelled() || point>=plan.points.size()) { stop(); return; }
        if(evidenceHash(sweepId,"spec.json")!=specHash) { stop("Sweep specification changed"); return; }
        if(remaining()<=prepareSeconds) { stop("hard_deadline before prepare"); return; }
        attempts.ledger.retriesPerCase=!plan.warm && spec.value("retry_once").toBool() ? 1 : 0;
        if(!attempts.begin(point)) { stop("Sweep attempt refused"); return; }
        began=charge->start=job.elapsedSeconds(); QString folder; record={}; record.id=store.create("sweep_point",&folder);
        if(record.id.isEmpty()) { attempts.settle(false,true,store.error().toStdString(),charge->finish(job.elapsedSeconds())); stop(store.error()); return; }
        record.kind="sweep_point"; record.target=spec.value("target").toString(); record.time=QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs); record.schedule=plan.command; record.replay="not_run";
        QJsonObject values; current=original;
        for(int i=0;i<plan.names.size();++i) { const auto text=QString::number(plan.points[point][i],'g',17); values[plan.names[i]]=text; if(!plan.runtime[i]) for(auto &p:current.parameters) if(p.name==plan.names[i]) p.expression=text; }
        record.designSha256=current.sha256Hex(); record.paramsJson=QString::fromUtf8(QJsonDocument(values).toJson(QJsonDocument::Compact));
        dispatchHash.clear();
        step.clear();
        for(int i=0;i<plan.names.size();++i) if(plan.runtime[i]) step+=plan.names[i]+" := "+values.value(plan.names[i]).toString()+";\n";
        step+=plan.command+"\nprintf \"EVOLVER_REPLAY_ENERGY %21.17g\\n\", total_energy\n";
        if(!plan.warm) commands.clear();
        commands+=step;
        QJsonObject reservation{{"format_version",1},{"sweep_id",sweepId},{"spec_sha256",specHash},
            {"run_id",record.id},{"point",point},{"attempt_id",QString::fromStdString(attempts.ticket().id)},
            {"values",values},{"design_sha256",record.designSha256},{"commands_sha256",digest(commands.toUtf8())}};
        if(previous) reservation["replaces"]=previous->receipt;
        if(plan.warm && point>0) reservation["predecessor"]=rows.last().toObject().value("run_id");
        const auto problem=persist(record.id,"reservation.json",reservation,reservationHash);
        if(!problem.isEmpty()) {
            attempts.settle(false,true,problem.toStdString(),charge->finish(job.elapsedSeconds()));
            stop(problem);
            return;
        }
        auto self=shared_from_this();
        monitor();
        if(evidenceHash(sweepId,"spec.json")!=specHash ||
           evidenceHash(record.id,"reservation.json")!=reservationHash || !predecessorIntact() || !retryIntact()) {
            failPoint(errorResult("Sweep inputs changed before launch")); return;
        }
        if(!resume(attempts.ticket())) return;
        if(plan.warm && worker) { execute(); return; }
        QString why; auto *raw=pool.acquire(&why,&engineHash);
        if(!raw) { failPoint(errorResult(why)); return; }
        worker=raw; workerId=sessions.addWorkspace(raw);
        awaitStudyReady(sessions,raw,context,[self,ticket=self->attempts.ticket()](QString why) {
            if(!self->resume(ticket)) return;
            if(!why.isEmpty()) { self->failPoint(errorResult(why)); return; }
            if(!self->worker || !self->worker->replaceDesign(self->current,"Agent sweep",&why)) { self->failPoint(errorResult(why.isEmpty()?"Worker closed":why)); return; }
            self->call("design_generate",{{"session",self->workerId},{"path",self->store.artifactPath(self->record.id,"model.fe")}},[self,ticket=self->attempts.ticket()](const ToolResult &r) {
            if(!self->resume(ticket)) return;
            if(r.isError) { self->failPoint(r); return; }
            self->enter("apply"); self->call("design_apply",{{"session",self->workerId}},[self,ticket=self->attempts.ticket()](const ToolResult &r) { if(!self->resume(ticket)) return; if(r.isError) { self->failPoint(r); return; }
                self->appliedHash=r.structured.value("datafile_sha256").toString();
                self->execute(); });
            });
        });
    }
    void execute() {
        if(!live()) return;
        if(!worker || cancelled()) { failPoint(errorResult("Cancelled or closed worker")); return; }
        record.engineBuild=worker->engineBuild(); QString why;
        if(plan.warm && point>0 && !store.writeArtifact(record.id,"model.fe",model)) { failPoint(errorResult(store.error())); return; }
        if(model.isEmpty() || !plan.warm) { QFile f(store.artifactPath(record.id,"model.fe")); if(!sessions.policy.canRead(f.fileName(),&why) || !f.open(QIODevice::ReadOnly)) { failPoint(errorResult("Cannot read generated source")); return; } model=f.readAll(); }
        const bool closed=closedColdSource(current,plan,point,model,commands);
        if(!store.writeArtifact(record.id,"run.cmd",commands.toUtf8())) { failPoint(errorResult(store.error())); return; }

        if(engineHash.isEmpty() || engineHash!=record.engineBuild || appliedHash!=digest(model)) {
            failPoint(errorResult("Sweep engine or applied source mismatch")); return;
        }
        QJsonObject dispatch{{"format_version",1},{"run_id",record.id},{"reservation_sha256",reservationHash},
            {"datafile_sha256",appliedHash},{"engine_build",engineHash},{"commands_sha256",digest(commands.toUtf8())},
            {"schedule_sha256",digest(plan.command.toUtf8())},{"step_sha256",digest(step.toUtf8())},
            {"source_closure",closed ? "generated_plate_v1" : "unverified"}};
        if(plan.warm && point>0) {
            dispatch["predecessor"]=predecessor;
            dispatch["predecessor_sha256"]=priorHashes;
        }
        const auto problem=persist(record.id,"dispatch.json",dispatch,dispatchHash);
        if(!problem.isEmpty()) { failPoint(errorResult(problem)); return; }
        auto status=store.readJson(record.id,"status.json"); if(!status) { failPoint(errorResult(store.error())); return; }
        (*status)["status"]="running"; if(!store.writeArtifact(record.id,"status.json",QJsonDocument(*status).toJson(),true)) { failPoint(errorResult(store.error())); return; }
        // Warm executes only this point; replay contains the full preceding history.
        if(!intact()) { failPoint(errorResult("Sweep inputs changed before dispatch")); return; }
        const QString launch=plan.warm && point>0 ? step : "read "+Actions::quoteString(store.artifactPath(record.id,"run.cmd"));
        auto self=shared_from_this();
        if(!resume(attempts.ticket())) return;
        enter("solve");
        runWorkspaceCommand(sessions,workerId,launch,context,[self,ticket=self->attempts.ticket()](const ToolResult &r) {
            if(!self->resume(ticket)) return;
            if(r.isError || !self->worker) { self->failPoint(r.isError?r:errorResult("Worker closed")); return; }
            self->enter("report"); self->call("results_get",{{"session",self->workerId},{"precision","full"}},[self,ticket=self->attempts.ticket()](const ToolResult &r) {
                if(!self->resume(ticket)) return;
                if(r.isError || !self->worker) { self->failPoint(r.isError?r:errorResult("Worker closed")); return; }
                self->enter("query"); self->worker->queryNumericalState([self,r,ticket=self->attempts.ticket()](QJsonObject state,QString why) { if(!self->resume(ticket)) return; if(!why.isEmpty()) self->failPoint(errorResult(why)); else self->savePoint(r,state); });
            });
        },remaining());
    }
    void failPoint(ToolResult r) { r.isError=true; if(cancelled()) r.structured["cancelled"]=true; savePoint(r,{}); }
    void savePoint(ToolResult r,QJsonObject state) {
        if(!live()) return;
        bool energyOk=false; const double energy=state.value("total_energy").toString().toDouble(&energyOk);
        if(!r.isError && (!energyOk || !std::isfinite(energy))) r=errorResult("Engine energy unavailable or non-finite");
        const bool error=r.isError; auto self=shared_from_this(); const auto transcript=worker?worker->transcriptPath():QString();
        if(reason.isEmpty()) reason=verdict();
        const auto activity=lastActivity-began;
        enter("cleanup");
        auto publish=[self,r,state,error,transcript,activity,id=attempts.ticket().id]() mutable {
            if(!self->live() || !self->attempts.claimPublication(id)) return;
            self->timer->stop();
            self->timer->deleteLater();
            self->timer=nullptr;
            if(self->reason.isEmpty()) self->reason=self->verdict();
            if(!self->reason.isEmpty()) {
                r=errorResult(self->reason);
                state={};
            }
            const bool stopped=self->cancelled();
            if(stopped) {
                r=errorResult(self->reason.isEmpty() ? QString("Cancelled") : self->reason);
                r.structured["cancelled"]=true;
                state={};
            }
            const auto source=r.structured.value("provenance").toObject();
            const bool verified=!self->dispatchHash.isEmpty() && self->intact();
            if(!error && !stopped && self->reason.isEmpty() && (!verified
                || source.value("engine_build")!=self->engineHash
                || source.value("datafile_sha256")!=self->appliedHash
                || source.value("design_sha256")!=self->record.designSha256)) {
                r=errorResult("Sweep inputs changed before publication");
                state={};
            }
            const bool failed=r.isError || stopped;
            const QString status=stopped?"cancelled":failed?"failed":"ok";
            // Failed setup still leaves a complete, inspectable artifact set.
            if(!QFileInfo::exists(self->store.artifactPath(self->record.id,"model.fe"))) self->store.writeArtifact(self->record.id,"model.fe",{});
            if(!QFileInfo::exists(self->store.artifactPath(self->record.id,"run.cmd"))) self->store.writeArtifact(self->record.id,"run.cmd",{});
            auto provenance=r.structured.value("provenance").toObject(); provenance["commands_sha256"]=self->store.artifactHash(self->record.id,"run.cmd"); r.structured["provenance"]=provenance;
            const double elapsed=self->charge->finish(self->job.elapsedSeconds());
            StudyReceipt receipt;
            const auto saved=recordStudyRun(self->sessions,self->store,self->record,{},transcript,state,r,elapsed,&receipt);
            const bool stored=saved.structured.value("run_id")==self->record.id;
            const bool published=stored && !receipt.statusHash.isEmpty() && !receipt.resultHash.isEmpty()
                && self->evidenceHash(self->record.id,"status.json")==receipt.statusHash
                && self->evidenceHash(self->record.id,"results.json")==receipt.resultHash
                && (failed || self->intact());
            const auto detail=!stored ? saved.summary : !published ? QString("Sweep evidence changed during publication")
                : failed ? r.summary : receipt.resultHash;
            const bool retry=failed && published && verified && !stopped && !self->previous
                && self->attempts.ledger.retriesPerCase==1
                && (self->reason.startsWith("worker_exit during ") || self->reason.startsWith("silent_timeout during "))
                && closedColdSource(self->current,self->plan,self->point,self->model,self->commands);
            if(!self->attempts.settle(stopped,failed || !published,detail.toStdString(),elapsed,retry)) return;
            if(!published) { self->stop(detail); return; }
            if(failed) {
                self->failureRecord={{"run_id",self->record.id},{"attempt_id",QString::fromStdString(id)},
                    {"reason",r.summary},{"elapsed_s",elapsed},{"status_sha256",receipt.statusHash},{"results_sha256",receipt.resultHash}};
                if(!self->failureIntact()) { self->stop("Sweep failure record changed during publication"); return; }
            }
            if(retry) {
                self->previous=FailedAttempt{self->failureRecord,
                    {{"status.json",receipt.statusHash},{"results.json",receipt.resultHash},
                     {"reservation.json",self->reservationHash},{"dispatch.json",self->dispatchHash},
                     {"model.fe",self->appliedHash},{"run.cmd",digest(self->commands.toUtf8())}},self->engineHash};
                self->job.setProgress(self->point,self->plan.points.size(),"Restart pending after "+self->reason);
                QTimer::singleShot(1000,self->owner.data(),[self,ticket=self->attempts.ticket()] {
                    if(!self->take(ticket)) return;
                    QString refusal;
                    if(self->cancelled() && !self->job.budgetCancelled()) refusal="stopped during restart";
                    else if(!self->failureIntact() || !self->intact()) refusal="Sweep retry evidence changed";
                    else if(self->job.budgetCancelled() || self->remaining()<=prepareSeconds) refusal="hard_deadline during restart";
                    else { self->next(); return; }
                    self->attempts.ledger.cancel();
                    self->stop(refusal);
                });
                return;
            }
            if(!failed && self->plan.warm) {
                self->predecessor=self->record.id;
                self->priorHashes={{"dispatch.json",self->dispatchHash},{"reservation.json",self->reservationHash},
                    {"model.fe",self->appliedHash},{"run.cmd",digest(self->commands.toUtf8())},{"results.json",detail},
                    {"status.json",receipt.statusHash}};
            }
            QStringList row; for(const auto v:self->plan.points[self->point]) row.append(QString::number(v,'g',17));
            QJsonObject volumes,pressures;
            for(const auto &v:r.structured.value("bodies").toObject().value("rows").toArray()) { const auto b=v.toArray(); if(b.size()<4) continue; volumes[b[0].toString()]=b[1]; pressures[b[0].toString()]=b[3]; }
            row.append({status,state.value("total_energy").toString(),QString::fromUtf8(QJsonDocument(volumes).toJson(QJsonDocument::Compact)),QString::fromUtf8(QJsonDocument(pressures).toJson(QJsonDocument::Compact)),"false","false",self->record.id}); self->csv+=csvRow(row);
            self->rows.append(QJsonObject{{"point",self->point},{"run_id",self->record.id},{"status",status},{"dispatch_sha256",self->dispatchHash},{"inputs_verified",verified},{"stage_log",self->stages},{"elapsed_s",elapsed},{"last_activity_s",activity},{"watch_error",self->reason}});
            // U3: a point the user stopped is recorded as cancelled, not as a failed part.
            if(stopped) ++self->stopped; else if(failed) ++self->failed;
            if(self->previous) {
                auto summary=self->rows.last().toObject();
                summary["replaces"]=self->previous->receipt;
                self->rows.replace(self->rows.size()-1,summary);
                self->previous.reset();
            }
            ++self->point; self->job.setProgress(self->point,self->plan.points.size(),"Sweep points completed");
            if(!self->store.writeArtifact(self->sweepId,"sweep.csv",self->csv,true)) { self->stop(self->store.error()); return; }
            if(failed) {
                auto summary=self->rows.last().toObject();
                summary["failure_record"]=self->failureRecord;
                self->rows.replace(self->rows.size()-1,summary);
                self->stop(self->failureIntact() ? r.summary : QString("Sweep failure record changed after publication"));
            } else QTimer::singleShot(0,self->owner.data(),[self,ticket=self->attempts.ticket()] { if(self->take(ticket)) self->next(); });
        };
        if(!plan.warm || error || point+1==plan.points.size()) close(publish); else publish();
    }
};
}
void registerSweepTools(ToolRegistry &tools,SessionManager &sessions,EnginePool &pool,JobManager &jobs)
{
    ToolSpec t; t.name="sweep_run"; t.title=t.name; t.toolset="jobs"; t.destructive=true;
    t.description="Run a cold or ordered warm parameter sweep as a job and retain per-point evidence.";
    t.inputSchema=objectSchema({{"session",prop("string",{})},{"design",prop("object",{})},{"parameters",prop("array",{})},{"combine",enumProp({"grid","zip"},{})},{"start",enumProp({"cold","warm"},{})},{"schedule",prop("string",{})},{"retry_once",prop("boolean","Allow one verified cold replacement on worker exit or silence, default false")},{"silence_s",prop("number","Solve silence limit in seconds, default 600")},{"parallel",prop("integer",{})},{"outputs",prop("array",{})},{"target",prop("string",{})}}, {"parameters"}); t.outputSchema=jobSchema();
    t.handler=[&tools,&sessions,&pool,&jobs](const QJsonObject &a,ToolContext ctx,ToolReply reply) {
        if(a.contains("session")==a.contains("design")) { reply(errorResult("Choose exactly one design or session")); return; }
        QString why; std::optional<Fluid::FluidDesign> design;
        if(a.contains("session")) { const auto *w=sessions.find(a.value("session").toString()); if(w && !w->busy()) design=w->design(); else why="Unknown or busy session"; }
        else design=Fluid::FluidDesign::fromJson(a.value("design").toObject(),&why);
        if(!design) { reply(errorResult(why.isEmpty()?"Session has no design":why)); return; }
        const auto plan=planSweep(*design,a,sessions.policy.budget.sweepPoints,&why,ctx);
        if(!plan) { if(why=="over_budget") reply({{{"needs_confirmation",true},{"kind","over_budget"}},"Sweep point budget exceeded",{},true}); else reply(errorResult(why)); return; }
        const auto id=jobs.start("sweep_run",a.value("session").toString(),[&tools,&sessions,&pool,&jobs,a,ctx,design,plan](JobHandle &h) {
            // Leave at least half a second for preparation after shutdown reserves.
            if(jobs.sweepBalance()<=SweepExecution::prepareSeconds) {
                h.fail("Insufficient sweep time",{{"needs_confirmation",true},{"kind","over_budget"}});
                return;
            }
            auto run=std::make_shared<SweepExecution>(tools,sessions,pool,jobs,h); run->original=*design; run->plan=*plan; run->spec=a; run->store.diskGb=sessions.policy.budget.diskGb;
            h.engineSeconds=[charge=run->charge,&h] { return charge->total(h.elapsedSeconds()); };
            QString folder; run->sweepId=run->store.create("sweep",&folder); if(run->sweepId.isEmpty()) { h.fail(run->store.error()); return; }
            auto columns=plan->names; columns.append({"status","energy","body_volumes","body_pressures","converged","convergence_known","run_id"}); run->csv=csvRow(columns);
            run->context=ctx; run->context.jobUsage=true; std::weak_ptr<SweepExecution> weak=run;
            run->context.cancelled=[weak] { const auto r=weak.lock(); return !r || r->cancelled(); };
            h.setCancelHandler([weak] { if(const auto r=weak.lock()) if(r->worker) r->worker->cancel(); });
            const auto problem=run->freeze();
            if(!problem.isEmpty()) { h.fail(problem); return; }
            run->next();
        });
        reply({jobJson(*jobs.status(id),true),"Sweep queued",{},false});
    }; t.handler=interactiveGeneration(t.handler,sessions,t.name); tools.add(t);
}
}
