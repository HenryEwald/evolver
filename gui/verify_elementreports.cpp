// 21ap: named lists and element-selector reports in the real window.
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
#include <QTextStream>
#include <QUrl>
#include <QWindow>
#include <QtTest/QTest>

namespace {
QByteArray read(const QString &path) {
    QFile f(path); return f.open(QIODevice::ReadOnly)?f.readAll():QByteArray();
}
}
int verifyElementReports(Shell &shell,Engine &active,const QString &executable,const QString &directory)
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
               (QTest::qWait(150),e.ready && !e.busy());
    };
    auto typed=[&](Engine &e,const QString &text) { return e.submit(text) && settle(e); };
    check(settle(active),"real engine ready");
    check(shell.isVisible() && shell.windowHandle()->isExposed(),"real Qt window exposed off desktop");
    check(shell.viewport->isValid(),"real GPU context");
    log<<"renderer "<<shell.viewport->renderer<<"\nGL "<<shell.viewport->version<<'\n';
    const QDir root(active.workingDirectory()); const QString cube=root.filePath("fe/cube.fe");
    Engine second(nullptr); second.options=active.options;
    second.launch(executable,cube,root.absolutePath());
    check(settle(second),"independent p1 engine ready");
    QStringList script,reports;
    auto both=[&](const QString &text) { script<<text; return typed(active,text) && typed(second,text); };
    auto run=[&](const QString &id,const QMap<QString,QString> &values,const QString &expected,const QString &name) {
        auto form=shell.openActionForm(id);
        for(auto it=values.cbegin();it!=values.cend();++it) form->setValue(it.key(),it.value());
        form->refresh();
        check(form->command()==expected,name+": exact preview "+expected);
        check(form->findChild<QLabel *>("commandPreview")->text().contains(expected),name+": preview shown");
        const auto oa=active.stdoutBytes.size(),ob=second.stdoutBytes.size();
        const auto ea=active.stderrBytes.size(),eb=second.stderrBytes.size();
        QTest::mouseClick(form->findChild<QPushButton *>("runButton"),Qt::LeftButton);
        script<<expected;
        check(settle(active) && typed(second,expected),name+": control and typed command finish");
        const auto a=active.stdoutBytes.mid(oa),b=second.stdoutBytes.mid(ob);
        check(a==b,name+": same stdout report in two engines");
        check(!active.stderrBytes.mid(ea).contains("ERROR") && !second.stderrBytes.mid(eb).contains("ERROR"),name+": no engine error");
        save(name+"-stdout-gui.txt",a); save(name+"-stdout-typed.txt",b);
        const auto same=active.stdoutBytes.size();
        check(typed(active,expected) && active.stdoutBytes.mid(same)==a,name+": typed command in the same engine prints identical text");
        script<<expected;
        // Redirect the exact report for fresh CLI parity without prompt noise.
        check(typed(active,expected+" >>> "+Actions::quoteString(out.filePath(name+"-gui.txt"))) &&
              typed(second,expected+" >>> "+Actions::quoteString(out.filePath(name+"-typed.txt"))),name+": redirect reports");
        check(read(out.filePath(name+"-gui.txt"))==read(out.filePath(name+"-typed.txt")),name+": redirected bytes equal");
        script<<expected+" >>> "+Actions::quoteString(out.filePath(name+"-cli.txt")); reports<<name;
        return a;
    };
    const QStringList ids={"analysis.element_lists","analysis.list_attributes","analysis.list_procedures","display.open","display.showq"};
    for(const auto &id : ids) {
        const auto spec=Actions::find(id);
        check(spec && shell.findChild<QAction *>("action_"+id),id+": registry action exists");
        const QUrl manual(Actions::manualUrl(*spec,Actions::documentationRoot()));
        check(!manual.fragment().isEmpty() && read(manual.toLocalFile()).contains(("name=\""+manual.fragment()+"\"").toUtf8()),id+": local manual anchor exists");
    }
    check(both("load "+Actions::quoteString(cube)) && both("autodisplay on"),"cube loaded in both engines");
    const auto counts=active.stateValues.value("counts"),energy=active.stateValues.value("total_energy");
    const auto builtins=run("analysis.list_attributes",{},"list attributes","attributes-built-in");
    check(builtins.contains("__x real[3]") && builtins.contains("__force real[3]"),"built-in coordinates (__x) and forces (__force) appear in extra attribute list");
    run("analysis.list_procedures",{},"list procedures","procedures-initial");
    check(both("define vertex attribute report_scalar real") && both("define edge attribute report_vector real[2]") &&
          both("set vertices report_scalar id/10") && both("procedure report_proc(real arg) { print arg }") &&
          both("report_command := { print 7 }"),"user attributes, procedure and command defined identically");
    const auto extras=run("analysis.list_attributes",{},"list attributes","attributes-user");
    check(extras.contains("report_scalar") && extras.contains("report_vector"),"user scalar and vector attributes are listed");
    const auto procedures=run("analysis.list_procedures",{},"list procedures","procedures-user");
    check(procedures.contains("report_proc") && procedures.contains("report_command"),"procedure and command names are listed");
    for(const auto &selector : QStringList{"vertices","edges","facets","bodies","vertices where id <= 2","edges where id < 0","facet[1]","facet[1].edges"}) {
        const QString name="elements-"+QString::number(reports.size());
        run("analysis.element_lists",{{"selector",selector}},"list "+selector,name);
    }
    check(shell.requestElementPage(ElementKey::Vertex,0) && wait([&] {
        return shell.browsePage.value("type").toString()=="vertex" &&
               !shell.browsePage.value("elements").toArray().isEmpty();
    }),"published vertex browser page available");
    const auto entry=shell.browsePage.value("elements").toArray().first().toObject();
    shell.selectElement(ElementKey::Vertex,entry.value("id").toString().toULongLong(),-1,"Element reports gate");
    check(wait([&] { return shell.selection.isSet() && !shell.selectionStale; }),"browser selection confirmed by engine");
    auto selected=shell.openActionForm("analysis.element_lists");
    auto use=selected->findChild<QPushButton *>("useSelection_selector");
    check(use && use->isEnabled(),"List elements offers Use selection for confirmed browser identity");
    if(use) QTest::mouseClick(use,Qt::LeftButton);
    const auto reference=shell.selection.reference();
    check(selected->command()=="list "+reference,"Use selection fills the exact engine reference");
    selected->close();
    run("analysis.element_lists",{{"selector",reference}},"list "+reference,"elements-selected");
    check(active.stateValues.value("counts")==counts && active.stateValues.value("total_energy")==energy,"all reports preserve initial topology and energy");
    check(both("g 5"),"evolve both engines");
    run("analysis.element_lists",{{"selector","vertices where report_scalar > 0.5"}},"list vertices where report_scalar > 0.5","elements-evolved");
    run("analysis.list_attributes",{},"list attributes","attributes-evolved");
    run("analysis.list_procedures",{},"list procedures","procedures-evolved");
    check(both("check"),"consistency checked");
    check(typed(active,"print check_count >>> "+Actions::quoteString(out.filePath("consistency.txt"))) &&
          read(out.filePath("consistency.txt")).trimmed()=="0","zero consistency count");
    // showq alias: actual snapshot publication, with no graphics prompt.
    const auto geometry=active.geometrySnapshots;
    auto form=shell.openActionForm("display.showq");
    check(form->command()=="showq","showq alias exact preview");
    QTest::mouseClick(form->findChild<QPushButton *>("runButton"),Qt::LeftButton);
    check(settle(active) && typed(second,"showq") && wait([&] { return active.geometrySnapshots>geometry; }),"showq alias publishes geometry and returns to main prompt");
    script<<"showq";
    // Bare show alias: the existing control uses the ordinary graphics reply route.
    check(both("autodisplay off"),"autodisplay off for bare show");
    form=shell.openActionForm("display.open");
    check(form->command()=="show","show alias exact preview");
    const auto shown=active.geometrySnapshots;
    QTest::mouseClick(form->findChild<QPushButton *>("runButton"),Qt::LeftButton);
    check(wait([&] { return active.inputContext()=="graphics"; }) && second.submit("show") &&
          wait([&] { return second.inputContext()=="graphics"; }),"show control and typed show enter graphics prompt");
    check(active.submit("q") && settle(active) && second.submit("q") && settle(second) &&
          wait([&] { return active.geometrySnapshots>shown; }),"show reply publishes geometry and returns to main prompt");
    script<<"show"<<"q";
    check(active.stateValues.value("counts")==counts && active.stateValues.value("total_energy")==second.stateValues.value("total_energy"),"reports and displays preserve topology and matching evolved energy");
    check(energy!=active.stateValues.value("total_energy"),"only explicit g 5 changes energy");
    shell.grab().save(out.filePath("window.png"));
    script<<"q"<<"q";
    QProcess cli; cli.setWorkingDirectory(root.absolutePath());
    cli.start(root.filePath("bin/evolver.exe"),{"-p1",cube});
    check(cli.waitForStarted(5000),"fresh p1 CLI starts");
    cli.write(script.join('\n').toUtf8()+"\n"); cli.closeWriteChannel();
    const bool ended=wait([&] { return cli.state()==QProcess::NotRunning; });
    if(!ended) { cli.kill(); cli.waitForFinished(5000); }
    save("cli-input.cmd",script.join('\n').toUtf8()+"\n");
    save("cli-stdout.txt",cli.readAllStandardOutput()); const auto errors=cli.readAllStandardError(); save("cli-stderr.txt",errors);
    check(ended && cli.exitCode()==0 && !errors.contains("ERROR"),"fresh CLI replay finishes without engine errors");
    for(const auto &name : reports) check(read(out.filePath(name+"-gui.txt"))==read(out.filePath(name+"-cli.txt")),name+": exact fresh CLI parity (empty matches included)");
    check(active.submit("quit") && wait([&] { return active.stateName=="NO_MODEL"; }),"close reaches NO_MODEL");
    for(const auto &id : ids) check(!shell.runAction(id,Actions::defaults(*Actions::find(id)),"No model"),id+": NO_MODEL refusal");
    save("stdout.txt",active.stdoutBytes); save("stderr.txt",active.stderrBytes);
    save("typed-stdout.txt",second.stdoutBytes); save("typed-stderr.txt",second.stderrBytes);
    second.stop(); QTest::qWait(200);
    log<<"checks "<<count<<"\nRESULT "<<(passed?"PASS":"FAIL")<<'\n';
    return passed?0:1;
}
