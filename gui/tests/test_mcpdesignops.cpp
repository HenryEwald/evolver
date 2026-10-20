#include "unit.h"
#include "mcp/designops.h"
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
        QJsonObject{{"op","set_study"},{"refinements",1e30}}, QJsonObject{{"op","set_study"},{"tolerance",""}}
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
