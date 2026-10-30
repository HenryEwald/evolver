#include "unit.h"
#include "fluid/sketchgeom.h"
#include "fluid/sketchsolver.h"
#include "fluid/profiles.h"
#include "fluid/vecmath.h"
#include "sidesignfixture.h"
#include <QJsonArray>
#include <QJsonDocument>
using namespace Fluid;
namespace {
Sketch ellipseSketch(double a=2,double b=1){
    Sketch s;s.id=Authoring::newAuthorId();s.points={{0,0,0},{1,a,0}};
    s.entities={{0,EntityKind::Ellipse,1,-1,0,b}};return s;
}
}
UNIT_SUITE(ellipse){
    Sketch s=ellipseSketch();QString error;auto parsed=Sketch::fromJson(s.toJson(),&error);
    u.check(parsed&&error.isEmpty(),"ellipse JSON parses without a second endpoint");
    u.check(parsed&&QJsonDocument(parsed->toJson()).toJson()==QJsonDocument(s.toJson()).toJson(),"ellipse JSON bytes round trip");
    u.check(parsed&&parsed->entities[0].radius==1&&s.toJson()["entities"].toArray()[0].toObject()["kind"]=="ellipse","JSON preserves ellipse and minor radius");
    for(double bad:{0.0,-1.0,3.0}){auto invalid=s;invalid.entities[0].radius=bad;u.check(!Sketch::fromJson(invalid.toJson(),&error),"invalid minor radius refused");}
    auto invalid=s;invalid.entities[0].radius=3;Sketch::fromJson(invalid.toJson(),&error);u.check(error=="Sketch: the minor radius must not exceed the major radius","minor exceeds major diagnostic");
    for(bool centre:{false,true}){auto invalid=s;if(centre)invalid.entities[0].centre=99;else invalid.entities[0].a=99;u.check(!Sketch::fromJson(invalid.toJson(),&error),"missing ellipse point refused");}
    invalid=s;invalid.points[1]=invalid.points[0];invalid.points[1].id=1;u.check(!Sketch::fromJson(invalid.toJson(),&error),"zero major axis refused");
    const double angle=M_PI/6;s.points[1]={1,2*std::cos(angle),2*std::sin(angle)};
    QStringList errors;auto ps=profiles(s,&errors);u.check(errors.isEmpty()&&ps.size()==1&&ps[0].outer.size()==1,"one closed ellipse segment");
    if(ps.isEmpty())return;auto p=ps[0].outer[0];
    u.near(profilePoint(p,0).x(),std::sqrt(3.0),1e-14,"rotated major endpoint x");u.near(profilePoint(p,0).y(),1,1e-14,"rotated major endpoint y");
    u.near(profilePoint(p,0.25).x(),-0.5,1e-14,"rotated minor endpoint x");u.near(profilePoint(p,0.25).y(),std::sqrt(3.0)/2,1e-14,"rotated minor endpoint y");
    u.near(profileDerivative(p,0).x(),-M_PI,1e-13,"ellipse derivative x");u.near(profileDerivative(p,0).y(),M_PI*std::sqrt(3.0),1e-13,"ellipse derivative y");
    u.near(segmentLength(p),9.688448220547675,9.688448220547675e-12,"AGM ellipse perimeter");
    auto backwards=p;flipSegment(backwards);u.near(profilePoint(backwards,0.25).y(),-std::sqrt(3.0)/2,1e-14,"flipped ellipse reverses sine direction");
    u.near(profileSweep(p),2*M_PI,0,"full ellipse sweep");
    const auto samples=entitySamples(s,s.entities[0],16);u.check(samples.size()==33,"shared entity sampling handles ellipse");
    u.near(samples[8].x(),-0.5,1e-14,"shared rotated minor endpoint");
    auto d=siDesignFixture();s=ellipseSketch();s.constraints={{0,ConstraintKind::Fixed,{0},"0,0"},{1,ConstraintKind::Radius,{0},"0.5"},{2,ConstraintKind::Distance,{0,1},"1.5"}};
    const auto result=solve(s,Evaluator(d));u.check(result.status!=SketchStatus::Conflicting,"ellipse radius and distance solve");
    u.near(s.entities[0].radius,0.5,1e-10,"Radius sets minor semi-axis");u.near(std::hypot(s.points[1].x,s.points[1].y),1.5,1e-10,"Distance sets major semi-axis");
    s=ellipseSketch();s.points.append({2,0,1.2});s.constraints={{0,ConstraintKind::Fixed,{0},"0,0"},{1,ConstraintKind::Fixed,{1},"2,0"},{2,ConstraintKind::Radius,{0},"1"},{3,ConstraintKind::HorizontalDistance,{0,2},"0"},{4,ConstraintKind::PointOnEntity,{2,0}}};
    u.check(solve(s,Evaluator(d)).status!=SketchStatus::Conflicting,"point on ellipse solves with analytic derivatives");u.near(s.points[2].y,1,1e-10,"point reaches minor endpoint");
    auto boundary=ellipseSketch();boundary.points.append({2,std::sqrt(2.0),std::sqrt(0.5)});
    const QString xy=QString::number(std::sqrt(2.0),'g',17)+","+QString::number(std::sqrt(0.5),'g',17);
    boundary.constraints={{0,ConstraintKind::Fixed,{0},"0,0"},{1,ConstraintKind::Fixed,{1},"2,0"},{2,ConstraintKind::Fixed,{2},xy},{3,ConstraintKind::Radius,{0},"1"},{4,ConstraintKind::PointOnEntity,{2,0}}};
    u.check(solve(boundary,Evaluator(d)).status!=SketchStatus::Conflicting,"fixed non-axis ellipse point is not treated as a circle");
    auto small=boundary;for(auto &point:small.points){point.x*=1e-9;point.y*=1e-9;}small.entities[0].radius=1e-9;
    small.constraints[1].expression="2e-9,0";small.constraints[2].expression=QString::number(std::sqrt(2.0)*1e-9,'g',17)+","+QString::number(std::sqrt(0.5)*1e-9,'g',17);small.constraints[3].expression="1e-9";
    u.check(solve(small,Evaluator(d)).status!=SketchStatus::Conflicting,"point incidence remains valid for a small ellipse");
    for(auto kind:{ConstraintKind::Tangent,ConstraintKind::Equal,ConstraintKind::Concentric}){
        auto refused=ellipseSketch();refused.entities.append({1,EntityKind::Circle,-1,-1,0,1});refused.constraints={{0,kind,{0,1}}};
        u.check(!Sketch::fromJson(refused.toJson(),&error)&&error=="Sketch: not supported for ellipses yet","unsupported ellipse constraint JSON diagnostic");
        u.check(danglingReferences(refused).join(';').contains("not supported for ellipses yet"),"unsupported ellipse constraint diagnostic");
        u.check(solve(refused,Evaluator(d)).status==SketchStatus::Conflicting,"unsupported ellipse constraint solver refusal");
    }
    s=ellipseSketch();d.sketches={s};d.mesh.targetLength="0.25";Feature f;f.id=Authoring::newAuthorId();f.sketch=s.id;f.kind=FeatureKind::Extrude;f.distance="3";d.features={f};
    auto solids=evaluate(d,&errors);u.check(errors.isEmpty()&&solids.size()==1,"capped ellipse solid evaluates: "+errors.join(';'));
    if(!solids.isEmpty()){const auto &solid=solids[0];u.near(solid.volume,M_PI*2*1*3*1e-9,M_PI*6e-18,"exact elliptic extrusion volume in SI");u.check(solid.faces.size()==3&&solid.faces[2].surface.type==SurfaceType::Freeform,"one freeform lateral patch and two caps");}
    d.features[0].kind=FeatureKind::Revolve;evaluate(d,&errors);u.check(errors.join(';').contains("revolving ellipses is not supported yet"),"ellipse cannot fall through to a circular revolution");
}
