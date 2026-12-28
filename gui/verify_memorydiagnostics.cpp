// 21ay: memory and profiling diagnostics versus an independent engine and a
// fresh CLI; renumber_all and reorder_storage refuse earlier captures.
#include "actions.h"
#include "engine.h"
#include "selection.h"
#include "shell.h"
#include "verify_historyoutput.h"
#include "viewport.h"
#include <QDir>
#include <QDockWidget>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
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
int verifyMemoryDiagnostics(Shell &shell,Engine &active,const QString &executable,const QString &directory)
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
    shell.analysisDock->show(); shell.analysisDock->raise(); QTest::qWait(100);
    QStringList script,reports,segments;
    const QString report="{ printf \"energy %.17g\\n\", total_energy; foreach vertex vv do printf \"%d %.17g %.17g %.17g\\n\", vv.id, vv.x, vv.y, vv.z; "
        "foreach edge ee do printf \"e %d %d %d\\n\", ee.id, ee.vertex[1].id, ee.vertex[2].id; "
        "foreach facet ff do printf \"f %d %d %d %d\\n\", ff.id, ff.edge[1].oid, ff.edge[2].oid, ff.edge[3].oid }";
    auto both=[&](const QString &text) { script<<text; return typed(active,text) && typed(second,text); };
    auto caps=[&](Engine &e) { return e.stateValues.value("capabilities").toObject(); };
    auto compare=[&](const QString &name) {
        check(active.stateValues.value("total_energy")==second.stateValues.value("total_energy") &&
              active.stateValues.value("counts")==second.stateValues.value("counts") &&
              active.stateValues.value("bodies")==second.stateValues.value("bodies"),name+": energy, counts and bodies equal");
        check(typed(active,report+" >>> "+Actions::quoteString(out.filePath(name+"-gui.txt"))) &&
              typed(second,report+" >>> "+Actions::quoteString(out.filePath(name+"-typed.txt"))),name+": reports read");
        check(!read(out.filePath(name+"-gui.txt")).isEmpty() && read(out.filePath(name+"-gui.txt"))==read(out.filePath(name+"-typed.txt")),name+": coordinates, ids and connectivity equal");
        script<<report+" >>> "+Actions::quoteString(out.filePath(name+"-cli.txt")); reports<<name;
    };
    auto manualReachable=[&](const QString &id) {
        const auto *spec=Actions::find(id);
        const QUrl url(Actions::manualUrl(*spec,Actions::documentationRoot()));
        return read(url.toLocalFile()).contains(("name=\""+url.fragment()+"\"").toUtf8());
    };
    // The dock control's production form and the typed command; returns the
    // control's stdout, compared with the typed engine's unless `compareOut`.
    auto formRun=[&](const QString &name,const QString &id,const QString &command,bool compareOut=true) {
        auto b=shell.findChild<QPushButton *>("diagnosticControl_"+id);
        check(b && b->isVisible() && b->isEnabled() && manualReachable(id),name+": enabled dock control with reachable manual");
        if(!b || !b->isEnabled()) return QByteArray();
        if(auto scroll=shell.analysisDock->findChild<QScrollArea *>()) scroll->ensureWidgetVisible(b);
        QTest::mouseClick(b,Qt::LeftButton); QTest::qWait(40);
        ActionForm *form=nullptr;
        for(auto child:shell.children()) if(child->objectName()=="actionForm_"+id)
            if(auto found=dynamic_cast<ActionForm *>(child); found && found->isVisible()) form=found;
        check(form && form->command()==command,name+": exact preview "+command);
        if(!form) return QByteArray();
        const auto a=active.stdoutBytes.size(),b2=second.stdoutBytes.size();
        const auto ea=active.stderrBytes.size(),eb=second.stderrBytes.size();
        QTest::mouseClick(form->findChild<QPushButton *>("runButton"),Qt::LeftButton);
        script<<command;
        check(settle(active) && typed(second,command),name+": control and typed complete");
        const auto ga=withoutHistoryDumps(shell,active.stdoutBytes.mid(a),0,true),gb=second.stdoutBytes.mid(b2);
        save(name+"-gui-out.txt",ga); save(name+"-typed-out.txt",gb);
        check(!active.stderrBytes.mid(ea).contains("ERROR") && !second.stderrBytes.mid(eb).contains("ERROR"),name+": no engine error");
        if(compareOut) {
            check(ga==gb && active.stderrBytes.mid(ea)==second.stderrBytes.mid(eb),name+": identical printed output");
            segments<<name;
        }
        return ga;
    };
    // A confirmed edge capture in an inspection form, as earlier cards do.
    auto capture=[&]() -> QMap<QString,QString> {
        if(!shell.requestElementPage(ElementKey::Edge,0) || !wait([&] {
            return shell.browsePage.value("type").toString()=="edge" && !shell.browsePage.value("elements").toArray().isEmpty(); }))
            return {};
        const auto entry=shell.browsePage.value("elements").toArray().first().toObject();
        auto key=elementKeyFromEntry(entry,active.stateGeneration,active.stateRevision);
        shell.selectElement(ElementKey::Edge,key.packedId,-1,"Diagnostics gate");
        if(!wait([&] { return shell.selection.isSet() && !shell.selectionStale && shell.selection.type==ElementKey::Edge; })) return {};
        auto form=shell.openActionForm("analysis.length");
        if(!form) return {};
        const auto values=form->values(); form->close();
        return values;
    };

    check(both("autodisplay off") && both("r") && both("u") && both("g 3"),"both engines refined, equiangulated, evolved");
    compare("start");
    formRun("flush-counts","diag.flush_counts","flush_counts");
    formRun("reset-counts","diag.reset_counts","reset_counts");
    formRun("flush-after-reset","diag.flush_counts","flush_counts");
    check(both("delete edge where length < 0.2") && both("print edge_count"),"deletions leave discarded elements in both");
    formRun("free-discards","diag.free_discards","free_discards");
    compare("after-free");
    {
        const auto shown=formRun("dump-memlist","diag.dump_memlist","dump_memlist",false);
        const auto typedOut=read(out.filePath("dump-memlist-typed-out.txt"));
        bool headers=true;
        for(const auto &h : {"Eternal memory blocks:","Permanent memory blocks:","Graph memory blocks:"})
            headers &= shown.contains(h) && typedOut.contains(h);
        check(headers && !caps(active).value("memory_strings").toBool(),"dump_memlist lists the same sections in both; this build names no source lines");
        log<<"NOTE dump_memlist sizes and addresses describe each process and are not compared\n";
    }
    // Profiling: this build prints its build reasons.
    {
        const auto t=formRun("profiling-times","analysis.profiling_times","'T'");
        check(t.contains("Profiling not enabled") == !caps(active).value("time_profiling").toBool(),"T prints what the time_profiling capability says");
        const auto p=formRun("print-profiling","analysis.print_profiling","print profiling");
        check(p.contains("compile with PROF_EVALS") == !caps(active).value("evaluation_profiling").toBool(),"print profiling prints what evaluation_profiling says");
        formRun("reset-profiling","analysis.reset_profiling","reset_profiling");
        const auto b=second.stdoutBytes.size();
        check(typed(second,"T") && second.stdoutBytes.mid(b)==read(out.filePath("profiling-times-gui-out.txt")),"single letter T prints the same report");
        script<<"T";
    }
    // reorder_storage with order keys, then renumber_all; captures refused.
    // reorder_storage needs all five order keys (ERROR 2188 names a missing one).
    check(both("define vertex attribute vertex_order_key real") && both("define edge attribute edge_order_key real") &&
          both("define facet attribute facet_order_key real") && both("define body attribute body_order_key real") &&
          both("define facetedge attribute facetedge_order_key real") && both("set vertex vertex_order_key -z-0.01*x") &&
          both("set edge edge_order_key -length") && both("set facet facet_order_key -area"),"order keys defined in both");
    const auto errorsBefore=active.stderrBytes.size();
    auto before=capture();
    check(!before.isEmpty(),"edge capture confirmed before reorder_storage");
    formRun("reorder-storage","diag.reorder_storage","reorder_storage");
    check(!active.stderrBytes.mid(errorsBefore).contains("ERROR"),"reorder_storage ran without an error");
    check(!shell.runAction("analysis.length",before,"Stale gate"),"capture made before reorder_storage is refused");
    compare("after-reorder");
    check(read(out.filePath("after-reorder-gui.txt"))!=read(out.filePath("after-free-gui.txt")),"reorder_storage changes the storage order the report walks");
    before=capture();
    check(!before.isEmpty(),"edge capture confirmed before renumber_all");
    formRun("renumber-all","diag.renumber_all","renumber_all");
    check(!shell.runAction("analysis.length",before,"Stale gate"),"capture made before renumber_all (control) is refused");
    compare("after-renumber");
    check(read(out.filePath("after-renumber-gui.txt"))!=read(out.filePath("after-reorder-gui.txt")),"renumber_all changes element ids");
    // The same refusal after the typed command.
    before=capture();
    check(!before.isEmpty(),"edge capture confirmed before typed renumber_all");
    check(both("renumber_all"),"typed renumber_all in both");
    check(!shell.runAction("analysis.length",before,"Stale gate"),"capture made before typed renumber_all is refused");
    compare("after-typed-renumber");
    const auto revision=active.stateRevision;
    shell.renderAnalysis(); shell.renderAnalysis(); QTest::qWait(150);
    check(active.stateRevision==revision,"refresh inert");
    check(both("showq"),"publish real surface for visual evidence");
    shell.analysisDock->raise();
    if(auto scroll=shell.analysisDock->findChild<QScrollArea *>())
        scroll->ensureWidgetVisible(shell.findChild<QPushButton *>("diagnosticControl_analysis.reset_profiling"));
    QTest::qWait(200);
    check(shell.grab().save(out.filePath("memory-diagnostics-window.png")),"diagnostic controls screenshot saved");
    check(!second.hasExited(),"independent engine survived every command");

    script<<"q"<<"q";
    check(save("replay.cmd",script.join('\n').toUtf8()+"\n"),"CLI replay saved");
    QProcess cli; cli.setWorkingDirectory(root.absolutePath());
    cli.start(root.filePath("bin/evolver.exe"),{"-p1",root.filePath("fe/cube.fe")});
    check(cli.waitForStarted(5000),"fresh CLI at identical p1");
    cli.write(script.join('\n').toUtf8()+"\n"); cli.closeWriteChannel();
    const bool ended=wait([&] { return cli.state()==QProcess::NotRunning; },180000);
    if(!ended) { cli.kill(); cli.waitForFinished(5000); }
    const auto cliOut=cli.readAllStandardOutput();
    save("cli-stdout.txt",cliOut); save("cli-stderr.txt",cli.readAllStandardError());
    check(ended && cli.exitCode()==0,"fresh CLI replay successful");
    for(const auto &name : reports) check(!read(out.filePath(name+"-gui.txt")).isEmpty() && read(out.filePath(name+"-gui.txt"))==read(out.filePath(name+"-cli.txt")),name+": CLI parity digit for digit");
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
    check(typed(active,root.filePath("fe/cube.fe")),"reopen usable");
    shell.grab().save(out.filePath("window.png"));
    save("stdout.txt",active.stdoutBytes); save("stderr.txt",active.stderrBytes);
    save("typed-stdout.txt",second.stdoutBytes); save("typed-stderr.txt",second.stderrBytes);
    second.stop(); QTest::qWait(200);
    log<<"checks "<<count<<"\nRESULT "<<(passed?"PASS":"FAIL")<<'\n';
    return passed?0:1;
}
