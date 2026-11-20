#include "unit.h"
#include "fluid/generator.h"
#include "fluid/templates.h"
#include "fluid/zerovanegen.h"
#include "fluid/seedvariants.h"
#include <QDir>
#include <QFile>
#include <algorithm>
#include <QJsonArray>
#include <QJsonDocument>
#include <QRegularExpression>
using namespace Fluid;
namespace {
// The design JSON with every generated id replaced by its order of first
// appearance, so two designs that differ only in their random ids compare equal.
QByteArray canonical(QJsonObject object, bool withoutSketches)
{
    object.remove("id");
    // Two vestigial fields differ by construction: the old author's Create dialogs stored the default fluid on
    // walls and an Extrude distance on revolves. The command model stores neither, and neither is read.
    auto features=object["features"].toArray();
    for(int i=0;i<features.size();++i) {
        auto f=features[i].toObject();
        const QString role=f["role"].toString();
        if(role!="liquid"&&role!="gas")f["fluid"]="";
        if(f["kind"].toString()!="extrude")f["distance"]="";
        if(withoutSketches)f.remove("axis_entity");
        features[i]=f;
    }
    object["features"]=features;
    if(withoutSketches)object.remove("sketches");
    auto text=QString::fromUtf8(QJsonDocument(object).toJson(QJsonDocument::Compact));
    QMap<QString,int> order;
    QRegularExpression uuid("[0-9a-f]{8}-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{12}");
    int offset=0;
    for(auto match=uuid.match(text,offset);match.hasMatch();match=uuid.match(text,offset)) {
        if(!order.contains(match.captured()))order[match.captured()]=order.size();
        const QString token="id"+QString::number(order[match.captured()]);
        text.replace(match.capturedStart(),match.capturedLength(),token);
        offset=match.capturedStart()+token.size();
    }
    return text.toUtf8();
}
// The generated datafile without its provenance line, which carries the design ID.
QByteArray withoutProvenance(QByteArray text)
{
    QByteArrayList lines=text.split('\n');
    lines.erase(std::remove_if(lines.begin(),lines.end(),[](const QByteArray &l){return l.startsWith("// evolver-fluid-design");}),lines.end());
    // Every generated element carries a random "@author <uuid>" marker.
    return QString::fromUtf8(lines.join('\n')).replace(QRegularExpression("@author [0-9a-f-]{36}"),"@author").toUtf8();
}
// A short excerpt around the first byte where two texts differ, for failure messages.
QString firstDifference(const QByteArray &a, const QByteArray &b)
{
    int i=0;
    while(i<a.size()&&i<b.size()&&a[i]==b[i])++i;
    const int from=qMax(0,i-60);
    return QString(" first difference at byte %1: [%2] vs [%3]").arg(i).arg(QString::fromUtf8(a.mid(from,140)),QString::fromUtf8(b.mid(from,140)));
}
// The sorted endpoint coordinates and construction flag of every sketch entity.
double clean(double x){return std::round(x*1e9)/1e9+0.0;}
QStringList geometry(const Sketch &s)
{
    QStringList lines;
    for(const auto &e:s.entities) {
        QPointF a,b;
        for(const auto &p:s.points){if(p.id==e.a)a={p.x,p.y};if(p.id==e.b)b={p.x,p.y};}
        const QString kind=e.kind==EntityKind::Line?"line":e.kind==EntityKind::Arc?"arc":"other";
        lines<<QString("%1 %2 %3 %4 %5 %6").arg(kind).arg(e.construction).arg(clean(a.x()),0,'f',9).arg(clean(a.y()),0,'f',9).arg(clean(b.x()),0,'f',9).arg(clean(b.y()),0,'f',9);
    }
    lines.sort();
    return lines;
}
}
UNIT_SUITE(fluidTemplates){
    const auto library=templateLibrary();
    u.check(library.size()==17,"seventeen templates including the zero-thickness vane tank and the two channel templates");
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
    {
        QString why;const auto d=loadTemplate(library.value(14).resource,&why);
        u.check(d.has_value(),"zero-vane template loads: "+why);
        if(d) {
            const auto layout=zeroVaneLayout(*d);const auto s=generate(*d);
            u.check(layout.errors.isEmpty()&&s.seam.enabled,"template15 generates a typed seam study");
            u.check(layout.set.count==4&&layout.summary.euler==0&&layout.summary.crossings==4,"template15 W4 ring class start");
            u.near(layout.set.window.s0,.15,1e-9,"homework radial tip");
            u.near(layout.set.window.t0,-.6,1e-9,"homework window bottom");
            u.near(layout.set.window.t1,.95,1e-9,"homework window top");
            u.near(s.requestedBaseBond,.3,1e-12,"template15 Bond number");
            u.check(d->sweep.from=="0.8"&&d->sweep.to=="0.2"&&d->sweep.step=="0.05"&&d->sweep.pushSteps==30,"template15 fill sweep and push schedule");
            const Feature *gas=nullptr;for(const auto &f:d->features)if(f.id==layout.bodyFeature)gas=&f;
            const auto variants=gas?savedVariants(*gas,4):SavedVariants{};
            u.check(gas&&variants.error.isEmpty()&&variants.variants.size()==4&&seedSweepProblem(variants.variants,4).isEmpty(),"template15 selected standard W1-W4 variants");
            const auto directory=qEnvironmentVariable("ZV_TEMPLATE_EMIT_DIR");
            if(!directory.isEmpty()) {
                QDir().mkpath(directory);
                for(const auto &v:variants.variants)if(v.name=="W2") {
                    const auto w2=generate(withSeedState(*d,layout.bodyFeature,v.state,4));
                    QFile file(QDir(directory).filePath("generated-W2-Bo03.fe"));const auto bytes=emitDatafile(w2);
                    u.check(w2.errors.isEmpty()&&file.open(QIODevice::WriteOnly)&&file.write(bytes)==bytes.size(),"export template15 W2 for frozen numerical acceptance");
                }
            }
        }
    }
    // R7: the twelve templates are .fe documents now; each yields the design the .evfd it replaced did.
    // Templates 7 and 9 were authored with Fixed constraints on every point; the sketch UI pins them with
    // dimensions instead, so their sketches compare by geometry and the rest of the design byte for byte.
    for(int i=0;i<12;++i) {
        const auto &t=library[i];
        u.check(t.resource.endsWith(".fe"),t.title+" is a .fe document");
        const QString base=t.resource.mid(t.resource.lastIndexOf('/')+1).chopped(3);
        QString why;
        const auto old=loadTemplate(":/old-templates/"+base+".evfd",&why);
        const auto now=loadTemplate(t.resource,&why);
        if(!old||!now){u.check(false,base+" old and new designs load: "+why);continue;}
        const bool sketched=base.startsWith("07-")||base.startsWith("09-");
        const auto oldDesign=canonical(old->toJson(),sketched),newDesign=canonical(now->toJson(),sketched);
        u.check(oldDesign==newDesign,base+" .fe yields the design of the old .evfd"+(oldDesign==newDesign?QString():firstDifference(oldDesign,newDesign)));
        if(sketched) {
            u.check(old->sketches.size()==1&&now->sketches.size()==1,base+" has one profile sketch");
            if(old->sketches.size()==1&&now->sketches.size()==1) {
                const auto a=geometry(old->sketches[0]),b=geometry(now->sketches[0]);
                u.check(a==b,base+" sketch geometry matches to 1e-9: "+a.join("|")+" vs "+b.join("|"));
            }
        }
        const auto before=generate(*old),after=generate(*now);
        u.check(before.errors.isEmpty()&&after.errors.isEmpty(),base+" generates from both");
        if(!sketched) {
            const auto oldText=withoutProvenance(emitDatafile(before)),newText=withoutProvenance(emitDatafile(after));
            u.check(oldText==newText,base+" generated datafile equals the old one"+(oldText==newText?QString():firstDifference(oldText,newText)));
        }
    }
    // A .evfd resource still loads.
    {QString why;u.check(loadTemplate(":/old-templates/01-sessile-drop.evfd",&why).has_value(),"a .evfd template still loads: "+why);}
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
UNIT_SUITE(channelTemplates){
    // Task 45: the flattened (stadium) and elliptic (Problem 5) tube templates.
    QString why;const auto flat=loadTemplate(":/fluid/templates/16-flattened-tube.fe",&why);
    u.check(flat.has_value(),"flattened tube loads: "+why);
    if(flat) {
        int shapes=0,active=0;for(const auto &f:flat->features)if(f.kind==FeatureKind::FluidShape){++shapes;active+=!f.suppressed;}
        u.check(shapes==6&&active==1,"six starting shapes, one active");
        u.check(flat->regime.isDefault()&&flat->reportScales.length=="sqrt(area_tube_profile/pi)","no regime block; report scale sqrt(A/pi)");
        auto wider=*flat;for(auto &p:wider.parameters)if(p.name=="AR")p.expression="2";
        const auto s=generate(wider);u.check(s.errors.isEmpty(),"AR 2 regenerates: "+s.errors.join("; "));
    }
    const auto ellipse=loadTemplate(":/fluid/templates/17-elliptic-tube.fe",&why);
    u.check(ellipse.has_value(),"elliptic tube loads: "+why);
    if(ellipse) {
        const auto &r=ellipse->regime;
        u.check(r.families.size()==4&&r.derived.size()==1&&r.derived.first().startsWith("split:")&&r.families.contains(r.derived.first().mid(6)),"regime: four families and the split sleeve from a family");
        u.check(r.angles=="10:10:80"&&r.vFrom=="0.1"&&r.vTo=="7"&&r.vStep=="0.1"&&r.stage=="existence","regime angles 10:10:80, V* 0.1:0.1:7, existence");
        const Feature *wall=nullptr;for(const auto &f:ellipse->features)if(f.kind==FeatureKind::Extrude)wall=&f;
        u.check(wall&&wall->dims.value("gap_constant")=="1"&&wall->dims.value("extent")=="infinite","infinite Tube wall with gap energy 1");
        u.check(ellipse->sketches.size()==1&&ellipse->sketches[0].entities.size()==1&&ellipse->sketches[0].entities[0].kind==EntityKind::Ellipse,"one Ellipse profile");
        auto other=*ellipse;for(auto &p:other.parameters)if(p.name=="AR")p.expression="1.5";
        const auto s=generate(other);u.check(s.errors.isEmpty(),"AR 1.5 regenerates: "+s.errors.join("; "));
    }
}
