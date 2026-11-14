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
    u.near(Fluid::parseReport("fluid_report quantity wetted_area 3.125\n").quantities.value("wetted_area",NAN),3.125,0,"explicit info quantity reading");
    u.near(Fluid::parseReport("fluid_report body 1 volume 2.5\n").bodyVolumes.value("1",NAN),2.5,0,"explicit current body-volume reading");
    u.check(!Fluid::parseReport("fluid_report body 1 volume nan\n").errors.isEmpty(),"nonfinite body volume refused");
    // Session-2 triage values: clean theta 70 and 10 v_ok; folded theta 70 v_fail, theta 80 and theta 40 v_fail.
    auto wall=[](double lo,double hi){return Fluid::parseReport(QString("fluid_report wall 1 body 1 mean %3 min %1 max %2 length 4 sinlength 3.5\n").arg(lo).arg(hi).arg((lo+hi)/2));};
    u.check(!Fluid::contactFolded(wall(68.5,79.4),70)&&!Fluid::contactFolded(wall(12.2,29.4),10),"clean contact lines are not folded");
    u.check(Fluid::contactFolded(wall(34.3,119.5),70)&&Fluid::contactFolded(wall(0.1,179.8),80)&&Fluid::contactFolded(wall(7.5,49.6),40),"folded contact lines are flagged");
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
