#include "unit.h"
#include "fluid/results.h"
#include "fluid/report.h"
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
}
// Plan 2026-12-05 step 1: Results with corner seams in current and older files.
UNIT_SUITE(fluidResultsCorners) {
    Fluid::GeneratedStudy s;s.scales={0.07,0.002,0,false};s.bodyNames["1"]="Ring";s.energyConstant=0.25;s.cornerWettingConstant=-2;
    Fluid::GeneratedStudy::Wall wall;wall.label="1";wall.body="1";wall.name="Cap";wall.area="wet";wall.length="line";wall.tension="sigma";wall.wetting="wetting_cap";wall.cornerArea=M_PI;s.reportWalls={wall};
    QJsonObject state{{"bodies",QJsonArray{QJsonObject{{"ordinal","1"},{"volume","1"},{"target_volume","1"},{"pressure","0.5"}}}},
        {"quantities",QJsonArray{QJsonObject{{"name","wet"},{"value","1.5"}}}},{"parameters",QJsonArray{QJsonObject{{"name","sigma"},{"value","1"}}}},{"total_energy","3"}};
    const double SLL=s.scales.sigma0*s.scales.L0*s.scales.L0;
    Fluid::ReportResult current=Fluid::parseReport("fluid_report body 1 height 0.5\nfluid_report corners 1\n");
    u.check(current.errors.isEmpty()&&current.corners==1,"corners line parses");
    const auto now=Fluid::toPhysical(s,state,current);
    u.near(now.energyConstant,0.25*SLL,1e-18,"current file: corner wetting is in the engine energy");
    u.check(std::none_of(now.warnings.cbegin(),now.warnings.cend(),[](const QString &w){return w.contains("predates");}),"current file has no compatibility warning");
    Fluid::ReportResult older=Fluid::parseReport("fluid_report body 1 height 0.5\n");
    const auto old=Fluid::toPhysical(s,state,older);
    u.near(old.energyConstant,(0.25-2)*SLL,1e-18,"older file: the reference constant keeps the corner wetting");
    u.check(std::any_of(old.warnings.cbegin(),old.warnings.cend(),[](const QString &w){return w.contains("predates the corner correction");}),"older file wetted area flagged");
    u.check(!Fluid::parseReport("fluid_report corners 0\n").errors.isEmpty()&&!Fluid::parseReport("fluid_report corners 1\nfluid_report corners 1\n").errors.isEmpty(),"malformed corners lines refused");
    s.reportWalls[0].cornerUnresolved=true;
    const auto unresolved=Fluid::toPhysical(s,state,current);
    u.check(std::any_of(unresolved.warnings.cbegin(),unresolved.warnings.cend(),[](const QString &w){return w.contains("unresolved");}),"unresolved seam is reported");
}
// Plan 2026-12-05 step 2: stop classification from the CLI solve records of
// templates 09, 10 and 17 (validation/2026-12-05-steps-1-2/checks.txt).
UNIT_SUITE(fluidSolveOutcome) {
    auto rec=[](int reason,double it,double lim,double tol,double ch,double start,double s0,double sc,double e){
        Fluid::PhysicalResults::Solve v;v.recorded=true;v.reason=reason;v.iterations=it;v.limit=lim;v.tolerance=tol;v.change=ch;v.start=start;v.scale0=s0;v.scale=sc;v.energy=e;v.current=e;return v;};
    const auto t09=rec(2,2000,2000,1e-7,1.045e-6,-0.535887,0.103122,0.000771,-0.579096094944);
    const auto o09=Fluid::solveOutcome(t09);
    u.check(o09.kind=="limit"&&o09.text.contains("2000 of 2000")&&!o09.warnings.isEmpty(),"template 09: iteration limit, not converged");
    const auto t10=rec(1,1592,2000,1e-7,9.97792e-08,2.268953224,0.0188997,1.91523e-05,2.26083660666);
    const auto o10=Fluid::solveOutcome(t10);
    u.check(o10.kind=="slow"&&o10.warnings.value(0).contains("stall test"),"template 10: tolerance met after a long descent is reported as slow");
    const auto t17=rec(2,2000,2000,1e-7,1.056e-4,-3.6,7.35e-4,1.75e-4,-3.683644874024);
    u.check(Fluid::solveOutcome(t17).kind=="limit","template 17 at 30 degrees: iteration limit");
    auto collapsed=t10;collapsed.scale=1e-9;
    u.check(Fluid::solveOutcome(collapsed).kind=="collapsed","tolerance met on a collapsed step is not called converged");
    auto limitCollapsed=t09;limitCollapsed.scale=1e-9;
    u.check(Fluid::solveOutcome(limitCollapsed).kind=="limit_collapsed","limit with collapsed step");
    auto quick=rec(1,40,2000,1e-7,5e-8,1.0000001,0.1,0.05,1.0);
    u.check(Fluid::solveOutcome(quick).kind=="tolerance"&&Fluid::solveOutcome(quick).warnings.isEmpty(),"short stop on tolerance");
    Fluid::PhysicalResults::Solve none;
    u.check(Fluid::solveOutcome(none).kind=="unknown","older datafile without a record");
    auto notRun=t09;notRun.reason=-1;u.check(Fluid::solveOutcome(notRun).kind=="not_run","loaded but not solved");
    auto stopped=t09;stopped.reason=3;u.check(Fluid::solveOutcome(stopped).kind=="stopped","user stop");
    auto bad=t09;bad.reason=4;u.check(Fluid::solveOutcome(bad).kind=="nonfinite","nonfinite energy");
    auto changed=quick;changed.current=2;u.check(Fluid::solveOutcome(changed).text.contains("model changed"),"later edits are flagged");
    // Published gui_converge_* parameters reach Results.
    Fluid::GeneratedStudy s;s.scales={0.07,0.002,0,false};
    QJsonArray params;auto put=[&](QString n,double v){params.append(QJsonObject{{"name",n},{"value",QString::number(v,'g',17)}});};
    put("gui_converge_reason",1);put("gui_converge_iterations",1592);put("gui_converge_limit",2000);put("gui_converge_tolerance",1e-7);put("gui_converge_change",9.97792e-08);
    put("gui_converge_start",2.268953224);put("gui_converge_scale0",0.0188997);put("gui_converge_scale",1.91523e-05);put("gui_converge_energy",2.26083660666);put("gui_converge_window",0);
    const auto r=Fluid::toPhysical(s,QJsonObject{{"parameters",params},{"total_energy","2.26083660666"}},{});
    u.check(r.solve.recorded&&r.solve.reason==1&&r.solve.iterations==1592,"published record parsed");
    const auto rows=Fluid::resultRows(r,{});
    u.check(std::any_of(rows.cbegin(),rows.cend(),[](const Fluid::ResultRow &x){return x.quantity=="Solve outcome"&&x.value.contains("1592 of 2000");}),"Solve outcome row");
    u.check(std::any_of(r.warnings.cbegin(),r.warnings.cend(),[](const QString &w){return w.contains("stall test");}),"outcome warning merged");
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
