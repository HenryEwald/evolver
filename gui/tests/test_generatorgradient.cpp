#include "unit.h"
#include "sidesignfixture.h"
#include "fluid/generator.h"
#include "fluid/templates.h"
#include "fluid/datafiledoc.h"
#include "authoring/testauthorids.h"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QCryptographicHash>
UNIT_SUITE(generatorGradient)
{
    using namespace Fluid;
    // The three signed-wall fixtures group negative coefficients for the 2.70a lexer.
    const QMap<QString,QByteArray> baseline{
        {":/fluid/templates/01-sessile-drop.fe","d7dda06b05aeb30db0722113f00fbb7c41a10b5e6d315bd113f7a50f78ec6c18"},
        {":/fluid/templates/02-pendant-drop.fe","651415c247cfbd3a92a93cc1a7904d9ce4fc17d5a45822f574f358fe123e9340"},
        {":/fluid/templates/03-inclined-drop.fe","9476ab78d2554aaaf370d1d9a829193bf2f742c58db7a9fb1f42e567f6b22b72"},   // FIX-488: pinned vertices and edges are fixed
        {":/fluid/templates/04-sphere-drop.fe","f405eafce4a08fdca2e70cb7f4ca29dbe9614f0166bb0a093fe34db1e61203ec"},
        {":/fluid/templates/05-plate-bridge.fe","73c7fdc43b1deb0f6ad4086f6e9e7177203903006d55d63685e72254f3293c84"},
        {":/fluid/templates/06-rod-bridge.fe","023b1efe70590fad7fceee61a6a96a4037c173bbf9196377ea4dd5ade3e176bb"},
        {":/fluid/templates/07-sphere-bridge.fe","edae9f37c4c81ed913cc4efe47f1356c4662686ce7d7fad5630e471496c75765"},
        {":/fluid/templates/08-solder-column.fe","c49c8f735ce33e78d69ae31db1ef06a88b076f17fd805c8e1f3f9a2fad5b9535"},   // FIX-488: pinned vertices and edges are fixed
        {":/fluid/templates/09-tank-ring.fe","cfa3bf955ef5fd50694b88f65cbf4a3b9e1694a8aef55c6ec86a97ab09cb5a30"},   // D-270: CONVEX gap schedule (evolve 4, report 1); FIX-008 exact quarter-turn rotations
        {":/fluid/templates/10-two-layer.fe","f22a2f4f49f7bda0331ca47a1a247d48e9f616ed7ef76e5c6f9861ffe987ea8a"},
        {":/fluid/templates/11-bubble-in-drop.fe","c5a6edc6a84741f1a7cfbbe519a32b3c2477b81e977a7a4daa3dcfb0af281dd4"},
        {":/fluid/templates/12-double-bubble.fe","4b754cb8b01dc880768a0e9bde13d84fb586d4259cbac041b8f025bfbe9dca84"},
        {":/fluid/templates/13-spline-tank.fe","14c36391ca2534a9a17e030dd9dc5286bf71f2d0214fcb39fcaa5b7d5f3bfb74"},
        {":/fluid/templates/14-catenoid-film.fe","34d2805b674a78589dc6e6581e7f771f507293c5c5c92e2192539492e38a98f8"},
        {":/fluid/templates/15-zero-vane-tank.fe","e873e94c4385a549c5a83be75e06c2f3d9a4254d2731579ac72dd303d065a50b"},
        {":/fluid/templates/16-flattened-tube.fe","06c58de78aef57f616edcc4f3b403966d742319a9c8a62d86e12562ed6fc4c82"},
        {":/fluid/templates/17-elliptic-tube.fe","1ace405d3d2ca12f54cd1e7c0431325efa7c32f837800ef190929309780b5b52"},
    };

    for(const auto &info:templateLibrary()) {
        QFile file(info.resource); u.check(file.open(QIODevice::ReadOnly),"template fixture opens");
        const auto parsed=readDesignFile(file.readAll()); u.check(bool(parsed.design),"template fixture parses"); if(!parsed.design) continue;
        QByteArray first;
        for(int round=0;round<2;++round) {
            Authoring::ScopedTestAuthorIds ids; const auto g=generate(*parsed.design);
            const auto bytes=emitDatafile(g); if(round==0) first=bytes;
            else u.check(bytes==first,"unchanged generator exact bytes under fixed ID input");
        }
        // N2c: EVOLVER_UNIT_TEMPLATE_DUMP=<dir> writes each emitted file, to compare builds byte by byte.
        if(const auto dump=qEnvironmentVariable("EVOLVER_UNIT_TEMPLATE_DUMP");!dump.isEmpty()) {
            QFile out(QDir(dump).filePath(QFileInfo(info.resource).fileName()));if(out.open(QIODevice::WriteOnly))out.write(first);
        }
        u.check(!first.isEmpty() && QCryptographicHash::hash(first,QCryptographicHash::Sha256).toHex()==baseline.value(info.resource),"exact template SHA256: "+info.resource+" "+QString::fromLatin1(QCryptographicHash::hash(first,QCryptographicHash::Sha256).toHex()));
    }
    // Seed card: fluid shapes split wall chords after each equiangulate, refine and weed.
    for(const auto &info:templateLibrary()) {
        QFile file(info.resource); if(!file.open(QIODevice::ReadOnly)) continue; const auto parsed=readDesignFile(file.readAll()); if(!parsed.design) continue;
        bool shape=false; for(const auto &f:parsed.design->features) shape|=f.kind==FeatureKind::FluidShape&&!f.suppressed;
        const auto g=generate(*parsed.design);
        const auto text=QString::fromUtf8(emitDatafile(g)); const int chords=text.count(" and ee.vertex[1].on_constraint ");
        u.check(shape?chords==2*parsed.design->study.refinements+1:chords==0,QString("wall chord split only for fluid shapes: %1 %2").arg(info.resource).arg(chords));
        // Solve refuses a program whose blocks repeat an AuthorId (the chord split once did).
        QSet<QString> ids; bool unique=true;
        std::function<void(const QVector<Authoring::Statement> &)> visit=[&](const QVector<Authoring::Statement> &list) {
            for(const auto &s:list) { unique&=!ids.contains(s.authorId); ids.insert(s.authorId); visit(s.init); visit(s.step); visit(s.body); visit(s.elseBody); }
        };
        visit(g.program.statements);
        u.check(unique,"generated program block AuthorIds are unique: "+info.resource);
    }
    auto d=siDesignFixture(); d.units.length="m"; d.units.tension="N/m"; d.mesh.targetLength="0.5";
    d.gravity.magnitude="unused_invalid_uniform_expression"; d.acceleration.model="gradient"; d.acceleration.omega="0.1";
    d.fluids[0].density="1000"; d.fluids[1].density="1"; d.fluids[1].tension="1";
    Feature sphere; sphere.id=Authoring::newAuthorId(); sphere.name="Gas sphere"; sphere.kind=FeatureKind::Sphere; sphere.role=Role::Gas;
    sphere.fluid=d.fluids[1].id; sphere.dims={{"radius","1"}}; d.features={sphere};
    d.acceleration.axis={"0","0","2"}; d.acceleration.normal={"0","3","0"}; d.acceleration.cm={"1","2","3"};
    auto parameter=[](const GeneratedStudy &g,const QString &name)->double { for(const auto &p:g.model.parameters) if(p.name==name) return p.value.toDouble(); return NAN; };
    for(const auto &coefficient:{"hydrostatic","published"}) for(const auto &tidal:{"radial","full"}) {
        d.acceleration.coefficient=coefficient; d.acceleration.tidal=tidal;
        const auto g=generate(d); const auto bytes=emitDatafile(g);
        u.check(g.errors.isEmpty() && !bytes.isEmpty(),"free gas sphere generates: "+g.errors.join("; "));
        u.check(g.accelerationModel=="gradient" && g.coefficient==coefficient && g.tidal==tidal && g.omega==0.1,"provenance identifies field and orbit");
        u.check(parameter(g,"gg_k")==QString(coefficient==QString("published")?"1":"0.5").toDouble() && parameter(g,"gg_t")==double(tidal==QString("full")),"coefficient and tidal runtime controls");
        u.check(parameter(g,"gg_az")==1 && parameter(g,"gg_ny")==1 && std::abs(parameter(g,"gg_cz")-3/g.scales.L0)<1e-14,"unit directions and model-length centre");
        QString bondName; Id gradient;
        for(const auto &p:g.model.parameters) if(p.name.startsWith("ggbond_")) bondName=p.name;
        for(const auto &m:g.model.methodInstances) if(m.name.startsWith("ggrad_")) { gradient=m.authorId; u.check(m.method=="facet_vector_integral" && m.vectorIntegrand.size()==3 && m.vectorIntegrand[0].contains("gg_k") && m.vectorIntegrand[0].contains("gg_t"),"vector energy has radial and normal terms"); }
        const double expected=(1.-1000.)*.01*std::pow(g.scales.L0,3)/g.scales.sigma0;
        u.near(parameter(g,bondName),expected,std::abs(expected)*1e-14,"signed per-fluid density contrast");
        bool attached=!gradient.isEmpty(); for(const auto &f:g.model.facets) attached &= f.properties.quantities.contains(gradient);
        u.check(attached && g.model.settings.integralOrder1D.toInt()>=4 && g.model.settings.integralOrder2D.toInt()>=3,"field on every free facet with required quadrature");
        for(const auto &p:g.model.parameters) if(p.name.startsWith("bond_")) u.check(p.value.toDouble()==0,"gradient disables uniform gravity");
    }
    d.acceleration.model="both"; d.gravity.magnitude="1";
    u.check(generate(d).errors.join(";").contains("no support under gravity"),"both retains uniform load validation");
    d.gravity.magnitude="0"; u.check(generate(d).errors.isEmpty(),"both supports zero uniform load plus gradient");
    d.acceleration.model="off"; d.gravity.magnitude="invalid";
    const auto off=generate(d); u.check(off.errors.isEmpty() && !emitDatafile(off).contains("ggrad_"),"off disables both fields and ignores unused uniform expression");
    QString why; const auto wet=loadTemplate(":/fluid/templates/01-sessile-drop.fe",&why);
    if(wet) { auto w=*wet; w.acceleration.model="gradient"; u.check(generate(w).errors.isEmpty(),"plane wetted walls include gradient corrections"); }
    const auto nested=loadTemplate(":/fluid/templates/11-bubble-in-drop.fe",&why);
    if(nested) { auto n=*nested; n.acceleration.model="gradient"; n.acceleration.omega="0.1"; const auto g=generate(n); int fields=0; for(const auto &m:g.model.methodInstances) if(m.name.startsWith("ggrad_")) ++fields; u.check(g.errors.isEmpty() && fields==3,"nested gas includes reversed outer-fluid gradient contribution"); }
    d.acceleration.model="gradient"; d.acceleration.axis={"0","0","0"};
    u.check(!generate(d).errors.isEmpty(),"zero radial direction refused");
}

