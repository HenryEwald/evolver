#include "legacyemission.h"
#include "unit.h"
#include "sidesignfixture.h"
#include "fluid/generator.h"
#include "fluid/templates.h"
#include "fluid/datafiledoc.h"
#include "authoring/testauthorids.h"
#include <QFile>
#include <QCryptographicHash>
UNIT_SUITE(generatorGradient)
{
    using namespace Fluid;
    // The three signed-wall fixtures group negative coefficients for the 2.70a lexer.
    // Hashes cover the emitted bytes without the plan 2026-12-05 solve record and
    // corner blocks (legacyemission.h); fluidSolveRecord and fluidCornerWetting test those.
    const QMap<QString,QByteArray> baseline{
        {":/fluid/templates/01-sessile-drop.fe","d7dda06b05aeb30db0722113f00fbb7c41a10b5e6d315bd113f7a50f78ec6c18"},
        {":/fluid/templates/02-pendant-drop.fe","a5e7fedb06112f2f6891a31b2b107a3318036bc266769c0065b3f4e65fc109ec"},
        {":/fluid/templates/03-inclined-drop.fe","210eb643c70f140dd0b33044ca43446becee117d7a6b421a2a7c228c8c75dd44"},
        {":/fluid/templates/04-sphere-drop.fe","f405eafce4a08fdca2e70cb7f4ca29dbe9614f0166bb0a093fe34db1e61203ec"},
        {":/fluid/templates/05-plate-bridge.fe","1ea5d61f9405fa164e992f3424dd17b4fa225b5acdda6cd3b07a102ec9c221ed"},
        {":/fluid/templates/06-rod-bridge.fe","023b1efe70590fad7fceee61a6a96a4037c173bbf9196377ea4dd5ade3e176bb"},
        {":/fluid/templates/07-sphere-bridge.fe","edae9f37c4c81ed913cc4efe47f1356c4662686ce7d7fad5630e471496c75765"},
        {":/fluid/templates/08-solder-column.fe","c28315b99666f60558a352f8985962f7235aa91bf55294c0e7c5775344124765"},
        {":/fluid/templates/09-tank-ring.fe","0c6bc94bc6f20fba05a79cb7c1ae912f628e6b22e6cddb038ed78f4f11e0525f"},
        {":/fluid/templates/10-two-layer.fe","3fd487217100bc5e3e4c153c1c9a6ef0a135def460929c25a13e01eddc462a67"},
        {":/fluid/templates/11-bubble-in-drop.fe","33d3b33cbfe849e827659d70e9a398990c1ce9d96030440abd7b99a008fec364"},
        {":/fluid/templates/12-double-bubble.fe","fdbda30d915f899d027f7c9ded74085e616c40ec3dc5e7eed5e0bf959de0f940"},
        {":/fluid/templates/13-spline-tank.fe","0e4d8b2e21a150faaa363cde0a1a03d3ab2d40a930a0802eaf0a4cf41af5e4da"},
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
            const auto bytes=withoutSolveRecordAndCorners(emitDatafile(g)); if(round==0) first=bytes;
            else u.check(bytes==first,"unchanged generator exact bytes under fixed ID input");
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
