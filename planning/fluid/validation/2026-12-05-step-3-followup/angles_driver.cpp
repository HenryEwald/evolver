// Scratch driver for the R7 Results gate, not part of the GUI build (like
// ../mesh-audit/regen_driver.cpp). Copy to gui/tests/test_zz_angles.cpp, add it to
// evolver-gui-unit, then: ANG_MODE=command writes contactAngleCommand for the
// generated file ANG_DESIGN and model ANG_MODEL to ANG_FILE; after the engine
// runs fluid_solve and { fluid_report(); <listing>; } >>> file, ANG_MODE=parse
// reads that file through parseContactAngles and addContactAngles.
#include "unit.h"
#include "fluid/datafiledoc.h"
#include "fluid/generator.h"
#include "fluid/report.h"
#include "fluid/results.h"
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <cstdio>
using namespace Fluid;
UNIT_SUITE(zzAngles)
{
    const QString in=qEnvironmentVariable("ANG_DESIGN"),mode=qEnvironmentVariable("ANG_MODE"),file=qEnvironmentVariable("ANG_FILE");
    if(in.isEmpty()){u.check(true,"no ANG_DESIGN");return;}
    QFile f(in);f.open(QIODevice::ReadOnly);const auto df=readDesignFile(f.readAll());
    u.check(df.design.has_value(),"design");if(!df.design)return;
    const auto s=generate(*df.design);
    const bool quadratic=qEnvironmentVariable("ANG_MODEL")=="quadratic";
    if(mode=="command"){QFile o(file);o.open(QIODevice::WriteOnly);o.write(contactAngleCommand(s,quadratic).toUtf8());u.check(true,"wrote");return;}
    QFile t(file);t.open(QIODevice::ReadOnly);const auto text=QString::fromUtf8(t.readAll());
    QString why;const auto angles=parseContactAngles(text,s,&why);
    const auto report=parseReport(text);
    PhysicalResults r;for(int i=0;i<s.reportWalls.size();++i){PhysicalResults::Wall w;w.name=s.reportWalls[i].name;r.walls.append(w);}
    addContactAngles(r,s,angles,quadratic?"quadratic":"linear",angles.isEmpty()?why:QString());
    for(int i=0;i<angles.size();++i){const auto &a=angles[i];const auto &e=a.estimates;
        double reportMean=NAN;for(const auto &w:report.walls)if(w.wall==a.wall&&w.body==a.body)reportMean=w.angleMean;
        std::printf("ANGLE wall %s body %s missing %d facet %.10g [%.6g,%.6g] n %d | report facet mean %.10g | fit %.10g [%.6g,%.6g] | patch %.10g [%.6g,%.6g] | results %s %.10g %s\n",
            qPrintable(a.wall),qPrintable(a.body),a.missingNormals,e.facet?e.facet->mean:NAN,e.facet?e.facet->min:NAN,e.facet?e.facet->max:NAN,e.facet?e.facet->count:0,reportMean,
            e.fit?e.fit->mean:NAN,e.fit?e.fit->min:NAN,e.fit?e.fit->max:NAN,e.patch?e.patch->mean:NAN,e.patch?e.patch->min:NAN,e.patch?e.patch->max:NAN,
            qPrintable(r.walls.value(i).secondOrder.method),r.walls.value(i).secondOrder.mean,qPrintable(r.walls.value(i).secondOrder.unavailable));}
    u.check(!angles.isEmpty(),"parsed "+why);
}