#include "fluid/vecmath.h"
// FIX-008: a rotation by a whole number of quarter turns writes exact 0 and +-1,
// so generated constraint formulas do not depend on cos(pi/2) round-off.
UNIT_SUITE(rotationQuarterTurns)
{
    using namespace Fluid;
    const double pi=std::acos(-1.0);
    for(int k=-8;k<=8;++k) {
        double c=2,s=2; cosSin(k*90*pi/180,c,s);
        const int q=((k%4)+4)%4;
        u.check(c==(q==0?1:q==2?-1:0)&&s==(q==1?1:q==3?-1:0),"exact quarter turn "+QString::number(k*90)+" degrees");
        cosSin(k*90*(pi/180),c,s);
        u.check(c==(q==0?1:q==2?-1:0)&&s==(q==1?1:q==3?-1:0),"exact quarter turn, other rounding, "+QString::number(k*90)+" degrees");
    }
    double c,s; cosSin(30*pi/180,c,s);
    u.check(c==std::cos(30*pi/180)&&s==std::sin(30*pi/180),"other angles use cos and sin unchanged");
    cosSin(pi/2+1e-12,c,s);
    u.check(c!=0,"an angle 1e-12 from a quarter turn is not snapped");
    const Vec3 p=rotateAxisAngle({0,0,1},{0,1,0},pi/2);
    u.check(p.x==1&&p.y==0&&p.z==0,"z rotated a quarter turn about y is exactly x");
    QString why;
    const auto ring=loadTemplate(":/fluid/templates/09-tank-ring.fe",&why);
    u.check(bool(ring),"tank ring loads: "+why);
    if(ring) {
        const auto text=QString::fromUtf8(emitDatafile(generate(*ring)));
        u.check(text.contains("formula: 0*x+1*y+0*z=")&&!text.contains("6.1230317691118863e-17"),"tank ring constraint has exact quarter-turn coefficients");
    }
}
