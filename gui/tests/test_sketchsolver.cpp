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
    {
        const Evaluator evaluator(FluidDesign::empty());
        Sketch initial;
        initial.points = {{0, 0, 0}, {1, 30, 10}};
        initial.entities = {{0, EntityKind::Circle, -1, -1, 1, 5}};
        initial.constraints = {{0, ConstraintKind::Fixed, {0}, "0,0"}, {1, ConstraintKind::Diameter, {0}, "16"}};
        auto historical = initial;
        const auto defaultResult = solve(historical, evaluator);
        u.check(defaultResult.status == SketchStatus::UnderConstrained && defaultResult.residual > 1e-12, "default call retains historical scaled precision");
        auto explicitDefault = initial;
        const auto explicitResult = solve(explicitDefault, evaluator, {});
        u.check(explicitDefault.entities.first().radius == historical.entities.first().radius && explicitResult.residual == defaultResult.residual, "default options preserve existing call result");
        auto warm = historical;
        const auto warmResult = solve(warm, evaluator);
        u.check(warmResult.iterations == 0 && warm.entities.first().radius == historical.entities.first().radius, "default warm start alone cannot refine accepted residual");
        SolveOptions options;
        options.absoluteResidualTolerance = 1e-12;
        const auto refined = solve(warm, evaluator, options);
        u.check(refined.status == SketchStatus::UnderConstrained && refined.iterations > 0 && refined.residual <= 1e-12, "explicit precision refines historical warm start");
        u.near(warm.entities.first().radius, 8, 1e-12, "precise warm start meets absolute radius bound");
        auto precise = initial;
        const auto preciseResult = solve(precise, evaluator, options);
        u.check(preciseResult.status == SketchStatus::UnderConstrained && preciseResult.residual <= 1e-12, "precise fresh solve respects residual ceiling");
        u.near(precise.entities.first().radius, 8, 1e-12, "precise fresh solve meets absolute radius bound");
        initial.constraints.append({2, ConstraintKind::Radius, {0}, "10"});
        const auto infeasible = solve(initial, evaluator, options);
        u.check(infeasible.status == SketchStatus::Conflicting && infeasible.residual > 1e-12, "precision request still refuses incompatible driving constraints");
    }
    {
        Sketch chain;
        chain.points = {{0, 0, 0}};
        chain.constraints = {{0, ConstraintKind::Fixed, {0}, "0,0"}};
        for (int i = 0; i < 149; ++i) {
            chain.points.append({i + 1, -35 + i * 0.4, -20 + (i % 2) * 0.2});
            chain.entities.append({i, EntityKind::Line, i, i + 1});
            const auto &a = chain.points[i], &b = chain.points[i + 1];
            if (i % 2 == 0)
                chain.constraints.append({i + 1, ConstraintKind::Distance, {i, i + 1},
                                          QString::number(std::hypot(b.x - a.x, b.y - a.y), 'g', 17)});
        }
        const Evaluator evaluator(FluidDesign::empty());
        const auto initial = solve(chain, evaluator);
        u.check(initial.status == SketchStatus::UnderConstrained && initial.freePoints.contains(149), "dense chain endpoint is free to drag");
        const auto first = solveDrag(chain, evaluator, 149, {24.750003591179638, -20.000003278255473});
        u.check(first.status != SketchStatus::Conflicting, "dense chain first move retains constraints");
        const QPointF target(26.750005781650543, -20.000003278255463);
        const auto released = solveDrag(chain, evaluator, 149, target);
        u.check(released.status != SketchStatus::Conflicting, QString("dense chain release retains constraints (residual %1; iterations %2)").arg(released.residual, 0, 'g', 17).arg(released.iterations));
        u.near(chain.points.last().x, target.x(), 1e-9, "dense chain endpoint reaches release x");
        u.near(chain.points.last().y, target.y(), 1e-9, "dense chain endpoint reaches release y");
    }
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
    Sketch mid;
    mid.points = {{0, 0, 0}, {1, 4, 0}, {2, 1, 1}};
    mid.entities = {{0, EntityKind::Line, 0, 1}};
    mid.constraints = {{0, ConstraintKind::Fixed, {0}, "0,0"}, {1, ConstraintKind::Fixed, {1}, "4,0"}, {2, ConstraintKind::Midpoint, {2, 0}, {}}};
    r = solve(mid, e);
    u.near(mid.points[2].x, 2, 1e-10, "midpoint x");
    u.near(mid.points[2].y, 0, 1e-10, "midpoint y");

    Sketch rings;
    rings.points = {{0, 0, 0}, {1, 0.4, 0.3}};
    rings.entities = {{0, EntityKind::Circle, -1, -1, 0, 1}, {1, EntityKind::Circle, -1, -1, 1, 2}};
    rings.constraints = {{0, ConstraintKind::Fixed, {0}, "0,0"}, {1, ConstraintKind::Concentric, {0, 1}, {}}};
    r = solve(rings, e);
    u.check(std::hypot(rings.points[1].x, rings.points[1].y) < 1e-10, "concentric centres coincide");

    Sketch lines;
    lines.points = {{0, 0, 0}, {1, 2, 0}, {2, 3, 0.5}, {3, 5, 0.4}};
    lines.entities = {{0, EntityKind::Line, 0, 1}, {1, EntityKind::Line, 2, 3}};
    lines.constraints = {{0, ConstraintKind::Fixed, {0}, "0,0"}, {1, ConstraintKind::Fixed, {1}, "2,0"}, {2, ConstraintKind::Collinear, {0, 1}, {}}};
    r = solve(lines, e);
    u.check(std::fabs(lines.points[2].y) < 1e-10 && std::fabs(lines.points[3].y) < 1e-10, "collinear lines share the line");

    auto driven = rectangle(true, false);
    driven.constraints.append({8, ConstraintKind::Distance, {0, 2}, "99"});
    driven.constraints.last().driven = true;
    r = solve(driven, e);
    u.check(r.status == SketchStatus::FullyConstrained, "a driven dimension is not solved");

    auto open = rectangle(false, false);
    solve(open, e);
    r = solveDrag(open, e, 2, {3, 3});
    u.check(r.status == SketchStatus::UnderConstrained && r.residual < 1e-12, "drag keeps every constraint");
    u.near(open.points[2].y, 3, 1e-9, "dragged corner reaches the cursor");
    u.near(open.points[3].y, 3, 1e-9, "its horizontal partner follows");
    r = solveDrag(open, e, 0, {5, 5});
    u.near(open.points[0].x, 0, 1e-9, "a fixed point returns to its place");
    u.check(constraintRefIsPoint(ConstraintKind::Midpoint, 0) && !constraintRefIsPoint(ConstraintKind::Midpoint, 1), "midpoint refs: point, line");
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

