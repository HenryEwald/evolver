#include "unit.h"
#include "fluid/designchecks.h"
#include "fluid/placefluid.h"
#include "fluid/fluidshape.h"
#include "fluid/generator.h"
#include "fluid/vecmath.h"
#include "authoring/testauthorids.h"
#include <QElapsedTimer>
#include <QSet>
using namespace Fluid;
namespace {
FluidDesign channel(bool ellipse=false){
    auto d=FluidDesign::empty();d.gravity.enabled=false;d.mesh.targetLength="0.1";Sketch s;s.id=Authoring::newAuthorId();s.name="Profile";s.points={{0,0,0},{1,2,0}};
    SketchEntity entity;entity.id=0;entity.centre=0;entity.radius=1;entity.kind=ellipse?EntityKind::Ellipse:EntityKind::Circle;entity.a=ellipse?1:-1;s.entities={entity};d.sketches={s};
    Feature wall;wall.id=Authoring::newAuthorId();wall.name="Wall";wall.kind=FeatureKind::Extrude;wall.role=Role::Wall;wall.sketch=s.id;wall.distance="20";wall.dims={{"tube","inside"}};
    Feature seed;seed.id=Authoring::newAuthorId();seed.name="Seed";seed.kind=FeatureKind::FluidShape;seed.fluid=d.fluids[1].id;seed.dims={{"host",wall.id},{"shape","plug"},{"volume","2"},{"anchor_w","10"}};
    d.features={wall,seed};d.angles={{seed.fluid,wall.id,"60"}};return d;
}
void polygon(Sketch &s,const QVector<QPointF> &p){s.points.clear();s.entities.clear();for(int k=0;k<p.size();++k){s.points<<SketchPoint{k,p[k].x(),p[k].y()};SketchEntity e;e.id=k;e.kind=EntityKind::Line;e.a=k;e.b=(k+1)%p.size();s.entities<<e;}}
QSet<QString> codes(const FluidDesign &d){QSet<QString> result;for(const auto &c:designChecks(d))result.insert(c.code);return result;}
void expect(Unit &u,const FluidDesign &d,const QString &code){auto found=codes(d);if(code!="axial_drift")found.remove("axial_drift");u.check(found==QSet<QString>{code},code+" alone: "+QStringList(found.values()).join(','));}
void fix(Unit &u,const FluidDesign &d,const QString &code){
    const auto original=d.serialize();const auto checks=designChecks(d);for(const auto &c:checks)if(c.code==code){const auto after=applyCheckFix(d,c);u.check(after&&!codes(*after).contains(code),code+" fix removes check");u.check(d.serialize()==original,"fix leaves original design unchanged");if(after)u.check(!applyCheckFix(*after,c),"stale fix does nothing");return;}u.check(false,"missing fix row "+code);
}
FluidDesign capped(){auto d=channel();d.features[0].dims.remove("tube");d.features[1].kind=FeatureKind::Sphere;d.features[1].dims={{"radius","0.1"}};d.features[1].origin={"1.2","0","10"};return d;}
}
UNIT_SUITE(designchecks){
    auto base=channel();u.check(designChecks(base).isEmpty(),"ordinary finite channel has no checks");
    {Authoring::ScopedTestAuthorIds ids;const auto before=Authoring::newAuthorId();designChecks(base);const auto after=Authoring::newAuthorId();u.check(before.endsWith("000000000001")&&after.endsWith("000000000002"),"read-only checks preserve caller author-ID sequence");}
    auto d=base;d.features[1].dims["host"]="missing";expect(u,d,"host_missing");
    d=base;d.features[1].dims["shape"]="blob";d.features[1].dims["centre"]="3,0,10";d.features[1].dims["radius"]="0.1";expect(u,d,"seed_outside");
    d=base;d.features[1].dims["shape"]="drop";d.features[1].dims["volume"]="100";expect(u,d,"seed_too_big");fix(u,d,"seed_too_big");
    d=base;polygon(d.sketches[0],{{0,0},{4,0},{4,1},{1,1},{1,3},{4,3},{4,4},{0,4}});expect(u,d,"profile_not_star");
    d=base;auto second=d.features[1];second.id=Authoring::newAuthorId();second.name="Newer";d.features<<second;expect(u,d,"shapes_overlap");fix(u,d,"shapes_overlap");
    d=base;d.features[1].dims["anchor_w"]="0.5";expect(u,d,"open_end");fix(u,d,"open_end");
    d=base;d.features[0].distance="8";d.features[1].dims["shape"]="sleeve";d.features[1].dims["volume"]="3";d.features[1].dims["anchor_w"]="3";expect(u,d,"open_end");
    d=base;polygon(d.sketches[0],{{-1,-1},{1,-1},{1,1},{-1,1}});expect(u,d,"sharp_corner");for(const auto &c:designChecks(d))if(c.code=="sharp_corner")u.check(!applyCheckFix(d,c),"fillet fix is interactive");
    for(const QString shape:{"drop","blob","bridge"}) {
        PlaceRequest request; request.host=d.features[0].id; request.shape=shape;
        request.volume=shape=="bridge"?"0.5":"0.15"; request.radius="0.4"; request.anchorW="10";
        QString why;
        u.check(anchorAtCorner(d,request,1,&why) && request.anchorS.toDouble()==0.25 &&
                request.anchorW.toDouble()==10,shape+" snaps to the chosen corner at the picked height "+why);
        const auto candidate=placeCandidate(d,request,&why);
        if(!candidate){u.check(false,shape+" candidate: "+why);continue;}
        const auto &design=candidate->design;
        const auto &seed=design.features.last();
        const Evaluator eval(design);
        const auto mesh=fluidShapeMesh(design,seed,eval,*eval.length("0.1",nullptr));
        const auto profile=fluidShapeHost(design,seed,&why);
        int contacts=0;
        if(profile)for(const auto &loop:mesh.loops)for(int i:loop)
            contacts+=prismCornerAt(*profile,mesh.mesh.vertices[i].p,1e-9*profile->inradius)==1;
        u.check(mesh.errors.isEmpty() && contacts>=2,shape+" has contact vertices on corner 2: "+mesh.errors.join(", "));
        u.check(!anchorAtCorner(d,request,9,&why),"invalid corner refused");
    }
    d=base;d.mesh.targetLength="0.3";expect(u,d,"mesh_coarse");fix(u,d,"mesh_coarse");
    d=base;d.features[0].dims["gap_constant"]="0";expect(u,d,"gap_off");fix(u,d,"gap_off");
    d=base;d.angles[0].degrees="90";expect(u,d,"theta_unvalidated");
    d=base;d.features={d.features[0]};d.features[0].kind=FeatureKind::Plate;d.features[0].dims={{"width","10"},{"depth","10"}};d.angles[0].degrees="5";expect(u,d,"theta_extreme");
    for(const auto &c:designChecks(d))if(c.code=="theta_extreme")u.check(c.message==thetaExtremeMessage(d.features[0].name),"legacy theta text reused");
    d=channel(true);d.features[1].dims["shape"]="drop";d.features[1].dims["volume"]="0.05";d.features[1].dims["anchor_s"]="0.25";expect(u,d,"seed_drifts");fix(u,d,"seed_drifts");d.features[1].dims["anchor_s"]="0";u.check(!codes(d).contains("seed_drifts"),"major-axis end does not drift");
    d=base;d.features[1].dims["shape"]="drop";d.features[1].dims["volume"]="0.05";for(const auto &s:{"0","0.25","0.5","0.75"}){d.features[1].dims["anchor_s"]=s;u.check(!codes(d).contains("seed_drifts"),"circle has no preferred curvature end");}
    d=base;d.features[0].dims["extent"]="infinite";expect(u,d,"axial_drift");
    d=capped();expect(u,d,"guard_missing");
    d=capped();polygon(d.sketches[0],{{-1,-1},{1,-1},{1,1},{-1,1}});d.features[0].rotationDegrees="45";d.features[1].dims["radius"]="1";d.features[1].origin.x=d.features[1].origin.y=QString::number(2.19/std::sqrt(2.0),'g',17);expect(u,d,"guard_missing");
    d=base;d.features[0].dims.remove("tube");polygon(d.sketches[0],{{-1,-1},{1,-1},{1,1},{-1,1}});auto liquid=d.sketches[0];liquid.id=Authoring::newAuthorId();polygon(liquid,{{-1,-1},{0,-1},{1,-1},{1,0},{1,1},{0,1},{-1,1},{-1,0}});d.sketches<<liquid;
    d.features[1].kind=FeatureKind::Extrude;d.features[1].sketch=liquid.id;d.features[1].distance="2";d.features[1].origin.z="9";d.features[1].dims.clear();expect(u,d,"contact_seam");
    d=FluidDesign::empty();d.gravity.enabled=false;Feature box;box.id=Authoring::newAuthorId();box.name="Half";box.fluid=d.fluids[1].id;box.kind=FeatureKind::Box;box.dims={{"width","2"},{"depth","2"},{"height","2"}};
    Feature plane;plane.id=Authoring::newAuthorId();plane.role=Role::Constraint;plane.kind=FeatureKind::Plate;plane.dims={{"width","10"},{"depth","10"},{"thickness","0.1"},{"symmetry_plane","true"}};plane.origin.z="1";d.features={box,plane};expect(u,d,"symmetry_hidden_modes");d.features[1].dims.remove("symmetry_plane");u.check(!codes(d).contains("symmetry_hidden_modes"),"ordinary constraint plane is not labelled symmetry");
    d=FluidDesign::empty();d.mesh.targetLength="0.1";d.gravity.enabled=true;d.gravity.bond="1";box.fluid=d.fluids[1].id;box.kind=FeatureKind::Sphere;box.dims={{"radius","1"}};d.features={box};expect(u,d,"no_support");for(const auto &c:designChecks(d))if(c.code=="no_support")u.check(c.message==noSupportMessage(box.name),"legacy support text reused");
    const auto refused=generate(d);u.check(refused.errors.contains(noSupportMessage(box.name)),"generator blocks health errors");
    d.features[0].fluid="missing";u.check(!codes(d).contains("no_support")&&generate(d).errors.contains("liquid and ambient fluids must be defined"),"missing fluid keeps its original diagnostic precedence");
    d=base;d.features[0].dims["gap_constant"]="0";const auto generated=generate(d);u.check(generated.errors.isEmpty()&&generated.warnings.contains("Contact edges can cut across the curved wall; turn on the gap energy."),"generator includes health warnings");
    d=FluidDesign::empty();d.gravity.enabled=false;box.fluid=d.fluids[1].id;for(int k=0;k<50;++k){box.id=Authoring::newAuthorId();box.origin.x=QString::number(3*k);d.features<<box;}QElapsedTimer timer;timer.start();designChecks(d);const auto elapsed=timer.nsecsElapsed()/1e6;
    if(elapsed>=20)QTextStream(stdout)<<"WARNING designchecks:50features took "<<elapsed<<"ms (20ms advisory budget)\n";
    u.check(true,QString("50feature timing %1ms (warn only)").arg(elapsed));
}
// FIX-481: a Tube wall clears guard_missing only when the generated model holds it.
UNIT_SUITE(tubeGuard){
    auto inside=capped();inside.features[1].dims["radius"]="0.7";inside.features[1].origin={"0.2","0","10"};
    u.check(codes(inside).contains("guard_missing"),"a drop near an exact wall is reported");
    std::optional<FluidDesign> tube;for(const auto &c:designChecks(inside))if(c.code=="guard_missing"){u.check(c.fix=="make_tube","the fix is offered inside");tube=applyCheckFix(inside,c);}
    u.check(tube&&!codes(*tube).contains("guard_missing"),"Make it a Tube wall clears the check");if(!tube)return;
    const auto study=generate(*tube);u.check(study.errors.isEmpty(),"the tube design generates: "+study.errors.join("; "));
    Id id;for(const auto &c:study.model.constraints)if(c.nonnegative&&!c.global)id=c.authorId;
    u.check(study.model.constraints.size()==1&&!id.isEmpty(),"one one-sided constraint");
    auto all=[&](const auto &elements){return !elements.isEmpty()&&std::all_of(elements.cbegin(),elements.cend(),[&](const auto &e){return e.properties.constraints==QVector<Id>{id};});};
    u.check(all(study.model.vertices)&&all(study.model.edges)&&all(study.model.facets),"every vertex, edge and facet is on it");
    u.check(study.warnings.join(" ").contains("only keeps it inside"),"the missing contact angle is explained: "+study.warnings.join("; "));
    const auto text=emitDatafile(study);u.check(text.contains("constraint 1 nonnegative")||text.toLower().contains("nonnegative"),"the datafile declares it");
    auto two=*tube;auto other=two.features[1];other.id=Authoring::newAuthorId();other.name="Second";other.origin.z="15";two.features<<other;
    const auto pair=generate(two);u.check(pair.errors.isEmpty()&&pair.model.constraints.size()==1&&std::all_of(pair.model.vertices.cbegin(),pair.model.vertices.cend(),[](const Authoring::Vertex &v){return v.properties.constraints.size()==1;}),"two drops share it: "+pair.errors.join("; "));
    for(const QString x:{"1.2","1"}){auto d=capped();d.features[1].origin.x=x;
        for(const auto &c:designChecks(d))if(c.code=="guard_missing")u.check(c.fix.isEmpty(),"no Tube wall is offered at x="+x);
        d.features[0].dims["tube"]="inside";u.check(codes(d).contains("guard_missing"),"the check stays for a Tube wall at x="+x);
        const auto g=generate(d);u.check(g.model.constraints.isEmpty()&&g.warnings.join(" ").contains("is not in the generated model"),"the generator leaves the wall out at x="+x);}
    auto d=*tube;d.features[1].origin.z="40";u.check(!codes(d).contains("guard_missing")&&generate(d).model.constraints.isEmpty(),"a drop beyond the end of the tube is not held");
}
UNIT_SUITE(prismCurvatureValues){
    auto d=channel();auto host=fluidShapeHost(d,d.features[1],nullptr);u.check(bool(host),"circle profile exists");if(!host)return;u.near(prismCurvature(*host,0.37),1,1e-12,"circle inverse radius");
    d=channel(true);host=fluidShapeHost(d,d.features[1],nullptr);u.check(bool(host),"ellipse profile exists");if(!host)return;u.near(prismCurvature(*host,0),2,1e-12,"ellipse end curvature");u.near(prismCurvature(*host,0.25),0.25,1e-12,"ellipse side curvature");
    const auto scaled=scaledPrism(*host,0.001);u.near(prismCurvature(scaled,0),2000,1e-8,"curvature scales as inverse SI length");
}
