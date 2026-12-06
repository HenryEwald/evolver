#include "unit.h"
#include "fluid/generator.h"
#include "fluid/geometry.h"
#include "fluid/freebody.h"
#include "fluid/fluidshape.h"
#include "fluid/templates.h"
#include "fluidfixture.h"
#include <QDir>
#include <QFile>
#include <QRegularExpression>
#include <QJsonDocument>
using namespace Fluid;
// Optional before/after byte evidence for the existing template datafiles.
// Plan 2026-12-05 step 2: the solve record wraps the final loop; schedule
// structure tests compare the operations without it.
static QVector<Authoring::Statement> scheduleWithoutSolveRecord(const Fluid::GeneratedStudy &s,int index=0)
{
    QSet<Authoring::AuthorId> record;
    for(const auto &v:s.program.variables)if(v.name.startsWith("gui_converge_"))record.insert(v.authorId);
    auto body=s.program.statements.value(index).body;
    body.removeIf([&](const Authoring::Statement &op){return op.kind==Authoring::Statement::Kind::Assignment&&record.contains(op.variable);});
    return body;
}
UNIT_SUITE(generatorTemplateBytes) {
    const auto directory=qEnvironmentVariable("CC_TEMPLATE_EMIT_DIR");
    if(directory.isEmpty())return;
    QDir().mkpath(directory);
    for(const auto &item:templateLibrary()) {
        QString why;const auto d=loadTemplate(item.resource,&why);
        u.check(d.has_value(),"template loads: "+why);if(!d)continue;
        const auto g=generate(*d);u.check(g.errors.isEmpty(),"template generates: "+g.errors.join("; "));
        auto text=QString::fromUtf8(emitDatafile(g));
        text.remove(QRegularExpression("^// evolver-fluid-design[^\\n]*\\n"));
        text.replace(QRegularExpression("@author [0-9a-f-]{36}"),"@author");
        QFile file(QDir(directory).filePath(QFileInfo(item.resource).fileName()));
        const auto bytes=text.toUtf8();u.check(file.open(QIODevice::WriteOnly)&&file.write(bytes)==bytes.size(),"template byte evidence written");
    }
}
UNIT_SUITE(studyFixedScaleWindow) {
    auto d=siDesignFixture();d.gravity.enabled=false;d.mesh.targetLength="0.4";
    Feature tank;tank.id=Authoring::newAuthorId();tank.name="Tank";tank.role=Role::Wall;tank.kind=FeatureKind::DomedTank;
    tank.dims={{"radius","1"},{"length","0"},{"low_aspect","1"},{"high_aspect","1"},{"wall","0"}};
    Feature gas;gas.id=Authoring::newAuthorId();gas.name="Gas";gas.role=Role::Gas;gas.kind=FeatureKind::Sphere;gas.fluid=d.fluids[1].id;gas.dims={{"radius","0.7"}};
    d.features={tank,gas};d.angles={{gas.fluid,tank.id,"0"}};d.study.fixedScaleWindow=true;d.study.tolerance="1e-10";d.study.convergenceIterations=10000;
    for(const int refinements:{0,1}) {
        d.study.refinements=refinements;const auto g=generate(d);u.check(g.errors.isEmpty(),"F1 spherical schedule generates: "+g.errors.join("; "));if(!g.errors.isEmpty())continue;
        const auto text=emitDatafile(g);const auto start=text.indexOf("fluid_solve :=");const auto solve=text.mid(start,text.indexOf("procedure fluid_report",start)-start);
        u.check(solve.indexOf("conj_grad off")<solve.indexOf("fluid_relax_converged := 0")&&solve.indexOf("fluid_window_count := 0")<solve.indexOf("go "),"F1 clears certificate/history before any approach motion");
        u.check(solve.indexOf("set scale 0.001")<solve.indexOf("optimize off")&&solve.indexOf("optimize off")<solve.indexOf("go 40"),"fixed mode and scale precede final forty steps");
        u.check(!solve.contains("hessian_seek")&&!solve.contains("conj_grad on")&&!solve.contains("gui_converge_previous"),"F1 has no Hessian/conjugate or old single-step stop");
        u.check(solve.contains("fluid_window_steps < 10000")&&solve.contains("fluid_window_count == 11")&&solve.contains("fluid_window_span <= (1e-10)")&&solve.contains("breakflag == 0"),"full window, original tolerance/cap and cancellation guard are explicit");
        u.check(solve.indexOf("fluid_window_e10 := fluid_window_e9")<solve.indexOf("fluid_window_e1 := fluid_window_e0"),"rolling history evicts oldest before replacing newest");
        for(int i=0;i<11;++i)u.check(g.program.variableNamed("fluid_window_e"+QString::number(i))!=nullptr,"each authoritative energy sample is published");
    }
    auto refused=[&](const FluidDesign &other,const QString &why){const auto g=generate(other);u.check(!g.errors.isEmpty()&&emitDatafile(g).isEmpty(),why+" refuses before emission");};
    auto other=d;other.study.conjugateGradient=true;refused(other,"CG conflict");other=d;other.study.hessianInterleave=true;refused(other,"H1 conflict");
    other=d;other.parameters.append({Authoring::newAuthorId(),"fluid_window_e0","1",true});refused(other,"reserved history parameter");
    other=d;other.features[0].dims["length"]="1e-12";refused(other,"nonzero tank length");
    other=d;other.features[0].dims["high_aspect"]="1.000000000001";refused(other,"nonspherical dome");
    for(const auto &seed:{"cube","box","ring"}){other=d;other.features[1].dims["seed_mesh"]=seed;refused(other,"explicit seed");}
    other=d;other.features.append(gas);refused(other,"multiple active gas bodies");other=d;other.sweep.body=gas.id;refused(other,"sweep");
    QString why;auto vane=loadTemplate(":/fluid/templates/15-zero-vane-tank.fe",&why);u.check(vane.has_value(),"vane fixture loads");if(vane){vane->study.fixedScaleWindow=true;refused(*vane,"Zero vanes");}
}
UNIT_SUITE(studyHessianInterleave) {
    auto d=siDesignFixture();d.gravity.enabled=false;d.units.length="m";d.mesh.targetLength="0.4";
    Feature tank;tank.id=Authoring::newAuthorId();tank.name="Tank";tank.role=Role::Wall;tank.kind=FeatureKind::DomedTank;
    tank.dims={{"radius","1"},{"length","0"},{"low_aspect","1"},{"high_aspect","1"},{"wall","0"}};
    Feature gas;gas.id=Authoring::newAuthorId();gas.name="Gas";gas.role=Role::Gas;gas.kind=FeatureKind::Sphere;gas.fluid=d.fluids[1].id;gas.dims={{"radius","0.7"}};
    d.features={tank,gas};d.angles={{gas.fluid,tank.id,"0"}};d.study.tolerance="1e-10";d.study.convergenceIterations=10000;
    for(const int refinements:{0,1}) {
        d.study.refinements=refinements;d.study.hessianInterleave=false;const auto plain=generate(d);
        d.study.hessianInterleave=true;const auto h1=generate(d);
        u.check(plain.errors.isEmpty()&&h1.errors.isEmpty(),"spherical gas/tank generates with and without H1: "+h1.errors.join("; "));
        if(!plain.errors.isEmpty()||!h1.errors.isEmpty())continue;
        const auto before=scheduleWithoutSolveRecord(plain),after=scheduleWithoutSolveRecord(h1);
        u.check(after.size()==before.size()+22,"H1 adds exactly two plain-gradient resets and twenty approach operations");
        if(after.size()!=before.size()+22)continue;
        u.check(after[0].actionId=="evolve.conjugate_gradient"&&after[0].arguments.value("state")=="off","H1 resets inherited conjugate gradients before all approach operations");
        bool unchanged=true;
        for(int i=0;i<before.size()-2;++i)unchanged&=after[i+1].actionId==before[i].actionId&&after[i+1].arguments==before[i].arguments;
        u.check(unchanged,"original contact refinement and approach operations retain order and arguments");
        const int begin=before.size()-1;bool cycles=true;
        for(int i=0;i<10;++i)cycles&=after[begin+2*i].actionId=="evolve.go"&&after[begin+2*i].arguments.value("count")=="4"
            &&after[begin+2*i+1].actionId=="analysis.hessian_seek"&&after[begin+2*i+1].arguments.value("maxscale")=="1";
        u.check(cycles,"exactly ten g4/Hessian-seek1 cycles follow the complete original approach");
        const int final=after.size()-3;
        u.check(after[final].actionId=="evolve.conjugate_gradient"&&after[final].arguments.value("state")=="off"
            &&after[final+1].actionId=="evolve.go"&&after[final+1].arguments.value("count")=="40"
            &&after.last().actionId=="evolve.converge"&&after.last().arguments.value("tolerance")=="1e-10"&&after.last().arguments.value("limit")=="10000","final40 and convergence remain plain with the exact existing tolerance and cap");
        const auto text=emitDatafile(h1);
        u.check(text.count("hessian_seek 1")==10&&text.contains("gui_converge_steps < 10000")&&text.contains("> 1e-10"),"structured H1 emits the bounded commands and unchanged convergence loop");
    }
    auto refused=[&](const FluidDesign &other,const QString &why) {
        const auto s=generate(other);u.check(!s.errors.isEmpty()&&s.errors.join("; ").contains("hessian_interleave")&&emitDatafile(s).isEmpty(),why+" refuses H1 without emission");
    };
    auto other=d;other.study.conjugateGradient=true;refused(other,"direct C++ conflicting options");
    other=d;other.features[0].dims["length"]="1e-12";refused(other,"nonzero capsule length (no proximity tolerance)");
    other=d;other.features[0].dims["low_aspect"]="0.5";refused(other,"nonspherical low dome");
    other=d;other.features[0].dims["high_aspect"]="1.000000000001";refused(other,"nonspherical high dome");
    other=d;other.features[0].dims["length"]="undefined_length";refused(other,"unresolved geometry expression");
    other=d;other.features[0].variableOffset="shift";refused(other,"variable-offset wall");
    for(const auto kind:{FeatureKind::CylinderTank,FeatureKind::BoxTank,FeatureKind::Sphere}) {
        other=d;other.features[0].kind=kind;refused(other,"other wall kind");
    }
    other=d;other.features[1].role=Role::Liquid;refused(other,"liquid body");
    other=d;other.features[1].kind=FeatureKind::SphericalCap;refused(other,"nonspherical gas feature");
    other=d;other.features[1].gasModel="ideal_gas";refused(other,"prescribed-pressure gas");
    for(const auto &seed:{"cube","box","ring"}) {
        other=d;other.features[1].dims["seed_mesh"]=seed;refused(other,"Sphere proxy with a nonspherical explicit seed");
    }
    other=d;auto second=gas;second.id=Authoring::newAuthorId();other.features.append(second);refused(other,"multiple or joined bodies");
    other=d;other.features[0].suppressed=true;refused(other,"missing active wall");
    other=d;other.sweep.body=gas.id;refused(other,"sweep procedure");
    QString why;auto zeroVane=loadTemplate(":/fluid/templates/15-zero-vane-tank.fe",&why);
    u.check(zeroVane.has_value(),"Zero vane refusal fixture loads: "+why);
    if(zeroVane){zeroVane->study.hessianInterleave=true;refused(*zeroVane,"specialized Zero vane generator");}
    other=d;other.features[0].dims["length"]="1-1";other.features[0].dims["low_aspect"]="2/2";other.features[0].dims["high_aspect"]="sqrt(1)";
    second.suppressed=true;other.features.append(second);
    u.check(generate(other).errors.isEmpty(),"equivalent evaluated dimensions and suppressed extra features are supported");
}
UNIT_SUITE(studyConjugateGradient) {
    auto checkSchedule=[&](const GeneratedStudy &s,const QString &context) {
        u.check(s.errors.isEmpty(),context+": "+s.errors.join("; "));if(!s.errors.isEmpty())return;
        const auto body=scheduleWithoutSolveRecord(s);
        u.check(body.size()>=4,context+" schedule has approach and certification");if(body.size()<4)return;
        u.check(body.first().actionId=="evolve.conjugate_gradient"&&body.first().arguments.value("state")=="on",context+" enables conjugate gradients first");
        u.check(body[body.size()-3].actionId=="evolve.conjugate_gradient"&&body[body.size()-3].arguments.value("state")=="off"&&body[body.size()-2].actionId=="evolve.go"&&body[body.size()-2].arguments.value("count")=="40",context+" final40 steps are plain gradient");
        u.check(body.last().actionId=="evolve.converge"&&body.last().arguments.value("tolerance")=="1e-10"&&body.last().arguments.value("limit")=="10000",context+" final convergence keeps tolerance and cap");
    };
    auto d=sessileDesign(90,false);d.study.conjugateGradient=true;d.study.tolerance="1e-10";d.study.convergenceIterations=10000;
    checkSchedule(generate(d),"single body");
    auto fluid=d.fluids[1];fluid.id=Authoring::newAuthorId();fluid.name="Oil";d.fluids.append(fluid);
    auto a=d.features[1];auto b=a;b.id=Authoring::newAuthorId();b.name="Right";b.fluid=fluid.id;b.origin.x="1";
    d.features={a,b};d.angles.clear();d.tensions={{a.fluid,b.fluid,"30"}};
    const auto merged=generate(d);u.check(merged.model.bodies.size()==2,"conjugate approach fixture has two bodies");checkSchedule(merged,"merged bodies");
    QString why;auto zeroVane=loadTemplate(":/fluid/templates/15-zero-vane-tank.fe",&why);
    u.check(zeroVane.has_value(),"Zero (vane) refusal fixture loads: "+why);
    if(zeroVane){zeroVane->study.conjugateGradient=true;const auto refused=generate(*zeroVane);u.check(refused.errors.contains("conjugate_gradient is not available for Zero (vane) studies")&&emitDatafile(refused).isEmpty(),"specialized seam program refuses an unsupported approach instead of ignoring it");}
    for(const auto kind:{FeatureKind::CylinderTank,FeatureKind::BoxTank}) {
        auto tankDesign=siDesignFixture();tankDesign.gravity.enabled=false;tankDesign.units.length="m";tankDesign.mesh.targetLength="0.2";
        Feature tank;tank.id=Authoring::newAuthorId();tank.name="Tank";tank.kind=kind;tank.role=Role::Wall;
        tank.dims=kind==FeatureKind::CylinderTank?QMap<QString,QString>{{"radius","1"},{"height","3"},{"wall","0.1"}}:QMap<QString,QString>{{"width","2"},{"depth","2"},{"height","3"},{"wall","0.1"}};
        tankDesign.features={tank};auto fill=tankFill(tankDesign,tank.id,tankDesign.fluids[1].id,"1/3",true,nullptr);
        u.check(fill.has_value(),"tank refusal fixture has a valid fill");if(!fill)continue;
        if(kind==FeatureKind::BoxTank){fill->dims["width"]="1";fill->dims["depth"]="1";}
        tankDesign.features.append(*fill);tankDesign.angles={{fill->fluid,tank.id,"60"}};
        const auto baseline=generate(tankDesign);u.check(baseline.errors.isEmpty(),"tank contact is valid without conjugate approach: "+baseline.errors.join("; "));
        tankDesign.study.conjugateGradient=true;const auto refused=generate(tankDesign);
        u.check(refused.errors.contains("conjugate_gradient is not available for cylinder or box tank contacts (D-165)")&&emitDatafile(refused).isEmpty(),"D-165 tank contact refuses conjugate approach without emission: "+refused.errors.join("; "));
    }
}
UNIT_SUITE(studyConvergence) {
    auto d=sessileDesign(90,false);d.study.tolerance="1e-10";
    auto generated=generate(d);
    u.check(generated.errors.isEmpty() && emitDatafile(generated).contains("gui_converge_steps < 2000"),"default generated convergence cap remains 2000");
    d.study.convergenceIterations=10000;generated=generate(d);const auto text=emitDatafile(generated);
    u.check(generated.errors.isEmpty() && text.contains("gui_converge_steps < 10000") && text.contains("> 1e-10"),"generated loop extends workload while preserving exact tolerance");
    d.study.convergenceIterations=0;u.check(!generate(d).errors.isEmpty(),"invalid direct design cap refused before emission");
}
UNIT_SUITE(circularLiquidJoin) {
    auto d=siDesignFixture();d.gravity.enabled=false;d.units.system="dimensionless";
    Feature cap;cap.id=Authoring::newAuthorId();cap.name="Cap";cap.role=Role::Liquid;cap.fluid=d.fluids[1].id;
    cap.kind=FeatureKind::SphericalCap;cap.dims={{"base_radius","1"},{"height","1"}};
    cap.rotationAxis={"1","0","0"};cap.rotationDegrees="180";cap.origin.z="-0.5";
    auto cylinder=cap;cylinder.id=Authoring::newAuthorId();cylinder.name="Cylinder";
    cylinder.kind=FeatureKind::Cylinder;cylinder.rotationDegrees="0";cylinder.dims={{"radius","1"},{"height","0.5"}};
    d.features={cap,cylinder};QStringList errors;
    auto joined=evaluate(d,&errors);joinLiquids(d,joined);
    u.check(errors.isEmpty()&&joined.size()==1,"equal circular faces join same liquid");
    if(joined.size()==1) {
        u.check(joined[0].faces.size()==3&&joined[0].joined.size()==1,"interface disks removed and alias retained");
        u.near(joined[0].volume,2*M_PI/3+M_PI/2,1e-12,"joined cap/cylinder volume");
    }
    d.tensions={{cap.fluid,cap.fluid,"1"}};auto separate=evaluate(d,&errors);joinLiquids(d,separate);
    u.check(separate.size()==2,"explicit same-fluid interface keeps separate bodies");d.tensions.clear();
    d.features[1].dims["radius"]="0.9";auto partial=evaluate(d,&errors);joinLiquids(d,partial);
    u.check(partial.size()==1&&partial[0].faces.size()==4,"smaller disk retains existing annular join");
    d.features[1].dims["radius"]="1";d.features[1].fluid=Authoring::newAuthorId();
    auto different=evaluate(d,&errors);joinLiquids(d,different);
    u.check(different.size()==2,"different fluids never join");
}
UNIT_SUITE(fluidGas) {
    auto d=siDesignFixture();d.gravity.enabled=false;d.mesh.targetLength="0.1";
    auto gas=d.fluids[1];gas.id=Authoring::newAuthorId();gas.name="Gas";gas.density="1";d.fluids.append(gas);
    Feature bubble;bubble.id=Authoring::newAuthorId();bubble.name="Bubble";bubble.role=Role::Gas;bubble.fluid=gas.id;bubble.kind=FeatureKind::Sphere;bubble.dims={{"radius","0.3"},{"ambient_pressure","101325"}};d.features={bubble};
    auto fixed=generate(d);u.check(fixed.errors.isEmpty()&&fixed.model.bodies.size()==1&&fixed.model.bodies[0].targetVolume.has_value(),"fixed-volume bubble generates and validates");
    d.features[0].gasModel="ideal_gas";auto ideal=generate(d);
    u.check(ideal.errors.isEmpty(),"ideal gas generates: "+ideal.errors.join("; "));
    u.check(ideal.model.bodies.size()==1&&!ideal.model.bodies[0].targetVolume&& !ideal.model.bodies[0].pressure.isEmpty(),"ideal gas prescribed ambient pressure, no target");
    u.check(emitDatafile(ideal).toUpper().contains("PRESSURE "),"ideal gas PRESSURE header emitted");
    u.check(!emitDatafile(ideal).contains("parameter ambient_pressure =")&&ideal.model.bodies[0].pressure=="fluid_ambient_pressure","ideal gas parameter avoids reserved ambient_pressure token");
    d.features[0].gasModel="unknown";u.check(!generate(d).errors.isEmpty(),"unknown gas model refused");
    d.features[0].gasModel="fixed_volume";d.features[0].origin.z="0.5";d.features[0].dims["radius"]="0.1";d.mesh.targetLength="0.04";d.gravity.enabled=true;
    Feature tank;tank.id=Authoring::newAuthorId();tank.name="Tank";tank.kind=FeatureKind::CylinderTank;tank.role=Role::Wall;tank.dims={{"radius","1"},{"height","3"},{"wall","0.1"}};d.features.prepend(tank);
    const auto fill=tankFill(d,tank.id,d.fluids[1].id,"1",false,nullptr);if(fill)d.features.insert(1,*fill);
    d.tensions={{d.fluids[1].id,gas.id,"72.75"}};
    const auto buoyant=generate(d);u.check(buoyant.errors.isEmpty(),"nested gas supported by filled tank: "+buoyant.errors.join("; "));
    bool negative=false;for(const auto &p:buoyant.model.parameters)if(p.name.startsWith("bond_Gas"))negative=p.value.toDouble()<0;
    u.check(negative,"gas owns negative Bond parameter for buoyancy");
}
UNIT_SUITE(fluidMultiphase) {
    auto d=siDesignFixture();d.gravity.enabled=false;d.mesh.targetLength="0.2";
    auto fluid=d.fluids[1];fluid.id=Authoring::newAuthorId();fluid.name="Oil";d.fluids.append(fluid);
    Feature a;a.id=Authoring::newAuthorId();a.name="Left";a.fluid=d.fluids[1].id;a.dims={{"width","1"},{"depth","1"},{"height","1"}};
    auto b=a;b.id=Authoring::newAuthorId();b.name="Right";b.fluid=fluid.id;b.origin.x="1";
    d.features={a,b};d.tensions={{a.fluid,b.fluid,"30"}};auto s=generate(d);
    u.check(s.errors.isEmpty(),"coincident boxes: "+s.errors.join("; "));
    u.check(s.model.bodies.size()==2,"two bodies");
    int shared=0;bool reversed=true,tension=true;
    if(s.model.bodies.size()==2)for(auto x:s.model.bodies[0].boundary)for(auto y:s.model.bodies[1].boundary)if(x.target==y.target){++shared;reversed&=x.reversed!=y.reversed;for(const auto &f:s.model.facets)if(f.authorId==x.target)tension&=f.properties.density=="tension_Water_Oil";}
    u.check(shared>0&&reversed&&tension,"one shared interface with opposite body orientation and pair tension");
    // D-257: zero gravity emits no gravity energy unless a runtime parameter keeps the general form.
    bool none=true;for(const auto &i:s.model.methodInstances)none&=!i.name.startsWith("gravity_");
    u.check(none,"fixed zero gravity emits no gravity energy");
    auto live=d;live.parameters.append({Authoring::newAuthorId(),"live_k","1",true});const auto ls=generate(live);
    bool twin=false;for(const auto &i:ls.model.methodInstances)twin|=i.name.contains("negated")&&i.method=="facet_vector_integral";
    u.check(ls.errors.isEmpty()&&twin,"opposite body gravity uses a negated twin");
    a.kind=b.kind=FeatureKind::Sphere;a.dims={{"radius","1"}};b.dims={{"radius","0.3"}};b.origin={};d.features={a,b};d.mesh.targetLength="0.1";s=generate(d);
    u.check(s.errors.isEmpty()&&s.model.bodies.size()==2,"nested spheres: "+s.errors.join("; "));
    if(s.model.bodies.size()==2){int count=0;for(auto x:s.model.bodies[0].boundary)for(auto y:s.model.bodies[1].boundary)if(x.target==y.target&&x.reversed!=y.reversed)++count;u.check(count==s.model.bodies[1].boundary.size(),"whole inner sphere bounds both bodies");
        u.near(s.model.bodies[0].targetVolume->toDouble()+s.model.bodies[1].targetVolume->toDouble(),4*M_PI*1e-9/3/std::pow(s.scales.L0,3),1e-12,"nested targets partition outer volume");}
    d.features[1].origin.x="0.9";s=generate(d);u.check(s.errors.join(" ").contains("Left")&&s.errors.join(" ").contains("Right"),"intersecting spheres refused naming both features");
    auto separated=sessileDesign(60,false);separated.fluids.append(fluid);auto floating=separated.features[1];floating.id=Authoring::newAuthorId();floating.name="Floating";floating.fluid=fluid.id;floating.origin={"3","0","2"};separated.features.prepend(floating);
    const auto allContacts=generate(separated);bool refined=false;for(const auto &statement:allContacts.program.statements)for(const auto &operation:statement.body)refined|=operation.actionId=="mesh.refine_selected";
    u.check(allContacts.errors.isEmpty()&&refined,"solve refines contact lines of later bodies too");
    auto cap=sessileDesign(90,false);cap.mesh.targetLength="0.04";cap.fluids.append(fluid);cap.features[1].kind=FeatureKind::SphericalCap;cap.features[1].dims={{"base_radius","1"},{"height","1"}};
    auto cavity=cap.features[1];cavity.id=Authoring::newAuthorId();cavity.name="Inner";cavity.fluid=fluid.id;cavity.kind=FeatureKind::Sphere;cavity.dims={{"radius","0.1"}};cavity.origin.z="0.5";cap.features.append(cavity);cap.tensions={{cap.fluids[1].id,fluid.id,"72.75"}};
    const auto nestedCap=generate(cap);bool innerBoundary=false;if(nestedCap.model.bodies.size()==2)for(auto r:nestedCap.model.bodies[0].boundary)for(auto t:nestedCap.model.bodies[1].boundary)innerBoundary|=r.target==t.target&&r.reversed!=t.reversed;
    u.check(nestedCap.errors.isEmpty()&&innerBoundary,"sphere inside cap is nested, not spuriously separated");
    auto layers=sessileDesign(90,true);layers.fluids.append(fluid);auto upper=layers.features[1];upper.id=Authoring::newAuthorId();upper.name="Upper";upper.fluid=fluid.id;upper.origin.z="1";layers.features.append(upper);layers.tensions={{layers.fluids[1].id,fluid.id,"72.75"}};
    const auto supported=generate(layers);u.check(supported.errors.isEmpty(),"upper liquid supported through shared interface: "+supported.errors.join("; "));
    layers.features.removeFirst();u.check(generate(layers).errors.join(" ").contains("no support under gravity"),"unsupported connected liquids refused");
    auto unequal=sessileDesign(90,false);unequal.features.removeFirst();unequal.units.length="m";unequal.mesh.targetLength="0.15";unequal.fluids.append(fluid);unequal.features[0].origin.x="-0.5";
    auto small=unequal.features[0];small.id=Authoring::newAuthorId();small.name="Small";small.fluid=fluid.id;small.origin.x="0.3";small.dims["width"]="0.6";unequal.features.append(small);unequal.tensions={{unequal.fluids[1].id,fluid.id,"72.75"}};
    const auto pair=generate(unequal);u.check(pair.errors.isEmpty(),"unequal double-bubble boxes: "+pair.errors.join("; "));
    auto caps=unequal;caps.mesh.targetLength="0.2";for(int i=0;i<2;++i){auto &f=caps.features[i];f.kind=FeatureKind::SphericalCap;f.dims={{"base_radius","0.55"},{"height","0.9"}};f.origin={};f.rotationAxis={"0","1","0"};f.rotationDegrees=i?"-90":"90";}
    const auto rotated=generate(caps);int commonFaces=0;if(rotated.model.bodies.size()==2)for(auto r:rotated.model.bodies[0].boundary)for(auto t:rotated.model.bodies[1].boundary)commonFaces+=r.target==t.target&&r.reversed!=t.reversed;
    u.check(rotated.errors.isEmpty()&&commonFaces>0,"rotated coincident disks share the complete interface: "+rotated.errors.join("; "));
    auto contactPair=unequal;auto plate=sessileDesign().features[0];plate.dims={{"width","10"},{"depth","10"},{"thickness","1"}};contactPair.features.prepend(plate);auto wallPair=generate(contactPair);
    bool namesFit=true,twinWet=false;for(const auto &i:wallPair.model.methodInstances){namesFit&=i.name.size()<40;twinWet|=i.name.contains("negated")&&i.method=="edge_vector_integral";}
    u.check(wallPair.errors.isEmpty()&&namesFit&&twinWet,"wall twins fit legacy read_method_instance 40-byte buffer");
    auto annulus=unequal;annulus.mesh.targetLength="0.15";auto &ring=annulus.features[0];ring.kind=FeatureKind::Cylinder;ring.origin={};ring.dims={{"radius","2"},{"inner_radius","1"},{"height","2"}};
    auto &core=annulus.features[1];core.kind=FeatureKind::Cylinder;core.origin={};core.dims={{"radius","1"},{"height","2"}};
    const auto radial=generate(annulus);int commonCylinder=0;if(radial.model.bodies.size()==2)for(auto r:radial.model.bodies[0].boundary)for(auto t:radial.model.bodies[1].boundary)commonCylinder+=r.target==t.target&&r.reversed!=t.reversed;
    u.check(radial.errors.isEmpty()&&commonCylinder>0,"coincident annulus/core cylinder interface: "+radial.errors.join("; "));
    core.kind=FeatureKind::Sphere;core.origin={"1.5","0","1"};core.dims={{"radius","0.3"}};
    const auto inRing=generate(annulus);u.check(inRing.errors.isEmpty(),"sphere nested outside annulus inner wall: "+inRing.errors.join("; "));
}
UNIT_SUITE(fluidContainers) {
    auto d=siDesignFixture();d.gravity.enabled=false;d.units.length="m";d.mesh.targetLength="0.2";
    Feature tank;tank.id=Authoring::newAuthorId();tank.name="Tank";tank.kind=FeatureKind::CylinderTank;tank.role=Role::Wall;tank.dims={{"radius","1"},{"height","3"},{"wall","0.1"}};
    Feature fill;fill.id=Authoring::newAuthorId();fill.name="Fill";fill.kind=FeatureKind::Cylinder;fill.fluid=d.fluids[1].id;fill.dims={{"radius","1"},{"height","1"}};
    d.features={tank,fill};d.angles={{fill.fluid,tank.id,"60"}};
    QString why;const auto fraction=tankFill(d,tank.id,fill.fluid,"1/3",true,&why);
    u.check(fraction&&fraction->kind==FeatureKind::Cylinder&&fraction->origin.z==tank.origin.z,"fill fraction preserves tank interior and placement");
    u.check(!tankFill(d,tank.id,fill.fluid,"1",true,&why)&&why.contains("rim"),"rim fill refused");
    u.check(tankFill(d,tank.id,fill.fluid,"1",false,&why).has_value(),"fill height accepted");
    const auto s=generate(d);u.check(s.errors.isEmpty(),"tank generation: "+s.errors.join("; "));
    if(!s.errors.isEmpty())return;
    const auto &first=s.program.statements[0].body[0];u.check(first.actionId=="evolve.conjugate_gradient"&&first.arguments.value("state")=="off","container solve explicitly resets inherited conjugate gradients");
    const auto floor=s.wallConstraintName.value(tank.id+"/0"),side=s.wallConstraintName.value(tank.id+"/1");
    int floorEdges=0,sideEdges=0;for(const auto &e:s.model.edges)for(const auto &id:e.properties.constraints){const auto c=s.model.constraint(id);if(c&&!c->nonnegative&&!c->nonpositive){floorEdges+=c->sourceLabel==floor;sideEdges+=c->sourceLabel==side;}}
    u.check(floorEdges==0&&sideEdges>0,"fully wetted floor, one side contact loop");
    u.near(s.model.bodies[0].volconst.toDouble(),0,1e-12,"floor corner content independently zero at z=0");
    // Plan 2026-12-05 step 1: the fully wetted floor's rim now closes the
    // floor face in the engine (volconst), not in the reference constant.
    u.near(s.energyConstant,0,1e-12,"floor wetting no longer in the reference constant");
    u.near(s.cornerWettingConstant,-0.5*M_PI/std::pow(s.scales.L0,2),1e-12,"floor wetting constant carried by the engine");
    {
        const auto floorWall=std::find_if(s.reportWalls.cbegin(),s.reportWalls.cend(),[](const auto &w){return w.cornerArea!=0;});
        u.check(floorWall!=s.reportWalls.cend()&&std::fabs(floorWall->cornerArea-M_PI/std::pow(s.scales.L0,2))<=1e-12*M_PI/std::pow(s.scales.L0,2),"cylinder fill floor rim closes +pi R^2 (fill loop order)");
    }
    d.features[0].origin.z="2";d.features[1].origin.z="2";const auto shifted=generate(d);
    u.check(shifted.errors.isEmpty(),"translated tank generates");
    if(shifted.errors.isEmpty())u.near(shifted.model.bodies[0].volconst.toDouble(),0,1e-12,"translated corner: floor -2pi/3 plus side +2pi/3 cancel");
    if(shifted.errors.isEmpty()){const double gravity=-2*M_PI/std::pow(shifted.scales.L0,4);u.near(shifted.gravityConstants.value("bond_Water"),gravity,1e-12*std::fabs(gravity),"translated floor gravity corner independently -area*z^2/2");}
    auto corner=sessileDesign(60,false);auto wall=corner.features[0];wall.id=Authoring::newAuthorId();wall.name="Side";wall.rotationAxis={"0","1","0"};wall.rotationDegrees="90";wall.origin.x="-0.5";corner.features.append(wall);
    u.check(generate(corner).errors.join(" ").contains("corner"),"free contact line meeting perpendicular walls refused");
}
UNIT_SUITE(fluidGenerator) {
    auto d=sessileDesign();auto s=generate(d);
    u.check(s.errors.isEmpty(),"sessile generation: "+s.errors.join("; "));
    QStringList validation;for(const auto &v:s.model.validate())if(v.severity==Authoring::Diagnostic::Error)validation.append(v.message);
    u.check(validation.isEmpty(),"author model validates: "+validation.join("; "));
    u.check(s.model.constraints.size()==2,"contact and guard constraints");
    if(s.model.constraints.size()==2){u.check(s.model.constraints[0].integrands.content.size()==3&&!s.model.constraints[0].nonnegative,"two-sided contact has content");u.check(s.model.constraints[1].nonpositive||s.model.constraints[1].nonnegative,"guard one-sided without content");}
    QMap<Id,double> zs;for(const auto &v:s.model.vertices)zs[v.authorId]=v.coordinates[2].toDouble();
    QMap<Id,Authoring::Edge> es;for(const auto &e:s.model.edges)es[e.authorId]=e;
    bool bottom=false;for(const auto &f:s.model.facets){bool all=true;for(const auto &r:f.boundary){auto e=es[r.target];all&=std::fabs(zs[e.tail])<1e-12&&std::fabs(zs[e.head])<1e-12;}bottom|=all;}
    u.check(!bottom,"wetted facets omitted");bool contact=false,instances=true;
    for(const auto &e:s.model.edges)if(!s.model.constraints.isEmpty()&&e.properties.constraints.contains(s.model.constraints[0].authorId)){contact=true;instances&=e.properties.quantities.size()==4;}
    u.check(contact&&instances,"contact edges carry wetting, area, length and pressure-height instances (the floor's gravity correction is exactly zero, D-257)");
    {auto live=d;live.parameters.append({Authoring::newAuthorId(),"live_k","1",true});const auto ls=generate(live);bool liveContact=false,liveInstances=true;
     for(const auto &e:ls.model.edges)if(!ls.model.constraints.isEmpty()&&e.properties.constraints.contains(ls.model.constraints[0].authorId)){liveContact=true;liveInstances&=e.properties.quantities.size()==5;}
     u.check(ls.errors.isEmpty()&&liveContact&&liveInstances,"general form: contact edges carry wetting, gravity, area, length and pressure-height instances");}
    if(!s.model.bodies.isEmpty())u.near(s.model.bodies[0].targetVolume->toDouble(),1e-9/std::pow(s.scales.L0,3),1e-12,"target volume scaled");
    s=generate(d,{true});bool wet=false;for(const auto &f:s.model.facets)wet|=f.properties.density=="-tension_Water*cos(theta_Water_Plate*pi/180)";
    u.check(wet,"closed variant has wet facets");bool namedWet=false;for(const auto &i:s.model.methodInstances)namedWet|=i.name.startsWith("wetting_");u.check(!namedWet,"closed variant has no wetting instance");
    auto unsupported=d;unsupported.features.removeFirst();u.check(generate(unsupported).errors.join(" ").contains("no support under gravity"),"unsupported liquid refused");
    d.angles[0].degrees="0";
    u.check(generate(d).errors.join(" ").contains("containment needs"),"zero-angle open planar support explicitly refused");
    d.angles[0].degrees="180";
    u.check(generate(d).errors.join(" ").contains("strictly between"),"contact angle upper limit");
    for(double theta:{5,175}){d.angles[0].degrees=QString::number(theta);auto g=generate(d);u.check(g.errors.isEmpty()&&!g.warnings.isEmpty(),"near-limit contact angle warning");}
    d=sessileDesign();d.features[0].kind=FeatureKind::Sphere;d.features[0].dims={{"radius","10"}};
    u.check(!generate(d).errors.isEmpty(),"unsupported floating drop still refused");
}
UNIT_SUITE(generatorRuntimeAngle) {
    auto literal=sessileDesign(60,false);literal.parameters.append({Authoring::newAuthorId(),"th","60",true});
    const auto before=generate(literal);auto d=literal;d.angles[0].degrees="th";const auto runtime=generate(d);
    u.check(runtime.errors.isEmpty(),"runtime contact generates: "+runtime.errors.join("; "));
    bool separate=false;for(const auto &p:runtime.model.parameters)separate|=p.name.startsWith("theta_");
    u.check(!separate&&emitDatafile(runtime).contains("cos(th*pi/180)"),"direct runtime binding without generated theta parameter");
    d.angles[0].degrees=" TH ";const auto mixed=generate(d);
    u.check(mixed.errors.isEmpty()&&emitDatafile(mixed).contains("cos(th*pi/180)"),"trimmed case-insensitive name binds emitted spelling");
    d.angles[0].degrees="th+0";const auto expression=generate(d);
    u.check(expression.errors.isEmpty()&&emitDatafile(expression).contains("cos(theta_"),"compound expression retains numeric theta");
    d=literal;d.parameters[0].runtime=false;d.angles[0].degrees="th";const auto fixed=generate(d);
    u.check(fixed.errors.isEmpty()&&emitDatafile(fixed).contains("cos(theta_"),"nonruntime name retains numeric theta");
    auto two=bridgeDesign();two.parameters.append({Authoring::newAuthorId(),"Th","60",true});
    two.angles={{two.features[2].fluid,two.features[0].id,"th"},{two.features[2].fluid,two.features[1].id,"TH"}};const auto shared=generate(two);
    u.check(shared.errors.isEmpty()&&shared.reportWalls.size()==2&&shared.reportWalls[0].theta=="Th"&&shared.reportWalls[1].theta=="Th","two contacts share runtime angle: "+shared.errors.join("; "));
    d=literal;d.parameters[0].expression="180";d.angles[0].degrees="TH";
    u.check(generate(d).errors.join(" ").contains("strictly between"),"checks use current runtime parameter value");
    const auto directory=qEnvironmentVariable("CC_RUNTIME_ANGLE_EMIT_DIR");if(directory.isEmpty())return;
    QDir().mkpath(directory);
    for(const auto &entry:QVector<QPair<QString,GeneratedStudy>>{{"literal",before},{"runtime",runtime}}) {
        auto text=QString::fromUtf8(emitDatafile(entry.second));text.remove(QRegularExpression("^// evolver-fluid-design[^\\n]*\\n"));text.remove(QRegularExpression("// @author[^\\n]*"));
        QFile file(QDir(directory).filePath(entry.first+".fe"));const auto bytes=text.toUtf8();u.check(file.open(QIODevice::WriteOnly)&&file.write(bytes)==bytes.size(),"export "+entry.first);
    }
    QFile reference(QDir(directory).filePath("reference.json"));const double area=1e-6/std::pow(runtime.scales.L0,2);
    const auto bytes=QJsonDocument(QJsonObject{{"area",area},{"volume",1e-9/std::pow(runtime.scales.L0,3)}}).toJson();
    u.check(reference.open(QIODevice::WriteOnly)&&reference.write(bytes)==bytes.size(),"export independent cube measures");
}