UNIT_SUITE(sketchSharedTangent) {
    Evaluator e(FluidDesign::empty());
    // Line 10 from (0,0) to (4,0); arc 11 about (4,2) radius 2 from (4,0) to (6,2) share point 1.
    Sketch s;
    s.points = {{0, 0, 0}, {1, 4.1, 0.2}, {2, 6, 2}, {3, 4, 2.3}};
    s.entities = {{10, EntityKind::Line, 0, 1}, {11, EntityKind::Arc, 1, 2, 3, 2}};
    s.constraints = {{0, ConstraintKind::Fixed, {0}, "0,0"}, {1, ConstraintKind::Horizontal, {10}, {}}, {2, ConstraintKind::Tangent, {10, 11}, "+"}};
    const auto r = solve(s, e);
    u.check(r.status != SketchStatus::Redundant && r.status != SketchStatus::Conflicting && r.residual < 1e-12, "line and arc sharing an end point solve and are not Redundant");
    const QPointF d(s.points[1].x - s.points[0].x, s.points[1].y - s.points[0].y);
    const QPointF v(s.points[1].x - s.points[3].x, s.points[1].y - s.points[3].y);
    u.near(d.x() * v.x() + d.y() * v.y(), 0, 1e-12, "shared-point tangency is exact");
}
