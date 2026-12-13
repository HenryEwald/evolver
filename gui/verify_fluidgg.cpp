// MCP/research Task 29: fixed-shape quadrature, wall parity and slot law.
#include "shell.h"
#include "engine.h"
#include "actions.h"
#include "viewport.h"
#include "fluid/generator.h"
#include "fluid/geometry.h"
#include "fluid/oracles.h"
#include "tests/tankphysicscli.h"
#include <QCheckBox>
#include <QElapsedTimer>
#include <QGuiApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QTextStream>
#include <QWindow>
#include <QtTest/QTest>
#include <algorithm>
#include <cmath>

namespace {
using namespace Fluid;
QString decimal(double x) { return QString::number(x, 'g', 17); }
double number(const QJsonValue &v) { bool ok=false; const double x=v.toString().toDouble(&ok); return ok?x:NAN; }
FluidDesign baseDesign()
{
    auto d=FluidDesign::empty();d.units.system="dimensionless";d.units.lengthScale="1";
    d.fluids[0].density="0";d.fluids[1].density="1";d.fluids[1].tension="1";
    d.gravity.enabled=false;d.acceleration.model="gradient";d.acceleration.omega="1";
    d.acceleration.axis={"0","0","1"};d.mesh.targetLength="0.15";return d;
}
Feature feature(FeatureKind kind,const QString &name,Role role)
{
    Feature f;f.id=Authoring::newAuthorId();f.kind=kind;f.name=name;f.role=role;return f;
}
FluidDesign tankDesign(int kind)
{
    auto d=baseDesign();auto tank=feature(kind==0?FeatureKind::BoxTank:kind==1?FeatureKind::CylinderTank:FeatureKind::DomedTank,"Tank",Role::Wall);
    if(kind==3)d.mesh.targetLength="0.1";
    tank.dims={{"width","2"},{"depth","0.2"},{"height","2"},{"wall","0.1"},
        {"radius","1"},{"length",kind==2?"0":"1"},{"low_aspect","1"},{"high_aspect","1"}};
    d.features={tank};
    if(kind<2) {
        QString why;const auto fill=tankFill(d,tank.id,d.fluids[1].id,"0.5",true,&why);
        if(fill)d.features.append(*fill);
    } else {
        // Explicit lower hemisphere and, for the capsule, lower half cylinder.
        // tankFill seeds an interior sphere; it is not a wall-contact half fill.
        auto cap=feature(FeatureKind::SphericalCap,"Lower dome liquid",Role::Liquid);
        cap.fluid=d.fluids[1].id;cap.dims={{"base_radius","1"},{"height","1"}};
        cap.rotationAxis={"1","0","0"};cap.rotationDegrees="180";
        cap.origin.z=kind==2?"0":"-0.5";d.features.append(cap);
        if(kind==3) {
            auto cylinder=feature(FeatureKind::Cylinder,"Lower cylinder liquid",Role::Liquid);
            cylinder.fluid=cap.fluid;cylinder.dims={{"radius","1"},{"height","0.5"}};
            cylinder.origin.z="-0.5";d.features.append(cylinder);
        }
    }
    for(const auto &f:d.features)if(f.role==Role::Liquid)d.angles.append({f.fluid,tank.id,"90"});
    return d;
}
}

