// 21as: curvature controls versus an independent engine and fresh CLI.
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
int verifyCurvatureSettings(Shell &shell,Engine &active,const QString &executable,const QString &directory)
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
    auto wait=[&](auto condition) {
        QElapsedTimer t; t.start();
        while(!condition() && t.elapsed()<30000) QTest::qWait(20);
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
    shell.analysisDock->show(); shell.analysisDock->raise(); QTest::qWait(100);
    QStringList script, reports;
    const QString report="{ printf \"energy %.17g scale %.17g area_norm %d\\n\", total_energy, scale, area_normalization; foreach vertex vv do printf \"%d %.17g %.17g %.17g\\n\", vv.id, vv.x, vv.y, vv.z }";
    auto both=[&](const QString &text) { script<<text; return typed(active,text) && typed(second,text); };
    const QStringList words={"boundary_curvature","normal_curvature","mean_curvature_integral","sqgauss","conf_edge","kusner","effective_area"};
    auto formRun=[&](const QString &word,const QString &state) {
        const auto *spec=Actions::find("curvature."+word);
        auto button=shell.findChild<QPushButton *>("curvatureControl_"+word);
        const QUrl url(Actions::manualUrl(*spec,Actions::documentationRoot()));
        check(button && button->isVisible() && button->isEnabled() && read(url.toLocalFile()).contains(("name=\""+url.fragment()+"\"").toUtf8()),word+": applicable control with reachable manual");
        if(!button || !button->isEnabled()) return false;
        if(auto scroll=shell.analysisDock->findChild<QScrollArea *>()) scroll->ensureWidgetVisible(button);
        QTest::mouseClick(button,Qt::LeftButton); QTest::qWait(40);
        ActionForm *form=nullptr;
        for(auto child:shell.children()) if(child->objectName()=="actionForm_curvature."+word)
            if(auto found=dynamic_cast<ActionForm *>(child)) form=found;
        check(form && form->isVisible(),word+": production form opens");
        if(!form) return false;
        form->setValue("state",state);
        const QString command=word+" "+state;
        check(form->command()==command,word+": exact preview");
        QTest::mouseClick(form->findChild<QPushButton *>("runButton"),Qt::LeftButton);
        script<<command;
        return settle(active) && typed(second,command);
    };
    auto compare=[&](const QString &name) {
        check(active.stateValues.value("curvature_settings")==second.stateValues.value("curvature_settings"),name+": all owner flags and applicability equal");
        check(active.stateValues.value("total_energy")==second.stateValues.value("total_energy") && active.stateValues.value("bodies")==second.stateValues.value("bodies"),name+": energy and constraint residuals exact");
        check(typed(active,report+" >>> "+Actions::quoteString(out.filePath(name+"-gui.txt"))) && typed(second,report+" >>> "+Actions::quoteString(out.filePath(name+"-typed.txt"))),name+": reports read");
        check(!read(out.filePath(name+"-gui.txt")).isEmpty() && read(out.filePath(name+"-gui.txt"))==read(out.filePath(name+"-typed.txt")),name+": coordinates and energy equal all printed digits");
        script<<report+" >>> "+Actions::quoteString(out.filePath(name+"-cli.txt")); reports<<name;
        save(name+"-state.json",QJsonDocument(active.stateValues).toJson());
    };
    for(const auto &word:words) for(const auto &state:QStringList{"on","off"}) {
        const QString declaration=word=="mean_curvature_integral"?"squared_curvature: 0.01\nmean_curvature_integral: 0.01":word=="sqgauss"?"squared_gaussian_curvature: 0.001":"squared_curvature: 0.01";
        const QString model=out.filePath(word+"-"+state+".fe");
        check(save(word+"-"+state+".fe",declaration.toUtf8()+"\n"+read(root.filePath("fe/cube.fe"))),word+": real curvature sample saved");
        check(both("load "+Actions::quoteString(model)),word+": identical models loaded");
        check(both("autodisplay off") && both("optimize off") && both("set scale 0.000001"),word+": identical small fixed scale");
        if(state=="off") check(both(word+" on"),word+": start enabled before off control");
        check(formRun(word,state),word+" "+state+": control and typed complete");
        check(active.stateValues.value("curvature_settings").toObject().value(word).toBool()==(state=="on"),word+": owner flag matches requested state");
        check(shell.findChild<QLabel *>("curvatureState_"+word)->text()==state,word+": dock displays published state");
        compare(word+"-"+state+"-before");
        check(both("g 5"),word+" "+state+": real evolution five iterations");
        compare(word+"-"+state+"-g5");
        check(both("check"),word+": consistency check");
        const auto path=out.filePath(word+"-"+state+"-check.txt");
        check(typed(active,"print check_count >>> "+Actions::quoteString(path)) && read(path).trimmed()=="0",word+": zero consistency count");
    }
    check(save("boundary-mound.fe",QByteArray("squared_curvature: 0.01\n")+read(root.filePath("fe/mound.fe"))),"constrained curvature fixture");
    for(const auto &state:QStringList{"on","off"}) {
        check(both("load "+Actions::quoteString(out.filePath("boundary-mound.fe"))) && both("autodisplay off") && both("optimize off") && both("set scale 0.000001"),"constrained boundary fixture loaded");
        check(formRun("boundary_curvature",state) && both("g 5"),"constrained boundary "+state+" evolution");
        compare("boundary-mound-"+state);
    }
    check(both("load "+Actions::quoteString(out.filePath("effective_area-on.fe"))),"restore square sample");
    check(formRun("kusner","on") && formRun("conf_edge","on"),"edge formula mutual reset");
    check(!active.stateValues.value("curvature_settings").toObject().value("kusner").toBool(),"conf_edge clears kusner in published state");
    check(formRun("kusner","off"),"off also clears other edge formula");
    check(!active.stateValues.value("curvature_settings").toObject().value("conf_edge").toBool(),"kusner off clears conf_edge");
    check(formRun("effective_area","on") && formRun("effective_area","off"),"effective area on/off");
    check(active.stateValues.value("solver").toObject().value("area_normalization").toBool(),"effective_area off retains area normalization");
    compare("side-effects");
    check(both("showq"),"publish real curvature surface for visual evidence");
    shell.analysisDock->raise();
    if(auto scroll=shell.analysisDock->findChild<QScrollArea *>())
        scroll->ensureWidgetVisible(shell.findChild<QPushButton *>("curvatureControl_boundary_curvature"));
    QTest::qWait(200);
    check(shell.grab().save(out.filePath("curvature-window.png")),"curvature controls screenshot saved");
    const auto revision=active.stateRevision;
    shell.renderAnalysis(); shell.renderAnalysis(); QTest::qWait(150);
    check(active.stateRevision==revision,"refresh inert");
    check(!shell.runAction("curvature.div_normal_curvature",{{"state","on"}},"Unsupported force"),"missing force refused before dispatch");
    const auto caps=active.stateValues.value("capabilities").toObject();
    check(!caps.value("curvature_div_normal_curvature").toBool() && caps.value("curvature_div_normal_curvature_reason").toString().contains("1646"),"engine publishes accurate missing force reason");
    check(both("load "+Actions::quoteString(root.filePath("fe/cube.fe"))),"noncurvature sample loaded");
    for(const auto &word:words) {
        check(!shell.findChild<QPushButton *>("curvatureControl_"+word)->isVisible() && !shell.runAction("curvature."+word,{{"state","on"}},"Irrelevant"),word+": irrelevant model hides and refuses control");
    }
    check(both("load "+Actions::quoteString(out.filePath("effective_area-on.fe"))) && both("convert_to_quantities"),"named quantity conversion");
    check(!shell.findChild<QPushButton *>("curvatureControl_effective_area")->isVisible(),"named method settings do not expose legacy curvature controls");
    check(formRun("boundary_curvature","on") && both("g 5"),"named sq_mean_curvature method uses boundary switch");
    compare("named-boundary");
    check(both("load "+Actions::quoteString(root.filePath("fe/simplex3.fe"))),"unsupported representation sample");
    check(!Actions::availability(*Actions::find("curvature.normal_curvature"),active.stateValues,true).usable(),"simplex capability refuses curvature");
    // A direct engine diagnostic demonstrates why div_normal cannot close a g5 gate.
    check(typed(active,"load "+Actions::quoteString(out.filePath("effective_area-on.fe"))),"legacy sample for unsupported-force diagnostic");
    const auto errorsBefore=active.stderrBytes.size();
    check(typed(active,"div_normal_curvature on") && typed(active,"g 5") && active.stderrBytes.mid(errorsBefore).contains("1646"),"real engine reports unimplemented div_normal force");
    check(typed(active,"div_normal_curvature off") && typed(active,"g 5"),"engine recovers after unsupported force");
    check(!second.stderrBytes.contains("ERROR"),"independent parity commands accepted without errors");
    script<<"q"<<"q";
    check(save("replay.cmd",script.join('\n').toUtf8()+"\n"),"CLI replay saved");
    QProcess cli; cli.setWorkingDirectory(root.absolutePath());
    cli.start(root.filePath("bin/evolver.exe"),{"-p1",root.filePath("fe/cube.fe")});
    check(cli.waitForStarted(5000),"fresh CLI at identical p1");
    cli.write(script.join('\n').toUtf8()+"\n"); cli.closeWriteChannel();
    const bool ended=wait([&] { return cli.state()==QProcess::NotRunning; });
    if(!ended) { cli.kill(); cli.waitForFinished(5000); }
    const auto errors=cli.readAllStandardError();
    save("cli-stdout.txt",cli.readAllStandardOutput()); save("cli-stderr.txt",errors);
    check(ended && cli.exitCode()==0 && !errors.contains("ERROR"),"fresh CLI replay successful");
    for(const auto &name : reports) check(!read(out.filePath(name+"-gui.txt")).isEmpty() && read(out.filePath(name+"-gui.txt"))==read(out.filePath(name+"-cli.txt")),name+": CLI parity digit for digit");
    check(active.submit("quit") && wait([&] { return active.stateName=="NO_MODEL"; }),"NO_MODEL reached");
    check(!active.stateValues.contains("curvature_settings"),"NO_MODEL has no invented curvature flags");
    check(typed(active,root.filePath("fe/cube.fe")),"reopen usable");
    shell.grab().save(out.filePath("window.png"));
    save("stdout.txt",active.stdoutBytes); save("stderr.txt",active.stderrBytes);
    save("typed-stdout.txt",second.stdoutBytes); save("typed-stderr.txt",second.stderrBytes);
    second.stop(); QTest::qWait(200);
    log<<"checks "<<count<<"\nRESULT "<<(passed?"PASS":"FAIL")<<'\n';
    return passed?0:1;
}
