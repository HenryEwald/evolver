#include "unit.h"
#include "mcp/designops.h"
#include "fluid/geometry.h"
#include "fluid/evaluator.h"
#include "fluid/fluidshape.h"
#include <QJsonDocument>

UNIT_SUITE(mcpDesignOps)
{
    using namespace Fluid;
    using namespace Mcp;
    auto d = FluidDesign::empty(); d.userText = "// retained user text\n";
    const auto initial = d.serialize();
    auto r = applyDesignOps(d,{});
    u.check(r.ok && r.failedIndex == -1 && r.error.isEmpty() && r.changed.isEmpty() && d.serialize() == initial,
            "empty op list preserves JSON bytes");
    for (const auto &op : QVector<QJsonObject>{
        {{"op","set_units"},{"length","m"}}, {{"op","set_parameter"},{"name","L"},{"value","1/2"}},
        {{"op","add_fluid"},{"name","Fuel"},{"density","800"}},
        {{"op","set_tension"},{"a","Water"},{"b","Air"},{"sigma","70"}},
        {{"op","set_gravity"},{"enabled",false}}, {{"op","set_mesh"},{"target_length","L/10"}},
        {{"op","set_study"},{"iterations",30}}}) {
        auto fresh = FluidDesign::empty();
        const auto edited = applyDesignOps(fresh,{op});
        u.check(edited.ok && edited.changed == QStringList{op["op"].toString()},"document operation works on fresh empty design");
    }
    const auto run = [&](const QJsonObject &op) { const auto result = applyDesignOps(d,{op}); u.check(result.ok,result.error); return result; };
    run({{"op","set_units"},{"length","m"},{"tension","N/m"},{"density","g/cm^3"},{"pressure","kPa"},{"force","N"},
         {"system","dimensionless"},{"length_scale","tank_radius"}});
    u.check(d.units.length == "m" && d.units.tension == "N/m" && d.units.density == "g/cm^3" && d.units.pressure == "kPa"
            && d.units.force == "N" && d.units.system == "dimensionless" && d.units.lengthScale == "tank_radius","unit fields stored");
    run({{"op","set_parameter"},{"name","radius"},{"value","2*pi"},{"runtime",true}});
    const auto parameterId = d.parameters[0].id;
    run({{"op","set_parameter"},{"name","radius"},{"value","3*pi"}});
    u.check(d.parameters.size() == 1 && d.parameters[0].id == parameterId && d.parameters[0].runtime
            && d.parameters[0].expression == "3*pi","parameter update preserves identity/runtime and expression");
    run({{"op","set_parameter"},{"name","radius"},{"value","3*pi"},{"runtime",false}});
    u.check(!d.parameters[0].runtime,"explicit runtime false applied");
    run({{"op","add_fluid"},{"name","Fuel"},{"density","rho_ref/2"},{"tension","sigma_ref"},{"source","test"}});
    u.check(d.fluids.size() == 3 && !d.fluids.last().ambient && d.fluids.last().density == "rho_ref/2"
            && d.fluids.last().tension == "sigma_ref" && d.fluids.last().source == "test","fluid expressions and metadata retained");
    run({{"op","set_tension"},{"a","Fuel"},{"b","Air"},{"sigma","sigma_ref/2"}});
    run({{"op","set_tension"},{"a","Air"},{"b","Fuel"},{"sigma","sigma_ref/3"}});
    u.check(d.tensions.size() == 1 && d.tensions[0].a == d.fluids.last().id && d.tensions[0].b == d.fluids[0].id
            && d.tensions[0].tension == "sigma_ref/3","interface names resolved; reverse pair updates existing tension");
    // empty() has no wall; exercise refusal there before adding a named wall fixture.
    auto noWall = FluidDesign::empty();
    u.check(!applyDesignOps(noWall,{QJsonObject{{"op","set_contact_angle"},{"fluid","Water"},{"wall","Tank"},{"degrees","90"}}}).ok,
            "contact angle on empty design refuses unknown wall");
    Feature wall; wall.id = Authoring::newAuthorId(); wall.name = "Tank"; wall.role = Role::Wall; d.features.append(wall);
    noWall.features.append(wall);
    u.check(applyDesignOps(noWall,{QJsonObject{{"op","set_contact_angle"},{"fluid","Water"},{"wall","Tank"},{"degrees","90"}}}).ok,
            "contact angle works on empty design with wall fixture");
    run({{"op","set_contact_angle"},{"fluid","Fuel"},{"wall","Tank"},{"degrees","theta"}});
    run({{"op","set_contact_angle"},{"fluid","Fuel"},{"wall","Tank"},{"degrees","theta+5"}});
    u.check(d.angles.size() == 1 && d.angles[0].fluid == d.fluids.last().id && d.angles[0].wall == wall.id
            && d.angles[0].degrees == "theta+5","contact angle names resolved and existing pair updated");
    run({{"op","set_gravity"},{"enabled",false},{"magnitude","g_ref"},{"bond","B"},
         {"direction",QJsonObject{{"x","sin(alpha)"},{"y","0"},{"z","-cos(alpha)"}}}});
    u.check(!d.gravity.enabled && d.gravity.magnitude == "g_ref" && d.gravity.bond == "B"
            && d.gravity.direction.x == "sin(alpha)" && d.gravity.direction.z == "-cos(alpha)","gravity expressions retained");
    run({{"op","set_gravity"},{"bond",""}});
    u.check(d.gravity.bond.isEmpty(),"optional Bond override can be cleared");
    run({{"op","set_mesh"},{"target_length","radius/10"},{"order","quadratic"}});
    u.check(d.mesh.targetLength == "radius/10" && d.mesh.order == "quadratic","mesh settings stored");
    run({{"op","set_study"},{"refinements",0},{"iterations",12},{"tolerance","eps/2"}});
    u.check(d.study.refinements == 0 && d.study.iterations == 12 && d.study.tolerance == "eps/2","study counts and expression stored");
    run({{"op","set_study"},{"convergence_iterations",10000}});
    u.check(d.study.convergenceIterations==10000 && d.study.tolerance=="eps/2","convergence workload changes without relaxing tolerance");
    run({{"op","set_study"},{"conjugate_gradient",true}});
    u.check(d.study.conjugateGradient&&d.toJson()["study"].toObject()["conjugate_gradient"].toBool(),"conjugate approach true retained in design outline");
    run({{"op","set_study"},{"conjugate_gradient",false}});
    u.check(!d.study.conjugateGradient&&!d.toJson()["study"].toObject().contains("conjugate_gradient"),"conjugate approach false restores omitted default");
    const auto beforeHessian=d.serialize();
    run({{"op","set_study"},{"hessian_interleave",true}});
    u.check(d.study.hessianInterleave&&d.toJson()["study"].toObject()["hessian_interleave"].toBool(),"experimental Hessian approach true retained in outline");
    const auto hessianBytes=d.serialize();
    r=applyDesignOps(d,{QJsonObject{{"op","set_parameter"},{"name","rollback_h1"},{"value","1"}},QJsonObject{{"op","set_study"},{"conjugate_gradient",true}}});
    u.check(!r.ok&&r.failedIndex==1&&r.changed.isEmpty()&&d.serialize()==hessianBytes,"CG enable against H1 rolls back the complete atomic operation list");
    run({{"op","set_study"},{"hessian_interleave",false},{"conjugate_gradient",true}});
    u.check(!d.study.hessianInterleave&&d.study.conjugateGradient,"one operation can explicitly switch from H1 to CG");
    const auto cgBytes=d.serialize();
    r=applyDesignOps(d,{QJsonObject{{"op","set_study"},{"hessian_interleave",true}}});
    u.check(!r.ok&&r.changed.isEmpty()&&d.serialize()==cgBytes,"H1 enable against CG is refused without mutation");
    run({{"op","set_study"},{"conjugate_gradient",false},{"hessian_interleave",true}});
    u.check(d.study.hessianInterleave&&!d.study.conjugateGradient,"one operation can explicitly switch from CG to H1");
    run({{"op","set_study"},{"hessian_interleave",false}});
    u.check(!d.study.hessianInterleave&&!d.toJson()["study"].toObject().contains("hessian_interleave")&&d.serialize()==beforeHessian,"H1 false restores exact omitted-default bytes");
    const auto beforeWindow=d.serialize();
    run({{"op","set_study"},{"fixed_scale_window",true}});
    u.check(d.study.fixedScaleWindow&&d.toJson()["study"].toObject()["fixed_scale_window"].toBool(),"F1 outline retains true");
    const auto windowBytes=d.serialize();
    for(const auto &alternative:QStringList{"conjugate_gradient","hessian_interleave"}) {
        r=applyDesignOps(d,{QJsonObject{{"op","set_parameter"},{"name","rollback_f1"},{"value","1"}},QJsonObject{{"op","set_study"},{alternative,true}}});
        u.check(!r.ok&&r.failedIndex==1&&r.changed.isEmpty()&&d.serialize()==windowBytes,"F1 conflict rolls back complete edit list");
    }
    for(const auto &bad:QVector<QJsonValue>{1,"true",QJsonValue::Null,QJsonArray{},QJsonObject{}}) {
        r=applyDesignOps(d,{QJsonObject{{"op","set_study"},{"fixed_scale_window",bad}}});
        u.check(!r.ok&&d.serialize()==windowBytes,"F1 edit rejects nonboolean atomically");
    }
    for(const auto &alternative:QStringList{"conjugate_gradient","hessian_interleave"}) {
        run({{"op","set_study"},{"fixed_scale_window",false},{alternative,true}});
        const auto otherBytes=d.serialize();r=applyDesignOps(d,{QJsonObject{{"op","set_study"},{"fixed_scale_window",true}}});
        u.check(!r.ok&&d.serialize()==otherBytes,"alternative approach refuses F1 without explicit switch");
        run({{"op","set_study"},{alternative,false},{"fixed_scale_window",true}});
    }
    run({{"op","set_study"},{"fixed_scale_window",false}});
    u.check(d.serialize()==beforeWindow,"F1 false restores exact default bytes");
    const auto unchanged = d;
    r = applyDesignOps(d,{QJsonObject{{"op","set_mesh"}},QJsonObject{{"op","set_gravity"}},QJsonObject{{"op","set_units"}},QJsonObject{{"op","set_study"}}});
    u.check(r.ok && r.changed.isEmpty() && d.serialize() == unchanged.serialize(),"optional-only no-ops preserve bytes");
    const QVector<QJsonValue> invalid{
        7, QJsonObject{}, QJsonObject{{"op","unknown"}},
        QJsonObject{{"op","set_units"},{"length","furlong"}}, QJsonObject{{"op","set_units"},{"system","other"}},
        QJsonObject{{"op","set_parameter"},{"name","radius"},{"value",2}},
        QJsonObject{{"op","set_parameter"},{"name","radius"},{"value","2"},{"runtime","yes"}},
        QJsonObject{{"op","add_fluid"},{"name","Fuel"},{"density","1"}},
        QJsonObject{{"op","add_fluid"},{"name","Other air"},{"density","1"},{"ambient",true}},
        QJsonObject{{"op","set_tension"},{"a","missing"},{"b","Air"},{"sigma","1"}},
        QJsonObject{{"op","set_tension"},{"a","Air"},{"b","Air"},{"sigma","1"}},
        QJsonObject{{"op","set_contact_angle"},{"fluid","missing"},{"wall","Tank"},{"degrees","90"}},
        QJsonObject{{"op","set_contact_angle"},{"fluid","Fuel"},{"wall",wall.id},{"degrees","90"}},
        QJsonObject{{"op","set_gravity"},{"enabled",1}},
        QJsonObject{{"op","set_gravity"},{"direction",QJsonObject{{"x","0"},{"y","0"},{"z",-1}}}},
        QJsonObject{{"op","set_gravity"},{"direction",QJsonObject{{"x","0"}}}},
        QJsonObject{{"op","set_mesh"},{"order","cubic"}}, QJsonObject{{"op","set_mesh"},{"target_lenght","2"}},
        QJsonObject{{"op","set_study"},{"iterations",-1}}, QJsonObject{{"op","set_study"},{"iterations",1.5}},
        QJsonObject{{"op","set_study"},{"refinements",1e30}}, QJsonObject{{"op","set_study"},{"tolerance",""}},
        QJsonObject{{"op","set_study"},{"convergence_iterations",0}}, QJsonObject{{"op","set_study"},{"convergence_iterations",1000001}},
        QJsonObject{{"op","set_study"},{"convergence_iterations",1.5}}, QJsonObject{{"op","set_study"},{"convergence_iterations","5000"}},
        QJsonObject{{"op","set_study"},{"conjugate_gradient","true"}}, QJsonObject{{"op","set_study"},{"conjugate_gradient",1}},
        QJsonObject{{"op","set_study"},{"hessian_interleave","true"}}, QJsonObject{{"op","set_study"},{"hessian_interleave",1}},
        QJsonObject{{"op","set_study"},{"hessian_interleave",QJsonValue::Null}}, QJsonObject{{"op","set_study"},{"hessian_interleave",QJsonArray{}}},
        QJsonObject{{"op","set_study"},{"hessian_interleave",QJsonObject{}}},
        QJsonObject{{"op","set_study"},{"hessian_interleave",true},{"conjugate_gradient",true}}
    };
    for (const auto &bad : invalid) {
        r = applyDesignOps(d,{QJsonObject{{"op","set_parameter"},{"name","new_parameter"},{"value","1"}},bad});
        u.check(!r.ok && r.failedIndex == 1 && !r.error.isEmpty() && r.changed.isEmpty() && d.sameDocument(unchanged),
                "failed op rolls back preceding edit, reports index, preserves user text");
    }
    auto ambiguous = d; ambiguous.fluids.append(d.fluids.last());
    u.check(!applyDesignOps(ambiguous,{QJsonObject{{"op","set_tension"},{"a","Fuel"},{"b","Air"},{"sigma","1"}}}).ok,
            "ambiguous fluid names refused");
    auto ambient = FluidDesign::empty(); ambient.fluids.clear();
    u.check(applyDesignOps(ambient,{QJsonObject{{"op","add_fluid"},{"name","Vacuum"},{"density","0"},{"ambient",true}}}).ok
            && ambient.ambient() && ambient.ambient()->name == "Vacuum","ambient can be added when absent");
    u.check(d.userText == "// retained user text\n","successful edits retain user-owned text");
}

