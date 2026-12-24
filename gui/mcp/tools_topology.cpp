#include "tools_topology.h"
#include "sessions.h"
#include "schema.h"
#include "tools_study.h"
#include "../fluid/generator.h"
#include "interfaceacquire.h"
#include "../fluid/fluidshape.h"
#include "../fluid/interfaceevents.h"
#include <QFile>
#include <QElapsedTimer>
#include <QCoreApplication>
#include <QThread>
#include <QTimer>
#include <QJsonDocument>
#include <QDir>
#include <QUuid>
#include <QUrl>
#include <algorithm>
#include <atomic>
#include <limits>
#include <stdexcept>
namespace Mcp {
namespace {
using namespace Fluid;
ToolResult failure(const QString &why) { return {{{"error",why}},why,{},true}; }
double radiusAt(const ContainPiece &piece,double s)
{
    double r2=0; for(int k=piece.r2.size()-1;k>=0;--k) r2=r2*(s-piece.polynomialOrigin)+piece.r2[k];
    return std::sqrt(std::max(0.0,r2));
}
// Distance to the analytic meridian, including flat end disks. Subdivide
// before bounded minimization so separate profile pieces stay independent.
double wallDistance(const Containment &c,Vec3 p)
{
    const auto delta=p-c.c0; const double s=dot(delta,c.axis),r=norm(delta-c.axis*s);
    double best=std::numeric_limits<double>::infinity();
    for(const auto &piece:c.pieces) {
        const auto distance=[&](double t) { return std::hypot(t-s,radiusAt(piece,t)-r); };
        best=std::min({best,distance(piece.sFrom),distance(piece.sTo)});
        for(int bin=0;bin<16;++bin) {
            double lo=piece.sFrom+(piece.sTo-piece.sFrom)*bin/16,hi=piece.sFrom+(piece.sTo-piece.sFrom)*(bin+1)/16;
            for(int i=0;i<48;++i) {
                const double a=lo+(hi-lo)*0.3819660112501051,b=lo+(hi-lo)*0.6180339887498949;
                if(distance(a)<distance(b)) hi=b; else lo=a;
            }
            best=std::min(best,distance((lo+hi)/2));
        }
    }
    if(c.flatLow) best=std::min(best,std::hypot(s-c.pieces.first().sFrom,std::max(0.0,r-radiusAt(c.pieces.first(),c.pieces.first().sFrom))));
    if(c.flatHigh) best=std::min(best,std::hypot(s-c.pieces.last().sTo,std::max(0.0,r-radiusAt(c.pieces.last(),c.pieces.last().sTo))));
    return containmentValue(c,p)>=0?best:-best;
}
struct Acquisition:std::enable_shared_from_this<Acquisition> {
    QPointer<Workspace> w; FluidDesign design; TopologyInput input; ToolContext ctx; TopologyReply reply;
    qint64 generation=-1,revision=-1; QString body,phase="facet"; int offset=0,scanned=0,timeoutMs=8000;
    QMap<QString,int> vertices; QVector<std::array<QString,3>> faces; QElapsedTimer clock;
    bool current() const { return w && w->generation()==generation && w->revision()==revision && w->design() && w->design()->sameDocument(design); }
    void fail(const QString &why) { auto cb=std::move(reply); if(cb) cb({},why); }
    void page() {
        if(!reply) return;
        if(ctx.cancelled() || !current() || clock.elapsed()>timeoutMs) { fail(ctx.cancelled()?"Cancelled":"Topology acquisition stale or timed out"); return; }
        auto self=shared_from_this();
        w->queryElements({{"type",phase},{"offset",QString::number(offset)},{"limit","200"}},[self](QJsonObject page,QString why) { self->accept(page,why); });
    }
    void accept(const QJsonObject &page,const QString &why) {
        if(!reply) return;
        if(!why.isEmpty()) { fail(why); return; }
        if(ctx.cancelled() || !current()) { fail(ctx.cancelled()?"Cancelled":"Model changed during topology acquisition"); return; }
        const auto elements=page.value("elements").toArray(); scanned+=elements.size();
        if(page.value("type").toString()!=phase || scanned>200000 || !page.value("elements").isArray()) { fail("Invalid or oversized topology page"); return; }
        for(const auto &v:elements) {
            const auto e=v.toObject(); if(!e.value("valid").toBool()) { fail("Invalid topology element"); return; }
            if(phase=="facet") {
                if(e.value("front_body").toObject().value("ordinal").toString()!=body && e.value("back_body").toObject().value("ordinal").toString()!=body) continue;
                const auto corners=e.value("corners").toArray(); if(corners.size()!=3) { fail("Topology requires linear triangular gas facets"); return; }
                std::array<QString,3> face;
                for(int i=0;i<3;++i) {
                    const auto ref=corners[i].toObject().value("vertex").toObject(); face[i]=ref.value("id").toString();
                    if(ref.value("null").toBool() || ref.value("type").toString()!="vertex" || face[i].isEmpty()) { fail("Invalid gas corner reference"); return; }
                    if(!vertices.contains(face[i])) { vertices.insert(face[i],input.gasVertices.size()); input.gasVertices.append(Vec3{}); }
                }
                faces.append(face);
            } else {
                const QString id=e.value("id").toString(); if(!vertices.contains(id)) continue;
                const auto coords=e.value("coordinates").toArray(); if(coords.size()!=3) { fail("Topology requires three-dimensional vertices"); return; }
                double xyz[3];
                for(int i=0;i<3;++i) { bool ok=false; xyz[i]=coords[i].toString().toDouble(&ok); if(!ok || !std::isfinite(xyz[i])) { fail("Invalid engine vertex coordinate"); return; } }
                input.gasVertices[vertices.take(id)]={xyz[0],xyz[1],xyz[2]};
            }
        }
        if(page.value("more").toBool()) {
            bool ok=false; const int next=page.value("next_offset").toString().toInt(&ok);
            if(!ok || next<=offset || elements.isEmpty()) { fail("Nonadvancing topology page"); return; }
            offset=next;
        } else if(phase=="facet") {
            if(faces.isEmpty()) { fail("No gas facets in applied body"); return; }
            for(const auto &f:faces) input.gasFacets.append({vertices[f[0]],vertices[f[1]],vertices[f[2]]});
            faces.clear(); phase="vertex"; offset=0; scanned=0;
        } else {
            if(!vertices.isEmpty()) { fail("Missing gas vertices"); return; }
            auto cb=std::move(reply); cb(std::move(input),{}); return;
        }
        auto self=shared_from_this(); QTimer::singleShot(0,w.data(),[self] { self->page(); });
    }
};
QJsonObject resultJson(const TopologyResult &r,const TopologyInput &in,qint64 generation,qint64 revision,bool full=false)
{
    const auto n=[full](double x) { return compactNumber(QString::number(x,'g',17),full); };
    QJsonArray regions; for(const auto &v:r.regions) regions.append(QJsonObject{{"volume",n(v.volume)},{"has_drain",v.hasDrain}});
    return {{"advisory",true},{"voxel_size",n(r.voxelSize)},{"contact_tolerance",n(in.contactTolerance)},
        {"contact_vertices",r.contactVertices},{"ring_coverage",n(r.ringCoverage)},{"ring_closed",r.ringClosed},
        {"regions",regions},{"severed",r.severed},{"reachable_fraction",n(r.reachableFraction)},
        {"units",QJsonObject{{"volume","model_length^3"},{"voxel_size","model_length"},{"contact_tolerance","model_length"},{"ring_coverage","1"},{"reachable_fraction","1"}}},
        {"model_generation",QString::number(generation)},{"state_revision",QString::number(revision)},
        {"drain_assumption","Axis point one voxel inside the low end; no authored drain field exists."},
        {"convergence","not_established"}};
}
}
void acquireTopologyInput(Workspace &w,const Fluid::FluidDesign &d,const QString &gas,int voxels,ToolContext ctx,TopologyReply reply,int timeoutMs)
{
    const auto fail=[&](const QString &why) { reply({},why); };
    if(timeoutMs<1 || timeoutMs>60000) { fail("Topology acquisition timeout must be 1..60000 ms"); return; }
    if(w.busy()) { fail("busy"); return; }
    if(voxels<2 || voxels>256) { fail("voxels must be 2..256"); return; }
    w.adoptHostApply();
    if(!w.appliedStudy || !w.appliedDesign || w.appliedGeneration<0 || w.appliedGeneration!=w.generation() || !w.appliedDesign->sameDocument(d) || !w.design() || !w.design()->sameDocument(d)) { fail("Apply this design before topology acquisition"); return; }
    const auto &study=*w.appliedStudy;
    QString body;
    for(auto it=study.bodyFeatures.begin();it!=study.bodyFeatures.end();++it) {
        const auto *f=d.feature(it.value()); if(!f || f->role!=Role::Gas || f->suppressed) continue;
        if(!gas.isEmpty() && gas!=f->id && gas!=f->name) continue;
        if(!body.isEmpty()) { fail("Select one gas feature by ID or unique name"); return; } body=it.key();
    }
    if(body.isEmpty()) { fail("No matching applied gas body"); return; }
    // Descriptors from the exact generator invocation already use model units.
    QVector<int> containers;
    for(int i=0;i<study.containers.size();++i)
        if(i<study.containerFeatures.size() && study.containerBodies.value(study.containerFeatures[i]).contains(body)) containers.append(i);
    if(containers.size()!=1) { fail("Topology requires exactly one supported analytic container for the selected gas"); return; }
    const auto c=study.containers[containers.first()];
    if(!c.planes.isEmpty()) { fail("Topology does not support an imported planar cavity yet"); return; }
    if(c.pieces.isEmpty() || !std::isfinite(c.R) || c.R<=0) { fail("Invalid analytic tank"); return; }
    auto a=std::make_shared<Acquisition>(); a->w=&w; a->design=d; a->ctx=ctx; a->reply=reply;
    a->generation=w.generation(); a->revision=w.revision(); a->body=body; a->timeoutMs=timeoutMs; a->clock.start();
    QTimer::singleShot(timeoutMs,QCoreApplication::instance(),[a] { a->fail(QString("Topology acquisition timed out or session closed: %1 offset %2 scanned %3 at %4 ms").arg(a->phase).arg(a->offset).arg(a->scanned).arg(a->clock.elapsed())); });
    auto &in=a->input; in.voxels=voxels; in.axis=c.axis; in.axisPoint=c.c0;
    const auto lo=c.c0+c.axis*c.pieces.first().sFrom,hi=c.c0+c.axis*c.pieces.last().sTo;
    const Vec3 radius{c.R,c.R,c.R};
    in.boxMin=Vec3{std::min(lo.x,hi.x),std::min(lo.y,hi.y),std::min(lo.z,hi.z)}-radius;
    in.boxMax=Vec3{std::max(lo.x,hi.x),std::max(lo.y,hi.y),std::max(lo.z,hi.z)}+radius;
    const auto span=in.boxMax-in.boxMin; const double step=std::max({span.x,span.y,span.z})/voxels;
    in.contactTolerance=1e-6*c.R; in.drain=lo+c.axis*step;
    in.insideTank=[c](Vec3 p) { const double s=dot(p-c.c0,c.axis); return s>=c.pieces.first().sFrom && s<=c.pieces.last().sTo && containmentValue(c,p)>=0; };
    in.wallDistance=[c](Vec3 p) { return wallDistance(c,p); };
    for(const auto &obstacle:study.obstacles) {
        if(obstacle.halfThickness>0) { a->fail("Finite-thickness obstacles are not supported by the advisory sheet classifier"); return; }
        for(const auto &piece:obstacle.pieces) { QVector<Vec3> polygon; for(auto p:piece) polygon.append(obstacle.origin+obstacle.eu*p.x()+obstacle.ev*p.y()); in.barriers.append(polygon); }
    }
    if(study.seam.enabled) {
        const auto &set=study.seam.set;
        for(int k=0;k<set.count;++k) for(const auto &piece:set.pieces) {
            QVector<Vec3> polygon; for(auto p:piece) polygon.append(set.point+vaneDirection(set,k)*p.x()+set.axis*p.y()); in.barriers.append(polygon);
        }
    }
    w.queryNumericalState([a](QJsonObject state,QString why) {
        if(!why.isEmpty()) { a->fail(why); return; }
        if(!a->current() || state.value("detail_truncated").toBool()) { a->fail("Stale or truncated topology state"); return; }
        if(!a->reply) return;
        if(state.value("model_type").toString("linear")!="linear" || state.value("capabilities").toObject().value("torus").toBool() || state.value("capabilities").toObject().value("symmetry_group").toBool()) { a->fail("Topology requires a linear nonperiodic three-dimensional model"); return; }
        // Analytic walls are frozen at Apply. Refuse changed runtime design
        // parameters rather than mixing moved constraints with old walls.
        for(const auto &p:a->w->appliedStudy->model.parameters) {
            if(!a->w->appliedStudy->runtimeParameters.contains(p.name)) continue;
            bool matched=false;
            for(const auto &v:state.value("parameters").toArray()) { const auto e=v.toObject(); if(e.value("name").toString()==p.name) { bool x=false,y=false; const double actual=e.value("value").toString().toDouble(&x),expected=p.value.toDouble(&y); matched=x && y && actual==expected; } }
            if(!matched) { a->fail("Reapply after changing runtime geometry parameters: "+p.name); return; }
        }
        a->page();
    });
}
namespace {
// CC-8/CC-10 through MCP: the applied FluidShape's free surface, read in one engine command.
void interfaceTopology(SessionManager &sessions,QPointer<Workspace> w,const QString &feature,ToolContext ctx,ToolReply reply)
{
    w->adoptHostApply();
    const auto study=w->appliedStudy; const auto design=*w->design(); QString why;
    if(!study || !w->appliedDesign || w->appliedGeneration!=w->generation() || !w->appliedDesign->sameDocument(design)) { reply(failure("Apply this design before interface classification")); return; }
    const auto *shape=design.feature(feature);
    if(!shape || shape->kind!=FeatureKind::FluidShape || !study->bodyFeatures.values().contains(feature)) { reply(failure("body must be an applied FluidShape feature ID")); return; }
    const auto profile=fluidShapeHost(design,*shape,&why); if(!profile) { reply(failure(why)); return; }
    const QString folder=sessions.project.isEmpty()?QDir::tempPath():QDir(sessions.project).filePath("runs");
    QDir().mkpath(folder); const QString path=QDir(folder).filePath("interface-"+QUuid::createUuid().toString(QUuid::Id128)+".txt");
    acquireInterface(*w,design,*study,feature,ctx.cancelled,path,[w,profile,path,reply](InterfaceInput input,QString why) {
        QFile::remove(path);
        if(!why.isEmpty()) { reply(failure(why)); return; }
        if(!w) { reply(failure("Session closed")); return; }
        input.profile=std::make_shared<PrismProfile>(*profile); const auto c=classifyInterface(input);
        EventInput e; e.vertices=input.vertices; e.facets=input.facets; e.profile=input.profile; for(const auto &loop:c.loops) e.loops.append(loop.vertices);
        const auto events=detectEvents(e); const auto signature=interfaceSignature(c,*profile);
        QJsonArray loops; for(const auto &loop:c.loops) { QJsonArray patches; for(int p:loop.patches) patches.append(profile->patchNames.value(p,QString::number(p))); loops.append(QJsonObject{{"component",loop.component},{"winding",loop.winding},{"vertices",int(loop.vertices.size())},{"patches",patches}}); }
        QJsonObject out{{"advisory",true},{"mode","interface"},{"class",c.cls},{"signature",signature},{"components",c.components},{"occludes",c.occludes},{"loops",loops},
            {"events",QJsonArray::fromStringList(events.events)},{"mean_edge",events.meanEdge},{"facets",int(input.facets.size())},{"errors",QJsonArray::fromStringList(c.errors)},
            {"units",QJsonObject{{"mean_edge","model_length"},{"min_self_ratio","mean_edge"},{"min_loop_ratio","mean_edge"},{"min_wall_ratio","mean_edge"}}},
            {"model_generation",QString::number(w->generation())},{"state_revision",QString::number(w->revision())},{"convergence","not inferred"}};
        for(const auto &[key,value]:QVector<QPair<QString,double>>{{"min_self_ratio",events.minSelfRatio},{"min_loop_ratio",events.minLoopRatio},{"min_wall_ratio",events.minWallRatio}}) if(std::isfinite(value)) out[key]=value;
        reply({out,"Advisory interface class "+c.cls+(events.events.isEmpty()?QString():"; events "+events.events.join(", "))+".",{},false});
    });
}
}
void registerTopologyTools(ToolRegistry &tools,SessionManager &sessions)
{
    ToolSpec s; s.name="topology_get"; s.title="Classify topology"; s.toolset="design"; s.readOnly=true; s.idempotent=true;
    s.description="Classify applied gas mesh and liquid connectivity, or with mode interface a channel shape's free surface and events (CC-8, CC-10). Results are advisory; convergence is not inferred.";
    s.inputSchema=objectSchema({{"session",prop("string","Session ID")},{"mode",enumProp({"tank","interface"},"Default tank")},{"body",prop("string","FluidShape feature ID, interface mode")},
        {"gas",prop("string","Gas feature ID or unique name")},{"voxels",prop("integer","2..256 cells along longest box edge; default 96")}}, {"session"});
    // Tank mode returns every field it did before; interface mode returns the class block instead of regions.
    s.outputSchema=objectSchema({{"advisory",prop("boolean",{})},{"mode",prop("string",{})},{"voxel_size",prop("number",{})},{"contact_tolerance",prop("number",{})},{"contact_vertices",prop("integer",{})},
        {"ring_coverage",prop("number",{})},{"ring_closed",prop("boolean",{})},{"regions",prop("array",{})},{"severed",prop("boolean",{})},{"reachable_fraction",prop("number",{})},
        {"units",prop("object",{})},{"model_generation",prop("string",{})},{"state_revision",prop("string",{})},{"drain_assumption",prop("string",{})},{"convergence",prop("string",{})},
        {"region_count",prop("integer",{})},{"regions_file",prop("string",{})},
        {"class",prop("string",{})},{"signature",prop("string",{})},{"components",prop("integer",{})},{"occludes",prop("boolean",{})},{"loops",prop("array",{})},{"events",prop("array",{})},
        {"mean_edge",prop("number",{})},{"min_self_ratio",prop("number",{})},{"min_loop_ratio",prop("number",{})},{"min_wall_ratio",prop("number",{})},{"facets",prop("integer",{})},{"errors",prop("array",{})}},
        {"advisory","units","model_generation","state_revision","convergence"});
    const auto schema=s.inputSchema;
    auto active=std::make_shared<QSet<QString>>();
    s.handler=[&sessions,schema,active](const QJsonObject &a,ToolContext ctx,ToolReply reply) {
        QString why; if(!validateArgs(schema,a,&why)) { reply(failure(why)); return; }
        QPointer<Workspace> w=sessions.find(a.value("session").toString());
        if(!w || !w->design()) { reply(failure("Unknown session or missing design")); return; }
        if(a.value("mode").toString("tank")=="interface") {
            if(a.contains("gas") || a.contains("voxels")) { reply(failure("gas and voxels belong to tank mode")); return; }
            const QString id=w->id(); if(active->contains(id)) { reply(failure("busy")); return; } active->insert(id);
            const auto send=reply; reply=[send,active,id](const ToolResult &r) { active->remove(id); send(r); };
            interfaceTopology(sessions,w,a.value("body").toString(),ctx,reply); return;
        }
        if(a.contains("body")) { reply(failure("body belongs to interface mode")); return; }
        const int voxels=a.value("voxels").toInt(96);
        if(voxels<2 || voxels>256 || (a.contains("voxels") && a.value("voxels").toDouble()!=voxels)) { reply(failure("voxels must be an integer 2..256")); return; }
        const QString id=w->id(); if(active->contains(id)) { reply(failure("busy")); return; } active->insert(id);
        const auto send=reply; reply=[send,active,id](const ToolResult &r) { active->remove(id); send(r); };
        auto deadline=std::make_shared<QElapsedTimer>(); deadline->start();
        const qint64 generation=w->generation(),revision=w->revision(); const auto design=*w->design();
        QPointer<SessionManager> owner(&sessions);
        acquireTopologyInput(*w,design,a.value("gas").toString(),voxels,ctx,[w,owner,design,generation,revision,ctx,reply,deadline](TopologyInput in,QString why) {
            if(!why.isEmpty()) { reply(failure(why)); return; }
            // Pure CPU work stays off the GUI event loop. Poll cancellation
            // inside tank sampling and discard results if the source changes.
            auto stop=std::make_shared<std::atomic<bool>>(false); auto watch=new QTimer;
            watch->setInterval(20);
            QObject::connect(watch,&QTimer::timeout,watch,[stop,ctx,w,generation,revision,deadline] { if(ctx.cancelled() || !w || w->generation()!=generation || w->revision()!=revision || deadline->elapsed()>18000) stop->store(true); }); watch->start();
            const auto inside=in.insideTank; const auto distance=in.wallDistance;
            in.insideTank=[inside,stop](Vec3 p) { if(stop->load()) throw std::runtime_error("Topology cancelled, stale or timed out"); return inside(p); };
            in.wallDistance=[distance,stop](Vec3 p) { if(stop->load()) throw std::runtime_error("Topology cancelled, stale or timed out"); return distance(p); };
            auto result=std::make_shared<ToolResult>(); auto full=std::make_shared<QByteArray>();
            auto thread=QThread::create([in,generation,revision,result,full] {
                try { const auto r=classifyTopology(in); *result={resultJson(r,in,generation,revision),"Advisory liquid topology classified.",{},false};
                    if(r.regions.size()>200) { *full=QJsonDocument(resultJson(r,in,generation,revision,true)).toJson(); result->structured["regions"]=QJsonArray{}; result->structured["region_count"]=int(r.regions.size()); }
                }
                catch(const std::exception &e) { *result=failure(QString::fromUtf8(e.what())); }
            });
            QObject::connect(QCoreApplication::instance(),&QCoreApplication::aboutToQuit,watch,[stop,thread] { stop->store(true); thread->wait(); });
            QObject::connect(thread,&QThread::finished,watch,[thread,watch,w,owner,design,generation,revision,ctx,reply,result,full] {
                watch->stop(); watch->deleteLater(); thread->deleteLater();
                if(ctx.cancelled() || !owner || !w || w->generation()!=generation || w->revision()!=revision || !w->design() || !w->design()->sameDocument(design)) { reply(failure("Topology cancelled or source changed")); return; }
                if(!full->isEmpty()) {
                    const QString path=QDir(owner->project).filePath("runs/topology-"+QUuid::createUuid().toString(QUuid::Id128)+".json"); QString why;
                    if(!writeStudyFile(*owner,path,*full,false,&why)) {
                        if(why=="over_budget") reply({{{"needs_confirmation",true},{"kind",why}},"Topology export exceeds disk budget",{},true}); else reply(failure(why)); return;
                    }
                    result->structured["regions_file"]=path;
                    result->extraContent.append(QJsonObject{{"type","resource_link"},{"uri",QUrl::fromLocalFile(path).toString()},{"name","Topology regions"},{"mimeType","application/json"}});
                }
                reply(*result);
            }); thread->start();
        });
    }; tools.add(s);
}
}
