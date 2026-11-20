#include "unit.h"
#include "sidesignfixture.h"
#include "fluid/prismwall.h"
#include "fluid/mesher.h"
#include "fluid/designscene.h"
#include "fluid/designcommandmodel.h"
#include "fluid/designsection.h"
#include "fluid/templates.h"
#include "fluid/vecmath.h"
using namespace Fluid;
namespace {
FluidDesign tubeDesign(){
    auto d=siDesignFixture();d.gravity.enabled=false;d.mesh.targetLength="0.1";
    Sketch s;s.id=Authoring::newAuthorId();s.name="Slot";
    s.points={{0,-0.5,0},{1,0.5,0},{2,0.5,0.5},{3,-0.5,0.5},{4,-0.5,-0.5},{5,0.5,-0.5}};
    s.entities={{0,EntityKind::Line,2,3},{1,EntityKind::Arc,3,4,0,0.5},{2,EntityKind::Line,4,5},{3,EntityKind::Arc,5,2,1,0.5}};d.sketches={s};
    Feature f;f.id=Authoring::newAuthorId();f.name="Tube";f.kind=FeatureKind::Extrude;f.role=Role::Wall;f.sketch=s.id;f.distance="3";f.dims={{"tube","inside"},{"extent","infinite"}};d.features={f};return d;
}
}
UNIT_SUITE(tubewall){
    auto d=tubeDesign();QStringList errors;
    auto solids=evaluate(d,&errors);u.check(errors.isEmpty()&&solids.size()==1,"slot tube evaluates: "+errors.join(';'));if(solids.size()!=1)return;
    u.check(solids[0].faces.size()==1&&solids[0].volume==0,"one lateral face and zero solid volume");if(solids[0].faces.size()!=1)return;
    const auto face=solids[0].faces[0];const auto p=face.surface.prism;
    u.check(face.surface.type==SurfaceType::Prism&&p&&p->shape==PrismProfile::Shape::Slot,"Prism holds slot profile");if(!p)return;
    u.check(p->infinite&&face.loops.isEmpty()&&!face.outwardAway,"infinite inside wall has no end loops");
    u.near(p->w0,0,1e-15,"default start zero");u.near(p->w1,0.008,1e-15,"default display length four times largest dimension in SI");
    double residual=0;for(int i=0;i<30;++i)residual=std::max(residual,std::fabs(prismValue(*p,face.patch((i+0.1)/30,(i%7)/6.0))));u.check(residual<1e-15,"drawn patch lies on SI wall");
    u.near(norm(face.outward+prismNormal(*p,face.patch(0.5,0.5))),0,1e-12,"outward points into tube");
    MeshDiagnostics md;const auto mesh=meshFaces(solids[0],{0},0.0001,&md);u.check(md.errors.isEmpty()&&!mesh.triangles.isEmpty(),"tube meshes through patch: "+md.errors.join(';'));
    bool inward=true;for(const auto &t:mesh.triangles){const auto a=mesh.vertices[t.v[0]].p,b=mesh.vertices[t.v[1]].p,c=mesh.vertices[t.v[2]].p;inward=inward&&dot(cross(b-a,c-a),prismNormal(*p,(a+b+c)*(1.0/3)))<0;}u.check(inward,"mesh triangle orientation into tube");
    InterfaceMeshCache cache;meshFacesCached(solids[0],{0},0.0001,&md,cache);auto larger=d;for(auto &q:larger.sketches[0].points){q.x*=2;q.y*=2;}for(auto &s:larger.sketches[0].entities)s.radius*=2;const auto large=evaluate(larger,&errors);
    u.check(errors.isEmpty()&&large.size()==1,"larger profile evaluates for shared cache");if(!large.isEmpty()){const auto m=meshFacesCached(large[0],{0},0.0001,&md,cache);u.check(md.errors.isEmpty()&&m.triangles.size()>mesh.triangles.size(),"cache cannot substitute another infinite prism profile");}
    const auto scene=tessellate(solids,Theme::Tokens{}, {},{});u.check(!scene.triangles.isEmpty(),"tube draws through patch");bool normals=true;
    for(const auto &t:scene.triangles){const Vec3 c{(t.p[0][0]+t.p[1][0]+t.p[2][0])/3.0,(t.p[0][1]+t.p[1][1]+t.p[2][1])/3.0,(t.p[0][2]+t.p[1][2]+t.p[2][2])/3.0};normals=normals&&dot(Vec3{t.n[0],t.n[1],t.n[2]},prismNormal(*p,c))<0;}u.check(normals,"display normals point into tube");
    const auto measure=measureFaces(face,face);const double expectedArea=prismPerimeter(*p)*(p->w1-p->w0);u.near(measure.areaA,expectedArea,expectedArea*0.01,"patch measurement approximates lateral area within one percent");
    const auto section=centredSection(2,scene.low,scene.high);const double low[]={0,0,0.001},high[]={0,0,0.007};u.check(!sectionDiscards(section,low)&&sectionDiscards(section,high),"tube scene bounds support local section plane");
    d.features[0].symmetric=true;d.features[0].dims["display_length"]="12";solids=evaluate(d,&errors);
    u.check(errors.isEmpty()&&solids.size()==1,"explicit symmetric display length evaluates");if(!solids.isEmpty()){const auto q=solids[0].faces[0].surface.prism;u.near(q->w0,-0.006,1e-15,"symmetric display bottom");u.near(q->w1,0.006,1e-15,"symmetric display top");}
    d.features[0].dims["extent"]="distance";solids=evaluate(d,&errors);u.check(errors.isEmpty()&&solids.size()==1,"finite tube evaluates");
    if(!solids.isEmpty()){const auto &f=solids[0].faces[0];const auto q=f.surface.prism;u.check(!q->infinite&&f.loops.size()==2,"finite tube two end profiles");u.near(q->w0,-0.0015,1e-15,"finite symmetric start");u.near(q->w1,0.0015,1e-15,"finite symmetric end");bool ends=true;for(int j=0;j<f.loops.size();++j)for(const auto x:f.loops[j].points)ends=ends&&std::fabs(dot(x-q->c,q->a)-(j?q->w1:q->w0))<1e-15&&std::fabs(prismValue(*q,x))<1e-15;u.check(ends,"end loop samples share wall and correct axial position");}
    if(!solids.isEmpty()){const auto &f=solids[0].faces[0];bool oriented=f.loops.size()==2;for(int j=0;j<f.loops.size();++j){const auto &points=f.loops[j].points;Vec3 area;for(int i=0;i<points.size();++i)area=area+cross(points[i]-f.surface.prism->c,points[(i+1)%points.size()]-f.surface.prism->c);oriented=oriented&&(j?1:-1)*dot(area,f.surface.prism->a)>0;}u.check(oriented,"finite boundaries follow inward lateral orientation");}
    d.features[0].origin={"10","20","30"};d.features[0].rotationAxis={"1","1","0"};d.features[0].rotationDegrees="57";solids=evaluate(d,&errors);u.check(errors.isEmpty()&&solids.size()==1,"placed tube evaluates");
    if(!solids.isEmpty()){const auto &f=solids[0].faces[0];double delta=0,wall=0;for(int i=0;i<20;++i){const double a=(i+0.13)/20,b=(i%9)/8.0;const auto x=f.patch(a,b);wall=std::max(wall,std::fabs(prismValue(*f.surface.prism,x)));delta=std::max(delta,norm(x-prismPoint(*f.surface.prism,a,f.surface.prism->w0+b*(f.surface.prism->w1-f.surface.prism->w0))));}u.check(delta<1e-15&&wall<1e-15,"placed immutable profile and patch transform together");}
    auto reject=[&](FluidDesign bad,QString why){auto result=evaluate(bad,&errors);u.check(result.isEmpty()&&errors.join(';').contains(why),why+": "+errors.join(';'));};
    auto bad=tubeDesign();bad.features[0].dims["tube"]="outside";reject(bad,"Tube walls with the liquid outside are not supported yet");
    bad=tubeDesign();bad.features[0].dims["target_volume"]="9";solids=evaluate(bad,&errors);u.check(errors.isEmpty()&&solids.size()==1&&solids[0].volume==0,"tube wall cannot acquire a solid target volume");
    for(const QString rep:{"exact","boundary"}){bad=tubeDesign();bad.features[0].wallSurface=rep;reject(bad,"Tube walls use the profile level set");}
    bad=tubeDesign();bad.features[0].wallSurface="levelset";solids=evaluate(bad,&errors);u.check(errors.isEmpty()&&solids.size()==1,"explicit levelset accepted");
    bad=tubeDesign();bad.features[0].profileOpen=true;reject(bad,"a Tube wall needs one closed profile");
    bad=tubeDesign();bad.sketches[0].entities={bad.sketches[0].entities[0]};reject(bad,"a Tube wall needs one closed profile");
    bad=tubeDesign();bad.sketches[0].points<<SketchPoint{6,4,0};bad.sketches[0].entities<<SketchEntity{4,EntityKind::Circle,-1,-1,6,0.2};reject(bad,"a Tube wall needs one closed profile");
    bad=tubeDesign();bad.sketches[0].points<<SketchPoint{6,0,0};bad.sketches[0].entities<<SketchEntity{4,EntityKind::Circle,-1,-1,6,0.1};reject(bad,"a Tube wall needs one closed profile");
    bad=tubeDesign();bad.features[0].dims["display_length"]="-1";reject(bad,"Tube wall display length must be positive and finite");
    QString why;const auto library=templateLibrary();u.check(!library.isEmpty(),"template available for default byte check");if(!library.isEmpty()){auto design=loadTemplate(library[0].resource,&why);u.check(bool(design),why);if(design){const auto before=design->serialize();evaluate(*design,&errors);u.check(design->serialize()==before,"template serialization byte-identical after geometry evaluation");}}
}
UNIT_SUITE(tubeEllipseScene){
    auto d=tubeDesign();
    d.sketches[0].points={{0,0,0},{1,1.5,0}};
    d.sketches[0].entities.clear();
    SketchEntity e;e.id=0;e.kind=EntityKind::Ellipse;e.centre=0;e.a=1;e.radius=1;
    d.sketches[0].entities.push_back(e);
    d.features[0].origin={"10","20","30"};
    d.features[0].rotationAxis={"1","1","0"};
    d.features[0].rotationDegrees="57";
    QStringList diag;auto solids=evaluate(d,&diag);
    u.check(diag.isEmpty()&&solids.size()==1,"one solid: "+diag.join(';'));
    if(solids.size()!=1)return;
    auto &s=solids[0];
    u.check(s.faces.size()==1,"one face");
    if(s.faces.size()!=1)return;
    u.check(s.faces[0].patch&&s.faces[0].surface.prism,"patch and prism non-null");
    if(!s.faces[0].patch||!s.faces[0].surface.prism)return;
    s.faces[0].patchCols=8;s.faces[0].patchRows=8;
    auto f=s.faces[0];
    auto scene=tessellate(solids,Theme::Tokens{},QSet<Id>{},Id{});
    u.check(!scene.triangles.isEmpty(),"placed ellipse draws triangles");
    QVector<Vec3> exp;
    for(int i=0;i<=8;i++)for(int j=0;j<=8;j++)exp.append(f.patch(i/8.0,j/8.0));
    bool vOk=true,wOk=true,iOk=true;
    for(auto &t:scene.triangles){
        for(int k=0;k<3;k++){
            Vec3 v{t.p[k][0],t.p[k][1],t.p[k][2]};
            bool fnd=false;
            for(auto &ep:exp)if(norm(v-ep)<1e-8){fnd=true;break;}
            if(!fnd){vOk=false;break;}
        }
        if(!vOk)break;
        Vec3 c{(t.p[0][0]+t.p[1][0]+t.p[2][0])/3.0,(t.p[0][1]+t.p[1][1]+t.p[2][1])/3.0,(t.p[0][2]+t.p[1][2]+t.p[2][2])/3.0};
        Vec3 e1{t.p[1][0]-t.p[0][0],t.p[1][1]-t.p[0][1],t.p[1][2]-t.p[0][2]};
        Vec3 e2{t.p[2][0]-t.p[0][0],t.p[2][1]-t.p[0][1],t.p[2][2]-t.p[0][2]};
        if(dot(cross(e1,e2),prismNormal(*f.surface.prism,c))>=0)wOk=false;
        if(t.feature!=s.feature||t.face!=f.index)iOk=false;
    }
    u.check(vOk,"vertices on patch grid");
    u.check(wOk,"winding inward");
    u.check(iOk,"identities unchanged");
}
