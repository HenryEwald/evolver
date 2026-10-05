#include "unit.h"
#include "fluid/mesher.h"
#include "fluid/vecmath.h"
using namespace Fluid;
UNIT_SUITE(fluidMesher) {
    FluidDesign d=FluidDesign::empty();d.units.length="m";Feature f;f.id=Authoring::newAuthorId();f.name="mesh";f.dims={{"width","1"},{"depth","1"},{"height","1"}};
    auto test=[&](double h){d.features={f};QStringList errors;auto solids=evaluate(d,&errors);QVector<int> faces;for(int i=0;i<solids[0].faces.size();++i)faces.append(i);MeshDiagnostics md;auto m=meshFaces(solids[0],faces,h,&md);u.check(md.errors.isEmpty(),"valid mesh settings");
        QMap<QPair<int,int>,int> edges;for(const auto &t:m.triangles)for(int i=0;i<3;++i){int a=t.v[i],b=t.v[(i+1)%3];edges[qMakePair(qMin(a,b),qMax(a,b))]++;}
        bool manifold=true,shortEdges=true;for(auto i=edges.cbegin();i!=edges.cend();++i){manifold&=i.value()==2;shortEdges&=norm(m.vertices[i.key().first].p-m.vertices[i.key().second].p)<=h*(1+1e-9);}
        u.check(manifold,"every closed edge belongs to two triangles");u.check(shortEdges,"every edge respects target length");u.check(m.vertices.size()-edges.size()+m.triangles.size()==2,"Euler characteristic 2");return m;};
    const auto cube=test(0.2);bool shared=false;for(const auto &v:cube.vertices)shared|=v.faces.size()>1;u.check(shared,"cube boundaries share vertex indices");
    bool quality=true;for(const auto &t:cube.triangles){const auto a=cube.vertices[t.v[0]].p,b=cube.vertices[t.v[1]].p,c=cube.vertices[t.v[2]].p;
        const double longest=qMax(norm(b-a),qMax(norm(c-b),norm(a-c)));quality&=norm(cross(b-a,c-a))/(longest*longest)>=0.25;}
    u.check(quality,"rectangular faces avoid sliver triangles");
    f.kind=FeatureKind::Sphere;f.dims={{"radius","1"}};const auto sphere=test(0.3);bool radial=true;for(const auto &v:sphere.vertices)radial&=std::fabs(norm(v.p)-1)<1e-12;u.check(radial,"sphere vertices exactly on sphere");
    f.kind=FeatureKind::SphericalCap;f.dims={{"base_radius","1"},{"height","1"}};const auto cap=test(0.3);bool baseShared=true;for(const auto &v:cap.vertices)if(std::fabs(v.p.z)<1e-12&&norm(v.p)>0.99)baseShared&=v.faces.size()==2;u.check(baseShared,"cap and disk share base circle");
    f.kind=FeatureKind::Cylinder;f.dims={{"radius","1"},{"height","2"}};test(0.3);
    f.kind=FeatureKind::Box;f.dims={{"width","1"},{"depth","1"},{"height","1"}};d.features={f};QStringList errors;auto solid=evaluate(d,&errors)[0];MeshDiagnostics md;
    meshFaces(solid,{0,1,2,3,4,5},2,&md);u.check(md.errors.join(" ").contains("target edge length too large"),"mesh size diagnostics");
    meshFaces(solid,{0,1,2,3,4,5},1e-4,&md);u.check(md.errors.join(" ").contains("200000"),"facet estimate limit");
}
