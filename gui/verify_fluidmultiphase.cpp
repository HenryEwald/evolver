#include "shell.h"
#include "engine.h"
#include "viewport.h"
#include "actions.h"
#include "authoring/validation.h"
#include "fluid/generator.h"
#include "fluid/oracles.h"
#include "fluid/geometry.h"
#include "fluid/vecmath.h"
#include <QCheckBox>
#include <QComboBox>
#include <QLineEdit>
#include <QPushButton>
#include <QTabBar>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QElapsedTimer>
#include <QJsonArray>
#include <QJsonDocument>
#include <QProcess>
#include <QRegularExpression>
#include <QTextStream>
#include <QWindow>
#include <QtTest/QTest>

namespace {
Fluid::FluidDesign baseDesign() {
    auto d=Fluid::FluidDesign::empty();d.units={"m","N/m","kg/m^3","Pa","N"};d.gravity.enabled=false;
    d.fluids[1].tension="1";d.mesh.targetLength="0.25";d.study.refinements=3;d.study.iterations=50;d.study.tolerance="1e-7";return d;
}
Fluid::Feature box(const Fluid::Id &fluid,QString name,QString width,QString x) {
    Fluid::Feature f;f.id=Authoring::newAuthorId();f.name=name;f.fluid=fluid;f.dims={{"width",width},{"depth","1"},{"height","1"}};f.origin.x=x;return f;
}
// Independent least-squares sphere fit of explicitly printed engine vertices:
// 2 c.x*x + 2 c.y*y + 2 c.z*z + d = x^2+y^2+z^2; R^2 = |c|^2+d.
double sphereFit(const QMap<int,Fluid::Vec3> &vertices,Fluid::Vec3 *centre) {
    double a[4][5]={{}};
    for(auto p:vertices){const double row[]={2*p.x,2*p.y,2*p.z,1},rhs=Fluid::dot(p,p);for(int i=0;i<4;++i){for(int j=0;j<4;++j)a[i][j]+=row[i]*row[j];a[i][4]+=row[i]*rhs;}}
    for(int i=0;i<4;++i){int pivot=i;for(int j=i+1;j<4;++j)if(std::fabs(a[j][i])>std::fabs(a[pivot][i]))pivot=j;if(std::fabs(a[pivot][i])<1e-18)return NAN;
        for(int j=i;j<5;++j)std::swap(a[i][j],a[pivot][j]);
        const double scale=a[i][i];for(int j=i;j<5;++j)a[i][j]/=scale;
        for(int k=0;k<4;++k)if(k!=i){const double factor=a[k][i];for(int j=i;j<5;++j)a[k][j]-=factor*a[i][j];}}
    *centre={a[0][4],a[1][4],a[2][4]};return std::sqrt(Fluid::dot(*centre,*centre)+a[3][4]);
}
}

