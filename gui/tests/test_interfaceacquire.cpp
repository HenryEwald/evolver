#include "unit.h"
#include "mcp/interfaceacquire.h"
#include "fluid/vecmath.h"
#include <QEventLoop>
#include <QFile>
#include <QTemporaryDir>
#include <QTimer>
using namespace Fluid;
namespace {
// Answers the interface command by writing the file the engine would print.
class InterfaceWorkspace:public Mcp::Workspace {
public:
    FluidDesign doc=FluidDesign::empty(); qint64 rev=5,gen=2; QString command; bool *stopFlag=nullptr; bool dropVertex=false,noEnd=false,fail=false,reload=false;
    QString id() const override { return "interface"; }
    QString kind() const override { return "headless"; }
    bool busy() const override { return false; }
    qint64 revision() const override { return rev; }
    qint64 generation() const override { return gen; }
    std::optional<FluidDesign> design() const override { return doc; }
    void submit(const QString &text,const QString &,std::function<void(Mcp::CommandOutcome)> done) override {
        command=text; ++rev; if(reload) ++gen; if(stopFlag) *stopFlag=true;
        const auto at=text.lastIndexOf(">>> \"")+5; const auto path=text.mid(at,text.lastIndexOf('"')-at);
        QByteArray out="f 100 101 102 1\nf 100 103 102 0\n";
        for(int k=0;k<4;++k) if(!(dropVertex&&k==3)) out+="v "+QByteArray::number(100+k)+" "+QByteArray::number(k)+" "+QByteArray::number(k/2.0)+" 0.5\n";
        out+="v 107 9 9 9\n"; if(!noEnd) out+="end\n";
        QFile file(path); file.open(QIODevice::WriteOnly); file.write(out); file.close();
        Mcp::CommandOutcome r; r.ok=!fail; r.outcome=fail?"error":"ok"; done(r);
    }
    void queryState(std::function<void(QJsonObject,QString)> cb) override { cb({},{}); }
    void queryElements(const QJsonObject &,std::function<void(QJsonObject,QString)> cb) override { cb({},"element pages are not used"); }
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
    QTemporaryDir dir;const QString path=dir.filePath("interface.txt");
    auto acquire=[&](std::function<bool()> cancelled={}){QString error;bool done=false;InterfaceInput input;QEventLoop loop;
        acquireInterface(w,w.doc,study,feature,cancelled,path,[&](InterfaceInput i,QString why){input=std::move(i);error=why;done=true;loop.quit();});
        if(!done){QTimer::singleShot(2000,&loop,&QEventLoop::quit);loop.exec();}u.check(done,"acquisition completes");return qMakePair(input,error);};
    auto r=acquire();u.check(r.second.isEmpty(),"file assembles: "+r.second);
    u.check(w.command.contains("frontbody == 1 or")&&w.command.contains("backbody == 1 do")&&w.command.contains(">>> \""+path+"\""),"one command filtered to this body, printed to the file");
    u.check(r.first.facets.size()==2&&r.first.vertices.size()==4,"only the facets' own vertices");
    u.check(r.first.facets.size()==2&&r.first.facets[0]==std::array<int,3>{0,1,2}&&r.first.facets[1]==std::array<int,3>{0,2,3},"back-side facet is reversed");
    u.check(r.first.vertices.size()==4&&r.first.vertices[3].x==3&&r.first.vertices[3].y==1.5&&r.first.vertices[3].z==0.5,"engine coordinates kept in model units");
    u.check(r.first.profile&&r.first.profile->r==1,"host radius scaled by 1/L0");
    if(r.first.profile){const auto plain=classifyInterface(r.first);u.check(plain.errors.isEmpty()&&plain.loops.size()==1,"acquired facets chain into one boundary: "+plain.errors.join(';'));}
    w.reload=true;u.check(acquire().second.startsWith("Model changed during interface acquisition"),"generation change is stale");w.reload=false;w.appliedGeneration=w.gen;
    bool stop=false;w.stopFlag=&stop;u.check(acquire([&]{return stop;}).second=="Cancelled","cancellation fails with Cancelled");w.stopFlag=nullptr;
    w.dropVertex=true;u.check(acquire().second.startsWith("Missing interface vertices"),"missing vertex refused");w.dropVertex=false;
    w.noEnd=true;u.check(acquire().second.startsWith("Interface file is incomplete"),"file without end marker refused");w.noEnd=false;
    w.fail=true;u.check(acquire().second.startsWith("Interface command failed"),"failed command refused");w.fail=false;
    InterfaceInput parsed;QString why;u.check(!parseInterfaceFile("f 1 2 3 1\nv 1 0 0 nan\nend\n",parsed,&why),"non-finite coordinate refused");
    u.check(!parseInterfaceFile("f 1 2 3 2\nend\n",parsed,&why),"facet side flag must be 0 or 1");
    u.check(!parseInterfaceFile("end\n",parsed,&why)&&why=="No free facets in the applied body","empty body refused");
    study.bodyFeatures.remove("1");u.check(!acquire().second.isEmpty(),"missing body refused");
}
