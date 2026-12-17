#include "unit.h"
#include "fluid/results.h"
#include <QJsonArray>
#include "fluidfixture.h"
#include <QFile>
UNIT_SUITE(fluidResults) {
    Fluid::GeneratedStudy s;s.scales={0.07,0.002,0,false};s.bodyNames["1"]="Drop";
    Fluid::GeneratedStudy::Wall wall;wall.label="1";wall.body="1";wall.name="Plate";wall.area="wet";wall.length="line";wall.tension="sigma";s.reportWalls={wall};
    const double r=2;
    QJsonObject state{{"bodies",QJsonArray{QJsonObject{{"ordinal","1"},{"volume","1"},{"target_volume","1"},{"pressure","0.5"}}}},
        {"quantities",QJsonArray{QJsonObject{{"name","wet"},{"value",QString::number(M_PI*r*r,'g',17)}},QJsonObject{{"name","line"},{"value",QString::number(2*M_PI*r,'g',17)}}}},
        {"parameters",QJsonArray{QJsonObject{{"name","sigma"},{"value","1"}}}},{"total_energy","3"}};
    Fluid::ReportResult report;report.walls.append({"1","1",90,90,90,2*M_PI*r,2*M_PI*r});report.bodies.append({"1",2});
    const auto physical=Fluid::toPhysical(s,state,report);
    u.near(physical.walls.value(0).normalForce,-M_PI*r*s.scales.sigma0*s.scales.L0,1e-18,"planar normal force SI");
    u.near(physical.bodies.value(0).height,0.004,0,"height SI");
    Fluid::Units units;const auto csv=Fluid::toCsv(physical,units);
    u.check(csv.startsWith("quantity,value,unit\n")&&csv.contains("uN")&&csv.contains("mm^3"),"CSV header and selected units");
    u.check(csv.split('\n').size()==Fluid::resultRows(physical,units).size()+2,"CSV contains every displayed row");
    const auto missing=Fluid::toPhysical(s,{},{});u.check(std::isnan(missing.bodies[0].pressure)&&std::isnan(missing.walls[0].normalForce),"missing values remain unavailable");
    s.reportWalls[0].face.surface.axis={0,0,1};Fluid::Loop loop;loop.points={{-0.001,-0.001,0},{0.001,-0.001,0},{0.001,0.001,0},{-0.001,0.001,0}};s.reportWalls[0].face.loops={loop};
    report.vertices.append({"1","1",{2,0,0}});report.guards["1"]=1;
    const auto warned=Fluid::toPhysical(s,state,report);u.check(warned.warnings.contains("the contact line has run off Plate")&&warned.warnings.contains("the free surface is held by Plate without wetting it"),"explicit vertex and guard warnings");
    s.reportWalls[0].bond="bond_Water";s.reportWalls[0].heightMoment="height_area";
    state["parameters"]=QJsonArray{QJsonObject{{"name","sigma"},{"value","1"}},QJsonObject{{"name","bond_Water"},{"value","2"}}};report.quantities["height_area"]=3;
    u.near(Fluid::toPhysical(s,state,report).walls[0].normalForce,(-M_PI*r+6)*s.scales.sigma0*s.scales.L0,1e-18,"published hydrostatic pressure moment on inclined or translated wall");
    // N3 (FIX-089): explicit Bond fields. The legacy bond keeps tension 1 when the tension is
    // missing; bondDetail leaves tension and signed unavailable instead.
    const auto noTension=Fluid::toPhysical(s,state,report);
    u.near(noTension.bond.value("Water"),2,0,"legacy bond defaults a missing tension to 1");
    u.check(noTension.bondDetail.value("Water").coefficient==2&&std::isnan(noTension.bondDetail.value("Water").tension)&&std::isnan(noTension.bondDetail.value("Water").signedBond),"missing tension leaves signed Bo unavailable");
    // N1 step 3 (FIX-083): named reasons for incomplete state.
    u.check(noTension.warnings.contains("Bond number for Water assumes unit tension: tension_Water is missing from the engine state"),
            "missing tension is named in the warnings");
    {
        auto noBond=state;noBond["parameters"]=QJsonArray{QJsonObject{{"name","sigma"},{"value","1"}}};noBond["detail_truncated"]=true;
        const auto partial=Fluid::toPhysical(s,noBond,report);
        u.check(std::isnan(partial.walls[0].normalForce),"a named Bond parameter missing from the state leaves the normal force unavailable");
        u.check(std::isfinite(partial.walls[0].wettedArea)&&
                partial.warnings.contains("The engine state detail is truncated; values missing from it are shown as unavailable."),
                "truncated detail is named and unrelated values stay valid");
    }
    const auto details=Fluid::bondDetails({{"bond_Water",14.55},{"tension_Water",72.75},{"bond_Gas",-0.5},{"tension_Gas",2},{"bond_Off",0},{"tension_Off",1},{"bond_Flat",1},{"tension_Flat",0}});
    u.near(details.value("Water").signedBond,0.2,1e-15,"signed Bo divides the coefficient by the body tension");
    u.near(details.value("Gas").signedBond,-0.25,0,"a body lighter than the ambient has negative signed Bo");
    u.check(details.value("Off").signedBond==0&&details.value("Off").coefficient==0,"zero gravity gives zero coefficient and signed Bo");
    u.check(std::isnan(details.value("Flat").signedBond)&&details.value("Flat").tension==0,"nonpositive tension leaves signed Bo unavailable");
    u.check(details.size()==4&&!details.contains("Water_extra"),"one entry per bond parameter");
}
UNIT_SUITE(fluidResultsActions) {
    auto d=bridgeDesign();d.features[1].variableOffset="enabled";const auto s=Fluid::generate(d);
    bool parameter=false,content=false;for(auto p:s.model.parameters)parameter|=p.name=="delta_Top";
    for(auto c:s.model.constraints)if(c.formula.contains("delta_Top")){for(auto x:c.integrands.content)content|=x.contains("delta_Top");}
    u.check(parameter&&content,"variable wall offset in parameter, formula and content field");
    const auto command=Fluid::virtualWorkCommand("delta_Top");u.check(command.count("recalc")==3&&command.contains("fluid_virtual_work delta_Top")&&command.contains("0.0001"),"virtual work explicit plus minus restore command");
    auto stability=Fluid::parseStability("\nEigencounts: 1 <, 0 ==, 99 >\nfluid_ritz 1 -0.2\n");
    u.check(stability.valid&&stability.negative==1&&stability.values.size()==1,"stability inertia and Ritz parse");
    u.check(!Fluid::parseStability("no inertia").valid,"missing inertia not Stable");
    const auto path=qEnvironmentVariable("FM6_OFFSET_FIXTURE");if(!path.isEmpty()){QFile f(path);u.check(f.open(QIODevice::WriteOnly)&&f.write(Fluid::emitDatafile(s))>0,"CLI offset fixture written");}
}

