#include "verify_workspacecommon.h"
#include "shell.h"
#include "ide/programrunner.h"
#include "ribbon.h"
#include "engine.h"
#include "actions.h"
#include "authoring/validation.h"
#include "fluid/results.h"
#include "fluid/oracles.h"
#include "fluid/vecmath.h"
#include "fluid/tankvolume.h"
#include "fluid/templates.h"
#include "tests/legacyemission.h"
#include "fluid/sweep.h"
#include "tests/fluidfixture.h"
#include "verify_sync.h"
#include "verifycapture.h"
#include <QCheckBox>
#include <QComboBox>
#include <QTabBar>
#include <QPushButton>
#include <QTableWidget>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QElapsedTimer>
#include <QTextStream>
#include <QJsonDocument>
#include <QJsonArray>
#include <QProcess>
#include <QWindow>
#include <QPlainTextEdit>
#include <QLineEdit>
#include <QLabel>
#include <QRegularExpression>
#include <QtTest/QTest>

int verifyFluidResults(Shell &shell,Engine &initialEngine,const QString &directory) {
    Engine *engine=&initialEngine;
    const auto executable=engine->executablePath(),workingDirectory=engine->workingDirectory();
    using namespace Fluid;QDir().mkpath(directory);QDir out(QFileInfo(directory).absoluteFilePath());
    QFile checks(out.filePath("checks.txt"));if(!checks.open(QIODevice::WriteOnly|QIODevice::Text))return 2;QTextStream log(&checks);bool passed=true;
    auto check=[&](bool ok,const QString &name){log<<(ok?"PASS ":"FAIL ")<<name<<'\n';log.flush();passed&=ok;};
    auto wait=[&](auto pred,int limit=60000){QElapsedTimer timer;timer.start();while(!pred()&&timer.elapsed()<limit)QTest::qWait(10);return pred();};
    auto settle=[&]{return wait([&]{return engine->failed||engine->finished||(engine->ready&&!engine->busy()&&engine->inputContext().isEmpty());},600000)&&!engine->failed&&!engine->finished;};
    auto save=[&](const QString &name,const QByteArray &bytes){QFile f(out.filePath(name));return f.open(QIODevice::WriteOnly)&&f.write(bytes)==bytes.size();};
    auto read=[&](const QString &name){QFile f(out.filePath(name));return f.open(QIODevice::ReadOnly)?f.readAll():QByteArray{};};
    auto relative=[&](double measured,double expected,double tolerance,const QString &name){const double error=std::fabs(measured-expected)/qMax(std::fabs(expected),1e-30);log<<name<<" measured "<<QString::number(measured,'g',17)<<" expected "<<QString::number(expected,'g',17)<<" relative "<<QString::number(error,'g',17)<<" tolerance "<<tolerance<<'\n';check(std::isfinite(error)&&error<=tolerance,name);};
    check(settle(),"real engine ready");check(shell.isVisible()&&shell.windowHandle()->isExposed()&&shell.frameGeometry().right()<0,"real window exposed off desktop");check(shell.viewport->isValid(),"real OpenGL context");log<<"renderer "<<shell.viewport->renderer<<" GL "<<shell.viewport->version<<'\n';
    if(auto c=shell.findChild<QCheckBox *>("checkpointAutosaveEnabled"))c->setChecked(false);
    shell.programRunner->checkpointFirst=false;
    auto tab = [&](QString name) {
        if (name == "Create" || name == "Modify") {
            shell.ribbon->setCurrentTab("DESIGN");
            QTest::qWait(50);
            return true;
        }
        const QString panel = name == "Fluid" ? "Fluid setup" : name == "Sketch" ? "Sketch tools" : name;
        const bool shown = shell.showDesignPanel(panel);
        QTest::qWait(50);
        return shown;
    };
    auto click=[&](const QString &id){auto button=shell.findChild<QPushButton *>(id);check(button&&button->isEnabled(),id+" production control enabled");if(button&&button->isEnabled())button->click();};
    auto load=[&](FluidDesign d,const QString &name,bool solve=true){
        if(name!="sessile") {
            save("before-"+name+"-engine-stdout.txt",engine->stdoutBytes);
            save("before-"+name+"-console.txt",shell.transcript->toPlainText().toUtf8());
            save("before-"+name+"-events.jsonl",engine->records.join("\n").toUtf8());
            engine->stop();check(wait([&]{return engine->finished;}),name+" previous session closed");
            engine=new Engine(&shell);engine->options={"-x"};shell.attachEngine(engine);
            engine->launch(executable,QDir(workingDirectory).filePath("fe/cube.fe"),workingDirectory);
            if(!settle()){check(false,name+" fresh real session ready");return false;}
            check(true,name+" fresh real session ready");
        }
        WorkspaceEvidence::selector(shell)->setCurrentIndex(2);shell.design=d;shell.designUndo.clear();shell.renderDesign();QString why;
        check(shell.saveDesign(out.filePath(name+".evfd"),&why),name+" design saved "+why);
        tab("Study");
        click("designStudy_generate");
        check(shell.generatedStudy&&shell.generatedStudy->errors.isEmpty(),name+" generated: "+(shell.generatedStudy?shell.generatedStudy->errors.join("; "):shell.studyStatus));if(!shell.generatedStudy||!shell.generatedStudy->errors.isEmpty())return false;
        if(name=="inclined") {
            // The rim is ordinary datafile text in the design (see below), so
            // it must reach the generated file that Apply writes and loads.
            log<<"inclined fixture: a circular rim constraint supplies tangential support (D-163), with no normal component; wall measures remain attached\n";
            check(shell.designFileBytes(nullptr).contains("constraint inclined_rim formula:"),"inclined rim constraint is in the design's datafile text");
        }
        const auto stdoutBefore=engine->stdoutBytes.size();
        click("designStudy_apply");check(wait([&]{return !shell.studyValidation;})&&settle(),name+" Apply real engine");check(shell.loadedDesignHash==d.sha256Hex(),name+" provenance matches");
        if(name=="inclined") {
            const auto applied=read(name+".generated.fe");
            check(applied.contains("constraint inclined_rim formula:")&&applied.contains("set vertex constraint inclined_rim where on_constraint"),"inclined rim constraint and attachment in the applied datafile");
            // READY and stdout use separate channels; acknowledge startup output
            // before measuring the fixture's fresh attachment counts.
            check(verifyOutputBarrier(*engine),"inclined startup stdout reaches acknowledged boundary");
            const auto attached=QRegularExpression("inclined_rim vertices (\\d+) edges (\\d+)").match(QString::fromUtf8(engine->stdoutBytes.mid(stdoutBefore)));
            log<<"inclined rim attached in the engine: "<<attached.captured(0)<<'\n';
            check(attached.hasMatch()&&attached.captured(1).toInt()>0&&attached.captured(1)==attached.captured(2),"inclined rim attached to every contact vertex and edge in the real engine");
        }
        if(solve){
            if(name=="pendant"||name=="inclined")check(shell.dispatch(Actions::preview(*Actions::find("evolve.conjugate_gradient"),{{"state","on"}},nullptr),"FM6 gravity fixture solver")&&settle(),name+" explicit conjugate-gradient action");
            click("designStudy_solve");check(wait([&]{return engine->busy()||shell.studyStatus.startsWith("Solve submitted");})&&settle(),name+" solve finishes");}
        tab("Results");
        return true;
    };
    auto report=[&](const QString &name){
        click("fluidResultsUpdate");check(settle()&&wait([&]{return shell.fluidResultsPending.isEmpty();}),name+" report boundary");check(shell.fluidResults.has_value(),name+" parsed production report: "+shell.fluidResultsStatus);
        save(name+"-state.json",QJsonDocument(engine->stateValues).toJson());
        if(shell.fluidResults){check(shell.exportFluidResults(out.filePath(name+".csv")),name+" export production CSV");return *shell.fluidResults;}
        return PhysicalResults{};
    };
    auto sessile=sessileDesign(60,false);sessile.mesh.targetLength="0.45";sessile.study.refinements=3;
    const auto cap=sphericalCap(1e-9,60);sessile.features[1].kind=FeatureKind::SphericalCap;sessile.features[1].dims={{"radius",QString::number(cap.R*1000,'g',17)},{"contact_angle","60"},{"target_volume","1"}};
    if(!load(sessile,"sessile"))return 1;
    const auto sessileResult=report("sessile");
    const auto angle=sessileResult.walls.value(0).angleMean;log<<"contact angle mean "<<QString::number(angle,'g',17)<<" target 60 tolerance 2 degrees\n";check(std::isfinite(angle)&&std::fabs(angle-60)<=2,"sessile contact angle within 2 degrees");
    relative(sessileResult.walls.value(0).wettedArea,M_PI*cap.footprint*cap.footprint,0.01,"sessile wetted area within 1 percent");
    // Independent typed engine and a fresh CLI use the emitted source and the
    // identical visible solve command. Redirected files close at the boundary.
    const auto generated=out.filePath("sessile.generated.fe");
    Engine second(nullptr);second.options={"-p1","-x"};second.launch(engine->executablePath(),generated,engine->workingDirectory());
    auto settleSecond=[&]{return wait([&]{return second.ready&&!second.busy();},600000);};
    check(settleSecond()&&second.submit("fluid_solve")&&settleSecond(),"independent real engine identical solve");
    check(second.submit("fluid_report() >>> "+Actions::quoteString(out.filePath("sessile-typed-report.txt")))&&settleSecond(),"independent typed report");
    const auto independent=toPhysical(*shell.generatedStudy,second.stateValues,parseReport(QString::fromUtf8(read("sessile-typed-report.txt"))));
    relative(sessileResult.energy,independent.energy,1e-12,"independent engine energy");relative(sessileResult.walls.value(0).angleMean,independent.walls.value(0).angleMean,1e-12,"independent engine contact angle");
    save("independent-state.json",QJsonDocument(second.stateValues).toJson());second.stop();wait([&]{return second.finished;});
    const QByteArray script=("fluid_solve\nfluid_report() >>> "+Actions::quoteString(out.filePath("sessile-cli-report.txt"))+"\nprintf \"FM6_CLI_ENERGY %.17g\\n\",total_energy\nq\nq\n").toUtf8();save("sessile-cli.cmd",script);
    QProcess cli;cli.setWorkingDirectory(engine->workingDirectory());cli.start(QFileInfo(engine->executablePath()).dir().filePath("evolver.exe"),{"-p1","-x",generated});
    check(cli.waitForStarted(),"fresh CLI starts");cli.write(script);cli.closeWriteChannel();check(wait([&]{return cli.state()==QProcess::NotRunning;},600000)&&cli.exitCode()==0,"fresh CLI identical solve finishes");const auto cliBytes=cli.readAllStandardOutput();save("cli-stdout.txt",cliBytes);save("cli-stderr.txt",cli.readAllStandardError());
    const auto cliEnergy=QRegularExpression("FM6_CLI_ENERGY ([-+0-9.eE]+)").match(QString::fromUtf8(cliBytes));bool energyOk=false;
    const auto energyValue=cliEnergy.captured(1).toDouble(&energyOk);check(energyOk,"fresh CLI energy reading");
    relative(sessileResult.energy,energyValue*shell.generatedStudy->scales.sigma0*std::pow(shell.generatedStudy->scales.L0,2),1e-12,"fresh CLI energy");
    const auto cliReport=parseReport(QString::fromUtf8(read("sessile-cli-report.txt")));check(cliReport.errors.isEmpty()&&cliReport.walls.size()==1,"fresh CLI report parses");if(!cliReport.walls.isEmpty())relative(sessileResult.walls.value(0).angleMean,cliReport.walls[0].angleMean,1e-12,"fresh CLI contact angle");
    auto table=shell.findChild<QTableWidget *>("fluidResultsTable");const auto rows=resultRows(sessileResult,sessile.units);check(table&&table->rowCount()==rows.size(),"every physical result displayed");auto csvBody=[](QByteArray csv){while(csv.startsWith("# ")){const int end=csv.indexOf('\n');if(end<0)return QByteArray();csv.remove(0,end+1);}return csv;};check(read("sessile.csv").startsWith("# design,"),"CSV starts with report provenance");bool csvExact=csvBody(read("sessile.csv"))==toCsv(sessileResult,sessile.units);for(int i=0;table&&i<table->rowCount();++i)csvExact&=table->item(i,0)->text()==rows[i].quantity&&table->item(i,1)->data(Qt::UserRole).toString()==rows[i].value&&table->item(i,2)->text()==rows[i].unit;check(csvExact,"CSV contains every displayed value and unit");
    // D-243 lifted the D-170 refusal: in this first engine, started with the
    // default -p1, the button is offered. Nothing is sent here.
    if(auto button=shell.findChild<QPushButton *>("fluidResultsStability"))check(button->isEnabled()&&!button->toolTip().contains("D-170"),"Check stability offered under -p1 (D-170 lifted)");
    const auto revision=engine->stateRevision;QTest::qWait(250);check(engine->stateRevision==revision,"Results refresh sends no command");
    check(shell.dispatch("go 10000","FM6 busy refusal")&&wait([&]{return engine->busy();}),"explicit running engine for refusal check");
    check(!shell.runFluidResultsAction("fluid.stability"),"stability refused while engine running");
    if(auto button=shell.findChild<QPushButton *>("fluidResultsStability")) {
        const auto runningReason=Fluid::stabilityPrerequisite(shell.designFacts());
        auto pendingFacts=shell.designFacts();pendingFacts.running=false;
        const auto pendingReason=Fluid::stabilityPrerequisite(pendingFacts);
        log << "running stability actual tooltip [" << button->toolTip() << "] running [" << runningReason << "] pending-start [" << pendingReason << "]\n";
        check(!button->isEnabled()&&(button->toolTip()==runningReason||button->toolTip()==pendingReason),"running stability capability explanation");
    }
    engine->cancel();check(settle(),"explicit Stop returns to ready boundary");
    check(shell.dispatch("go 1","FM6 stale result check")&&settle(),"explicit new revision");check(!shell.fluidResults,"report cleared on next revision");
    for(int kind=0;kind<2;++kind){auto d=sessileDesign(90,true);d.mesh.targetLength="0.2";d.study.refinements=kind?3:2;d.study.tolerance="1e-7";
        const auto initial=sphericalCap(1e-9,90);d.features[1].kind=FeatureKind::SphericalCap;d.features[1].dims={{"radius",QString::number(initial.R*1000,'g',17)},{"contact_angle","90"},{"target_volume","1"}};
        d.gravity.magnitude="100";
        if(!kind){for(auto &f:d.features){f.rotationAxis={"1","0","0"};f.rotationDegrees="180";}d.gravity.direction={"0","0","1"};}
        else for(auto &f:d.features){f.rotationAxis={"0","1","0"};f.rotationDegrees="20";f.origin.z="0.2";}
        if(kind) {
            // D-163: an infinite uniform tilted plate supplies no tangential
            // support. A circular level-set constraint pins the rim radially in
            // the plane, preserving the wetting measures unlike a boundary rim.
            // Apply writes and loads the design's datafile (user text plus the
            // generated blocks), so the rim is user datafile text: a named
            // constraint and read-section commands that attach it to every
            // vertex and edge on the wall's contact constraint.
            const auto probe=generate(d);
            if(probe.errors.isEmpty()&&!probe.reportWalls.isEmpty()) {
                const auto &w=probe.reportWalls[0];
                const auto basis=frame({0,0,0.0002},w.face.outward);
                auto dotText=[&](Vec3 v){return "("+QString::number(v.x,'g',17)+"*x+"+QString::number(v.y,'g',17)+"*y+"+QString::number(v.z,'g',17)+"*z-("+QString::number(dot(v,basis.origin)/probe.scales.L0,'g',17)+"))";};
                const double radius=sphericalCap(1e-9,90).footprint/probe.scales.L0;
                const QString formula=dotText(basis.eu)+"^2+"+dotText(basis.ev)+"^2="+QString::number(radius*radius,'g',17);
                QString text="// D-163 rim fixture (verify_fluidresults.cpp)\n";
                text+="constraint inclined_rim formula: "+formula+"\n";
                text+="\nread\n";
                text+="set vertex constraint inclined_rim where on_constraint "+w.label+"\n";
                text+="set edge constraint inclined_rim where on_constraint "+w.label+"\n";
                text+="printf \"inclined_rim vertices %d edges %d\\n\", count(vertex where on_constraint inclined_rim,1), count(edge where on_constraint inclined_rim,1)\n";
                d.userText=text.toUtf8();
            }
            check(!d.userText.isEmpty(),"inclined rim fixture computed from the generated wall frame");
        }
        const QString name=kind?"inclined":"pendant";if(!load(d,name))continue;const auto results=report(name);const auto scale=shell.generatedStudy->scales;
        const auto m=shell.generatedStudy->reportWalls.value(0).face.outward;const Vec3 g=kind?Vec3{0,0,-1}:Vec3{0,0,1};
        const double expected=-results.bodies.value(0).volume/std::pow(scale.L0,3)*results.bond.value("Water")*dot(g,m)*scale.sigma0*scale.L0;
        relative(results.walls.value(0).normalForce,expected,0.01,name+" normal force weight component within 1 percent");
    }
    auto bridge=bridgeDesign();bridge.mesh.targetLength="0.3";bridge.study.refinements=2;bridge.features[1].variableOffset="enabled";
    if(load(bridge,"bridge")){const auto results=report("bridge");for(const auto &wall:results.walls)relative(wall.normalForce,-M_PI*0.001*shell.generatedStudy->scales.sigma0,0.01,wall.name+" bridge force within 1 percent");
        click("fluidResultsVirtualWork");check(settle()&&wait([&]{return shell.fluidResultsPending.isEmpty();})&&shell.fluidResults.has_value(),"production virtual work finishes");
        if(shell.fluidResults)relative(shell.fluidResults->virtualForces.value("delta_Top",NAN),results.walls.value(1).normalForce,0.02,"bridge virtual work within 2 percent");
        bool restored=false;for(auto p:engine->stateValues["parameters"].toArray()){auto o=p.toObject();if(o["name"].toString()=="delta_Top")restored=o["value"].toString().toDouble()==0;}check(restored,"virtual work restores offset");
        click("fluidResultsStability");check(settle()&&wait([&]{return shell.fluidResultsPending.isEmpty();})&&shell.fluidResults.has_value(),"production stable check finishes");check(shell.fluidResults&&shell.fluidResults->stability.startsWith("Stable:"),"bridge 0.8 pi r Stable");if(shell.fluidResults){log<<"0.8 pi r "<<shell.fluidResults->stability<<'\n';
            check(shell.exportFluidResults(out.filePath("bridge-stability.csv"))&&csvBody(read("bridge-stability.csv"))==toCsv(*shell.fluidResults,bridge.units),"CSV includes virtual work and stability with units");
        }
    }
    bridge.features[2].dims["height"]=QString::number(1.2*M_PI,'g',17);bridge.features[1].origin.z=bridge.features[2].dims["height"];bridge.study.refinements=1;
    if(load(bridge,"unstable",false)){check(shell.dispatch("go 30","FM6 establish cylinder saddle pressures")&&settle(),"unstable cylinder saddle pressures set by explicit iteration");report("unstable");click("fluidResultsStability");check(settle()&&wait([&]{return shell.fluidResultsPending.isEmpty();})&&shell.fluidResults.has_value(),"production unstable check finishes");check(shell.fluidResults&&shell.fluidResults->stability.startsWith("Unstable:"),"bridge 1.2 pi r Unstable with negative eigenvalue");if(shell.fluidResults)log<<"1.2 pi r "<<shell.fluidResults->stability<<'\n';}
    // D-191: a closed translated body checks signed facet moments through the
    // production Apply/Report controls, an independent engine and a fresh CLI.
    auto tankBox=FluidDesign::empty();
    tankBox.units.system="si";tankBox.gravity.bond.clear(); // Legacy dimensional fixture; user defaults remain dimensionless.
    tankBox.gravity.enabled=false;
    tankBox.units.length="m";
    tankBox.mesh.targetLength="0.2";
    tankBox.study.refinements=0;
    Feature tank;
    tank.id=Authoring::newAuthorId();
    tank.name="Moment tank";
    tank.kind=FeatureKind::DomedTank;
    tank.role=Role::Wall;
    tank.dims={{"radius","10"},{"length","12"},{"low_aspect","0.5"},{"high_aspect","0.5"},{"wall","0.5"}};
    Feature bubble;
    bubble.id=Authoring::newAuthorId();
    bubble.name="Translated box";
    bubble.kind=FeatureKind::Box;
    bubble.role=Role::Gas;
    bubble.fluid=tankBox.fluids[1].id;
    bubble.origin={"2","3","4"};
    bubble.dims={{"width","1"},{"depth","0.6"},{"height","0.8"}};
    Feature obstacle;
    obstacle.id=Authoring::newAuthorId();
    obstacle.name="Report plate";
    obstacle.kind=FeatureKind::Plate;
    obstacle.role=Role::Obstacle;
    obstacle.origin.z="8";
    obstacle.dims={{"width","0.4"},{"depth","0.4"},{"half_thickness","0.02"}};
    tankBox.features={tank,bubble,obstacle};
    tankBox.angles={{bubble.fluid,tank.id,"0"}};
    tankBox.sweep.body=bubble.id;
    tankBox.sweep.from=tankBox.sweep.to="0.9999";
    tankBox.sweep.step="0.00001";
    tankBox.sweep.maxIterations=10;
    if(load(tankBox,"tank-box",false)) {
        const auto moments=shell.generatedStudy->bodyMomentQuantities.value("1");
        check(moments.size()==3,"closed tank body publishes three info-only moment quantities");
        const auto physical=report("tank-box");
        check(physical.obstacleCrossings==0,"explicit production report checks obstacles with zero crossings");
        const Vec3 expected{2,3,4.4};
        auto point=[&](Vec3 actual,Vec3 reference,const QString &name) {
            log<<name<<" measured "<<QString::number(actual.x,'g',17)<<","<<QString::number(actual.y,'g',17)<<","<<QString::number(actual.z,'g',17)
               <<" expected "<<QString::number(reference.x,'g',17)<<","<<QString::number(reference.y,'g',17)<<","<<QString::number(reference.z,'g',17)<<" absolute tolerance 1e-10 m\n";
            check(std::isfinite(actual.x)&&std::isfinite(actual.y)&&std::isfinite(actual.z)&&norm(actual-reference)<=1e-10,name);
        };
        relative(physical.bodies.value(0).volume,.48,1e-12,"closed translated box current volume");
        point(physical.bodies.value(0).centroid,expected,"closed translated box known centroid");
        const auto exact=domedTankMoments(10,12,.5,.5,{}, {0,0,1});
        check(exact.has_value()&&physical.complements.size()==1,"tank liquid complement available");
        if(exact) {
            relative(physical.complements.value(0).volume,exact->volume-.48,1e-12,"tank complement exact volume");
            point(physical.complements.value(0).centroid,expected*(-.48/(exact->volume-.48)),"tank complement exact moment subtraction");
        }
        const auto displayed=resultRows(physical,tankBox.units);
        auto displayedTable=shell.findChild<QTableWidget *>("fluidResultsTable");
        bool rowsMatch=displayedTable&&displayedTable->rowCount()==displayed.size();
        for(int i=0;rowsMatch&&i<displayed.size();++i)
            rowsMatch=displayedTable->item(i,0)->text()==displayed[i].quantity&&displayedTable->item(i,1)->data(Qt::UserRole).toString()==displayed[i].value&&displayedTable->item(i,2)->text()==displayed[i].unit;
        check(rowsMatch&&csvBody(read("tank-box.csv"))==toCsv(physical,tankBox.units),"production centroid/complement table and CSV agree");
        const QString file=out.filePath("tank-box.generated.fe");
        Engine typed(nullptr);
        typed.options={"-x"};
        typed.launch(executable,file,workingDirectory);
        auto typedReady=[&]{return wait([&]{return typed.failed||typed.finished||(typed.ready&&!typed.busy());})&&!typed.failed&&!typed.finished;
        };
        check(typedReady()&&typed.submit("fluid_report() >>> "+Actions::quoteString(out.filePath("tank-box-typed-report.txt")))&&typedReady(),"independent engine current moment report");
        const auto typedReport=parseReport(QString::fromUtf8(read("tank-box-typed-report.txt")));
        check(typedReport.errors.isEmpty()&&typedReport.bodyVolumes.size()==1&&typedReport.quantities.size()==3,"independent engine moment/volume report parses");
        const auto independentPhysical=toPhysical(*shell.generatedStudy,typed.stateValues,typedReport);
        relative(independentPhysical.energy,physical.energy,1e-12,"independent engine unchanged moment-only energy");
        point(independentPhysical.bodies.value(0).centroid,expected,"independent engine centroid");
        typed.stop();
        check(wait([&]{return typed.finished;}),"independent moment engine closes");
        const auto commands=("fluid_report() >>> "+Actions::quoteString(out.filePath("tank-box-cli-report.txt"))+"\nprintf \"PT9_CLI_ENERGY %.17g\\n\",total_energy\nq\nq\n").toUtf8();
        save("tank-box-cli.cmd",commands);
        QProcess momentCli;
        momentCli.setWorkingDirectory(workingDirectory);
        momentCli.start(QFileInfo(executable).dir().filePath("evolver.exe"),{"-x",file});
        check(momentCli.waitForStarted(),"fresh moment CLI starts");
        momentCli.write(commands);
        momentCli.closeWriteChannel();
        check(wait([&]{return momentCli.state()==QProcess::NotRunning;})&&momentCli.exitCode()==0,"fresh moment CLI completes");
        const auto cliOut=momentCli.readAllStandardOutput(),cliErr=momentCli.readAllStandardError();
        save("tank-box-cli-stdout.txt",cliOut);
        save("tank-box-cli-stderr.txt",cliErr);
        check(!QRegularExpression("(?:ERROR\\s+[0-9]+|syntax error|not defined)",QRegularExpression::CaseInsensitiveOption).match(QString::fromUtf8(cliOut+cliErr)).hasMatch(),"fresh moment CLI has no identifier or syntax diagnostics");
        const auto cliMomentReport=parseReport(QString::fromUtf8(read("tank-box-cli-report.txt")));
        check(cliMomentReport.errors.isEmpty()&&cliMomentReport.bodyVolumes.size()==1&&cliMomentReport.quantities.size()==3,"fresh CLI moment/volume report parses");
        // ReportResult quantities and volumes are engine-authority decimals;
        // no numerical moments are inferred from the initial CAD mesh.
        const auto cliPhysical=toPhysical(*shell.generatedStudy,{},cliMomentReport);
        point(cliPhysical.bodies.value(0).centroid,expected,"fresh CLI known centroid");
        point(cliPhysical.complements.value(0).centroid,physical.complements.value(0).centroid,"fresh CLI liquid complement centroid");
        const auto marker=QRegularExpression("PT9_CLI_ENERGY ([-+0-9.eE]+)").match(QString::fromUtf8(cliOut));
        bool parsed=false;
        const double cliE=marker.captured(1).toDouble(&parsed);
        check(parsed,"fresh CLI moment fixture energy parses");
        relative(cliE*shell.generatedStudy->scales.sigma0*std::pow(shell.generatedStudy->scales.L0,2),physical.energy,1e-12,"fresh CLI moment-only energy replay");
        const auto currentRevision=engine->stateRevision;
        QTest::qWait(250);
        check(engine->stateRevision==currentRevision,"centroid table refresh sends no hidden numerical command");
        const auto sweepStart=engine->stdoutBytes.size();
        check(shell.dispatch("fluid_sweep()","PT10 generated Program sweep")&&settle()
            &&verifyOutputBarrier(*engine),"generated sweep completes through shared dispatcher");
        const auto sweepRows=parseSweep(QString::fromUtf8(engine->stdoutBytes.mid(sweepStart)));
        check(sweepRows.size()==1&&sweepRows[0].start=="none"&&sweepRows[0].crossings==0,
            "real engine publishes one valid fourteen-field sweep row without crossings");
        const auto swept=report("tank-box-swept");
        if(sweepRows.size()==1) {
            const double length=shell.generatedStudy->scales.L0;
            const auto gas=sweepRows[0].gasCentroid*length;
            const auto liquid=sweepRows[0].liquidCentroid*length;
            // Ten significant digits are intentionally printed in sweep rows.
            check(norm(gas-swept.bodies.value(0).centroid)<=1e-8*length
                &&norm(liquid-swept.complements.value(0).centroid)<=1e-8*length,
                "printed sweep centroids agree with current explicit report within serialization precision");
        }
        const double length=shell.generatedStudy->scales.L0;
        const QString below=QString::number(7.9/length,'g',17);
        const QString above=QString::number(8.1/length,'g',17);
        const QString crossingFixture="{\n local probehigh;\n"
            " probehigh:=max(edge probefind,(probefind.vertex[1].z+probefind.vertex[2].z)/2);\n"
            " foreach edge probeedge where (probeedge.vertex[1].z+probeedge.vertex[2].z)/2 >= probehigh-1e-12 do {\n"
            "  probeedge.vertex[1].x:=0;\n  probeedge.vertex[1].y:=0;\n  probeedge.vertex[1].z:="+below+";\n"
            "  probeedge.vertex[2].x:=0;\n  probeedge.vertex[2].y:=0;\n  probeedge.vertex[2].z:="+above+";\n"
            "  break;\n };\n}";
        check(shell.dispatch(crossingFixture,"PT10 forced edge crossing fixture")&&settle(),
            "explicit validation edit creates a crossing parent without splitting it");
        const auto crossed=report("tank-box-crossed");
        check(crossed.obstacleCrossings>0&&crossed.warnings.join(' ').contains("Error: obstacle crossings"),
            "production Results reports a positive crossing count as an error");
        check(read("tank-box-crossed.csv").contains("Error: obstacle crossings"),
            "production CSV retains the obstacle crossing error");
    }
    // P13: production Fluid setup edits, local Undo and generated source, then
    // real-engine Apply and a fresh CLI replay. This is not P11 acceptance.
    auto setup=tankBox;
    // D-192 obstacle/sweep models deliberately start at zero load. P13's
    // direct-Bond witness has no load ramp; those paths are checked above.
    setup.features.removeLast();
    setup.sweep={};
    setup.fluids[0].density="1";
    setup.fluids[1].name="Gas";
    setup.fluids[1].density="0";
    setup.fluids[1].tension="1";
    setup.gravity.enabled=true;
    setup.angles[0].degrees="90";
    shell.design=setup;
    shell.designUndo.clear();
    shell.designSelection=setup.features[1].id;
    tab("Fluid");
    const auto setupRevision=engine->stateRevision;
    const auto setupHistory=shell.historyRecords.size();
    auto choose=[&](QString name,int index) {
        auto combo=shell.findChild<QComboBox *>(name);
        check(combo&&combo->isEnabled(),name+" editable");
        if(combo&&combo->isEnabled()) {
            combo->setCurrentIndex(index);
            QMetaObject::invokeMethod(combo,"activated",Qt::DirectConnection,Q_ARG(int,index));
        }
        QTest::qWait(50);
    };
    choose("designUnitSystem",1);
    check(shell.design.units.system=="dimensionless"&&shell.design.gravity.bond=="0"
        &&shell.designUndo.index()==1,"dimensionless system is one Undo entry with zero initial Bond");
    auto unitControls=[&](bool dimensionless) {
        bool ok=true;
        for(const auto &key:QStringList{"length","tension","density","pressure","force"}) {
            auto combo=shell.findChild<QComboBox *>("designUnit_"+key);
            ok&=combo&&combo->isEnabled()!=dimensionless
                &&combo->currentText()==(dimensionless?QString("1"):setup.toJson()["units"].toObject()[key].toString());
        }
        return ok;
    };
    check(unitControls(true),"all five dimensionless units show disabled identity");
    auto scale=shell.findChild<QLineEdit *>("designLengthScale");
    auto hint=shell.findChild<QLabel *>("designSettlingHint");
    check(scale&&scale->text()=="1"&&hint&&hint->text()=="Tank accelerating toward +y: choose settling direction -y",
        "default length scale and settling sign hint");
    shell.designUndo.undo();
    QTest::qWait(50);
    check(shell.design.sameDocument(setup)&&unitControls(false)
        &&!shell.findChild<QLineEdit *>("designLengthScale"),"system Undo restores SI controls and document");
    shell.designUndo.redo();
    QTest::qWait(50);
    auto edit=[&](QString name,QString value) {
        auto input=shell.findChild<QLineEdit *>(name);
        check(input!=nullptr,name+" production field exists");
        const int before=shell.designUndo.index();
        if(input) {
            input->setText(value);
            QMetaObject::invokeMethod(input,"editingFinished",Qt::DirectConnection);
        }
        QTest::qWait(50);
        check(shell.designUndo.index()==before+1,name+" commits one Undo entry");
    };
    edit("designLengthScale","2");
    check(shell.design.units.lengthScale=="2","length scale stored in document");
    shell.designUndo.undo();
    QTest::qWait(50);
    check(shell.design.units.lengthScale=="1","length scale Undo restores default");
    edit("designBondNumber","0.3");
    choose("designGravityPreset",2);
    const auto angleName="design_theta_"+setup.features[0].id+"_"+setup.fluids[1].id;
    auto angleInput=shell.findChild<QLineEdit *>(angleName);
    check(angleInput&&angleInput->toolTip()=="0 = film-separated: no contact line; the wall holds the body by containment",
        "zero-angle tooltip explains film separation");
    edit(angleName,"0");
    check(Verify::captureWindow(&shell,out,"p13-fluid-setup"),"P13 full-window Fluid setup capture");
    check(engine->stateRevision==setupRevision&&shell.historyRecords.size()==setupHistory,
        "Fluid setup edits leave active numerical model and engine history unchanged");
    choose("designUnitSystem",0);
    check(unitControls(false)&&shell.design.gravity.bond=="0.3"
        &&shell.findChild<QLineEdit *>("design_gravityMagnitude"),"SI switch restores saved units and magnitude, retains Bond");
    choose("designUnitSystem",1);
    setup=shell.design;
    tab("Study");
    click("designStudy_generate");
    check(shell.generatedStudy&&shell.generatedStudy->errors.isEmpty(),"P13 controls generate a film-separated bubble");
    const auto setupSource=shell.designFileBytes(nullptr);
    const auto bondSource=QRegularExpression("parameter bond_Gas\\s*=\\s*([-+0-9.eE]+)",QRegularExpression::CaseInsensitiveOption)
        .match(QString::fromUtf8(setupSource));
    check(bondSource.hasMatch()&&std::fabs(bondSource.captured(1).toDouble()+.3)<1e-15,
        "Datafile contains negative 0.3 gas Bond from positive input");
    save("p13-setup.evfd",setup.serialize());
    save("p13-setup.fe",setupSource);
    if(load(setup,"dimensionless",false)) {
        const auto physical=report("dimensionless");
        Engine independent(nullptr);
        independent.options={"-x"};
        independent.launch(executable,out.filePath("dimensionless.generated.fe"),workingDirectory);
        const bool ready=wait([&]{return independent.failed||independent.finished||(independent.ready&&!independent.busy());})
            &&!independent.failed&&!independent.finished;
        check(ready,"P13 independent real engine loads generated model");
        relative(independent.stateValues["total_energy"].toString().toDouble(),physical.energy,1e-12,
            "P13 independent engine dimensionless energy");
        independent.stop();
        check(wait([&]{return independent.finished;}),"P13 independent engine closes");
        QProcess replay;
        replay.setWorkingDirectory(workingDirectory);
        replay.start(QFileInfo(executable).dir().filePath("evolver.exe"),{"-x",out.filePath("dimensionless.generated.fe")});
        check(replay.waitForStarted(),"P13 fresh CLI starts");
        replay.write("printf \"P13_ENERGY %.17g BOND %.17g\\n\",total_energy,bond_Gas\nq\nq\n");
        replay.closeWriteChannel();
        check(wait([&]{return replay.state()==QProcess::NotRunning;})&&replay.exitCode()==0,"P13 fresh CLI finishes");
        const auto bytes=replay.readAllStandardOutput(),errors=replay.readAllStandardError();
        save("p13-cli-stdout.txt",bytes);
        save("p13-cli-stderr.txt",errors);
        const auto marker=QRegularExpression("P13_ENERGY ([-+0-9.eE]+) BOND ([-+0-9.eE]+)").match(QString::fromUtf8(bytes));
        check(marker.hasMatch()&&std::fabs(marker.captured(2).toDouble()+.3)<1e-15,"fresh CLI confirms signed Bond");
        relative(marker.captured(1).toDouble(),physical.energy,1e-12,"P13 fresh CLI dimensionless energy replay");
        check(!QRegularExpression("(?:ERROR\\s+[0-9]+|WARNING\\s+[0-9]+|syntax error|not defined)",QRegularExpression::CaseInsensitiveOption)
            .match(QString::fromUtf8(bytes+errors)).hasMatch(),"P13 CLI has no numbered warnings or errors");
    }
    auto displayedOutcome=[&](const QString &prefix) {
        const auto table=shell.findChild<QTableWidget *>("fluidResultsTable");
        for(int row=0;table&&row<table->rowCount();++row)
            if(table->item(row,0)->text()=="Solve outcome")
                return table->item(row,1)->data(Qt::UserRole).toString().startsWith(prefix);
        return false;
    };
    auto displayedSlow=[&] {
        const auto status=shell.findChild<QLabel *>("fluidResultsStatus");
        return status&&status->text().contains("small per-step change after a long descent");
    };
    auto resultTemplate=[&](int index,const QString &name) {
        QString error;
        const auto design=loadTemplate(templateLibrary().at(index).resource,&error);
        check(design.has_value(),name+" template opens "+error);
        return design;
    };
    if(const auto ring=resultTemplate(8,"tank-ring")) {
        if(load(*ring,"tank-ring",false)) {
            const QString legacy=out.filePath("tank-ring-legacy.fe");
            const auto original=read("tank-ring.generated.fe");
            const auto older=withoutSolveRecordAndCorners(original);
            check(!original.isEmpty()&&original!=older&&save("tank-ring-legacy.fe",older),
                "legacy ring fixture without the corner and solve blocks");
            auto samples=[&](const QString &prefix) {
                QVector<double> energies;
                for(int degrees:{45,60,90}) {
                    const auto name=prefix+"-"+QString::number(degrees);
                    check(shell.dispatch(QString("theta_Water_Tank := %1; recalc").arg(degrees),"corner gate")&&settle(),
                        name+" engine angle edit");
                    const auto result=report(name);
                    const double energy=engine->stateValues["total_energy"].toString().toDouble();
                    energies.append(energy);
                    relative(result.energy,energy*result.sigma0*result.L0*result.L0,1e-12,name+" Results engine energy");
                    if(prefix=="legacy"&&degrees==45) {
                        check(solveOutcome(result.solve).kind=="unknown"&&displayedOutcome("unknown"),
                            "legacy ring outcome is displayed as unknown");
                        const auto status=shell.findChild<QLabel *>("fluidResultsStatus");
                        check(status&&status->text().contains("its wetted area excludes the fixed rim"),
                            "legacy ring displays the fixed-rim warning");
                    }
                }
                return energies;
            };
            const auto current=samples("corner");
            check(shell.openModel(legacy,"legacy corner gate")&&settle()&&shell.loadedDesignHash==ring->sha256Hex(),
                "legacy ring loads against the same Design");
            const auto old=samples("legacy");
            relative(current[0]-old[0],-M_PI/std::sqrt(2.),1e-12,"45 degree corner energy in engine");
            relative(current[1]-old[1],-M_PI/2,1e-12,"60 degree corner energy in engine");
            check(std::abs(current[2]-old[2])<=1e-12,"90 degree corner energy is zero");
        }
    }
    if(const auto layers=resultTemplate(9,"two-layer")) {
        if(load(*layers,"two-layer")) {
            const auto result=report("two-layer");
            // Plan 2026-12-05 step 4: the lens seed meets the tolerance at once
            // (lens R1 1.98958018340, ring height 0.11639 at R2 against the
            // reference 0.11620). The stacked seed stopped slow at 2.26083660666
            // with the ring at 0.3007; the slow display stays covered below.
            check(solveOutcome(result.solve).kind=="tolerance"&&!displayedSlow()&&result.solve.limit==2000,
                "two-layer lens seed meets the tolerance without a slow warning");
            relative(result.solve.energy,1.98958018340,1e-4,"two-layer recorded energy");
            relative(result.junctionMean/result.L0,0.11620,3e-3,"two-layer junction height in model units");
        }
    }
    if(const auto tube=resultTemplate(16,"elliptic-tube")) {
        if(load(*tube,"elliptic-tube")) {
            const auto result=report("elliptic-tube");
            check(solveOutcome(result.solve).kind=="limit"&&displayedOutcome("iteration limit")
                &&result.solve.iterations==2000&&result.solve.limit==2000,
                "30 degree tube iteration limit");
            relative(result.solve.energy,-3.683644874024,1e-4,"30 degree tube recorded energy");
        }
        if(load(*tube,"elliptic-tube-75-seed",false)) {
            check(shell.dispatch("th := 75; recalc","tube outcome gate")&&settle(),"75 degree tube engine angle edit");
            check(shell.dispatch("fluid_solve","tube outcome gate")&&settle(),"75 degree tube solve completes");
            const auto result=report("elliptic-tube-75");
            check(solveOutcome(result.solve).kind=="slow"&&displayedSlow()&&result.solve.limit==2000,
                "75 degree tube slow solve outcome");
            relative(result.solve.energy,57.969437655315,1e-4,"75 degree tube recorded energy");
        }
    }
    save("console.txt",shell.transcript->toPlainText().toUtf8());save("events.jsonl",engine->records.join("\n").toUtf8());save("engine-stdout.txt",engine->stdoutBytes);save("engine-stderr.txt",engine->stderrBytes);shell.viewport->grabFramebuffer().save(out.filePath("results.png"));log<<"RESULT "<<(passed?"PASS":"FAIL")<<'\n';return passed?0:1;
}
