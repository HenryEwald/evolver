// 21ap1: explicit reports through the real interpreter and confirmed selection.
#include "actions.h"
#include "engine.h"
#include "shell.h"
#include "viewport.h"
#include <QAction>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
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
int verifyEnergyForce(Shell &shell,Engine &active,const QString &executable,const QString &directory)
{
    QDir().mkpath(directory); const QDir out(QFileInfo(directory).absoluteFilePath());
    QFile checks(out.filePath("checks.txt"));
    if(!checks.open(QIODevice::WriteOnly|QIODevice::Text)) return 2;
    QTextStream log(&checks); bool passed=true; int count=0;
    auto check=[&](bool ok,const QString &name) { ++count; log<<(ok?"PASS ":"FAIL ")<<name<<'\n'; log.flush(); passed &= ok; };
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
            (QTest::qWait(150),e.ready && !e.busy());
    };
    auto typed=[&](Engine &e,const QString &text) { return e.submit(text) && settle(e); };
    check(settle(active),"real engine ready");
    check(shell.vertexInspectionDirectory.isValid(),"private inspection directory available: "+shell.vertexInspectionDirectory.errorString());
    check(shell.isVisible() && shell.windowHandle()->isExposed(),"real Qt window exposed off desktop");
    check(shell.viewport->isValid(),"real GPU context");
    log<<"renderer "<<shell.viewport->renderer<<"\nGL "<<shell.viewport->version<<'\n';
    const QDir root(active.workingDirectory()); const auto cube=root.filePath("fe/cube.fe");
    Engine second(nullptr); second.options=active.options; second.launch(executable,cube,root.absolutePath());
    check(settle(second),"independent p1 engine ready");
    QStringList script,reports;
    auto both=[&](const QString &text) { script<<text; return typed(active,text) && typed(second,text); };
    const QStringList ids={"analysis.information","analysis.force_dump","analysis.mean_curvature","analysis.vertexnormal"};
    for(const auto &id : ids) {
        const auto spec=Actions::find(id);
        check(spec && shell.findChild<QAction *>("action_"+id),id+": registry action exists");
        const QUrl manual(Actions::manualUrl(*spec,Actions::documentationRoot()));
        check(read(manual.toLocalFile()).contains(("name=\""+manual.fragment()+"\"").toUtf8()),id+": local manual anchor exists");
    }
    auto information=[&](const QString &name) {
        auto form=shell.openActionForm("analysis.information");
        check(form->command()=="'i'",name+": built-in i preview");
        const auto start=active.stdoutBytes.size();
        QTest::mouseClick(form->findChild<QPushButton *>("runButton"),Qt::LeftButton);
        check(settle(active),name+": information control finishes");
        const auto result=active.stdoutBytes.mid(start); save(name+"-gui.txt",result);
        const auto next=active.stdoutBytes.size();
        check(typed(active,"'i'"),name+": typed i finishes in same engine");
        const auto repeated=active.stdoutBytes.mid(next); save(name+"-typed.txt",repeated);
        check(result==repeated,name+": identical information text in same engine");
        check(result.contains("Total energy:") && result.contains("Total area:"),name+": energy and area reported");
        script<<"'i'"<<"'i'";
    };
    auto forces=[&](const QString &name) {
        const auto path=out.filePath(name+".txt");
        auto form=shell.openActionForm("analysis.force_dump");
        form->setValue("path",name=="initial-forces"?root.relativeFilePath(path):path); form->refresh();
        check(form->command()=="'E'" && form->findChild<QLabel *>("commandPreview")->text().contains(path),name+": E preview and raw filename reply visible");
        QTest::mouseClick(form->findChild<QPushButton *>("runButton"),Qt::LeftButton);
        check(settle(active) && !read(path).isEmpty(),name+": control completes ordinary filename prompt");
        const auto report=read(path); save(name+"-gui.txt",report);
        check(report.contains("f:") && report.contains("|f|"),name+": force components and magnitude present");
        auto dump=[&](Engine &e) {
            return e.submit("'E'") && wait([&] { return e.promptFor().contains("Enter name of dump file:"); }) && typed(e,path);
        };
        check(dump(active) && read(path)==report,name+": identical force bytes with typed E in same engine");
        check(dump(second) && read(path)==report,name+": identical force bytes in independent p1 engine");
        script<<"'E'"<<path; reports<<name;
    };
    auto select=[&](int ordinal) {
        check(shell.requestElementPage(ElementKey::Vertex,0) && wait([&] {
            return shell.browsePage.value("type").toString()=="vertex" && !shell.browsePage.value("elements").toArray().isEmpty();
        }),"vertex browser page available");
        QJsonObject entry;
        for(const auto &value : shell.browsePage.value("elements").toArray())
            if(value.toObject().value("ordinal").toString().toInt()==ordinal) entry=value.toObject();
        shell.selectElement(ElementKey::Vertex,entry.value("id").toString().toULongLong(),-1,"Energy gate");
        check(wait([&] { return shell.selection.isSet() && !shell.selectionStale; }),"vertex identity confirmed by engine");
    };
    auto inspect=[&](const QString &attribute,const QString &name) {
        check(wait([&] { return !shell.selectionStale; }),name+": confirmed selection at current revision");
        auto button=shell.findChild<QPushButton *>("inspect_"+attribute);
        check(button && button->isEnabled(),name+": inspector control enabled");
        // This control may be below the scroll viewport on a four-dimensional
        // model. Activate the real button without relying on its screen position.
        if(button) button->click();
        auto form=dynamic_cast<ActionForm *>(shell.findChild<QDialog *>("actionForm_analysis."+attribute));
        if(!form) { check(false,name+": inspector opens guided form"); return; }
        const auto expression="print "+shell.selection.reference()+"."+attribute;
        const auto command=form->command();
        check(command.startsWith(expression+" >>> "),name+": confirmed vertex and exact redirect preview");
        check(form->findChild<QLabel *>("commandPreview")->text().contains(command),name+": complete command visible");
        QTest::mouseClick(form->findChild<QPushButton *>("runButton"),Qt::LeftButton);
        check(settle(active) && wait([&] { return !shell.selectionStale; }),name+": explicit inspector read completes");
        const auto label=shell.findChild<QLabel *>("selection_"+attribute);
        const auto text=label?QString(label->text()).remove('\n'):QString();
        check(!text.isEmpty() && text!="Read explicitly",name+": printed value visible in inspector");
        if(label) for(auto parent=label->parentWidget();parent;parent=parent->parentWidget())
            if(auto scroll=qobject_cast<QScrollArea *>(parent)) { scroll->ensureWidgetVisible(label); break; }
        shell.grab().save(out.filePath(name+"-window.png"));
        save(name+"-gui.txt",text.toUtf8());
        const auto path=out.filePath(name+".txt");
        check(typed(active,expression+" >>> "+Actions::quoteString(path)) &&
              QString::fromUtf8(read(path)).trimmed()==text,name+": inspector equals typed print in SAME engine to printed digits");
        check(typed(second,expression+" >>> "+Actions::quoteString(path)) &&
              QString::fromUtf8(read(path)).trimmed()==text,name+": inspector equals independent p1 engine");
        script<<expression+" >>> "+Actions::quoteString(path); reports<<name;
        check(wait([&] { return !shell.selectionStale; }) &&
              shell.findChild<QLabel *>("selection_"+attribute)->text()=="Read explicitly",name+": intervening revision clears displayed result");
    };
    check(both("load "+Actions::quoteString(cube)),"cube loaded identically");
    const auto energy=active.stateValues.value("total_energy"),counts=active.stateValues.value("counts");
    information("initial-info"); forces("initial-forces"); select(1);
    inspect("mean_curvature","initial-curvature"); inspect("vertexnormal","initial-normal");
    check(active.stateValues.value("total_energy")==energy && active.stateValues.value("counts")==counts,"inspection preserves initial energy and topology");
    // Capture refusal at the next interpreter revision, and forged identity.
    auto stale=shell.openActionForm("analysis.vertexnormal");
    if(!stale) { check(false,"inspection form available"); return 1; }
    const auto values=stale->values();
    check(both("g 5"),"evolve both p1 engines");
    check(!stale->findChild<QPushButton *>("runButton")->isEnabled() && stale->command().isEmpty(),"open inspection form explains and disables a stale capture");
    stale->close();
    check(!shell.runAction("analysis.vertexnormal",values,"Stale gate"),"stale captured vertex refused");
    auto forged=values; forged["operand.identity"]="forged";
    check(!shell.runAction("analysis.vertexnormal",forged,"Forged gate"),"forged captured vertex refused");
    information("evolved-info"); forces("evolved-forces"); select(1);
    inspect("mean_curvature","evolved-curvature"); inspect("vertexnormal","evolved-normal");
    // Constrained vertices and periodic geometry use the interpreter's own projection.
    check(both("load "+Actions::quoteString(root.filePath("fe/mound.fe"))),"mound loaded identically");
    select(1); inspect("mean_curvature","mound-curvature"); inspect("vertexnormal","mound-normal");
    check(both("load "+Actions::quoteString(root.filePath("fe/twointor.fe"))),"torus loaded identically");
    select(1); inspect("mean_curvature","torus-curvature"); inspect("vertexnormal","torus-normal");
    check(both("load "+Actions::quoteString(root.filePath("fe/simplex3.fe"))),"simplex loaded identically");
    const auto capability=Actions::availability(*Actions::find("analysis.mean_curvature"),active.stateValues,true);
    check(!capability.usable() && capability.explanation.contains("simplex"),"published simplex curvature restriction explained");
    const auto forceCapability=Actions::availability(*Actions::find("analysis.force_dump"),active.stateValues,true);
    check(!forceCapability.usable() && forceCapability.explanation.contains("dimensions"),"published four-dimensional E restriction explained");
    const auto four=out.filePath("four-dimensional-force.txt");
    check(active.submit("'E'") && wait([&] { return active.promptFor().contains("Enter name of dump file:"); }) &&
          typed(active,four) && !read(four).contains("f:") && !read(four).isEmpty(),"typed four-dimensional E produces no force components");
    select(1); inspect("vertexnormal","simplex-normal");
    check(both("load "+Actions::quoteString(cube)) && both("check"),"cube reloaded and consistency checked");
    const auto consistency=out.filePath("consistency.txt");
    check(typed(active,"print check_count >>> "+Actions::quoteString(consistency)) && read(consistency).trimmed()=="0","zero consistency count");
    const auto errors=active.stderrBytes.size();
    check(typed(active,"energy") && active.stderrBytes.mid(errors).contains("3988"),"energy is a keyword, not a standalone command (ERROR 3988)");
    const auto errors2=active.stderrBytes.size();
    check(typed(active,"print energy") && active.stderrBytes.mid(errors2).contains("2385"),"energy is not a standalone numeric expression (ERROR 2385)");
    // A model-provided normal can fail recoverably. This runs as a command,
    // never inside a safe-boundary state publisher.
    const auto bad=out.filePath("zero-normal.fe");
    save("zero-normal.fe",QByteArray("HESSIAN_SPECIAL_NORMAL_VECTOR\nc1: 0\nc2: 0\nc3: 0\n")+read(cube));
    check(typed(active,"load "+Actions::quoteString(bad)) && typed(active,"hessian_special_normal on"),"zero special-normal model loaded");
    select(1);
    auto failure=shell.openActionForm("analysis.vertexnormal");
    const auto errorStart=active.stderrBytes.size();
    QTest::mouseClick(failure->findChild<QPushButton *>("runButton"),Qt::LeftButton);
    check(settle(active) && active.stderrBytes.mid(errorStart).contains("2212"),"zero special normal recovers through ordinary ERROR 2212");
    check(shell.vertexInspectionPendingPath.isEmpty() && shell.vertexInspectionResult.isEmpty(),"failed inspector report retires pending file and result");
    const auto restored=active.stdoutBytes.size();
    check(typed(active,"print 7") && active.stdoutBytes.mid(restored).contains("7"),"stdout redirection restored after recoverable inspector error");
    check(typed(active,"load "+Actions::quoteString(cube)),"engine remains usable after failed inspection");
    const auto force=Actions::find("analysis.force_dump"); QString problem;
    check(Actions::preview(*force,{{"path",out.filePath("bad\nreply.txt")}},&problem).isEmpty(),"multiline E filename refused before sending");
    check(Actions::preview(*force,{{"path",QString(400,'a')}},&problem).isEmpty(),"overlong E filename refused before sending");
    script<<"q"<<"q";
    QProcess cli; cli.setWorkingDirectory(root.absolutePath()); cli.start(root.filePath("bin/evolver.exe"),{"-p1",cube});
    check(cli.waitForStarted(5000),"fresh p1 CLI starts"); cli.write(script.join('\n').toUtf8()+"\n"); cli.closeWriteChannel();
    const bool ended=wait([&] { return cli.state()==QProcess::NotRunning; });
    if(!ended) { cli.kill(); cli.waitForFinished(5000); }
    save("cli-input.cmd",script.join('\n').toUtf8()+"\n"); save("cli-stdout.txt",cli.readAllStandardOutput());
    const auto cliErrors=cli.readAllStandardError(); save("cli-stderr.txt",cliErrors);
    check(ended && cli.exitCode()==0 && !cliErrors.contains("ERROR"),"fresh CLI replay completes without engine errors");
    for(const auto &name : reports) {
        const auto bytes=read(out.filePath(name+".txt"));
        check(bytes.trimmed()==read(out.filePath(name+"-gui.txt")).trimmed(),name+": exact fresh CLI parity");
    }
    shell.grab().save(out.filePath("window.png"));
    check(active.submit("quit") && wait([&] { return active.stateName=="NO_MODEL"; }),"close reaches NO_MODEL");
    for(const auto &id : ids) check(!shell.runAction(id,Actions::defaults(*Actions::find(id)),"No model"),id+": NO_MODEL refusal");
    save("stdout.txt",active.stdoutBytes); save("stderr.txt",active.stderrBytes);
    second.stop(); QTest::qWait(200);
    log<<"checks "<<count<<"\nRESULT "<<(passed?"PASS":"FAIL")<<'\n'; return passed?0:1;
}
