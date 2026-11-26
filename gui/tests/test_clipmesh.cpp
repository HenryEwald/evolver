#include "unit.h"
#include "fluid/clipmesh.h"
#include "fluid/prismwall.h"
#include "fluid/vecmath.h"
#include <QMap>
#include <QSet>
using namespace Fluid;
namespace {
double area(const SurfaceMesh &m){double a=0;for(const auto &t:m.triangles)a+=norm(cross(m.vertices[t.v[1]].p-m.vertices[t.v[0]].p,m.vertices[t.v[2]].p-m.vertices[t.v[0]].p))/2;return a;}
void audit(Unit &u,const ClipResult &r,double h){
    QMap<QPair<int,int>,QPair<int,int>> edges;double volume=0;bool lengths=true,positive=true;
    for(const auto &t:r.mesh.triangles){const auto a=r.mesh.vertices[t.v[0]].p,b=r.mesh.vertices[t.v[1]].p,c=r.mesh.vertices[t.v[2]].p;
        volume+=dot(a,cross(b,c))/6;positive&=norm(cross(b-a,c-a))>0;
        for(int k=0;k<3;++k){int a=t.v[k],b=t.v[(k+1)%3];auto &e=edges[qMakePair(std::min(a,b),std::max(a,b))];++e.first;e.second+=a<b?1:-1;lengths&=norm(r.mesh.vertices[a].p-r.mesh.vertices[b].p)<=h*(1+1e-12);}}
    for(const auto &loop:r.loops){Vec3 centre;for(int v:loop)centre=centre+r.mesh.vertices[v].p;centre=centre*(1.0/loop.size());
        for(int k=0;k<loop.size();++k){int a=loop[k],b=loop[(k+1)%loop.size()];auto &e=edges[qMakePair(std::min(a,b),std::max(a,b))];++e.first;e.second+=a<b?1:-1;
            volume+=dot(centre,cross(r.mesh.vertices[a].p,r.mesh.vertices[b].p))/6;}}
    bool manifold=true;for(const auto &e:edges)manifold&=e.first==2&&e.second==0;
    u.check(manifold,"contact loops close every boundary with opposite orientation");u.check(positive&&volume>0,"positive free-surface orientation and areas");
    // Snapping can change the original edge lengths by up to 0.1h.
    if(r.loops.isEmpty())u.check(lengths,"primitive edges respect h");
}
}
UNIT_SUITE(clipmesh){
    const double h=0.1;auto sphere=icosphere({},1,h);u.check(!sphere.triangles.isEmpty(),"sphere generated");
    ClipInput plane{sphere,[](const Vec3 &p){return p.z;},[](const Vec3 &){return Vec3{0,0,1};},h};
    auto half=clipToLevelSet(plane);u.check(half.errors.isEmpty(),"hemisphere accepted: "+half.errors.join(';'));u.check(half.loops.size()==1,"one equator loop");
    bool on=true;for(const auto &loop:half.loops)for(int v:loop){const auto p=half.mesh.vertices[v].p;on&=std::abs(p.z)<=1e-12&&std::abs(norm(p)-1)<0.01;}
    u.check(on,"equator lies on plane with unit radius");u.near(area(half.mesh),2*M_PI,0.01*2*M_PI,"hemisphere area within1percent");audit(u,half,h);
    ClipInput inside{sphere,[](const Vec3 &){return 2.;},[](const Vec3 &){return Vec3{};},h};auto whole=clipToLevelSet(inside);
    bool unchanged=whole.mesh.vertices.size()==sphere.vertices.size()&&whole.mesh.triangles.size()==sphere.triangles.size();
    for(int k=0;k<whole.mesh.vertices.size()&&unchanged;++k)unchanged=norm(whole.mesh.vertices[k].p-sphere.vertices[k].p)==0;
    u.check(whole.errors.isEmpty()&&whole.loops.isEmpty()&&unchanged,"entirely inside sphere unchanged");audit(u,whole,h);
    PrismProfile slot;slot.shape=PrismProfile::Shape::Slot;slot.r=2;slot.halfLength=3;
    auto testSlot=[&](Vec3 centre,double radius,int loops){ClipInput input{icosphere(centre,radius,h),[&](const Vec3 &p){return prismValue(slot,p);},[&](const Vec3 &p){return prismNormal(slot,p)*-1;},h};
        auto r=clipToLevelSet(input);u.check(r.errors.isEmpty(),"slot clip accepted (min angle "+QString::number(r.minAngleDegrees)+"): "+r.errors.join(';'));u.check(r.loops.size()==loops,"expected slot loop count");bool exact=true;
        for(const auto &loop:r.loops)for(int v:loop)exact&=std::abs(prismValue(slot,r.mesh.vertices[v].p))<=1e-12;
        u.check(exact,"all slot loop vertices on wall");audit(u,r,h);};
    testSlot({0,2,0},1,1);slot.r=0.5;testSlot({},1,2);
    slot.r=0.4;ClipInput sliver{sphere,[&](const Vec3 &p){return prismValue(slot,p);},[&](const Vec3 &p){return prismNormal(slot,p)*-1;},h};
    const auto rejected=clipToLevelSet(sliver);
    const auto diagnostic=rejected.errors.join(';');
    u.check(rejected.minAngleDegrees<5&&diagnostic.contains("minimum facet angle")&&
            diagnostic.contains("edge length 0.1")&&!diagnostic.contains("grazing angle"),
            "sub5degree cut reports mesh quality separately from tangency");
    plane.primitive=icosphere({0,0,-1},1,h);const auto tangent=clipToLevelSet(plane);
    u.check(tangent.errors.join(';').contains("grazing angle"),"tangent sphere reports grazing error");
    auto cylinder=openCylinder({1,2,3},{2,4,6},0.5,h);u.check(!cylinder.triangles.isEmpty(),"placed cylinder generated");
    bool outward=true,lengths=true;const auto axis=unit(Vec3{1,2,3});for(const auto &t:cylinder.triangles){auto a=cylinder.vertices[t.v[0]].p,b=cylinder.vertices[t.v[1]].p,c=cylinder.vertices[t.v[2]].p;auto q=(a+b+c)*(1.0/3)-Vec3{1,2,3};outward&=dot(cross(b-a,c-a),q-axis*dot(q,axis))>0;
        for(int j=0;j<3;++j)lengths&=norm(cylinder.vertices[t.v[j]].p-cylinder.vertices[t.v[(j+1)%3]].p)<=h*(1+1e-12);}
    u.check(outward&&lengths,"cylinder outward and edges within h");
    u.check(icosphere({},-1,h).triangles.isEmpty()&&openCylinder({},{},1,h).triangles.isEmpty(),"invalid primitives refused");
    plane.h=0;u.check(!clipToLevelSet(plane).errors.isEmpty(),"invalid clip spacing refused");
}
