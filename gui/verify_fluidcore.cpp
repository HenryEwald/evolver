#include "shell.h"
#include "engine.h"
#include "viewport.h"
#include "actions.h"
#include "fluid/generator.h"
#include "fluid/oracles.h"
#include "fluid/vecmath.h"
#include "tests/fluidfixture.h"
#include <QDir>
#include <QCheckBox>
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
#include <cmath>

int verifyFluidCore(Shell &shell,Engine &active,const QString &directory) {
    using namespace Fluid;
    QDir().mkpath(directory);const QDir out(QFileInfo(directory).absoluteFilePath());
    QFile checks(out.filePath("checks.txt"));if(!checks.open(QIODevice::WriteOnly|QIODevice::Text))return 2;
    QTextStream log(&checks);bool passed=true;
    auto check=[&](bool ok,const QString &what){log<<(ok?"PASS ":"FAIL ")<<what<<'\n';log.flush();passed&=ok;};
    auto save=[&](const QString &file,const QByteArray &data){QFile f(out.filePath(file));return f.open(QIODevice::WriteOnly)&&f.write(data)==data.size();};
    auto wait=[&](auto condition,int milliseconds=30000){QElapsedTimer t;t.start();while(!condition()&&t.elapsed()<milliseconds)QTest::qWait(20);return condition();};
    auto settle=[&](Engine &e,int milliseconds=30000){return wait([&]{return e.ready&&!e.busy()&&e.inputContext().isEmpty();},milliseconds)&&(QTest::qWait(120),e.ready&&!e.busy());};
    auto typed=[&](Engine &e,const QString &cmd,int milliseconds=30000){return e.submit(cmd)&&settle(e,milliseconds);};
    // This long, isolated generator check must not autosave the active cube.
    auto autosave=shell.findChild<QCheckBox *>("checkpointAutosaveEnabled");
    check(autosave!=nullptr,"production autosave control exists");if(autosave)autosave->setChecked(false);
    check(!shell.autosaveEnabled,"active cube autosave disabled for isolated check");
    check(settle(active),"active real engine ready");
    check(wait([&]{return active.haveState&&active.haveGeometry;})&&settle(active),"active cube startup display settled");
    check(shell.isVisible()&&shell.windowHandle()&&shell.windowHandle()->isExposed()&&shell.frameGeometry().right()<0,"real Qt window exposed off desktop");
    check(shell.viewport->isValid(),"hardware GPU context");
    log<<"renderer "<<shell.viewport->renderer<<"\nGL "<<shell.viewport->version<<'\n';log.flush();
    // Element pages are read-query payloads, not model changes. Protocol
    // records also include these reads; command history is the Shell's list.
    auto modelState=[&]{auto values=active.stateValues;values.remove("element_page");return values;};
    auto history=[&]{QJsonArray rows;for(const auto &r:shell.historyRecords)rows.append(QJsonObject{{"command",r.command},{"origin",r.origin},{"outcome",r.outcome}});return rows;};
    const auto originalState=modelState();const auto originalHistory=history();
    const auto originalGeneration=active.stateGeneration,originalRevision=active.stateRevision;
    save("active-before-state.json",QJsonDocument(originalState).toJson());save("active-before-history.json",QJsonDocument(originalHistory).toJson());
    Engine probe(nullptr);probe.options={"-p1","-x"};probe.launch(active.executablePath(),QFileInfo("fe/cube.fe").absoluteFilePath(),active.workingDirectory());
    check(settle(probe),"independent real engine ready at p1");
    auto load=[&](const QString &file){return typed(probe,"load "+Actions::quoteString(out.filePath(file)));};
    auto generateFile=[&](const FluidDesign &d,const QString &file,bool close=false){const auto study=generate(d,{close});check(study.errors.isEmpty(),file+": generation "+study.errors.join("; "));check(save(file,emitDatafile(study)),file+": saved");save(file+".evfd",d.serialize());log<<file<<": initial facets "<<study.model.facets.size()<<" refinements "<<d.study.refinements<<" iterations "<<d.study.iterations<<" convergence tolerance "<<d.study.tolerance<<" limit 2000\n";log.flush();return study;};
    auto number=[](const QJsonValue &v){return v.isString()?v.toString().toDouble():v.toDouble(NAN);};
    auto energy=[&](){return number(probe.stateValues["total_energy"]);};
    auto body=[&](){const auto bodies=probe.stateValues["bodies"].toArray();return bodies.isEmpty()?QJsonObject{}:bodies.at(0).toObject();};
    auto gravity=[&](){double total=0;for(const auto &v:probe.stateValues["quantities"].toArray()){auto q=v.toObject();if(q["name"].toString().startsWith("gravity_")){log<<"quantity "<<q["name"].toString()<<" value "<<q["value"].toString()<<'\n';total+=number(q["value"]);}}return total;};
    auto compare=[&](double a,double b,double tolerance,const QString &what){const double relative=std::fabs(a-b)/qMax(qMax(std::fabs(a),std::fabs(b)),1e-30);log<<what<<" a "<<QString::number(a,'g',17)<<" b "<<QString::number(b,'g',17)<<" relative "<<QString::number(relative,'g',17)<<" tolerance "<<QString::number(tolerance,'g',17)<<'\n';check(std::isfinite(relative)&&relative<=tolerance,what);};
    for(int direction=0;direction<2;++direction)for(double theta:{30,90,140}) {
        auto d=sessileDesign(theta);d.features[0].origin.z="0.37";d.features[1].origin.z="0.37";
        // D-257: a runtime design parameter keeps the D-144 general form, whose
        // gx/gy/gz, tension and Bond edits below must stay live.
        d.parameters.append({Authoring::newAuthorId(),"fm1_live","1",true});
        if(direction)d.gravity.direction={"0.3","0.2","-0.93"};
        const QString prefix=QString("plane-%1-%2").arg(direction).arg(theta);
        generateFile(d,prefix+"-open.fe");generateFile(d,prefix+"-closed.fe",true);
        const bool openLoaded=load(prefix+"-open.fe")&&typed(probe,"recalc");
        check(openLoaded,prefix+": open static load");
        if(!openLoaded){save("static-engine-stdout.txt",probe.stdoutBytes);save("static-engine-stderr.txt",probe.stderrBytes);probe.stop();return 1;}
        const double e=energy(),v=number(body()["volume"]),g=gravity();
        save(prefix+"-open-state.json",QJsonDocument(probe.stateValues).toJson());
        const bool closedLoaded=load(prefix+"-closed.fe")&&typed(probe,"recalc");
        check(closedLoaded,prefix+": closed static load");
        if(!closedLoaded){save("static-engine-stdout.txt",probe.stdoutBytes);save("static-engine-stderr.txt",probe.stderrBytes);probe.stop();return 1;}
        save(prefix+"-closed-state.json",QJsonDocument(probe.stateValues).toJson());
        compare(e,energy(),1e-9,prefix+": energy integral self-check");
        compare(v,number(body()["volume"]),1e-9,prefix+": volume integral self-check");
        compare(g,gravity(),1e-9,prefix+": complete body gravity integral self-check");
    }
    save("static-engine-stdout.txt",probe.stdoutBytes);save("static-engine-stderr.txt",probe.stderrBytes);
    check(load("plane-0-30-open.fe"),"runtime parameter fixture loads");
    const Vec3 tilted=unit({0.3,0.2,-0.93});
    const QString edits="theta_Water_Plate := 140; gx := "+QString::number(tilted.x,'g',17)+"; gy := "+QString::number(tilted.y,'g',17)+"; gz := "+QString::number(tilted.z,'g',17)+"; recalc";
    check(typed(probe,edits),"runtime contact angle and gravity direction edit");const double editedEnergy=energy(),editedGravity=gravity();
    check(load("plane-1-140-open.fe")&&typed(probe,"recalc"),"independent generated parameter reference loads");
    compare(editedEnergy,energy(),1e-9,"runtime parameter energy equals regenerated model");
    compare(editedGravity,gravity(),1e-9,"runtime gravity equals regenerated model");
    const double referenceEnergy=energy(),referenceGravity=gravity();
    check(typed(probe,"tension_Water := 1.4; bond_Water := 2; recalc"),"runtime tension and Bond edit");
    compare(energy(),1.4*(referenceEnergy-referenceGravity)+2*referenceGravity,1e-9,"runtime tension and Bond scale complete energy");
    // Never run physics to hide a failed static sign check.
    if(!passed){probe.stop();return 1;}
    auto reportHeight=[&](){const QString marker="FM1_HEIGHT ";const auto start=probe.stdoutBytes.size();
        if(!typed(probe,"printf \"FM1_HEIGHT %.17g\\n\", max(vertex,z)"))return double(NAN);
        wait([&]{return probe.stdoutBytes.mid(start).contains(marker.toUtf8());});const auto text=QString::fromUtf8(probe.stdoutBytes.mid(start));const auto match=QRegularExpression("FM1_HEIGHT ([-+0-9.eE]+)").match(text);return match.hasMatch()?match.captured(1).toDouble():NAN;};
    auto replay=[&](const QString &file,double expected){
        const QString script="fluid_solve\nprintf \"FM1_ENERGY %.17g\\n\", total_energy\nq\nq\n";
        save(file+".cmd",script.toUtf8());QProcess cli;cli.setWorkingDirectory(active.workingDirectory());
        cli.start(QFileInfo("bin/evolver.exe").absoluteFilePath(),{"-p1","-x","-f",out.filePath(file+".cmd"),out.filePath(file)});
        const bool started=cli.waitForStarted(5000);const bool finished=started&&wait([&]{return cli.state()==QProcess::NotRunning;},600000);
        if(started&&!finished){cli.kill();cli.waitForFinished(5000);}
        const auto stdoutData=cli.readAllStandardOutput(),stderrData=cli.readAllStandardError();save(file+"-cli-stdout.txt",stdoutData);save(file+"-cli-stderr.txt",stderrData);
        check(finished&&cli.exitCode()==0&&!stderrData.contains("ERROR"),file+": CLI replay exits");
        const auto match=QRegularExpression("FM1_ENERGY ([-+0-9.eE]+)").match(QString::fromUtf8(stdoutData));compare(match.hasMatch()?match.captured(1).toDouble():NAN,expected,1e-12,file+": CLI replay energy");
    };
    for(double theta:{90,60}) {
        auto d=sessileDesign(theta,false);const auto analytic=sphericalCap(1,theta);const QString file=QString("sessile-%1.fe").arg(theta);
        // Start from a geometric cap of the prescribed volume. Equilibrium
        // still comes exclusively from the engine's generated solve program.
        d.features[1].kind=FeatureKind::SphericalCap;d.features[1].dims={{"radius",QString::number(analytic.R,'g',17)},{"contact_angle",QString::number(theta)}};
        d.mesh.targetLength="0.2";const auto study=generateFile(d,file);
        const bool solved=load(file)&&typed(probe,"fluid_solve",600000);check(solved,file+": generated solve completes");
        if(!solved){save("engine-stdout.txt",probe.stdoutBytes);save("engine-stderr.txt",probe.stderrBytes);probe.stop();return 1;}
        compare(energy()+study.energyConstant,analytic.energy,0.005,file+": spherical cap energy");
        compare(number(body()["pressure"]),analytic.pressure,0.005,file+": spherical cap pressure");
        compare(reportHeight(),analytic.height,0.005,file+": spherical cap height");
        save(file+"-state.json",QJsonDocument(probe.stateValues).toJson());replay(file,energy());
    }
    for(double G:{5,-2}) {
        auto d=sessileDesign(90);const auto base=generate(d);const double side=std::sqrt(std::fabs(G))*base.scales.L0*1000;
        const QString dim=QString::number(side,'g',17);d.features[1].dims={{"width",dim},{"depth",dim},{"height",dim}};d.mesh.targetLength=QString::number(side/4,'g',17);
        // The generated cube begins with 360 facets; one study refinement
        // already exceeds the reference's final 388-facet resolution.
        d.study.refinements=1;
        if(G<0)d.gravity.direction={"0","0","1"};
        const QString file=QString("mound-%1.fe").arg(G);const auto study=generateFile(d,file);
        const bool solved=load(file)&&typed(probe,"fluid_solve",600000);check(solved,file+": generated solve completes");
        if(!solved){save("engine-stdout.txt",probe.stdoutBytes);save("engine-stderr.txt",probe.stderrBytes);probe.stop();return 1;}
        const double generated=energy();
        save(file+"-state.json",QJsonDocument(probe.stateValues).toJson());replay(file,generated);
        check(typed(probe,"load "+Actions::quoteString(QFileInfo("fe/mound.fe").absoluteFilePath())),file+": reference mound loads");
        const QString converge=Actions::preview(*Actions::find("evolve.converge"),{{"tolerance",d.study.tolerance},{"limit","2000"}},nullptr);
        const QString commands="angle := 90; G "+QString::number(G)+"; re; g 5; r; g 5; r; g 5; "+converge;
        save(file+"-reference.cmd",commands.toUtf8());check(typed(probe,commands,600000),file+": reference mound converges");
        compare(generated/std::fabs(G),energy(),0.005,file+": mound energy comparison");
        save(file+"-reference-state.json",QJsonDocument(probe.stateValues).toJson());
        Q_UNUSED(study);
    }
    save("active-after-state.json",QJsonDocument(modelState()).toJson());save("active-after-history.json",QJsonDocument(history()).toJson());
    check(modelState()==originalState&&history()==originalHistory&&active.stateGeneration==originalGeneration&&active.stateRevision==originalRevision,"active cube model and command history unchanged");
    save("engine-stdout.txt",probe.stdoutBytes);save("engine-stderr.txt",probe.stderrBytes);probe.stop();
    check(passed,"fluid-core gate");return passed?0:1;
}