UNIT_SUITE(mcpSketchOps)
{
    using namespace Fluid;
    using namespace Mcp;
    auto d=FluidDesign::empty();
    const QJsonArray rectangle{QJsonArray{0,0},QJsonArray{1,0},QJsonArray{1,2},QJsonArray{0,2}};
    auto r=applyDesignOps(d,{QJsonObject{{"op","add_sketch"},{"name","Vane"},{"plane","xz"},{"loops",QJsonArray{rectangle}}},
        QJsonObject{{"op","add_feature"},{"name","Blade"},{"kind","Plate"},{"role","Obstacle"},{"sketch","Vane"},
            {"dims",QJsonObject{{"thickness","zero"},{"copies","4"}}}}});
    u.check(r.ok && d.sketches.size()==1 && d.features.size()==1,"polygon sketch and feature created atomically: "+r.error);
    if(!r.ok)return;
    const auto id=d.sketches.first().id;
    u.check(d.features.first().sketch==id && d.sketches.first().plane==SketchPlane::XZ,"sketch attached by resolved identity");
    r=applyDesignOps(d,{QJsonObject{{"op","update_sketch"},{"name","Vane"},{"plane","yz"},{"offset","1"},{"loops",QJsonArray{rectangle}}}});
    u.check(r.ok && d.sketches.first().id==id && d.features.first().sketch==id && d.sketches.first().offset=="1","update preserves references");
    const auto before=d.serialize();
    for(const auto &bad:QVector<QJsonObject>{
        {{"op","add_sketch"},{"name","Vane"},{"plane","xy"},{"loops",QJsonArray{rectangle}}},
        {{"op","add_sketch"},{"name","Broken"},{"plane","bad"},{"loops",QJsonArray{rectangle}}},
        {{"op","add_sketch"},{"name","Broken"},{"plane","xy"},{"loops",QJsonArray{QJsonArray{QJsonArray{0,0},QJsonArray{1,1},QJsonArray{2,2}}}}},
        {{"op","add_sketch"},{"name","Repeated"},{"plane","xy"},{"loops",QJsonArray{QJsonArray{QJsonArray{0,0},QJsonArray{1,0},QJsonArray{1,1},QJsonArray{0,0}}}}},
        {{"op","update_feature"},{"name","Blade"},{"sketch","Missing"}}}) {
        r=applyDesignOps(d,{QJsonObject{{"op","set_parameter"},{"name","must_rollback"},{"value","2"}},bad});
        u.check(!r.ok && d.serialize()==before,"invalid sketch operation rolls back entire batch");
    }
    const QJsonArray hole{QJsonArray{0.2,0.2},QJsonArray{0.8,0.2},QJsonArray{0.8,0.8},QJsonArray{0.2,0.8}};
    r=applyDesignOps(d,{QJsonObject{{"op","add_sketch"},{"name","Annulus"},{"plane","xy"},{"loops",QJsonArray{rectangle,hole}}}});
    u.check(r.ok && d.sketches.last().points.size()==8,"closed hole loop supported: "+r.error);
    const auto ambient=d.fluids.first().id;
    r=applyDesignOps(d,{QJsonObject{{"op","update_fluid"},{"name",d.fluids.first().name},{"rename","LOX"},{"density","1141"},{"tension","0"}}});
    u.check(r.ok&&d.fluids.first().id==ambient&&d.fluids.first().ambient&&d.fluids.first().name=="LOX","ambient fluid edits preserve material identity and role");
    const auto saved=d.serialize();
    r=applyDesignOps(d,{QJsonObject{{"op","update_fluid"},{"name","LOX"},{"rename",d.fluids.last().name}}});
    u.check(!r.ok&&d.serialize()==saved,"duplicate fluid rename refused atomically");
}