namespace {
FluidDesign prismPlugDesign(bool circle=false) {
    auto d=FluidDesign::empty();d.gravity.enabled=false;d.mesh.targetLength="0.1";
    Sketch sketch;sketch.id=Authoring::newAuthorId();sketch.name="Profile";
    const double r=M_PI/(1+M_PI),half=r/2;
    auto entity=[&](EntityKind kind,int a,int b,int centre,double radius) {
        SketchEntity e;e.id=int(sketch.entities.size());e.kind=kind;e.a=a;e.b=b;e.centre=centre;e.radius=radius;sketch.entities.append(e);
    };
    if(circle){sketch.points={{0,0,0}};entity(EntityKind::Circle,-1,-1,0,1);}
    else {sketch.points={{0,-half,0},{1,half,0},{2,-half,-r},{3,half,-r},{4,half,r},{5,-half,r}};
        entity(EntityKind::Line,2,3,-1,0);entity(EntityKind::Arc,3,4,1,r);entity(EntityKind::Line,4,5,-1,0);entity(EntityKind::Arc,5,2,0,r);}
    d.sketches={sketch};Feature wall;wall.id=Authoring::newAuthorId();wall.name="Tube";wall.kind=FeatureKind::Extrude;wall.role=Role::Wall;wall.sketch=sketch.id;wall.distance="4";wall.dims={{"tube","inside"},{"extent","infinite"}};
    Feature plug;plug.id=Authoring::newAuthorId();plug.name="Plug";plug.kind=FeatureKind::FluidShape;plug.fluid=d.fluids[1].id;plug.dims={{"host",wall.id},{"shape","plug"},{"volume","2"}};
    d.features={wall,plug};d.angles={{plug.fluid,wall.id,"60"}};return d;
}
}
UNIT_SUITE(generatorPrism) {
    auto d=prismPlugDesign();const auto study=generate(d);
    u.check(study.errors.isEmpty(),"slot plug generates: "+study.errors.join("; "));if(!study.errors.isEmpty())return;
    u.check(generate(d,{true}).errors.join(" ").contains("closed wetted-face reference"),"free-only seed cannot silently generate a closed-face reference");
    auto offset=d;offset.features[0].variableOffset="shift";
    u.check(generate(offset).errors.join(" ").contains("variable wall offset is not available for prism"),"prism cannot silently use revolution offset fields");
    const auto text=emitDatafile(study);
    u.check(!text.isEmpty()&&study.model.bodies.size()==1,"one body emits");
    u.check(study.model.constraints.size()==2,"one contact and one guard");
    if(study.model.constraints.size()==2) {
        const auto &contact=study.model.constraints[0],&guard=study.model.constraints[1];
        u.check(contact.formula.contains("maximum(")&&contact.formula.endsWith("=0"),"slot level set");
        u.check(guard.formula==contact.formula&&guard.nonnegative&&!guard.nonpositive,"same inward-positive guard");
        u.check(contact.convex&&!guard.convex,"CONVEX only on contact");
        u.check(contact.integrands.content.size()==3&&guard.integrands.content.isEmpty(),"content only on contact");
        QMap<Id,int> uses;for(const auto &f:study.model.facets)for(const auto &edge:f.boundary)++uses[edge.target];
        int contactEdges=0,freeVertices=0;bool integrals=true;
        for(const auto &edge:study.model.edges)if(edge.properties.constraints.contains(contact.authorId)) {
            ++contactEdges;integrals&=edge.properties.quantities.size()==3&&uses[edge.authorId]==1;
        }
        for(const auto &v:study.model.vertices)if(!v.properties.constraints.contains(contact.authorId)) {
            ++freeVertices;integrals&=v.properties.constraints.contains(guard.authorId);
        }
        u.check(contactEdges>=48&&freeVertices>0&&integrals,QString("both rims carry three wall instances (fixed zero Bond, D-257) and free vertices are guarded (%1 edges, %2 free vertices, integrals %3)").arg(contactEdges).arg(freeVertices).arg(integrals));
        u.check(!text.contains("gravity_wall"),"fixed zero-Bond prism emits no gravity_wall");
        auto live=d;live.parameters.append({Authoring::newAuthorId(),"prism_live","1",true});
        const auto general=generate(live);int generalEdges=0;bool generalFour=general.errors.isEmpty()&&general.model.constraints.size()==2;
        if(generalFour)for(const auto &edge:general.model.edges)if(edge.properties.constraints.contains(general.model.constraints[0].authorId)){++generalEdges;generalFour&=edge.properties.quantities.size()==4;}
        u.check(generalFour&&generalEdges>=48,QString("general prism keeps four wall instances with gravity_wall (%1 edges)").arg(generalEdges));
    }
    bool wetting=false;for(const auto &i:study.model.methodInstances)if(i.name.startsWith("wetting_"))wetting=i.vectorIntegrand.join(" ").contains("cos(theta_");
    u.check(wetting,"wetting uses contact angle");
    u.check(study.model.settings.integralOrder1D=="8","prism quadrature order eight");
    u.check(study.reportWalls.size()==1&&!study.reportWalls[0].planar&&!study.reportWalls[0].area.isEmpty()&&!study.reportWalls[0].length.isEmpty(),"curved wall area and contact length report");
    u.near(study.energyConstant,0,0,"no prism reference energy constant");
    u.near(study.model.bodies[0].volconst.toDouble(),0,0,"no prism reference volume constant");
    u.check(text.contains("gap_constant 1")&&text.contains("gap_constant := 1"),"header and explicit reporting reset");
    const auto solve=scheduleWithoutSolveRecord(study);
    u.check(solve.size()>2&&solve[solve.size()-2].internal=="gap_constant"&&solve.last().actionId=="evolve.go"&&solve.last().arguments.value("count")=="5","solve ends in reset then g5");
    d.features[0].dims["gap_constant"]="0";const auto zero=generate(d);const auto zeroText=emitDatafile(zero);
    u.check(zero.errors.isEmpty()&&!zeroText.contains("gap_constant")&&!zero.model.constraints[0].convex,"gap zero omits convex, header and reset");
    d.features[0].dims["gap_constant"]="1";d.features[0].dims["gap_evolve"]="3";const auto evolve=generate(d);
    u.check(evolve.errors.isEmpty()&&emitDatafile(evolve).contains("gap_constant 3")&&emitDatafile(evolve).contains("gap_constant := 1"),"separate evolution and reporting constants");
    for(const auto &bad:QStringList{"-1","unknown_gap"}){auto invalid=d;invalid.features[0].dims["gap_constant"]=bad;u.check(!generate(invalid).errors.isEmpty(),"invalid gap refused: "+bad);}
    auto gradient=d;gradient.acceleration.model="gradient";const auto gg=generate(gradient);
    u.check(gg.errors.isEmpty()&&gg.model.settings.integralOrder1D=="20","gradient prism retains order twenty: "+gg.errors.join("; "));
    auto finite=d;finite.features[0].dims["extent"]="distance";finite.features[1].dims["anchor_w"]="1";const auto bounded=generate(finite);
    u.check(bounded.errors.isEmpty(),"finite host does not refuse its own contact: "+bounded.errors.join("; "));
    auto moved=prismPlugDesign();moved.features[0].origin={"2","3","4"};moved.features[0].rotationAxis={"1","0","0"};moved.features[0].rotationDegrees="90";
    const auto shifted=generate(moved);u.check(shifted.errors.isEmpty(),"rotated translated host generates: "+shifted.errors.join("; "));
    auto multiple=prismPlugDesign();auto wall=multiple.features[0],plug=multiple.features[1];
    wall.id=Authoring::newAuthorId();wall.name="OtherTube";wall.origin.x="5";wall.dims["gap_evolve"]="3";
    plug.id=Authoring::newAuthorId();plug.dims["host"]=wall.id;multiple.features<<wall<<plug;multiple.angles.append({plug.fluid,wall.id,"60"});
    u.check(generate(multiple).errors.join(" ").contains("share gap_evolve"),"different global evolution settings refused");
    multiple.features[0].dims["gap_constant"]="0";const auto combined=generate(multiple);
    u.check(combined.errors.isEmpty()&&combined.model.bodies.size()==2&&combined.model.settings.physicalSettings.value("gap_constant")=="3","later prism body supplies merged gap setting: "+combined.errors.join("; "));
    if(combined.errors.isEmpty()) {
        const auto ops=scheduleWithoutSolveRecord(combined);
        u.check(ops.first().internal=="gap_constant"&&ops.first().expression=="3"&&ops[ops.size()-2].expression=="1"&&ops.last().arguments.value("count")=="5","merged solve restores both gap values");
    }
    multiple.study.conjugateGradient=true;const auto accelerated=generate(multiple);bool plain=false;
    if(accelerated.errors.isEmpty())for(int k=0;k<accelerated.program.statements.size();++k){const auto body=scheduleWithoutSolveRecord(accelerated,k);for(int i=2;i<body.size();++i)if(body[i].actionId=="evolve.converge")
        plain=body[i-2].actionId=="evolve.conjugate_gradient"&&body[i-2].arguments.value("state")=="off"&&body[i-1].actionId=="evolve.go"&&body[i-1].arguments.value("count")=="40";}
    u.check(accelerated.errors.isEmpty()&&plain,"merged prism CG turns off before plain forty-step/convergence certificate, despite gap tail");
    const auto directory=qEnvironmentVariable("CC_PRISM_EMIT_DIR");
    if(!directory.isEmpty()) {
        QDir().mkpath(directory);
        for(const auto &entry:QVector<QPair<QString,GeneratedStudy>>{{"slot",study},{"slot-gap0",zero},{"slot-evolve",evolve},{"circle",generate(prismPlugDesign(true))}}) {
            QFile file(QDir(directory).filePath(entry.first+".fe"));const auto bytes=emitDatafile(entry.second);
            u.check(entry.second.errors.isEmpty()&&file.open(QIODevice::WriteOnly)&&file.write(bytes)==bytes.size(),"generated physics fixture "+entry.first);
        }
        // Reproduce a saved real-window fixture with the current generator.
        const auto source=qEnvironmentVariable("CC_PRISM_REGENERATE");
        if(!source.isEmpty()){
            QFile input(source);QString why;std::optional<FluidDesign> saved;
            if(input.open(QIODevice::ReadOnly))saved=FluidDesign::fromJson(QJsonDocument::fromJson(input.readAll()).object(),&why);
            u.check(bool(saved),"saved prism diagnostic design loads: "+why);
            if(saved){const auto regenerated=generate(*saved);const auto bytes=emitDatafile(regenerated);QFile file(QDir(directory).filePath("regenerated.fe"));
                u.check(regenerated.errors.isEmpty()&&file.open(QIODevice::WriteOnly)&&file.write(bytes)==bytes.size(),"regenerated saved prism physics fixture: "+regenerated.errors.join(';'));}
        }
    }
}

