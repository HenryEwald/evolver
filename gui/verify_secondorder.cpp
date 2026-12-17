// 21at: second-order forms, metric flows and hessian_menu choices versus an
// independent engine typing the same commands and replies, and a fresh CLI.
#include "actions.h"
#include "engine.h"
#include "shell.h"
#include "verify_historyoutput.h"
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
#include <tuple>

namespace {
QByteArray read(const QString &path) {
    QFile f(path); return f.open(QIODevice::ReadOnly)?f.readAll():QByteArray();
}
}
int verifySecondOrder(Shell &shell,Engine &active,const QString &executable,const QString &directory)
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
    check(active.options==second.options && active.options.contains("-p1"),"both engines run -p1");
    shell.analysisDock->show(); shell.analysisDock->raise(); QTest::qWait(100);
    QStringList script;
    QStringList reports;      // report files compared with the CLI
    QStringList segments;     // stdout segments whose lines the CLI must print
    // Energy and every coordinate, in the loaded model's space dimension.
    auto reportFor=[&](Engine &e) {
        const bool plane=e.stateValues.value("space_dimension").toString()=="2";
        return QString("{ printf \"energy %.17g\\n\", total_energy; foreach vertex vv do printf ")+
            (plane?"\"%d %.17g %.17g\\n\", vv.id, vv.x, vv.y }":"\"%d %.17g %.17g %.17g\\n\", vv.id, vv.x, vv.y, vv.z }");
    };
    auto both=[&](const QString &text) { script<<text; return typed(active,text) && typed(second,text); };
    auto compare=[&](const QString &name) {
        check(active.stateValues.value("total_energy")==second.stateValues.value("total_energy") &&
              active.stateValues.value("bodies")==second.stateValues.value("bodies") &&
              active.stateValues.value("counts")==second.stateValues.value("counts"),name+": published energy, bodies and topology equal");
        check(active.stateValues.value("second_order")==second.stateValues.value("second_order"),name+": published second-order settings equal");
        const auto report=reportFor(active);
        check(typed(active,report+" >>> "+Actions::quoteString(out.filePath(name+"-gui.txt"))) &&
              typed(second,report+" >>> "+Actions::quoteString(out.filePath(name+"-typed.txt"))),name+": reports read");
        check(!read(out.filePath(name+"-gui.txt")).isEmpty() && read(out.filePath(name+"-gui.txt"))==read(out.filePath(name+"-typed.txt")),name+": energy and coordinates equal all printed digits");
        script<<report+" >>> "+Actions::quoteString(out.filePath(name+"-cli.txt")); reports<<name;
        save(name+"-state.json",QJsonDocument(active.stateValues).toJson());
        save(name+"-typed-state.json",QJsonDocument(second.stateValues).toJson());
    };
    auto findForm=[&](const QString &id) -> ActionForm * {
        for(auto child:shell.children()) if(child->objectName()=="actionForm_"+id)
            if(auto found=dynamic_cast<ActionForm *>(child); found && found->isVisible()) return found;
        return nullptr;
    };
    auto manualReachable=[&](const QString &id) {
        const auto *spec=Actions::find(id);
        if(!spec) return false;
        const QUrl url(Actions::manualUrl(*spec,Actions::documentationRoot()));
        return read(url.toLocalFile()).contains(("name=\""+url.fragment()+"\"").toUtf8());
    };
    // Opens the dock control's production form, checks the exact preview and
    // runs it. The planned replies are the ones the independent engine types.
    auto formRun=[&](const QString &id,const QMap<QString,QString> &values,const QString &expected) {
        auto button=shell.findChild<QPushButton *>("secondOrder_"+id);
        check(button && button->isVisible() && button->isEnabled() && manualReachable(id),id+": enabled dock control with reachable manual");
        if(!button || !button->isEnabled()) return false;
        if(auto scroll=shell.analysisDock->findChild<QScrollArea *>()) scroll->ensureWidgetVisible(button);
        QTest::mouseClick(button,Qt::LeftButton); QTest::qWait(40);
        auto form=findForm(id);
        check(form!=nullptr,id+": production form opens");
        if(!form) return false;
        for(auto i=values.begin();i!=values.end();++i) form->setValue(i.key(),i.value());
        check(form->command()==expected,id+": exact preview "+expected);
        const auto spec=Actions::find(id);
        if(id.startsWith("hessian_menu.")) {
            const auto text=form->findChild<QLabel *>("commandPreview")->text();
            bool all=text.contains("Prompt replies in order");
            for(const auto &reply : Actions::hessianMenuReplies(*spec,form->values()))
                all &= text.contains(reply.first.trimmed()+" -> "+reply.second);
            check(all,id+": every planned reply previewed in order");
        }
        QTest::mouseClick(form->findChild<QPushButton *>("runButton"),Qt::LeftButton);
        return settle(active) && shell.promptPlan.isEmpty();
    };
    // Types the command and its replies in the independent engine, answering
    // each only after its prompt arrives.
    auto typedReplies=[&](const QString &command,const QList<QPair<QString,QString>> &replies,bool record=true) {
        if(record) script<<command;
        if(!second.submit(command)) return false;
        for(const auto &reply : replies) {
            if(record) script<<reply.second;
            if(!wait([&] { return !second.inputContext().isEmpty(); }) ||
               !second.promptFor().contains(reply.first) || !second.submit(reply.second)) return false;
        }
        return settle(second);
    };
    // One control versus the typed command: identical stdout, energy,
    // settings and coordinates.
    auto parity=[&](const QString &name,const QString &id,const QMap<QString,QString> &values,
                    const QString &marker,bool cliLines=true) {
        const auto spec=Actions::find(id);
        QMap<QString,QString> all=Actions::defaults(*spec);
        for(auto i=values.begin();i!=values.end();++i) all.insert(i.key(),i.value());
        QString problem;
        const auto command=Actions::preview(*spec,all,&problem);
        const auto replies=id.startsWith("hessian_menu.")?Actions::hessianMenuReplies(*spec,all):QList<QPair<QString,QString>>();
        const auto a=active.stdoutBytes.size(),b=second.stdoutBytes.size();
        const auto ea=active.stderrBytes.size(),eb=second.stderrBytes.size();
        check(!command.isEmpty() && formRun(id,values,command),name+": control completes");
        check(typedReplies(command,replies),name+": typed command and replies complete");
        const auto gui=withoutHistoryDumps(shell,active.stdoutBytes.mid(a),0,true),typedOut=second.stdoutBytes.mid(b);
        save(name+"-gui-out.txt",gui); save(name+"-typed-out.txt",typedOut);
        check(!gui.isEmpty() && gui==typedOut,name+": control and typed print identical lines");
        check(gui.contains(marker.toUtf8()),name+": output has "+marker);
        check(active.stderrBytes.mid(ea)==second.stderrBytes.mid(eb) && !active.stderrBytes.mid(ea).contains("ERROR"),name+": same diagnostics, no error");
        if(cliLines) segments<<name;
        compare(name);
    };
    auto so=[&](Engine &e) { return e.stateValues.value("second_order").toObject(); };

    // Refined cube, as the card states.
    check(both("autodisplay off") && both("g 5") && both("r") && both("g 5"),"both engines: g 5; r; g 5 on fe/cube.fe");
    compare("refined");
    parity("saddle","analysis.saddle",{},"Lowest eigenvalue");
    parity("saddle-limit","analysis.saddle_limit",{{"maxscale","0.5"}},"Lowest eigenvalue");
    parity("lanczos","analysis.lanczos",{{"probe","0"}},"Eigencounts");
    parity("lanczos-count","analysis.lanczos_count",{{"probe","0.05"},{"count","5"}},"Eigencounts");
    parity("menu-newton","hessian_menu.newton",{{"motion","move"},{"step","0.5"}},"Motion found");
    parity("menu-lowest","hessian_menu.lowest_eigenvalue",{{"motion","seek"}},"Lowest eigenvalue");
    parity("menu-lanczos","hessian_menu.lanczos",{},"15  ");
    parity("menu-selective","hessian_menu.selective_lanczos",{},"15  ");
    parity("menu-ritz","hessian_menu.ritz",{{"probe","0"},{"count","5"},{"vector","1"},{"motion","trial move"},{"step","0.1"}},"Iterations:");
    parity("menu-probe","hessian_menu.eigenprobe",{{"probe","0.1"}},"Eigencounts");
    parity("menu-inverse","hessian_menu.inverse_iteration",{{"probe","0.1"},{"iterations","50"},{"motion","seek"}},"Eigencounts");
    parity("menu-chebyshev-solution","hessian_menu.chebyshev_solution",{},"rayleigh");
    parity("menu-chebyshev-eigen","hessian_menu.chebyshev_eigenvector",{{"iterations","100"}},"rayleigh");
    check(active.stateValues.value("second_order").toObject().value("last_eigenvalue")==so(second).value("last_eigenvalue") &&
          !so(active).value("last_eigenvalue").toString().isEmpty(),"published last_eigenvalue equal after menu eigenvalues");
    {
        const auto path=out.filePath("menu-last-eigenvalue.txt");
        check(typed(active,"printf \"%.17g\\n\", last_eigenvalue >>> "+Actions::quoteString(path)) && !read(path).isEmpty(),"last_eigenvalue typed read");
    }
    // Dump: each engine writes its own base name; the files must be equal.
    {
        const auto spec=Actions::find("hessian_menu.dump");
        const QString gui=out.filePath("dump-gui"),typedBase=out.filePath("dump-typed");
        check(formRun("hessian_menu.dump",{{"base",gui}},"hessian_menu"),"dump: control completes");
        auto values=Actions::defaults(*spec); values.insert("base",typedBase);
        check(typedReplies("hessian_menu",Actions::hessianMenuReplies(*spec,values)),"dump: typed replies complete");
        const auto h=read(gui+"_H.dat");
        check(!h.isEmpty() && h==read(typedBase+"_H.dat"),"dump: Hessian upper triangles identical");
        // The CLI replays 1, D, <its own base>, 0.
        script[script.size()-2]=QFileInfo(out.filePath("dump-cli")).absoluteFilePath();
        compare("dump");
    }
    // M is a toggle inside the menu; its owner flag is published.
    for(const bool expect : {false,true}) {
        const auto name=QString("menu-projection-")+(expect?"on":"off");
        check(formRun("hessian_menu.project_constraints",{},"hessian_menu"),name+": control completes");
        check(typedReplies("hessian_menu",{{"Choice(","M"},{"Choice(","0"}}),name+": typed M completes");
        check(so(active).value("move_constraints").toBool()==expect && so(second).value("move_constraints").toBool()==expect,name+": published projection flag");
    }
    // Y, U and G inside the menu flip the same owners as the explicit forms.
    // Only the published flags are compared: entering and leaving the menu
    // itself recalculates, which the explicit toggles do not.
    {
        const QList<std::tuple<QString,QString,QString>> aliases={
            {"Y","hessian.factorizer","factorizer"},{"U","hessian.bunch_kaufman","bunch_kaufman"},
            {"G","hessian.squared_gradient","squared_gradient"}};
        for(const auto &[letter,id,key] : aliases) {
            if(letter=="G") {
                // square_grad() needs hessian_normal off (see availability).
                check(!shell.runAction("hessian.squared_gradient",{{"state","on"}},"Guard"),"squared_gradient refused while hessian_normal is on");
                check(!Actions::availability(*Actions::find("hessian.squared_gradient"),active.stateValues,true).usable() &&
                      Actions::availability(*Actions::find("hessian.squared_gradient"),active.stateValues,true).explanation.contains("hessian_normal off"),"squared_gradient guard explains hessian_normal");
                check(shell.runAction("hessian.normal",{{"state","off"}},"Guard") && settle(active) && typed(second,"hessian_normal off"),"hessian_normal off in both");
                script<<"hessian_normal off";
            }
            for(int pass=0;pass<2;++pass) {
                const auto before=so(active).value(key);
                QString state;
                if(key=="factorizer") state=before.toString()=="ysmp"?"off":"on";
                else state=before.toBool()?"off":"on";
                check(shell.runAction(id,{{"state",state}},"Menu alias") && settle(active),QString("menu %1 alias: explicit %2 %3").arg(letter,id,state));
                script<<QString(Actions::find(id)->commandTemplate).replace("{state}",state);
                // The CLI replays the explicit form only.
                check(typedReplies("hessian_menu",{{"Choice(",letter},{"Choice(","0"}},false),"menu "+letter+": typed letter completes");
                check(so(active).value(key)==so(second).value(key) && so(active).value(key)!=before,"menu "+letter+" equals "+id+": "+so(active).value(key).toVariant().toString());
                if(letter=="G" && pass==0) {
                    check(!shell.runAction("hessian.normal",{{"state","on"}},"Guard"),"hessian_normal on refused while squared_gradient is on");
                }
            }
            if(letter=="G") {
                check(shell.runAction("hessian.normal",{{"state","on"}},"Guard") && settle(active) && typed(second,"hessian_normal on"),"hessian_normal restored in both");
                script<<"hessian_normal on";
            }
        }
    }
    check(manualReachable("hessian.factorizer") && manualReachable("hessian.bunch_kaufman") && manualReachable("hessian.squared_gradient"),"menu alias targets have reachable manuals");

    // Metric flows are refused on the volume-constrained cube, as the engine does.
    const auto caps=[&](Engine &e) { return e.stateValues.value("capabilities").toObject(); };
    for(const auto &id : QStringList{"analysis.sobolev","analysis.sobolev_seek"}) {
        auto button=shell.findChild<QPushButton *>("secondOrder_"+id);
        check(button && !button->isEnabled() && button->toolTip().contains("2082") && manualReachable(id),id+": disabled on cube with published reason");
        check(!shell.runAction(id,{},"Constrained"),id+": refused before dispatch on cube");
    }
    {
        const auto e=second.stderrBytes.size();
        check(typed(second,"sobolev") && second.stderrBytes.mid(e).contains("2082"),"typed sobolev on cube: engine error 2082 confirms the reason");
    }
    for(const auto &id : QStringList{"analysis.dirichlet","analysis.dirichlet_seek"}) {
        auto button=shell.findChild<QPushButton *>("secondOrder_"+id);
        check(button && !button->isEnabled() && button->toolTip().contains("1839") && manualReachable(id),id+": unavailable with published reason");
        check(!shell.runAction(id,{},"Unavailable"),id+": refused before dispatch");
    }
    {
        auto button=shell.findChild<QPushButton *>("secondOrder_hessian.blas_flag");
        check(button && !button->isEnabled() && button->toolTip().contains("2472") && manualReachable("hessian.blas_flag"),"blas_flag unavailable with published reason");
        check(!caps(active).value("blas").toBool() && !shell.runAction("hessian.blas_flag",{{"state","on"}},"Unavailable"),"blas_flag refused before dispatch");
    }
    // Fixed-boundary catenoid: sobolev and sobolev_seek run.
    check(both("load "+Actions::quoteString(root.filePath("fe/cat.fe"))) && both("autodisplay off") && both("r") && both("r"),"both engines: catenoid refined twice");
    // sobolev() tests fixed_constraint_flag, which still holds the cube's
    // value until an iteration recomputes it; the engine publishes that.
    check(!caps(active).value("sobolev_flow").toBool() && !shell.findChild<QPushButton *>("secondOrder_analysis.sobolev")->isEnabled() &&
          shell.findChild<QPushButton *>("secondOrder_analysis.sobolev")->toolTip().contains("until an iteration"),"catenoid after cube: stale constraint flag published");
    {
        const auto e=second.stderrBytes.size();
        check(typed(second,"sobolev") && second.stderrBytes.mid(e).contains("2082"),"typed sobolev before an iteration: engine still refuses with 2082");
    }
    check(both("g 1"),"one iteration in both recomputes the constraint flag");
    check(caps(active).value("sobolev_flow").toBool() && caps(second).value("sobolev_flow").toBool(),"catenoid publishes sobolev_flow");
    compare("catenoid");
    parity("sobolev","analysis.sobolev",{},"energy:");
    parity("sobolev-seek","analysis.sobolev_seek",{},"energy:");
    {
        // The dirichlet reason, demonstrated in the independent engine only
        // under minimal degree factoring (the default), then reloaded.
        check(so(second).value("factorizer").toString()=="minimal_degree","independent engine uses minimal degree before dirichlet diagnostic");
        const auto e=second.stderrBytes.size();
        check(typed(second,"dirichlet") && second.stderrBytes.mid(e).contains("1839") && second.stderrBytes.mid(e).contains("1837"),"typed dirichlet: empty linear system 1839/1837 confirms the reason");
        check(typed(second,"load "+Actions::quoteString(root.filePath("fe/cat.fe"))) && typed(active,"load "+Actions::quoteString(root.filePath("fe/cat.fe"))),"both reload catenoid after diagnostic");
        script<<"load "+Actions::quoteString(root.filePath("fe/cat.fe"));
    }
    // Metric conversion on the metric sample: only switching off is offered,
    // because with a metric the flag makes g loop forever.
    check(both("load "+Actions::quoteString(root.filePath("fe/metric.fe"))) && both("autodisplay off"),"both engines: metric sample");
    {
        auto button=shell.findChild<QPushButton *>("secondOrder_hessian.metric_convert");
        check(button && !button->isEnabled() && button->toolTip().contains("loop forever") && manualReachable("hessian.metric_convert"),"metric conversion off: control disabled with reason while off");
        check(!shell.runAction("hessian.metric_convert",{},"Off"),"metric conversion: refused while already off");
        // The manual's metric_convert spelling: ERROR 1329, flag unchanged.
        const auto e=second.stderrBytes.size();
        check(typed(second,"metric_convert on") && second.stderrBytes.mid(e).contains("1329") &&
              !so(second).value("metric_convert").toBool(),"typed metric_convert fails with 1329 and leaves the flag off");
        // Typed synonym in both, then the control switches it off.
        check(both("metric_conversion on") && so(active).value("metric_convert").toBool() && so(second)==so(active),"typed metric_conversion on publishes the flag in both");
        check(button && button->isEnabled(),"metric conversion: off control enabled while on");
        if(button) QTest::mouseClick(button,Qt::LeftButton);
        QTest::qWait(40);
        auto form=findForm("hessian.metric_convert");
        check(form && form->findChild<QLabel *>("currentValue") &&
              form->findChild<QLabel *>("currentValue")->text()=="Current: metric_convert on","metric conversion: form shows published state");
        check(form && form->command()=="metric_conversion off","metric conversion: exact preview");
        if(form) QTest::mouseClick(form->findChild<QPushButton *>("runButton"),Qt::LeftButton);
        check(settle(active) && typed(second,"metric_conversion off"),"metric conversion off: control and typed complete");
        script<<"metric_conversion off";
        check(!so(active).value("metric_convert").toBool() && so(active)==so(second),"metric conversion off published in both");
        check(both("g 5"),"g 5 after switching metric conversion off");
        compare("metric-conversion-off");
        // A throwaway CLI demonstrates the reason: g does not return.
        QProcess hang; hang.setWorkingDirectory(root.absolutePath());
        hang.start(root.filePath("bin/evolver.exe"),{"-p1",root.filePath("fe/metric.fe")});
        check(hang.waitForStarted(5000),"throwaway CLI for metric conversion diagnostic");
        hang.write("metric_conversion on\ng 1\nprint 12345\nq\nq\n"); hang.closeWriteChannel();
        QTest::qWait(8000);
        const auto shown=hang.readAllStandardOutput();
        check(hang.state()!=QProcess::NotRunning && shown.contains("Metric conversion ON") && !shown.contains("12345"),"metric conversion with a metric: g 1 has not returned after 8 s");
        hang.kill(); hang.waitForFinished(5000);
        save("metric-conversion-hang-cli.txt",shown);
    }
    {
        bool none=true; int forms=0;
        for(const auto &action : Actions::all()) if(action.id.startsWith("hessian_menu.")) {
            ++forms;
            for(const auto &reply : Actions::hessianMenuReplies(action,Actions::defaults(action)))
                none &= !(reply.first=="Choice(" && (reply.second=="F" || reply.second=="9" || reply.second=="="));
        }
        check(forms==11 && none,"eleven hessian_menu forms; none sends F, 9 or =");
    }
    // Throwaway CLIs demonstrate the two crashes the controls refuse.
    for(const auto &probe : QList<QPair<QString,QByteArray>>{
            {"menu-f-crash","g 5\nr\ng 5\nhessian_menu\n1\nF\n0\nprint 12345\nq\nq\n"},
            {"squared-gradient-normal-crash","g 5\nr\ng 5\nsquared_gradient on\nrecalc\nprint 12345\nq\nq\n"}}) {
        QProcess crash; crash.setWorkingDirectory(root.absolutePath());
        crash.start(root.filePath("bin/evolver.exe"),{"-p1",root.filePath("fe/cube.fe")});
        check(crash.waitForStarted(5000),probe.first+": throwaway CLI starts");
        crash.write(probe.second); crash.closeWriteChannel();
        const bool done=wait([&] { return crash.state()==QProcess::NotRunning; },30000);
        if(!done) { crash.kill(); crash.waitForFinished(5000); }
        const auto shown=crash.readAllStandardOutput();
        save(probe.first+"-cli.txt",shown);
        check(done && (crash.exitStatus()==QProcess::CrashExit || crash.exitCode()!=0) && !shown.contains("12345"),
              probe.first+": the engine terminates abnormally before the next command");
    }
    check(typed(second,"bunch_kauffman on") && shell.runAction("hessian.bunch_kaufman",{{"state","on"}},"Synonym") && settle(active) &&
          so(active).value("bunch_kaufman").toBool() && so(active)==so(second),"bunch_kauffman spelling sets the bunch_kaufman flag");
    script<<"bunch_kauffman on";
    check(both("load "+Actions::quoteString(root.filePath("fe/knotty.fe"))),"string sample");
    check(!caps(active).value("sobolev_flow").toBool() && !shell.findChild<QPushButton *>("secondOrder_analysis.sobolev")->isEnabled(),"string model: sobolev refused (soap film only)");
    check(both("load "+Actions::quoteString(root.filePath("fe/cube.fe"))),"cube for screenshot");
    // Inert publication, screenshot.
    const auto revision=active.stateRevision;
    shell.renderAnalysis(); shell.renderAnalysis(); QTest::qWait(150);
    check(active.stateRevision==revision,"refresh inert");
    check(both("showq"),"publish real surface for visual evidence");
    shell.analysisDock->raise();
    if(auto scroll=shell.analysisDock->findChild<QScrollArea *>())
        scroll->ensureWidgetVisible(shell.findChild<QPushButton *>("secondOrder_hessian_menu.newton"));
    QTest::qWait(200);
    check(shell.grab().save(out.filePath("second-order-window.png")),"second-order controls screenshot saved");
    check(!second.stderrBytes.contains("Segmentation") && !second.hasExited(),"independent engine survived every command");

    script<<"q"<<"q";
    check(save("replay.cmd",script.join('\n').toUtf8()+"\n"),"CLI replay saved");
    QProcess cli; cli.setWorkingDirectory(root.absolutePath());
    cli.start(root.filePath("bin/evolver.exe"),{"-p1",root.filePath("fe/cube.fe")});
    check(cli.waitForStarted(5000),"fresh CLI at identical p1");
    cli.write(script.join('\n').toUtf8()+"\n"); cli.closeWriteChannel();
    const bool ended=wait([&] { return cli.state()==QProcess::NotRunning; },180000);
    if(!ended) { cli.kill(); cli.waitForFinished(5000); }
    const auto cliOut=cli.readAllStandardOutput(),errors=cli.readAllStandardError();
    save("cli-stdout.txt",cliOut); save("cli-stderr.txt",errors);
    check(ended && cli.exitCode()==0,"fresh CLI replay successful");
    for(const auto &name : reports) check(!read(out.filePath(name+"-gui.txt")).isEmpty() && read(out.filePath(name+"-gui.txt"))==read(out.filePath(name+"-cli.txt")),name+": CLI parity digit for digit");
    for(const auto &name : segments) {
        bool all=true; int lines=0;
        for(const auto &line : read(out.filePath(name+"-gui-out.txt")).split('\n')) {
            const auto t=line.trimmed();
            if(t.isEmpty()) continue;
            ++lines; all &= cliOut.contains(t);
        }
        check(lines>0 && all,name+": every printed line also printed by fresh CLI");
    }
    check(read(out.filePath("dump-gui_H.dat"))==read(out.filePath("dump-cli_H.dat")),"dump: CLI Hessian file identical");
    check(active.submit("quit") && wait([&] { return active.stateName=="NO_MODEL"; }),"NO_MODEL reached");
    check(!active.stateValues.contains("second_order") && !caps(active).value("sobolev_flow").toBool(),"NO_MODEL has no invented second-order state");
    check(typed(active,root.filePath("fe/cube.fe")),"reopen usable");
    shell.grab().save(out.filePath("window.png"));
    save("stdout.txt",active.stdoutBytes); save("stderr.txt",active.stderrBytes);
    save("typed-stdout.txt",second.stdoutBytes); save("typed-stderr.txt",second.stderrBytes);
    second.stop(); QTest::qWait(200);
    log<<"checks "<<count<<"\nRESULT "<<(passed?"PASS":"FAIL")<<'\n';
    return passed?0:1;
}
