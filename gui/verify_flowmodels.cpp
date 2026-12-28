// 21au: flow model controls versus an independent engine and a fresh CLI.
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
struct FlowCase { QString word,model; QStringList setup,run; QString reply,coefficient,expected; };
}
int verifyFlowModels(Shell &shell,Engine &active,const QString &executable,const QString &directory)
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
    // The no-switch baselines run in a third engine. Since D-175 (72aa15a) the
    // threaded quantity Hessian's hash table keeps its size across load, so
    // an extra hessian_seek in the parity engine changes the summation order
    // of later Hessians in the last printed digit. The GUI engine, the typed
    // parity engine and the fresh CLI must therefore share one command history.
    Engine baselineEngine(nullptr);
    baselineEngine.options=active.options;
    baselineEngine.launch(executable,root.filePath("fe/cube.fe"),root.absolutePath());
    check(settle(baselineEngine),"baseline engine at identical thread count");
    shell.evolutionDock->show(); shell.evolutionDock->raise(); QTest::qWait(100);
    QStringList script,reports;
    const QString report="{ printf \"energy %.17g\\n\", total_energy; foreach vertex vv do printf \"%d %.17g %.17g %.17g\\n\", vv.id, vv.x, vv.y, vv.z }";
    auto both=[&](const QString &text) { script<<text; return typed(active,text) && typed(second,text); };
    auto flow=[&](Engine &e) { return e.stateValues.value("flow_settings").toObject(); };
    auto caps=[&](Engine &e) { return e.stateValues.value("capabilities").toObject(); };
    auto compare=[&](const QString &name) {
        check(flow(active)==flow(second),name+": all published flow settings equal");
        check(active.stateValues.value("total_energy")==second.stateValues.value("total_energy") &&
              active.stateValues.value("bodies")==second.stateValues.value("bodies") &&
              active.stateValues.value("counts")==second.stateValues.value("counts"),name+": energy, bodies and topology equal");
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
    // The dock control's production form, its exact preview and planned
    // reply; the independent engine types the command and answers the prompt.
    auto formRun=[&](const QString &word,const QString &state,const QString &reply) {
        const QString id="flow."+word;
        auto button=shell.findChild<QPushButton *>("solverControl_"+id);
        check(button && button->isVisible() && button->isEnabled() && manualReachable(id),word+" "+state+": enabled dock control with reachable manual");
        if(!button || !button->isEnabled()) return false;
        if(auto scroll=shell.evolutionDock->findChild<QScrollArea *>()) scroll->ensureWidgetVisible(button);
        QTest::mouseClick(button,Qt::LeftButton); QTest::qWait(40);
        ActionForm *form=nullptr;
        for(auto child:shell.children()) if(child->objectName()=="actionForm_"+id)
            if(auto found=dynamic_cast<ActionForm *>(child); found && found->isVisible()) form=found;
        check(form!=nullptr,word+" "+state+": production form opens");
        if(!form) return false;
        form->setValue("state",state);
        const bool prompted=(word=="deturck" || word=="homothety") && state=="on";
        if(prompted) form->setValue(word=="deturck"?"weight":"target",reply);
        const QString command=word+" "+state;
        check(form->command()==command,word+" "+state+": exact preview");
        if(prompted) check(form->findChild<QLabel *>("commandPreview")->text().contains("Prompt replies in order"),word+": prompt reply previewed");
        QTest::mouseClick(form->findChild<QPushButton *>("runButton"),Qt::LeftButton);
        if(!settle(active) || !shell.promptPlan.isEmpty()) return false;
        script<<command;
        if(!second.submit(command)) return false;
        if(prompted) {
            const QString expect=word=="deturck"?"Enter unit normal weight factor":"Enter target size";
            script<<reply;
            if(!wait([&] { return !second.inputContext().isEmpty(); }) || !second.promptFor().contains(expect) || !second.submit(reply)) return false;
        }
        return settle(second);
    };
    const QString sq=out.filePath("sqcurve-cube.fe");
    check(save("sqcurve-cube.fe",QByteArray("squared_curvature: 0.01\n")+read(root.filePath("fe/cube.fe"))),"squared curvature fixture");
    const QString cube=root.filePath("fe/cube.fe"),mound=root.filePath("fe/mound.fe");
    const QList<FlowCase> cases={
        {"dirichlet_mode",cube,{"r","g 10"},{"hessian_seek"},"","",""},
        {"deturck",cube,{},{"g 10"},"0.5","deturck_factor","0.5"},
        {"zener_drag",cube,{"zener_coeff := 0.1"},{"g 10"},"","zener_coeff","0.10000000000000001"},
        {"pinning",cube,{},{"g 10"},"","",""},
        {"self_similar",sq,{"self_sim_coeff := 0.1"},{"g 10"},"","self_sim_coeff","0.10000000000000001"},
        {"ambient_pressure",cube,{},{"g 10"},"","ambient_pressure_value","0"},
        {"volgrads_every",mound,{},{"g 10"},"","",""},
        {"homothety",cube,{},{"g 10"},"1.5","homothety_target","1.5"}};
    for(const auto &c : cases) {
        check(both("load "+Actions::quoteString(c.model)) && both("autodisplay off"),c.word+": both engines load the sample");
        for(const auto &s : c.setup) check(both(s),c.word+": setup "+s);
        // The same run without the switch, in the baseline engine only;
        // dirichlet_mode's baseline makes the same named-quantity conversion.
        bool baseline=true;
        baseline &= typed(baselineEngine,"load "+Actions::quoteString(c.model));
        baseline &= typed(baselineEngine,"autodisplay off");
        for(const auto &s : c.setup)
            baseline &= typed(baselineEngine,s);
        if(c.word=="dirichlet_mode")
            baseline &= typed(baselineEngine,"convert_to_quantities");
        for(const auto &r : c.run)
            baseline &= typed(baselineEngine,r);
        const QString base=out.filePath(c.word+"-baseline.txt");
        baseline &= typed(baselineEngine,report+" >>> "+Actions::quoteString(base));
        check(baseline && !read(base).isEmpty(),c.word+": independent baseline without the switch in a third engine");
        check(formRun(c.word,"on",c.reply),c.word+" on: control and typed complete");
        check(flow(active).value(c.word).toBool() && flow(second).value(c.word).toBool(),c.word+" on: owner flag published in both");
        if(!c.coefficient.isEmpty())
            check(flow(active).value(c.coefficient).toString()==c.expected,c.word+": published "+c.coefficient+" "+flow(active).value(c.coefficient).toString());
        check(shell.findChild<QLabel *>("flowState_"+c.word)->text().startsWith("on"),c.word+": dock shows published on");
        if(c.word=="dirichlet_mode") check(active.stateValues.value("everything_quantities").toBool(),"dirichlet_mode on converted to named quantities");
        for(const auto &r : c.run) check(both(r),c.word+" on: "+r+" in both");
        compare(c.word+"-on");
        // pinning: on every shipped sample and a two-constraint fixture the
        // projection after each move re-imposes the constraints, so its
        // effect was not observable; parity is still checked.
        if(c.word=="pinning") log<<"NOTE pinning: no observable effect on this sample; equality with the baseline "<<(read(out.filePath(c.word+"-on-gui.txt"))==read(base)?"holds":"does not hold")<<"\n";
        else check(read(out.filePath(c.word+"-on-gui.txt"))!=read(base),c.word+": the switch changes energy or coordinates on this sample");
        check(formRun(c.word,"off",""),c.word+" off: control and typed complete");
        check(!flow(active).value(c.word).toBool() && !flow(second).value(c.word).toBool(),c.word+" off: owner flag published in both");
        check(shell.findChild<QLabel *>("flowState_"+c.word)->text().startsWith("off"),c.word+": dock shows published off");
        for(const auto &r : c.run) check(both(r),c.word+" off: "+r+" in both");
        compare(c.word+"-off");
    }
    // A blank reply keeps the engine's current value (const_expr of nothing).
    check(formRun("homothety","on",""),"homothety on with blank target");
    check(flow(active).value("homothety_target").toString()=="1.5" && flow(second)==flow(active),"blank target keeps published 1.5");
    check(formRun("homothety","off",""),"homothety off again");
    // sobolev_mode is accurately unavailable; the engine shows why.
    {
        auto button=shell.findChild<QPushButton *>("solverControl_flow.sobolev_mode");
        check(button && !button->isEnabled() && button->toolTip().contains("never changes") && manualReachable("flow.sobolev_mode"),"sobolev_mode disabled with published reason");
        check(!shell.runAction("flow.sobolev_mode",{{"state","on"}},"Unavailable"),"sobolev_mode refused before dispatch");
        check(typed(second,"sobolev_mode on") && !flow(second).value("sobolev_mode").toBool() &&
              second.stateValues.value("everything_quantities").toBool(),"typed sobolev_mode on: flag stays off, model converted");
        check(typed(second,"load "+Actions::quoteString(cube)),"independent engine reloads");
    }
    // Models where a switch does not apply.
    check(both("load "+Actions::quoteString(root.filePath("fe/cat.fe"))),"bodiless catenoid");
    for(const auto &word : QStringList{"homothety","ambient_pressure"}) {
        auto button=shell.findChild<QPushButton *>("solverControl_flow."+word);
        check(button && !button->isEnabled() && !caps(active).value("flow_"+word).toBool(),word+": disabled without bodies");
        check(!shell.runAction("flow."+word,{{"state","on"}},"No bodies"),word+": refused without bodies");
    }
    {
        const auto e=second.stderrBytes.size();
        check(typed(second,"homothety on") && second.stderrBytes.mid(e).contains("1233") && !flow(second).value("homothety").toBool(),"typed homothety without bodies: engine error 1233");
    }
    check(both("load "+Actions::quoteString(root.filePath("fe/knotty.fe"))),"string sample");
    check(!shell.findChild<QPushButton *>("solverControl_flow.deturck")->isEnabled() &&
          !shell.findChild<QPushButton *>("solverControl_flow.dirichlet_mode")->isEnabled(),"string model: deturck and dirichlet_mode refused");
    check(both("load "+Actions::quoteString(cube)) && both("quadratic"),"quadratic sample");
    check(!shell.findChild<QPushButton *>("solverControl_flow.dirichlet_mode")->isEnabled() &&
          shell.findChild<QPushButton *>("solverControl_flow.dirichlet_mode")->toolTip().contains("2144"),"quadratic model: dirichlet_mode refused (2144)");
    check(both("load "+Actions::quoteString(cube)),"cube for screenshot");
    const auto revision=active.stateRevision;
    shell.renderSolver(); shell.renderSolver(); QTest::qWait(150);
    check(active.stateRevision==revision,"refresh inert");
    check(both("showq"),"publish real surface for visual evidence");
    shell.evolutionDock->raise();
    if(auto scroll=shell.evolutionDock->findChild<QScrollArea *>())
        scroll->ensureWidgetVisible(shell.findChild<QPushButton *>("solverControl_flow.homothety"));
    QTest::qWait(200);
    check(shell.grab().save(out.filePath("flow-models-window.png")),"flow model controls screenshot saved");
    check(!second.hasExited(),"independent engine survived every command");

    script<<"q"<<"q";
    check(save("replay.cmd",script.join('\n').toUtf8()+"\n"),"CLI replay saved");
    QProcess cli; cli.setWorkingDirectory(root.absolutePath());
    // The CLI built with the engine under test (bin/ can hold an older build).
    const QString cliPath=QFileInfo(executable).dir().filePath("evolver.exe");
    log<<"CLI "<<cliPath<<'\n';
    cli.start(cliPath,{"-p1",cube});
    check(cli.waitForStarted(5000),"fresh CLI at identical p1");
    cli.write(script.join('\n').toUtf8()+"\n"); cli.closeWriteChannel();
    const bool ended=wait([&] { return cli.state()==QProcess::NotRunning; },180000);
    if(!ended) { cli.kill(); cli.waitForFinished(5000); }
    save("cli-stdout.txt",cli.readAllStandardOutput()); save("cli-stderr.txt",cli.readAllStandardError());
    check(ended && cli.exitCode()==0,"fresh CLI replay successful");
    for(const auto &name : reports) check(!read(out.filePath(name+"-gui.txt")).isEmpty() && read(out.filePath(name+"-gui.txt"))==read(out.filePath(name+"-cli.txt")),name+": CLI parity digit for digit");
    check(active.submit("quit") && wait([&] { return active.stateName=="NO_MODEL"; }),"NO_MODEL reached");
    check(!active.stateValues.contains("flow_settings"),"NO_MODEL has no invented flow settings");
    check(typed(active,cube),"reopen usable");
    shell.grab().save(out.filePath("window.png"));
    save("stdout.txt",active.stdoutBytes); save("stderr.txt",active.stderrBytes);
    save("typed-stdout.txt",second.stdoutBytes); save("typed-stderr.txt",second.stderrBytes);
    save("baseline-stdout.txt",baselineEngine.stdoutBytes);
    save("baseline-stderr.txt",baselineEngine.stderrBytes);
    baselineEngine.stop();
    second.stop(); QTest::qWait(200);
    log<<"checks "<<count<<"\nRESULT "<<(passed?"PASS":"FAIL")<<'\n';
    return passed?0:1;
}
