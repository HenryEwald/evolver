#include "tools_criticalfill.h"
#include "interactive.h"
#include "tools_topology.h"
#include "tools_study.h"
#include "tools_core.h"
#include "sessions.h"
#include "jobs.h"
#include "runstore.h"
#include "schema.h"
#include "../actions.h"
#include "../fluid/generator.h"
#include "../fluid/tankvolume.h"
#include "../fluid/evaluator.h"
#include <QFile>
#include <QFileInfo>
#include <QCoreApplication>
#include <QJsonDocument>
#include <QThread>
#include <QUrl>
#include <QCryptographicHash>
#include <atomic>
#include <algorithm>
#include <stdexcept>
namespace Mcp {
namespace {
using namespace Fluid;
ToolResult failure(const QString &why) { QJsonObject result{{"error",why}}; if(why=="over_budget" || why.startsWith("budget:")) { result["needs_confirmation"]=true; result["kind"]="over_budget"; } return {result,why,{},true}; }
QJsonObject link(const QString &path) { return {{"type","resource_link"},{"uri",QUrl::fromLocalFile(path).toString()},{"name","Critical fill probes"},{"mimeType","application/json"}}; }
QJsonObject compactProbe(QJsonObject row)
{
    for(const auto &key:{"fill","energy","gas_volume","target_volume","minimum_gap","centroid_shift","volume_relative_difference","voxel_size"}) {
        const auto value=row.value(key); if(value.isString()) row[key]=compactNumber(value.toString(),false);
        else if(value.isDouble()) row[key]=compactNumber(QString::number(value.toDouble(),'g',17),false);
    }
    QJsonArray regions; for(const auto &v:row.value("regions").toArray()) { auto region=v.toObject(); region["volume"]=compactNumber(region.value("volume").toString(),false); regions.append(region); }
    if(row.contains("regions")) row["regions"]=regions;
    return row;
}
struct Driver:std::enable_shared_from_this<Driver> {
    QPointer<JobManager> manager; JobHandle &job; CriticalFillPlan plan; int maximum,pending=0; bool endpoints=true,finished=false,invert=false;
    FillProbeRunner probe; std::function<void(CriticalFillPlan,QJsonArray,QString)> done; QJsonArray rows; QString error;
    explicit Driver(JobHandle &h):job(h) {}
    void finish(QString why={}) { if(finished || !manager) return; finished=true; done(plan,rows,why); }
    void next() {
        if(!manager) return;
        if(job.cancelled()) { plan.state="cancelled"; finish("Cancelled"); return; }
        if(plan.state!="running") { finish(error); return; }
        const auto fills=endpoints?(plan.perRound==1?QVector<double>{rows.isEmpty()?plan.lo:plan.hi}:QVector<double>{plan.lo,plan.hi}):nextFills(plan);
        if(fills.isEmpty()) { plan.state=plan.hi-plan.lo<=plan.tolerance?"done":"failed"; finish(); return; }
        if(rows.size()+fills.size()>maximum) { plan.state="over_budget"; finish("over_budget"); return; }
        pending=fills.size(); auto self=shared_from_this();
        for(int lane=0;lane<fills.size();++lane) {
            auto once=std::make_shared<bool>(false); const double fill=fills[lane];
            probe(fill,lane,[self,once,fill](QJsonObject result,QString why) {
                if(*once || !self->manager || self->finished) return;
                *once=true;
                result["fill"]=fill; if(!why.isEmpty()) result["error"]=why; self->rows.append(result);
                const bool valid=why.isEmpty() && result.value("event").isBool();
                if(!valid) self->plan.state="failed";
                if(!self->endpoints && valid) recordProbe(self->plan,{fill,result.value("event").toBool()!=self->invert?FillProbe::Yes:FillProbe::No,result.value("run_id").toString()});
                if(!why.isEmpty()) self->error=why;
                self->job.setProgress(self->rows.size(),0,QString("%1 probes recorded, limit %2").arg(self->rows.size()).arg(self->maximum));
                if(--self->pending) return; // retain every probe from a dispatched round
                if(self->endpoints && self->rows.size()>=2) {
                    self->endpoints=false;
                    if(self->plan.state=="running") {
                        auto low=self->rows[0].toObject(),high=self->rows[1].toObject();
                        if(low["fill"].toDouble()>high["fill"].toDouble()) std::swap(low,high);
                        if(low.value("event")==high.value("event")) self->plan.state="not_bracketed";
                        else {
                            self->invert=!low.value("event").toBool();
                            recordProbe(self->plan,{low["fill"].toDouble(),FillProbe::Yes,low["run_id"].toString()});
                            recordProbe(self->plan,{high["fill"].toDouble(),FillProbe::No,high["run_id"].toString()});
                        }
                    }
                }
                QTimer::singleShot(0,self->manager.data(),[self] { self->next(); });
            });
        }
    }
};
}
void driveCriticalFill(JobManager &manager,JobHandle &job,Fluid::CriticalFillPlan plan,int maximum,FillProbeRunner probe,std::function<void(Fluid::CriticalFillPlan,QJsonArray,QString)> done)
{
    auto d=std::make_shared<Driver>(job); d->manager=&manager; d->plan=plan; d->maximum=maximum; d->probe=std::move(probe); d->done=std::move(done); d->next();
}
namespace {
struct Lane { QPointer<Workspace> w; QString id,history; };
struct Probe { RunRecord record; double fill=0,began=0; int lane=0,number=0; QString commands; QJsonObject state,result; std::function<void(QJsonObject,QString)> done; };
struct Execution:std::enable_shared_from_this<Execution> {
    ToolRegistry &tools; SessionManager &sessions; EnginePool &pool; JobManager &jobs; JobHandle &job; RunStore store;
    QPointer<SessionManager> owner; QPointer<JobManager> manager; FluidDesign design; QJsonObject spec; ToolContext ctx;
    QVector<Lane> lanes; std::shared_ptr<const GeneratedStudy> study; QByteArray model; QString root,body,command; double tankVolume=0,preparation=-1; Vec3 tankCentroid;
    QVector<std::shared_ptr<Probe>> liveProbes; double savedSeconds=0; int launched=0;
    std::shared_ptr<double> chargedSeconds=std::make_shared<double>(0);
    Execution(ToolRegistry &t,SessionManager &s,EnginePool &p,JobManager &j,JobHandle &h):tools(t),sessions(s),pool(p),jobs(j),job(h),store(s.project),owner(&s),manager(&j) {}
    bool live() const { return owner && manager; }
    void failJob(const QString &why) { if(job.engineSeconds) job.engineSeconds(); job.fail(why,failure(why).structured); }
    void call(const QString &name,QJsonObject args,ToolReply cb) { const auto *t=tools.find(name); if(!t) { cb(failure("Enable design/core toolsets")); return; } QString why; if(!validateArgs(t->inputSchema,args,&why)) cb(failure(why)); else t->handler(args,ctx,cb); }
    void close(int index,std::function<void()> cb) {
        if(!live()) return;
        if(!lanes[index].w) { cb(); return; }
        auto self=shared_from_this(); auto w=lanes[index].w; const auto id=lanes[index].id;
        lanes[index].w=nullptr; lanes[index].id.clear();
        QObject::connect(w.data(),&QObject::destroyed,owner.data(),[self,cb] { if(self->live()) cb(); }); sessions.close(id);
    }
    void stop(CriticalFillPlan plan,QJsonArray rows,QString error) {
        auto self=shared_from_this(); auto pending=std::make_shared<int>(lanes.size());
        auto finish=[self,plan,rows,error] {
            if(!self->live()) return;
            QVector<QJsonObject> ordered; for(const auto &v:rows) ordered.append(v.toObject());
            std::sort(ordered.begin(),ordered.end(),[](const QJsonObject &a,const QJsonObject &b) { return a["fill"].toDouble()<b["fill"].toDouble(); });
            QJsonArray sorted; for(const auto &v:ordered) sorted.append(v);
            QJsonObject result{{"state",plan.state},{"bracket",QJsonArray{plan.lo,plan.hi}},{"advisory",true},{"probes",sorted},{"probe_count",rows.size()},
                {"start",self->spec.value("start").toString("cold")},{"per_round",plan.perRound},{"error",error},{"volume_relative_tolerance",1e-8},
                {"units",QJsonObject{{"fill","1"},{"minimum_gap","model_length"},{"energy","engine_energy"},{"gas_volume","model_length^3"},{"target_volume","model_length^3"},{"volume","model_length^3"},{"centroid_shift","model_length"},{"volume_relative_difference","1"}}},
                {"event_definition",self->spec.value("event").toString()+": gas vertices against analytic walls/feature; centroid shift is from tank centroid"}};
            if(!self->store.writeArtifact(self->root,"critical-fill.json",QJsonDocument(result).toJson())) { self->failJob(self->store.error()); return; }
            auto status=self->store.readJson(self->root,"status.json"); if(!status) { self->failJob(self->store.error()); return; }
            (*status)["status"]=error.isEmpty()?"ok":self->job.cancelled()?"cancelled":"failed"; (*status)["elapsed_s"]=self->preparation>=0?self->preparation:self->job.elapsedSeconds();
            if(!self->store.writeArtifact(self->root,"status.json",QJsonDocument(*status).toJson(),true)) { self->failJob(self->store.error()); return; }
            result["artifacts"]=QJsonArray{link(self->store.artifactPath(self->root,"critical-fill.json"))};
            if(rows.size()>20) { result["probes"]=QJsonArray{}; result["probes_in_file"]=true; }
            else { QJsonArray compact; for(auto row:ordered) { const auto regions=row.value("regions").toArray(); if(regions.size()>200) { row["regions"]=QJsonArray{}; row["region_count"]=regions.size(); row["regions_in_file"]=true; } compact.append(compactProbe(row)); } result["probes"]=compact; }
            result["bracket"]=QJsonArray{compactNumber(QString::number(plan.lo,'g',17),false),compactNumber(QString::number(plan.hi,'g',17),false)};
            self->job.engineSeconds(); // retain the final charge after Execution is released
            if(!error.isEmpty()) { auto details=failure(error).structured; for(auto i=details.begin();i!=details.end();++i) result[i.key()]=i.value(); self->job.fail(error,result); }
            else self->job.finish(result);
        };
        if(lanes.isEmpty()) { finish(); return; }
        for(int i=0;i<lanes.size();++i) close(i,[pending,finish] { if(--*pending==0) finish(); });
    }
    void stage(const std::shared_ptr<Probe> &p,const QString &name) { job.setStage(QString("Probe %1, fill %2: %3").arg(p->number).arg(p->fill,0,'g',6).arg(name)); }
    void prepare(CriticalFillPlan plan) {
        std::weak_ptr<Execution> weak=shared_from_this(); job.setStage("Preparing");
        job.watchOutput([weak] { qint64 bytes=0; if(const auto self=weak.lock()) for(const auto &lane:self->lanes) if(lane.w) bytes+=QFileInfo(lane.w->transcriptPath()).size(); return bytes; }); const auto total=chargedSeconds;
        job.engineSeconds=[weak,total] {
            if(const auto self=weak.lock()) {
                *total=self->preparation<0?self->job.elapsedSeconds():self->preparation+self->savedSeconds;
                for(const auto &p:self->liveProbes) *total+=self->job.elapsedSeconds()-p->began;
            }
            return *total;
        };
        store.diskGb=sessions.policy.budget.diskGb; QString folder; root=store.create("critical_fill",&folder);
        if(root.isEmpty()) { failJob(store.error()); return; }
        lanes.resize(std::max(2,plan.perRound)); QString why; auto *w=pool.acquire(&why);
        if(!w) { plan.state="failed"; stop(plan,{},why); return; } lanes[0].w=w; lanes[0].id=sessions.addWorkspace(w);
        auto self=shared_from_this(); awaitStudyReady(sessions,w,ctx,[self,plan](QString why) mutable {
            if(!self->live()) return;
            if(!why.isEmpty() || !self->lanes[0].w || !self->lanes[0].w->replaceDesign(self->design,"Critical fill source",&why)) { plan.state="failed"; self->stop(plan,{},why.isEmpty()?"Source worker closed":why); return; }
            self->call("design_generate",{{"session",self->lanes[0].id},{"path",self->store.artifactPath(self->root,"model.fe")}},[self,plan](ToolResult r) mutable {
                if(!self->live()) return;
                if(r.isError) { plan.state="failed"; self->stop(plan,{},r.summary); return; }
                QFile frozen(self->store.artifactPath(self->root,"model.fe")); QString why;
                if(!self->sessions.policy.canRead(frozen.fileName(),&why) || !frozen.open(QIODevice::ReadOnly) || frozen.size()>32*1024*1024) { plan.state="failed"; self->stop(plan,{},"Cannot freeze generated source"); return; } self->model=frozen.readAll();
                self->call("design_apply",{{"session",self->lanes[0].id}},[self,plan](ToolResult r) mutable {
                    if(!self->live()) return;
                    if(r.isError || !self->lanes[0].w) { plan.state="failed"; self->stop(plan,{},r.isError?r.summary:"Source worker closed"); return; }
                    self->study=self->lanes[0].w->appliedStudy; QFile f(self->store.artifactPath(self->root,"model.fe")); QString why;
                    if(!self->sessions.policy.canRead(f.fileName(),&why) || !f.open(QIODevice::ReadOnly) || f.size()>32*1024*1024 || f.readAll()!=self->model) { plan.state="failed"; self->stop(plan,{},"Validated source changed"); return; }
                    self->close(0,[self,plan] { self->preparation=self->job.elapsedSeconds();
                        driveCriticalFill(self->jobs,self->job,plan,self->sessions.policy.budget.sweepPoints,[self](double fill,int lane,auto done) { self->probe(fill,lane,done); },[self](auto p,auto rows,auto why) { self->stop(p,rows,why); });
                    });
                });
            });
        });
    }
    void probe(double fill,int lane,std::function<void(QJsonObject,QString)> done) {
        auto p=std::make_shared<Probe>(); p->fill=fill; p->lane=lane; p->number=++launched; p->began=job.elapsedSeconds(); p->done=done; stage(p,"loading");
        QString folder; p->record.id=store.create("critical_fill_probe",&folder); p->record.kind="critical_fill_probe"; p->record.designSha256=design.sha256Hex();
        p->record.time=QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs); // S4 step 4: membership is stored with the row, not inferred from start
        // time: the parent critical_fill run, its job, and that no cache was used.
        p->record.paramsJson=QString::fromUtf8(QJsonDocument(QJsonObject{{"fill",fill},{"parent_run",root},{"parent_job",job.id()},{"cached",false}}).toJson(QJsonDocument::Compact)); p->record.schedule=command; p->record.replay="not_run";
        if(p->record.id.isEmpty()) { done({},store.error()); return; }
        liveProbes.append(p);
        if(!store.writeArtifact(p->record.id,"model.fe",model)) { save(p,store.error()); return; }
        if(job.cancelled()) { save(p,"Cancelled"); return; }
        auto self=shared_from_this();
        if(lanes[lane].w) { execute(p); return; }
        QString why; auto *w=pool.acquire(&why); if(!w) { save(p,why); return; }
        lanes[lane].w=w; lanes[lane].id=sessions.addWorkspace(w);
        awaitStudyReady(sessions,w,ctx,[self,p](QString why) {
            if(!self->live()) return;
            auto &lane=self->lanes[p->lane]; QFile source(self->store.artifactPath(p->record.id,"model.fe"));
            if(!why.isEmpty() || !self->sessions.policy.canRead(source.fileName(),&why) || !source.open(QIODevice::ReadOnly) || source.readAll()!=self->model || !lane.w || !lane.w->replaceDesign(self->design,"Critical fill probe",&why) || !lane.w->loadModel(source.fileName(),&why)) { self->save(p,why.isEmpty()?"Probe source changed or worker closed":why); return; }
            awaitStudyReady(self->sessions,lane.w,self->ctx,[self,p](QString why) { if(!self->live()) return;
                auto w=self->lanes[p->lane].w; if(!why.isEmpty() || !w) { self->save(p,why.isEmpty()?"Probe worker closed":why); return; }
                w->appliedStudy=self->study; w->appliedDesign=self->design; w->appliedGeneration=w->generation(); self->execute(p);
            });
        });
    }
    void execute(std::shared_ptr<Probe> p) {
        auto &lane=lanes[p->lane]; if(!lane.w || job.cancelled()) { save(p,"Cancelled or closed worker"); return; }
        p->record.engineBuild=lane.w->engineBuild();
        const QString step="body["+body+"].target := "+QString::number((1-p->fill)*tankVolume,'g',17)+";\n"+command+";\n"+(spec.value("require_convergence").toBool()?settleCommand(*study,design,spec.value("schedule").toString("fluid_solve")):QString())+"fluid_report();\nprintf \"EVOLVER_REPLAY_ENERGY %21.17g\\n\", total_energy;\n";
        const bool warm=spec.value("start").toString("cold")=="warm"; p->commands=warm?lane.history+step:step; lane.history=p->commands;
        if(!store.writeArtifact(p->record.id,"run.cmd",p->commands.toUtf8())) { save(p,store.error()); return; }
        stage(p,"solving"); auto self=shared_from_this(); runWorkspaceCommand(sessions,lane.id,step,ctx,[self,p](ToolResult r) {
            if(!self->live()) return;
            auto w=self->lanes[p->lane].w;
            if(r.isError || !w) { self->save(p,r.isError?r.summary:"Probe worker closed"); return; }
            w->queryNumericalState([self,p](QJsonObject state,QString why) { if(!self->live()) return; p->state=state;
                if(!why.isEmpty() || state.value("detail_truncated").toBool() || !state.value("volumes_current").toBool(true)) { self->save(p,why.isEmpty()?"Stale/truncated probe state":why); return; }
                self->stage(p,"measuring");
                self->classify(p);
            });
        },sessions.policy.budget.jobHours*3600);
    }
    void classify(std::shared_ptr<Probe> p);
    void save(std::shared_ptr<Probe> p,QString why) {
        if(!live()) return;
        auto self=shared_from_this(); auto &lane=lanes[p->lane]; const QString transcript=lane.w?lane.w->transcriptPath():QString();
        auto publish=[self,p,why,transcript] {
            if(!self->live()) return;
            auto result=p->result; QString error=why;
            const auto expected=QString::fromLatin1(QCryptographicHash::hash(self->model,QCryptographicHash::Sha256).toHex());
            if(error.isEmpty() && self->store.artifactHash(p->record.id,"model.fe")!=expected) error="Recorded probe source changed";
            result["provenance"]=QJsonObject{{"datafile_sha256",self->store.artifactHash(p->record.id,"model.fe")},{"commands_sha256",self->store.artifactHash(p->record.id,"run.cmd")},{"design_sha256",self->design.sha256Hex()}};
            result["cancelled"]=self->job.cancelled(); ToolResult output{result,error,{},!error.isEmpty()};
            // Retain failed setup records too, without pretending they replay.
            for(const auto &name:{"model.fe","run.cmd"}) if(!QFileInfo::exists(self->store.artifactPath(p->record.id,name))) self->store.writeArtifact(p->record.id,name,{});
            const double seconds=self->job.elapsedSeconds()-p->began;
            auto recorded=recordStudyRun(self->sessions,self->store,p->record,{},transcript,p->state,output,seconds);
            self->savedSeconds+=seconds; self->liveProbes.removeOne(p); self->job.engineSeconds();
            if(recorded.structured.value("run_id")!=p->record.id) { p->done(result,recorded.summary); return; }
            result["run_id"]=p->record.id; result["energy"]=p->state.value("total_energy"); p->done(result,error);
        };
        if(spec.value("start").toString("cold")=="cold" || !why.isEmpty()) close(p->lane,publish); else publish();
    }
};
void Execution::classify(std::shared_ptr<Probe> p)
{
    auto w=lanes[p->lane].w; if(!w) { save(p,"Probe worker closed"); return; }
    bool energyOk=false; const double energy=p->state.value("total_energy").toString().toDouble(&energyOk);
    double volume=NAN; for(const auto &v:p->state.value("bodies").toArray()) { const auto b=v.toObject(); if(b.value("ordinal").toString()==body) { bool ok=false; volume=b.value("volume").toString().toDouble(&ok); if(!ok) volume=NAN; } }
    const double target=(1-p->fill)*tankVolume,relative=std::abs(volume-target)/target;
    p->result={{"gas_volume",QString::number(volume,'g',17)},{"target_volume",QString::number(target,'g',17)},
        {"volume_relative_difference",QString::number(relative,'g',17)},{"converged",false},{"convergence_known",false}};
    if(!energyOk || !std::isfinite(energy) || !std::isfinite(volume) || volume<=0 || relative>1e-8) { save(p,"Probe energy/volume invalid or target relative difference exceeds fixed 1e-8"); return; }
    for(const auto &v:p->state.value("parameters").toArray()) { const auto q=v.toObject(); if(q.value("name")==QJsonValue("fluid_relax_converged")) { const auto x=q.value("value").toString(); if(x=="0" || x=="1") { p->result["converged"]=x=="1"; p->result["convergence_known"]=true; } } }
    if(spec.value("require_convergence").toBool() || design.study.fixedScaleWindow) {
        const QString named=spec.value("schedule").toString("fluid_solve");
        const auto convergence=spec.value("require_convergence").toBool()?probeConvergence(p->state,*study,design,named):criticalFillConvergence(p->state,design,named);
        p->result["convergence_known"]=convergence.has_value();p->result["converged"]=convergence.value_or(false);
        p->result["convergence_criterion"]=design.study.fixedScaleWindow?"F1 full 11-energy window at fixed scale 0.001; not mesh convergence":probeCriterion(*study,design,named);
    }
    if(spec.value("require_convergence").toBool() && (!p->result.value("convergence_known").toBool() || !p->result.value("converged").toBool())) { save(p,"Probe convergence not certified"); return; }
    Vec3 centroid{NAN,NAN,NAN}; const auto names=study->bodyMomentQuantities.value(body);
    for(int i=0;i<names.size() && i<3;++i) for(const auto &v:p->state.value("quantities").toArray()) { const auto q=v.toObject(); if(q.value("name").toString().compare(names[i],Qt::CaseInsensitive)==0 && !q.value("stale").toBool()) { bool ok=false; const double x=q.value("value").toString().toDouble(&ok)/volume; if(ok) { if(i==0) centroid.x=x; else if(i==1) centroid.y=x; else centroid.z=x; } } }
    const double shift=norm(centroid-tankCentroid); p->result["centroid_shift"]=std::isfinite(shift)?QJsonValue(QString::number(shift,'g',17)):QJsonValue(QJsonValue::Null);
    if(spec.value("event")==QJsonValue("centroid_shift") && !std::isfinite(shift)) { save(p,"Current engine first moments required for centroid_shift"); return; }
    auto self=shared_from_this(); const auto generation=w->generation(),revision=w->revision();
    acquireTopologyInput(*w,design,spec.value("gas").toString(),96,ctx,[self,p,w,generation,revision,shift](TopologyInput in,QString why) {
        if(!self->live()) return;
        if(!why.isEmpty()) { self->save(p,why); return; }
        if(self->spec.contains("contact_tolerance")) in.contactTolerance=self->spec.value("contact_tolerance").toDouble();
        QVector<PlateObstacle> features; const QString feature=self->spec.value("feature").toString();
        const Feature *selected=nullptr; for(const auto &f:self->design.features) if(f.id==feature || f.name==feature) selected=&f;
        if(selected) {
            for(int i=0;i<self->study->obstacles.size();++i) if(self->study->obstacleFeatures.value(i)==selected->id) features.append(self->study->obstacles[i]);
            if(self->study->seam.enabled && self->study->seam.obstacleFeature==selected->id) for(const auto &polygon:in.barriers) {
                Vec3 normal; for(int i=1;i+1<polygon.size() && norm(normal)==0;++i) normal=cross(polygon[i]-polygon[0],polygon[i+1]-polygon[0]);
                const auto frame=Fluid::frame(polygon[0],normal); PlateObstacle plate; plate.origin=frame.origin; plate.eu=frame.eu; plate.ev=frame.ev; plate.n=frame.n; plate.halfThickness=0;
                QVector<QPointF> piece; for(auto v:polygon) { const auto d=v-frame.origin; piece.append({dot(d,frame.eu),dot(d,frame.ev)}); } plate.pieces={piece}; features.append(plate);
            }
        }
        if(self->spec.value("event")==QJsonValue("touches_feature") && features.isEmpty()) { self->save(p,"Feature requires a supported applied planar obstacle/vane"); return; }
        auto stop=std::make_shared<std::atomic<bool>>(false); auto watch=new QTimer; watch->setInterval(20); auto elapsed=std::make_shared<QElapsedTimer>(); elapsed->start();
        QObject::connect(watch,&QTimer::timeout,watch,[self,stop,elapsed,w,generation,revision] { if(!self->live() || self->job.cancelled() || !w || w->generation()!=generation || w->revision()!=revision || elapsed->elapsed()>18000) stop->store(true); }); watch->start();
        const auto inside=in.insideTank; in.insideTank=[inside,stop](Vec3 p) { if(stop->load()) throw std::runtime_error("Topology probe cancelled/stale/timed out"); return inside(p); };
        auto result=std::make_shared<QJsonObject>(p->result); auto error=std::make_shared<QString>(); const auto event=self->spec.value("event").toString(); const double distance=self->spec.value("distance").toDouble(in.contactTolerance);
        auto thread=QThread::create([in,features,stop,result,error,event,distance,shift] {
            try {
                double gap=INFINITY; for(auto vertex:in.gasVertices) { if(stop->load()) throw std::runtime_error("Cancelled"); gap=std::min(gap,std::abs(in.wallDistance(vertex))); }
                if(event=="touches_feature") { gap=INFINITY; for(auto vertex:in.gasVertices) for(const auto &f:features) gap=std::min(gap,plateDistance(f,vertex)); }
                const auto topology=classifyTopology(in); QJsonArray regions; for(const auto &r:topology.regions) regions.append(QJsonObject{{"volume",QString::number(r.volume,'g',17)},{"has_drain",r.hasDrain}});
                (*result)["regions"]=regions; (*result)["voxel_size"]=QString::number(topology.voxelSize,'g',17); (*result)["minimum_gap"]=QString::number(gap,'g',17);
                (*result)["event"]=event=="severed"?topology.severed:event=="centroid_shift"?shift>distance:gap<=distance;
            } catch(const std::exception &e) { *error=QString::fromUtf8(e.what()); }
        });
        QObject::connect(QCoreApplication::instance(),&QCoreApplication::aboutToQuit,watch,[stop,thread] { stop->store(true); thread->wait(); });
        QObject::connect(thread,&QThread::finished,watch,[self,p,w,generation,revision,watch,thread,result,error] {
            watch->stop(); watch->deleteLater(); thread->deleteLater(); if(!self->live()) return; p->result=*result;
            self->save(p,!w || w->generation()!=generation || w->revision()!=revision?"Probe source changed":*error);
        }); thread->start();
    },60000); // A background job may page a refined mesh; interactive reads keep 8 s.
}
}
std::optional<bool> criticalFillConvergence(const QJsonObject &state,const Fluid::FluidDesign &design,const QString &schedule)
{
    QMap<QString,QString> parameters;for(auto v:state.value("parameters").toArray()){auto p=v.toObject();parameters[p.value("name").toString()]=p.value("value").toString();}
    if(design.study.fixedScaleWindow) {
        // D-233: never allow a missing F1 certificate to inherit the legacy
        // single-step criterion, or trust a flag contradicted by its history.
        if(schedule!="fluid_solve"||state.value("detail_truncated").toBool()||design.study.conjugateGradient||design.study.hessianInterleave)return {};
        const auto solver=state.value("solver").toObject();
        if(!solver.value("conjugate_gradient").isBool()||solver.value("conjugate_gradient").toBool()||solver.value("scale_mode").toString()!="fixed")return {};
        bool ok=false;const double scale=solver.value("scale").toString().toDouble(&ok);if(!ok||scale!=0.001)return {};
        auto number=[&](const QString &n)->std::optional<double> {
            bool valid=false;const double x=parameters.value(n).toDouble(&valid);return valid&&std::isfinite(x)?std::optional<double>(x):std::nullopt;
        };
        const auto count=number("fluid_window_count"),steps=number("fluid_window_steps"),span=number("fluid_window_span");
        const auto flag=parameters.value("fluid_relax_converged");
        if((flag!="0"&&flag!="1")||!count||!steps||!span||*span<0||std::floor(*count)!=*count||*count<0||*count>11||std::floor(*steps)!=*steps||*steps<0||design.study.convergenceIterations<1||design.study.convergenceIterations>1000000||*steps>design.study.convergenceIterations)return {};
        if(flag=="0")return false;
        if(*count!=11||*steps<10)return false;
        double low=0,high=0;
        for(int i=0;i<11;++i) {
            const auto e=number("fluid_window_e"+QString::number(i));if(!e)return {};
            if(i==0)low=high=*e;else { low=std::min(low,*e);high=std::max(high,*e); }
        }
        bool energyOk=false;const double energy=state.value("total_energy").toString().toDouble(&energyOk);
        QString why;const double tolerance=Fluid::Evaluator(design).value(design.study.tolerance,&why).value_or(NAN);
        if(!energyOk||!std::isfinite(energy)||!why.isEmpty()||!std::isfinite(tolerance)||tolerance<=0)return {};
        return energy==*number("fluid_window_e0")&&*span==high-low&&*span<=tolerance;
    }
    const auto flag=parameters.value("fluid_relax_converged");if(flag=="0"||flag=="1")return flag=="1";
    if(schedule!="fluid_solve"||state.value("detail_truncated").toBool())return {};
    bool a=false,b=false,c=false;const double previous=parameters.value("gui_converge_previous").toDouble(&a),steps=parameters.value("gui_converge_steps").toDouble(&b),energy=state.value("total_energy").toString().toDouble(&c);
    QString why;const double tolerance=Fluid::Evaluator(design).value(design.study.tolerance,&why).value_or(NAN);
    if(!a||!b||!c||!why.isEmpty()||!std::isfinite(previous)||!std::isfinite(energy)||!std::isfinite(steps)||std::floor(steps)!=steps||steps<1||design.study.convergenceIterations<1||design.study.convergenceIterations>1000000||steps>design.study.convergenceIterations||!std::isfinite(tolerance)||tolerance<=0)return {};
    return std::abs(previous-energy)<=tolerance;
}
namespace {
constexpr int kSettleSteps=50;
double studyTolerance(const Fluid::FluidDesign &design)
{
    QString why;const double tolerance=Fluid::Evaluator(design).value(design.study.tolerance,&why).value_or(NAN);
    return why.isEmpty()&&std::isfinite(tolerance)&&tolerance>0?tolerance:NAN;
}
int settleBlocks(const Fluid::FluidDesign &design) { return std::max(2,(design.study.convergenceIterations+kSettleSteps-1)/kSettleSteps); }
}
SettleCheck settleCheck(const Fluid::GeneratedStudy &study,const Fluid::FluidDesign &design,const QString &schedule)
{
    if(schedule!="fluid_solve"||design.study.fixedScaleWindow||study.program.variableNamed("fluid_relax_converged")||study.gapConstant!=0)return SettleCheck::None;
    // D-165: conjugate gradients wind a contact line around a cylinder without gap energy.
    for(const auto &wall:study.reportWalls)if(!wall.planar)if(const auto *f=design.feature(wall.face.feature))
        if(f->kind==FeatureKind::CylinderTank&&!f->convex)return SettleCheck::Winding;
    return std::isfinite(studyTolerance(design))?SettleCheck::Continue:SettleCheck::None;
}
QString settleCommand(const Fluid::GeneratedStudy &study,const Fluid::FluidDesign &design,const QString &schedule)
{
    if(settleCheck(study,design,schedule)!=SettleCheck::Continue)return {};
    return QString("{ fluid_settle_change := 1e30; fluid_settle_blocks := 0; fluid_settle_energy := total_energy; conj_grad on;\n"
        "do { fluid_settle_previous := total_energy; fluid_settle_step := 0;\n"
        "do { 'g'; fluid_settle_step := fluid_settle_step + 1 } while (fluid_settle_step < %1 and breakflag == 0);\n"
        "fluid_settle_energy := total_energy; fluid_settle_blocks := fluid_settle_blocks + 1;\n"
        "fluid_settle_change := abs(fluid_settle_previous - fluid_settle_energy) }\n"
        "while (fluid_settle_blocks < %2 and fluid_settle_change > %3 and breakflag == 0);\n"
        "conj_grad off };\n").arg(kSettleSteps).arg(settleBlocks(design)).arg(QString::number(kSettleSteps*studyTolerance(design),'g',17));
}
std::optional<bool> probeConvergence(const QJsonObject &state,const Fluid::GeneratedStudy &study,const Fluid::FluidDesign &design,const QString &schedule)
{
    switch(settleCheck(study,design,schedule)) {
    case SettleCheck::None: return criticalFillConvergence(state,design,schedule);
    case SettleCheck::Winding: return {};
    case SettleCheck::Continue: break;
    }
    if(state.value("detail_truncated").toBool())return {};
    QMap<QString,double> values;
    for(const auto &v:state.value("parameters").toArray()) { const auto p=v.toObject();bool ok=false;const double x=p.value("value").toString().toDouble(&ok);if(ok&&std::isfinite(x))values[p.value("name").toString()]=x; }
    bool ok=false;const double energy=state.value("total_energy").toString().toDouble(&ok);
    if(!ok||!std::isfinite(energy)||!values.contains("fluid_settle_change")||!values.contains("fluid_settle_blocks")||!values.contains("fluid_settle_energy")||!values.contains("fluid_settle_step"))return {};
    const double blocks=values["fluid_settle_blocks"],change=values["fluid_settle_change"];
    if(std::floor(blocks)!=blocks||blocks<1||blocks>settleBlocks(design)||change<0)return {};
    // The certificate covers the measured state only, and only a whole last block.
    return values["fluid_settle_step"]==kSettleSteps&&energy==values["fluid_settle_energy"]&&change<=kSettleSteps*studyTolerance(design);
}
QString probeCriterion(const Fluid::GeneratedStudy &study,const Fluid::FluidDesign &design,const QString &schedule)
{
    switch(settleCheck(study,design,schedule)) {
    case SettleCheck::Continue: return "conjugate-gradient continuation: mean energy change per step over the last 50 steps at or below the study tolerance; not mesh convergence";
    case SettleCheck::Winding: return "none: a contact line on a cylinder without CONVEX gap energy has no convergence test";
    case SettleCheck::None: break;
    }
    return "generated schedule flag or fluid_solve absolute energy change; not mesh convergence";
}
QJsonObject criticalFillSchema()
{
    return objectSchema({{"design",prop("object","Full design document")},{"gas",prop("string","Gas feature ID or unique name")},{"event",enumProp({"severed","touches_wall","touches_feature","centroid_shift"},{})},
        {"feature",prop("string","Obstacle feature ID/name for touches_feature")},{"distance",prop("number","Nonnegative model length; centroid displacement from tank centroid")},{"bracket",prop("array","[lo,hi], strictly inside (0,1)")},
        {"tolerance",prop("number","Fill bracket width, default 0.0025")},{"per_round",prop("integer","Parallel interior probes, default 4")},{"start",enumProp({"cold","warm"},{})},{"schedule",prop("string","Generated command or zero-argument procedure")},{"require_convergence",prop("boolean","Reject probes without certified convergence; default false")},{"contact_tolerance",prop("number","Positive model-length contact tolerance; default topology tolerance")}}, {"design","gas","event","bracket"});
}
void startCriticalFill(ToolRegistry &tools,SessionManager &sessions,EnginePool &pool,JobManager &jobs,
                       const QJsonObject &a,ToolContext ctx,std::function<void(CriticalFillStart)> started)
{
    auto run=[&tools,&sessions,&pool,&jobs](const QJsonObject &a,ToolContext ctx,ToolReply reply) {
        QString why; if(!validateArgs(criticalFillSchema(),a,&why)) { reply(failure(why)); return; }
        auto design=FluidDesign::fromJson(a.value("design").toObject(),&why); if(!design) { reply(failure(why)); return; }
        CriticalFillPlan plan; const auto b=a.value("bracket").toArray(); plan.lo=b.size()==2?b[0].toDouble(-1):-1; plan.hi=b.size()==2?b[1].toDouble(-1):-1;
        plan.tolerance=a.value("tolerance").toDouble(0.0025); plan.perRound=a.value("per_round").toInt(4);
        if(b.size()!=2 || !b[0].isDouble() || !b[1].isDouble() || !std::isfinite(plan.lo) || !std::isfinite(plan.hi) || plan.lo<=0 || plan.hi>=1 || plan.lo>=plan.hi || !std::isfinite(plan.tolerance) || plan.tolerance<=0 || plan.perRound<1 || (a.contains("per_round") && a.value("per_round").toDouble()!=plan.perRound)) { reply(failure("Invalid bracket/tolerance/per_round")); return; }
        const auto event=a.value("event").toString();
        if((event=="touches_feature" && a.value("feature").toString().isEmpty()) || (event=="centroid_shift" && !a.contains("distance")) || (a.contains("distance") && (!std::isfinite(a.value("distance").toDouble()) || a.value("distance").toDouble()<0))) { reply(failure("Event requires a valid feature/distance")); return; }
        if(a.contains("contact_tolerance") && (!std::isfinite(a.value("contact_tolerance").toDouble()) || a.value("contact_tolerance").toDouble()<=0)) { reply(failure("Positive contact tolerance required")); return; }
        if(plan.perRound>sessions.policy.budget.engines || sessions.policy.budget.engines<2 || plan.perRound+2>sessions.policy.budget.sweepPoints || jobs.runtimeSeconds()>=sessions.policy.budget.jobHours*3600) { reply(failure("over_budget")); return; }
        const auto study=toolStudy(*design,ctx); QString body; const Feature *gas=nullptr;
        for(auto it=study.bodyFeatures.begin();it!=study.bodyFeatures.end();++it) { const auto *f=design->feature(it.value()); if(f && f->role==Role::Gas && (f->id==a.value("gas").toString() || f->name==a.value("gas").toString())) { if(gas) { reply(failure("Ambiguous gas")); return; } gas=f; body=it.key(); } }
        QVector<int> containers; for(int i=0;i<study.containers.size();++i) if(study.containerBodies.value(study.containerFeatures.value(i)).contains(body)) containers.append(i);
        if(!study.errors.isEmpty() || !gas || gas->gasModel!="fixed_volume" || containers.size()!=1) { reply(failure("One fixed-volume gas in a supported analytic container required: "+study.errors.join("; "))); return; }
        const auto moments=containmentMoments(study.containers[containers[0]]); if(!moments) { reply(failure("Analytic tank volume unavailable")); return; }
        const QString schedule=a.value("schedule").toString("fluid_solve"); QString command; const auto *v=study.program.variableNamed(schedule);
        if(v && v->role=="command") command=schedule; else if(v && v->role=="procedure") { const auto *definition=study.program.definitionOf(v->authorId); if(definition && definition->parameters.isEmpty()) command=schedule+"()"; }
        if(command.isEmpty()) { reply(failure("Unknown or parameterized generated schedule")); return; }
        const auto id=jobs.start("critical_fill_find",{},[&tools,&sessions,&pool,&jobs,design,a,plan,body,command,moments,ctx](JobHandle &h) {
            auto e=std::make_shared<Execution>(tools,sessions,pool,jobs,h); e->design=*design; e->spec=a; e->body=body; e->command=command; e->tankVolume=moments->volume; e->tankCentroid=moments->moment*(1/moments->volume); e->ctx=ctx;
            std::weak_ptr<Execution> weak=e; e->ctx.cancelled=[weak] { const auto e=weak.lock(); return !e || !e->live() || e->job.cancelled(); };
            h.setCancelHandler([weak] { if(const auto e=weak.lock()) for(const auto &lane:e->lanes) if(lane.w) lane.w->cancel(); }); e->prepare(plan);
        }); reply({jobJson(*jobs.status(id),true),"Critical-fill search queued",{},false});
    };
    // Every refusal, including a generation failure or a busy host, is an error
    // result; the only success is the queued job, whose record carries its id.
    const ToolReply typed=[started](ToolResult r) {
        CriticalFillStart s; s.result=r;
        if(!r.isError) { s.kind=CriticalFillStart::Queued; s.job=r.structured.value("id").toString(); }
        started(s);
    };
    interactiveGeneration(run,sessions,"critical_fill_find")(a,ctx,typed);
}
void findCriticalFill(ToolRegistry &tools,SessionManager &sessions,EnginePool &pool,JobManager &jobs,
                      const QJsonObject &a,ToolContext ctx,ToolReply reply)
{
    startCriticalFill(tools,sessions,pool,jobs,a,ctx,[reply](CriticalFillStart s) { reply(s.result); });
}
void registerCriticalFillTools(ToolRegistry &tools,SessionManager &sessions,EnginePool &pool,JobManager &jobs)
{
    ToolSpec t; t.name="critical_fill_find"; t.title="Find critical fill"; t.toolset="jobs"; t.destructive=true;
    t.description="Bracket a gas topology or centroid event with parallel cold probes or ordered warm lanes. Keep every run and volume check; the bracket is advisory and nonmonotone events stop the job.";
    t.inputSchema=criticalFillSchema(); t.outputSchema=jobSchema();
    t.handler=[&tools,&sessions,&pool,&jobs](const QJsonObject &a,ToolContext ctx,ToolReply reply) { findCriticalFill(tools,sessions,pool,jobs,a,ctx,reply); };
    tools.add(t);
}
}
