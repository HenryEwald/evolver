#include "unit.h"
#include "fluid/report.h"
#include "fluid/generator.h"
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
    u.check(!Fluid::parseReport("fluid_report body 1 volume 2\nfluid_report body 1 volume 2\n").errors.isEmpty(),"duplicate body volume refused");
    const auto s=Fluid::generate(sessileDesign(60,false));const auto text=Fluid::reportProcedureText(s);
    u.check(s.errors.isEmpty(),"report generates: "+s.errors.join("; "));
    u.check(text.contains("on_constraint 1")&&text.contains("ff.x*(0) + ff.y*(0) + ff.z*(1)"),"sessile plate liquid-side normal");
    u.check(s.program.emitReadSection(1).source.contains("procedure fluid_report"),"report imported into Program blocks");
    const auto path=qEnvironmentVariable("FM6_REPORT_FIXTURE");if(!path.isEmpty()){QFile f(path);u.check(f.open(QIODevice::WriteOnly)&&f.write(Fluid::emitDatafile(s))>0,"CLI fixture written");}
}