UNIT_SUITE(mcpDesignOps2)
{
    using namespace Fluid; using namespace Mcp;
    auto d = FluidDesign::empty(); d.userText = "// retained\n";
    const QJsonObject origin{{"x","L/2"},{"y","0"},{"z","1"}};
    const auto run = [&](QJsonObject op) { auto r = applyDesignOps(d,{op}); u.check(r.ok,r.error); return r; };
    run({{"op","add_feature"},{"kind","DomedTank"},{"name","Tank"},{"role","Wall"},
         {"dims",QJsonObject{{"radius","10"},{"length","0"},{"low_aspect","1"},{"high_aspect","1"},{"wall","1"}}}});
    run({{"op","add_feature"},{"kind","Sphere"},{"name","Bubble"},{"role","Gas"},{"fluid","Air"},
         {"dims",QJsonObject{{"radius","2"}}},{"rotation",QJsonObject{{"axis",QJsonObject{{"x","0"},{"y","1"},{"z","0"}}},{"degrees","alpha"}}}});
    const auto tankId = d.features[0].id, gasId = d.features[1].id;
    u.check(d.features[0].kind == FeatureKind::DomedTank && d.features[0].role == Role::Wall && d.features[1].role == Role::Gas
            && d.features[1].fluid == d.fluids[0].id && d.features[1].rotationDegrees == "alpha","feature enums and fluid names resolve with expression rotation");
    u.check(d.features[0].convex && !d.features[1].convex,"D-270: add_feature makes a new curved tank wall CONVEX only");
    const auto beforeSeed = d;
    run({{"op","move_seed"},{"name","Bubble"},{"origin",origin}});
    auto expected = beforeSeed; expected.features[1].origin = {"L/2","0","1"};
    u.check(d.sameDocument(expected),"move_seed changes only Gas origin, including expressions");
    run({{"op","update_feature"},{"name","Tank"},{"dims",QJsonObject{{"radius","R"}}}});
    u.check(d.features[0].id == tankId && d.features[0].dims["radius"] == "R" && d.features[0].dims["length"] == "0",
            "partial dimension update retains identity and other keys");
    run({{"op","update_feature"},{"name","Tank"},{"dims",QJsonObject{{"radius","10"}}}});
    run({{"op","suppress_feature"},{"name","Bubble"},{"suppressed",true}});
    u.check(d.features[1].suppressed,"explicit suppression applied");
    run({{"op","suppress_feature"},{"name","Bubble"},{"suppressed",false}});
    run({{"op","set_role"},{"name","Bubble"},{"role","Liquid"},{"fluid","Water"}});
    u.check(d.features[1].id == gasId && d.features[1].role == Role::Liquid && d.features[1].fluid == d.fluids[1].id,"role changes preserve identity and resolve material");
    run({{"op","set_fill"},{"tank","Tank"},{"fluid","Water"},{"fill",0.25}});
    QString why; auto gui = tankFill(d,tankId,d.fluids[1].id,"0.25",true,&why);
    u.check(gui.has_value(),"shared GUI fill succeeds");
    if (gui) { auto compare = d; gui->id = d.features.last().id; compare.features.last() = *gui;
        u.check(compare.sameDocument(d),"liquid fill feature exactly matches GUI helper"); }
    const auto fillId = d.features.last().id;
    run({{"op","set_fill"},{"tank","Tank"},{"fluid","Water"},{"fill","1/2"}});
    u.check(d.features.size() == 3 && d.features.last().id == fillId,"repeated set_fill updates deterministic fill name retaining ID");
    // The GUI helper infers Gas when the chosen material is lighter than ambient.
    auto gasDesign = d; gasDesign.features.removeLast();
    gasDesign.fluids[0].ambient = false; gasDesign.fluids[1].ambient = true;
    auto result = applyDesignOps(gasDesign,{QJsonObject{{"op","set_fill"},{"tank","Tank"},{"fluid","Air"},{"fill",0.75}}});
    Evaluator eval(gasDesign); const auto volume = eval.value(gasDesign.features.last().dims.value("target_volume"),&why);
    u.check(result.ok && gasDesign.features.last().role == Role::Gas && volume.has_value(),"liquid fraction complemented for gas material");
    if (volume) u.near(*volume,(4.0/3)*std::acos(-1.0)*1000*0.25,1e-10,"gas occupies one quarter of spherical tank for 75 percent liquid");
    const auto refuses = [&](FluidDesign base, const QString &tankName, const QString &fluidName, const QString &fraction) {
        const auto before = base; QString message;
        const Feature *tank = nullptr; const FluidSpec *material = nullptr;
        for (const auto &f : base.features) if (f.name == tankName) tank = &f;
        for (const auto &f : base.fluids) if (f.name == fluidName) material = &f;
        const auto direct = tankFill(base,tank ? tank->id : Id{},material ? material->id : Id{},fraction,true,&message);
        const auto r = applyDesignOps(base,{QJsonObject{{"op","set_fill"},{"tank",tankName},{"fluid",fluidName},{"fill",fraction}}});
        u.check(!direct && !r.ok && r.error == message && base.sameDocument(before),"fill refusal exactly matches GUI helper: " + message);
    };
    refuses(d,"missing","Water","0.5"); refuses(d,"Tank","missing","0.5"); refuses(d,"Tank","Air","0.5");
    refuses(d,"Tank","Water","0"); refuses(d,"Tank","Water","1"); refuses(d,"Tank","Water","-0.1");
    auto suppressed = d; suppressed.features[0].suppressed = true; refuses(suppressed,"Tank","Water","0.5");
    auto flat = d; flat.features[0].dims["low_aspect"] = "0"; flat.features[0].dims["high_aspect"] = "0";
    refuses(flat,"Tank","Water","0.5");
    const QVector<QJsonObject> bad{
        {{"op","move_seed"},{"name","Tank"},{"origin",origin}}, {{"op","update_feature"},{"name","unknown"}},
        {{"op","add_feature"},{"name","Tank"},{"kind","Sphere"},{"role","Gas"},{"dims",QJsonObject{}}},
        {{"op","add_feature"},{"name","X"},{"kind","sphere"},{"role","Gas"},{"dims",QJsonObject{}}},
        {{"op","add_feature"},{"name","X"},{"kind","Sphere"},{"role","Gas"},{"fluid","unknown"},{"dims",QJsonObject{}}},
        {{"op","update_feature"},{"name","Bubble"},{"dims",QJsonObject{{"radius",2}}}},
        {{"op","update_feature"},{"name","Bubble"},{"rotation",QJsonObject{{"degrees","90"}}}},
        {{"op","set_role"},{"name","Bubble"},{"role","vapor"}}, {{"op","suppress_feature"},{"name","Tank"},{"suppressed",1}},
        {{"op","suppress_feature"},{"name","Tank"}}, {{"op","delete_feature"},{"name","missing"}},
        {{"op","set_fill"},{"tank","Tank"},{"fluid","Water"},{"fill",true}}
    };
    for (const auto &op : bad) {
        const auto before = d;
        result = applyDesignOps(d,{QJsonObject{{"op","suppress_feature"},{"name","Tank"},{"suppressed",true}},op});
        u.check(!result.ok && result.failedIndex == 1 && result.changed.isEmpty() && d.sameDocument(before),"feature failure atomically rolls back batch");
    }
    Feature constraint; constraint.id = Authoring::newAuthorId(); constraint.name = "limit"; constraint.role = Role::Constraint;
    constraint.dims["applies_to"] = gasId; d.features.append(constraint); d.sweep.body = gasId;
    run({{"op","delete_feature"},{"name","Bubble"}});
    u.check(!d.feature(gasId) && d.features.last().suppressed && d.sweep.body.isEmpty(),"deletion cleans references and prevents constraint widening");
    d.angles.append({d.fluids[1].id,tankId,"90"});
    run({{"op","delete_feature"},{"name","Tank"}});
    u.check(!d.feature(tankId) && d.angles.isEmpty() && d.userText == "// retained\n","delete removes wall contacts and retains user text");
    auto roleDesign = beforeSeed;
    roleDesign.angles.append({roleDesign.fluids[1].id,tankId,"90"});
    roleDesign.features.append(constraint); roleDesign.sweep.body = gasId;
    result = applyDesignOps(roleDesign,{QJsonObject{{"op","set_role"},{"name","Tank"},{"role","Ghost"}},
                                      QJsonObject{{"op","set_role"},{"name","Bubble"},{"role","Wall"}}});
    u.check(result.ok && roleDesign.angles.isEmpty() && roleDesign.features.last().suppressed && roleDesign.sweep.body.isEmpty()
            && roleDesign.features[1].fluid.isEmpty(),"role changes clean contact, target, sweep and material references");
}
UNIT_SUITE(mcpDesignOpsChannels)
{
    using namespace Fluid;
    using namespace Mcp;
    auto d = FluidDesign::empty(); d.gravity.enabled = false;
    Sketch circle; circle.id = Authoring::newAuthorId(); circle.name = "Profile"; circle.points = {{0,0,0}};
    SketchEntity e; e.id = 0; e.kind = EntityKind::Circle; e.centre = 0; e.radius = 1; circle.entities = {e}; d.sketches = {circle};
    Sketch open; open.id = Authoring::newAuthorId(); open.name = "Open"; open.points = {{0,0,0},{1,1,0}};
    SketchEntity line; line.id = 0; line.kind = EntityKind::Line; line.a = 0; line.b = 1; open.entities = {line}; d.sketches.append(open);
    const auto ok = [&](const QJsonObject &op) { const auto r = applyDesignOps(d,{op}); u.check(r.ok && r.changed == QStringList{op["op"].toString()},op["op"].toString() + ": " + r.error); return r.ok; };
    const auto refused = [&](const QJsonObject &op, const QString &name) { const auto before = d; const auto r = applyDesignOps(d,{op}); u.check(!r.ok && d.sameDocument(before) && !r.error.isEmpty(),name + ": " + r.error); };
    ok({{"op","tube_wall"},{"sketch","Profile"},{"name","Tube"},{"contact_angle","30"},{"symmetric",true},{"display_length","6"}});
    const auto *tube = d.features.isEmpty() ? nullptr : &d.features.last();
    u.check(tube && tube->kind == FeatureKind::Extrude && tube->role == Role::Wall && tube->dims.value("tube") == "inside"
            && tube->dims.value("extent") == "infinite" && tube->dims.value("display_length") == "6" && tube->symmetric,"tube wall is an infinite inside Extrude Wall");
    u.check(tube && d.angles.size() == 1 && d.angles[0].wall == tube->id && d.angles[0].degrees == "30" && d.angles[0].fluid == d.fluids[1].id,"contact angle for the liquid");
    const Id tubeId = tube ? tube->id : Id{};
    ok({{"op","tube_wall"},{"sketch",circle.id},{"name","Short"},{"extent","5"}});
    u.check(d.features.last().distance == "5" && !d.features.last().dims.contains("extent"),"finite extent is the extrude distance; sketch found by id");
    refused({{"op","tube_wall"},{"sketch","Open"},{"name","Bad"}},"non-closed sketch refused");
    refused({{"op","tube_wall"},{"sketch","Missing"},{"name","Bad"}},"unknown sketch refused");
    refused({{"op","tube_wall"},{"sketch","Profile"},{"name","Tube"}},"duplicate wall name refused");
    ok({{"op","place_fluid"},{"shape","plug"},{"host","Tube"},{"volume","4"},{"anchor_w","0"}});
    const auto first = d.features.last();
    u.check(first.kind == FeatureKind::FluidShape && first.role == Role::Liquid && first.fluid == d.fluids[1].id && first.name == "Plug 1"
            && first.dims.value("host") == tubeId && first.dims.value("volume") == "4" && !first.suppressed,"plug placed with a default name");
    ok({{"op","place_fluid"},{"shape","sleeve"},{"host",tubeId},{"volume","3"},{"volume_mode","normalized"},{"thickness","0.2"},{"name","Annulus"}});
    u.check(d.feature(first.id) && d.feature(first.id)->suppressed && !d.features.last().suppressed && d.features.last().dims.value("volume_mode") == "normalized","other shapes on the host are suppressed (CC-20)");
    ok({{"op","place_fluid"},{"shape","blob"},{"host","Tube"},{"centre",QJsonObject{{"x","0"},{"y","0.5"},{"z","0"}}},{"radius","0.4"},{"suppress_others",false}});
    u.check(d.features.last().dims.value("centre") == "0,0.5,0" && !d.features[d.features.size()-2].suppressed,"blob centre stored; suppress_others false keeps the others");
    refused({{"op","place_fluid"},{"shape","plug"},{"host","Missing"},{"volume","1"}},"unknown host refused");
    refused({{"op","place_fluid"},{"shape","plug"},{"host","Short"},{"volume","1"},{"name","Annulus"}},"duplicate shape name refused");
    refused({{"op","place_fluid"},{"shape","puddle"},{"host","Tube"},{"volume","1"}},"unknown shape refused");
    refused({{"op","place_fluid"},{"shape","drop"},{"host","Tube"}},"drop without volume refused");
    refused({{"op","place_fluid"},{"shape","plug"},{"host","Tube"},{"volume","1"},{"volume_mode","litres"}},"unknown volume mode refused");
    ok({{"op","report_scales"},{"length","2*1"},{"label","D"}});
    u.check(d.reportScales.length == "2*1" && d.reportScales.label == "D","report scales set");
    ok({{"op","report_scales"},{"length",""}});
    u.check(d.reportScales.isDefault(),"empty length removes report scales");
    ok({{"op","regime_settings"},{"settings",QJsonObject{{"families",QJsonArray{first.id}},{"angles","10, 30, 50"},{"seed_volumes",QJsonObject{{first.id,"4, 5"}}}}}});
    u.check(d.regime.families == QStringList{first.id} && d.regime.angles == "10, 30, 50","regime settings set");
    refused({{"op","regime_settings"},{"settings",QJsonObject{{"angles","10:x:80"}}}},"bad angle list syntax refused");
    refused({{"op","regime_settings"},{"settings",QJsonObject{{"seed_volumes",QJsonObject{{first.id,"4;5"}}}}}},"bad seed list refused");
    refused({{"op","regime_settings"},{"settings",QJsonObject{{"families",QJsonArray{tubeId}}}}},"non-FluidShape family refused");
    refused({{"op","regime_settings"},{"settings",QJsonObject{{"stage","both"}}}},"bad stage refused");
    auto two = d; two.fluids.append(two.fluids[1]); two.fluids.last().id = Authoring::newAuthorId(); two.fluids.last().name = "Oil";
    ok({{"op","add_sketch"},{"name","Round"},{"plane","xy"},{"circle",QJsonObject{{"centre",QJsonArray{0,0}},{"radius",1}}}});
    ok({{"op","add_sketch"},{"name","Oval"},{"plane","xy"},{"ellipse",QJsonObject{{"centre",QJsonArray{0,0}},{"major",QJsonArray{2,0}},{"minor",1}}}});
    ok({{"op","tube_wall"},{"sketch","Round"},{"name","Round tube"}}); ok({{"op","tube_wall"},{"sketch","Oval"},{"name","Oval tube"}});
    {   Feature probe; probe.dims["host"] = d.features.last().id; QString why; const auto host = fluidShapeHost(d,probe,&why);
        u.check(host && host->shape == PrismProfile::Shape::Ellipse,"ellipse sketch makes an ellipse tube profile: " + why); }
    refused({{"op","add_sketch"},{"name","Thin"},{"plane","xy"},{"ellipse",QJsonObject{{"centre",QJsonArray{0,0}},{"major",QJsonArray{1,0}},{"minor",2}}}},"minor above major refused");
    refused({{"op","add_sketch"},{"name","Both"},{"plane","xy"},{"circle",QJsonObject{{"centre",QJsonArray{0,0}},{"radius",1}}},{"loops",QJsonArray{}}},"circle with loops refused");
    refused({{"op","add_sketch"},{"name","Flat"},{"plane","xy"},{"circle",QJsonObject{{"centre",QJsonArray{0,0}},{"radius",0}}}},"zero radius refused");
    u.check(!applyDesignOps(two,{QJsonObject{{"op","place_fluid"},{"shape","plug"},{"host","Tube"},{"volume","1"}}}).ok,"two liquids make the liquid ambiguous");
}
