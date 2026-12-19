#include "unit.h"
#include "fluid/report.h"
#include "fluid/generator.h"
#include "fluid/results.h"
#include "fluidfixture.h"
#include <QFile>
UNIT_SUITE(fluidReport)
{
    auto r=Fluid::parseReport("noise\nfluid_report wall 1 body 1 mean 60 min 59 max 61 length 4 sinlength 3.5\nfluid_report body 1 height 2\n");
    u.check(r.errors.isEmpty()&&r.walls.size()==1&&r.bodies.size()==1,"parse report records");
    if(!r.walls.isEmpty()){u.near(r.walls[0].angleMean,60,0,"mean exact");u.near(r.walls[0].sinWeightedLength,3.5,0,"sinlength exact");}
    if(!r.bodies.isEmpty())u.near(r.bodies[0].heightUp,2,0,"height exact");
    u.check(!Fluid::parseReport("fluid_report wall broken\nfluid_report body 1 height nan\n").errors.isEmpty(),"malformed report refused");
    // FIX-088 (N4): probe 3 (template 13, Apply, results_get) printed a mean three
    // binary64 spacings above its max. Rounding within the bound is accepted with
    // the raw decimals kept; a material excursion is refused.
    auto wall=[](const QString &mean,const QString &min,const QString &max,int vertices) {
        QString text="fluid_report wall 1 body 1 mean "+mean+" min "+min+" max "+max+" length 4 sinlength 3.5\n";
        for(int i=0;i<vertices;++i) text+=QString("fluid_report vertex 1 body 1 %1 0 0\n").arg(i);
        return Fluid::parseReport(text);
    };
    const auto probe=wall("82.030389605678678","82.030389605678636","82.030389605678636",8);
    u.check(probe.errors.isEmpty()&&probe.walls.size()==1,"probe-3 mean three spacings above max accepted");
    if(!probe.walls.isEmpty())u.check(probe.walls[0].angleMean==82.030389605678678&&probe.walls[0].angleMax==82.030389605678636,"probe-3 raw decimals kept");
    u.check(wall("59.999999999999993","60","61",8).errors.isEmpty(),"low-side rounding accepted");
    u.check(!wall("82.0304","82.030389605678636","82.030389605678636",8).errors.isEmpty(),"material excursion above max refused");
    u.check(!wall("59.9","60","61",1000).errors.isEmpty(),"material excursion below min refused");
    u.check(!wall("60","62","61",8).errors.isEmpty(),"reversed extrema refused");
    u.check(Fluid::meanRoundingBound(82,8)>3*1.5e-14&&Fluid::meanRoundingBound(82,8)<1e-11,"bound covers probe 3 and stays far below a material error");
    u.check(!Fluid::parseReport("fluid_report quantity a 1\nfluid_report quantity a 2\n").errors.isEmpty()&&
            Fluid::parseReport("fluid_report quantity a 1\nfluid_report quantity a 1\n").errors.isEmpty(),"conflicting quantity duplicate refused");
    u.check(!Fluid::parseReport("fluid_report guard 1 count 2\nfluid_report guard 1 count 3\n").errors.isEmpty(),"conflicting guard duplicate refused");
    {
        Fluid::GeneratedStudy s;s.bodyNames={{"1","Water"},{"2","Oil"}};
        u.check(Fluid::reportCoverage(Fluid::parseReport("fluid_report body 1 height 1\nfluid_report body 2 height 1\n"),s).isEmpty(),"report bodies match the study");
        const auto wrong=Fluid::reportCoverage(Fluid::parseReport("fluid_report body 1 height 1\nfluid_report body 3 height 1\n"),s);
        u.check(wrong.contains("missing body 2")&&wrong.contains("unexpected body 3"),"equal count with a wrong body ID refused");
    }
    u.near(Fluid::parseReport("fluid_report quantity wetted_area 3.125\n").quantities.value("wetted_area",NAN),3.125,0,"explicit info quantity reading");
    u.near(Fluid::parseReport("fluid_report body 1 volume 2.5\n").bodyVolumes.value("1",NAN),2.5,0,"explicit current body-volume reading");
    u.check(!Fluid::parseReport("fluid_report body 1 volume nan\n").errors.isEmpty(),"nonfinite body volume refused");
    // Session-2 triage fold lengths (contact length, fold length): folded theta 80 v_fail
    // 6.9844/0.1085, theta 40 v_fail 15.2386/0.2602, theta 50 r1 9.0598/0.0707; clean
    // J-01 theta 10 plug with one inverted facet 12.6202/0.0004 and theta 70 v_ok 12.3083/0.
    auto fold=[](double length,double folded){return Fluid::parseReport(QString("fluid_report wall 1 body 1 mean 40 min 0.1 max 179.9 length %1 sinlength 1\nfluid_report fold wall 1 body 1 length %2\n").arg(length,0,'g',17).arg(folded,0,'g',17));};
    u.check(fold(6.9844,0.1085).errors.isEmpty()&&std::fabs(fold(6.9844,0.1085).walls.value(0).foldLength-0.1085)<1e-12,"fold line parsed onto its wall");
    u.check(Fluid::contactFolded(fold(6.9844,0.1085))&&Fluid::contactFolded(fold(15.2386,0.2602))&&Fluid::contactFolded(fold(9.0598,0.0707)),"folded contact lines are flagged");
    u.check(!Fluid::contactFolded(fold(12.6202,0.0004))&&!Fluid::contactFolded(fold(12.3083,0)),"one inverted facet or a clean line is not a fold");
    u.check(!Fluid::contactFolded(Fluid::parseReport("fluid_report wall 1 body 1 mean 70 min 0.1 max 179.9 length 4 sinlength 3.5\n")),"a report without the fold line is never folded");
    u.check(!Fluid::parseReport("fluid_report fold wall 2 body 1 length 0.1\n").errors.isEmpty(),"a fold line without its wall line is refused");
    // Sleeve card wall-facet counts: theta 50 sleeve gate 347, AR 3.0 plug 60 deg 80; clean 0.
    auto facets=[](const QString &n){return Fluid::parseReport("fluid_report wall 1 body 1 mean 50 min 40 max 60 length 12.6 sinlength 9\nfluid_report fold wall 1 body 1 length 0 facets "+n+"\n");};
    u.check(facets("347").errors.isEmpty()&&facets("347").walls.value(0).wallFacets==347&&Fluid::contactFolded(facets("347"))&&Fluid::contactFolded(facets("80")),"free facets on the wall are a fold");
    u.check(facets("0").errors.isEmpty()&&!Fluid::contactFolded(facets("0")),"no wall facets and no folded length is clean");
    u.check(!facets("-1").errors.isEmpty()&&!facets("2.5").errors.isEmpty(),"negative or fractional wall-facet counts refused");
    u.check(!Fluid::parseReport("fluid_report body 1 volume 2\nfluid_report body 1 volume 2\n").errors.isEmpty(),"duplicate body volume refused");
    const auto crossings = Fluid::parseReport("fluid_report obstacle_crossings 2 deepest 0.05\n");
    u.check(crossings.errors.isEmpty() && crossings.obstacleCrossings == 2,
        "explicit obstacle crossing count parses");
    u.near(crossings.obstacleDeepest, 0.05, 0, "explicit crossing depth parses");
    u.check(Fluid::parseReport("").obstacleCrossings == -1, "missing crossing check stays unavailable");
    const QStringList malformedCrossings{
        "-1 deepest 0.05", "1.5 deepest 0.05", "2147483648 deepest 0.05",
        "bad deepest 0.05", "1 deepest nan", "1 deepest inf", "1 deepest -0.01"
    };
    for (const auto &line : malformedCrossings) {
        const auto invalid = Fluid::parseReport("fluid_report obstacle_crossings " + line + "\n");
        u.check(!invalid.errors.isEmpty() && invalid.obstacleCrossings == -1,
            "invalid obstacle crossing reading refused: " + line);
    }
    u.check(!Fluid::parseReport("fluid_report obstacle_crossings 0 deepest 0\nfluid_report obstacle_crossings 0 deepest 0\n").errors.isEmpty(),
        "duplicate obstacle check refused");
    Fluid::GeneratedStudy scaled;
    scaled.scales = {1, 0.01, 0, false};
    const auto physical = Fluid::toPhysical(scaled, {}, crossings);
    u.check(physical.obstacleCrossings == 2 && physical.warnings.join(' ').contains("Error: obstacle crossings 2"),
        "crossing count is an explicit Results error");
    u.near(physical.obstacleDeepest, 0.0005, 1e-18, "crossing depth uses physical length scale");
    bool crossingRow = false;
    bool depthRow = false;
    for (const auto &row : Fluid::resultRows(physical, Fluid::Units{})) {
        crossingRow |= row.quantity == "Obstacle crossings" && row.value == "2" && row.unit == "1";
        depthRow |= row.quantity == "Deepest obstacle crossing" && row.value.toDouble() == 0.5 && row.unit == "mm";
    }
    u.check(crossingRow && depthRow, "crossing count and active-unit depth are Result rows");
    u.check(Fluid::toCsv(physical, Fluid::Units{}).contains("Error: obstacle crossings 2"),
        "crossing error is retained in CSV");
    const auto s=Fluid::generate(sessileDesign(60,false));const auto text=Fluid::reportProcedureText(s);
    u.check(s.errors.isEmpty(),"report generates: "+s.errors.join("; "));
    u.check(text.contains("on_constraint 1")&&text.contains("ff.x*(0) + ff.y*(0) + ff.z*(1)"),"sessile plate liquid-side normal");
    u.check(s.program.emitReadSection(1).source.contains("procedure fluid_report"),"report imported into Program blocks");
    const auto path=qEnvironmentVariable("FM6_REPORT_FIXTURE");if(!path.isEmpty()){QFile f(path);u.check(f.open(QIODevice::WriteOnly)&&f.write(Fluid::emitDatafile(s))>0,"CLI fixture written");}
}

UNIT_SUITE(reportInterfaceRow)
{
    using namespace Fluid;
    PhysicalResults r; r.bodies = {{"Water", 1, 1, 0, 0, 2}};
    auto rows = resultRows(r, Units{});
    bool shape = false; for (const auto &row : rows) shape |= row.quantity.startsWith("Interface shape");
    u.check(!shape, "no interface row without a classification");
    r.interfaceShape = "Plug";
    rows = resultRows(r, Units{});
    bool shown = false; for (const auto &row : rows) shown |= row.quantity == "Interface shape (advisory)" && row.value == "Plug";
    u.check(shown, "the advisory interface class is a result row");
    bool area = false; for (const auto &row : rows) area |= row.quantity == "Water Free surface area";
    u.check(area, "free surface area row present");
}
