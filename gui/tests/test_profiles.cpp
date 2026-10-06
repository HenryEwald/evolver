#include "unit.h"
#include "fluid/profiles.h"
#include "fluid/geometry.h"
#include "fluid/mesher.h"
#include "fluid/vecmath.h"
using namespace Fluid;
static Sketch profileRectangle(double a,double b,double c,double d){
    Sketch s;s.id=Authoring::newAuthorId();s.points={{0,a,b},{1,c,b},{2,c,d},{3,a,d}};
    for(int i=0;i<4;++i)s.entities.append({i,EntityKind::Line,i,(i+1)%4});return s;
}
UNIT_SUITE(sketchSweepMeshes){
    auto d=FluidDesign::empty();d.gravity.enabled=false;d.mesh.targetLength="0.1";auto s=profileRectangle(1,0,2,1);
    s.points.append({4,0,0});s.points.append({5,0,2});s.entities.append({4,EntityKind::Line,4,5,-1,0,true});d.sketches={s};
    Feature f;f.id=Authoring::newAuthorId();f.name="Sweep";f.sketch=s.id;f.axisEntity=4;f.kind=FeatureKind::Revolve;f.fluid=d.fluids[1].id;d.features={f};
    auto checkMesh=[&](QString name){QStringList errors;auto solids=evaluate(d,&errors);u.check(errors.isEmpty()&&!solids.isEmpty(),name+" geometry: "+errors.join(';'));if(solids.isEmpty())return;
        QVector<int> faces;for(int i=0;i<solids[0].faces.size();++i)faces.append(i);MeshDiagnostics md;auto m=meshFaces(solids[0],faces,0.0001,&md);u.check(md.errors.isEmpty()&&!m.triangles.isEmpty(),name+" mesh: "+md.errors.join(';'));QMap<QPair<int,int>,int> counts;double volume=0;
        for(auto t:m.triangles){volume+=dot(m.vertices[t.v[0]].p,cross(m.vertices[t.v[1]].p,m.vertices[t.v[2]].p))/6;for(int j=0;j<3;++j){int a=t.v[j],b=t.v[(j+1)%3];counts[qMakePair(qMin(a,b),qMax(a,b))]++;}}
        bool closed=true;int leaks=0;for(int count:counts)if(count!=2){closed=false;++leaks;}u.check(closed,name+QString(" watertight (%1 leaks)").arg(leaks));u.near(volume,solids[0].volume,solids[0].volume*0.005,name+" signed volume");};
    d.features[0].revolveDegrees="180";checkMesh("partial ring");
    d.features[0].kind=FeatureKind::Extrude;d.features[0].distance="2";d.sketches[0]=profileRectangle(0,0,2,2);d.sketches[0].id=s.id;d.sketches[0].points.append({4,1,1});d.sketches[0].entities.append({4,EntityKind::Circle,-1,-1,4,0.3});checkMesh("extrude hole");
    d.sketches[0].points={{0,0,0},{1,1,0},{2,0,1},{3,0,2}};d.sketches[0].entities={{0,EntityKind::Line,0,1},{1,EntityKind::Arc,1,2,0,1},{2,EntityKind::Line,2,0},{4,EntityKind::Line,0,3,-1,0,true}};
    d.features[0].kind=FeatureKind::Revolve;d.features[0].revolveDegrees="360";checkMesh("sphere fan");
    d.sketches[0].points={{0,2,0},{1,0,0},{2,0,2}};d.sketches[0].entities={{0,EntityKind::Circle,-1,-1,0,0.5},{4,EntityKind::Line,1,2,-1,0,true}};
    checkMesh("torus");
    d.sketches[0]=profileRectangle(0,0,1,1);d.sketches[0].id=s.id;d.sketches[0].points[2].x=2;d.sketches[0].points.append({4,0,2});d.sketches[0].entities.append({4,EntityKind::Line,0,4,-1,0,true});checkMesh("cone");
}
UNIT_SUITE(sketchProfiles){
    auto s=profileRectangle(0,0,2,1);s.points.append({4,1,0.5});s.entities.append({4,EntityKind::Circle,-1,-1,4,0.2});QStringList errors;
    auto p=profiles(s,&errors);u.check(errors.isEmpty()&&p.size()==1&&p[0].holes.size()==1,"rectangle with circular hole");
    auto crossing=profileRectangle(0,0,2,2);std::swap(crossing.points[2].x,crossing.points[3].x);
    u.check(profiles(crossing,&errors).isEmpty()&&errors.join(' ').contains("profile crosses itself"),"figure eight refused");
    auto d=FluidDesign::empty();d.gravity.enabled=false;d.sketches={profileRectangle(0,0,2,1)};
    Feature f;f.id=Authoring::newAuthorId();f.name="Sweep";f.sketch=d.sketches[0].id;f.kind=FeatureKind::Extrude;f.distance="3";f.fluid=d.fluids[1].id;d.features={f};
    auto solids=evaluate(d,&errors);u.check(errors.isEmpty()&&solids.size()==1,"extrude evaluates: "+errors.join(';'));
    if(!solids.isEmpty()){u.near(solids[0].volume,6e-9,1e-22,"extrude volume six");u.check(solids[0].faces.size()==6&&std::all_of(solids[0].faces.cbegin(),solids[0].faces.cend(),[](auto f){return f.surface.type==SurfaceType::Plane;}),"six planes");}
    d.sketches={profileRectangle(1,0,2,1)};d.sketches[0].points.append({4,0,0});d.sketches[0].points.append({5,0,1});d.sketches[0].entities.append({4,EntityKind::Line,4,5,-1,0,true});
    d.features[0].kind=FeatureKind::Revolve;d.features[0].sketch=d.sketches[0].id;d.features[0].axisEntity=4;
    solids=evaluate(d,&errors);u.check(errors.isEmpty()&&solids.size()==1,"ring evaluates: "+errors.join(';'));
    if(!solids.isEmpty()){u.near(solids[0].volume,3*M_PI*1e-9,1e-22,"ring volume");int planes=0,cylinders=0;for(auto f:solids[0].faces){planes+=f.surface.type==SurfaceType::Plane;cylinders+=f.surface.type==SurfaceType::Cylinder;}u.check(planes==2&&cylinders==2,"ring two cylinders two planes");
        MeshDiagnostics md;auto m=meshFaces(solids[0],{0,1,2,3},0.0002,&md);u.check(md.errors.isEmpty()&&!m.triangles.isEmpty(),"ring mesh");double v=0;for(auto t:m.triangles)v+=dot(m.vertices[t.v[0]].p,cross(m.vertices[t.v[1]].p,m.vertices[t.v[2]].p))/6;u.near(v,solids[0].volume,solids[0].volume*0.01,"ring mesh signed volume");}
    d.features[0].revolveDegrees="180";solids=evaluate(d,&errors);u.check(errors.isEmpty()&&solids.size()==1&&solids[0].faces.size()==6,"partial revolve adds caps");if(!solids.isEmpty())u.near(solids[0].volume,1.5*M_PI*1e-9,1e-22,"partial ring volume");
    Sketch q;q.id=Authoring::newAuthorId();q.points={{0,0,0},{1,1,0},{2,0,1},{3,0,2}};q.entities={{0,EntityKind::Line,0,1},{1,EntityKind::Arc,1,2,0,1},{2,EntityKind::Line,2,0},{3,EntityKind::Line,0,3,-1,0,true}};
    d.sketches={q};d.features[0].sketch=q.id;d.features[0].axisEntity=3;d.features[0].revolveDegrees="360";solids=evaluate(d,&errors);
    bool sphere=false;if(!solids.isEmpty())for(auto f:solids[0].faces)sphere|=f.surface.type==SurfaceType::Sphere;u.check(errors.isEmpty()&&sphere,"quarter arc revolves into sphere");
    if(!solids.isEmpty())u.near(solids[0].volume,2*M_PI/3*1e-9,1e-22,"hemisphere revolve volume");
}
