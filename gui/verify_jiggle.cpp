// 21aj: production perturbation forms versus an independent engine and CLI.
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
int verifyJiggle(Shell &shell,Engine &active,const QString &executable,const QString &directory)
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
    check(settle(second) && typed(second,"autodisplay on"),"independent engine at identical thread count");
    shell.evolutionDock->show(); shell.evolutionDock->raise(); QTest::qWait(100);
    QStringList script{"autodisplay on"};
    // These are engine reports, including all coordinates and fixed flags;
    // equality is on the printed decimal bytes, with no client arithmetic.
    const QString report="{ printf \"energy %.17g\\n\", total_energy; foreach vertex vv do printf \"%d %d %.17g %.17g %.17g\\n\", vv.id, vv.fixed, vv.x, vv.y, vv.z }";
    auto compare=[&](const QString &name) {
        const QString a=out.filePath(name+"-gui.txt"), b=out.filePath(name+"-typed.txt"), c=out.filePath(name+"-cli.txt");
        check(typed(active,report+" >>> "+Actions::quoteString(a)) && typed(second,report+" >>> "+Actions::quoteString(b)),name+": engine reports complete");
        const auto bytes=read(a);
        check(!bytes.isEmpty() && bytes==read(b),name+": energy and all coordinates equal digit for digit");
        check(active.stateValues.value("total_energy")==second.stateValues.value("total_energy") &&
              active.stateValues.value("bodies")==second.stateValues.value("bodies") &&
              active.stateValues.value("counts")==second.stateValues.value("counts"),name+": published energy, volumes/residuals and topology identical");
        script << report+" >>> "+Actions::quoteString(c);
        save(name+"-state.json",QJsonDocument(active.stateValues).toJson());
    };
    QStringList reports;
    auto both=[&](const QString &text) {
        script<<text; return typed(active,text) && typed(second,text);
    };
    auto formRun=[&](const QString &id,const QMap<QString,QString> &values) {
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
        check(form->command()==spec->commandTemplate && form->findChild<QLabel *>("commandPreview")->text().contains("Prompt replies in order"),id+": exact command and ordered reply preview");
        QTest::mouseClick(form->findChild<QPushButton *>("runButton"),Qt::LeftButton);
        if(!settle(active)) return false;
        script<<spec->commandTemplate;
        if(!second.submit(spec->commandTemplate)) return false;
        QList<QPair<QString,QString>> replies;
        if(id=="evolve.jiggle_once") replies={{"Enter temperature",values.value("temperature")}};
        else {
            replies={{"Enter wave vector",values.value("wave")}};
            if(values.value("wave")=="r") replies.append({"Enter wave vector",values.value("seed")});
            replies.append({"Enter phase",values.value("phase")});
            replies.append({"Enter amplitude",values.value("amplitude")});
        }
        for(const auto &reply : replies) {
            script<<reply.second;
            if(!wait([&] { return !second.inputContext().isEmpty(); }) || !second.promptFor().contains(reply.first) || !second.submit(reply.second)) return false;
        }
        return settle(second) && shell.promptPlan.isEmpty();
    };
    for(const auto &model : {QString("cube"),QString("mound")}) {
        if(model=="mound") check(both("load "+Actions::quoteString(root.filePath("fe/mound.fe"))),"both engines load mound");
        check(both("random_seed := 12345"),model+": reproducible RNG seed");
        auto sample=[&](const QString &suffix) { const auto name=model+"-"+suffix; compare(name); reports<<name; };
        sample("before");
        check(formRun("evolve.jiggle_once",{{"temperature","0.001*2"}}),model+": one-shot jiggle and typed prompt finish"); sample("j");
        check(both("g"),model+": evolution after one-shot jiggle"); sample("j-evolved");
        check(formRun("evolve.longj",{{"wave","1 0 0"},{"phase","0.25"},{"amplitude","0.002 0 0"}}),model+": explicit long jiggle and typed prompts finish"); sample("longj");
        check(both("g"),model+": refresh and evolve after long jiggle"); sample("longj-evolved");
        check(formRun("evolve.longj",{{"wave","r"},{"seed","2468"},{"phase","r"},{"amplitude","r"}}),model+": random long jiggle including repeated seed prompt");
        check(both("g"),model+": evolve after random jiggle"); sample("random");
        check(formRun("evolve.jiggle_once",{{"temperature",""}}),model+": blank temperature keeps engine default");
        check(formRun("evolve.longj",{{"wave",""},{"phase",""},{"amplitude",""}}),model+": blank long jiggle defaults");
        check(both("g"),model+": evolve after default replies"); sample("defaults");
        // Also retain the already implemented per-iteration setting in parity.
        check(shell.runAction("evolve.jiggle",{{"state","on"}},"Jiggle gate") && settle(active) && typed(second,"jiggle on"),model+": per-iteration control matches typed toggle");
        script<<"jiggle on";
        check(both("g") && both("jiggle off"),model+": one perturbed iteration then off"); sample("per-iteration");
    }
    script<<"q"<<"q";
    save("replay.cmd",script.join('\n').toUtf8()+"\n");
    QProcess cli; cli.setWorkingDirectory(root.absolutePath());
    cli.start(root.filePath("bin/evolver.exe"),{"-p1",root.filePath("fe/cube.fe")});
    check(cli.waitForStarted(5000),"fresh CLI starts at p1");
    cli.write(script.join('\n').toUtf8()+"\n"); cli.closeWriteChannel();
    const bool ended=wait([&] { return cli.state()==QProcess::NotRunning; });
    if(!ended) { cli.kill(); cli.waitForFinished(5000); }
    const auto cliErrors=cli.readAllStandardError();
    save("cli-stdout.txt",cli.readAllStandardOutput()); save("cli-stderr.txt",cliErrors);
    check(ended && cli.exitCode()==0 && !cliErrors.contains("ERROR"),"fresh CLI replay exits successfully");
    for(const auto &name : reports) check(!read(out.filePath(name+"-gui.txt")).isEmpty() && read(out.filePath(name+"-cli.txt"))==read(out.filePath(name+"-gui.txt")),name+": CLI energy and coordinates equal control report exactly");
    const auto before=active.stateValues;
    check(!shell.runAction("evolve.longj",{{"wave","1 0"},{"phase","0"},{"amplitude","0 0 0"}},"Invalid jiggle") && shell.promptPlan.isEmpty(),"wrong vector dimension refused before dispatch");
    for(const auto &bad : {QString("nan"),QString("1; g"),QString("1\nq"),QString("1e999")}) {
        QString error;
        check(Actions::preview(*Actions::find("evolve.longj"),{{"wave",bad},{"phase","0"},{"amplitude","0 0 0"}},&error).isEmpty(),"invalid vector reply refused: "+bad);
    }
    check(before==active.stateValues,"validation sends no command and changes no published state");
    // Exercise recovery while a pending jiggle plan exists, without letting a
    // reply leak into a later unrelated command.
    shell.promptPlan={{"Enter wave vector","1 0 0",false}}; shell.promptPlanName="Recovery probe";
    check(typed(active,"print missing_21aj_name") && shell.promptPlan.isEmpty(),"recoverable error abandons unanswered plan at main boundary");
    check(typed(active,"print 1"),"session remains usable after recovery");
    check(active.submit("quit") && wait([&] { return active.stateName=="NO_MODEL"; }) && !shell.findChild<QPushButton *>("solverControl_evolve.longj")->isEnabled(),"NO_MODEL disables perturbation controls");
    // NO_MODEL is published before command_finished/input_needed. Wait for
    // the file-name prompt before submitting a reply to that prompt.
    check(wait([&] { return !active.inputContext().isEmpty(); }) &&
          typed(active,root.filePath("fe/cube.fe")),"model reopens after jiggle session");
    shell.grab().save(out.filePath("window.png"));
    save("stdout.txt",active.stdoutBytes); save("stderr.txt",active.stderrBytes);
    save("typed-stdout.txt",second.stdoutBytes); save("typed-stderr.txt",second.stderrBytes);
    second.stop(); QTest::qWait(200);
    log<<"checks "<<count<<"\nRESULT "<<(passed?"PASS":"FAIL")<<'\n';
    return passed?0:1;
}
