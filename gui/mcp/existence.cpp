#include "existence.h"
#include "../criticalpoint.h"
#include "interactive.h"
#include "interfaceacquire.h"
#include "tools_criticalfill.h"
#include "tools_core.h"
#include "tools_study.h"
#include "runstore.h"
#include "schema.h"
#include "../actions.h"
#include "../fluid/datafiledoc.h"
#include "../fluid/evaluator.h"
#include "../fluid/fluidshape.h"
#include "../fluid/prismfield.h"
#include "../fluid/vecmath.h"
#include "../fluid/prismfield.h"
#include "../fluid/vecmath.h"
#include "../fluid/generator.h"
#include "../fluid/interfaceevents.h"
#include "../fluid/report.h"
#include "../fluid/results.h"
#include "../fluid/units.h"
#include <QCoreApplication>
#include <QElapsedTimer>
#include <QFile>
#include <QJsonDocument>
#include <QFileInfo>
#include <QThread>
#include <QTimer>
#include <QUrl>
#include <cmath>
namespace Mcp {
using namespace Fluid;
namespace {
ToolResult failure(const QString &why) { return {{{"error",why}},why,{},true}; }
QString full(double x) { return std::isfinite(x)?QString::number(x,'g',17):QString(); }
QJsonObject link(const QString &path) { return {{"type","resource_link"},{"uri",QUrl::fromLocalFile(path).toString()},{"name","Existence points"},{"mimeType","text/csv"}}; }
struct Driver:std::enable_shared_from_this<Driver> {
    QPointer<JobManager> manager; JobHandle &job; ExistencePlan plan; ExistenceRunner run; std::function<void(QJsonObject,QString)> done;
    QJsonArray rows,branches; std::optional<ContinuationBranch> branch; StepOutcome seed; double seedV=NAN; int seedIndex=0,directionIndex=0,attempts=0,accepted=0; bool seeded=false,fresh=false,finished=false;
    explicit Driver(JobHandle &h):job(h) {}
    void closeBranch() {
        if(!branch) return;
        QJsonArray points,boundaries;
        for(const auto &p:branch->points()) points.append(QJsonObject{{"v",full(p.v)},{"dump",p.outcome.dump},{"class",p.outcome.cls},{"energy",full(p.outcome.energy)},{"negative",p.outcome.negative}});
        for(const auto &b:branch->boundaries()) boundaries.append(QJsonObject{{"v_ok",full(b.vOk)},{"v_fail",full(b.vFail)},{"cause",b.cause},{"terminal",b.terminal},{"from",b.from},{"to",b.to}});
        branches.append(QJsonObject{{"direction",plan.directions[directionIndex]},{"points",points},{"boundaries",boundaries}});
        branch.reset(); ++directionIndex;
    }
    void end(const QString &state,const QString &why={}) {
        if(finished) return;
        finished=true; closeBranch();
        done({{"state",state},{"seed_v",seeded?QJsonValue(full(seedV)):QJsonValue(QJsonValue::Null)},{"branches",branches},{"rows",rows},{"attempts",attempts}},why);
    }
    void later() { auto self=shared_from_this(); if(manager) QTimer::singleShot(0,manager.data(),[self] { self->next(); }); }
    void next() {
        if(!manager || finished) return;
        if(job.cancelled()) { end("cancelled","Cancelled"); return; }
        if(plan.directions.isEmpty() && (seeded || seedIndex>=plan.seeds.size())) {
            end(seeded?"done":"no_seed"); return;
        }
        if(attempts>=plan.maximum) { end("over_budget","over_budget"); return; }
        ExistenceAttempt attempt; attempt.index=attempts;
        if(!seeded) {
            if(seedIndex>=plan.seeds.size()) { end("no_seed"); return; }
            attempt.v=plan.seeds[seedIndex]; attempt.seed=true;
        } else {
            while(!branch) {
                if(directionIndex>=plan.directions.size()) { end("done"); return; }
                auto settings=plan.settings; settings.v0=seedV;
                branch.emplace(settings,plan.directions[directionIndex]); branch->start(seed); fresh=true;
                if(branch->finished()) closeBranch();
            }
            if(branch->finished()) { closeBranch(); later(); return; }
            attempt.v=*branch->next(); attempt.direction=plan.directions[directionIndex]; attempt.restore=branch->restoreFrom();
            // A later branch starts from the seed, not where the last one ended.
            if(fresh && directionIndex>0 && attempt.restore.isEmpty()) attempt.restore=seed.dump;
            fresh=false;
        }
        ++attempts; auto self=shared_from_this(); auto once=std::make_shared<bool>(false);
        run(attempt,[self,once,attempt](StepOutcome outcome,QJsonObject row,QString why) {
            if(*once || !self->manager || self->finished) return;
            *once=true; row["v"]=full(attempt.v); row["direction"]=attempt.direction; row["seed"]=attempt.seed; if(!why.isEmpty()) { row["error"]=why; outcome.converged=false; }
            self->rows.append(row); if(terminalCause(outcome).isEmpty()) ++self->accepted;
            // Task 41: the regime driver shows accepted points per job.
            if(self->plan.progress) self->plan.progress(attempt.v,self->accepted); else self->job.setProgress(self->rows.size(),0,QString("%1 existence points recorded, limit %2").arg(self->rows.size()).arg(self->plan.maximum));
            if(self->job.cancelled()) { self->end("cancelled","Cancelled"); return; }
            if(attempt.seed) {
                ++self->seedIndex;
                if(terminalCause(outcome).isEmpty()) { self->seeded=true; self->seed=outcome; self->seedV=attempt.v; }
            } else self->branch->record(attempt.v,outcome);
            self->later();
        });
    }
};
struct Point { ExistenceAttempt attempt; ExistenceReply reply; RunRecord record; double began=0,model=0; StepOutcome outcome; QJsonObject row,state; StabilityResult stability; ReportResult report; QString commands,warmFrom; bool warm=false; };
struct Execution:std::enable_shared_from_this<Execution> {
    ToolRegistry &tools; SessionManager &sessions; EnginePool &pool; JobManager &jobs; JobHandle &job; RunStore store;
    QPointer<SessionManager> owner; QPointer<JobManager> manager; FluidDesign design; ExistencePlan plan; QJsonObject spec; ToolContext ctx;
    QPointer<Workspace> w; QString id,root,body,volumeParameter,schedule; Id family; std::shared_ptr<const GeneratedStudy> study; std::shared_ptr<const PrismProfile> profile; QByteArray model;
    ExistenceJob request; std::function<void(QJsonObject,QString)> finished; std::optional<Vec3> mirror; QElapsedTimer clock; double pointSeconds=0;
    QMap<QString,double> dumpVolumes,dumpEnergies,dumpPressures; QMap<QString,QString> dumpSignatures; QString lastDump; double current=NAN; double tolerance=NAN,meshLength=NAN,proximity=0.5,wall=0.25; bool normalized=false,applied=false;
    Execution(ToolRegistry &t,SessionManager &s,EnginePool &p,JobManager &j,JobHandle &h):tools(t),sessions(s),pool(p),jobs(j),job(h),store(s.project),owner(&s),manager(&j) {}
    bool live() const { return owner && manager; }
    double bodyPressure(const QJsonObject &state) const {
        for(const auto &v:state.value("bodies").toArray()) { const auto b=v.toObject(); if(b.value("ordinal").toString()==body) return b.value("pressure").toString().toDouble(); }
        return NAN;
    }
    void failJob(const QString &why) { if(finished) finished({},why); }
    void call(const QString &name,QJsonObject args,ToolReply cb) { const auto *t=tools.find(name); if(!t) { cb(failure("Enable design/core toolsets")); return; } QString why; if(!validateArgs(t->inputSchema,args,&why)) cb(failure(why)); else t->handler(args,ctx,cb); }
    void closeWorker(std::function<void()> cb) {
        if(!live()) return;
        if(!w) { cb(); return; }
        auto self=shared_from_this(); auto worker=w; const auto session=id; w=nullptr; id.clear();
        QObject::connect(worker.data(),&QObject::destroyed,owner.data(),[self,cb] { if(self->live()) cb(); }); sessions.close(session);
    }
    double toModel(double v) const {
        const double L0=study->scales.L0;
        if(normalized) return v*std::pow(study->reportLength/L0,3);
        return toSI(Quantity::Volume,effectiveUnits(design.units).length,v)/std::pow(L0,3);
    }
    // A regime run has many of these on one job, so it shows its own stages.
    void stage(const std::shared_ptr<Point> &p,const QString &name) { if(!plan.progress) job.setStage(QString("Point %1, V* %2: %3").arg(p->attempt.index+1).arg(p->attempt.v,0,'g',8).arg(name)); }
    void prepare() {
        clock.start();
        if(!plan.progress) job.setStage("Preparing");
        std::weak_ptr<Execution> weak=shared_from_this();
        job.watchOutput([weak]()->qint64 { const auto self=weak.lock(); return self && self->w?QFileInfo(self->w->transcriptPath()).size():0; });
        store.diskGb=sessions.policy.budget.diskGb; QString folder; root=store.create("existence",&folder); if(root.isEmpty()) { failJob(store.error()); return; }
        QString why; auto *worker=pool.acquire(&why); if(!worker) { stop({},why); return; }
        w=worker; id=sessions.addWorkspace(worker); auto self=shared_from_this();
        awaitStudyReady(sessions,worker,ctx,[self](QString why) {
            if(!self->live()) return;
            if(!why.isEmpty() || !self->w || !self->w->replaceDesign(self->design,"Existence source",&why)) { self->stop({},why.isEmpty()?"Source worker closed":why); return; }
            self->call("design_generate",{{"session",self->id},{"path",self->store.artifactPath(self->root,"model.fe")}},[self](ToolResult r) {
                if(!self->live()) return;
                if(r.isError) { self->stop({},r.summary); return; }
                QFile frozen(self->store.artifactPath(self->root,"model.fe")); QString why;
                if(!self->sessions.policy.canRead(frozen.fileName(),&why) || !frozen.open(QIODevice::ReadOnly) || frozen.size()>32*1024*1024) { self->stop({},"Cannot freeze generated source"); return; }
                self->model=frozen.readAll();
                self->call("design_apply",{{"session",self->id}},[self](ToolResult r) {
                    if(!self->live()) return;
                    if(r.isError || !self->w) { self->stop({},r.isError?r.summary:"Source worker closed"); return; }
                    self->study=self->w->appliedStudy; self->applied=true; QString why;
                    if(!self->resolve(&why)) { self->stop({},why); return; }
                    driveExistence(self->jobs,self->job,self->plan,[self](const ExistenceAttempt &a,ExistenceReply done) { self->attempt(a,done); },[self](QJsonObject result,QString why) { self->stop(result,why); });
                });
            });
        });
    }
    bool resolve(QString *why) {
        for(auto it=study->bodyFeatures.begin();it!=study->bodyFeatures.end();++it) if(it.value()==family) body=it.key();
        if(body.isEmpty()) { *why="Family has no generated body"; return false; }
        QStringList volumes; for(const auto &p:study->model.parameters) if(p.name.startsWith("volume_")) volumes.append(p.name);
        if(volumes.size()!=1) { *why="One generated volume parameter required"; return false; }
        volumeParameter=volumes[0];
        const auto *feature=design.feature(family); QString error; const auto host=feature?fluidShapeHost(design,*feature,&error):std::nullopt;
        if(!host) { *why=error.isEmpty()?"Family host unavailable":error; return false; }
        profile=std::make_shared<const PrismProfile>(scaledPrism(*host,1/study->scales.L0));
        // CC-22: the split sleeve mirrors through the centre plane normal to the anchor direction.
        if(request.split) {
            const Evaluator anchors(design); QString reason; const auto axial=anchors.length(feature->dims.value("anchor_w","0"),&reason); const auto fraction=anchors.value(feature->dims.value("anchor_s","0"),&reason);
            if(!axial || !fraction) { *why=reason; return false; }
            auto direction=prismPoint(*host,*fraction,*axial)-host->c; direction=direction-host->a*dot(direction,host->a);
            if(!(norm(direction)>0)) { *why="Anchor lies on the profile centre"; return false; }
            mirror=direction*(1/norm(direction));
        }
        if(normalized && !std::isfinite(study->reportLength)) { *why="normalized volumes need report scales"; return false; }
        const Evaluator evaluator(design); tolerance=evaluator.value(design.study.tolerance,why).value_or(NAN);
        meshLength=evaluator.length(feature->meshLength.isEmpty()?design.mesh.targetLength:feature->meshLength,why).value_or(NAN);
        if(!std::isfinite(tolerance) || !std::isfinite(meshLength)) { if(why->isEmpty()) *why="Study tolerance or mesh length unavailable"; return false; }
        return true;
    }
    void attempt(const ExistenceAttempt &attempt,ExistenceReply reply) {
        auto p=std::make_shared<Point>(); p->attempt=attempt; p->reply=reply; p->began=job.elapsedSeconds(); p->model=toModel(attempt.v); stage(p,"loading");
        QString folder; p->record.id=store.create("existence_point",&folder); p->record.kind="existence_point"; p->record.designSha256=design.sha256Hex();
        p->record.time=QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs); p->record.schedule=schedule; p->record.replay="not_run";
        p->record.paramsJson=QString::fromUtf8(QJsonDocument(QJsonObject{{"v",attempt.v},{"theta",spec.value("theta")},{"restore",attempt.restore}}).toJson(QJsonDocument::Compact));
        if(p->record.id.isEmpty()) { reply({},{},store.error()); return; }
        if(!request.seedDatafile.isEmpty()) {
            if(job.cancelled() || !w) { publish(p,"Cancelled"); return; }
            p->record.engineBuild=w->engineBuild();
            p->row["start"]="supplied_seed";
            if(!store.writeArtifact(p->record.id,"model.fe",request.seedDatafile)) { publish(p,store.error()); return; }
            reload(p,store.artifactPath(p->record.id,"model.fe"),true);
            return;
        }
        // Seed card (2026-11-15): a seed built at the design's volume and ramped to a
        // distant target by fluid_solve drags the contact line into a folded basin
        // (AR 3.0 plug at 60 deg: E -2.30 ramped, -3.09 seeded at the target). Every
        // seed and cold point therefore loads its own model with the family's
        // volume set to the point's target, so the ramp has nothing to do.
        // A target the family cannot start at (a drop larger than the profile admits)
        // falls back to the shared model and its ramp, recorded on the row.
        // Generation runs off the event loop: with a dozen jobs on one host, a
        // synchronous generate stalled every other worker's 10 s load wait.
        auto seeded=std::make_shared<QByteArray>(); auto sha=std::make_shared<QString>(); auto seedWhy=std::make_shared<QString>();
        const auto d=design; const auto fam=family; const bool norm=normalized,split=request.split; const double v=attempt.v;
        auto thread=QThread::create([d,fam,norm,split,v,seeded,sha,seedWhy] { if(!split) *seeded=pointModel(d,fam,norm,v,sha.get(),seedWhy.get()); });
        QObject::connect(QCoreApplication::instance(),&QCoreApplication::aboutToQuit,thread,[thread] { thread->wait(); });
        auto self=shared_from_this();
        QObject::connect(thread,&QThread::finished,manager.data(),[self,p,thread,seeded,sha,seedWhy,split] {
            thread->deleteLater(); if(!self->live()) return;
            if(split || !seedWhy->isEmpty()) { *seeded=self->model; p->record.designSha256=self->design.sha256Hex(); if(!seedWhy->isEmpty()) p->row["seed_fallback"]=*seedWhy; }
            else p->record.designSha256=*sha;
            if(!self->store.writeArtifact(p->record.id,"model.fe",*seeded)) { self->publish(p,self->store.error()); return; }
            if(self->job.cancelled() || !self->w) { self->publish(p,"Cancelled"); return; }
            p->record.engineBuild=self->w->engineBuild();
            // R-67: every point is solved cold the same way, because a warm step on the
            // refined mesh leaves the contact line lagging (F-30D).
            p->row["start"]=p->attempt.seed?"seed":"cold"; p->warmFrom=p->attempt.seed?QString():existenceWarmSource(p->attempt,self->lastDump);
            self->reload(p,self->store.artifactPath(p->record.id,"model.fe"),true);
        });
        thread->start();
    }
    // The family's starting shape at volume v (V* when normalized); the split sleeve
    // keeps the shared model, since its volume is derived from the drop family.
    static QByteArray pointModel(FluidDesign d,const Id &family,bool normalized,double v,QString *designSha,QString *why) {
        Fluid::Feature *f=nullptr; for(auto &g:d.features) if(g.id==family) f=&g;
        if(!f) { *why="Family feature unavailable"; return {}; }
        f->dims["volume"]=full(v); f->dims["volume_mode"]=normalized?"normalized":"physical";
        const auto g=Fluid::generate(d); if(!g.errors.isEmpty()) { *why="Seed at target volume: "+g.errors.join("; "); return {}; }
        QStringList problems; const auto bytes=Fluid::writeDesignFile(d.userText,Fluid::emitDatafile(g),&d,&problems);
        if(!problems.isEmpty()) { *why="Seed at target volume: "+problems.join("; "); return {}; }
        *designSha=d.sha256Hex(); return bytes;
    }
    // The cold solve left the branch the point continues: redo the point warm from it.
    void warmFallback(std::shared_ptr<Point> p,const QString &coldSignature) {
        QString why;
        if(!freezeExistenceWarmStart(store,p->record.id,p->warmFrom,p->commands,&why)) { publish(p,why); return; }
        p->commands.clear(); // Replay starts from the same frozen mesh as the accepted warm solve.
        p->warm=true; p->outcome=StepOutcome{}; p->stability=StabilityResult{}; p->report=ReportResult{};
        p->row["start"]="warm_fallback"; p->row["cold_signature"]=coldSignature; p->row.remove("signature");
        reload(p,store.artifactPath(p->record.id,"model.fe"),false);
    }
    void reload(std::shared_ptr<Point> p,const QString &path,bool seed) {
        QString why; if(!w || !w->loadModel(path,&why)) { publish(p,why.isEmpty()?"Worker closed":why); return; }
        auto self=shared_from_this();
        awaitStudyReady(sessions,w,ctx,[self,p,path,seed](QString why) {
            if(!self->live()) return;
            if(!why.isEmpty() || !self->w) { self->publish(p,why.isEmpty()?"Worker closed":why); return; }
            self->w->appliedStudy=self->study; self->w->appliedDesign=self->design; self->w->appliedGeneration=self->w->generation();
            if(seed) { self->seedSolve(p); return; }
            self->current=self->dumpVolumes.value(path,self->current); self->warmStep(p);
        });
    }
    void submit(std::shared_ptr<Point> p,const QString &command,std::function<void()> next) {
        p->commands+=command; auto self=shared_from_this();
        runWorkspaceCommand(sessions,id,command,ctx,[self,p,next](ToolResult r) {
            if(!self->live()) return;
            if(r.isError || !self->w) { self->publish(p,r.isError?r.summary:"Worker closed"); return; }
            next();
        },sessions.policy.budget.jobHours*3600);
    }
    void seedSolve(std::shared_ptr<Point> p) {
        auto self=shared_from_this();
        // D-243: the marker names this point in the convergence monitor; it changes nothing.
        QString step=Critical::pointMarker(pointLabel(p))+";\ncc_theta := "+full(spec.value("theta").toDouble())+";\n"+volumeParameter+" := "+full(p->model)+";\n";
        if(request.seedDatafile.isEmpty()) step+=schedule+";\n";
        else step+="gap_constant := "+full(study->gapConstant)+";\nbody["+body+"].target := "+volumeParameter+";\ng 1;\n";
        stage(p,"solving");
        submit(p,step,[self,p] { self->current=p->model; self->warmStep(p); });
    }
    // R-55: fluid_solve refines and restarts its ramp from the seed volume, so
    // warm fallback points rerun only its plain-gradient certificate. Weeding
    // here holds a ramped contact line jagged (R-66), so the mesh is left to relax.
    QString relaxText() const {
        // D-284: the flag of the seed solve must not certify a later point.
        if(design.study.solver=="newton")
            return "fluid_relax_converged := 0;\nsolve;\nif solve_status <= 1 and breakflag == 0 then { fluid_relax_converged := 1 };\n";
        QString text;
        if(design.study.conjugateGradient) text+="conj_grad on;\ngo "+QString::number(design.study.iterations)+";\nconj_grad off;\n";
        // D-243: the same loop and stop, plus a normal-residual line every 10 steps for the convergence monitor.
        return text+Critical::monitoredRelax(design.study.convergenceIterations,tolerance,true)+";\n";
    }
    QString pointLabel(const std::shared_ptr<Point> &p) const {
        const auto *f=design.feature(family);
        return QString("%1, theta %2, V* %3").arg(f?f->name:family,QString::number(spec.value("theta").toDouble(),'g',6),QString::number(p->model,'g',8));
    }
    void warmStep(std::shared_ptr<Point> p) {
        QString step=Critical::pointMarker(pointLabel(p))+";\n"; const double from=std::isfinite(current)?current:p->model;
        for(int k=1;k<=5;++k) step+="body["+body+"].target := "+full(from+(p->model-from)*k/5)+";\ng 5;\n";
        step+=volumeParameter+" := "+full(p->model)+";\n"+(schedule=="fluid_solve"?relaxText():schedule+";\n");
        stage(p,"solving"); auto self=shared_from_this(); submit(p,step,[self,p] { self->current=p->model; self->certify(p); });
    }
    void certify(std::shared_ptr<Point> p) {
        if(!w) { publish(p,"Worker closed"); return; }
        auto self=shared_from_this();
        w->queryNumericalState([self,p](QJsonObject state,QString why) {
            if(!self->live()) return;
            if(!why.isEmpty()) { self->publish(p,why); return; }
            p->state=state; p->outcome.energy=state.value("total_energy").toString().toDouble();
            double volume=NAN; for(const auto &v:state.value("bodies").toArray()) { const auto b=v.toObject(); if(b.value("ordinal").toString()==self->body) volume=b.value("volume").toString().toDouble(); }
            const bool onTarget=std::isfinite(volume) && std::fabs(volume-p->model)<=1e-8*p->model;
            p->outcome.converged=onTarget && criticalFillConvergence(state,self->design,self->schedule).value_or(false);
            p->row["converged"]=p->outcome.converged; p->row["model_volume"]=full(volume);
            self->stabilityStep(p);
        });
    }
    void stabilityStep(std::shared_ptr<Point> p) {
        stage(p,"checking stability");
        const auto path=store.artifactPath(p->record.id,p->warm?"stability-warm.txt":"stability.txt");
        auto lines=stabilityCommand(study->pinQuantities.value(body),study->gapConstant).split('\n'); lines.last()+=" >>> "+Actions::quoteString(path);
        auto self=shared_from_this();
        submit(p,lines.join('\n')+"\n",[self,p,path] {
            QFile file(path); if(!file.open(QIODevice::ReadOnly)) { self->publish(p,"Stability output unavailable"); return; }
            p->stability=parseStability(QString::fromUtf8(file.readAll()));
            if(!p->stability.valid) { self->publish(p,"Stability failed: incomplete inertia or Ritz output"); return; }
            p->outcome.negative=self->request.disabledEvents.contains("unstable")?0:p->stability.negative; p->outcome.lambdaMin=p->stability.lambdaMin;
            self->reportStep(p);
        });
    }
    void reportStep(std::shared_ptr<Point> p) {
        stage(p,"measuring");
        const auto path=store.artifactPath(p->record.id,p->warm?"report-warm.txt":"report.txt"); auto self=shared_from_this();
        // The contact-fold block appends its lines to the same report (>> appends).
        submit(p,"fluid_report() >>> "+Actions::quoteString(path)+"\n"+contactFoldCommand(*study)+" >> "+Actions::quoteString(path)+"\n",[self,p,path] {
            QFile file(path); if(!file.open(QIODevice::ReadOnly)) { self->publish(p,"Report output unavailable"); return; }
            p->report=parseReport(QString::fromUtf8(file.readAll()));
            if(!p->report.errors.isEmpty()) { self->publish(p,p->report.errors.join("; ")); return; }
            self->interfaceStep(p);
        });
    }
    void interfaceStep(std::shared_ptr<Point> p) {
        if(!w) { publish(p,"Worker closed"); return; }
        auto self=shared_from_this(); auto cancelled=ctx.cancelled; auto clock=std::make_shared<QElapsedTimer>(); clock->start();
        const auto path=store.artifactPath(p->record.id,p->warm?"interface-warm.txt":"interface.txt");
        acquireInterface(*w,design,*study,family,cancelled,path,[self,p,clock](InterfaceInput input,QString why) {
            if(!self->live()) return;
            p->row["interface_ms"]=QString::number(clock->elapsed()); p->row["interface_facets"]=int(input.facets.size()); p->row["interface_vertices"]=int(input.vertices.size());
            if(!why.isEmpty()) { self->publish(p,why); return; }
            input.profile=self->profile; const double proximity=self->proximity,wall=self->wall; const auto mirror=self->mirror;
            auto cls=std::make_shared<InterfaceResult>(); auto events=std::make_shared<EventResult>(); auto signature=std::make_shared<QString>();
            auto thread=QThread::create([input,proximity,wall,mirror,cls,events,signature] {
                *cls=classifyInterface(input); *signature=interfaceSignature(*cls,*input.profile);
                EventInput e; e.vertices=input.vertices; e.facets=input.facets; e.profile=input.profile; e.proximityFactor=proximity; e.wallFactor=wall; e.mirrorNormal=mirror;
                for(const auto &loop:cls->loops) e.loops.append(loop.vertices);
                *events=detectEvents(e);
            });
            QObject::connect(QCoreApplication::instance(),&QCoreApplication::aboutToQuit,thread,[thread] { thread->wait(); });
            QObject::connect(thread,&QThread::finished,self->manager.data(),[self,p,thread,cls,events,signature] {
                thread->deleteLater(); if(!self->live()) return;
                p->outcome.cls=cls->cls; p->outcome.events=events->events;
                if(contactFolded(p->report)) p->outcome.events.append("contact_fold");
                for(const auto &off:self->request.disabledEvents) p->outcome.events.removeAll(off);
                if(!p->warm && !p->warmFrom.isEmpty()) {
                    // F-S2B: the signature alone missed same-signature jumps to a higher state,
                    // and a cold solve that ends the branch may have left it. Either reruns warm,
                    // so every accepted point and every boundary sits on the continued branch.
                    // The energy test needs the dump-time pressure, so it runs in dumpStep.
                    const QString reason=existenceFallbackReason(existenceKeepCold(self->dumpSignatures.value(p->warmFrom),*signature),true,terminalCause(p->outcome));
                    if(!reason.isEmpty()) { p->row["fallback"]=reason; self->warmFallback(p,*signature); return; }
                }
                p->row["signature"]=*signature;
                // The distances behind each event, in mean edge lengths, so a boundary can be checked against geometry.
                p->row["mean_edge"]=full(events->meanEdge); p->row["min_self_ratio"]=full(events->minSelfRatio); p->row["min_loop_ratio"]=full(events->minLoopRatio); p->row["min_wall_ratio"]=full(events->minWallRatio);
                self->dumpStep(p);
            }); thread->start();
        });
    }
    void dumpStep(std::shared_ptr<Point> p) {
        const auto path=store.artifactPath(root,"v"+QString::number(p->attempt.index)+".dmp"); auto self=shared_from_this();
        submit(p,"dump "+Actions::quoteString(path)+"\n",[self,p,path] {
            if(!self->w) { self->publish(p,"Worker closed"); return; }
            self->w->queryNumericalState([self,p,path](QJsonObject state,QString why) {
                if(!self->live()) return;
                if(!why.isEmpty()) { self->publish(p,why); return; }
                p->state=state;
                // F-S2B energy test. The pressure published at certify, straight after the
                // convergence loop, was not the body's multiplier at some points (back-solved
                // +190 and -132 against 0.27 here, run 20261114-024913-1), so both sides use
                // this state, the one the row reports.
                const double pc=self->bodyPressure(state);
                if(!p->warm && !p->warmFrom.isEmpty()) {
                    const double vw=self->dumpVolumes.value(p->warmFrom,NAN),ew=self->dumpEnergies.value(p->warmFrom,NAN),pw=self->dumpPressures.value(p->warmFrom,NAN);
                    if(std::isfinite(ew)) p->row["energy_residual"]=full(existenceEnergyResidual(vw,ew,pw,p->model,p->outcome.energy,pc));
                    if(!existenceEnergyContinuous(vw,ew,pw,p->model,p->outcome.energy,pc)) { p->row["fallback"]="energy"; self->warmFallback(p,p->row.value("signature").toString()); return; }
                }
                // A point that failed the energy test reran warm and is never a warm source.
                p->outcome.dump=path; self->dumpVolumes[path]=p->model; self->dumpEnergies[path]=p->outcome.energy; self->dumpPressures[path]=pc; self->dumpSignatures[path]=p->row.value("signature").toString(); self->lastDump=path;
                self->fillRow(p); self->publish(p,{});
            });
        });
    }
    // Physical values use the state at the report revision; energy is the certified one.
    void fillRow(std::shared_ptr<Point> p) {
        const auto physical=toPhysical(*study,p->state,p->report); double free=NAN,pressure=NAN,wetted=0; bool anyWall=false;
        for(const auto &b:physical.bodies) { free=b.freeArea; pressure=b.pressure; }
        for(const auto &wallRow:physical.walls) if(std::isfinite(wallRow.wettedArea)) { wetted+=wallRow.wettedArea; anyWall=true; }
        const double L0=study->scales.L0,Lref=study->reportLength;
        p->row["class"]=p->outcome.cls; p->row["energy"]=full(p->outcome.energy); p->row["free_area"]=full(free); p->row["wetted_area"]=anyWall?full(wetted):QString();
        p->row["pressure"]=full(pressure); p->row["lambda_min"]=full(p->stability.lambdaMin); p->row["negative"]=p->stability.negative; p->row["neutral"]=p->stability.neutral;
        p->row["events"]=QJsonArray::fromStringList(p->outcome.events); p->row["dump"]=p->outcome.dump; p->row["theta"]=spec.value("theta");
        if(std::isfinite(Lref)) { p->row["v_star"]=full(p->model*std::pow(L0/Lref,3)); p->row["e_star"]=full(p->outcome.energy*std::pow(L0/Lref,2)); }
    }
    void publish(std::shared_ptr<Point> p,const QString &why) {
        if(!live()) return;
        const auto transcript=w?w->transcriptPath():QString();
        if(!store.writeArtifact(p->record.id,"run.cmd",p->commands.toUtf8())) { p->reply(p->outcome,p->row,store.error()); return; }
        auto evidence=p->row; evidence["provenance"]=QJsonObject{{"datafile_sha256",store.artifactHash(p->record.id,"model.fe")},{"commands_sha256",store.artifactHash(p->record.id,"run.cmd")}};
        ToolResult output{evidence,why,{},!why.isEmpty()};
        const double elapsed=job.elapsedSeconds()-p->began;
        const auto recorded=recordStudyRun(sessions,store,p->record,{},transcript,p->state,output,elapsed);
        if(recorded.structured.value("run_id")!=p->record.id) { p->reply(p->outcome,p->row,recorded.summary); return; }
        if(p->warm) {
            auto status=store.readJson(p->record.id,"status.json");
            if(!status) { p->reply(p->outcome,p->row,store.error()); return; }
            auto hashes=status->value("artifacts_sha256").toObject();
            for(const auto &name:{"cold-model.fe","cold-run.cmd","warm-start.dmp"}) hashes[name]=store.artifactHash(p->record.id,name);
            (*status)["artifacts_sha256"]=hashes;
            if(!store.writeArtifact(p->record.id,"status.json",QJsonDocument(*status).toJson(),true)) { p->reply(p->outcome,p->row,store.error()); return; }
        }
        pointSeconds+=elapsed;
        p->row["run_id"]=p->record.id; p->reply(p->outcome,p->row,why);
    }
    QByteArray csv(const QJsonArray &rows) const {
        const QStringList columns{"v","v_star","theta","class","signature","energy","e_star","free_area","wetted_area","pressure","lambda_min","negative","neutral","events","converged","dump","run_id","error"};
        QByteArray out=columns.join(',').toUtf8()+"\n";
        for(const auto &v:rows) {
            const auto row=v.toObject(); QStringList cells;
            for(const auto &c:columns) {
                const auto x=row.value(c); QString cell=x.isArray()?x.toVariant().toStringList().join(';'):x.isBool()?(x.toBool()?"1":"0"):x.isDouble()?QString::number(x.toDouble(),'g',17):x.toString();
                cell.replace('"',"\"\""); cells.append('"'+cell+'"');
            }
            out+=cells.join(',').toUtf8()+"\n";
        }
        return out;
    }
    void stop(QJsonObject result,QString why) {
        auto self=shared_from_this();
        closeWorker([self,result,why]() mutable {
            if(result.isEmpty()) result={{"state","failed"},{"branches",QJsonArray{}},{"rows",QJsonArray{}},{"attempts",0}};
            const auto rows=result.value("rows").toArray();
            result["advisory"]=true; result["units"]=QJsonObject{{"energy","engine_energy"},{"free_area","m^2"},{"wetted_area","m^2"},{"pressure","Pa"},{"v_star","1"},{"e_star","1"}};
            if(!self->store.writeArtifact(self->root,"existence.csv",self->csv(rows)) || !self->store.writeArtifact(self->root,"existence.json",QJsonDocument(result).toJson())) why=self->store.error();
            auto status=self->store.readJson(self->root,"status.json");
            if(!status) { self->failJob(self->store.error()); return; }
            (*status)["status"]=self->job.cancelled()?"cancelled":why.isEmpty()?"ok":"failed";
            (*status)["existence_state"]=result.value("state");
            // Point runs already charge their measured solve time. The parent
            // retains setup/cleanup time, including failures before any point.
            (*status)["elapsed_s"]=std::max(0.0,self->clock.elapsed()/1000.0-self->pointSeconds);
            if(!why.isEmpty()) (*status)["error"]=why;
            if(!self->store.writeArtifact(self->root,"status.json",QJsonDocument(*status).toJson(),true)) { self->failJob(self->store.error()); return; }
            result["artifacts"]=QJsonArray{link(self->store.artifactPath(self->root,"existence.csv"))};
            if(!why.isEmpty()) result["error"]=why;
            self->finished(result,why);
        });
    }
};
}
std::function<void()> runExistenceJob(ToolRegistry &tools,SessionManager &sessions,EnginePool &pool,JobManager &jobs,JobHandle &job,ExistenceJob spec,ToolContext ctx,std::function<void(QJsonObject,QString)> done)
{
    auto e=std::make_shared<Execution>(tools,sessions,pool,jobs,job); e->design=spec.design; e->plan=spec.plan; e->spec=spec.spec; e->ctx=ctx; e->schedule=spec.schedule; e->family=spec.family; e->proximity=spec.proximity; e->wall=spec.wall; e->normalized=spec.normalized; e->request=spec; e->finished=std::move(done);
    std::weak_ptr<Execution> weak=e; e->ctx.cancelled=[weak] { const auto e=weak.lock(); return !e || !e->live() || e->job.cancelled(); };
    e->prepare();
    return [weak] { if(const auto e=weak.lock()) if(e->w) e->w->cancel(); };
}
void driveExistence(JobManager &manager,JobHandle &job,ExistencePlan plan,ExistenceRunner run,std::function<void(QJsonObject,QString)> done)
{
    auto d=std::make_shared<Driver>(job); d->manager=&manager; d->plan=std::move(plan); d->run=std::move(run); d->done=std::move(done); d->next();
}
QString existenceWarmSource(const ExistenceAttempt &attempt,const QString &lastDump)
{
    return attempt.restore.isEmpty()?lastDump:attempt.restore;
}
bool existenceKeepCold(const QString &warmSignature,const QString &coldSignature)
{
    return warmSignature.isEmpty() || warmSignature==coldSignature;
}
QString existenceFallbackReason(bool sameSignature,bool continuous,const QString &terminal)
{
    if(!sameSignature) return "signature";
    if(!continuous) return "energy";
    if(!terminal.isEmpty()) return "terminal:"+terminal;
    return {};
}
double existenceEnergyResidual(double vWarm,double eWarm,double pWarm,double v,double e,double p)
{
    return e-(eWarm+(pWarm+p)/2*(v-vWarm));
}
bool existenceEnergyContinuous(double vWarm,double eWarm,double pWarm,double v,double e,double p)
{
    if(!std::isfinite(vWarm) || !std::isfinite(eWarm) || !std::isfinite(pWarm) || !std::isfinite(p)) return true;
    // The trapezoid error on a smooth branch is O(dV^3); a quarter of the step's
    // predicted change is far above it and above cold-remesh noise at the
    // campaign steps (session-2 triage: accepted steps <= 1%, jumps >= 150%).
    // A false alarm costs one warm solve, a miss an invented limit.
    return std::fabs(existenceEnergyResidual(vWarm,eWarm,pWarm,v,e,p))<=0.25*std::fabs((pWarm+p)/2*(v-vWarm));
}
bool freezeExistenceWarmStart(RunStore &store,const QString &run,const QString &source,const QString &coldCommands,QString *why)
{
    auto refuse=[&] { if(why) *why=store.error(); return false; };
    if(!store.copyArtifact(run,"warm-start.dmp",source) || !store.copyArtifact(run,"cold-model.fe",store.artifactPath(run,"model.fe")) ||
       !store.writeArtifact(run,"cold-run.cmd",coldCommands.toUtf8())) return refuse();
    QFile frozen(store.artifactPath(run,"warm-start.dmp"));
    if(!frozen.open(QIODevice::ReadOnly) || frozen.size()>32*1024*1024) { if(why) *why="Cannot read frozen warm start"; return false; }
    if(!store.writeArtifact(run,"model.fe",frozen.readAll(),true)) return refuse();
    if(why) why->clear();
    return true;
}
std::optional<FluidDesign> existenceDesign(const FluidDesign &source,const QJsonObject &a,QString *why)
{
    auto d=source; const auto wanted=a.value("family").toString(); const Feature *family=nullptr;
    for(auto &f:d.features) if(f.kind==FeatureKind::FluidShape) { const bool match=f.id==wanted; f.suppressed=!match; if(match) family=&f; }
    if(!family) { *why="Family must be a FluidShape id"; return {}; }
    const auto geometry=a.value("geometry").toObject();
    for(auto it=geometry.begin();it!=geometry.end();++it) {
        auto p=std::find_if(d.parameters.begin(),d.parameters.end(),[&](const DesignParameter &x) { return x.name==it.key(); });
        if(p==d.parameters.end()) { *why="Unknown geometry parameter: "+it.key(); return {}; }
        p->expression=it.value().isDouble()?full(it.value().toDouble()):it.value().toString();
    }
    const auto host=fluidShapeHost(d,*family,why); if(!host) return {};
    const auto theta=full(a.value("theta").toDouble());
    auto parameter=std::find_if(d.parameters.begin(),d.parameters.end(),[](const DesignParameter &x) { return x.name=="cc_theta"; });
    if(parameter==d.parameters.end()) d.parameters.append({Authoring::newAuthorId(),"cc_theta",theta,true}); else { parameter->expression=theta; parameter->runtime=true; }
    bool found=false; for(auto &angle:d.angles) if(angle.fluid==family->fluid && angle.wall==host->host) { angle.degrees="cc_theta"; found=true; }
    if(!found) d.angles.append({family->fluid,host->host,"cc_theta"});
    return d;
}
QJsonObject existenceSchema()
{
    return objectSchema({{"design",prop("object","Full design document")},{"family",prop("string","FluidShape feature ID")},{"theta",prop("number","Contact angle, degrees")},{"geometry",prop("object","Design parameter overrides, name to value")},
        {"v0",prop("array","Seed volumes tried in order")},{"v_min",prop("number","Lower volume bound")},{"v_max",prop("number","Upper volume bound")},{"step",prop("number","Volume step")},{"min_step",prop("number","Bracket width, default 0.01")},
        {"directions",enumProp({"both","up","down","seed_only"},{})},{"thresholds",prop("object","proximity and wall factors, default 0.5 and 0.25")},{"disabled_events",prop("array","Events that do not end a branch, for example unstable; rows keep their values")},{"schedule",prop("string","Generated command, default fluid_solve")},{"normalized",prop("boolean","Volumes are V* from report scales")},
        {"seed_datafile",prop("string","Project datafile matching the applied design; seed_only with one volume. Preserves the input mesh during relaxation.")}},
        {"design","family","theta","v0","v_min","v_max","step"});
}
void findExistence(ToolRegistry &tools,SessionManager &sessions,EnginePool &pool,JobManager &jobs,const QJsonObject &args,ToolContext context,std::function<void(ToolResult)> done)
{
    auto run=[&tools,&sessions,&pool,&jobs](const QJsonObject &a,ToolContext ctx,ToolReply reply) {
        QString why; if(!validateArgs(existenceSchema(),a,&why)) { reply(failure(why)); return; }
        auto source=FluidDesign::fromJson(a.value("design").toObject(),&why); if(!source) { reply(failure(why)); return; }
        ExistencePlan plan; for(const auto &v:a.value("v0").toArray()) if(v.isDouble()) plan.seeds.append(v.toDouble());
        plan.settings.vMin=a.value("v_min").toDouble(); plan.settings.vMax=a.value("v_max").toDouble(); plan.settings.step=a.value("step").toDouble(); plan.settings.minStep=a.value("min_step").toDouble(0.01);
        const auto &s=plan.settings;
        if(plan.seeds.isEmpty() || !std::isfinite(s.vMin) || !std::isfinite(s.vMax) || s.vMin>=s.vMax || !(s.step>0) || !(s.minStep>0) || s.minStep>s.step) { reply(failure("Invalid volume range, step or seeds")); return; }
        for(double v:plan.seeds) if(!(v>s.vMin && v<s.vMax)) { reply(failure("Seed volumes must lie inside the range")); return; }
        const auto direction=a.value("directions").toString("both");
        if(direction=="both" || direction=="up") plan.directions.append(1);
        if(direction=="both" || direction=="down") plan.directions.append(-1);
        const auto thresholds=a.value("thresholds").toObject(); const double proximity=thresholds.value("proximity").toDouble(0.5),wall=thresholds.value("wall").toDouble(0.25);
        if(!(proximity>0) || !(wall>0)) { reply(failure("Thresholds must be positive")); return; }
        plan.maximum=sessions.policy.budget.sweepPoints; if(jobs.runtimeSeconds()>=sessions.policy.budget.jobHours*3600) { reply({{{"error","over_budget"},{"needs_confirmation",true},{"kind","over_budget"}},"over_budget",{},true}); return; }
        auto design=existenceDesign(*source,a,&why); if(!design) { reply(failure(why)); return; }
        const auto study=toolStudy(*design,ctx); if(!study.errors.isEmpty()) { reply(failure(study.errors.join("; "))); return; }
        const QString schedule=a.value("schedule").toString("fluid_solve"); const auto *v=study.program.variableNamed(schedule);
        if(!v || v->role!="command") { reply(failure("Unknown generated schedule")); return; }
        ExistenceJob spec; spec.design=*design; spec.plan=plan; spec.spec=a; spec.schedule=schedule; spec.family=a.value("family").toString(); spec.proximity=proximity; spec.wall=wall; spec.normalized=a.value("normalized").toBool(); for(const auto &off:a.value("disabled_events").toArray()) spec.disabledEvents<<off.toString();
        if(a.contains("seed_datafile")) {
            if(direction!="seed_only" || plan.seeds.size()!=1 || schedule!="fluid_solve" || design->study.fixedScaleWindow) {
                reply(failure("A supplied seed requires seed_only, one volume and the ordinary fluid_solve relaxation")); return;
            }
            const auto path=sessions.policy.resolve(a.value("seed_datafile").toString(),sessions.project);
            if(!sessions.policy.canRead(path,&why)) { reply(failure(why)); return; }
            QFile source(path);
            if(!source.open(QIODevice::ReadOnly)) { reply(failure(source.errorString())); return; }
            constexpr qint64 limit=32*1024*1024;
            spec.seedDatafile=source.read(limit+1);
            if(spec.seedDatafile.isEmpty() || spec.seedDatafile.size()>limit || source.error()!=QFileDevice::NoError) {
                reply(failure("Supplied seed must be a readable nonempty datafile of at most 32 MiB")); return;
            }
        }
        const auto id=jobs.start("existence_find",{},[&tools,&sessions,&pool,&jobs,spec,ctx](JobHandle &h) {
            h.engineSeconds=[&h] { return h.elapsedSeconds(); };
            const auto cancel=runExistenceJob(tools,sessions,pool,jobs,h,spec,ctx,[&h](QJsonObject result,QString why) {
                if(result.value("rows").toArray().size()>20) { result["rows"]=QJsonArray{}; result["rows_in_file"]=true; }
                if(!why.isEmpty()) h.fail(why,result); else h.finish(result);
            });
            h.setCancelHandler(cancel);
        }); reply({jobJson(*jobs.status(id),true),"Existence search queued",{},false});
    };
    interactiveGeneration(run,sessions,"existence_find")(args,context,done);
}
}
