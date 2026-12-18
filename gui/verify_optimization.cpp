// 21aj2: production optimization forms versus an independent engine and CLI.
#include "actions.h"
#include "commandhistory.h"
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
int verifyOptimization(Shell &shell,Engine &active,const QString &executable,const QString &directory)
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
    shell.evolutionDock->show(); shell.evolutionDock->raise(); QTest::qWait(100);
    QStringList script, reports;
    // Reports include scale settings and every coordinate;
    // no client arithmetic rounds any engine-owned number.
    const QString report="{ printf \"energy %.17g scale %.17g bound %.17g\\n\", total_energy, scale, scale_limit; foreach vertex vv do printf \"%d %d %.17g %.17g %.17g\\n\", vv.id, vv.fixed, vv.x, vv.y, vv.z }";
    auto compare=[&](const QString &name) {
        const QString a=out.filePath(name+"-gui.txt"), b=out.filePath(name+"-typed.txt"), c=out.filePath(name+"-cli.txt");
        check(typed(active,report+" >>> "+Actions::quoteString(a)) && typed(second,report+" >>> "+Actions::quoteString(b)),name+": engine reports complete");
        const auto bytes=read(a);
        check(!bytes.isEmpty() && bytes==read(b),name+": energy, scale, bound and coordinates equal digit for digit");
        check(active.stateValues.value("total_energy")==second.stateValues.value("total_energy") &&
              active.stateValues.value("bodies")==second.stateValues.value("bodies") &&
              active.stateValues.value("counts")==second.stateValues.value("counts"),name+": published energy, volumes/residuals and topology identical");
        script << report+" >>> "+Actions::quoteString(c); reports<<name;
        check(save(name+"-state.json",QJsonDocument(active.stateValues).toJson()),name+": published state saved");
        return bytes;
    };
    auto both=[&](const QString &text) {
        script<<text; return typed(active,text) && typed(second,text);
    };
    auto formRun=[&](const QString &id,const QMap<QString,QString> &values,const QString &command,const QString &reference=QString()) {
        auto button=shell.findChild<QPushButton *>("solverControl_"+id);
        const auto *spec=Actions::find(id);
        const QUrl url(Actions::manualUrl(*spec,Actions::documentationRoot()));
        check(button && button->isEnabled() && read(url.toLocalFile()).contains(("name=\""+url.fragment()+"\"").toUtf8()),id+": named control and reachable manual");
        if(!button) return false;
        if(auto scroll=shell.evolutionDock->findChild<QScrollArea *>()) scroll->ensureWidgetVisible(button);
        QTest::mouseClick(button,Qt::LeftButton); QTest::qWait(40);
        ActionForm *form=nullptr;
        for(auto child : shell.children()) if(child->objectName()=="actionForm_"+id)
            if(auto found=dynamic_cast<ActionForm *>(child)) form=found;
        check(form && form->isVisible(),id+": production form opens");
        if(!form) return false;
        for(auto i=values.begin();i!=values.end();++i) form->setValue(i.key(),i.value());
        check(form->command()==command,id+": exact command preview");
        QTest::mouseClick(form->findChild<QPushButton *>("runButton"),Qt::LeftButton);
        if(id=="evolve.pause") {
            check(wait([&] { return !active.inputContext().isEmpty(); }) && active.promptFor().contains("Paused; hit RETURN"),"pause exposes real input prompt");
            const auto revision=active.stateRevision;
            QTest::qWait(150);
            check(active.stateRevision==revision && !active.inputContext().isEmpty(),"pause waits for an explicit user reply");
            const int opening=shell.lastAppliedRow;
            const auto rows=shell.historyRecords.size();
            const auto target=shell.currentPrompt();
            if(!shell.dispatchAnswer("", "Pause reply",target)) return false;
            const auto answer=shell.historyRecords.value(shell.lastAppliedRow);
            check(shell.historyRecords.size()==rows+1 && answer.command.isEmpty() &&
                  answer.kind==CommandHistory::Kind::Reply && answer.group==opening &&
                  answer.prompt==target.id && answer.execution==target.execution,
                  "blank pause answer joins the opening command once");
        }
        if(!settle(active)) return false;
        const auto typedCommand=reference.isEmpty()?command:reference;
        script<<typedCommand;
        if(!second.submit(typedCommand)) return false;
        if(id=="evolve.pause") {
            script<<"";
            if(!wait([&] { return !second.inputContext().isEmpty(); }) || !second.submit("")) return false;
        }
        return settle(second) && shell.promptPlan.isEmpty();
    };
    for(const auto &model : {QString("cube"),QString("mound")}) {
        check(both("load "+Actions::quoteString(root.filePath("fe/"+model+".fe"))),model+": load identical fixtures");
        auto sample=[&](const QString &suffix) { return compare(model+"-"+suffix); };
        check(formRun("evolve.optimize",{{"bound","0.25*2"}},"optimize 0.25*2","optimise 0.25*2"),model+": optimize control and optimise alias"); sample("bound");
        check(both("g 3"),model+": establish gradient direction"); sample("gradient");
        const auto scale=active.stateValues.value("solver").toObject().value("scale");
        check(formRun("evolve.move",{{"step","0.001*2"}},"move 0.001*2"),model+": positive move expression"); sample("move");
        check(active.stateValues.value("solver").toObject().value("scale")==scale,model+": move preserves scale");
        check(formRun("evolve.move",{{"step","-0.001"}},"move -0.001"),model+": negative move"); sample("negative-move");
        check(both("autorecalc off"),model+": disable automatic recalculation");
        const auto stale=active.stateValues.value("total_energy");
        check(both("set vertex x x*1.01"),model+": coordinate edit leaves stale energy");
        check(active.stateValues.value("total_energy")==stale,model+": stale energy measured");
        check(formRun("evolve.recalc",{},"recalc"),model+": explicit recalc"); sample("recalc");
        check(active.stateValues.value("total_energy")!=stale,model+": explicit recalc refreshes energy");
        check(formRun("evolve.pause",{},"pause"),model+": pause then explicit continue"); sample("pause");
        check(both("set scale 0.01"),model+": small initial scale");
        const auto solver=active.stateValues.value("solver").toObject();
        check(formRun("evolve.burchard",{{"steps","3"}},"burchard 3"),model+": scale ramp"); sample("burchard");
        check(active.stateValues.value("solver").toObject().value("scale")==solver.value("scale") && active.stateValues.value("solver").toObject().value("scale_mode")==solver.value("scale_mode"),model+": ramp restores scale and mode");
        check(both("optimize off"),model+": fixed mode before ramp");
        check(formRun("evolve.burchard",{{"steps","2"}},"burchard 2"),model+": ramp in fixed mode"); sample("fixed-burchard");
        check(active.stateValues.value("solver").toObject().value("scale_mode").toString()=="fixed",model+": fixed mode restored");
        // Fix the RNG seed because Ritz uses a random starting subspace.
        check(both("random_seed := 123"),model+": identical Ritz seed");
        check(formRun("analysis.ritz",{{"shift","-1"},{"count","2"}},"ritz(-1,2)"),model+": existing Ritz registry action is the demonstrated alias"); sample("ritz");
        const auto counts=active.stateValues.value("counts");
        check(formRun("evolve.notch",{{"angle","0.1"}},"notch 0.1"),model+": notch control"); sample("notch");
        check(active.stateValues.value("counts")!=counts,model+": notch actually changes topology");
        check(both("check"),model+": engine consistency check after notching");
    }
    check(!active.stderrBytes.contains("ERROR") && !second.stderrBytes.contains("ERROR"),"all parity commands accepted without engine errors");
    script<<"q"<<"q";
    check(save("replay.cmd",script.join('\n').toUtf8()+"\n"),"CLI replay saved");
    QProcess cli; cli.setWorkingDirectory(root.absolutePath());
    cli.start(root.filePath("bin/evolver.exe"),{"-p1",root.filePath("fe/cube.fe")});
    check(cli.waitForStarted(5000),"fresh CLI starts at p1");
    cli.write(script.join('\n').toUtf8()+"\n"); cli.closeWriteChannel();
    const bool ended=wait([&] { return cli.state()==QProcess::NotRunning; });
    if(!ended) { cli.kill(); cli.waitForFinished(5000); }
    const auto cliErrors=cli.readAllStandardError();
    save("cli-stdout.txt",cli.readAllStandardOutput()); save("cli-stderr.txt",cliErrors);
    check(ended && cli.exitCode()==0 && !cliErrors.contains("ERROR"),"fresh CLI replay exits successfully");
    for(const auto &name : reports) check(!read(out.filePath(name+"-gui.txt")).isEmpty() && read(out.filePath(name+"-cli.txt"))==read(out.filePath(name+"-gui.txt")),name+": CLI report equals control digit for digit");
    const auto before=active.stateValues;
    check(!shell.runAction("evolve.burchard",{{"steps","46341"}},"Overflow probe") && !shell.runAction("evolve.move",{{"step","1; g"}},"Injection probe"),"invalid arguments refused before dispatch");
    check(before==active.stateValues,"validation changes no state");
    check(shell.runAction("evolve.notch",{{"angle","0"}},"Recovery probe") && settle(active),"nonpositive angle recovers through engine validation");
    check(typed(active,"print 1"),"engine usable after recoverable error");
    const auto revision=active.stateRevision;
    shell.renderSolver(); shell.renderSolver(); QTest::qWait(160);
    check(active.stateRevision==revision,"panel refresh sends no commands, including recalc");
    check(shell.dispatch("{ pause; print 2102 }","Pause script") &&
          wait([&] { return !active.inputContext().isEmpty(); }),"script pause waits");
    const auto stdoutSize=active.stdoutBytes.size();
    check(shell.dispatchAnswer("b","Break paused script",shell.currentPrompt()) && settle(active) && !active.stdoutBytes.mid(stdoutSize).contains("2102"),"b breaks the paused script");
    check(active.submit("quit") && wait([&] { return active.stateName=="NO_MODEL"; }),"close reaches NO_MODEL");
    for(const auto &id : {"evolve.optimize","analysis.ritz","evolve.move","evolve.recalc","evolve.pause","evolve.notch","evolve.burchard"})
        check(!shell.findChild<QPushButton *>("solverControl_"+QString(id))->isEnabled() && !shell.runAction(id,Actions::defaults(*Actions::find(id)),"No model"),QString(id)+": NO_MODEL refused");
    check(typed(active,root.filePath("fe/simplex3.fe")),"load simplex fixture");
    check(!Actions::availability(*Actions::find("evolve.notch"),active.stateValues,true).usable() && !shell.findChild<QPushButton *>("solverControl_evolve.notch")->isEnabled(),"notch unavailable on simplex by published capability");
    check(typed(active,"load "+Actions::quoteString(root.filePath("fe/cube.fe"))),"model reopens after motion session");
    shell.grab().save(out.filePath("window.png"));
    save("stdout.txt",active.stdoutBytes); save("stderr.txt",active.stderrBytes);
    save("typed-stdout.txt",second.stdoutBytes); save("typed-stderr.txt",second.stderrBytes);
    second.stop(); QTest::qWait(200);
    log<<"checks "<<count<<"\nRESULT "<<(passed?"PASS":"FAIL")<<'\n';
    return passed?0:1;
}
