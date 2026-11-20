#include "unit.h"
#include "sidesignfixture.h"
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
    auto d=siDesignFixture();d.gravity.enabled=false;d.mesh.targetLength="0.1";auto s=profileRectangle(1,0,2,1);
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
UNIT_SUITE(sketchPlacementProfiles){
    auto d=siDesignFixture();d.gravity.enabled=false;Sketch s;s.id=Authoring::newAuthorId();s.points={{0,0,0},{1,3,0}};s.entities={{0,EntityKind::Circle,-1,-1,0,0.5},{1,EntityKind::Circle,-1,-1,1,1}};d.sketches={s};
    Feature f;f.id=Authoring::newAuthorId();f.name="Second profile";f.kind=FeatureKind::Extrude;f.sketch=s.id;f.distance="2";f.dims={{"profile_index","1"}};d.features={f};QStringList errors;auto solids=evaluate(d,&errors);
    u.check(errors.isEmpty()&&solids.size()==1,"choose a separate closed profile");if(!solids.isEmpty())u.near(solids[0].volume,2*M_PI*1e-9,1e-22,"selected profile volume");
    auto tiny=d;tiny.mesh.targetLength="1e-8";auto dense=evaluate(tiny,&errors);MeshDiagnostics md;
    if(!dense.isEmpty())meshFaces(dense[0],{0,1,2},1e-11,&md);
    u.check(errors.isEmpty()&&!dense.isEmpty()&&md.errors.join(';').contains("200000"),"tiny sweep mesh refused before grid allocation");
    Sketch attached;attached.id=Authoring::newAuthorId();attached.plane=SketchPlane::Face;attached.faceFeature=f.id;attached.faceIndex=1;attached.points={{0,0,0},{1,0.5,0},{2,0.5,0.5},{3,0,0.5}};for(int i=0;i<4;++i)attached.entities.append({i,EntityKind::Line,i,(i+1)%4});
    auto upper=f;upper.id=Authoring::newAuthorId();upper.sketch=attached.id;upper.dims.clear();upper.distance="1";d.sketches.append(attached);d.features.append(upper);solids=evaluate(d,&errors);u.check(errors.isEmpty()&&solids.size()==2,"sketch on an extruded planar face evaluates");
    if(solids.size()==2)u.near(solids[1].faces[0].surface.point.z,0.002,1e-15,"attached sketch follows support plane");
    d.sketches[0].plane=SketchPlane::Face;d.sketches[0].faceFeature=upper.id;d.sketches[0].faceIndex=1;solids=evaluate(d,&errors);u.check(!errors.isEmpty()&&errors.join(';').contains("cycle"),"cyclic sketch face dependencies refused");
}
UNIT_SUITE(sketchProfiles){
    auto s=profileRectangle(0,0,2,1);s.points.append({4,1,0.5});s.entities.append({4,EntityKind::Circle,-1,-1,4,0.2});QStringList errors;
    auto p=profiles(s,&errors);u.check(errors.isEmpty()&&p.size()==1&&p[0].holes.size()==1,"rectangle with circular hole");
    auto crossing=profileRectangle(0,0,2,2);std::swap(crossing.points[2].x,crossing.points[3].x);
    u.check(profiles(crossing,&errors).isEmpty()&&errors.join(' ').contains("profile crosses itself"),"figure eight refused");
    auto d=siDesignFixture();d.gravity.enabled=false;d.sketches={profileRectangle(0,0,2,1)};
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
UNIT_SUITE(constructionPlanesAndAxes)
{
    auto d = siDesignFixture();
    d.gravity.enabled = false;
    d.parameters.append({Authoring::newAuthorId(), "h", "1", false});
    d.planes = {{Authoring::newAuthorId(), "Shelf", "xz", "2"}};
    Sketch s = profileRectangle(0, 0, 1, 1);
    s.planeRef = d.planes[0].id;
    s.offset = "1";
    d.sketches = {s};
    QString error;
    auto frame = sketchPlaneFrame(d, d.sketches[0], &error);
    u.check(frame.has_value(), "construction plane frame resolves: " + error);
    if (frame) {
        u.near(frame->origin.y, 0.003, 1e-15, "plane offset plus sketch offset");
        u.near(frame->n.y, -1, 1e-15, "xz base normal");
    }
    d.sketches[0].planeRef = "missing";
    u.check(!sketchPlaneFrame(d, d.sketches[0], &error) && error.contains("construction plane"), "missing plane refused");
    d.sketches[0].planeRef.clear();
    frame = sketchPlaneFrame(d, d.sketches[0], &error);
    u.near(frame ? frame->origin.z : 0, 0.001, 1e-15, "sketch without a reference keeps its own xy frame");

    // Revolve about a construction axis equals revolve about the same sketch line.
    auto ring = profileRectangle(1, 0, 2, 1);
    ring.points.append({4, 0, 0});
    ring.points.append({5, 0, 1});
    ring.entities.append({4, EntityKind::Line, 4, 5, -1, 0, true});
    auto e = siDesignFixture();
    e.gravity.enabled = false;
    e.sketches = {ring};
    Feature f;
    f.id = Authoring::newAuthorId();
    f.name = "Spin";
    f.kind = FeatureKind::Revolve;
    f.sketch = ring.id;
    f.axisEntity = 4;
    f.fluid = e.fluids[1].id;
    e.features = {f};
    QStringList errors;
    const auto line = evaluate(e, &errors);
    u.check(errors.isEmpty() && line.size() == 1, "revolve about a sketch line: " + errors.join(';'));
    e.features[0].axisEntity = -1;
    e.features[0].axisRef = "axis";
    e.axes = {{"axis", "axis", {"0", "0", "0"}, {"0", "1", "0"}}};
    const auto ref = evaluate(e, &errors);
    u.check(errors.isEmpty() && ref.size() == 1, "revolve about a construction axis: " + errors.join(';'));
    if (!line.isEmpty() && !ref.isEmpty()) {
        u.near(ref[0].volume, line[0].volume, line[0].volume * 1e-12, "construction axis volume equals sketch line volume");
        u.check(ref[0].faces.size() == line[0].faces.size(), "same face count");
    }
    e.axes[0].direction = {"0", "1", "1"};
    errors.clear();
    evaluate(e, &errors);
    u.check(errors.join(';').contains("lie in the sketch plane"), "axis tilted out of the sketch plane refused");
    e.axes[0] = {"axis", "axis", {"0", "0", "1"}, {"0", "1", "0"}};
    errors.clear();
    evaluate(e, &errors);
    u.check(errors.join(';').contains("lie in the sketch plane"), "axis offset from the sketch plane refused");
}
UNIT_SUITE(openProfileSurfaces)
{
    auto d = siDesignFixture();
    d.gravity.enabled = false;
    d.mesh.targetLength = "0.1";
    Sketch s;
    s.id = Authoring::newAuthorId();
    s.points = {{0, 0, 0}, {1, 1, 0}, {2, 1, 1}, {3, 5, 5}, {4, 6, 5}};
    s.entities = {{0, EntityKind::Line, 0, 1}, {1, EntityKind::Line, 1, 2}, {2, EntityKind::Line, 3, 4}};
    d.sketches = {s};
    QStringList errors;
    const auto chains = openChains(d.sketches[0], &errors);
    u.check(errors.isEmpty() && chains.size() == 2 && chains[0].size() == 2 && chains[1].size() == 1, "two open chains found");
    Feature f;
    f.id = Authoring::newAuthorId();
    f.name = "Curtain";
    f.kind = FeatureKind::Extrude;
    f.role = Role::Wall;
    f.sketch = s.id;
    f.distance = "2";
    f.profileOpen = true;
    d.features = {f};
    auto solids = evaluate(d, &errors);
    u.check(errors.isEmpty() && solids.size() == 1, "open extrude evaluates: " + errors.join(';'));
    if (!solids.isEmpty()) {
        u.check(solids[0].faces.size() == 2, "side faces only, no caps");
        u.near(solids[0].volume, 0, 0, "open extrude has zero volume");
    }
    d.features[0].dims = {{"profile_index", "1"}};
    errors.clear();
    solids = evaluate(d, &errors);
    u.check(errors.isEmpty() && !solids.isEmpty() && solids[0].faces.size() == 1, "the profile index selects the second chain");
    d.features[0].dims = {{"profile_index", "2"}};
    errors.clear();
    evaluate(d, &errors);
    u.check(errors.join(';').contains("select an open chain"), "chain index out of range refused");
    d.features[0].dims.clear();
    d.features[0].role = Role::Liquid;
    d.features[0].fluid = d.fluids[1].id;
    errors.clear();
    solids = evaluate(d, &errors);
    u.check(solids.isEmpty() && errors.join(';').contains("an open profile makes a surface; use Wall, Film or Constraint"), "liquid open profile refused");
    d.features[0].role = Role::Wall;
    d.sketches[0] = profileRectangle(0, 0, 1, 1);
    d.features[0].sketch = d.sketches[0].id;
    errors.clear();
    u.check(openChains(d.sketches[0], &errors).isEmpty(), "a closed loop is not an open chain");
}
UNIT_SUITE(openChainBranching)
{
    auto d = siDesignFixture();
    d.gravity.enabled = false;
    d.mesh.targetLength = "0.1";
    Sketch s;
    s.id = Authoring::newAuthorId();
    // A tee (three lines meeting at point 0) and a separate clean chain.
    s.points = {{0, 0, 0}, {1, 1, 0}, {2, -1, 0}, {3, 0, 1}, {4, 5, 5}, {5, 6, 5}, {6, 6, 6}};
    s.entities = {{0, EntityKind::Line, 0, 1}, {1, EntityKind::Line, 0, 2}, {2, EntityKind::Line, 0, 3},
                  {3, EntityKind::Line, 4, 5}, {4, EntityKind::Line, 5, 6}};
    d.sketches = {s};
    QStringList notes;
    const auto chains = openChains(d.sketches[0], &notes);
    u.check(chains.size() == 1 && chains[0].size() == 2, "the clean chain is still found beside a tee");
    u.check(notes.size() == 1 && notes[0].contains("branches"), "branching reported once");
    Feature f;
    f.id = Authoring::newAuthorId();
    f.name = "Curtain";
    f.kind = FeatureKind::Extrude;
    f.role = Role::Wall;
    f.sketch = s.id;
    f.distance = "1";
    f.profileOpen = true;
    d.features = {f};
    QStringList errors;
    const auto solids = evaluate(d, &errors);
    u.check(errors.isEmpty() && solids.size() == 1 && solids[0].faces.size() == 2, "an open feature on the clean chain evaluates: " + errors.join(';'));
}
UNIT_SUITE(openRevolveSurface)
{
    auto d = siDesignFixture();
    d.gravity.enabled = false;
    d.mesh.targetLength = "0.1";
    Sketch s;
    s.id = Authoring::newAuthorId();
    s.points = {{0, 1, 0}, {1, 2, 1}, {2, 0, 0}, {3, 0, 1}};
    s.entities = {{0, EntityKind::Line, 0, 1}, {1, EntityKind::Line, 2, 3, -1, 0, true}};
    d.sketches = {s};
    Feature f;
    f.id = Authoring::newAuthorId();
    f.name = "Cone";
    f.kind = FeatureKind::Revolve;
    f.role = Role::Wall;
    f.sketch = s.id;
    f.axisEntity = 1;
    f.revolveDegrees = "180";
    f.profileOpen = true;
    d.features = {f};
    QStringList errors;
    const auto solids = evaluate(d, &errors);
    u.check(errors.isEmpty() && solids.size() == 1, "open revolve evaluates: " + errors.join(';'));
    if (!solids.isEmpty()) {
        u.check(solids[0].faces.size() == 1, "surface face only, no caps");
        u.near(solids[0].volume, 0, 0, "open revolve has zero volume");
    }
}
