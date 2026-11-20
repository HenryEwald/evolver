#include "unit.h"
#include "mcp/tools_channel.h"
#include "mcp/tools_topology.h"
#include "mcp/jobs.h"
#include <QElapsedTimer>
#include "mcp/enginepool.h"
#include "mcp/headlessworkspace.h"
#include "mcp/policy.h"
#include "mcp/schema.h"
#include "mcp/sessions.h"
#include "fluid/fluidshape.h"
#include "fluid/generator.h"
#include "fluid/results.h"
#include <QEventLoop>
#include <QFile>
#include <QTemporaryDir>
#include <QTimer>
using namespace Fluid;
namespace {
FluidDesign plugChannel(){
    auto d=FluidDesign::empty();d.gravity.enabled=false;d.mesh.targetLength="0.3";Sketch s;s.id=Authoring::newAuthorId();s.name="Profile";s.points={{0,0,0}};
    SketchEntity entity;entity.id=0;entity.centre=0;entity.radius=1;entity.kind=EntityKind::Circle;s.entities={entity};d.sketches={s};
    Feature wall;wall.id=Authoring::newAuthorId();wall.name="Wall";wall.kind=FeatureKind::Extrude;wall.role=Role::Wall;wall.sketch=s.id;wall.distance="20";wall.dims={{"tube","inside"},{"extent","infinite"}};
    Feature seed;seed.id=Authoring::newAuthorId();seed.name="Seed";seed.kind=FeatureKind::FluidShape;seed.fluid=d.fluids[1].id;seed.dims={{"host",wall.id},{"shape","plug"},{"volume","2"}};
    d.features={wall,seed};d.angles={{seed.fluid,wall.id,"60"}};return d;
}
// Answers the interface command with the generated seed mesh and the stability command with a canned probe.
class ChannelWorkspace:public Mcp::Workspace {
public:
    FluidDesign doc; ShapeMesh shape; QStringList commands; QString threads="1",relax="1"; qint64 rev=3,gen=1;
    QString id() const override { return "fake"; }
    QString kind() const override { return "headless"; }
    bool busy() const override { return false; }
    qint64 revision() const override { return rev; }
    qint64 generation() const override { return gen; }
    std::optional<FluidDesign> design() const override { return doc; }
    void submit(const QString &text,const QString &,std::function<void(Mcp::CommandOutcome)> done) override {
        commands<<text; ++rev;
        const auto at=text.lastIndexOf(">>> \"")+5; QFile file(text.mid(at,text.lastIndexOf('"')-at)); file.open(QIODevice::WriteOnly);
        if(text.contains("foreach facet")) {
            for(const auto &t:shape.mesh.triangles) file.write(QString("f %1 %2 %3 1\n").arg(t.v[0]+1).arg(t.v[1]+1).arg(t.v[2]+1).toUtf8());
            for(int k=0;k<shape.mesh.vertices.size();++k) { const auto p=shape.mesh.vertices[k].p; file.write(QString("v %1 %2 %3 %4\n").arg(k+1).arg(p.x,0,'g',17).arg(p.y,0,'g',17).arg(p.z,0,'g',17).toUtf8()); }
            file.write("end\n");
        } else file.write("Eigencounts:    0 <,  0 ==,  120 > \nfluid_ritz 1 4e-7\nfluid_ritz 2 0.0011\nfluid_ritz 3 0.0012\nfluid_ritz 4 0.002\nfluid_ritz 5 0.003\nfluid_ritz 6 0.004\n");
        file.close(); Mcp::CommandOutcome r; r.ok=true; r.outcome="ok"; r.revision=rev; done(r);
    }
    void queryState(std::function<void(QJsonObject,QString)> cb) override {
        cb(QJsonObject{{"total_energy","1"},{"parameters",QJsonArray{QJsonObject{{"name","fluid_relax_converged"},{"value",relax}}}}},{});
    }
    void queryElements(const QJsonObject &,std::function<void(QJsonObject,QString)> cb) override { cb({},"unused"); }
    void cancel() override {}
    QJsonObject capabilities() const override { return {{"thread_count",threads}}; }
    bool loadModel(const QString &,QString *) override { return false; }
    bool replaceDesign(const FluidDesign &,const QString &,QString *) override { return false; }
    QString transcriptPath() const override { return {}; }
};
}
UNIT_SUITE(mcpchannel)
{
    using namespace Mcp; QTemporaryDir tmp; Policy policy; policy.addRoot(tmp.path(),true);
    EnginePool pool(policy,[] { return new HeadlessWorkspace; }); SessionManager sessions(pool,policy,tmp.path());
    ChannelWorkspace w; sessions.addWorkspace(&w,"fake"); ToolRegistry tools; registerChannelTools(tools,sessions);
    const auto *checks=tools.find("checks_get"),*stability=tools.find("stability_check");
    u.check(checks && checks->toolset=="design" && checks->readOnly && stability && stability->toolset=="jobs","tools registered in their toolsets");
    if(!checks || !stability) return;
    auto call=[&](const ToolSpec *tool,const QJsonObject &args) {
        ToolResult result; bool replied=false; QEventLoop loop; QString why;
        u.check(validateArgs(tool->inputSchema,args,&why),"valid arguments: "+why);
        tool->handler(args,{},[&](const ToolResult &r) { result=r; replied=true; loop.quit(); });
        if(!replied) { QTimer::singleShot(10000,&loop,&QEventLoop::quit); loop.exec(); }
        u.check(replied,"tool replies");
        if(replied && !result.isError) u.check(validateArgs(tool->outputSchema,result.structured,&why),"output matches schema: "+why);
        return result;
    };
    auto d=plugChannel(); w.doc=d;
    auto r=call(checks,{{"session","fake"}});
    u.check(!r.isError && r.structured["errors"].toInt()==0 && r.summary.startsWith("0 errors"),"a valid channel has no errors: "+r.summary);
    auto outside=d; outside.features[1].dims={{"host",d.features[0].id},{"shape","blob"},{"centre","3,0,10"},{"radius","0.1"}};
    r=call(checks,{{"design",outside.toJson()}}); bool found=false;
    for(const auto &v:r.structured["checks"].toArray()) if(v.toObject()["code"]=="seed_outside" && v.toObject()["severity"]=="error" && v.toObject()["feature"]==outside.features[1].id) found=true;
    u.check(!r.isError && found && r.structured["errors"].toInt()>=1,"a seed outside the wall reports seed_outside");
    u.check(call(checks,{{"session","fake"},{"design",d.toJson()}}).isError,"session and design together refused");

    const Evaluator e(d); w.shape=fluidShapeMesh(d,d.features[1],e,0.3); u.check(w.shape.errors.isEmpty() && !w.shape.mesh.triangles.isEmpty(),"seed mesh for the fake engine");
    auto study=std::make_shared<GeneratedStudy>(); study->scales.L0=1; study->gapConstant=1; study->bodyFeatures["1"]=d.features[1].id;
    study->pinQuantities["1"]=QStringList{"pin_Water_flat","pin_Water_turn"};
    u.check(call(stability,{{"session","fake"},{"body",d.features[1].id}}).isError,"stability refused before Apply");
    w.appliedStudy=study; w.appliedDesign=d; w.appliedGeneration=w.gen;
    w.threads="4"; r=call(stability,{{"session","fake"},{"body",d.features[1].id}}); u.check(r.isError && r.summary.contains("D-170"),"threaded engine refused with the D-170 text"); w.threads="1";
    w.relax="0"; u.check(call(stability,{{"session","fake"},{"body",d.features[1].id}}).isError,"unconverged state refused"); w.relax="1";
    u.check(call(stability,{{"session","fake"},{"body",d.features[0].id}}).isError,"a wall is not a body");
    w.commands.clear(); r=call(stability,{{"session","fake"},{"body",d.features[1].id}});
    u.check(!r.isError,"stability probe completes: "+r.summary);
    u.check(w.commands.size()==2 && w.commands[0].contains("foreach facet") && w.commands.value(1).startsWith(stabilityCommand({"pin_Water_turn"},1)+" >>> \""),"interface read, then the gap-aware probe fixing only the circle's turn pin");
    u.check(r.structured["negative"].toInt()==0 && r.structured["neutral"].toInt()==1 && r.structured["eigenvalues"].toArray().size()==6 && r.structured["pins"].toArray()==QJsonArray{"pin_Water_turn"},"inertia, Ritz values and pins parsed");
    u.check(r.structured["class"]=="Plug" && r.structured["advisory"]==true,"advisory class of the plug seed: "+r.structured["class"].toString());

    // Task 33: topology_get interface mode on the same applied plug.
    registerTopologyTools(tools,sessions); const auto *topology=tools.find("topology_get");
    u.check(topology && call(topology,{{"session","fake"},{"mode","interface"},{"body",d.features[1].id},{"voxels",8}}).isError,"tank arguments refused in interface mode");
    w.commands.clear(); r=call(topology,{{"session","fake"},{"mode","interface"},{"body",d.features[1].id}});
    u.check(!r.isError && r.structured["mode"]=="interface" && r.structured["class"]=="Plug" && r.structured["advisory"]==true && r.structured["loops"].toArray().size()==2,"interface mode classifies the plug: "+r.summary);
    u.check(r.structured["events"].toArray().isEmpty() && r.structured["mean_edge"].toDouble()>0 && w.commands.size()==1,"no events on the seed; one engine command");
    u.check(call(topology,{{"session","fake"},{"mode","interface"},{"body",d.features[0].id}}).isError,"a wall is not an interface body");
    // Task 33: the job tools start within 20 s and cancel.
    JobManager jobs; EnginePool none(policy,[]()->HeadlessWorkspace * { return nullptr; }); registerChannelJobTools(tools,sessions,none,jobs);
    const auto *existence=tools.find("existence_find"),*regime=tools.find("regime_map_run");
    u.check(existence && regime && existence->toolset=="jobs" && regime->toolset=="jobs","job tools registered");
    if(!existence || !regime) return;
    QElapsedTimer clock; clock.start();
    r=call(existence,{{"design",d.toJson()},{"family",d.features[1].id},{"theta",60},{"v0",QJsonArray{2.5}},{"v_min",1},{"v_max",4},{"step",0.5},{"directions","down"}});
    const auto id=r.structured.value("id").toString();
    u.check(!r.isError && !id.isEmpty() && clock.elapsed()<20000,"existence_find returns a job id within 20 s: "+r.summary);
    if(!id.isEmpty()) {
        jobs.cancel(id); QEventLoop loop; QElapsedTimer wait; wait.start();
        while(wait.elapsed()<10000) { const auto s=jobs.status(id); if(s && jobTerminal(s->state)) break; QTimer::singleShot(20,&loop,&QEventLoop::quit); loop.exec(); }
        const auto s=jobs.status(id); u.check(s && jobTerminal(s->state),"cancelled existence job is terminal");
    }
    u.check(call(existence,{{"design",d.toJson()},{"family",d.features[0].id},{"theta",60},{"v0",QJsonArray{2.5}},{"v_min",1},{"v_max",4},{"step",0.5}}).isError,"a wall is not an existence family");
    u.check(call(regime,{{"design",QJsonObject{}}}).isError,"regime map refuses an invalid design before scheduling");
}