UNIT_SUITE(fluidCurvedGenerator) {
    auto d=sphereDropDesign();auto sphere=generate(d);u.check(sphere.errors.isEmpty(),"sphere drop: "+sphere.errors.join("; "));
    bool curved=false;for(const auto &c:sphere.model.constraints)curved|=c.formula.contains("^2")&&!c.nonnegative&&!c.nonpositive;u.check(curved,"sphere constraint generated");
    if(!sphere.model.constraints.isEmpty())for(const auto &v:sphere.model.vertices)if(v.properties.constraints.contains(sphere.model.constraints[0].authorId)) {
        const double x=v.coordinates[0].toDouble(),y=v.coordinates[1].toDouble(),z=v.coordinates[2].toDouble()+std::sqrt(3)*0.001/sphere.scales.L0,R=0.002/sphere.scales.L0;
        u.near(x*x+y*y+z*z-R*R,0,1e-12,"initial sphere contact residual");
    }
    auto wide=d;wide.features[1].dims["support_radius"]="1";u.check(generate(wide).errors.join(" ").contains("hemisphere"),"hemisphere-wide wetted support refused");
    auto convex=d;convex.features[0].convex=true;auto c=generate(convex);u.check(!c.model.constraints.isEmpty()&&c.model.constraints[0].convex&&!c.model.constraints[1].convex,"convex on contact only");
    for(const auto &order:QStringList{"quadratic","lagrange"}){auto high=sessileDesign();high.mesh.order=order;auto s=generate(high);u.check(s.errors.isEmpty(),"higher order "+order+": "+s.errors.join("; "));}
    auto bridge=generate(bridgeDesign());u.check(bridge.errors.isEmpty(),"bridge: "+bridge.errors.join("; "));u.check(bridge.wallConstraintName.size()==2,"two bridge contact loops");
    auto corner=sessileDesign();corner.features[0].dims["width"]="1";
    u.check(generate(corner).errors.join(" ").contains("contact line on Plate meets the corner with Plate"),"contact reaching another face of the same wall refused");
    auto pinned=generate(bridgeDesign(true));u.check(pinned.errors.isEmpty(),"pinned column: "+pinned.errors.join("; "));u.check(pinned.model.boundaries.size()==2&&pinned.model.constraints.isEmpty(),"two boundaries, no constraints");
    if(!pinned.model.bodies.isEmpty())u.near(pinned.model.bodies[0].volconst.toDouble(),2.5132741228718345*M_PI*1e-9/3/std::pow(pinned.scales.L0,3),1e-12,"top disk symmetric content constant");
    auto gravityColumn=bridgeDesign(true);gravityColumn.gravity.enabled=true;auto g=generate(gravityColumn);
    const double r=0.001/g.scales.L0,h=0.0025132741228718345/g.scales.L0;
    u.near(g.gravityConstants.value("bond_Water"),M_PI*r*r*h*h/2,1e-12,"top disk gravity constant independently integrated");
    auto pinnedPlate=sessileDesign(60,false);pinnedPlate.features[1].kind=FeatureKind::SphericalCap;pinnedPlate.features[1].dims={{"base_radius","1"},{"height","1"}};
    Feature rim;rim.id=Authoring::newAuthorId();rim.name="Rim";rim.kind=FeatureKind::Ring;rim.role=Role::PinnedEdge;rim.dims={{"radius","1"}};pinnedPlate.features.append(rim);
    const auto p=generate(pinnedPlate);bool exclusive=true;for(const auto &v:p.model.vertices)if(!v.properties.boundary.isEmpty())exclusive&=v.properties.constraints.isEmpty();for(const auto &e:p.model.edges)if(!e.properties.boundary.isEmpty())exclusive&=e.properties.constraints.isEmpty()&&e.properties.quantities.isEmpty();
    u.check(p.errors.isEmpty()&&exclusive,"pinned contact has exclusive boundary membership and no duplicate wall integrals");
    const auto lines=generate(polygonPinDesign());u.check(lines.errors.isEmpty(),"pinned sketch lines generate: "+lines.errors.join("; "));
    u.check(lines.model.boundaries.size()==8&&lines.model.constraints.isEmpty(),"eight straight boundaries, no wall constraints");
    int fixed=0,sliding=0;for(const auto &v:lines.model.vertices)if(!v.properties.boundary.isEmpty()){if(v.properties.fixed)++fixed;else ++sliding;}
    u.check(fixed==8&&sliding>0,"polygon corners fixed and line interiors slide");
    if(!lines.model.bodies.isEmpty())u.near(lines.model.bodies[0].volconst.toDouble(),1e-9/3/std::pow(lines.scales.L0,3),1e-12,"pinned polygon content constant");
    u.near(lines.gravityConstants.value("bond_Water"),1e-12/2/std::pow(lines.scales.L0,4),1e-12,"pinned polygon gravity constant");
    auto invalid=polygonPinDesign();invalid.sketches[0].constraints={{0,ConstraintKind::Distance,{0,1},"undefined"}};
    u.check(generate(invalid).errors.join(" ").contains("conflicting sketch"),"invalid sketch constraints refused");
    auto roundTrip=FluidDesign::fromJson(polygonPinDesign().toJson(),nullptr);u.check(roundTrip&&generate(*roundTrip).errors.isEmpty(),"pinned line design JSON round trip generates");
}
UNIT_SUITE(fluidJoin) {
    // A same-fluid liquid built on a face of another (sketch on face, then
    // Extrude) is one body; the default mesh length shrinks to fit it.
    auto d=sessileDesign(90,true);auto top=d.features[1];top.id=Authoring::newAuthorId();top.name="Top";top.origin.z="1";top.dims={{"width","0.5"},{"depth","0.5"},{"height","0.5"}};d.features.append(top);
    const auto s=generate(d);
    u.check(s.errors.isEmpty(),"stacked same-fluid liquids join: "+s.errors.join("; "));
    u.check(s.model.bodies.size()==1,"joined liquids are one body");
    if(s.model.bodies.size()==1)u.near(s.model.bodies[0].targetVolume->toDouble(),1.125e-9/std::pow(s.scales.L0,3),1e-12,"joined target is the sum of both volumes");
    u.check(s.warnings.join(" ").contains("too large for the smallest face"),"default mesh length shrinks with a warning");
    QMap<Id,int> uses;for(const auto &f:s.model.facets)for(const auto &r:f.boundary)++uses[r.target];
    bool closed=true;for(const auto &e:s.model.edges)closed&=uses.value(e.authorId)==2||(uses.value(e.authorId)==1&&!e.properties.constraints.isEmpty());
    u.check(closed,"joined surface is closed except on the wall contact line");
    d.features[2].dims["width"]="1";
    u.check(generate(d).errors.join(" ").contains("partially coincident"),"a face reaching the other face's edge stays refused");
    d.features[2].dims["width"]="0.5";d.features[1].meshLength="0.2";
    u.check(generate(d).errors.join(" ").contains("target edge length too large"),"an explicit feature mesh length stays binding");
    auto other=d.fluids[1];other.id=Authoring::newAuthorId();other.name="Oil";d.fluids.append(other);d.features[2].fluid=other.id;d.features[1].meshLength.clear();d.mesh.targetLength="0.1";d.tensions={{d.fluids[1].id,other.id,"30"}};
    u.check(generate(d).errors.join(" ").contains("partially coincident"),"different fluids are not joined");
}

