#include "unit.h"
#include "fluid/fluidshape.h"
#include "fluid/interface.h"
#include "fluid/vecmath.h"
#include <random>
using namespace Fluid;
namespace {
FluidDesign slot(double ar){
    auto d=FluidDesign::empty();d.gravity.enabled=false;const double r=M_PI/(2*(ar-1)+M_PI),half=(ar-1)*r;
    Sketch s;s.id=Authoring::newAuthorId();s.name="Profile";s.points={{0,-half,0},{1,half,0},{2,-half,-r},{3,half,-r},{4,half,r},{5,-half,r}};
    auto entity=[&](EntityKind kind,int a,int b,int centre,double radius){SketchEntity item;item.id=int(s.entities.size());item.kind=kind;item.a=a;item.b=b;item.centre=centre;item.radius=radius;s.entities<<item;};
    entity(EntityKind::Line,2,3,-1,0);entity(EntityKind::Arc,3,4,1,r);entity(EntityKind::Line,4,5,-1,0);entity(EntityKind::Arc,5,2,0,r);
    d.sketches={s};Feature wall;wall.id=Authoring::newAuthorId();wall.name="Tube";wall.kind=FeatureKind::Extrude;wall.role=Role::Wall;wall.sketch=s.id;wall.distance="4";wall.dims={{"tube","inside"},{"extent","infinite"}};
    Feature shape;shape.id=Authoring::newAuthorId();shape.name="Shape";shape.kind=FeatureKind::FluidShape;shape.fluid=d.fluids[1].id;shape.dims={{"host",wall.id},{"shape","plug"},{"volume","2"}};d.features={wall,shape};return d;
}
FluidDesign other(EntityKind kind){
    auto d=slot(2);SketchEntity e;e.id=0;e.kind=kind;e.centre=0;
    if(kind==EntityKind::Ellipse){d.sketches[0].points={{0,0,0},{1,2,0}};e.a=1;e.radius=1;}else{d.sketches[0].points={{0,0,0}};e.radius=1;}
    d.sketches[0].entities={e};return d;
}
QString number(double x){return QString::number(x,'g',17);}
InterfaceInput input(const FluidDesign &d,double h,QStringList *errors){
    Evaluator e(d);QString why;InterfaceInput in;const auto host=fluidShapeHost(d,d.features[1],&why);if(!host){*errors<<why;return in;}
    const auto mesh=fluidShapeMesh(d,d.features[1],e,h);*errors<<mesh.errors;in.profile=std::make_shared<PrismProfile>(*host);
    for(const auto &v:mesh.mesh.vertices)in.vertices<<v.p;for(const auto &t:mesh.mesh.triangles)if(t.face==0)in.facets<<std::array<int,3>{t.v[0],t.v[1],t.v[2]};
    return in;
}
InterfaceInput renumbered(InterfaceInput in){
    QVector<int> map(in.vertices.size());for(int i=0;i<map.size();++i)map[i]=i;std::mt19937 random(7);std::shuffle(map.begin(),map.end(),random);
    auto vertices=in.vertices;for(int i=0;i<map.size();++i)vertices[map[i]]=in.vertices[i];in.vertices=vertices;
    for(auto &t:in.facets)for(int &v:t)v=map[v];std::shuffle(in.facets.begin(),in.facets.end(),random);return in;
}
}
UNIT_SUITE(interface){
    auto expect=[&](const FluidDesign &d,const QString &cls,const QString &label,double h=0.1){
        QStringList errors;const auto in=input(d,h,&errors);u.check(errors.isEmpty()&&in.profile,label+" meshes: "+errors.join(';'));if(!errors.isEmpty()||!in.profile)return InterfaceResult{};
        const auto r=classifyInterface(in);u.check(r.errors.isEmpty()&&r.cls==cls,label+" is "+cls+": "+r.cls+" "+r.signature+" "+r.errors.join(';'));
        u.check(classifyInterface(renumbered(in)).signature==r.signature,label+" signature survives renumbering");return r;};
    auto plug=slot(1.5);const auto p=expect(plug,"Plug","slot plug");
    u.check(p.occludes&&p.components==2&&p.loops.size()==2&&std::abs(p.loops[0].winding)==1&&std::abs(p.loops[1].winding)==1&&p.loops[0].component!=p.loops[1].component,"plug occludes with two unit-winding loops in two components");
    auto sleeve=slot(1.5);sleeve.features[1].dims["shape"]="sleeve";sleeve.features[1].dims["volume"]="1";const auto s=expect(sleeve,"Sleeve","slot sleeve");u.check(!s.occludes&&s.components==1,"sleeve stays open");
    auto flat=slot(1.5);const double r=M_PI/(1+M_PI),half=r/2,perimeter=2*M_PI;
    flat.features[1].dims["shape"]="drop";flat.features[1].dims["volume"]="0.02";flat.features[1].dims["anchor_s"]=number(half/perimeter);expect(flat,"Flat drop","bottom flat drop",0.03);
    auto cap=flat;cap.features[1].dims["anchor_s"]=number((2*half+M_PI*r/2)/perimeter);expect(cap,"End-cap drop","small cap drop",0.03);
    auto bridge=slot(5);const double br=M_PI/(8+M_PI);bridge.features[1].dims["shape"]="bridge";bridge.features[1].dims["volume"]="0.1";bridge.features[1].dims["anchor_s"]=number(4*br/perimeter);expect(bridge,"Bridge","AR5 bridge",0.06);
    auto side=slot(3);const double sr=M_PI/(4+M_PI);side.features[1].dims["shape"]="blob";side.features[1].dims.remove("volume");side.features[1].dims["centre"]=number(2*sr)+",0,0";side.features[1].dims["radius"]=number(1.2*sr);
    const auto spanning=expect(side,"Side drop","loop spanning both flats",0.05);u.check(spanning.loops.size()==1&&spanning.loops[0].patches.size()==3,"spanning loop has flat, cap and flat patches");
    auto blob=slot(3);blob.features[1].dims["shape"]="blob";blob.features[1].dims.remove("volume");blob.features[1].dims["radius"]=number(sr/2);const auto free=expect(blob,"Free drop","blob",0.05);u.check(free.loops.isEmpty()&&free.signature=="c1","free drop signature");
    auto end=other(EntityKind::Ellipse);end.features[1].dims["shape"]="drop";end.features[1].dims["volume"]="0.05";expect(end,"End-cap drop","ellipse end drop",0.04);
    auto ellipseSide=end;ellipseSide.features[1].dims["anchor_s"]="0.25";expect(ellipseSide,"Flat drop","ellipse side drop",0.04);
    auto circle=other(EntityKind::Circle);circle.features[1].dims["shape"]="drop";circle.features[1].dims["volume"]="0.05";expect(circle,"Drop","circle tube drop",0.03);
    QStringList errors;auto broken=input(flat,0.05,&errors);if(!errors.isEmpty()||!broken.profile)return;
    const Vec3 centre=broken.vertices[broken.facets[0][0]];
    const QVector<Vec3> star{centre,centre+Vec3{1,0,0},centre+Vec3{0,1,0},centre+Vec3{-1,0,0},centre+Vec3{0,-1,0}};broken.vertices=star;broken.facets={{0,1,2},{0,3,4}};
    const auto bad=classifyInterface(broken);u.check(bad.errors.contains("nonmanifold contact loop")&&bad.cls=="Unclassified","boundary degree four refused");
    u.check(classifyInterface(InterfaceInput{}).errors.contains("missing host profile"),"missing host reported");
}