#include "unit.h"
#include "fluid/sketchsolver.h"
using namespace Fluid;
static Sketch rectangle(bool height,bool conflict) {
    Sketch s;s.points={{0,0.1,-0.2},{1,2.7,0.3},{2,3.2,2.4},{3,-0.3,1.8}};
    s.entities={{0,EntityKind::Line,0,1},{1,EntityKind::Line,1,2},{2,EntityKind::Line,2,3},{3,EntityKind::Line,3,0}};
    s.constraints={{0,ConstraintKind::Horizontal,{0},{}},{1,ConstraintKind::Vertical,{1},{}},
      {2,ConstraintKind::Horizontal,{2},{}},{3,ConstraintKind::Vertical,{3},{}},
      {4,ConstraintKind::Fixed,{0},"0,0"},{5,ConstraintKind::Distance,{0,1},"3"}};
    if(height)s.constraints.append({6,ConstraintKind::Distance,{1,2},"2"});
    if(conflict)s.constraints.append({7,ConstraintKind::Distance,{3,2},"4"});return s;
}
UNIT_SUITE(sketchSolver) {
    auto d=FluidDesign::empty();d.parameters={{Authoring::newAuthorId(),"width","3",false}};Evaluator e(d);
    auto full=rectangle(true,false);full.constraints[5].expression="width";auto r=solve(full,e);
    u.check(r.status==SketchStatus::FullyConstrained&&r.freedoms==0,"rectangle fully constrained");
    u.near(full.points[2].x,3,1e-10,"upper right x");u.near(full.points[2].y,2,1e-10,"upper right y");
    auto under=rectangle(false,false);r=solve(under,e);
    u.check(r.status==SketchStatus::UnderConstrained&&r.freedoms==1&&!r.freePoints.isEmpty(),"missing height leaves one freedom with free points");
    auto bad=rectangle(true,true);r=solve(bad,e);
    u.check(r.status==SketchStatus::Conflicting&&r.conflicting.contains(7),"conflicting width named");
    auto redundant=rectangle(true,false);redundant.constraints.append({8,ConstraintKind::Distance,{0,1},"3"});r=solve(redundant,e);
    u.check(r.status==SketchStatus::Redundant&&!r.conflicting.isEmpty(),"redundant dimensions named");
    auto undefined=rectangle(true,false);undefined.constraints[5].expression="missing";r=solve(undefined,e);
    u.check(r.status==SketchStatus::Conflicting&&r.conflicting.contains(5),"undefined dimension refuses and names constraint");
    Sketch circle;circle.points={{0,0,0},{1,2,0},{2,0,2}};circle.entities={{0,EntityKind::Circle,-1,-1,0,2},{1,EntityKind::Arc,1,2,0,2}};
    circle.constraints={{0,ConstraintKind::Fixed,{0},"0,0"},{1,ConstraintKind::Radius,{0},"3"},{2,ConstraintKind::Equal,{0,1},{}},{3,ConstraintKind::Fixed,{1},"3,0"},{4,ConstraintKind::Fixed,{2},"0,3"}};
    r=solve(circle,e);u.check(r.residual<1e-11&&r.freedoms==0,"arc endpoint incidence and equal radius solve");
    u.near(circle.entities[1].radius,3,1e-10,"arc radius updated");
    auto invalid=rectangle(true,false);invalid.constraints[0].refs={99};r=solve(invalid,e);
    u.check(r.status==SketchStatus::Conflicting,"invalid references safely refused");
    Sketch free;free.points={{13,2,3}};r=solve(free,e);
    u.check(r.status==SketchStatus::UnderConstrained&&r.freedoms==2&&r.freePoints.contains(13),"empty Jacobian has full null space");
}
UNIT_SUITE(sketchConstraints) {
    Evaluator e(FluidDesign::empty());
    auto run=[&](ConstraintKind kind,QVector<int> refs,QString expression,double expectedX,double expectedY){
        Sketch s;s.points={{0,0,0},{1,2,0},{2,0,1},{3,2,1},{4,1,2},{5,1,-2},{6,0,3}};
        s.entities={{10,EntityKind::Line,0,1},{11,EntityKind::Line,2,3},{12,EntityKind::Line,0,6},{13,EntityKind::Circle,-1,-1,2,1},{14,EntityKind::Circle,-1,-1,6,1}};
        s.constraints={{0,ConstraintKind::Fixed,{0},"0,0"},{1,ConstraintKind::Fixed,{1},"2,0"},{2,kind,refs,expression}};
        if(expectedX!=INFINITY)s.constraints.append({3,ConstraintKind::Fixed,{4},QString::number(expectedX)+","+QString::number(expectedY)});
        auto r=solve(s,e);u.check(r.status!=SketchStatus::Conflicting&&r.residual<1e-11,"constraint "+constraintName(kind));return s;
    };
    run(ConstraintKind::Coincident,{2,3},{},INFINITY,0);
    run(ConstraintKind::Parallel,{10,11},{},INFINITY,0);
    run(ConstraintKind::Perpendicular,{10,12},{},INFINITY,0);
    run(ConstraintKind::Tangent,{10,13},"+",INFINITY,0);
    run(ConstraintKind::Tangent,{13,14},"external",INFINITY,0);
    run(ConstraintKind::Equal,{10,11},{},INFINITY,0);
    run(ConstraintKind::Symmetric,{4,5,10},{},1,2);
    run(ConstraintKind::PointOnEntity,{4,10},{},1,0);
    run(ConstraintKind::PointOnEntity,{4,13},{},INFINITY,0);
    auto h=run(ConstraintKind::HorizontalDistance,{0,4},"3",INFINITY,0);u.near(h.points[4].x,3,1e-10,"horizontal distance sets x");
    auto v=run(ConstraintKind::VerticalDistance,{0,4},"4",INFINITY,0);u.near(v.points[4].y,4,1e-10,"vertical distance sets y");
    auto c=run(ConstraintKind::Diameter,{13},"6",INFINITY,0);u.near(c.entities[3].radius,3,1e-10,"diameter changes radius");
    run(ConstraintKind::Angle,{10,12},"60",INFINITY,0);
}