UNIT_SUITE(fluidShapeVolumes){
    auto d=prismPlugDesign();d.features[1].dims["shape"]="drop";d.features[1].dims["volume"]="0.05";
    d.features[1].dims["anchor_s"]=QString::number(1/(4*(1+M_PI)),'g',17);d.mesh.targetLength="0.05";
    d.study.refinements=0;d.study.iterations=1;d.study.convergenceIterations=20;d.study.tolerance="1e-6";
    Evaluator evaluator(d);const auto seed=fluidShapeMesh(d,d.features[1],evaluator,0.05);const auto generated=generate(d);
    u.check(generated.errors.isEmpty(),"drop generates: "+generated.errors.join(';'));if(!generated.errors.isEmpty())return;
    const auto text=emitDatafile(generated);QString volume;
    QStringList modelParameters;for(const auto &p:generated.model.parameters)modelParameters<<p.name;
    const auto diagnostics=generated.program.validate(modelParameters);bool validProgram=true;QStringList problems;
    for(const auto &diagnostic:diagnostics)if(diagnostic.severity==Authoring::Diagnostic::Error){validProgram=false;problems<<diagnostic.message;}
    u.check(validProgram,"generated ramp passes Program validation: "+problems.join(';'));
    auto unbound=generated;for(auto &v:unbound.program.variables)if(v.role=="local"&&v.name=="kk")v.owner.clear();u.check(emitDatafile(unbound)==text,"local-owner binding leaves emitted CLI bytes unchanged");
    for(const auto &p:generated.model.parameters)if(p.name.startsWith("volume_")){volume=p.name;u.near(p.value.toDouble(),0.05,1e-14,"requested volume is generated parameter");}
    u.check(!volume.isEmpty()&&text.contains("for (")&&text.contains("kk/10")&&text.contains(volume.toUtf8()),"drop emits ten-step parameterized target ramp");
    u.near(generated.model.bodies[0].targetVolume->toDouble(),seed.seedVolume/std::pow(generated.scales.L0,3),1e-12,"body starts at measured seed volume");
    const auto path=qEnvironmentVariable("EVOLVER_CC17_FIXTURE");if(!path.isEmpty()){QFile file(path);u.check(file.open(QIODevice::WriteOnly)&&file.write(text)==text.size(),"export production drop for native ramp check");}
    auto exact=prismPlugDesign();exact.sketches[0].points={{0,-1,-1},{1,1,-1},{2,1,1},{3,-1,1}};exact.sketches[0].entities.clear();
    for(int k=0;k<4;++k){SketchEntity e;e.id=k;e.kind=EntityKind::Line;e.a=k;e.b=(k+1)%4;exact.sketches[0].entities<<e;}
    const auto polygon=generate(exact);u.check(polygon.errors.isEmpty(),"straight polygon plug generates: "+polygon.errors.join(';'));
    if(polygon.errors.isEmpty()){const auto bytes=emitDatafile(polygon);u.near(polygon.model.bodies[0].targetVolume->toDouble(),2,2e-9,"polygon seed already equals target");u.check(!bytes.contains("kk/10"),"exact polygon plug emits no ramp");}
    auto multiple=prismPlugDesign(true);auto other=multiple.features[1];other.id=Authoring::newAuthorId();other.name="Other";multiple.features<<other;
    u.check(generate(multiple).errors.contains("Only one starting shape can solve at a time"),"overlapping active plugs refused");
    multiple.features[2].suppressed=true;u.check(generate(multiple).errors.isEmpty(),"suppressed overlap does not generate");
    multiple.features[2].suppressed=false;multiple.features[2].dims["anchor_w"]="3";const auto separate=generate(multiple);
    u.check(separate.errors.isEmpty()&&separate.model.bodies.size()==2,"separated active shapes stay separate: "+separate.errors.join(';'));
    if(separate.errors.isEmpty()){const auto bytes=emitDatafile(separate);u.check(bytes.contains("body[1].target")&&bytes.contains("body[2].target")&&bytes.contains("volume_Water_1")&&bytes.contains("volume_Water_2"),"each separated body has its own runtime target and ramp");}
    for(auto &f:multiple.features)if(f.kind==FeatureKind::FluidShape){f.dims={{"host",multiple.features[0].id},{"shape","blob"},{"centre","0,0,0"},{"radius","0.2"}};}
    u.check(generate(multiple).errors.contains("Only one starting shape can solve at a time"),"identical blobs overlap despite no interior mesh vertices");
    multiple.features[2].dims["centre"]="0,0,0.25";u.check(generate(multiple).errors.contains("Only one starting shape can solve at a time"),"partially overlapping blobs refused by mesh containment");
    multiple.features[2].dims["centre"]="0,0,2";const auto blobs=generate(multiple);u.check(blobs.errors.isEmpty()&&blobs.model.bodies.size()==2,"separated free blobs generate: "+blobs.errors.join(';'));
    // A joinable plane pair must remain separate if either primary is a FluidShape.
    auto joined=multiple;joined.features[2].kind=FeatureKind::Extrude;Solid a;a.feature=joined.features[1].id;a.role=Role::Liquid;a.volume=1;
    Face big;big.surface.type=SurfaceType::Plane;big.outward={0,0,1};Loop outer;outer.points={{-2,-2,0},{2,-2,0},{2,2,0},{-2,2,0}};outer.curveKind={0,0,0,0};big.loops={outer};a.faces={big};
    auto b=a;b.feature=joined.features[2].id;b.faces[0].outward={0,0,-1};b.faces[0].loops[0].points={{-1,-1,0},{-1,1,0},{1,1,0},{1,-1,0}};
    QVector<Solid> solids{a,b};joinLiquids(joined,solids);u.check(solids.size()==2,"FluidShape never joins another liquid");
}

