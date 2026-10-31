#include "unit.h"
#include "fluid/fluidshape.h"
#include "fluid/vecmath.h"
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSet>
using namespace Fluid;
namespace {
FluidDesign design(bool circle=false){
    auto d=FluidDesign::empty();d.gravity.enabled=false;d.mesh.targetLength="0.1";const double r=M_PI/(1+M_PI),half=r/2;
    Sketch s;s.id=Authoring::newAuthorId();s.name="Profile";
    auto entity=[&](EntityKind kind,int a,int b,int centre,double radius){SketchEntity item;item.id=int(s.entities.size());item.kind=kind;item.a=a;item.b=b;item.centre=centre;item.radius=radius;s.entities<<item;};
    if(circle){s.points={{0,0,0}};entity(EntityKind::Circle,-1,-1,0,1);}
    else {s.points={{0,-half,0},{1,half,0},{2,-half,-r},{3,half,-r},{4,half,r},{5,-half,r}};entity(EntityKind::Line,2,3,-1,0);entity(EntityKind::Arc,3,4,1,r);entity(EntityKind::Line,4,5,-1,0);entity(EntityKind::Arc,5,2,0,r);}
    d.sketches={s};Feature wall;wall.id=Authoring::newAuthorId();wall.name="Tube";wall.kind=FeatureKind::Extrude;wall.role=Role::Wall;wall.sketch=s.id;wall.distance="4";wall.dims={{"tube","inside"},{"extent","infinite"}};
    Feature shape;shape.id=Authoring::newAuthorId();shape.name="Plug";shape.kind=FeatureKind::FluidShape;shape.fluid=d.fluids[1].id;shape.dims={{"host",wall.id},{"shape","plug"},{"volume","2"}};d.features={wall,shape};return d;
}
double cross2(QPointF a,QPointF b){return a.x()*b.y()-a.y()*b.x();}
// Independent primitive of the CC-4 Content field along one straight chord.
// For q=a-centre+t*d, integrate 1+centre.q/(q.q), not prismField/lineIntegral.
double chord(QPointF a,QPointF b,double half){
    const QPointF mid=(a+b)/2;if(std::fabs(mid.x())<=half)return -cross2(a,b)/3;
    const QPointF centre(mid.x()>0?half:-half,0),q=a-centre,d=b-a;
    const double aa=QPointF::dotProduct(d,d),bb=2*QPointF::dotProduct(q,d),cc=QPointF::dotProduct(q,q),mm=QPointF::dotProduct(centre,d),nn=QPointF::dotProduct(centre,q),disc=std::sqrt(4*aa*cc-bb*bb);
    const double reciprocal=2/disc*(std::atan((2*aa+bb)/disc)-std::atan(bb/disc));
    return -cross2(q,d)/3*(1+mm/(2*aa)*std::log((aa+bb+cc)/cc)+(nn-mm*bb/(2*aa))*reciprocal);
}
QPair<double,double> reference(const ShapeMesh &mesh,const PrismProfile &p){
    const auto &loop=mesh.loops[0];double area=0,integral=0;for(int i=0;i<loop.size();++i){const auto a=mesh.mesh.vertices[loop[i]].p,b=mesh.mesh.vertices[loop[(i+1)%loop.size()]].p;const QPointF x(a.x,a.y),y(b.x,b.y);area+=cross2(x,y)/2;integral+=chord(x,y,p.halfLength);}
    const double length=2/prismArea(p);return {length*(area/3-integral),area*length};
}
}
UNIT_SUITE(fluidshapeQuality){
    // Reproduce the coarse circular seed used by the near-zero G-CC2 case.
    auto d=design(true);d.features[1].dims["volume"]="3.358767847503715";
    Evaluator e(d);const auto shape=fluidShapeMesh(d,d.features[1],e,0.3);
    u.check(shape.errors.isEmpty()&&!shape.mesh.triangles.isEmpty(),"coarse circular plug meshes: "+shape.errors.join(';'));
    if(!shape.errors.isEmpty()||shape.mesh.triangles.isEmpty())return;
    double smallest=1e300,largest=0,angle=180;
    for(const auto &t:shape.mesh.triangles)for(int j=0;j<3;++j){
        const auto p=shape.mesh.vertices[t.v[j]].p;
        const auto a=shape.mesh.vertices[t.v[(j+1)%3]].p-p,b=shape.mesh.vertices[t.v[(j+2)%3]].p-p;
        const double length=norm(a);smallest=std::min(smallest,length);largest=std::max(largest,length);
        const double cosine=dot(a,b)/(norm(a)*norm(b));
        angle=std::min(angle,std::acos(qBound(-1.0,cosine,1.0))*180/M_PI);
    }
    u.check(angle>=5,QString("starting cap has no grazing triangles: minimum angle %1 degrees").arg(angle,0,'g',17));
    u.check(largest/smallest<=10,QString("starting edge lengths span at most one decade: ratio %1").arg(largest/smallest,0,'g',17));
    u.check(largest<=0.3*(1+1e-12),"starting cap respects requested edge length");
}
UNIT_SUITE(fluidshapeStarCap){
    auto d=design(true);auto &sketch=d.sketches[0];
    sketch.points={{0,-1,-1},{1,1,-1},{2,1,1},{3,0,0.2},{4,-1,1}};sketch.entities.clear();
    for(int i=0;i<5;++i){SketchEntity segment;segment.id=i;segment.kind=EntityKind::Line;segment.a=i;segment.b=(i+1)%5;sketch.entities<<segment;}
    Evaluator e(d);QString why;const auto host=fluidShapeHost(d,d.features[1],&why);
    u.check(host&&host->shape==PrismProfile::Shape::Sectors,"concave star profile evaluates: "+why);if(!host)return;
    const auto shape=fluidShapeMesh(d,d.features[1],e,0.15);
    u.check(shape.errors.isEmpty()&&!shape.mesh.triangles.isEmpty(),"concave star cap meshes: "+shape.errors.join(';'));
    if(!shape.errors.isEmpty()||shape.mesh.triangles.isEmpty())return;
    bool contained=true,oriented=true,closed=true;QMap<QPair<int,int>,int> incidence;QSet<QPair<int,int>> contact;
    for(const auto &t:shape.mesh.triangles){const auto a=shape.mesh.vertices[t.v[0]].p,b=shape.mesh.vertices[t.v[1]].p,c=shape.mesh.vertices[t.v[2]].p;
        contained&=prismValue(*host,(a+b+c)*(1.0/3))>=-1e-12;
        oriented&=dot(cross(b-a,c-a),host->a)*dot(a-host->c,host->a)>0;
        for(int j=0;j<3;++j){const int a=t.v[j],b=t.v[(j+1)%3];++incidence[qMakePair(qMin(a,b),qMax(a,b))];}
    }
    for(const auto &loop:shape.loops)for(int j=0;j<loop.size();++j){const int a=loop[j],b=loop[(j+1)%loop.size()];contact.insert({qMin(a,b),qMax(a,b)});}
    for(auto it=incidence.cbegin();it!=incidence.cend();++it)closed&=it.value()==(contact.contains(it.key())?1:2);
    u.check(contained,"no cap triangle crosses the concave notch");u.check(oriented,"both concave caps have outward orientation");
    u.check(shape.loops.size()==2&&closed,"concave caps have exactly two manifold contact loops");
    u.near(shape.seedVolume,2,2e-9,"concave straight-sided profile retains target seed volume");
}
UNIT_SUITE(fluidshape){
    auto d=design();auto shape=d.features[1];Evaluator e(d);QString why;const auto p=fluidShapeHost(d,shape,&why);u.check(bool(p),"slot host: "+why);if(!p)return;
    u.check(p->host==d.features[0].id,"evaluated profile retains host identity");
    const auto mesh=fluidShapeMesh(d,shape,e,0.1);u.check(mesh.errors.isEmpty(),"plug mesh: "+mesh.errors.join(';'));if(!mesh.errors.isEmpty())return;
    u.check(mesh.loops.size()==2&&mesh.loops[0].size()>=128,"join-aligned contact resolution refines to seed tolerance");
    double residual=0;bool membership=true,freeFaces=true;QMap<QPair<int,int>,int> incidence;QSet<QPair<int,int>> directed;
    for(const auto &t:mesh.mesh.triangles){freeFaces&=t.face==0;for(int k=0;k<3;++k){const int a=t.v[k],b=t.v[(k+1)%3];++incidence[qMakePair(qMin(a,b),qMax(a,b))];directed.insert({a,b});}}
    u.check(freeFaces,"all free triangles on face0");
    QSet<QPair<int,int>> contact;for(const auto &loop:mesh.loops)for(int i=0;i<loop.size();++i){const int a=loop[i],b=loop[(i+1)%loop.size()];residual=std::max(residual,std::fabs(prismValue(*p,mesh.mesh.vertices[a].p)));membership&=mesh.mesh.vertices[a].faces==QVector<int>{0,1};contact.insert({qMin(a,b),qMax(a,b)});membership&=directed.contains({b,a})&&!directed.contains({a,b});}
    bool closed=true;for(auto it=incidence.cbegin();it!=incidence.cend();++it)closed&=it.value()==(contact.contains(it.key())?1:2);for(const auto &edge:contact)closed&=incidence.value(edge)==1;
    u.check(closed&&membership,"each free boundary edge has one oppositely oriented contact loop");u.near(residual,0,1e-12,"contact vertices on exact wall");
    const auto ref=reference(mesh,*p);u.near(mesh.seedVolume,ref.first,1e-9*ref.first,"independent closed-form chord-content volume");u.near(mesh.seedVolume,2,2e-3,"requested seed volume at h0.1");
    u.check(std::fabs(mesh.seedVolume-ref.second)>1e-9*ref.second,"slot polygon discrepancy remains visible");
    QStringList errors;const auto solid=fluidShapeSolid(d,shape,e,&errors);u.check(solid&&solid->faces.size()==2&&solid->faces[1].surface.type==SurfaceType::Prism&&solid->faces[1].loops.size()==2&&solid->faces[1].outwardAway,"one free face and one outward Prism contact face");if(solid)u.near(solid->volume,2,0,"solid volume is requested volume");
    const auto solids=evaluate(d,&errors);u.check(errors.isEmpty()&&solids.size()==2&&solids[1].faces.size()==2,"geometry dispatcher evaluates FluidShape");
    const auto json=d.toJson();const auto round=FluidDesign::fromJson(json,&why);u.check(round&&round->features[1].kind==FeatureKind::FluidShape&&round->features[1].dims==shape.dims&&round->serialize()==d.serialize(),"fluid_shape and dims JSON round trip: "+why);
    auto bad=shape;bad.dims["host"]="missing";u.check(!fluidShapeHost(d,bad,&why)&&why=="Choose the wall this fluid sits in","missing host action message");
    for(const auto &test:QVector<QPair<QString,QString>>{{"volume_mode","normalized"},{"shape","sleeve"},{"volume","-1"},{"anchor_s","2"}}){bad=shape;bad.dims[test.first]=test.second;const auto refused=fluidShapeMesh(d,bad,e,0.1);u.check(!refused.errors.isEmpty(),"refuse unavailable or invalid "+test.first);}
    bad=shape;bad.dims["shape"]="sleeve";u.check(fluidShapeMesh(d,bad,e,0.1).errors.contains("sleeve starting shape is not available yet"),"unavailable starting shape message");
    bad=shape;bad.dims["volume_mode"]="normalized";u.check(fluidShapeMesh(d,bad,e,0.1).errors.contains("normalized volumes need report scales"),"normalized volume waits for report scales");
    u.check(!fluidShapeMesh(d,shape,e,0).errors.isEmpty(),"refuse zero mesh length");
    auto circle=design(true);Evaluator ce(circle);const auto cp=fluidShapeHost(circle,circle.features[1],&why);const auto cm=fluidShapeMesh(circle,circle.features[1],ce,0.1);u.check(cp&&cm.errors.isEmpty(),"circle control meshes");if(cp&&cm.errors.isEmpty()){double area=0;const auto &loop=cm.loops[0];for(int i=0;i<loop.size();++i){auto a=cm.mesh.vertices[loop[i]].p,b=cm.mesh.vertices[loop[(i+1)%loop.size()]].p;area+=(a.x*b.y-a.y*b.x)/2;}u.near(cm.seedVolume,area*2/prismArea(*cp),cm.seedVolume*1e-9,"circle retains exact polygon-volume gate");}
    auto placed=design(true);placed.units.system="si";placed.units.length="mm";placed.features[0].origin={"3","-2","1"};placed.features[0].rotationAxis={"1","2","0"};placed.features[0].rotationDegrees="37";placed.features[1].dims["anchor_w"]="0.2";Evaluator pe(placed);const auto pp=fluidShapeHost(placed,placed.features[1],&why);const auto pm=fluidShapeMesh(placed,placed.features[1],pe,1e-4);u.check(pp&&pm.errors.isEmpty(),"SI translated/rotated host meshes");if(pp&&pm.errors.isEmpty()){double error=0;for(const auto &loop:pm.loops)for(int i:loop)error=std::max(error,std::fabs(prismValue(*pp,pm.mesh.vertices[i].p)));u.near(error,0,1e-12,"placed SI contact vertices on host");u.near(pm.seedVolume,2e-9,2e-12,"volume inputs convert design units to SI");}
    const auto output=qEnvironmentVariable("EVOLVER_FLUIDSHAPE_FIXTURE");if(!output.isEmpty()){QJsonArray vertices,triangles,loops;for(const auto &v:mesh.mesh.vertices)vertices<<QJsonArray{v.p.x,v.p.y,v.p.z};for(const auto &t:mesh.mesh.triangles)triangles<<QJsonArray{t.v[0],t.v[1],t.v[2]};for(const auto &loop:mesh.loops){QJsonArray ids;for(int i:loop)ids<<i;loops<<ids;}QFile file(output);const auto bytes=QJsonDocument(QJsonObject{{"vertices",vertices},{"triangles",triangles},{"loops",loops},{"seed_volume",mesh.seedVolume},{"target_volume",2},{"radius",p->r},{"half_length",p->halfLength}}).toJson();u.check(file.open(QIODevice::WriteOnly)&&file.write(bytes)==bytes.size(),"export actual mesh for fresh native CLI");}
}
