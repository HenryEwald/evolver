#include "unit.h"
#include "fluid/fluidshape.h"
#include "fluid/interfaceevents.h"
#include "fluid/vecmath.h"
#include <QElapsedTimer>
#include <QSet>
using namespace Fluid;
namespace {
FluidDesign tube(bool circle,bool ellipse=false){
    auto d=FluidDesign::empty();d.gravity.enabled=false;Sketch s;s.id=Authoring::newAuthorId();s.name="Profile";
    auto entity=[&](EntityKind kind,int a,int b,int centre,double radius){SketchEntity item;item.id=int(s.entities.size());item.kind=kind;item.a=a;item.b=b;item.centre=centre;item.radius=radius;s.entities<<item;};
    if(ellipse){s.points={{0,0,0},{1,2,0}};entity(EntityKind::Ellipse,1,-1,0,1);}
    else if(circle){s.points={{0,0,0}};entity(EntityKind::Circle,-1,-1,0,1);}
    else {const double r=M_PI/(4+M_PI),half=2*r;s.points={{0,-half,0},{1,half,0},{2,-half,-r},{3,half,-r},{4,half,r},{5,-half,r}};entity(EntityKind::Line,2,3,-1,0);entity(EntityKind::Arc,3,4,1,r);entity(EntityKind::Line,4,5,-1,0);entity(EntityKind::Arc,5,2,0,r);}
    d.sketches={s};Feature wall;wall.id=Authoring::newAuthorId();wall.name="Tube";wall.kind=FeatureKind::Extrude;wall.role=Role::Wall;wall.sketch=s.id;wall.distance="4";wall.dims={{"tube","inside"},{"extent","infinite"}};
    Feature shape;shape.id=Authoring::newAuthorId();shape.name="Shape";shape.kind=FeatureKind::FluidShape;shape.fluid=d.fluids[1].id;shape.dims={{"host",wall.id},{"shape","plug"},{"volume","2"}};d.features={wall,shape};return d;
}
EventInput input(const FluidDesign &d,double h,QStringList *errors){
    Evaluator e(d);QString why;EventInput in;const auto host=fluidShapeHost(d,d.features[1],&why);if(!host){*errors<<why;return in;}
    const auto mesh=fluidShapeMesh(d,d.features[1],e,h);*errors<<mesh.errors;in.profile=std::make_shared<PrismProfile>(*host);in.loops=mesh.loops;
    for(const auto &v:mesh.mesh.vertices)in.vertices<<v.p;for(const auto &t:mesh.mesh.triangles)if(t.face==0)in.facets<<std::array<int,3>{t.v[0],t.v[1],t.v[2]};return in;
}
// A band on the unit cylinder covering angle span, three cells wide; interior rows sit off the wall.
EventInput band(double span,double spacing,std::shared_ptr<const PrismProfile> profile){
    EventInput in;in.profile=profile;const int columns=int(std::lround(span/spacing)),rows=3;
    auto id=[&](int c,int r){return c*(rows+1)+r;};
    for(int c=0;c<=columns;++c)for(int r=0;r<=rows;++r){const double angle=span*c/columns,radius=r==0||r==rows?1:0.9;in.vertices<<Vec3{radius*std::cos(angle),radius*std::sin(angle),spacing*r};}
    for(int c=0;c<columns;++c)for(int r=0;r<rows;++r){in.facets<<std::array<int,3>{id(c,r),id(c+1,r),id(c+1,r+1)};in.facets<<std::array<int,3>{id(c,r),id(c+1,r+1),id(c,r+1)};}
    QVector<int> loop;for(int c=0;c<=columns;++c)loop<<id(c,0);for(int r=1;r<=rows;++r)loop<<id(columns,r);for(int c=columns-1;c>=0;--c)loop<<id(c,rows);for(int r=rows-1;r>0;--r)loop<<id(0,r);in.loops={loop};return in;
}
}
UNIT_SUITE(interfaceeventsBunching){
    // A graded strip on one sheet: rows shrink toward the contact edge, as bunched contact facets do.
    QStringList errors;auto base=input(tube(true),0.2,&errors);EventInput in;in.profile=base.profile;const int columns=60,rows=25;
    auto id=[&](int c,int r){return c*(rows+1)+r;};
    for(int c=0;c<=columns;++c)for(int r=0;r<=rows;++r){const double angle=0.5*c/columns,depth=0.002*(std::pow(1.2,r)-1);in.vertices<<Vec3{(1-depth)*std::cos(angle),(1-depth)*std::sin(angle),depth*0.5};}
    for(int c=0;c<columns;++c)for(int r=0;r<rows;++r){in.facets<<std::array<int,3>{id(c,r),id(c+1,r),id(c+1,r+1)};in.facets<<std::array<int,3>{id(c,r),id(c+1,r+1),id(c,r+1)};}
    QVector<int> contact;for(int c=0;c<=columns;++c)contact<<id(c,0);in.loops={contact};
    const auto flat=detectEvents(in);u.check(!flat.events.contains("self_proximity"),"graded facets on one sheet are not self proximity");u.check(!flat.events.contains("wall_touch"),"free vertices beside their contact line are not wall touch");
    auto bunched=in;bunched.loops[0].clear();for(int c=0;c<=columns;++c)bunched.loops[0]<<id(c,0);for(int k=0;k<=columns;++k)bunched.vertices[id(k,0)]=bunched.vertices[id(0,0)]+Vec3{0,0,1e-5*k};u.check(!detectEvents(bunched).events.contains("loop_proximity"),"bunched contact edges are not a wrapped loop");
    // A second sheet joined only far along the surface still counts.
    const int offset=int(in.vertices.size());const double gap=0.1*flat.meanEdge;auto twin=in;for(int k=0;k<offset;++k){auto p=in.vertices[k];p.z+=gap;twin.vertices<<p;}
    for(const auto &t:in.facets)twin.facets<<std::array<int,3>{t[0]+offset,t[1]+offset,t[2]+offset};
    u.check(detectEvents(twin).events.contains("self_proximity"),"separate sheet closer than 0.5h stays self proximity");
}
UNIT_SUITE(interfaceevents){
    QStringList errors;auto plug=input(tube(false),0.1,&errors);u.check(errors.isEmpty()&&plug.profile,"plug fixture: "+errors.join(';'));if(!errors.isEmpty()||!plug.profile)return;
    const auto calm=detectEvents(plug);u.check(calm.events.isEmpty(),"moderate plug has no event: "+calm.events.join(',')+QString(" wall %1 self %2 loop %3").arg(calm.minWallRatio).arg(calm.minSelfRatio).arg(calm.minLoopRatio));
    const Vec3 axis=plug.profile->a;double top=-INFINITY,low=INFINITY;for(const auto &p:plug.vertices){top=std::max(top,dot(axis,p));low=std::min(low,dot(axis,p));}
    auto closed=plug;for(auto &p:closed.vertices)if(dot(axis,p)>(top+low)/2)p=p-axis*(top-low-0.3*calm.meanEdge);
    u.check(detectEvents(closed).events.contains("self_proximity"),"disks 0.3h apart report self_proximity");
    auto sleeve=tube(false);sleeve.features[1].dims["shape"]="sleeve";sleeve.features[1].dims["volume"]="0.6";errors.clear();auto band0=input(sleeve,0.1,&errors);u.check(errors.isEmpty()&&band0.profile,"sleeve fixture: "+errors.join(';'));
    if(errors.isEmpty()&&band0.profile){const auto base=detectEvents(band0);top=-INFINITY;low=INFINITY;for(const auto &p:band0.vertices){top=std::max(top,dot(axis,p));low=std::min(low,dot(axis,p));}const double middle=(top+low)/2,width=0.3*base.meanEdge;for(auto &p:band0.vertices){const double w=dot(axis,p);p=p+axis*(middle+(w-middle)*width/(top-low)-w);}u.check(detectEvents(band0).events.contains("loop_proximity"),"sleeve band shrunk to 0.3h reports loop_proximity");}
    auto flat=tube(false);const double r=M_PI/(4+M_PI),half=2*r;flat.features[1].dims["shape"]="drop";flat.features[1].dims["volume"]="0.1";flat.features[1].dims["anchor_s"]=QString::number(half/(2*M_PI),'g',17);errors.clear();auto drop=input(flat,0.05,&errors);u.check(errors.isEmpty()&&drop.profile,"drop fixture: "+errors.join(';'));
    if(errors.isEmpty()&&drop.profile){const auto base=detectEvents(drop);u.check(!base.events.contains("wall_touch"),"seed drop keeps off the opposite flat");QSet<int> loop;for(const auto &l:drop.loops)for(int v:l)loop.insert(v);int peak=-1;double highest=-INFINITY;for(int v=0;v<drop.vertices.size();++v)if(!loop.contains(v)&&drop.vertices[v].y>highest){highest=drop.vertices[v].y;peak=v;}drop.vertices[peak].y=r-0.1*base.meanEdge;u.check(detectEvents(drop).events.contains("wall_touch"),"drop top 0.1h from opposite flat reports wall_touch");}
    auto host=input(tube(true),0.1,&errors).profile;
    if(host){const double spacing=0.1;auto probe=band(2*M_PI-1,spacing,host);const double h=detectEvents(probe).meanEdge;
        auto wrapped=band(2*M_PI-0.3*h,spacing,host);u.check(detectEvents(wrapped).events.contains("loop_proximity"),"loop ends 0.3h apart report loop_proximity");
        auto open=band(2*M_PI-2*h,spacing,host);u.check(!detectEvents(open).events.contains("loop_proximity"),"loop ends 2h apart do not");}
    auto ellipse=tube(false,true);ellipse.features[1].dims["shape"]="drop";ellipse.features[1].dims["volume"]="0.05";errors.clear();auto end=input(ellipse,0.04,&errors);u.check(errors.isEmpty()&&end.profile,"end drop fixture: "+errors.join(';'));
    if(errors.isEmpty()&&end.profile){end.mirrorNormal=Vec3{1,0,0};const auto base=detectEvents(end);u.check(!base.events.contains("mirror_touch"),"end drop stays off the mirror");double reach=INFINITY;for(const auto &p:end.vertices)reach=std::min(reach,p.x);
        auto moved=end;for(auto &p:moved.vertices)p.x-=reach-0.3*base.meanEdge;u.check(detectEvents(moved).events.contains("mirror_touch"),"vertices moved to x=0.3h report mirror_touch");
        for(auto &p:moved.vertices)p.x-=0.3*base.meanEdge+0.01;u.check(detectEvents(moved).events.contains("mirror_touch"),"vertices past the plane report mirror_touch");auto flipped=end;flipped.mirrorNormal=Vec3{-1,0,0};u.check(!detectEvents(flipped).events.contains("mirror_touch"),"normal sign does not matter");}
    EventInput sphere;sphere.profile=host;const int rings=100,sectors=100;for(int i=1;i<rings;++i)for(int j=0;j<sectors;++j){const double t=M_PI*i/rings,f=2*M_PI*j/sectors;sphere.vertices<<Vec3{0.8*std::sin(t)*std::cos(f),0.8*std::sin(t)*std::sin(f),0.8*std::cos(t)};}
    for(int i=0;i+2<rings;++i)for(int j=0;j<sectors;++j){const int a=i*sectors+j,b=i*sectors+(j+1)%sectors,c=a+sectors,e=b+sectors;sphere.facets<<std::array<int,3>{a,b,e};sphere.facets<<std::array<int,3>{a,e,c};}
    QElapsedTimer timer;timer.start();const auto quick=detectEvents(sphere);const auto elapsed=timer.elapsed();u.check(quick.meanEdge>0,"large mesh completes");if(elapsed>=300)qWarning("interfaceevents: %d facets took %lld ms",int(sphere.facets.size()),qlonglong(elapsed));
}
UNIT_SUITE(interfaceeventsCrossings){
    QStringList errors;auto base=input(tube(true),0.2,&errors);EventInput in;in.profile=base.profile;in.proximityFactor=0.1;in.facets={{{0,1,2}},{{3,4,5}}};
    in.vertices={{-2,-2,0},{2,-2,0},{0,2,0},{-0.5,0,-1},{0.5,0,-1},{0,0,1}};
    for(double scale:{1e-6,1.0,1e6}){auto moved=in;for(auto &p:moved.vertices)p=Vec3{p.z,p.x,p.y}*scale;const auto r=detectEvents(moved);
        u.check(r.minSelfRatio==0&&r.events.contains("self_proximity"),"transverse sheets intersect after rotation/scaling "+QString::number(scale));}
    auto far=in;for(int i=3;i<6;++i)far.vertices[i].z+=10;u.check(!detectEvents(far).events.contains("self_proximity"),"separated sheets remain clear");
    in.vertices={{-2,-1,0},{2,-1,0},{0,2,0},{-2,1,0},{2,1,0},{0,-2,0}};
    u.check(detectEvents(in).minSelfRatio==0,"coplanar crossing edges intersect without a contained vertex");
    in.vertices={{-2,0,0},{2,0,0},{-3,-0.1,0},{0,-2,0.02},{0,2,0.02},{0.1,2,0.02}};
    const auto near=detectEvents(in);u.near(near.minSelfRatio*near.meanEdge,0.02,1e-12,"edge interiors give the actual separated-sheet gap");u.check(near.events.contains("self_proximity"),"close edge interiors trigger self proximity");
    // Task47 engine run 20261104-005710-1, facet rows 18 and 1042.
    in.vertices={{0.30090830751283498,0.077762485096598152,-0.0071767955947990162},
        {0.31103814188138074,0.034728304148118484,-0.0077588979051177818},
        {0.22797791573286552,0.038844714870135202,0.012207154928846178},
        {0.30091383827995039,0.077764267758339528,0.0071791890119343752},
        {0.22798159762613332,0.038845498963189402,-0.012205665098834147},
        {0.31104519672963349,0.034733953183637936,0.0077615984843886626}};
    const auto engine=detectEvents(in);u.check(engine.minSelfRatio==0&&engine.events.contains("self_proximity"),"actual interpenetrating plug facets trigger self proximity");
}
