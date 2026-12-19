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
UNIT_SUITE(fluidshapeEllipseDrops){
    // AR2 ellipse of perimeter 2pi: the curved end cuts a hemisphere well below its nominal volume.
    auto d=design(true);const double b=M_PI/(4*std::comp_ellint_2(std::sqrt(0.75)));auto &s=d.sketches[0];s.points={{0,0,0},{1,2*b,0}};s.entities[0].kind=EntityKind::Ellipse;s.entities[0].a=1;s.entities[0].radius=b;s.entities[0].centre=0;
    d.features[1].dims["shape"]="drop";
    auto seed=[&](double volume,const QString &anchor,double h){d.features[1].dims["volume"]=QString::number(volume);d.features[1].dims["anchor_s"]=anchor;Evaluator e(d);return fluidShapeMesh(d,d.features[1],e,h);};
    const auto end=seed(0.2,"0",0.1);u.check(end.errors.isEmpty(),"end drop reaches its volume on the curved end: "+end.errors.join(';'));u.near(end.seedVolume,0.2,0.004,"end drop seed volume within2percent");
    // At r = b the clipped sphere holds about 0.39 here, so 0.3 fits although the secant overshoots b.
    const auto overshoot=seed(0.3,"0",0.1);u.check(overshoot.errors.isEmpty(),"end drop that the secant overshoots seeds at the inradius cap: "+overshoot.errors.join(';'));u.near(overshoot.seedVolume,0.3,0.006,"overshot end drop seed volume within2percent");
    u.check(seed(0.45,"0",0.1).errors==QStringList{"too big for a drop here: use Plug or Blob"},"CC-6 inradius cap still refuses an end drop that does not fit at r = b");
    const auto side=seed(0.3,"0.25",0.1);u.check(side.errors.isEmpty(),"side drop seeds: "+side.errors.join(';'));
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
    for(const auto &test:QVector<QPair<QString,QString>>{{"volume_mode","normalized"},{"shape","unknown"},{"volume","-1"},{"anchor_s","2"}}){bad=shape;bad.dims[test.first]=test.second;const auto refused=fluidShapeMesh(d,bad,e,0.1);u.check(!refused.errors.isEmpty(),"refuse unavailable or invalid "+test.first);}
    bad=shape;bad.dims["shape"]="unknown";u.check(fluidShapeMesh(d,bad,e,0.1).errors.contains("unknown starting shape is not available yet"),"unavailable starting shape message");
    bad=shape;bad.dims["volume_mode"]="normalized";u.check(fluidShapeMesh(d,bad,e,0.1).errors.contains("normalized volumes need report scales"),"normalized volume waits for report scales");
    {auto scaled=d;scaled.reportScales={"0.5",""};const Evaluator se(scaled);auto normalized=shape;normalized.dims["volume_mode"]="normalized";
     normalized.dims["volume"]=QString::number(e.value(shape.dims.value("volume"),&why).value_or(NAN)/0.125,'g',17);
     const auto plug=fluidShapeMesh(scaled,normalized,se,0.1);u.check(plug.errors.isEmpty(),"normalized plug accepted: "+plug.errors.join(';'));
     u.near(plug.seedVolume,mesh.seedVolume,mesh.seedVolume*1e-9,"normalized plug volume equals V* L_ref^3");}
    u.check(!fluidShapeMesh(d,shape,e,0).errors.isEmpty(),"refuse zero mesh length");
    auto circle=design(true);Evaluator ce(circle);const auto cp=fluidShapeHost(circle,circle.features[1],&why);const auto cm=fluidShapeMesh(circle,circle.features[1],ce,0.1);u.check(cp&&cm.errors.isEmpty(),"circle control meshes");if(cp&&cm.errors.isEmpty()){double area=0;const auto &loop=cm.loops[0];for(int i=0;i<loop.size();++i){auto a=cm.mesh.vertices[loop[i]].p,b=cm.mesh.vertices[loop[(i+1)%loop.size()]].p;area+=(a.x*b.y-a.y*b.x)/2;}u.near(cm.seedVolume,area*2/prismArea(*cp),cm.seedVolume*1e-9,"circle retains exact polygon-volume gate");}
    auto placed=design(true);placed.units.system="si";placed.units.length="mm";placed.features[0].origin={"3","-2","1"};placed.features[0].rotationAxis={"1","2","0"};placed.features[0].rotationDegrees="37";placed.features[1].dims["anchor_w"]="0.2";Evaluator pe(placed);const auto pp=fluidShapeHost(placed,placed.features[1],&why);const auto pm=fluidShapeMesh(placed,placed.features[1],pe,1e-4);u.check(pp&&pm.errors.isEmpty(),"SI translated/rotated host meshes");if(pp&&pm.errors.isEmpty()){double error=0;for(const auto &loop:pm.loops)for(int i:loop)error=std::max(error,std::fabs(prismValue(*pp,pm.mesh.vertices[i].p)));u.near(error,0,1e-12,"placed SI contact vertices on host");u.near(pm.seedVolume,2e-9,2e-12,"volume inputs convert design units to SI");}
    const auto output=qEnvironmentVariable("EVOLVER_FLUIDSHAPE_FIXTURE");if(!output.isEmpty()){QJsonArray vertices,triangles,loops;for(const auto &v:mesh.mesh.vertices)vertices<<QJsonArray{v.p.x,v.p.y,v.p.z};for(const auto &t:mesh.mesh.triangles)triangles<<QJsonArray{t.v[0],t.v[1],t.v[2]};for(const auto &loop:mesh.loops){QJsonArray ids;for(int i:loop)ids<<i;loops<<ids;}QFile file(output);const auto bytes=QJsonDocument(QJsonObject{{"vertices",vertices},{"triangles",triangles},{"loops",loops},{"seed_volume",mesh.seedVolume},{"target_volume",2},{"radius",p->r},{"half_length",p->halfLength}}).toJson();u.check(file.open(QIODevice::WriteOnly)&&file.write(bytes)==bytes.size(),"export actual mesh for fresh native CLI");}
    // AR3 stadium, perimeter2pi. Retain the CC-6 radius refusal even where
    // the original Task15 fixture asks for an impossible drop volume.
    auto seeds=design();const double radius=M_PI/(4+M_PI),half=2*radius;
    seeds.sketches[0].points={{0,-half,0},{1,half,0},{2,-half,-radius},{3,half,-radius},{4,half,radius},{5,-half,radius}};
    seeds.sketches[0].entities[1].radius=radius;seeds.sketches[0].entities[3].radius=radius;
    seeds.features[1].dims["shape"]="drop";
    auto checkDrop=[&](double volume,double fraction,bool flat){
        seeds.features[1].dims["volume"]=QString::number(volume,'g',17);seeds.features[1].dims["anchor_s"]=QString::number(fraction,'g',17);Evaluator de(seeds);
        auto drop=fluidShapeMesh(seeds,seeds.features[1],de,0.05);auto host=fluidShapeHost(seeds,seeds.features[1],&why);bool patches=host.has_value(),owners=true;
        if(host)for(const auto &loop:drop.loops)for(int v:loop){const auto patch=host->patchNames[prismPatch(*host,drop.mesh.vertices[v].p)];patches&=flat?patch=="flat -v":patch=="cap +u"||patch=="flat -v"||patch=="flat +v";owners&=drop.mesh.vertices[v].faces==QVector<int>{0,1};}
        u.check(drop.errors.isEmpty()&&drop.loops.size()==1&&patches&&owners,QString(flat?"flat":"cap")+" drop contact: "+drop.errors.join(';'));
        if(drop.errors.isEmpty())u.near(drop.seedVolume,volume,0.02*volume,"slot drop volume within2percent");};
    checkDrop(0.1,half/(2*M_PI),true);checkDrop(0.05,(2*half+M_PI*radius/2)/(2*M_PI),false);
    for(const auto &v:{"0.2","0.5","100"}){seeds.features[1].dims["volume"]=v;Evaluator se(seeds);auto r=fluidShapeMesh(seeds,seeds.features[1],se,0.05);u.check(r.errors.join(';').contains("too big for a drop here: use Plug or Blob"),QString("oversized slot drop refused V=")+v);}
    seeds.features[1].dims["shape"]="blob";seeds.features[1].dims.remove("volume");seeds.features[1].dims["radius"]=QString::number(radius/2,'g',17);
    Evaluator be(seeds);auto blob=fluidShapeMesh(seeds,seeds.features[1],be,0.05);
    u.check(blob.errors.isEmpty()&&blob.loops.isEmpty()&&blob.seedVolume>0,"interior blob is a free sphere: "+blob.errors.join(';'));
    auto bs=fluidShapeSolid(seeds,seeds.features[1],be,nullptr);u.check(bs&&bs->faces.size()==1,"free blob has no contact face without explicit target volume");
    auto metric=seeds;metric.units.system="si";metric.units.length="mm";metric.mesh.targetLength="0.05";Evaluator me(metric);auto mm=fluidShapeMesh(metric,metric.features[1],me,0.00005);
    u.check(mm.errors.isEmpty()&&mm.loops.isEmpty(),"millimetre blob meshes in SI: "+mm.errors.join(';'));
    u.near(mm.seedVolume,blob.seedVolume*1e-9,blob.seedVolume*1e-18,"blob radius and generated volume scale from mm to SI");
    seeds.features[1].dims["centre"]="10,0,0";Evaluator oe(seeds);auto outside=fluidShapeMesh(seeds,seeds.features[1],oe,0.05);u.check(outside.errors.contains("Starting shape is outside the wall"),"outside blob refused");
    seeds.features[1].dims["centre"]=QString::number(half,'g',17)+",0,0";seeds.features[1].dims["radius"]=QString::number(1.2*radius,'g',17);Evaluator sideEvaluator(seeds);
    auto side=fluidShapeMesh(seeds,seeds.features[1],sideEvaluator,0.05);auto sideHost=fluidShapeHost(seeds,seeds.features[1],&why);QSet<QString> patches;bool owners=true;
    if(sideHost)for(const auto &loop:side.loops)for(int v:loop){patches.insert(sideHost->patchNames[prismPatch(*sideHost,side.mesh.vertices[v].p)]);owners&=side.mesh.vertices[v].faces==QVector<int>{0,1};}
    u.check(side.errors.isEmpty()&&side.loops.size()==1,"side blob has one contact loop: "+side.errors.join(';'));
    u.check(patches.contains("flat +v")&&patches.contains("flat -v")&&patches.contains("cap +u")&&owners,"side blob spans both flats and cap with contact ownership");
    auto ellipse=design();ellipse.sketches[0].points={{0,0,0},{1,2,0}};SketchEntity entity;entity.id=0;entity.kind=EntityKind::Ellipse;entity.centre=0;entity.a=1;entity.radius=1;ellipse.sketches[0].entities={entity};
    ellipse.features[1].dims["shape"]="drop";ellipse.features[1].dims["volume"]="0.2";Evaluator ee(ellipse);auto end=fluidShapeMesh(ellipse,ellipse.features[1],ee,0.05);auto ep=fluidShapeHost(ellipse,ellipse.features[1],&why);bool endPatch=ep.has_value();
    if(ep)for(const auto &loop:end.loops)for(int v:loop)endPatch&=ep->patchNames[prismPatch(*ep,end.mesh.vertices[v].p)]=="end +u";
    u.check(end.errors.isEmpty()&&end.loops.size()==1&&endPatch,"default ellipse drop anchors at major-axis end: "+end.errors.join(';'));
    if(end.errors.isEmpty())u.near(end.seedVolume,0.2,0.004,"ellipse drop volume within2percent");
    // FIX-072: a wall-side blob placed as a click places it (a quarter radius
    // inside the wall) must mesh wherever the click lands, not only at one
    // calibrated pixel. AR 2 ellipse, radius 0.4, edge length 0.25 as in the
    // channel-authoring route; the 5 degree quality threshold is unchanged.
    if(ep){int refused=0,tried=0;QString first;const double w=ep->infinite?1.2:(ep->w0+ep->w1)/2;
        for(int i=0;i<180;++i){const double s=(i+0.37)/180;
            const Vec3 wall=prismPoint(*ep,s,w),axis=ep->c+ep->a*w;const Vec3 inward=(axis-wall)*(1/norm(axis-wall));const Vec3 c=wall+inward*0.1;
            auto b=ellipse;b.features[1].dims.remove("volume");b.features[1].dims["shape"]="blob";b.features[1].dims["radius"]="0.4";
            b.features[1].dims["centre"]=QString::number(c.x,'g',17)+","+QString::number(c.y,'g',17)+","+QString::number(c.z,'g',17);
            Evaluator be2(b);const auto r=fluidShapeMesh(b,b.features[1],be2,0.25);++tried;
            if(!r.errors.isEmpty()||r.loops.size()!=1||!(r.seedVolume>0)){++refused;if(first.isEmpty())first=QString("s %1: ").arg(s)+r.errors.join(';');}}
        u.check(refused==0,QString("wall-side ellipse blobs mesh at every click position (%1 of %2 refused; first %3)").arg(refused).arg(tried).arg(first));}
    auto bridgeCase=[&](double half,double r,bool flat){auto b=design();b.sketches[0].points={{0,-half,0},{1,half,0},{2,-half,-r},{3,half,-r},{4,half,r},{5,-half,r}};b.sketches[0].entities[1].radius=r;b.sketches[0].entities[3].radius=r;
        auto &f=b.features[1];f.dims["shape"]="bridge";f.dims["volume"]="0.1";const double perimeter=4*half+2*M_PI*r;f.dims["anchor_s"]=QString::number((flat?half:2*half+M_PI*r/2)/perimeter,'g',17);
        Evaluator e(b);auto host=fluidShapeHost(b,f,&why);auto bridge=fluidShapeMesh(b,f,e,0.05);
        u.check(bridge.errors.isEmpty()&&bridge.loops.size()==2,QString(flat?"AR5 flat":"AR1.1 cap")+" bridge touches opposite walls: "+bridge.errors.join(';'));
        if(bridge.errors.isEmpty()){u.near(bridge.seedVolume,0.1,0.002,"bridge volume within2percent");QSet<QString> patches;bool owners=true;
            if(host)for(const auto &loop:bridge.loops)for(int v:loop){patches.insert(host->patchNames[prismPatch(*host,bridge.mesh.vertices[v].p)]);owners&=bridge.mesh.vertices[v].faces==QVector<int>{0,1};}
            u.check(owners&&(!flat||(patches==QSet<QString>{"flat -v","flat +v"})),"bridge loops and contact owners on expected patches");}};
    bridgeCase(4,1,true);bridgeCase(0.1,1,false);
    auto sleeve=design(true);sleeve.features[1].dims["shape"]="sleeve";sleeve.features[1].dims["volume"]="3";Evaluator sle(sleeve);const auto sm=fluidShapeMesh(sleeve,sleeve.features[1],sle,0.1);
    u.check(sm.errors.isEmpty()&&sm.loops.size()==2,"circle sleeve has two loops: "+sm.errors.join(';'));
    if(sm.errors.isEmpty()){u.near(sm.seedVolume,3,0.003,"sleeve volume matches pi(1-0.85^2)length within1e-3");bool winding=true,owners=true;
        for(const auto &loop:sm.loops){double angle=0;for(int k=0;k<loop.size();++k){auto a=sm.mesh.vertices[loop[k]].p,b=sm.mesh.vertices[loop[(k+1)%loop.size()]].p;angle+=std::atan2(a.x*b.y-a.y*b.x,a.x*b.x+a.y*b.y);owners&=sm.mesh.vertices[loop[k]].faces.contains(3);}winding&=std::abs(std::abs(angle)-2*M_PI)<1e-10;}
        u.check(winding&&owners,"both sleeve loops wind axis and own contact face3");auto solid=fluidShapeSolid(sleeve,sleeve.features[1],sle,nullptr);u.check(solid&&solid->faces.size()==4&&solid->faces[0].surface.type==SurfaceType::Plane&&solid->faces[1].surface.type==SurfaceType::Plane&&solid->faces[2].patch&&solid->faces[3].surface.type==SurfaceType::Prism,"sleeve has plane annuli, inner patch and prism band");
        QMap<QPair<int,int>,QPair<int,int>> uses;bool inward=true;
        for(const auto &t:sm.mesh.triangles){for(int k=0;k<3;++k){int a=t.v[k],b=t.v[(k+1)%3];auto &use=uses[qMakePair(std::min(a,b),std::max(a,b))];++use.first;use.second+=a<b?1:-1;}
            if(t.face==2){const auto a=sm.mesh.vertices[t.v[0]].p,b=sm.mesh.vertices[t.v[1]].p,c=sm.mesh.vertices[t.v[2]].p;const auto mid=(a+b+c)*(1.0/3);inward&=dot(cross(b-a,c-a),Vec3{mid.x,mid.y,0})<0;}}
        for(const auto &loop:sm.loops)for(int k=0;k<loop.size();++k){int a=loop[k],b=loop[(k+1)%loop.size()];auto &use=uses[qMakePair(std::min(a,b),std::max(a,b))];++use.first;use.second+=a<b?1:-1;}
        bool closed=true;for(const auto &use:uses)closed&=use.first==2&&use.second==0;u.check(closed&&inward,"sleeve free faces weld with oriented contact boundary and inward inner surface");}
    // Sleeve card: earcut on the end annuli clipped ears of three wall vertices; the
    // structured strips leave every free triangle with at most two wall vertices.
    for(double h:{0.1,0.05}){const auto s=fluidShapeMesh(sleeve,sleeve.features[1],sle,h);int onWall=0;
        for(const auto &t:s.mesh.triangles){int n=0;for(int v:t.v)n+=s.mesh.vertices[v].faces.contains(3);onWall+=n==3;}
        u.check(s.errors.isEmpty()&&onWall==0,QString("sleeve seed has no free triangle on the wall at h=%1 (%2)").arg(h).arg(onWall));
        if(s.errors.isEmpty())u.near(s.seedVolume,3,0.003,QString("structured sleeve volume within1e-3 at h=%1").arg(h));}
    seeds.features[1].dims["shape"]="sleeve";seeds.features[1].dims["volume"]="3";seeds.features[1].dims["thickness"]="1";Evaluator thick(seeds);u.check(fluidShapeMesh(seeds,seeds.features[1],thick,0.05).errors.contains("the sleeve is too thick for this profile"),"over-thick slot sleeve refused");
}