int verifyFluidMultiphase(Shell &shell,Engine &engine,const QString &directory) {
    using namespace Fluid;QDir().mkpath(directory);const QDir out(QFileInfo(directory).absoluteFilePath());
    QFile file(out.filePath("checks.txt"));if(!file.open(QIODevice::WriteOnly|QIODevice::Text))return 2;
    QTextStream log(&file);log.setRealNumberPrecision(17);bool passed=true;
    auto check=[&](bool ok,QString text){log<<(ok?"PASS ":"FAIL ")<<text<<'\n';log.flush();passed&=ok;};
    auto save=[&](QString name,QByteArray data){QFile f(out.filePath(name));return f.open(QIODevice::WriteOnly)&&f.write(data)==data.size();};
    auto wait=[&](auto predicate,int limit=30000){QElapsedTimer t;t.start();while(!predicate()&&t.elapsed()<limit)QTest::qWait(10);return predicate();};
    auto settle=[&](Engine &e,int limit=30000){return wait([&]{return e.ready&&!e.busy()&&e.inputContext().isEmpty();},limit)&&(QTest::qWait(150),e.ready&&!e.busy());};
    auto command=[&](QString text,int limit=30000){return shell.dispatch(text,"Fluid multiphase verification")&&settle(engine,limit);};
    auto number=[](QJsonValue v){return v.toString().toDouble();};
    auto body=[&](int i){return engine.stateValues["bodies"].toArray().at(i).toObject();};
    auto compare=[&](double a,double b,double tolerance,QString text){const double relative=std::fabs(a-b)/qMax(std::fabs(b),1e-30);log<<text<<" measured "<<a<<" expected "<<b<<" relative "<<relative<<" tolerance "<<tolerance<<'\n';check(std::isfinite(relative)&&relative<=tolerance,text);};
    check(settle(engine),"active real engine ready");
    check(shell.isVisible()&&shell.windowHandle()->isExposed()&&shell.frameGeometry().right()<0,"real window exposed off desktop");
    check(shell.viewport->isValid(),"real graphics context");log<<"renderer "<<shell.viewport->renderer<<" GL "<<shell.viewport->version<<'\n';
    if(auto autosave=shell.findChild<QCheckBox *>("checkpointAutosaveEnabled"))autosave->setChecked(false);
    auto printed=[&](QString commandText,QString marker)->QString{QString text;const auto previous=engine.printed;engine.printed=[&text,previous](const QString &chunk){text+=chunk;if(previous)previous(chunk);};
        check(command(commandText),marker+" explicit engine print");check(wait([&]{return text.contains(marker);}),marker+" print complete");QTest::qWait(150);engine.printed=previous;save(marker+".txt",text.toUtf8());return text;};
    auto install=[&](const FluidDesign &d,QString name)->std::optional<GeneratedStudy>{
        shell.design=d;shell.designUndo.clear();shell.findChild<QComboBox *>("workspaceMode")->setCurrentIndex(2);shell.renderDesign();QString why;
        check(shell.saveDesign(out.filePath(name+".evfd"),&why),name+" design saved: "+why);
        const bool generated=shell.generateDesignStudy();check(generated,name+" production Generate: "+(shell.generatedStudy?shell.generatedStudy->errors.join("; "):shell.studyStatus));
        if(!shell.generatedStudy||!shell.generatedStudy->errors.isEmpty())return {};
        const auto s=*shell.generatedStudy;check(save(name+".fe",emitDatafile(s)),name+" source saved");
        shell.previewDesignStudy(true);check(wait([&]{return !shell.studyValidation;})&&settle(engine),name+" production Apply completes");
        check(shell.loadedDesignHash==d.sha256Hex(),name+" applied provenance");
        if(shell.loadedDesignHash!=d.sha256Hex())return {};
        check(command(Actions::preview(*Actions::find("evolve.conjugate_gradient"),{{"state","on"}},nullptr)),name+" registered solver setting through dispatcher");
        check(command("fluid_solve",600000),name+" generated solve through dispatcher");
        const auto marker="FM4_CONVERGENCE_"+name;const auto convergence=printed("printf \""+marker+" %.17g %.17g\\n\",gui_converge_steps,abs(total_energy-gui_converge_previous)",marker);
        const auto m=QRegularExpression(marker+" ([-+0-9.eE]+) ([-+0-9.eE]+)").match(convergence);
        log<<name<<" convergence steps "<<m.captured(1)<<" energy delta "<<m.captured(2)<<" tolerance "<<d.study.tolerance<<" limit 2000\n";
        check(m.hasMatch()&&m.captured(1).toDouble()<2000&&m.captured(2).toDouble()<=d.study.tolerance.toDouble(),name+" converges before iteration limit");
        save(name+"-state.json",QJsonDocument(engine.stateValues).toJson());
        return s;
    };
    auto tank=baseDesign();Feature wall;wall.id=Authoring::newAuthorId();wall.name="Tank";wall.role=Role::Wall;wall.kind=FeatureKind::CylinderTank;wall.dims={{"radius","1"},{"height","3"},{"wall","0.1"}};tank.features={wall};
    shell.design=tank;shell.designUndo.clear();shell.findChild<QComboBox *>("workspaceMode")->setCurrentIndex(2);shell.renderDesign();shell.findChild<QTabBar *>("designTabs")->setCurrentIndex(2);shell.renderDesignTools();
    auto height=shell.findChild<QLineEdit *>("designFillHeight");auto fraction=shell.findChild<QCheckBox *>("designFillFraction");auto fill=shell.findChild<QPushButton *>("designFillTankButton");
    check(height&&fraction&&fill,"Fill tank production controls");
    if(!height||!fraction||!fill)return 1;
    height->setText("2/pi");fraction->setChecked(false);fill->click();tank=shell.design;
    check(tank.features.size()==2&&tank.features.last().kind==FeatureKind::Cylinder,"Fill tank creates matching cylindrical liquid");
    tank.angles={{tank.fluids[1].id,wall.id,"60"}};
    const auto tankStudy=install(tank,"tank");if(!tankStudy)return 1;
    const auto exact=tubeMeniscus(1,2,60);const double L=tankStudy->scales.L0;
    compare(number(engine.stateValues["total_energy"])+tankStudy->energyConstant,(exact.energy-0.5*M_PI)/(L*L),0.005,"tank energy including floor constant");
    compare(number(body(0)["pressure"]),exact.pressure*L,0.005,"tank pressure");
    const auto side=tankStudy->wallConstraintName.value(wall.id+"/1");
    const auto heightText=printed("printf \"FM4_HEIGHT %.17g\\n\",max(vertex where on_constraint "+side+",z)","FM4_HEIGHT");
    auto match=QRegularExpression("FM4_HEIGHT ([-+0-9.eE]+)").match(heightText);compare(match.hasMatch()?match.captured(1).toDouble():NAN,exact.contactHeight/L,0.005,"tank contact-line height");
    auto bubble=baseDesign();bubble.mesh.targetLength="0.12";bubble.study.refinements=1;
    auto gas=bubble.fluids[1];gas.id=Authoring::newAuthorId();gas.name="Gas";gas.density="1.204";bubble.fluids.append(gas);
    auto outer=box(bubble.fluids[1].id,"Drop","1","0");outer.kind=FeatureKind::Sphere;outer.dims={{"radius","1"}};
    auto inner=box(gas.id,"Bubble","1","0");inner.kind=FeatureKind::Sphere;inner.role=Role::Gas;inner.dims={{"radius","0.3"}};
    bubble.features={outer,inner};bubble.tensions={{outer.fluid,inner.fluid,"1"}};
    const auto bubbleStudy=install(bubble,"bubble");if(!bubbleStudy)return 1;
    const double v0=number(body(0)["volume"]),v1=number(body(1)["volume"]),ro=std::cbrt(3*(v0+v1)/(4*M_PI)),rb=std::cbrt(3*v1/(4*M_PI));
    log<<"bubble volumes liquid "<<v0<<" gas "<<v1<<" radii outer "<<ro<<" inner "<<rb<<'\n';
    compare(number(body(0)["pressure"]),2/ro,0.01,"drop pressure from published volumes");compare(number(body(1)["pressure"]),2/ro+2/rb,0.01,"bubble absolute pressure from published volumes");
    auto doubleBubble=baseDesign();doubleBubble.mesh.targetLength="0.15";auto second=doubleBubble.fluids[1];second.id=Authoring::newAuthorId();second.name="Second";doubleBubble.fluids.append(second);
    auto left=box(doubleBubble.fluids[1].id,"Large","1","-0.5"),right=box(second.id,"Small","0.6","0.3");doubleBubble.features={left,right};doubleBubble.tensions={{left.fluid,right.fluid,"1"}};
    // Ordinary primitives with the requested volumes and an exactly shared
    // disk start closer to the equilibrium than two rectangular surfaces.
    for(int i=0;i<2;++i){auto &f=doubleBubble.features[i];f.kind=FeatureKind::SphericalCap;f.origin={};f.rotationAxis={"0","1","0"};f.rotationDegrees=i?"-90":"90";
        const auto volume=i?QString("0.6"):QString("1");f.dims={{"base_radius","0.55"},{"height","2*0.55*sinh(asinh(3*"+volume+"/(pi*0.55^3))/3)"},{"target_volume",volume}};}
    doubleBubble.mesh.targetLength="0.2";
    const auto doubleStudy=install(doubleBubble,"double");if(!doubleStudy)return 1;
    compare(number(body(0)["volume"])*std::pow(doubleStudy->scales.L0,3),1,1e-9,"double bubble large SI volume");
    compare(number(body(1)["volume"])*std::pow(doubleStudy->scales.L0,3),0.6,1e-9,"double bubble small SI volume");
    auto normalsText=printed("foreach edge ee where valence == 3 do { foreach ee.facet ff do printf \"FM4_NORMAL %d %.17g %.17g %.17g\\n\",ee.id,ff.x,ff.y,ff.z; }; printf \"FM4_NORMAL_END\\n\"","FM4_NORMAL_END");
    QMap<int,QVector<Vec3>> normals;auto normalMatches=QRegularExpression("FM4_NORMAL ([0-9]+) ([-+0-9.eE]+) ([-+0-9.eE]+) ([-+0-9.eE]+)").globalMatch(normalsText);
    while(normalMatches.hasNext()){auto m=normalMatches.next();normals[m.captured(1).toInt()].append(unit({m.captured(2).toDouble(),m.captured(3).toDouble(),m.captured(4).toDouble()}));}
    double minimum=180,maximum=0;int angles=0;bool complete=true;for(const auto &n:normals){complete&=n.size()==3;if(n.size()==3)for(int i=0;i<3;++i){const double angle=std::acos(qBound(-1.0,-std::fabs(dot(n[i],n[(i+1)%3])),1.0))*180/M_PI;minimum=qMin(minimum,angle);maximum=qMax(maximum,angle);++angles;}}
    log<<"double bubble junction edges "<<normals.size()<<" angles "<<angles<<" minimum "<<minimum<<" maximum "<<maximum<<" expected 120 tolerance 1 degree\n";
    check(complete&&angles>0&&minimum>=119&&maximum<=121,"double bubble all triple-junction angles within 1 degree");
    auto filmText=printed("foreach facet ff where frontbody != 0 and backbody != 0 do { foreach ff.vertex vv do printf \"FM4_FILM %d %.17g %.17g %.17g\\n\",vv.id,vv.x,vv.y,vv.z; }; printf \"FM4_FILM_END\\n\"","FM4_FILM_END");
    QMap<int,Vec3> points;auto pointMatches=QRegularExpression("FM4_FILM ([0-9]+) ([-+0-9.eE]+) ([-+0-9.eE]+) ([-+0-9.eE]+)").globalMatch(filmText);
    while(pointMatches.hasNext()){auto m=pointMatches.next();points[m.captured(1).toInt()]={m.captured(2).toDouble(),m.captured(3).toDouble(),m.captured(4).toDouble()};}
    Vec3 centre;const double radius=sphereFit(points,&centre),pLarge=number(body(0)["pressure"]),pSmall=number(body(1)["pressure"]);
    log<<"double film vertices "<<points.size()<<" fit centre "<<centre.x<<' '<<centre.y<<' '<<centre.z<<" radius "<<radius<<" pressures large "<<pLarge<<" small "<<pSmall<<'\n';
    compare(pSmall-pLarge,2/radius,0.01,"double bubble pressure/radius relation");
    auto onWall=doubleBubble;onWall.features={left,right};onWall.mesh.targetLength="0.15";onWall.study.refinements=1;
    Feature plate;plate.id=Authoring::newAuthorId();plate.name="Plate";plate.role=Role::Wall;plate.kind=FeatureKind::Plate;plate.dims={{"width","10"},{"depth","10"},{"thickness","1"}};onWall.features.prepend(plate);onWall.angles={{left.fluid,plate.id,"90"},{right.fluid,plate.id,"90"}};
    const auto wallStudy=install(onWall,"wall");if(!wallStudy)return 1;
    const auto wallText=printed("foreach facet ff where frontbody != 0 and backbody != 0 do { foreach ff.vertex vv where on_constraint 1 do printf \"FM4_WALL %d %.17g\\n\",vv.id,vv.z; }; printf \"FM4_WALL_END\\n\"","FM4_WALL_END");
    QMap<int,double> residuals;auto wallMatches=QRegularExpression("FM4_WALL ([0-9]+) ([-+0-9.eE]+)").globalMatch(wallText);while(wallMatches.hasNext()){auto m=wallMatches.next();residuals[m.captured(1).toInt()]=std::fabs(m.captured(2).toDouble());}
    double residual=0;for(double r:residuals)residual=qMax(residual,r);log<<"three-phase wall vertices "<<residuals.size()<<" maximum residual "<<residual<<" tolerance 1e-10\n";
    check(!residuals.isEmpty()&&residual<=1e-10,"every three-phase vertex remains on wall");
    Engine probe(nullptr);probe.options={"-p1","-x"};probe.launch(engine.executablePath(),out.filePath("tank.fe"),engine.workingDirectory());check(settle(probe),"independent real engine loads tank");
    check(probe.submit("conj_grad on; fluid_solve")&&settle(probe,600000),"independent real engine tank solve with inherited CG");
    compare(number(probe.stateValues["total_energy"])+tankStudy->energyConstant,(exact.energy-0.5*M_PI)/(L*L),0.005,"independent tank energy");probe.stop();wait([&]{return probe.finished;});
    save("tank-cli.cmd","conj_grad on\nfluid_solve\nprintf \"FM4_CLI %.17g\\n\",total_energy\nq\nq\n");
    QProcess cli;cli.setWorkingDirectory(engine.workingDirectory());cli.start(QFileInfo(engine.executablePath()).dir().filePath("evolver.exe"),{"-p1","-x","-f",out.filePath("tank-cli.cmd"),out.filePath("tank.fe")});
    check(wait([&]{return cli.state()==QProcess::NotRunning;},600000)&&cli.exitCode()==0,"fresh CLI tank replay completes");const auto cliOut=cli.readAllStandardOutput();save("tank-cli-stdout.txt",cliOut);save("tank-cli-stderr.txt",cli.readAllStandardError());
    const auto cliMatch=QRegularExpression("FM4_CLI ([-+0-9.eE]+)").match(QString::fromUtf8(cliOut));compare(cliMatch.hasMatch()?cliMatch.captured(1).toDouble():NAN,number(probe.stateValues["total_energy"]),1e-12,"fresh CLI equals independent engine energy");
    save("independent-stdout.txt",probe.stdoutBytes);save("independent-stderr.txt",probe.stderrBytes);
    auto ideal=bubble;ideal.features[1].gasModel="ideal_gas";const auto idealStudy=generate(ideal);check(idealStudy.errors.isEmpty()&&save("ideal-gas.fe",emitDatafile(idealStudy)),"ideal gas generated with PRESSURE header");
    Engine gasProbe(nullptr);gasProbe.options={"-p1","-x"};gasProbe.launch(engine.executablePath(),out.filePath("ideal-gas.fe"),engine.workingDirectory());
    check(settle(gasProbe),"ideal gas accepted by real engine");const auto gasBodies=gasProbe.stateValues["bodies"].toArray();
    check(gasBodies.size()==2&&gasBodies[1].toObject()["prescribed_pressure"].toBool()&&!gasBodies[1].toObject()["fixed_volume"].toBool(),"ideal gas body has prescribed pressure and no fixed-volume flag");
    gasProbe.stop();wait([&]{return gasProbe.finished;});save("ideal-gas-stdout.txt",gasProbe.stdoutBytes);save("ideal-gas-stderr.txt",gasProbe.stderrBytes);
    save("engine-stdout.txt",engine.stdoutBytes);save("engine-stderr.txt",engine.stderrBytes);shell.findChild<QComboBox *>("workspaceMode")->setCurrentIndex(0);QTest::qWait(200);shell.viewport->grabFramebuffer().save(out.filePath("multiphase.png"));
    log<<"RESULT "<<(passed?"PASS":"FAIL")<<'\n';return passed?0:1;
}
