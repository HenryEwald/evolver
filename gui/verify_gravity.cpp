// 21aj1: production gravity forms versus an independent engine and CLI.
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
int verifyGravity(Shell &shell,Engine &active,const QString &executable,const QString &directory)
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
    // The report also measures flag/constant semantics and every coordinate;
    // no client arithmetic rounds any engine-owned number.
    const QString report="{ printf \"energy %.17g gravity %d constant %.17g\\n\", total_energy, gravity, gravity_constant; foreach vertex vv do printf \"%d %d %.17g %.17g %.17g\\n\", vv.id, vv.fixed, vv.x, vv.y, vv.z }";
    auto compare=[&](const QString &name) {
        const QString a=out.filePath(name+"-gui.txt"), b=out.filePath(name+"-typed.txt"), c=out.filePath(name+"-cli.txt");
        check(typed(active,report+" >>> "+Actions::quoteString(a)) && typed(second,report+" >>> "+Actions::quoteString(b)),name+": engine reports complete");
        const auto bytes=read(a);
        check(!bytes.isEmpty() && bytes==read(b),name+": energy, flag, constant and coordinates equal digit for digit");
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
        if(id=="evolve.gravity_prompt")
            check(form->findChild<QLabel *>("commandPreview")->text().contains("Prompt replies in order"),id+": ordered reply preview");
        QTest::mouseClick(form->findChild<QPushButton *>("runButton"),Qt::LeftButton);
        if(!settle(active)) return false;
        const auto typedCommand=reference.isEmpty()?command:reference;
        script<<typedCommand;
        if(!second.submit(typedCommand)) return false;
        if(id=="evolve.gravity_prompt") {
            script<<values.value("value");
            if(!wait([&] { return !second.inputContext().isEmpty(); }) ||
               !second.promptFor().contains("Enter new constant (0 for OFF)") || !second.submit(values.value("value"))) return false;
        }
        return settle(second) && shell.promptPlan.isEmpty();
    };
    for(const auto &model : {QString("cube"),QString("mound")}) {
        if(model=="mound") check(both("load "+Actions::quoteString(root.filePath("fe/mound.fe"))),"both engines load mound");
        // Cube's default body has no density; give it density so gravity is
        // actually energetic in both fixtures, rather than proving a no-op.
        check(both("set body density 1"),model+": identical nonzero body density");
        auto sample=[&](const QString &suffix) { return compare(model+"-"+suffix); };
        check(formRun("evolve.gravity",{{"value","0.5*2"}},"{ gravity_constant := 0.5*2; recalc }","G 0.5*2"),model+": constant expression control equals typed G value");
        const auto on=sample("constant");
        check(on.split('\n').first().trimmed().endsWith("gravity 1 constant 1"),model+": nonzero constant enables gravity");
        check(formRun("evolve.gravity_toggle",{{"state","off"}},"gravity off"),model+": explicit off control");
        const auto off=sample("off");
        check(off.split('\n').first().trimmed().endsWith("gravity 0 constant 1") && off.split('\n').first().trimmed()!=on.split('\n').first().trimmed(),model+": off keeps constant and changes energy");
        check(formRun("evolve.gravity_toggle",{{"state","on"}},"gravity on"),model+": explicit on control"); sample("on");
        check(both("g 3"),model+": fixed evolution under gravity"); sample("evolved");
        check(formRun("evolve.gravity_prompt",{{"value","-0.25*2"}},"'G'"),model+": built-in G negative expression prompt");
        check(sample("negative").split('\n').first().trimmed().endsWith("gravity 1 constant -0.5"),model+": negative constant enables gravity");
        check(both("g 3"),model+": evolve with negative gravity"); sample("negative-evolved");
        check(formRun("evolve.gravity_prompt",{{"value","0"}},"'G'"),model+": G zero control");
        check(sample("zero").split('\n').first().trimmed().endsWith("gravity 0 constant 0"),model+": zero disables gravity");
        check(formRun("evolve.gravity_toggle",{{"state","on"}},"gravity on"),model+": on with stored zero");
        check(sample("zero-on").split('\n').first().trimmed().endsWith("gravity 1 constant 0"),model+": explicit on keeps zero constant");
        check(formRun("evolve.gravity_prompt",{{"value",""}},"'G'"),model+": blank G reply keeps flag and constant");
        check(sample("blank").split('\n').first().trimmed().endsWith("gravity 1 constant 0"),model+": blank preserves zero constant and enabled flag");
        const auto beforeAssignment=active.stateValues.value("total_energy");
        check(formRun("evolve.gravity_assign",{{"value","0.75"}},"gravity_constant := 0.75","G 0.75"),model+": direct variable assignment equals typed G value");
        // 2.70a requests recalculation when assigning the gravity constant.
        check(active.stateValues.value("total_energy")!=beforeAssignment,model+": direct assignment recalculates energy");
        check(sample("assigned").split('\n').first().trimmed().endsWith("gravity 1 constant 0.75"),model+": assignment updates constant and flag");
        check(both("g 3"),model+": evolution uses assigned gravity"); sample("assigned-evolved");
        check(formRun("evolve.gravity",{{"value","0"}},"{ gravity_constant := 0; recalc }","G 0"),model+": constant setter zero equals typed G zero");
        check(sample("set-zero").split('\n').first().trimmed().endsWith("gravity 0 constant 0"),model+": setter zero disables gravity");
    }
    // A redefined bare G cannot redirect either built-in control.
    check(both("G :::= { print 2101 }"),"both engines redefine G");
    check(Actions::redefinedLetters(active.stateValues).contains("G") && Actions::redefinedLetters(second.stateValues).contains("G"),"G redefinition actually published in both engines");
    check(formRun("evolve.gravity_prompt",{{"value","0.125"}},"'G'"),"prompt control bypasses redefined G");
    compare("redefined-prompt");
    check(formRun("evolve.gravity",{{"value","0.25"}},"{ gravity_constant := 0.25; recalc }"),"constant control bypasses redefined G");
    compare("redefined-constant");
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
    for(const auto &bad : {QString("1; g"),QString("1\nq"),QString(91,'1')})
        check(!shell.runAction("evolve.gravity_prompt",{{"value",bad}},"Invalid gravity") && shell.promptPlan.isEmpty(),"invalid reply refused before dispatch: "+bad);
    check(before==active.stateValues,"validation sends nothing and changes no published state");
    check(shell.runAction("evolve.gravity_prompt",{{"value","missing_21aj1_name"}},"Recovery probe") && settle(active) && shell.promptPlan.isEmpty(),"recoverable expression error clears prompt plan");
    check(typed(active,"print 1"),"engine usable after prompt expression error");
    const auto revision=active.stateRevision;
    shell.renderSolver(); shell.renderSolver(); QTest::qWait(160);
    check(active.stateRevision==revision,"panel refresh sends no commands");
    check(active.submit("quit") && wait([&] { return active.stateName=="NO_MODEL"; }),"close reaches NO_MODEL");
    for(const auto &id : {"evolve.gravity","evolve.gravity_toggle","evolve.gravity_prompt","evolve.gravity_assign"})
        check(!shell.findChild<QPushButton *>("solverControl_"+QString(id))->isEnabled() && !shell.runAction(id,Actions::defaults(*Actions::find(id)),"No model"),QString(id)+": NO_MODEL refused");
    check(typed(active,root.filePath("fe/simplex3.fe")),"load simplex capability fixture");
    for(const auto &id : {"evolve.gravity","evolve.gravity_toggle","evolve.gravity_prompt","evolve.gravity_assign"})
        check(!Actions::availability(*Actions::find(id),active.stateValues,true).usable() && !shell.findChild<QPushButton *>("solverControl_"+QString(id))->isEnabled(),QString(id)+": simplex unavailable by published capability");
    check(typed(active,"load "+Actions::quoteString(root.filePath("fe/cube.fe"))),"model reopens after gravity session");
    shell.grab().save(out.filePath("window.png"));
    save("stdout.txt",active.stdoutBytes); save("stderr.txt",active.stderrBytes);
    save("typed-stdout.txt",second.stdoutBytes); save("typed-stderr.txt",second.stderrBytes);
    second.stop(); QTest::qWait(200);
    log<<"checks "<<count<<"\nRESULT "<<(passed?"PASS":"FAIL")<<'\n';
    return passed?0:1;
}
