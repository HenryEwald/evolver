#include "unit.h"
#include "mcp/interfaceacquire.h"
#include "fluid/vecmath.h"
#include <QEventLoop>
#include <QJsonArray>
#include <QTimer>
using namespace Fluid;
namespace {
class InterfaceWorkspace:public Mcp::Workspace {
public:
    FluidDesign doc=FluidDesign::empty(); qint64 rev=5,gen=2; int queries=0,staleAt=-1,largestIds=0,cancelAt=-1; bool *stopFlag=nullptr; bool dropVertex=false;
    QString id() const override { return "interface"; }
    QString kind() const override { return "headless"; }
    bool busy() const override { return false; }
    qint64 revision() const override { return rev; }
    qint64 generation() const override { return gen; }
    std::optional<FluidDesign> design() const override { return doc; }
    void submit(const QString &,const QString &,std::function<void(Mcp::CommandOutcome)>) override {}
    void queryState(std::function<void(QJsonObject,QString)> cb) override { cb({},{}); }
    void queryElements(const QJsonObject &a,std::function<void(QJsonObject,QString)> cb) override {
        if(queries==staleAt) ++rev; if(queries==cancelAt&&stopFlag) *stopFlag=true; ++queries;
        QJsonArray elements;QJsonObject page{{"type",a["type"]}};
        if(a["type"]==QJsonValue("facet")) {
            const QVector<std::array<int,3>> first{{0,1,2}},second{{0,3,2}};const bool head=a["offset"]==QJsonValue("0");
            auto facet=[&](const std::array<int,3> &f,const QString &key,const QString &ordinal){QJsonArray corners;for(int i:f)corners.append(QJsonObject{{"vertex",QJsonObject{{"id",QString::number(i+100)},{"type","vertex"}}}});elements.append(QJsonObject{{"valid",true},{"corners",corners},{key,QJsonObject{{"ordinal",ordinal}}}});};
            if(head){facet(first[0],"front_body","1");facet({7,8,9},"front_body","2");}else facet(second[0],"back_body","1");
            page["more"]=head;page["next_offset"]=head?"2":"0";
        } else {
            const auto ids=a["ids"].toArray();largestIds=std::max(largestIds,int(ids.size()));page["by_id"]=true;
            for(const auto &v:ids){if(dropVertex&&v.toString()=="103")continue;const double k=v.toString().toInt()-100;elements.append(QJsonObject{{"id",v},{"valid",true},{"coordinates",QJsonArray{QString::number(k),QString::number(k/2),"0.5"}}});}
        }
        page["elements"]=elements;cb(page,{});
    }
    void cancel() override {}
    QJsonObject capabilities() const override { return {}; }
    bool loadModel(const QString &,QString *) override { return false; }
    bool replaceDesign(const FluidDesign &,const QString &,QString *) override { return false; }
    QString transcriptPath() const override { return {}; }
};
FluidDesign circleDesign(Id *feature){
    auto d=FluidDesign::empty();d.gravity.enabled=false;Sketch s;s.id=Authoring::newAuthorId();s.name="Profile";s.points={{0,0,0}};SketchEntity e;e.id=0;e.kind=EntityKind::Circle;e.centre=0;e.radius=2;s.entities={e};d.sketches={s};
    Feature wall;wall.id=Authoring::newAuthorId();wall.name="Tube";wall.kind=FeatureKind::Extrude;wall.role=Role::Wall;wall.sketch=s.id;wall.distance="4";wall.dims={{"tube","inside"},{"extent","infinite"}};
    Feature shape;shape.id=Authoring::newAuthorId();shape.name="Plug";shape.kind=FeatureKind::FluidShape;shape.fluid=d.fluids[1].id;shape.dims={{"host",wall.id},{"shape","plug"},{"volume","2"}};d.features={wall,shape};*feature=shape.id;return d;
}
}
UNIT_SUITE(interfaceacquire){
    using namespace Mcp;Id feature;InterfaceWorkspace w;w.doc=circleDesign(&feature);w.appliedDesign=w.doc;w.appliedGeneration=w.gen;
    GeneratedStudy study;study.scales.L0=2;study.bodyFeatures["1"]=feature;study.bodyFeatures["2"]="other";
    auto acquire=[&](std::function<bool()> cancelled={}){QString error;bool done=false;InterfaceInput input;QEventLoop loop;
        acquireInterface(w,w.doc,study,feature,cancelled,[&](InterfaceInput i,QString why){input=std::move(i);error=why;done=true;loop.quit();});
        if(!done){QTimer::singleShot(2000,&loop,&QEventLoop::quit);loop.exec();}u.check(done,"acquisition completes");return qMakePair(input,error);};
    auto r=acquire();u.check(r.second.isEmpty(),"pages assemble: "+r.second);
    u.check(r.first.facets.size()==2&&r.first.vertices.size()==4,"only this body's facets and vertices");
    u.check(r.first.facets.size()==2&&r.first.facets[0]==std::array<int,3>{0,1,2}&&r.first.facets[1]==std::array<int,3>{0,2,3},"back-side facet is reversed");
    u.check(r.first.vertices.size()==4&&r.first.vertices[3].x==3&&r.first.vertices[3].y==1.5&&r.first.vertices[3].z==0.5,"engine coordinates kept in model units");
    u.check(r.first.profile&&r.first.profile->r==1,"host radius scaled by 1/L0");u.check(w.largestIds>0&&w.largestIds<=64,"vertex requests are bounded");
    if(r.first.profile){const auto plain=classifyInterface(r.first);u.check(plain.errors.isEmpty()&&plain.loops.size()==1,"acquired facets chain into one boundary: "+plain.errors.join(';'));}
    w.queries=0;w.staleAt=1;u.check(acquire().second=="Model changed during interface acquisition","revision change mid-way is stale");w.staleAt=-1;w.gen=2;w.appliedGeneration=2;
    bool stop=false;w.queries=0;w.stopFlag=&stop;w.cancelAt=1;u.check(acquire([&]{return stop;}).second=="Cancelled","cancellation fails with Cancelled");w.stopFlag=nullptr;w.cancelAt=-1;
    w.dropVertex=true;u.check(acquire().second=="Missing interface vertices","missing vertex refused");w.dropVertex=false;
    study.bodyFeatures.remove("1");u.check(!acquire().second.isEmpty(),"missing body refused");
}