int verifyFluidGg(Shell &shell,Engine &active,const QString &directory)
{
    using namespace Fluid;
    QDir out(QFileInfo(directory).absoluteFilePath());out.mkpath(".");
    QFile file(out.filePath("checks.txt"));if(!file.open(QIODevice::WriteOnly|QIODevice::Text))return 2;
    QTextStream log(&file);bool passed=true;
    QFile records(out.filePath("engine-records.jsonl"));if(!records.open(QIODevice::WriteOnly))return 2;
    // Independent typed engine, as in verify_fluidphysics: keep numerical
    // queries separate from the interactive inspector's automatic selections.
    QString lastStatus;
    Engine engine(nullptr);engine.options={"-p1","-x"};
    engine.status=[&](const QString &text){lastStatus=text;};
    engine.launch(active.executablePath(),QFileInfo("fe/cube.fe").absoluteFilePath(),active.workingDirectory());
    auto check=[&](bool ok,const QString &what){log<<(ok?"PASS ":"FAIL ")<<what<<'\n';log.flush();passed&=ok;return ok;};
    auto save=[&](const QString &name,const QByteArray &bytes){QFile f(out.filePath(name));return f.open(QIODevice::WriteOnly)&&f.write(bytes)==bytes.size();};
    auto wait=[&](auto predicate,int limit=90000){QElapsedTimer t;t.start();while(!predicate()&&t.elapsed()<limit&&!engine.failed&&!engine.finished)QTest::qWait(20);return predicate();};
    auto settle=[&]{QTest::qWait(20);return wait([&]{return engine.ready&&!engine.busy()&&engine.inputContext().isEmpty();});};
    auto drain=[&]{const auto bytes=engine.records.join('\n').toUtf8()+"\n";
        if(!engine.traceComplete() || records.write(bytes)!=bytes.size() || !records.flush())
            check(false,"incomplete engine event archive");
        engine.releaseEventRecords();};
    auto command=[&](const QString &text){
        const auto before=engine.diagnostics.size();
        if(!engine.submit(text)||!settle())return false;
        drain();for(auto i=before;i<engine.diagnostics.size();++i) {
            const auto &d=engine.diagnostics[i];
            if(d.severity=="error"||d.severity=="fatal"||d.code=="1792") {log<<"engine diagnostic "<<d.code<<' '<<d.text<<'\n';return false;}
        }
        return true;
    };
    // Published quantity detail is bounded. Ask the engine to sum every named
    // quantity from this generated model, and read its full-decimal variable.
    auto sum=[&](const GeneratedStudy &g,const QString &prefix)->double{
        QStringList terms;for(const auto &q:g.model.quantities)if(q.name.startsWith(prefix))terms.append(q.name+".value");
        if(terms.isEmpty()||!command("define gg_gate_sum real; gg_gate_sum := "+terms.join("+")))return NAN;
        for(const auto &v:engine.stateValues["parameters"].toArray())if(v.toObject()["name"]==QJsonValue("gg_gate_sum"))return number(v.toObject()["value"]);
        return NAN;
    };
    auto compare=[&](double a,double b,double tolerance,const QString &what){const double rel=std::abs(a-b)/std::max({std::abs(a),std::abs(b),1e-30});
        log<<what<<" actual "<<decimal(a)<<" expected "<<decimal(b)<<" relative "<<decimal(rel)<<" tolerance "<<decimal(tolerance)<<'\n';
        return check(std::isfinite(rel)&&rel<=tolerance,what);};
    auto load=[&](const GeneratedStudy &g,const FluidDesign &d,const QString &name){
        save(name+".evfd",d.serialize());
        if(!check(g.errors.isEmpty(),name+" generation: "+g.errors.join("; ")))return false;
        if(!check(save(name+".fe",emitDatafile(g)),name+" datafile written"))return false;
        return check(command("load "+Actions::quoteString(out.filePath(name+".fe"))),name+" real engine load");};
    auto setup=[&](const GeneratedStudy &g,double B){QString text;for(const auto &p:g.model.parameters) {
        if(p.name.startsWith("ggbond_"))text+=p.name+" := "+decimal(B)+"; ";
        if(p.name.startsWith("bond_"))text+=p.name+" := 0; ";}
        return text;};
    auto replay=[&](const GeneratedStudy &g,const QString &name,const QString &commands){
        const double expected=number(engine.stateValues["total_energy"]);
        const auto receipt=TankPhysicsCli::fresh(QFileInfo(engine.executablePath()).dir().filePath("evolver.exe"),QDir::currentPath(),out.absolutePath(),name,
            {emitDatafile(g),commands+"printf \"GG_REPLAY %.17g\\n\",total_energy\n"});
        const auto match=QRegularExpression("GG_REPLAY ([^\\s]+)").match(QString::fromUtf8(receipt.log));
        check(receipt.valid&&receipt.normalExit&&receipt.exitCode==0&&match.hasMatch()&&!receipt.log.contains("WARNING 1792"),name+" fresh CLI finishes without projection failure: "+receipt.reason);
        compare(match.hasMatch()?match.captured(1).toDouble():NAN,expected,1e-12,name+" CLI energy");};
    if(auto autosave=shell.findChild<QCheckBox *>("checkpointAutosaveEnabled"))autosave->setChecked(false);
    check(settle(),"initial engine ready");
    check(QGuiApplication::platformName()=="windows"&&shell.windowHandle()&&shell.windowHandle()->isExposed()&&shell.frameGeometry().right()<0,"real native window exposed off desktop");
    const auto renderer=shell.viewport->renderer.toLower();
    check(shell.viewport->isValid()&&!renderer.isEmpty()&&!renderer.contains("software")&&!renderer.contains("llvmpipe")&&!renderer.contains("gdi generic"),"hardware OpenGL");
    log<<"renderer "<<shell.viewport->renderer<<'\n';
    // Tolerances fixed before first execution, never adjusted by this route.
    log<<"G-GG0 final relative 0.02, order [1.6,2.4]; G-GG1 relative 1e-10; G-GG2 rise relative 0.02, energy change 1e-11 for 3 batches; CLI relative 1e-12\n";
    for(const auto &coefficient:{QString("hydrostatic"),QString("published")}) {
        auto d=baseDesign();d.fluids[0].density="1000";d.fluids[1].density="1";
        // Uniform sign is sampled by setting the existing gravity Bond at
        // runtime; this fixed-shape test does not seek a free bubble equilibrium.
        d.gravity.enabled=false;d.gravity.magnitude="1";d.gravity.direction={"0","0","1"};
        d.acceleration.coefficient=coefficient;
        auto sphere=feature(FeatureKind::Sphere,"Gas sphere",Role::Gas);sphere.fluid=d.fluids[1].id;
        sphere.dims={{"radius","0.3"}};sphere.origin.z="0.2";d.features={sphere};
        auto tank=feature(FeatureKind::BoxTank,"Large liquid tank",Role::Wall);
        tank.dims={{"width","10"},{"depth","10"},{"height","10"},{"wall","0.1"}};tank.origin.z="-5";
        d.features.prepend(tank);
        auto g=generate(d);const auto name="GG0-"+coefficient;
        // This is a quadrature gate on a prescribed sphere. Free bubble
        // refinement bisects chords and preserves the original polyhedron;
        // constrain this test fixture so each new vertex projects to the sphere.
        Authoring::Constraint surface;surface.authorId=Authoring::newAuthorId();surface.sourceLabel="999";
        const double radius=0.3/g.scales.L0,centreZ=0.2/g.scales.L0;
        surface.formula="x^2+y^2+(z-("+decimal(centreZ)+"))^2="+decimal(radius*radius);
        g.model.constraints.append(surface);
        for(auto &v:g.model.vertices)v.properties.constraints.append(surface.authorId);
        for(auto &e:g.model.edges)e.properties.constraints.append(surface.authorId);
        for(auto &f:g.model.facets)f.properties.constraints.append(surface.authorId);
        if(!load(g,d,name))continue;
        const auto set=setup(g,1);QString commands=set+"\n";
        if(!check(command(set),name+" runtime field setup"))continue;
        // A nonzero uniform comparison fixes orientation on the same body.
        QString uniform="gx := 0; gy := 0; gz := 1; ";for(const auto &p:g.model.parameters)if(p.name.startsWith("bond_"))uniform+=p.name+" := 1; ";
        check(command(uniform),name+" uniform sign field");commands+=uniform+"\n";
        const double k=coefficient=="hydrostatic"?0.5:1;
        const double r=0.3/g.scales.L0,z=0.2/g.scales.L0,V=4*M_PI*r*r*r/3;
        const double exact=3*k*V*(z*z+r*r/5);double previous=NAN;
        for(int level=1;level<=3;++level) {
            check(command("'r'"),name+" refinement "+QString::number(level));commands+="'r'\n";
            const double field=sum(g,"ggrad_"),error=std::abs(std::abs(field)-exact);
            log<<name<<" level "<<level<<" field "<<decimal(field)<<" analytic magnitude "<<decimal(exact)<<" absolute error "<<decimal(error)<<'\n';
            check(field*sum(g,"gravity_")>0,name+" sign agrees with uniform field");
            if(level>1){const double order=std::log2(previous/error);log<<"observed order "<<decimal(order)<<'\n';check(order>=1.6&&order<=2.4,name+" second order");}
            if(level==3)compare(std::abs(field),exact,0.02,name+" final quadrature");
            previous=error;
        }
        save(name+"-state.json",QJsonDocument(engine.stateValues).toJson());replay(g,name,commands);
    }
    for(int kind=0;kind<4;++kind) {
        auto d=tankDesign(kind);d.acceleration.axis={"1","2","3"};d.acceleration.cm={"0.1","0.2","0.3"};d.acceleration.tidal="full";
        const auto name=QString("GG1-%1").arg(QStringList{"box","cylinder","sphere","capsule"}[kind]);double values[2]={NAN,NAN};
        for(int closed=0;closed<2;++closed) {
            const auto g=generate(d,{bool(closed)});const auto label=name+(closed?"-closed":"-open");
            if(!load(g,d,label))continue;
            const auto set=setup(g,1);check(command(set),label+" runtime field setup");values[closed]=sum(g,"ggrad_");
            for(auto i=g.gradientConstants.cbegin();i!=g.gradientConstants.cend();++i)values[closed]+=i.value();
            save(label+"-state.json",QJsonDocument(engine.stateValues).toJson());replay(g,label,set+"\n");
        }
        compare(values[0],values[1],1e-10,name+" exact wall parity");
    }
    for(const auto &coefficient:{QString("hydrostatic"),QString("published")}) {
        auto d=tankDesign(0);d.mesh.targetLength="0.049";d.acceleration.axis={"1","0","0"};d.acceleration.coefficient=coefficient;
        const double B=0.9*std::sqrt(3.0);auto g=generate(d);const auto name="GG2-"+coefficient;
        // A prescribed graph grid retains x=0 samples and prevents tangential
        // mesh collapse. Heights remain free; this is the stated z=f(x) oracle.
        QMap<QString,Authoring::AuthorId> columns,rows;int label=1000;
        auto plane=[&](QMap<QString,Authoring::AuthorId> &map,const QString &axis,const QString &value){
            if(!map.contains(value)){Authoring::Constraint c;c.authorId=Authoring::newAuthorId();c.sourceLabel=QString::number(label++);
                c.formula=axis+"=("+value+")";g.model.constraints.append(c);map[value]=c.authorId;}return map[value];};
        for(auto &v:g.model.vertices)if(v.coordinates[2].toDouble()>0.5){
            if(std::abs(v.coordinates[0].toDouble())<1-1e-10)v.properties.constraints.append(plane(columns,"x",v.coordinates[0]));
            if(std::abs(v.coordinates[1].toDouble())<0.1-1e-10)v.properties.constraints.append(plane(rows,"y",v.coordinates[1]));}
        if(!load(g,d,name))continue;
        const auto stdoutStart=engine.stdoutBytes.size();
        QString commands=setup(g,B)+" conj_grad on\n";check(command(commands),name+" field setup");
        // Three consecutive small changes, with an explicit finite work cap.
        int stable=0,batches=0;double previous=number(engine.stateValues["total_energy"]);
        while(stable<3&&batches<100) {
            if(!command("'g' 20"))break;
            commands+="'g' 20\n";++batches;
            const double current=number(engine.stateValues["total_energy"]);
            stable=std::isfinite(current)&&std::abs(current-previous)<=1e-11*std::max(1.0,std::abs(current))?stable+1:0;previous=current;
        }
        log<<name<<" gradient iterations "<<batches*20<<" stable batches "<<stable<<'\n';
        const bool regular=!engine.stdoutBytes.mid(stdoutStart).contains("Zero area for facet");
        check(regular,name+" no degenerate facets during solve");
        const bool converged=check(stable==3&&regular,name+" converged before 2000-iteration cap");
        double centre=0,ends[2]={0,0};int counts[3]={0,0,0};bool complete=true;
        for(quint64 offset=0;;) {
            const auto pages=engine.elementPages;
            if(!engine.queryElements({{"type","vertex"},{"offset",QString::number(offset)},{"limit","200"}})
                ||!wait([&]{return engine.elementPages>pages;})||!settle()){
                log<<"page failure offset "<<offset<<" ready "<<engine.ready<<" busy "<<engine.busy()<<" status "<<lastStatus<<'\n';complete=false;break;}
            const auto page=engine.elementPage;save(name+QString("-vertices-%1.json").arg(offset),QJsonDocument(page).toJson());
            drain();
            const auto elements=page["elements"].toArray();
            for(const auto &v:elements){const auto xyz=v.toObject()["coordinates"].toArray();if(xyz.size()<3)continue;
                const double x=number(xyz[0]),z=number(xyz[2]);if(z<0.5)continue;
                if(std::abs(x)<1e-8){centre+=z;++counts[0];}
                if(std::abs(x+1)<1e-8){ends[0]+=z;++counts[1];}
                if(std::abs(x-1)<1e-8){ends[1]+=z;++counts[2];}}
            if(!page["more"].toBool())break;
            const auto next=page["next_offset"];if(next.isNull()||next.isUndefined()||elements.isEmpty()){complete=false;break;}
            bool ok=false;const auto n=next.toString().toULongLong(&ok);if(!ok||n<=offset){complete=false;break;}offset=n;
        }
        check(complete&&counts[0]&&counts[1]&&counts[2],name+" authoritative centre and both end vertex samples");
        const double expected=slotMeniscusRise(coefficient=="hydrostatic"?B:2*B);
        for(int side=0;side<2;++side)compare(counts[0]&&counts[side+1]?ends[side]/counts[side+1]-centre/counts[0]:NAN,expected,0.02,name+QString(" rise side %1").arg(side));
        save(name+"-state.json",QJsonDocument(engine.stateValues).toJson());
        if(converged)replay(g,name,commands);else check(false,name+" converged-state CLI replay blocked by convergence gate");
    }
    save("engine-stderr.txt",engine.stderrBytes);drain();
    save("engine-stdout.txt",engine.stdoutBytes);
    engine.stop();log<<"RESULT "<<(passed?"PASS":"FAIL")<<'\n';return passed?0:1;
}
