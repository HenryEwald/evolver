// 21av: numeric switches and extrapolation reports versus an independent
// engine and a fresh CLI.
#include "actions.h"
#include "engine.h"
#include "shell.h"
#include "viewport.h"
#include <QDir>
#include <QDockWidget>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QLabel>
#include <QProcess>
#include <QPushButton>
#include <QScrollArea>
#include <QTextStream>
#include <QUrl>
#include <QWindow>
#include <QtTest/QTest>

namespace {
QByteArray read(const QString &path) {
    QFile f(path); return f.open(QIODevice::ReadOnly)?f.readAll():QByteArray();
}
}
int verifyNumericSettings(Shell &shell,Engine &active,const QString &executable,const QString &directory)
{
    QDir().mkpath(directory); const QDir out(QFileInfo(directory).absoluteFilePath());
    QFile checks(out.filePath("checks.txt"));
    if(!checks.open(QIODevice::WriteOnly|QIODevice::Text)) return 2;
    QTextStream log(&checks); bool passed=true; int count=0;
    auto check=[&](bool ok,const QString &name) {
        ++count; log<<(ok?"PASS ":"FAIL ")<<name<<'\n'; log.flush(); passed &= ok;
    };
    auto save=[&](const QString &name,const QByteArray &bytes) {
        QFile f(out.filePath(name)); return f.open(QIODevice::WriteOnly) && f.write(bytes)==bytes.size();
    };
    auto wait=[&](auto condition,int limit=60000) {
        QElapsedTimer t; t.start();
        while(!condition() && t.elapsed()<limit) QTest::qWait(20);
        return condition();
    };
    auto settle=[&](Engine &e) {
        return wait([&] { return e.ready && !e.busy() && e.inputContext().isEmpty(); }) &&
               (QTest::qWait(120),e.ready && !e.busy());
    };
    auto typed=[&](Engine &e,const QString &text) { return e.submit(text) && settle(e); };
    check(settle(active),"real engine ready");
    check(shell.isVisible() && shell.windowHandle()->isExposed(),"real Qt window exposed off desktop");
    check(shell.viewport->isValid(),"real GPU context");
    log<<"renderer "<<shell.viewport->renderer<<"\nGL "<<shell.viewport->version<<'\n';
    const QDir root(active.workingDirectory());
    Engine second(nullptr); second.options=active.options;
    second.launch(executable,root.filePath("fe/cube.fe"),root.absolutePath());
    check(settle(second),"independent engine at identical thread count");
    check(active.options==second.options && active.options.contains(engineThreadOption()),"both engines run the default thread count");
    shell.evolutionDock->show(); shell.evolutionDock->raise(); QTest::qWait(100);
    QStringList script,reports,segments;
    auto reportFor=[&](Engine &e) {
        const bool plane=e.stateValues.value("space_dimension").toString()=="2";
        const bool four=e.stateValues.value("space_dimension").toString()=="4";
        return QString("{ printf \"energy %.17g\\n\", total_energy; foreach vertex vv do printf ")+
            (plane?"\"%d %.17g %.17g\\n\", vv.id, vv.x, vv.y }":
             four?"\"%d %.17g %.17g %.17g %.17g\\n\", vv.id, vv.x, vv.y, vv.z, vv.w }":
             "\"%d %.17g %.17g %.17g\\n\", vv.id, vv.x, vv.y, vv.z }");
    };
    auto both=[&](const QString &text) { script<<text; return typed(active,text) && typed(second,text); };
    auto numeric=[&](Engine &e) { return e.stateValues.value("numeric_settings").toObject(); };
    auto caps=[&](Engine &e) { return e.stateValues.value("capabilities").toObject(); };
    auto compare=[&](const QString &name) {
        check(numeric(active)==numeric(second) && active.stateValues.value("solver")==second.stateValues.value("solver") &&
              active.stateValues.value("curvature_settings")==second.stateValues.value("curvature_settings") &&
              active.stateValues.value("second_order")==second.stateValues.value("second_order"),name+": published settings equal");
        check(active.stateValues.value("total_energy")==second.stateValues.value("total_energy") &&
              active.stateValues.value("bodies")==second.stateValues.value("bodies") &&
              active.stateValues.value("counts")==second.stateValues.value("counts"),name+": energy, bodies and topology equal");
        const auto report=reportFor(active);
        check(typed(active,report+" >>> "+Actions::quoteString(out.filePath(name+"-gui.txt"))) &&
              typed(second,report+" >>> "+Actions::quoteString(out.filePath(name+"-typed.txt"))),name+": reports read");
        check(!read(out.filePath(name+"-gui.txt")).isEmpty() && read(out.filePath(name+"-gui.txt"))==read(out.filePath(name+"-typed.txt")),name+": energy and coordinates equal all printed digits");
        script<<report+" >>> "+Actions::quoteString(out.filePath(name+"-cli.txt")); reports<<name;
        save(name+"-state.json",QJsonDocument(active.stateValues).toJson());
    };
    auto manualReachable=[&](const QString &id) {
        const auto *spec=Actions::find(id);
        const QUrl url(Actions::manualUrl(*spec,Actions::documentationRoot()));
        return read(url.toLocalFile()).contains(("name=\""+url.fragment()+"\"").toUtf8());
    };
    auto button=[&](const QString &id) { return shell.findChild<QPushButton *>("solverControl_"+id); };
    // The dock control's production form and its exact preview, then the
    // same command typed in the independent engine; stdout and stderr equal.
    auto formRun=[&](const QString &name,const QString &id,const QMap<QString,QString> &values,const QString &command) {
        auto b=button(id);
        check(b && b->isVisible() && b->isEnabled() && manualReachable(id),name+": enabled dock control with reachable manual");
        if(!b || !b->isEnabled()) return false;
        if(auto scroll=shell.evolutionDock->findChild<QScrollArea *>()) scroll->ensureWidgetVisible(b);
        QTest::mouseClick(b,Qt::LeftButton); QTest::qWait(40);
        ActionForm *form=nullptr;
        for(auto child:shell.children()) if(child->objectName()=="actionForm_"+id)
            if(auto found=dynamic_cast<ActionForm *>(child); found && found->isVisible()) form=found;
        check(form!=nullptr,name+": production form opens");
        if(!form) return false;
        for(auto i=values.begin();i!=values.end();++i) form->setValue(i.key(),i.value());
        check(form->command()==command,name+": exact preview "+command);
        const auto a=active.stdoutBytes.size(),b2=second.stdoutBytes.size();
        const auto ea=active.stderrBytes.size(),eb=second.stderrBytes.size();
        QTest::mouseClick(form->findChild<QPushButton *>("runButton"),Qt::LeftButton);
        const bool ok=settle(active) && typed(second,command);
        script<<command;
        save(name+"-gui-out.txt",active.stdoutBytes.mid(a)); save(name+"-typed-out.txt",second.stdoutBytes.mid(b2));
        check(ok && active.stdoutBytes.mid(a)==second.stdoutBytes.mid(b2) && active.stderrBytes.mid(ea)==second.stderrBytes.mid(eb),name+": control and typed print identical output");
        if(!active.stdoutBytes.mid(a).trimmed().isEmpty()) segments<<name;
        return ok;
    };
    // Prints of a following run, compared byte for byte.
    auto runBoth=[&](const QString &name,const QString &command,const QString &marker) {
        const auto a=active.stdoutBytes.size(),b=second.stdoutBytes.size();
        check(both(command),name+": "+command+" in both");
        save(name+"-gui-out.txt",active.stdoutBytes.mid(a)); save(name+"-typed-out.txt",second.stdoutBytes.mid(b));
        check(active.stdoutBytes.mid(a)==second.stdoutBytes.mid(b) && (marker.isEmpty() || active.stdoutBytes.mid(a).contains(marker.toUtf8())),name+": identical printed lines"+(marker.isEmpty()?QString():" with "+marker));
        segments<<name;
    };
    const QString cube=root.filePath("fe/cube.fe");
    struct Case { QString word,model,marker; };
    for(const auto &c : QList<Case>{{"estimate",cube,"Estimated energy change"},{"post_project",cube,""},
                                    {"normal_motion",cube,""},{"old_area",root.filePath("fe/knotty.fe"),""}}) {
        check(both("load "+Actions::quoteString(c.model)) && both("autodisplay off"),c.word+": sample loaded in both");
        for(const auto &state : QStringList{"on","off"}) {
            const auto name=c.word+"-"+state;
            check(formRun(name,"numeric."+c.word,{{"state",state}},c.word+" "+state),name+": control and typed complete");
            check(numeric(active).value(c.word).toBool()==(state=="on"),name+": owner flag published");
            check(shell.findChild<QLabel *>("numericState_"+c.word)->text()==state,name+": dock shows published state");
            runBoth(name+"-g10","g 10",state=="on"?c.marker:QString());
            compare(name);
        }
    }
    // approx_curv: only off is offered; typed on then the control.
    check(both("load "+Actions::quoteString(cube)) && both("autodisplay off"),"approx_curv sample");
    check(button("numeric.approx_curv") && !button("numeric.approx_curv")->isEnabled() &&
          button("numeric.approx_curv")->toolTip().contains("crashes"),"approx_curv off control disabled while off, with reason");
    check(both("approx_curv on") && numeric(active).value("approx_curv").toBool(),"typed approx_curv on published in both");
    check(formRun("approx-curv-off","numeric.approx_curv",{},"approx_curv off"),"approx_curv off control and typed");
    check(!numeric(active).value("approx_curv").toBool() && numeric(active)==numeric(second),"approx_curv off published in both");
    compare("approx-curv-off");
    // Extrapolation over three refinement levels; e is the same report.
    check(both("g 5") && both("r") && both("g 5") && both("r") && both("g 5"),"three refinement levels in both");
    check(formRun("extrapolate","analysis.extrapolate",{},"extrapolate"),"extrapolate control and typed");
    check(read(out.filePath("extrapolate-gui-out.txt")).contains("extrapolation:"),"extrapolate prints the extrapolation");
    {
        const auto b=second.stdoutBytes.size();
        check(typed(second,"e") && second.stdoutBytes.mid(b)==read(out.filePath("extrapolate-gui-out.txt")),"single letter e prints the same report");
        script<<"e";
        check(Actions::find("analysis.extrapolate")->letterTemplate=="e" && manualReachable("analysis.extrapolate"),"e is the extrapolate alias with its manual");
    }
    compare("extrapolate");
    // Aliases of demonstrated controls.
    check(shell.runAction("evolve.check_increase",{{"state","on"}},"Alias") && settle(active) && typed(second,"check_increase on") &&
          active.stateValues.value("solver").toObject().value("check_increase").toBool() &&
          active.stateValues.value("solver")==second.stateValues.value("solver"),"check_increase alias: evolve.check_increase equals typed");
    script<<"check_increase on";
    runBoth("check-increase-g10","g 10",""); compare("check-increase");
    check(shell.runAction("evolve.check_increase",{{"state","off"}},"Alias") && settle(active) && typed(second,"check_increase off"),"check_increase off");
    script<<"check_increase off";
    check(save("sqcurve-cube.fe",QByteArray("squared_curvature: 0.01\n")+read(cube)),"squared curvature fixture");
    check(both("load "+Actions::quoteString(out.filePath("sqcurve-cube.fe"))) && both("autodisplay off"),"effective_area sample");
    check(shell.runAction("curvature.effective_area",{{"state","on"}},"Alias") && settle(active) && typed(second,"effective_area on") &&
          active.stateValues.value("curvature_settings").toObject().value("effective_area").toBool() &&
          active.stateValues.value("curvature_settings")==second.stateValues.value("curvature_settings"),"effective_area alias: curvature.effective_area equals typed");
    script<<"effective_area on";
    runBoth("effective-area-g10","g 10",""); compare("effective-area");
    check(both("metric_conversion on") && shell.runAction("hessian.metric_convert",{},"Alias") && settle(active) &&
          typed(second,"metric_conversion off") && !active.stateValues.value("second_order").toObject().value("metric_convert").toBool() &&
          active.stateValues.value("second_order")==second.stateValues.value("second_order"),"metric_conversion alias: hessian.metric_convert equals typed off");
    script<<"metric_conversion off";
    // stability_test is unavailable; utest applies to the simplex model.
    check(button("analysis.stability_test") && !button("analysis.stability_test")->isEnabled() &&
          button("analysis.stability_test")->toolTip().contains("crashes") && manualReachable("analysis.stability_test"),"stability_test disabled with published reason");
    check(!shell.runAction("analysis.stability_test",{},"Unavailable"),"stability_test refused before dispatch");
    check(button("analysis.utest") && !button("analysis.utest")->isEnabled() && !caps(active).value("utest").toBool(),"utest refused outside the simplex model");
    check(both("load "+Actions::quoteString(root.filePath("fe/simplex3.fe"))) && both("autodisplay off"),"simplex sample");
    check(formRun("utest","analysis.utest",{},"utest"),"utest control and typed");
    compare("utest");
    // Throwaway CLIs demonstrate the measured crashes.
    for(const auto &probe : QList<std::pair<QString,std::pair<QString,QByteArray>>>{
            {"approx-curv-crash",{"fe/cube.fe","approx_curv on\ng 1\nprint 12345\nq\nq\n"}},
            {"stability-test-crash",{"fe/cube.fe","fix vertex[1]; stability_test\nprint 12345\nq\nq\n"}}}) {
        QProcess crash; crash.setWorkingDirectory(root.absolutePath());
        crash.start(root.filePath("bin/evolver.exe"),{"-p1",root.filePath(probe.second.first)});
        check(crash.waitForStarted(5000),probe.first+": throwaway CLI starts");
        crash.write(probe.second.second); crash.closeWriteChannel();
        const bool done=wait([&] { return crash.state()==QProcess::NotRunning; },30000);
        if(!done) { crash.kill(); crash.waitForFinished(5000); }
        const auto shown=crash.readAllStandardOutput();
        save(probe.first+"-cli.txt",shown);
        check(done && (crash.exitStatus()==QProcess::CrashExit || crash.exitCode()!=0) && !shown.contains("12345"),probe.first+": the engine terminates abnormally before the next command");
    }
    check(both("load "+Actions::quoteString(cube)),"cube for screenshot");
    const auto revision=active.stateRevision;
    shell.renderSolver(); shell.renderSolver(); QTest::qWait(150);
    check(active.stateRevision==revision,"refresh inert");
    check(both("showq"),"publish real surface for visual evidence");
    shell.evolutionDock->raise();
    if(auto scroll=shell.evolutionDock->findChild<QScrollArea *>()) scroll->ensureWidgetVisible(button("analysis.utest"));
    QTest::qWait(200);
    check(shell.grab().save(out.filePath("numeric-settings-window.png")),"numeric controls screenshot saved");
    check(!second.hasExited(),"independent engine survived every command");

    script<<"q"<<"q";
    check(save("replay.cmd",script.join('\n').toUtf8()+"\n"),"CLI replay saved");
    QProcess cli; cli.setWorkingDirectory(root.absolutePath());
    cli.start(root.filePath("bin/evolver.exe"),{"-p1",cube});
    check(cli.waitForStarted(5000),"fresh CLI at identical p1");
    cli.write(script.join('\n').toUtf8()+"\n"); cli.closeWriteChannel();
    const bool ended=wait([&] { return cli.state()==QProcess::NotRunning; },180000);
    if(!ended) { cli.kill(); cli.waitForFinished(5000); }
    const auto cliOut=cli.readAllStandardOutput();
    save("cli-stdout.txt",cliOut); save("cli-stderr.txt",cli.readAllStandardError());
    check(ended && cli.exitCode()==0,"fresh CLI replay successful");
    for(const auto &name : reports) check(!read(out.filePath(name+"-gui.txt")).isEmpty() && read(out.filePath(name+"-gui.txt"))==read(out.filePath(name+"-cli.txt")),name+": CLI parity digit for digit");
    for(const auto &name : segments) {
        bool all=true; int lines=0;
        for(const auto &line : read(out.filePath(name+"-gui-out.txt")).split('\n')) {
            const auto t=line.trimmed();
            if(t.isEmpty()) continue;
            ++lines; all &= cliOut.contains(t);
        }
        check(all,name+": every printed line ("+QString::number(lines)+") also printed by fresh CLI");
    }
    check(active.submit("quit") && wait([&] { return active.stateName=="NO_MODEL"; }),"NO_MODEL reached");
    check(!active.stateValues.contains("numeric_settings"),"NO_MODEL has no invented numeric settings");
    check(typed(active,cube),"reopen usable");
    shell.grab().save(out.filePath("window.png"));
    save("stdout.txt",active.stdoutBytes); save("stderr.txt",active.stderrBytes);
    save("typed-stdout.txt",second.stdoutBytes); save("typed-stderr.txt",second.stderrBytes);
    second.stop(); QTest::qWait(200);
    log<<"checks "<<count<<"\nRESULT "<<(passed?"PASS":"FAIL")<<'\n';
    return passed?0:1;
}
