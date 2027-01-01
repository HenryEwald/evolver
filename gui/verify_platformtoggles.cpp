// 21az: platform and developer toggles versus an independent engine and a
// fresh CLI.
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
int verifyPlatformToggles(Shell &shell,Engine &active,const QString &executable,const QString &directory)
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
        // A queued display request can start during the quiet interval. Keep
        // waiting within the original deadline instead of skipping the peer command.
        QElapsedTimer quiet;
        return wait([&] {
            if(!e.ready || e.busy() || !e.inputContext().isEmpty()) quiet.invalidate();
            else if(!quiet.isValid()) quiet.start();
            return quiet.isValid() && quiet.elapsed()>=120;
        });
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
    shell.analysisDock->show(); shell.analysisDock->raise(); QTest::qWait(100);
    QStringList script,reports,segments;
    const QString report="{ printf \"energy %.17g\\n\", total_energy; foreach vertex vv do printf \"%d %.17g %.17g %.17g\\n\", vv.id, vv.x, vv.y, vv.z }";
    auto both=[&](const QString &text) { script<<text; return typed(active,text) && typed(second,text); };
    auto platform=[&](Engine &e) { return e.stateValues.value("platform_settings").toObject(); };
    auto caps=[&](Engine &e) { return e.stateValues.value("capabilities").toObject(); };
    auto compare=[&](const QString &name) {
        check(platform(active)==platform(second),name+": all published platform settings equal");
        check(active.stateValues.value("total_energy")==second.stateValues.value("total_energy") &&
              active.stateValues.value("bodies")==second.stateValues.value("bodies"),name+": energy and bodies equal");
        check(typed(active,report+" >>> "+Actions::quoteString(out.filePath(name+"-gui.txt"))) &&
              typed(second,report+" >>> "+Actions::quoteString(out.filePath(name+"-typed.txt"))),name+": reports read");
        check(!read(out.filePath(name+"-gui.txt")).isEmpty() && read(out.filePath(name+"-gui.txt"))==read(out.filePath(name+"-typed.txt")),name+": energy and coordinates equal all printed digits");
        script<<report+" >>> "+Actions::quoteString(out.filePath(name+"-cli.txt")); reports<<name;
    };
    auto manualReachable=[&](const QString &id) {
        const auto *spec=Actions::find(id);
        const QUrl url(Actions::manualUrl(*spec,Actions::documentationRoot()));
        return read(url.toLocalFile()).contains(("name=\""+url.fragment()+"\"").toUtf8());
    };
    auto formRun=[&](const QString &word,const QString &state) {
        auto b=shell.findChild<QPushButton *>("platformControl_"+word);
        check(b && b->isVisible() && b->isEnabled() && manualReachable("platform."+word),word+" "+state+": enabled dock control with reachable manual");
        if(!b || !b->isEnabled()) return false;
        if(auto scroll=shell.analysisDock->findChild<QScrollArea *>()) scroll->ensureWidgetVisible(b);
        QTest::mouseClick(b,Qt::LeftButton); QTest::qWait(40);
        ActionForm *form=nullptr;
        for(auto child:shell.children()) if(child->objectName()=="actionForm_platform."+word)
            if(auto found=dynamic_cast<ActionForm *>(child); found && found->isVisible()) form=found;
        if(!form) { check(false,word+": production form opens"); return false; }
        form->setValue("state",state);
        check(form->command()==word+" "+state,word+" "+state+": exact preview");
        QTest::mouseClick(form->findChild<QPushButton *>("runButton"),Qt::LeftButton);
        script<<word+" "+state;
        const bool settled=settle(active);
        const bool ok=settled && typed(second,word+" "+state);
        if(!ok || platform(active)!=platform(second))
            log<<"NOTE "<<word<<" "<<state<<" settled="<<settled
               <<" gui="<<QJsonDocument(platform(active)).toJson(QJsonDocument::Compact)
               <<" peer="<<QJsonDocument(platform(second)).toJson(QJsonDocument::Compact)<<'\n';
        check(ok && platform(active).value(word).toBool()==(state=="on") && platform(active)==platform(second),word+" "+state+": owner flag published in both");
        check(shell.findChild<QLabel *>("platformState_"+word)->text()==state,word+" "+state+": dock shows published state");
        return ok;
    };
    // The printed lines of one command in both engines.
    auto printed=[&](const QString &name,const QString &command) {
        const auto a=active.stdoutBytes.size(),b=second.stdoutBytes.size();
        check(both(command),name+": "+command+" in both");
        const auto ga=active.stdoutBytes.mid(a),gb=second.stdoutBytes.mid(b);
        save(name+"-gui-out.txt",ga); save(name+"-typed-out.txt",gb);
        check(ga==gb,name+": identical printed lines");
        segments<<name;
        return ga;
    };
    check(both("autodisplay off"),"both engines ready");
    // Byte order of binary_printf.
    for(const auto &word : QStringList{"big_endian","little_endian"}) {
        check(formRun(word,"on"),word+" on");
        check(!platform(active).value(word=="big_endian"?"little_endian":"big_endian").toBool(),word+" on clears the other byte order");
        const auto g=out.filePath(word+"-gui.bin"),t=out.filePath(word+"-typed.bin");
        check(typed(active,"binary_printf \"%ld%lf\",258,total_energy >>> "+Actions::quoteString(g)) &&
              typed(second,"binary_printf \"%ld%lf\",258,total_energy >>> "+Actions::quoteString(t)),word+": binary_printf in both");
        script<<"binary_printf \"%ld%lf\",258,total_energy >>> "+Actions::quoteString(out.filePath(word+"-cli.bin"));
        check(read(g).size()==12 && read(g)==read(t),word+": identical 12 bytes");
    }
    check(read(out.filePath("big_endian-gui.bin")).left(4)==QByteArray::fromHex("00000102") &&
          read(out.filePath("little_endian-gui.bin")).left(4)==QByteArray::fromHex("02010000"),"258 is written most and least significant byte first");
    check(formRun("little_endian","off"),"little_endian off");
    // Parser trace and iteration debugging print the same in both.
    check(formRun("debug","on"),"debug on");
    {
        const auto e=active.stderrBytes.size(),f=second.stderrBytes.size();
        printed("debug-trace","print 1+2");
        const auto trace=active.stderrBytes.mid(e);
        save("debug-trace-gui-err.txt",trace); save("debug-trace-typed-err.txt",second.stderrBytes.mid(f));
        check(trace.contains("Reducing stack") && trace==second.stderrBytes.mid(f),"debug on prints the same YACC trace on stderr in both");
    }
    check(formRun("debug","off"),"debug off");
    check(formRun("itdebug","on"),"itdebug on");
    printed("itdebug-g","g 1");
    check(formRun("itdebug","off"),"itdebug off");
    compare("after-itdebug");
    check(formRun("memdebug","on"),"memdebug on");
    check(both("g 1"),"g 1 with memdebug");
    compare("memdebug");
    log<<"NOTE memdebug output describes each process's memory and is not compared\n";
    check(formRun("memdebug","off"),"memdebug off");
    // assume_oriented on a squared curvature sample.
    check(save("sqcurve-cube.fe",QByteArray("squared_curvature: 0.01\n")+read(root.filePath("fe/cube.fe"))),"squared curvature fixture");
    check(both("load "+Actions::quoteString(out.filePath("sqcurve-cube.fe"))) && both("autodisplay off"),"curvature sample");
    check(formRun("assume_oriented","on") && both("g 5"),"assume_oriented on, g 5");
    compare("assume-oriented-on");
    check(formRun("assume_oriented","off") && both("g 5"),"assume_oriented off, g 5");
    compare("assume-oriented-off");
    // autorecalc: on after load (lexinit.c), it recalculates at the end of a
    // command that set recalc_flag, such as set facet tension (evaltree.c).
    check(both("load "+Actions::quoteString(root.filePath("fe/cube.fe"))) && both("autodisplay off"),"cube for autorecalc");
    check(platform(active).value("autorecalc").toBool(),"autorecalc is published on after load (the engine default)");
    check(formRun("autorecalc","off") && formRun("autorecalc","on") && both("set facet tension 2"),"autorecalc off, on, then tension 2");
    check(active.stateValues.value("total_energy").toString()=="12" && second.stateValues.value("total_energy").toString()=="12","autorecalc on: energy 12 at once in both");
    compare("autorecalc-on");
    check(formRun("autorecalc","off") && both("set facet tension 3"),"autorecalc off, then tension 3");
    check(active.stateValues.value("total_energy").toString()=="12" && second.stateValues.value("total_energy").toString()=="12","autorecalc off: energy stays 12 until recalc");
    compare("autorecalc-off");
    check(both("recalc") && active.stateValues.value("total_energy").toString()=="18" && second.stateValues.value("total_energy").toString()=="18","recalc applies the tension: energy 18 in both");
    // Aliases of demonstrated forms, and the MPI build switch.
    check(shell.runAction("hessian.factorizer",{{"state","on"}},"Alias") && settle(active) && typed(second,"ysmp on") &&
          active.stateValues.value("second_order")==second.stateValues.value("second_order"),"ysmp alias: hessian.factorizer equals typed");
    script<<"ysmp on";
    check(shell.runAction("evolve.ribiere",{{"state","on"}},"Alias") && settle(active) && typed(second,"ribiere on") &&
          active.stateValues.value("solver")==second.stateValues.value("solver"),"ribiere alias: evolve.ribiere equals typed");
    script<<"ribiere on";
    check(!caps(active).value("blas").toBool() && !shell.runAction("hessian.blas_flag",{{"state","on"}},"Alias"),"blas_flag alias: the 21at form, unavailable without BLAS");
    {
        auto b=shell.findChild<QPushButton *>("platformControl_mpi_debug");
        check(b && !b->isEnabled() && b->toolTip().contains("MPI") && manualReachable("platform.mpi_debug") &&
              !caps(active).value("mpi").toBool(),"mpi_debug disabled with the published MPI reason");
        check(!shell.runAction("platform.mpi_debug",{{"state","on"}},"Unavailable"),"mpi_debug refused before dispatch");
    }
    const auto revision=active.stateRevision;
    shell.renderAnalysis(); shell.renderAnalysis(); QTest::qWait(150);
    check(active.stateRevision==revision,"refresh inert");
    check(both("load "+Actions::quoteString(root.filePath("fe/cube.fe"))) && both("showq"),"publish real surface for visual evidence");
    shell.analysisDock->raise();
    if(auto scroll=shell.analysisDock->findChild<QScrollArea *>())
        scroll->ensureWidgetVisible(shell.findChild<QPushButton *>("platformControl_mpi_debug"));
    QTest::qWait(200);
    check(shell.grab().save(out.filePath("platform-toggles-window.png")),"platform controls screenshot saved");
    check(!second.hasExited(),"independent engine survived every command");

    script<<"q"<<"q";
    check(save("replay.cmd",script.join('\n').toUtf8()+"\n"),"CLI replay saved");
    QProcess cli; cli.setWorkingDirectory(root.absolutePath());
    cli.start(QFileInfo(executable).dir().filePath("evolver.exe"),{"-p1",root.filePath("fe/cube.fe")});
    check(cli.waitForStarted(5000),"fresh CLI at identical p1");
    cli.write(script.join('\n').toUtf8()+"\n"); cli.closeWriteChannel();
    const bool ended=wait([&] { return cli.state()==QProcess::NotRunning; },180000);
    if(!ended) { cli.kill(); cli.waitForFinished(5000); }
    const auto cliOut=cli.readAllStandardOutput();
    save("cli-stdout.txt",cliOut); save("cli-stderr.txt",cli.readAllStandardError());
    check(ended && cli.exitCode()==0,"fresh CLI replay successful");
    for(const auto &name : reports) check(!read(out.filePath(name+"-gui.txt")).isEmpty() && read(out.filePath(name+"-gui.txt"))==read(out.filePath(name+"-cli.txt")),name+": CLI parity digit for digit");
    for(const auto &word : QStringList{"big_endian","little_endian"})
        check(read(out.filePath(word+"-gui.bin"))==read(out.filePath(word+"-cli.bin")),word+": CLI writes the same bytes");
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
    check(!active.stateValues.contains("platform_settings"),"NO_MODEL has no invented platform settings");
    check(typed(active,root.filePath("fe/cube.fe")),"reopen usable");
    shell.grab().save(out.filePath("window.png"));
    save("stdout.txt",active.stdoutBytes); save("stderr.txt",active.stderrBytes);
    save("typed-stdout.txt",second.stdoutBytes); save("typed-stderr.txt",second.stderrBytes);
    second.stop(); QTest::qWait(200);
    log<<"checks "<<count<<"\nRESULT "<<(passed?"PASS":"FAIL")<<'\n';
    return passed?0:1;
}
