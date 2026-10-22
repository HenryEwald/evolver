#include "tools_physics.h"
#include "schema.h"
#include "../fluid/orbit.h"
#include "../fluid/units.h"
#include "../fluid/oracles.h"
#include <cmath>
#include <limits>
namespace Mcp {
void registerPhysicsTools(ToolRegistry &tools)
{
    const auto number=[](const QString &description) { return prop("number",description); };
    const QMap<QString,QJsonObject> inputs{
        {"acceleration_compute",objectSchema({{"body",enumProp({"Earth","Moon","Mars","custom"},"Default Earth; custom requires mu and body_radius unless omega is explicit")},
            {"mu",number("Gravitational parameter [m^3/s^2]")},{"body_radius",number("Body radius [m]")},
            {"altitude",number("Altitude [m], default 320000")},{"omega",number("Explicit angular rate [rad/s], overrides orbit")},
            {"rho",number("Density contrast [kg/m^3], default 1")},{"sigma",number("Surface tension [N/m], default 1")},
            {"length",number("Distance and characteristic radius [m], default 1")}}, {})},
        {"scales_compute",objectSchema({{"sigma",number("Reference tension [N/m]")},{"rho_liquid",number("Liquid density [kg/m^3]")},
            {"rho_ambient",number("Ambient density [kg/m^3], default 0")},{"g",number("Acceleration magnitude [m/s^2]")},
            {"gravity_on",prop("boolean","Default true")},{"volume",number("Total volume [m^3]")}}, {"sigma","rho_liquid","g","volume"})},
        {"oracle_solve",objectSchema({{"kind",enumProp({"spherical_cap","tube_meniscus","slot_meniscus"},"Analytic reference; not a simulated result")},
            {"volume",number("Volume in model units cubed")},{"theta_degrees",number("Contact angle in degrees")},
            {"tube_radius",number("Tube radius in model units")},{"B",number("Slot coefficient in model units^-3")},
            {"L",number("Slot half-width in model units, default 1")}}, {"kind"})}};
    const QMap<QString,QString> descriptions{
        {"acceleration_compute","Compute orbit rate, radial gradient acceleration and Bond references from SI inputs. Defaults use Earth at 320 km and unit density contrast, tension and length."},
        {"scales_compute","Compute capillary or volume reference scales and the uniform Bond number from SI inputs."},
        {"oracle_solve","Evaluate a spherical-cap, concave tube-meniscus or slot-meniscus reference. Cap and tube references assume unit surface tension and no gravity."}};
    for(auto it=inputs.begin();it!=inputs.end();++it) {
        ToolSpec spec; spec.name=it.key(); spec.title=it.key(); spec.toolset="physics";
        spec.description=descriptions[spec.name]; spec.inputSchema=it.value(); spec.readOnly=true; spec.idempotent=true;
        spec.outputSchema=objectSchema({{"values",prop("object",{})},{"units",prop("object",{})},
            {"source",prop("string",{})},{"assumptions",prop("string",{})}}, {"values","units","source","assumptions"});
        const auto name=spec.name; const auto schema=spec.inputSchema;
        spec.handler=[name,schema](const QJsonObject &a,ToolContext ctx,ToolReply reply) {
            const auto fail=[&](const QString &why) { reply({{{"error",why}},why,{},true}); };
            QString why; if(!validateArgs(schema,a,&why)) { fail(why); return; }
            if(ctx.cancelled()) { fail("Cancelled"); return; }
            for(auto i=a.begin();i!=a.end();++i) if(i.value().isDouble() && !std::isfinite(i.value().toDouble())) { fail("Nonfinite input: "+i.key()); return; }
            const auto n=[&](const QString &key,double fallback=0) { return a.value(key).toDouble(fallback); };
            QJsonObject values,units; QString assumptions;
            if(name=="acceleration_compute") {
                const QString body=a.value("body").toString("Earth");
                double mu=std::numeric_limits<double>::quiet_NaN(),radius=mu;
                for(const auto &b:Fluid::orbitBodies()) if(b.name==body) { mu=b.mu; radius=b.radius; }
                mu=n("mu",mu); radius=n("body_radius",radius);
                const double altitude=n("altitude",320e3),rho=n("rho",1),sigma=n("sigma",1),length=n("length",1);
                if(altitude<0 || rho<0 || sigma<=0 || length<=0 || (a.contains("mu") && mu<=0)
                    || (a.contains("body_radius") && radius<=0)) { fail("Invalid physical input"); return; }
                const double omega=a.contains("omega") ? n("omega") : Fluid::orbitOmega(mu,radius,altitude);
                if(!std::isfinite(omega) || omega<0) { fail("Valid orbit inputs or explicit nonnegative omega required"); return; }
                const double acceleration=Fluid::gradientAcceleration(omega,length);
                values={{"omega",omega},{"a_gg",acceleration},{"bo_gg",Fluid::gradientBond(rho,length,sigma,omega)},
                    {"uniform_equivalent_bond",Fluid::bond(rho,acceleration,length,sigma)}};
                units={{"omega","rad/s"},{"a_gg","m/s^2"},{"bo_gg","1"},{"uniform_equivalent_bond","1"}};
                assumptions="Radial reference: a_gg=3*omega^2*length; bo_gg=3*rho*omega^2*length^3/(4*sigma); uniform_equivalent_bond=4*bo_gg. Explicit omega overrides orbit inputs.";
            } else if(name=="scales_compute") {
                const double sigma=n("sigma"),rho=n("rho_liquid"),ambient=n("rho_ambient"),g=n("g"),volume=n("volume");
                if(sigma<=0 || rho<0 || ambient<0 || g<0 || volume<=0) { fail("Invalid scale input"); return; }
                const bool on=a.value("gravity_on").toBool(true);
                const auto s=Fluid::scales(sigma,rho,ambient,g,on,volume);
                values={{"sigma0",s.sigma0},{"L0",s.L0},{"g",s.g},{"capillary",s.capillary},
                    {"bond",Fluid::bond(rho-ambient,on?g:0,s.L0,sigma)}};
                units={{"sigma0","N/m"},{"L0","m"},{"g","m/s^2"},{"capillary","1"},{"bond","1"}};
                assumptions="Capillary length when gravity is enabled and density contrast positive; otherwise cube root of volume. Bond is zero when gravity is disabled.";
            } else {
                const QString kind=a.value("kind").toString();
                const QStringList allowed=kind=="slot_meniscus" ? QStringList{"kind","B","L"} :
                    kind=="tube_meniscus" ? QStringList{"kind","volume","theta_degrees","tube_radius"} : QStringList{"kind","volume","theta_degrees"};
                for(auto i=a.begin();i!=a.end();++i) if(!allowed.contains(i.key())) { fail("Argument does not apply to "+kind+": "+i.key()); return; }
                if(kind=="slot_meniscus") {
                    if(!a.contains("B") || n("L",1)<=0) { fail("Slot requires B and positive L"); return; }
                    values={{"rise",Fluid::slotMeniscusRise(n("B"),n("L",1))}}; units={{"rise","model_length"}};
                    assumptions="Slot law uses the supplied B; pass twice B for the published gradient coefficient. Singularity is refused.";
                } else {
                    const double v=n("volume"),theta=n("theta_degrees",-1);
                    if(v<=0 || theta<0 || theta>=180 || (kind=="spherical_cap" && theta==0)) { fail("Positive volume and valid contact angle required (cap: 0<theta<180; tube: 0<=theta<90)"); return; }
                    if(kind=="spherical_cap") {
                        const auto s=Fluid::sphericalCap(v,theta);
                        values={{"radius",s.R},{"height",s.height},{"footprint",s.footprint},{"energy",s.energy},{"pressure",s.pressure}};
                        units={{"radius","model_length"},{"height","model_length"},{"footprint","model_length"}};
                    } else {
                        if(n("tube_radius")<=0 || theta>=90) { fail("Tube requires positive tube_radius and theta_degrees<90"); return; }
                        const auto s=Fluid::tubeMeniscus(n("tube_radius"),v,theta);
                        values={{"cap_radius",s.capRadius},{"sagitta",s.sagitta},{"contact_height",s.contactHeight},{"energy",s.energy},{"pressure",s.pressure}};
                        units={{"cap_radius","model_length"},{"sagitta","model_length"},{"contact_height","model_length"}};
                    }
                    units["energy"]="sigma*model_length^2"; units["pressure"]="sigma/model_length";
                    assumptions="Analytic no-gravity reference with sigma=1; tube floor energy constant excluded.";
                }
            }
            for(auto i=values.begin();i!=values.end();++i) if(i.value().isDouble() && !std::isfinite(i.value().toDouble())) { fail("Reference is singular or overflows"); return; }
            for(auto i=values.begin();i!=values.end();++i) if(i.value().isDouble()) i.value()=compactNumber(QString::number(i.value().toDouble(),'g',17),false);
            reply({{{"values",values},{"units",units},{"source","analytic_reference"},{"assumptions",assumptions}},"Computed analytic reference.",{},false});
        };
        tools.add(std::move(spec));
    }
}
}