UNIT_SUITE(resultDisplay)
{
    using Fluid::displayValue;
    u.check(displayValue("3.9999999999999996") == "4", "rounding to 7 significant digits");
    u.check(displayValue("83.781745424842801") == "83.78175", "pressure keeps 7 significant digits");
    u.check(displayValue("0.00090650967512160") == "0.0009065097", "small length keeps significance");
    u.check(displayValue("unavailable") == "unavailable", "text passes through");
    u.check(displayValue("about 3 (summed flat plate estimate)") == "about 3 (summed flat plate estimate)", "annotated text passes through");
    u.check(displayValue("1.25, -2.5, 3.0000000001") == "1.25, -2.5, 3", "centroid lists are formatted per component");
    u.check(displayValue("1e-300") == "1e-300", "tiny values keep exponent form");

    Fluid::ReportSource s;
    s.designId = "abc";
    s.designName = "Sessile drop";
    s.designHash = "0123456789abcdef";
    s.made = QDateTime(QDate(2026, 10, 18), QTime(14, 2));
    s.generation = 3;
    s.revision = 7;
    u.check(Fluid::provenanceLine(s) == QString::fromUtf8("Sessile drop \u00b7 01234567 \u00b7 2026-10-18 14:02 \u00b7 mm, mN/m, Pa"), "provenance line");
    Fluid::PhysicalResults empty;
    const QByteArray csv = Fluid::toCsv(empty, s);
    u.check(csv.startsWith("# design,Sessile drop\n# design_id,abc\n"), "CSV starts with provenance");
    u.check(csv.contains("\nquantity,value,unit\n"), "CSV keeps the original header after provenance");
    u.check(csv.endsWith(Fluid::toCsv(empty, s.units)), "CSV body is unchanged");
}
