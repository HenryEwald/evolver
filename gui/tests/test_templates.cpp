#include "unit.h"
#include "fluid/generator.h"
#include "fluid/templates.h"
#include <QFile>
using namespace Fluid;
UNIT_SUITE(fluidTemplates){
    const auto library=templateLibrary();
    u.check(library.size()==12,"twelve templates (design section 12)");
    QSet<Id> ids;const auto tokens=Theme::tokens(Theme::Scheme::Light);
    for(const auto &t:library) {
        QString why;const auto d=loadTemplate(t.resource,&why);
        if(!d){u.check(false,t.title+" loads: "+why);continue;}
        u.check(d->name==t.title,t.title+" design name matches the library title");
        u.check(!d->parameters.isEmpty(),t.title+" dimensions are design parameters");
        ids.insert(d->id);
        QFile raw(t.resource);raw.open(QIODevice::ReadOnly);u.check(!raw.readAll().contains(d->id.toUtf8()),t.title+" gets a fresh design ID");
        const auto s=generate(*d);
        u.check(s.errors.isEmpty(),t.title+" generates: "+s.errors.join("; "));
        QStringList validation;for(const auto &v:s.model.validate())if(v.severity==Authoring::Diagnostic::Error)validation.append(v.message);
        u.check(validation.isEmpty(),t.title+" model validates: "+validation.join("; "));
        const auto image=designThumbnail(*d,tokens,QSize(96,96));int drawn=0;
        for(int y=0;y<image.height();++y)for(int x=0;x<image.width();++x)drawn+=image.pixelColor(x,y)!=tokens.viewportBottom;
        u.check(drawn>96*96/20,t.title+QString(" thumbnail draws the features (%1 pixels)").arg(drawn));
    }
    u.check(ids.size()==library.size(),"each loaded template has its own ID");
    // D-171: parameter names built from long fluid names stay within the
    // 31-character symbol limit of src/symtable.c and stay distinct.
    {QString why;auto d=loadTemplate(library.value(11).resource,&why);
     if(d&&d->fluids.size()==3){d->fluids[1].name="Soap film air A, laboratory";d->fluids[2].name="Soap film air B, laboratory";const auto s=generate(*d);
        QSet<QString> names;bool short31=true;for(const auto &p:s.model.parameters){short31&=p.name.size()<=31;names.insert(p.name);}
        u.check(s.errors.isEmpty()&&short31&&names.size()==s.model.parameters.size(),"long fluid names give distinct parameter names of at most 31 characters");}
     else u.check(false,"double bubble has two gas fluids");}
    // Template 9 reproduces fe/tankex.fe: radius one capillary length, axis +Y,
    // volume 0.6 tank radii cubed, 45 degrees, CONVEX on the tank, gravity -Z.
    QString why;const auto tank=loadTemplate(library.value(8).resource,&why);
    u.check(tank.has_value(),"tank ring loads");
    if(tank) {
        const auto s=generate(*tank);
        u.near(s.scales.L0,std::sqrt(0.07275/((998.21-1.204)*9.80665)),1e-15,"tank ring L0 equals the tank radius");
        u.check(s.model.bodies.size()==1&&std::fabs(s.model.bodies[0].targetVolume.value_or("0").toDouble()-0.6)<1e-12,"tank ring dimensionless volume 0.6");
        bool convex=false,floor=false,wall=false;for(const auto &c:s.model.constraints){convex|=c.convex;floor|=c.formula.startsWith("0*x+1*y");wall|=c.formula.contains("z^2")&&c.formula.contains("x^2");}
        u.check(convex&&floor&&wall,"tank ring floor y = 0, cylinder about +Y, CONVEX");
        bool g=false,theta=false;for(const auto &p:s.model.parameters){if(p.name=="gz")g=p.value=="-1";if(p.name.startsWith("theta_"))theta=p.value=="45";}
        u.check(g&&theta,"tank ring gravity -Z and contact angle 45");
    }
}
