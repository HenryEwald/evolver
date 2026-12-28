#include "sweepplan.h"
#include "sweepattempts.h"
#include "interactive.h"
#include "tools_study.h"
#include "tools_limitsearch.h"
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
    // 0 lets the executor choose from the free engines when the job starts.
    p.parallel=parallel.toInt(0);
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
    const auto traces=spec.value("traces").toString("forward");
    if(!QStringList{"forward","reverse","both"}.contains(traces)) return fail("Invalid traces");
    if(!QStringList{"stop","skip"}.contains(spec.value("on_failure").toString("stop"))) return fail("Invalid on_failure");
    p.skip=spec.value("on_failure").toString()=="skip";
    if(count>(traces=="both" ? maximum/2 : maximum)) return fail("over_budget");
    for(int i=0;i<count;++i) { QVector<double> row(axes.size()); qint64 remainder=i; for(int j=axes.size()-1;j>=0;--j) { row[j]=axes[j][combine=="zip"?i:remainder%axes[j].size()]; if(combine=="grid") remainder/=axes[j].size(); } p.points.append(row); }
    // Each trace is its own chain: a warm trace starts cold at its first case.
    const auto order=p.points;
    p.points.clear();
    if(traces!="reverse") for(const auto &row:order) { p.points.append(row); p.traces.append("forward"); }
    if(traces!="forward") for(int i=order.size()-1;i>=0;--i) { p.points.append(order[i]); p.traces.append("reverse"); }
    const auto generated=toolStudy(design,ctx); if(!generated.errors.isEmpty()) return fail(generated.errors.join("; "));
    const auto schedule=spec.value("schedule").toString("fluid_solve"); const auto *v=generated.program.variableNamed(schedule);
    if(v && QRegularExpression("^[A-Za-z_][A-Za-z0-9_]*$").match(schedule).hasMatch()) { if(v->role=="command") p.command=schedule; else if(v->role=="procedure") { const auto *d=generated.program.definitionOf(v->authorId); if(d && d->parameters.isEmpty()) p.command=schedule+"()"; } }
    if(p.command.isEmpty()) return fail("Unknown or parameterized solve schedule");
    if(spec.contains("outputs") && !spec.value("outputs").isArray()) return fail("outputs must be an array");
    p.outputs=spec.value("outputs").toArray();
    for(const auto &v:p.outputs) if(!v.isString() || !QStringList{"energy","body_volumes","body_pressures"}.contains(v.toString())) return fail("Unknown output selector");
    return p;
}
bool sweepContinues(const SweepPlan &p,int i)
{ return p.warm && i>0 && i<p.points.size() && p.traces[i]==p.traces[i-1]; }
QVector<int> sweepChains(const SweepPlan &p)
{
    QVector<int> starts;
    for(int i=0;i<p.points.size();++i) if(!sweepContinues(p,i)) starts.append(i);
    return starts;
}
int sweepLanes(int requested,int chains,int freeEngines,double balance)
{
    // Apply validates each case in a second engine, so one stays free for it.
    int lanes=std::min(chains,freeEngines-1);
    if(requested>0) lanes=std::min(lanes,requested);
    if(balance<lanes) lanes=int(balance);
    return std::max(lanes,1);
}
int sweepThreads(int processors,int engines)
{
    // A case on each processor comes first; spare processors go to threads.
    return std::clamp(processors/std::max(engines,1),1,8);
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
struct SweepExecution;
// One sweep. Its lanes each run one chain at a time in their own engine: a
// single cold case, or a whole warm trace in order. Everything here belongs to
// the sweep; everything in SweepExecution belongs to one lane. All of it runs
// on the server's thread.
struct SweepRun {
    ToolRegistry &tools; SessionManager &sessions; EnginePool &pool; JobManager &jobs; JobHandle &job;
    QPointer<SessionManager> owner; QPointer<JobManager> manager;
    Fluid::FluidDesign original; SweepPlan plan; QJsonObject spec; ToolContext context;
    RunStore store; QString sweepId,specHash,engineHash,engineBuild;
    QByteArray header; QMap<int,QByteArray> cells; QMap<int,QJsonObject> rows; // by case, so files keep case order
    QMap<int,QJsonObject> pending; QStringList errors;
    int failed=0,stopped=0,blocked=0;
    QVector<int> chains;   // first case of every chain nobody has taken yet
    bool stopping=false;   // no new case starts; cases in flight are kept
    int lanes=1,open=0,claims=0;
    QVector<std::weak_ptr<SweepExecution>> members;
    SweepRun(ToolRegistry &t,SessionManager &s,EnginePool &p,JobManager &j,JobHandle &h):tools(t),sessions(s),pool(p),jobs(j),job(h),owner(&s),manager(&j),store(s.project) {}
    QByteArray csv() const { auto out=header; for(const auto &row:cells) out+=row; return out; }
    int available() const { return pool.available()-claims; }
    int holding() const;                                       // lanes with a chain
    bool othersMoving(const SweepExecution *self) const;       // a lane that will free or finish something
    void leave(const QString &error);
    void finish();
    QJsonObject columns() const {
        QJsonObject c{{"status","1"},{"energy","engine_energy"},{"converged","1"},{"convergence_known","1"},{"run_id","1"},{"body_volumes","m^3"},{"body_pressures","Pa"}};
        if(original.units.system=="dimensionless") { c["body_volumes"]="1"; c["body_pressures"]="1"; }
        for(const auto &name:plan.names) c[name]="unspecified";
        if(plan.labelled()) { c["trace"]="1"; c["branch"]="1"; }
        return c;
    }
};
struct SweepExecution:std::enable_shared_from_this<SweepExecution> {
    std::shared_ptr<SweepRun> run;
    ToolRegistry &tools; SessionManager &sessions; EnginePool &pool; JobManager &jobs; JobHandle &job;
    QPointer<SessionManager> &owner; QPointer<JobManager> &manager; QPointer<Workspace> worker;
    const Fluid::FluidDesign &original; Fluid::FluidDesign current; const SweepPlan &plan; const QJsonObject &spec; const ToolContext &context;
    RunStore &store; const QString &sweepId; QString workerId,commands; RunRecord record; QByteArray model;
    QMap<int,QJsonObject> &rows; int &failed,&stopped,&blocked;
    const QString &specHash; QString &engineHash;
    int point=-1; double began=0; bool closing=false;
    bool holding=false,waiting=false;
    explicit SweepExecution(std::shared_ptr<SweepRun> r):run(std::move(r)),tools(run->tools),sessions(run->sessions),pool(run->pool),jobs(run->jobs),job(run->job),
        owner(run->owner),manager(run->manager),original(run->original),plan(run->plan),spec(run->spec),context(run->context),
        store(run->store),sweepId(run->sweepId),rows(run->rows),failed(run->failed),stopped(run->stopped),blocked(run->blocked),
        specHash(run->specHash),engineHash(run->engineHash) {}
    SweepAttempts attempts;
    QString reservationHash,step,appliedHash,dispatchHash;
    QString predecessor;
    QJsonObject priorHashes;
    QString evidenceHash(const QString &id,const QString &name) {
        QString why;
        if(!sessions.policy.canRead(store.artifactPath(id,name),&why)) return {};
        return store.artifactHash(id,name);
    }
    // A failure that is not the case's own: lost storage, changed evidence, no worker.
    bool halt=false;
    void haltPoint(const QString &why) { halt=true; failPoint(errorResult(why)); }
    // This case starts from the solved state of the case before it.
    bool continues(int i) const { return sweepContinues(plan,i); }
    bool predecessorIntact() {
        if(!continues(point)) return true;
        if(predecessor.isEmpty() || predecessor!=rows.value(point-1).value("run_id").toString()) return false;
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
        QJsonArray cases;
        for(int i=0;i<plan.points.size();++i) {
            QJsonArray values;
            for(double v:plan.points[i]) values.append(QString::number(v,'g',17));
            cases.append(QJsonObject{{"trace",plan.traces[i]},{"values",values}});
        }
        QJsonObject frozen{{"format_version",1},{"sweep_id",sweepId},
            {"spec",resolved},{"user_text_base64",QString::fromLatin1(original.userText.toBase64())},
            {"design_sha256",original.sha256Hex()},{"command",plan.command},
            {"points",plan.points.size()},{"cases",cases},{"branch",plan.branch},{"parallel_actual",run->lanes}};
        if(!plan.parent.isEmpty()) frozen["parent"]=plan.parent;
        return persist(sweepId,"spec.json",frozen,run->specHash);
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
    void report(const QString &message) {
        const int active=run->holding();
        job.setProgress(rows.size(),plan.points.size(),active>1 ? message+QString("; %1 cases running").arg(active) : message);
    }
    void enter(const QString &name) {
        stage=name;
        lastActivity=job.elapsedSeconds();
        watch->enter(stage.toStdString(),lastActivity);
        stages.append(QJsonObject{{"stage",stage},{"elapsed_s",lastActivity-began}});
        job.setSchedule(int(rows.size())-blocked,int(plan.points.size()-rows.size()));
        report(QString("Point %1%2: %3").arg(point+1).arg(previous?", attempt 2":"").arg(stage));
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
                    self->job.touch();
                }
            }
            self->reason=self->verdict();
            if(self->reason.isEmpty() || self->closing) return;
            // Invalidate the outstanding callback before shutdown can reenter.
            if(self->take(self->attempts.ticket())) self->failPoint(errorResult(self->reason));
        });
        timer->start(40);
    }
    void call(const QString &name,QJsonObject args,ToolReply done) {
        if(!live()) return;
        const auto *tool=tools.find(name); if(!tool) { done(errorResult("Enable design/core toolsets for sweeps")); return; }
        QString why; if(!validateArgs(tool->inputSchema,args,&why)) { done(errorResult(why)); return; }
        tool->handler(args,context,done);
    }
    // Runs body once ready() holds. A verdict or Stop meanwhile consumes the
    // ticket, which drops the wait.
    void when(std::function<bool()> ready,std::function<void()> body) {
        if(!live()) return;
        if(ready()) { body(); return; }
        QTimer::singleShot(25,owner.data(),[self=shared_from_this(),ready,body,ticket=attempts.ticket()] {
            if(self->live() && self->attempts.holds(ticket)) self->when(ready,body);
        });
    }
    // The desktop host runs at most two generations and refuses a third. Lanes
    // take turns and leave one for the user.
    void generating(std::function<void()> body) {
        when([this] { return owner->property("mcpGenerating").toInt()<(run->lanes>1 ? 1 : 2); },std::move(body));
    }
    // design_apply needs a second engine for a moment. The claim keeps other
    // lanes away from it until the pool counts it.
    void apply(ToolReply done) {
        auto self=shared_from_this();
        when([this] {
            waiting=run->available()<1 && run->lanes>1;
            if(!waiting || !run->othersMoving(this)) { waiting=false; return true; }
            return false;
        },[self,done] {
            self->generating([self,done] {
                auto claimed=std::make_shared<bool>(true);
                auto release=[self,claimed] { if(*claimed) { *claimed=false; --self->run->claims; } };
                ++self->run->claims;
                const int before=self->pool.available();
                self->call("design_apply",{{"session",self->workerId}},[done,release](const ToolResult &r) { release(); done(r); });
                if(self->pool.available()<before) release();
            });
        });
    }
    void close(std::function<void()> done) {
        if(!live()) return;
        if(!worker) { done(); return; }
        auto self=shared_from_this(); closing=true;
        QObject::connect(worker.data(),&QObject::destroyed,owner.data(),[self,done,ticket=attempts.ticket()] { if(self->take(ticket)) { self->closing=false; self->worker=nullptr; self->workerId.clear(); done(); } });
        sessions.close(workerId);
    }
    // Ends this lane. An error also keeps the other lanes from starting a case.
    void stop(const QString &error={}) {
        if(!error.isEmpty()) run->stopping=true;
        close([self=shared_from_this(),error] {
            if(!self->live()) return;
            if(self->previous) self->run->pending[self->point]=self->previous->receipt;
            self->holding=false;
            self->run->leave(error);
        });
    }
    void next() {
        if(!live()) return;
        const bool chained=previous || (holding && continues(point));
        if(!chained) {
            holding=false;
            // Nothing left for this lane, unless it is the last one to notice the budget.
            if(run->open>1 && (run->stopping || run->chains.isEmpty())) { stop(); return; }
        }
        if(job.budgetCancelled()) { stop("hard_deadline before prepare"); return; }
        if(cancelled() || (!previous && run->stopping) || (!chained && run->chains.isEmpty())) { stop(); return; }
        if(evidenceHash(sweepId,"spec.json")!=specHash) { stop("Sweep specification changed"); return; }
        const int others=run->holding()-(holding ? 1 : 0);
        // A further engine also holds back its own shutdown time. The lanes
        // already running finish the sweep when there is none left for it.
        if(!chained && others>0 && remaining()<=2*prepareSeconds) { stop(); return; }
        if(remaining()<=prepareSeconds) { stop("hard_deadline before prepare"); return; }
        if(!chained) {
            if(others>0 && run->available()<2) {
                QTimer::singleShot(100,owner.data(),[self=shared_from_this()] { self->next(); });
                return;
            }
            point=run->chains.takeFirst();
            holding=true;
        }
        attempts.ledger.retriesPerCase=!plan.warm && spec.value("retry_once").toBool() ? 1 : 0;
        if(!attempts.begin(point)) { stop("Sweep attempt refused"); return; }
        began=charge->start=job.elapsedSeconds(); QString folder; record={}; record.id=store.create("sweep_point",&folder);
        if(record.id.isEmpty()) { attempts.settle(false,true,store.error().toStdString(),charge->finish(job.elapsedSeconds())); stop(store.error()); return; }
        record.kind="sweep_point"; record.target=spec.value("target").toString(); record.time=QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs); record.schedule=plan.command; record.replay="not_run";
        QJsonObject values; current=original;
        for(int i=0;i<plan.names.size();++i) { const auto text=QString::number(plan.points[point][i],'g',17); values[plan.names[i]]=text; if(!plan.runtime[i]) for(auto &p:current.parameters) if(p.name==plan.names[i]) p.expression=text; }
        record.designSha256=current.sha256Hex(); record.paramsJson=QString::fromUtf8(QJsonDocument(values).toJson(QJsonDocument::Compact));
        dispatchHash.clear();
        halt=false;
        if(!continues(point)) { predecessor.clear(); priorHashes={}; appliedHash.clear(); }
        step.clear();
        for(int i=0;i<plan.names.size();++i) if(plan.runtime[i]) step+=plan.names[i]+" := "+values.value(plan.names[i]).toString()+";\n";
        step+=plan.command+"\nprintf \"EVOLVER_REPLAY_ENERGY %21.17g\\n\", total_energy\n";
        if(!continues(point)) commands.clear();
        commands+=step;
        QJsonObject reservation{{"format_version",1},{"sweep_id",sweepId},{"spec_sha256",specHash},
            {"run_id",record.id},{"point",point},{"attempt_id",QString::fromStdString(attempts.ticket().id)},
            {"values",values},{"design_sha256",record.designSha256},{"commands_sha256",digest(commands.toUtf8())}};
        if(previous) reservation["replaces"]=previous->receipt;
        reservation["trace"]=plan.traces[point];
        reservation["branch"]=plan.branch;
        if(!plan.parent.isEmpty()) reservation["parent"]=plan.parent;
        if(continues(point)) reservation["predecessor"]=rows.value(point-1).value("run_id");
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
            haltPoint("Sweep inputs changed before launch"); return;
        }
        if(!resume(attempts.ticket())) return;
        if(continues(point)) {
            if(worker) execute(); else failPoint(errorResult("Warm predecessor worker lost"));
            return;
        }
        // Other engines of the pool, and the lanes of this sweep still open.
        const int threads=sweepThreads(QThread::idealThreadCount(),std::max(run->open,pool.inUse()+1));
        QString why; auto *raw=pool.acquire(&why,&engineHash,false,threads);
        if(!raw) { haltPoint(why); return; }
        worker=raw; workerId=sessions.addWorkspace(raw);
        awaitStudyReady(sessions,raw,context,[self,ticket=self->attempts.ticket()](QString why) {
            if(!self->resume(ticket)) return;
            if(!why.isEmpty()) { self->failPoint(errorResult(why)); return; }
            if(!self->worker || !self->worker->replaceDesign(self->current,"Agent sweep",&why)) { self->failPoint(errorResult(why.isEmpty()?"Worker closed":why)); return; }
            self->generating([self] {
            self->call("design_generate",{{"session",self->workerId},{"path",self->store.artifactPath(self->record.id,"model.fe")}},[self,ticket=self->attempts.ticket()](const ToolResult &r) {
            if(!self->resume(ticket)) return;
            if(r.isError) { self->failPoint(r); return; }
            self->enter("apply"); self->apply([self,ticket=self->attempts.ticket()](const ToolResult &r) { if(!self->resume(ticket)) return; if(r.isError) { self->failPoint(r); return; }
                self->appliedHash=r.structured.value("datafile_sha256").toString();
                self->execute(); });
            });
            });
        });
    }
    void execute() {
        if(!live()) return;
        if(!worker || cancelled()) { failPoint(errorResult("Cancelled or closed worker")); return; }
        record.engineBuild=worker->engineBuild(); run->engineBuild=record.engineBuild; QString why;
        if(continues(point) && !store.writeArtifact(record.id,"model.fe",model)) { haltPoint(store.error()); return; }
        if(!continues(point)) { QFile f(store.artifactPath(record.id,"model.fe")); if(!sessions.policy.canRead(f.fileName(),&why) || !f.open(QIODevice::ReadOnly)) { haltPoint("Cannot read generated source"); return; } model=f.readAll(); }
        const bool closed=closedColdSource(current,plan,point,model,commands);
        if(!store.writeArtifact(record.id,"run.cmd",commands.toUtf8())) { haltPoint(store.error()); return; }

        if(engineHash.isEmpty() || engineHash!=record.engineBuild || appliedHash!=digest(model)) {
            haltPoint("Sweep engine or applied source mismatch"); return;
        }
        QJsonObject dispatch{{"format_version",1},{"run_id",record.id},{"reservation_sha256",reservationHash},
            {"datafile_sha256",appliedHash},{"engine_build",engineHash},{"commands_sha256",digest(commands.toUtf8())},
            {"schedule_sha256",digest(plan.command.toUtf8())},{"step_sha256",digest(step.toUtf8())},
            {"source_closure",closed ? "generated_plate_v1" : "unverified"}};
        if(continues(point)) {
            dispatch["predecessor"]=predecessor;
            dispatch["predecessor_sha256"]=priorHashes;
        }
        const auto problem=persist(record.id,"dispatch.json",dispatch,dispatchHash);
        if(!problem.isEmpty()) { haltPoint(problem); return; }
        auto status=store.readJson(record.id,"status.json"); if(!status) { haltPoint(store.error()); return; }
        (*status)["status"]="running"; if(!store.writeArtifact(record.id,"status.json",QJsonDocument(*status).toJson(),true)) { haltPoint(store.error()); return; }
        // Warm executes only this point; replay contains the full preceding history.
        if(!intact()) { haltPoint("Sweep inputs changed before dispatch"); return; }
        const QString launch=continues(point) ? step : "read "+Actions::quoteString(store.artifactPath(record.id,"run.cmd"));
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
    // The remaining cases of a warm chain have no accepted predecessor. They stay
    // as gaps until the user starts a cold branch; other chains keep running.
    bool blockDescendants() {
        const auto cause=record.id;
        while(continues(point)) {
            QStringList row;
            for(const auto v:plan.points[point]) row.append(QString::number(v,'g',17));
            row.append({"blocked","","","","false","false",""});
            if(plan.labelled()) row.append({plan.traces[point],plan.branch});
            run->cells[point]=csvRow(row);
            rows.insert(point,QJsonObject{{"point",point},{"trace",plan.traces[point]},{"branch",plan.branch},{"run_id",""},{"status","blocked"},
                {"blocked_by",cause},{"reason","Warm predecessor failed; start a new cold branch to continue"}});
            ++blocked; ++point;
        }
        report("Failed case skipped");
        return store.writeArtifact(sweepId,"sweep.csv",run->csv(),true);
    }
    void failPoint(ToolResult r) { r.isError=true; if(cancelled()) r.structured["cancelled"]=true; savePoint(r,{}); }
    void savePoint(ToolResult r,QJsonObject state) {
        if(!live()) return;
        bool energyOk=false; const double energy=state.value("total_energy").toString().toDouble(&energyOk);
        if(!r.isError && (!energyOk || !std::isfinite(energy))) r=errorResult("Engine energy unavailable or non-finite");
        const bool error=r.isError; auto self=shared_from_this(); const auto transcript=worker?worker->transcriptPath():QString();
        if(reason.isEmpty()) reason=verdict();
        const auto activity=lastActivity-began;
        waiting=false;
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
                self->halt=true;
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
                self->report("Restart pending after "+self->reason);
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
            row.append({status,state.value("total_energy").toString(),QString::fromUtf8(QJsonDocument(volumes).toJson(QJsonDocument::Compact)),QString::fromUtf8(QJsonDocument(pressures).toJson(QJsonDocument::Compact)),"false","false",self->record.id});
            if(self->plan.labelled()) row.append({self->plan.traces[self->point],self->plan.branch});
            self->run->cells[self->point]=csvRow(row);
            QJsonObject summary{{"point",self->point},{"trace",self->plan.traces[self->point]},{"branch",self->plan.branch},{"run_id",self->record.id},{"status",status},{"dispatch_sha256",self->dispatchHash},{"inputs_verified",verified},{"stage_log",self->stages},{"elapsed_s",elapsed},{"last_activity_s",activity},{"watch_error",self->reason}};
            // U3: a point the user stopped is recorded as cancelled, not as a failed part.
            if(stopped) ++self->stopped; else if(failed) ++self->failed;
            if(self->previous) {
                summary["replaces"]=self->previous->receipt;
                self->previous.reset();
            }
            self->rows.insert(self->point,summary);
            const int done=self->point++;
            // A finished chain leaves the count of running cases at once.
            if(!self->continues(self->point)) self->holding=false;
            self->report("Sweep points completed");
            if(!self->store.writeArtifact(self->sweepId,"sweep.csv",self->run->csv(),true)) { self->stop(self->store.error()); return; }
            if(failed) {
                summary["failure_record"]=self->failureRecord;
                // The transcript holds the worker's standard output and standard error.
                summary["log"]=QJsonObject{{"file","transcript.txt"},{"sha256",self->evidenceHash(self->record.id,"transcript.txt")}};
                self->rows.insert(done,summary);
                const bool own=!stopped && !self->halt && (self->dispatchHash.isEmpty() || verified) && !self->reason.startsWith("hard_deadline");
                if(!self->failureIntact()) { self->stop("Sweep failure record changed after publication"); return; }
                if(!self->plan.skip || !own) { self->stop(r.summary); return; }
                if(!self->blockDescendants()) { self->stop(self->store.error()); return; }
            }
            { QTimer::singleShot(0,self->owner.data(),[self,ticket=self->attempts.ticket()] { if(self->take(ticket)) self->next(); });
            }
        };
        if(error || !continues(point+1)) close(publish); else publish();
    }
};
int SweepRun::holding() const
{
    int n=0;
    for(const auto &weak:members) if(const auto lane=weak.lock()) n+=lane->holding;
    return n;
}
bool SweepRun::othersMoving(const SweepExecution *self) const
{
    if(pool.settling()) return true;
    for(const auto &weak:members) if(const auto lane=weak.lock()) if(lane.get()!=self && lane->holding && !lane->waiting) return true;
    return false;
}
void SweepRun::leave(const QString &error)
{
    if(!error.isEmpty() && !errors.contains(error)) errors.append(error);
    if(--open==0) finish();
}
void SweepRun::finish()
{
    const auto error=errors.value(0);
    const int finished=int(rows.size())-stopped-blocked,left=int(plan.points.size()-rows.size());
    QJsonArray list; for(const auto &row:rows) list.append(row);
    QJsonObject meta{{"spec",spec},{"spec_sha256",specHash},{"design_sha256",original.sha256Hex()},{"engine_build",engineBuild},{"columns",columns()},
        {"parallel_actual",lanes},{"points",plan.points.size()},{"completed",finished},{"failed",failed},{"stopped",stopped},{"cancelled",job.cancelled()},{"error",error},{"rows",list},
        {"on_failure",plan.skip?"skip":"stop"},{"blocked",blocked},{"not_started",left},{"branch",plan.branch}};
    if(!plan.parent.isEmpty()) meta["parent"]=plan.parent;
    if(errors.size()>1) meta["errors"]=QJsonArray::fromStringList(errors);
    if(!pending.isEmpty()) meta["pending_failure"]=pending.first();
    if(pending.size()>1) { QJsonArray all; for(const auto &receipt:pending) all.append(receipt); meta["pending_failures"]=all; }
    auto fail=[this](const QString &why) { job.fail(why,why=="over_budget" || why.startsWith("budget:")?QJsonObject{{"needs_confirmation",true},{"kind","over_budget"}}:QJsonObject{}); };
    if(!store.writeArtifact(sweepId,"sweep.json",QJsonDocument(meta).toJson(),true) || !store.writeArtifact(sweepId,"sweep.csv",csv(),true)) { fail(store.error()); return; }
    auto status=store.readJson(sweepId,"status.json");
    if(!status) { fail(store.error()); return; }
    // U3: one rule for the run folder and the job (D-272).
    const auto terminal=Jobs::classifyParts(job.cancelled(),!error.isEmpty(),failed,finished);
    (*status)["status"]=Jobs::persistedWord(terminal);
    // Point records account for execution; this container adds no duplicate charge.
    (*status)["elapsed_s"]=0;
    if(!store.writeArtifact(sweepId,"status.json",QJsonDocument(*status).toJson(),true)) { fail(store.error()); return; }
    QJsonObject result{{"sweep_id",sweepId},{"points",plan.points.size()},{"completed",finished},{"failed",failed},{"stopped",stopped},{"blocked",blocked},{"not_started",left},{"parallel_actual",lanes},{"partial",terminal==Jobs::Terminal::Partial},
        {"error",error},{"artifacts",QJsonArray{fileLink(store.artifactPath(sweepId,"sweep.csv"),"text/csv"),fileLink(store.artifactPath(sweepId,"sweep.json"),"application/json")}}};
    for(const auto &why:errors)
        if(why=="over_budget" || why.startsWith("budget:") || why.startsWith("hard_deadline ")) { result["needs_confirmation"]=true; result["kind"]="over_budget"; }
    job.finish(result);
}
void launchSweep(ToolRegistry &tools,SessionManager &sessions,EnginePool &pool,JobManager &jobs,const QJsonObject &a,const ToolContext &ctx,
                 const Fluid::FluidDesign &design,const SweepPlan &plan,ToolReply reply)
{
    const auto id=jobs.start("sweep_run",a.value("session").toString(),[&tools,&sessions,&pool,&jobs,a,ctx,design,plan](JobHandle &h) {
        // Leave at least half a second for preparation after shutdown reserves.
        if(jobs.sweepBalance()<=SweepExecution::prepareSeconds) {
            h.fail("Insufficient sweep time",{{"needs_confirmation",true},{"kind","over_budget"}});
            return;
        }
        auto run=std::make_shared<SweepRun>(tools,sessions,pool,jobs,h); run->original=design; run->plan=plan; run->spec=a; run->store.diskGb=sessions.policy.budget.diskGb;
        run->chains=sweepChains(plan);
        run->lanes=sweepLanes(plan.parallel,int(run->chains.size()),pool.available(),jobs.sweepBalance());
        QString folder; run->sweepId=run->store.create("sweep",&folder); if(run->sweepId.isEmpty()) { h.fail(run->store.error()); return; }
        auto columns=plan.names; columns.append({"status","energy","body_volumes","body_pressures","converged","convergence_known","run_id"}); if(plan.labelled()) columns.append({"trace","branch"}); run->header=csvRow(columns);
        run->context=ctx; run->context.jobUsage=true; std::weak_ptr<SweepRun> weak=run;
        run->context.cancelled=[weak] { const auto r=weak.lock(); return !r || !r->owner || !r->manager || r->job.cancelled(); };
        // The job keeps these charges after the sweep object goes away.
        QVector<std::shared_ptr<SweepExecution::Charge>> charges; QVector<std::shared_ptr<SweepExecution>> lanes;
        for(int i=0;i<run->lanes;++i) {
            lanes.append(std::make_shared<SweepExecution>(run));
            charges.append(lanes.last()->charge); run->members.append(lanes.last());
        }
        h.engineSeconds=[charges,&h] { double total=0; for(const auto &charge:charges) total+=charge->total(h.elapsedSeconds()); return total; };
        h.shutdownEngines=[weak] { const auto r=weak.lock(); return r ? r->holding() : 0; };
        h.setCancelHandler([weak] {
            const auto r=weak.lock(); if(!r) return;
            const auto members=r->members;
            for(const auto &member:members) if(const auto lane=member.lock()) if(lane->worker) lane->worker->cancel();
        });
        const auto problem=lanes.first()->freeze();
        if(!problem.isEmpty()) { h.fail(problem); return; }
        run->open=run->lanes;
        // Engine launch blocks for a moment, so timers get a turn between lanes.
        for(int i=1;i<lanes.size();++i) QTimer::singleShot(0,&sessions,[lane=lanes[i]] { lane->next(); });
        lanes.first()->next();
    });
    reply({jobJson(*jobs.status(id),true),plan.parent.isEmpty()?"Sweep queued":"Cold branch queued",{},false});
}
}
void branchSweep(ToolRegistry &tools,SessionManager &sessions,EnginePool &pool,JobManager &jobs,const QString &sweepId,int point,ToolContext ctx,ToolReply reply)
{
    const auto refuse=[&reply](const QString &why) { reply(errorResult(why)); };
    RunStore store(sessions.project);
    const auto meta=store.readJson(sweepId,"sweep.json"),frozen=store.readJson(sweepId,"spec.json");
    if(!meta || !frozen) { refuse("No finished sweep record: "+sweepId); return; }
    if(store.artifactHash(sweepId,"spec.json")!=meta->value("spec_sha256").toString()) { refuse("Sweep specification changed"); return; }
    const auto cases=frozen->value("cases").toArray(),rows=meta->value("rows").toArray();
    if(point<0 || point>=cases.size()) { refuse("No such case in the sweep"); return; }
    const auto spec=frozen->value("spec").toObject();
    const bool warm=spec.value("start").toString()=="warm";
    const auto trace=cases[point].toObject().value("trace").toString();
    // The nearest failure at or before the case on its own trace is the parent.
    QJsonObject parentRow,own;
    for(const auto &v:rows) {
        const auto row=v.toObject();
        const int at=row.value("point").toInt();
        if(at==point) own=row;
        if(row.value("trace")==trace && row.value("status")=="failed" && (at==point || (warm && at<point))) parentRow=row;
    }
    const auto state=own.value("status").toString();
    if(parentRow.isEmpty() || state=="ok" || state=="cancelled") { refuse("A cold branch starts at a failed case or a warm case after it"); return; }
    const auto failure=parentRow.value("failure_record").toObject();
    const auto run=parentRow.value("run_id").toString();
    if(failure.value("status_sha256").toString().isEmpty() || store.artifactHash(run,"status.json")!=failure.value("status_sha256").toString()
        || store.artifactHash(run,"results.json")!=failure.value("results_sha256").toString()) { refuse("Failed case evidence changed"); return; }
    QString why;
    auto design=Fluid::FluidDesign::fromJson(spec.value("design").toObject(),&why);
    if(!design) { refuse(why); return; }
    design->userText=QByteArray::fromBase64(frozen->value("user_text_base64").toString().toLatin1());
    if(design->sha256Hex()!=frozen->value("design_sha256").toString()) { refuse("Recorded design does not match its hash"); return; }
    auto plan=planSweep(*design,spec,sessions.policy.budget.sweepPoints,&why,ctx);
    if(!plan) { refuse(why); return; }
    // Repeat the recorded values. A cold case has no descendants to continue.
    plan->points.clear(); plan->traces.clear();
    for(int i=point;i<cases.size() && (i==point || warm);++i) {
        const auto entry=cases[i].toObject();
        if(entry.value("trace")!=trace) break;
        QVector<double> values;
        for(const auto &v:entry.value("values").toArray()) values.append(v.toString().toDouble());
        if(values.size()!=plan->names.size()) { refuse("Recorded case does not match the parameters"); return; }
        plan->points.append(values); plan->traces.append(trace);
    }
    const auto from=meta->value("branch").toString();
    plan->branch="cold-"+QString::number(from.section('-',1).toInt()+1);
    plan->parent={{"sweep_id",sweepId},{"sweep_sha256",store.artifactHash(sweepId,"sweep.json")},{"branch",from},{"trace",trace},
        {"point",point},{"failed_point",parentRow.value("point")},{"failure_record",failure}};
    launchSweep(tools,sessions,pool,jobs,spec,ctx,*design,*plan,reply);
}
void registerSweepTools(ToolRegistry &tools,SessionManager &sessions,EnginePool &pool,JobManager &jobs)
{
    ToolSpec t; t.name="sweep_run"; t.title=t.name; t.toolset="jobs"; t.destructive=true;
    t.description="Run a cold or ordered warm parameter sweep as a job and retain per-point evidence.";
    t.inputSchema=objectSchema({{"session",prop("string",{})},{"design",prop("object",{})},{"parameters",prop("array",{})},{"combine",enumProp({"grid","zip"},{})},{"start",enumProp({"cold","warm"},{})},{"schedule",prop("string",{})},{"retry_once",prop("boolean","One verified cold replacement on worker exit or silence, default false. Only the bundled sessile drop qualifies")},{"on_failure",enumProp({"stop","skip"},"After a failed case, default stop. skip keeps the gap, blocks its warm descendants and runs the other cases")},{"traces",enumProp({"forward","reverse","both"},"Case order, default forward; each trace starts cold")},{"silence_s",prop("number","Solve silence limit in seconds, default 600")},{"parallel",prop("integer","Most cases to run at once. Default uses every free engine but one; a warm trace always runs in order")},{"outputs",prop("array",{})},{"target",prop("string",{})}}, {"parameters"}); t.outputSchema=jobSchema();
    t.handler=[&tools,&sessions,&pool,&jobs](const QJsonObject &a,ToolContext ctx,ToolReply reply) {
        if(a.contains("session")==a.contains("design")) { reply(errorResult("Choose exactly one design or session")); return; }
        QString why; std::optional<Fluid::FluidDesign> design;
        if(a.contains("session")) { const auto *w=sessions.find(a.value("session").toString()); if(w && !w->busy()) design=w->design(); else why="Unknown or busy session"; }
        else design=Fluid::FluidDesign::fromJson(a.value("design").toObject(),&why);
        if(!design) { reply(errorResult(why.isEmpty()?"Session has no design":why)); return; }
        const auto plan=planSweep(*design,a,sessions.policy.budget.sweepPoints,&why,ctx);
        if(!plan) { if(why=="over_budget") reply({{{"needs_confirmation",true},{"kind","over_budget"}},"Sweep point budget exceeded",{},true}); else reply(errorResult(why)); return; }
        launchSweep(tools,sessions,pool,jobs,a,ctx,*design,*plan,reply);
    }; t.handler=interactiveGeneration(t.handler,sessions,t.name); tools.add(t);
    ToolSpec b; b.name="cold_branch_start"; b.title="Start cold branch"; b.toolset="jobs"; b.destructive=true;
    b.description="Rerun a failed or blocked case of a finished sweep_run or limit_family_find cold, as a new run that records its parent. The original record and its gap stay unchanged.";
    b.inputSchema=objectSchema({{"run_id",prop("string","sweep_id or family_id")},{"case",prop("string","Family case key, or sweep point number from 0")}},{"run_id","case"}); b.outputSchema=jobSchema();
    b.handler=[&tools,&sessions,&pool,&jobs](const QJsonObject &a,ToolContext ctx,ToolReply reply) {
        const auto run=a.value("run_id").toString(),key=a.value("case").toString();
        RunStore store(sessions.project);
        if(store.readJson(run,"family-spec.json")) { branchLimitFamily(sessions,pool,jobs,run,key,ctx,reply); return; }
        bool ok=false; const int point=key.toInt(&ok);
        if(!ok) { reply(errorResult("Give a sweep point number")); return; }
        branchSweep(tools,sessions,pool,jobs,run,point,ctx,reply);
    }; tools.add(b);
}
}
