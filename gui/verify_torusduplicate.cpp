// 21al: guided torus period reply versus typed input and a fresh CLI.
#include "actions.h"
#include "engine.h"
#include "shell.h"
#include "viewport.h"
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QLabel>
#include <QProcess>
#include <QPushButton>
#include <QTextStream>
#include <QUrl>
#include <QWindow>
#include <QtTest/QTest>

namespace {
QByteArray read(const QString &path) {
    QFile f(path); return f.open(QIODevice::ReadOnly)?f.readAll():QByteArray();
}
}
int verifyTorusDuplicate(Shell &shell,Engine &active,const QString &executable,const QString &directory)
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
    check(settle(second),"independent engine ready at identical thread count");
    const auto *spec=Actions::find("mesh.torus_duplicate");
    const QUrl manual(Actions::manualUrl(*spec,Actions::documentationRoot()));
    check(read(manual.toLocalFile()).contains(("name=\""+manual.fragment()+"\"").toUtf8()),"local manual anchor exists");
    check(!shell.runAction(spec->id,{{"period","1"}},"Non torus"),"non-torus model refuses duplication");
    QStringList script,reports;
    auto both=[&](const QString &text) { script<<text; return typed(active,text) && typed(second,text); };
    const QString report="{ printf \"energy %.17g\\n\", total_energy; list vertices; list edges; list facets; list bodies }";
    auto compare=[&](const QString &name) {
        const QString a=out.filePath(name+"-gui.txt"),b=out.filePath(name+"-typed.txt");
        check(typed(active,report+" >>> "+Actions::quoteString(a)) && typed(second,report+" >>> "+Actions::quoteString(b)),name+": complete lists and energy reported");
        check(!read(a).isEmpty() && read(a)==read(b),name+": energy and all element list output match exactly");
        for(const auto &key : {"counts","total_energy","bodies","display"})
            check(active.stateValues.value(key)==second.stateValues.value(key),name+": published "+key+" equal");
        save(name+"-state.json",QJsonDocument(active.stateValues).toJson());
        script<<report+" >>> "+Actions::quoteString(out.filePath(name+"-cli.txt")); reports<<name;
    };
    for(int period=1;period<=3;++period) {
        const auto p=QString::number(period),name="period-"+p;
        check(both("load "+Actions::quoteString(root.filePath("fe/twointor.fe"))),name+": reload both torus models");
        check(both("autodisplay on"),name+": geometry enabled");
        compare(name+"-before");
        const auto before=active.stateValues.value("counts");
        const auto geometryBefore=active.geometrySnapshots;
        auto form=shell.openActionForm(spec->id); QTest::qWait(40);
        check(form && form->isVisible(),name+": production Mesh form opens");
        if(!form) { second.stop(); return 1; }
        form->setValue("period",p);
        check(form->command()=="'y'" && form->findChild<QLabel *>("commandPreview")->text().contains("Period index: "+p),name+": exact built-in command and reply preview");
        QTest::mouseClick(form->findChild<QPushButton *>("runButton"),Qt::LeftButton);
        check(settle(active) && shell.promptPlan.isEmpty(),name+": guided prompt finishes");
        script<<"'y'"<<p;
        check(second.submit("'y'") && wait([&] { return !second.inputContext().isEmpty(); }) &&
              second.promptFor().contains("Duplicate which period") && second.submit(p) && settle(second),name+": independent typed prompt finishes");
        check(active.stateValues.value("counts")!=before,name+": actual topology duplication");
        check(wait([&] { return active.geometrySnapshots>geometryBefore && shell.viewport->hasSnapshot() &&
            active.geometryGeneration==active.stateGeneration && shell.viewport->snapshot().primitiveCount()==
            Snapshot::decode(active.geometryBytes,active.geometryManifest).primitiveCount(); }),name+": duplicated surface published to viewport");
        compare(name+"-duplicated");
        const auto energyBefore=active.stateValues.value("total_energy");
        check(both("r") && both("g 2"),name+": identical refinement and evolution after duplication");
        check(active.stateValues.value("total_energy")!=energyBefore,name+": evolution changes energy after refinement");
        compare(name+"-evolved");
        check(both("check"),name+": engine connectivity check");
        const auto consistency=out.filePath(name+"-consistency.txt");
        check(typed(active,"print check_count >>> "+Actions::quoteString(consistency)) && read(consistency).trimmed()=="0",name+": consistency count zero");
        shell.grab().save(out.filePath(name+"-window.png"));
    }
    check(both("load "+Actions::quoteString(root.filePath("fe/100grain.fe"))),"load two-dimensional torus string in both engines");
    auto stringForm=shell.openActionForm(spec->id); stringForm->setValue("period","3");
    const auto stringRevision=active.stateRevision;
    check(!stringForm->findChild<QPushButton *>("runButton")->isEnabled() &&
          !shell.runAction(spec->id,{{"period","3"}},"Invalid 2D period"),"2D form and dispatcher refuse period three");
    check(active.stateRevision==stringRevision && shell.promptPlan.isEmpty(),"2D refusal sends nothing");
    stringForm->setValue("period","2");
    QTest::mouseClick(stringForm->findChild<QPushButton *>("runButton"),Qt::LeftButton);
    check(settle(active) && shell.promptPlan.isEmpty(),"2D period two guided prompt finishes");
    script<<"'y'"<<"2";
    check(second.submit("'y'") && wait([&] { return !second.inputContext().isEmpty(); }) &&
          second.promptFor().contains("Duplicate which period(1,2)") && second.submit("2") && settle(second),"2D independent prompt finishes");
    compare("string-period-2");
    check(both("check"),"2D engine connectivity check");
    const auto stringConsistency=out.filePath("string-consistency.txt");
    check(typed(active,"print check_count >>> "+Actions::quoteString(stringConsistency)) && read(stringConsistency).trimmed()=="0","2D consistency count zero");
    check(both("load "+Actions::quoteString(root.filePath("fe/twointor.fe"))),"restore 3D torus before refusal tests");
    check(!active.stderrBytes.contains("ERROR") && !second.stderrBytes.contains("ERROR"),"all parity commands accepted without errors");
    script<<"q"<<"q"; save("replay.cmd",script.join('\n').toUtf8()+"\n");
    QProcess cli; cli.setWorkingDirectory(root.absolutePath());
    cli.start(root.filePath("bin/evolver.exe"),{"-p1",root.filePath("fe/cube.fe")});
    check(cli.waitForStarted(5000),"fresh p1 CLI started");
    cli.write(script.join('\n').toUtf8()+"\n"); cli.closeWriteChannel();
    const bool ended=wait([&] { return cli.state()==QProcess::NotRunning; });
    if(!ended) { cli.kill(); cli.waitForFinished(5000); }
    const auto errors=cli.readAllStandardError();
    save("cli-stdout.txt",cli.readAllStandardOutput()); save("cli-stderr.txt",errors);
    check(ended && cli.exitCode()==0 && !errors.contains("ERROR"),"fresh CLI replay successful");
    for(const auto &name : reports) check(!read(out.filePath(name+"-gui.txt")).isEmpty() && read(out.filePath(name+"-gui.txt"))==read(out.filePath(name+"-cli.txt")),name+": fresh CLI exact parity");
    const auto revision=active.stateRevision;
    for(const auto &p : {"0","-1","4","1; g",""})
        check(!shell.runAction(spec->id,{{"period",p}},"Invalid period"),QString("invalid period refused: ")+p);
    check(active.stateRevision==revision && shell.promptPlan.isEmpty(),"invalid period sends nothing and creates no prompt plan");
    auto invalid=shell.openActionForm(spec->id); invalid->setValue("period","4");
    check(!invalid->findChild<QPushButton *>("runButton")->isEnabled(),"form disables out-of-dimension period"); invalid->close();
    auto block=shell.openActionForm(spec->id); block->setBlockMode([](const QMap<QString,QString> &) {});
    check(block->command().isEmpty() && !block->findChild<QPushButton *>("runButton")->isEnabled(),"program block refuses a prompted letter without its reply"); block->close();
    check(typed(active,"y :::= { print 12345 }"),"redefine user y");
    auto builtin=shell.openActionForm(spec->id); builtin->setValue("period","1");
    QTest::mouseClick(builtin->findChild<QPushButton *>("runButton"),Qt::LeftButton);
    check(settle(active) && active.stateValues.value("counts")!=second.stateValues.value("counts"),"built-in duplication bypasses user y definition");
    const auto countsBeforeDefinition=active.stateValues.value("counts");
    check(shell.runAction(*spec,{{"period","1"}},"Current y definition",true) && settle(active) &&
          shell.promptPlan.isEmpty() && active.stateValues.value("counts")==countsBeforeDefinition,"explicit user definition runs without duplication or leftover prompt replies");
    check(active.submit("quit") && wait([&] { return active.stateName=="NO_MODEL"; }),"close reaches NO_MODEL");
    check(!shell.runAction(spec->id,{{"period","1"}},"No model"),"NO_MODEL refuses duplication");
    check(typed(active,root.filePath("fe/cube.fe")),"reload after torus session");
    save("stdout.txt",active.stdoutBytes); save("stderr.txt",active.stderrBytes);
    save("typed-stdout.txt",second.stdoutBytes); save("typed-stderr.txt",second.stderrBytes);
    second.stop(); QTest::qWait(200);
    log<<"checks "<<count<<"\nRESULT "<<(passed?"PASS":"FAIL")<<'\n';
    return passed?0:1;
}
