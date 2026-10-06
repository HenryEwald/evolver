#include "unit.h"
#include "fluid/results.h"
#include <QJsonArray>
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
}
