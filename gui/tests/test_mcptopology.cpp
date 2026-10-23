#include "unit.h"
#include "mcp/tools_topology.h"
#include "mcp/sessions.h"
#include "mcp/schema.h"
#include "fluid/generator.h"
#include <QEventLoop>
#include <QTimer>
#include <QTemporaryDir>
namespace {
class TopologyWorkspace:public Mcp::Workspace {
public:
    Fluid::FluidDesign doc=Fluid::FluidDesign::empty(); qint64 rev=5,gen=2;
    bool stale=false,badPage=false,missing=false,split=false,quadratic=false; int queries=0,delay=0; bool bounded=true;
    QString id() const override { return "topology"; }
    QString kind() const override { return "headless"; }
    bool busy() const override { return false; }
    qint64 revision() const override { return rev; }
    qint64 generation() const override { return gen; }
    std::optional<Fluid::FluidDesign> design() const override { return doc; }
    void submit(const QString &,const QString &,std::function<void(Mcp::CommandOutcome)>) override {}
    void queryState(std::function<void(QJsonObject,QString)> cb) override { cb({{"model_type",quadratic?"quadratic":"linear"}},{}); }
    void queryElements(const QJsonObject &a,std::function<void(QJsonObject,QString)> cb) override {
        ++queries; const bool facet=a["type"]==QJsonValue("facet");
        bounded=bounded && a["limit"].toString().toInt()<=200;
        if(stale) ++rev;
        QJsonArray elements;
        if(facet) for(const auto f:QVector<std::array<int,3>>{{0,2,1},{0,1,3},{0,3,2},{1,2,3}}) {
            QJsonArray corners; for(int i:f) corners.append(QJsonObject{{"vertex",QJsonObject{{"id",QString::number(i+10)},{"type","vertex"},{"ordinal",QString::number(i+1)}}}});
            elements.append(QJsonObject{{"valid",true},{"corners",corners},{"back_body",QJsonObject{{"ordinal","1"}}}});
        } else {
            const QVector<Fluid::Vec3> points{{0,0,0.5},{0.5,0,0},{0,0.5,0},{-0.5,-0.5,-0.5}};
            for(int i=0;i<(missing?3:4);++i) { const auto p=points[i]; elements.append(QJsonObject{{"id",QString::number(i+10)},{"valid",true},
                {"coordinates",QJsonArray{QString::number(p.x),QString::number(p.y),QString::number(p.z)}}}); }
        }
        const bool first=a["offset"]==QJsonValue("0"),more=split && first;
        if(split) { if(first) while(elements.size()>2) elements.removeLast(); else { elements.removeFirst(); elements.removeFirst(); } }
        const QJsonObject page{{"type",a["type"]},{"elements",elements},{"more",badPage || more},{"next_offset",more?"2":"0"}};
        if(delay) QTimer::singleShot(delay,this,[cb,page] { cb(page,{}); }); else cb(page,{});
    }
    void cancel() override {}
    QJsonObject capabilities() const override { return {}; }
    bool loadModel(const QString &,QString *) override { return false; }
    bool replaceDesign(const Fluid::FluidDesign &,const QString &,QString *) override { return false; }
    QString transcriptPath() const override { return {}; }
    TopologyWorkspace() {
        Fluid::Feature gas; gas.id="gas"; gas.name="Gas"; gas.role=Fluid::Role::Gas; doc.features.append(gas);
        auto study=std::make_shared<Fluid::GeneratedStudy>(); study->bodyFeatures["1"]=gas.id;
        study->containers={Fluid::domedTank({2,0,0},{0,0,1},3,0,1,1)};
        study->containerFeatures={"tank"}; study->containerBodies["tank"]={"1"};
        appliedStudy=study; appliedDesign=doc; appliedGeneration=gen;
    }
};
}
UNIT_SUITE(mcpTopology)
{
    using namespace Mcp; TopologyWorkspace w;
    auto acquire=[&](QString gas="",int voxels=24,ToolContext ctx={},int timeoutMs=8000) {
        QString error; bool done=false; Fluid::TopologyInput input; QEventLoop loop;
        acquireTopologyInput(w,w.doc,gas,voxels,ctx,[&](Fluid::TopologyInput i,QString why) { input=std::move(i); error=why; done=true; loop.quit(); },timeoutMs);
        if(!done) { QTimer::singleShot(2000,&loop,&QEventLoop::quit); loop.exec(); }
        u.check(done,"bounded acquisition completes"); return qMakePair(input,error);
    };
    auto r=acquire(); u.check(r.second.isEmpty() && r.first.gasVertices.size()==4 && r.first.gasFacets.size()==4,"body back side and packed corners acquired");
    u.check(w.queries==2 && r.first.voxels==24,"facet then vertex bounded page queries");
    w.delay=10;
    u.check(!acquire({},24,{},1).second.isEmpty(),"delayed pages respect the caller acquisition deadline");
    u.check(acquire({},24,{},1000).second.isEmpty(),"job allowance permits delayed pages without dropping acquisition checks");
    w.delay=0;
    u.check(r.first.insideTank({2,0,0}) && !r.first.insideTank({2,0,4}),"translated sphere containment and axial bounds");
    u.near(r.first.wallDistance({5,0,0}),0,1e-8,"analytic translated spherical wall");
    u.near(r.first.wallDistance({2,0,0}),3,1e-8,"centre distance from analytic meridian");
    u.check(Fluid::classifyTopology(r.first).regions.size()==1,"acquired closed surface gives connected liquid");
    u.check(acquire("gas").second.isEmpty() && acquire("Gas").second.isEmpty(),"gas ID and name select the same body");
    w.split=true; r=acquire(); u.check(r.second.isEmpty() && r.first.gasVertices.size()==4 && r.first.gasFacets.size()==4 && w.bounded,"multiple facet and vertex pages retain complete mesh and <=200 request bound"); w.split=false;
    w.quadratic=true; u.check(!acquire().second.isEmpty(),"nonlinear model refused"); w.quadratic=false;
    u.check(!acquire("missing").second.isEmpty() && !acquire("",1).second.isEmpty(),"invalid gas and voxel bounds refused");
    w.gen++; u.check(!acquire().second.isEmpty(),"changed generation refused"); w.gen--;
    w.doc.name="edited"; u.check(!acquire().second.isEmpty(),"unapplied document refused"); w.doc.name=w.appliedDesign->name;
    w.stale=true; u.check(!acquire().second.isEmpty(),"revision changes reject mixed pages"); w.stale=false;
    w.badPage=true; u.check(!acquire().second.isEmpty(),"nonadvancing pagination refused"); w.badPage=false;
    w.missing=true; u.check(!acquire().second.isEmpty(),"missing engine corner coordinates refused"); w.missing=false;
    const auto original=w.appliedStudy; auto thick=std::make_shared<Fluid::GeneratedStudy>(*original);
    thick->obstacles.append(Fluid::PlateObstacle{}); w.appliedStudy=thick;
    u.check(!acquire().second.isEmpty(),"thick obstacle refused before page reads"); w.appliedStudy=original;
    ToolContext cancel; cancel.cancelled=[] { return true; }; u.check(!acquire("",24,cancel).second.isEmpty(),"cancellation stops acquisition");
    QTemporaryDir tmp; Policy policy; policy.addRoot(tmp.path(),true); EnginePool pool(policy,[]()->HeadlessWorkspace * { return nullptr; });
    SessionManager sessions(pool,policy,tmp.path()); const auto id=sessions.addWorkspace(&w); ToolRegistry tools; registerTopologyTools(tools,sessions);
    ToolResult result; QEventLoop loop; bool done=false;
    tools.find("topology_get")->handler({{"session",id},{"voxels",16}}, {},[&](ToolResult r) { result=r; done=true; loop.quit(); });
    if(!done) { QTimer::singleShot(3000,&loop,&QEventLoop::quit); loop.exec(); }
    u.check(done && !result.isError && result.structured["advisory"].toBool(),"threaded classification returns labelled advisory");
    QString why; u.check(validateArgs(tools.find("topology_get")->outputSchema,result.structured,&why),"advisory matches output schema");
    u.check(result.structured["convergence"]==QJsonValue("not_established"),"does not invent convergence");
    tools.find("topology_get")->handler({{"session",id},{"voxels",2.5}}, {},[&](ToolResult r) { result=r; });
    u.check(result.isError,"fractional resolution refused");
}
