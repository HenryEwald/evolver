#include "unit.h"
#include "mcp/tools_physics.h"
#include "mcp/designops.h"
#include "mcp/schema.h"
#include <QJsonArray>
UNIT_SUITE(mcpPhysics)
{
    Mcp::ToolRegistry tools; Mcp::registerPhysicsTools(tools);
    auto call=[&](const QString &name,const QJsonObject &a) {
        Mcp::ToolResult result; bool replied=false;
        tools.find(name)->handler(a,{},[&](const Mcp::ToolResult &r) { result=r; replied=true; });
        u.check(replied,"pure helper replies synchronously");
        if(!result.isError) { QString why; u.check(Mcp::validateArgs(tools.find(name)->outputSchema,result.structured,&why),"result matches output schema"); }
        return result;
    };
    for(const auto &entry:QVector<QPair<QJsonObject,double>>{
        {{{"body","Earth"},{"altitude",320e3}},1.153539e-3},
        {{{"body","Earth"},{"altitude",80e3}},1.218507e-3},
        {{{"body","Moon"},{"altitude",50e3}},9.26790e-4},
        {{{"body","Mars"},{"body_radius",3390e3},{"altitude",125e3}},9.93066e-4}}) {
        const auto r=call("acceleration_compute",entry.first);
        u.check(!r.isError,"preset reference succeeds");
        u.near(r.structured["values"].toObject()["omega"].toDouble(),entry.second,entry.second*1e-6,"four orbit references relative1e-6");
    }
    auto r=call("acceleration_compute",{{"body","custom"},{"omega",2},{"rho",4},{"sigma",3},{"length",5}});
    auto v=r.structured["values"].toObject();
    u.near(v["a_gg"].toDouble(),60,0,"explicit angular rate acceleration");
    u.near(v["bo_gg"].toDouble(),500,0,"legacy Bond reference");
    u.near(v["uniform_equivalent_bond"].toDouble(),2000,0,"uniform equivalent normalization explicit");
    for(const auto &bad:QVector<QJsonObject>{{{"body","custom"}},{{"body","Pluto"}},{{"omega",-1}},{{"sigma",0}},{{"length",0}},{{"altitude",-1}},{{"mu",0}},{{"omega","2"}},{{"typo",1}},{{"omega",1e300}}})
        u.check(call("acceleration_compute",bad).isError,"invalid/overflow inputs refused");
    r=call("scales_compute",{{"sigma",8},{"rho_liquid",3},{"rho_ambient",1},{"g",4},{"volume",27}});
    v=r.structured["values"].toObject(); u.near(v["L0"].toDouble(),1,0,"capillary length"); u.near(v["bond"].toDouble(),1,0,"capillary Bond");
    r=call("scales_compute",{{"sigma",8},{"rho_liquid",3},{"g",4},{"volume",27},{"gravity_on",false}});
    v=r.structured["values"].toObject(); u.near(v["L0"].toDouble(),3,0,"volume scale"); u.near(v["bond"].toDouble(),0,0,"disabled field Bond");
    u.check(call("scales_compute",{{"sigma",0},{"rho_liquid",3},{"g",4},{"volume",27}}).isError,"zero tension refused");
    r=call("oracle_solve",{{"kind","spherical_cap"},{"volume",2*M_PI/3},{"theta_degrees",90}});
    v=r.structured["values"].toObject(); u.near(v["radius"].toDouble(),1,1e-9,"hemisphere radius"); u.near(v["pressure"].toDouble(),2,1e-9,"hemisphere pressure");
    r=call("oracle_solve",{{"kind","tube_meniscus"},{"volume",4},{"theta_degrees",60},{"tube_radius",1}});
    v=r.structured["values"].toObject(); u.near(v["cap_radius"].toDouble(),2,1e-9,"tube curvature"); u.near(v["pressure"].toDouble(),-1,1e-9,"concave pressure");
    r=call("oracle_solve",{{"kind","tube_meniscus"},{"volume",4},{"theta_degrees",0},{"tube_radius",1}});
    u.check(!r.isError,"complete wetting tube reference remains available");
    r=call("oracle_solve",{{"kind","slot_meniscus"},{"B",0.3*3*std::sqrt(3.0)}});
    u.near(r.structured["values"].toObject()["rise"].toDouble(),0.20111774791850137,1e-10,"fixed Task29 slot reference");
    for(const auto &bad:QVector<QJsonObject>{{{"kind","slot_meniscus"},{"B",6}},{{"kind","slot_meniscus"}},{{"kind","spherical_cap"},{"volume",1},{"theta_degrees",180}},
        {{"kind","tube_meniscus"},{"volume",1},{"theta_degrees",90},{"tube_radius",1}},{{"kind","slot_meniscus"},{"B",0},{"volume",1}}})
        u.check(call("oracle_solve",bad).isError,"oracle domain/mismatched arguments refused");
    auto d=Fluid::FluidDesign::empty();
    const QJsonObject vector{{"x","x0"},{"y","0"},{"z","1"}};
    QJsonObject op{{"op","set_acceleration"},{"model","both"},{"body","custom"},{"mu","mu0"},{"body_radius","R0"},
        {"altitude","h0"},{"omega","omega0"},{"axis",vector},{"normal",vector},{"cm",vector},{"coefficient","published"},{"tidal","full"}};
    u.check(Mcp::applyDesignOps(d,{op}).ok,"all acceleration fields accepted as expressions");
    auto expected=op; expected.remove("op"); u.check(d.toJson()["acceleration"].toObject()==expected,"all snake_case fields stored exactly");
    QString why; const auto back=Fluid::FluidDesign::fromJson(d.toJson(),&why);
    u.check(back && back->serialize()==d.serialize(),"acceleration document round trip");
    const auto changed=d.serialize();
    for(const auto &bad:QVector<QJsonObject>{{{"op","set_acceleration"},{"model","bad"}},{{"op","set_acceleration"},{"bodyRadius","1"}},
        {{"op","set_acceleration"},{"axis",QJsonObject{{"x","1"}}}},{{"op","set_acceleration"},{"omega",3}}})
        u.check(!Mcp::applyDesignOps(d,{QJsonObject{{"op","set_acceleration"},{"altitude","2"}},bad}).ok && d.serialize()==changed,"invalid edit rolls back whole transaction");
    auto defaults=Fluid::FluidDesign::empty(); const auto baseline=defaults.serialize();
    u.check(Mcp::applyDesignOps(defaults,{QJsonObject{{"op","set_acceleration"},{"model",""},{"omega",""},{"mu",""},{"body_radius",""}}}).ok && defaults.serialize()==baseline,"optional expressions can be cleared without adding default block");
    tools.setEnabledToolsets({"core"}); u.check(!tools.find("acceleration_compute"),"physics toolset filter");
}