// Plan 2026-12-05 step 1: corner seams close the wetted face in the engine.
UNIT_SUITE(fluidCornerWetting) {
    QString why;auto ring=loadTemplate(":/fluid/templates/09-tank-ring.fe",&why);
    u.check(ring.has_value(),"tank ring template loads "+why);if(!ring)return;
    auto withAngle=[&](const QString &degrees){auto d=*ring;for(auto &p:d.parameters)if(p.name=="theta")p.expression=degrees;return d;};
    for(const auto &[degrees,cosine]:{std::pair<QString,double>{"45",std::cos(M_PI/4)},{"60",0.5},{"90",0.0}}) {
        const auto g=generate(withAngle(degrees));
        u.check(g.errors.isEmpty(),"ring generates at "+degrees+": "+g.errors.join("; "));if(!g.errors.isEmpty())continue;
        int cornered=0;double area=0;QString wetting;
        for(const auto &w:g.reportWalls)if(w.cornerArea!=0){++cornered;area=w.cornerArea;wetting=w.wetting;u.check(!w.cornerUnresolved,"tank rim resolved");}
        // Tank radius is the model length unit in this template.
        u.check(cornered==1,"one cornered wall (the cylinder gauge vanishes on its rim)");
        u.near(area,M_PI,1e-12*M_PI,"end cap rim is +pi R^2 from a revolved (reversed) loop at "+degrees);
        u.near(g.cornerWettingConstant,-cosine*M_PI,1e-12,"corner wetting -sigma cos(theta) A at "+degrees);
        u.near(g.energyConstant,0,1e-15,"no reference wetting constant remains at "+degrees);
        const auto text=QString::fromUtf8(emitDatafile(g));
        u.check(text.contains("quantity wetted_area_Water_Tank_0 info_only volconst 3.14159265358979"),"area quantity volconst");
        u.check(text.contains("quantity "+wetting+" energy volconst -tension_Water*cos(theta_Water_Tank*pi/180)*(3.14159265358979"),"wetting volconst follows the live parameters");
        u.check(text.contains("procedure fluid_corner_update")&&text.contains("theta_Water_Tank.on_assign_call := fluid_corner_update")&&text.contains("tension_Water.on_assign_call := fluid_corner_update"),"runtime refresh on parameter assignment");
        u.check(text.contains("fluid_report corners 1"),"report marks the corrected format");
        QStringList parameters;
        for(const auto &parameter:g.model.parameters) parameters<<parameter.name;
        QVector<Authoring::EngineSymbol> symbols;
        for(const auto &quantity:g.model.quantities)
            symbols.append({quantity.name,"quantity"});
        const auto diagnostics=g.program.validate(parameters,symbols,"SOAPFILM");
        QStringList errors;
        for(const auto &diagnostic:diagnostics)
            if(diagnostic.severity==Authoring::Diagnostic::Error) errors<<diagnostic.message;
        u.check(errors.isEmpty(),"Design Solve accepts the loaded corner program: "+errors.join("; "));
    }
    // Dry rim: a drop on the floor away from the side wall closes no seam.
    {
        auto dry=*ring;for(auto &f:dry.features)if(f.kind==FeatureKind::Revolve){f.kind=FeatureKind::Cylinder;f.dims={{"radius","0.4*tank_radius"},{"height","0.2*tank_radius"}};f.rotationAxis={"1","0","0"};f.rotationDegrees="-90";}
        const auto g=generate(dry);
        if(g.errors.isEmpty()) {
            u.check(std::none_of(g.reportWalls.cbegin(),g.reportWalls.cend(),[](const auto &w){return w.cornerArea!=0||w.cornerUnresolved;}),"dry rim contributes nothing");
            u.check(g.cornerWettingConstant==0&&!QString::fromUtf8(emitDatafile(g)).contains("fluid_corner_update"),"dry rim emits no corner update");
        } else u.check(false,"dry-rim drop generates: "+g.errors.join("; "));
    }
    // Isolated disk drop: the moving line bounds the whole wetted disk.
    {
        const auto g=generate(sessileDesign(60,false));
        u.check(g.errors.isEmpty()&&g.cornerWettingConstant==0&&std::none_of(g.reportWalls.cbegin(),g.reportWalls.cend(),[](const auto &w){return w.cornerArea!=0;}),"isolated drop has zero offset");
        u.check(!QString::fromUtf8(emitDatafile(g)).contains("volconst -tension"),"isolated drop emits no wetting volconst");
    }
}
// Plan 2026-12-05 step 2: the generated solve records how its loop ended.
UNIT_SUITE(fluidSolveRecord) {
    auto d=sessileDesign(60,false);d.study.tolerance="2e-7";d.study.convergenceIterations=1234;
    const auto text=QString::fromUtf8(emitDatafile(generate(d)));
    u.check(text.contains("gui_converge_reason := -1")&&text.contains("gui_converge_window := 0"),"diagnostic globals declared at load");
    const int loop=text.indexOf("while (gui_converge_steps < 1234"),before=text.indexOf("gui_converge_scale0 := scale"),after=text.indexOf("gui_converge_iterations := gui_converge_steps");
    u.check(loop>0&&before>0&&before<loop&&after>loop,"entry scale before and record after the final loop");
    u.check(text.contains("gui_converge_limit := 1234")&&text.contains("gui_converge_tolerance := (2e-7)"),"limit and tolerance recorded");
    u.check(text.contains("gui_converge_reason := breakflag != 0 ? 3 : (abs(total_energy) >= 1e300 ? 4 : (abs(gui_converge_previous - total_energy) <= (2e-7) ? 1 : 2))"),"explicit stop reason");
    u.check(text.indexOf("gui_converge_energy := total_energy")>text.indexOf("gui_converge_reason := breakflag"),"handover energy recorded last");
    // F1's eligible fixture: one spherical gas body in a spherical DomedTank.
    auto window=siDesignFixture();window.gravity.enabled=false;window.units.length="m";window.mesh.targetLength="0.4";
    {
        Feature tank;tank.id=Authoring::newAuthorId();tank.name="Tank";tank.role=Role::Wall;tank.kind=FeatureKind::DomedTank;
        tank.dims={{"radius","1"},{"length","0"},{"low_aspect","1"},{"high_aspect","1"},{"wall","0"}};
        Feature gas;gas.id=Authoring::newAuthorId();gas.name="Gas";gas.role=Role::Gas;gas.kind=FeatureKind::Sphere;gas.fluid=window.fluids[1].id;gas.dims={{"radius","0.7"}};
        window.features={tank,gas};window.angles={{gas.fluid,tank.id,"0"}};window.study.fixedScaleWindow=true;
    }
    const auto windowStudy=generate(window);u.check(windowStudy.errors.isEmpty(),"window schedule generates: "+windowStudy.errors.join("; "));
    const auto windowText=QString::fromUtf8(emitDatafile(windowStudy));
    u.check(windowText.contains("gui_converge_iterations := fluid_window_steps")&&windowText.contains("gui_converge_change := fluid_window_span")&&windowText.contains("gui_converge_window := 1")&&windowText.contains("fluid_relax_converged == 1 ? 1"),"fixed-scale window records its own criterion");
    QString why;auto layers=loadTemplate(":/fluid/templates/10-two-layer.fe",&why);
    u.check(layers.has_value(),"two-layer template loads "+why);
    if(layers) {
        const auto layered=QString::fromUtf8(emitDatafile(generate(*layers)));
        u.check(layered.contains("fluid_report junction count %d mean")&&layered.contains("local contacttotal, weighted, amin, amax, ang, nn, sinsum, hmax, hmin, ht, cosine, jn, jsum, jmin, jmax"),"multiphase report prints the triple junction height");
    }
    u.check(!text.contains("fluid_report junction"),"single body has no junction line");
}
