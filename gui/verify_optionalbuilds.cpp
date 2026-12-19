// 21ba: METIS and MPI controls in a build without either, versus an
// independent engine and a fresh CLI.
#include "actions.h"
#include "authoring/expression.h"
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

namespace {
QByteArray read(const QString &path) {
    QFile f(path); return f.open(QIODevice::ReadOnly)?f.readAll():QByteArray();
}
}
int verifyOptionalBuilds(Shell &shell,Engine &active,const QString &executable,const QString &directory)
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
    shell.analysisDock->show(); shell.analysisDock->raise(); QTest::qWait(100);
    QStringList script,segments;
    auto caps=[&](Engine &e) { return e.stateValues.value("capabilities").toObject(); };
    auto manualReachable=[&](const QString &id) {
        const auto *spec=Actions::find(id);
        const QUrl url(Actions::manualUrl(*spec,Actions::documentationRoot()));
        return read(url.toLocalFile()).contains(("name=\""+url.fragment()+"\"").toUtf8());
    };
    auto button=[&](const QString &id) { return shell.findChild<QPushButton *>("optionalControl_"+id); };
    // The build: no METIS library and not the MPI version.
    check(!caps(active).value("metis_partitioning").toBool() && caps(active).value("metis_partitioning_reason").toString().contains("METIS") &&
          !caps(active).value("mpi").toBool() && caps(active).value("mpi_reason").toString().contains("MPI"),"capabilities match the build: no METIS, no MPI");
    // METIS controls are disabled with the reason; the typed command shows why.
    struct Metis { QString id,typedCommand; };
    for(const auto &m : QList<Metis>{{"analysis.metis","metis 2"},{"analysis.kmetis","kmetis 2"},{"analysis.body_metis","body_metis 2"},
                                     {"analysis.metis_readjust","metis_readjust 2"},{"analysis.ometis","ometis"},{"hessian.metis_factor","metis_factor"}}) {
        auto b=button(m.id);
        check(b && !b->isEnabled() && b->toolTip().contains("METIS") && manualReachable(m.id),m.id+": disabled with the published METIS reason and a reachable manual");
        check(!shell.runAction(m.id,Actions::defaults(*Actions::find(m.id)),"Unavailable"),m.id+": refused before dispatch");
        const auto o=second.stdoutBytes.size(),e=second.stderrBytes.size();
        check(typed(second,m.typedCommand),m.id+": typed "+m.typedCommand+" returns to the prompt");
        const auto said=second.stdoutBytes.mid(o)+second.stderrBytes.mid(e);
        save(QString(m.id).replace('.','-')+"-typed.txt",said);
        check(said.contains("not compiled with METIS"),m.id+": the engine says METIS is not compiled in: "+QString::fromUtf8(said.trimmed().left(120)));
        check(Actions::find(m.id)->commandTemplate.section(' ',0,0)==m.typedCommand.section(' ',0,0),m.id+": the control sends the same command word");
    }
    {
        auto b=button("parallel.repartition");
        check(b && !b->isEnabled() && b->toolTip().contains("MPI") && manualReachable("parallel.repartition"),"repartition disabled with the published MPI reason");
        check(!shell.runAction("parallel.repartition",{},"Unavailable"),"repartition refused before dispatch");
        const auto e=second.stderrBytes.size();
        check(typed(second,"repartition") && second.stderrBytes.mid(e).contains("5005"),"typed repartition: warning 5005 (MPI only)");
    }
    // parallel_exec and task_exec run on task 0 in this build.
    auto formRun=[&](const QString &name,const QString &id,const QMap<QString,QString> &values,const QString &command) {
        auto b=button(id);
        check(b && b->isEnabled() && manualReachable(id),name+": enabled control with reachable manual");
        if(!b) return QByteArray();
        if(auto scroll=shell.analysisDock->findChild<QScrollArea *>()) scroll->ensureWidgetVisible(b);
        QTest::mouseClick(b,Qt::LeftButton); QTest::qWait(40);
        ActionForm *form=nullptr;
        for(auto child:shell.children()) if(child->objectName()=="actionForm_"+id)
            if(auto found=dynamic_cast<ActionForm *>(child); found && found->isVisible()) form=found;
        if(!form) { check(false,name+": production form opens"); return QByteArray(); }
        for(auto i=values.begin();i!=values.end();++i) form->setValue(i.key(),i.value());
        check(form->command()==command,name+": exact preview "+command);
        const auto a=active.stdoutBytes.size(),b2=second.stdoutBytes.size();
        QTest::mouseClick(form->findChild<QPushButton *>("runButton"),Qt::LeftButton);
        script<<command;
        check(settle(active) && typed(second,command),name+": control and typed complete");
        const auto ga=withoutHistoryDumps(shell,active.stdoutBytes.mid(a),0,true);
        save(name+"-gui-out.txt",ga);
        check(ga==second.stdoutBytes.mid(b2) && !ga.trimmed().isEmpty(),name+": identical printed output");
        segments<<name;
        return ga;
    };
    const auto all=formRun("parallel-exec","parallel.parallel_exec",{{"command","printf \"task %d energy %.17g\\n\", 0, total_energy"}},
                           "parallel_exec \"printf \\\"task %d energy %.17g\\\\n\\\", 0, total_energy\"");
    const auto one=formRun("task-exec","parallel.task_exec",{{"command","printf \"task %d energy %.17g\\n\", 0, total_energy"}},
                           "task_exec 0,\"printf \\\"task %d energy %.17g\\\\n\\\", 0, total_energy\"");
    {
        const auto b=second.stdoutBytes.size();
        check(typed(second,"exec \"printf \\\"task %d energy %.17g\\\\n\\\", 0, total_energy\"") && second.stdoutBytes.mid(b)==all && all==one,
              "parallel_exec and task_exec print what exec prints (task 0 only)");
        const auto e=second.stderrBytes.size();
        check(typed(second,"task_exec 1,\"print 1\"") && second.stderrBytes.mid(e).contains("3169"),"typed task_exec 1: error 3169 (only task 0 without MPI)");
    }
    // mpi_task is an element attribute of the demonstrated expression builder.
    {
        bool known=false;
        for(const auto &a : Authoring::Expressions::attributes()) if(a.name=="mpi_task") known=true;
        const auto path=out.filePath("mpi-task.txt");
        check(known && typed(active,"print vertex[1].mpi_task >>> "+Actions::quoteString(path)) && read(path).trimmed()=="0",
              "mpi_task: expression builder attribute, 0 in this build");
    }
    const auto revision=active.stateRevision;
    shell.renderAnalysis(); shell.renderAnalysis(); QTest::qWait(150);
    check(active.stateRevision==revision,"refresh inert");
    check(typed(active,"showq") && typed(second,"showq"),"publish real surface for visual evidence");
    shell.analysisDock->raise();
    if(auto scroll=shell.analysisDock->findChild<QScrollArea *>()) scroll->ensureWidgetVisible(button("parallel.task_exec"));
    QTest::qWait(200);
    check(shell.grab().save(out.filePath("optional-builds-window.png")),"optional build controls screenshot saved");
    check(!second.hasExited(),"independent engine survived every command");

    script<<"q"<<"q";
    check(save("replay.cmd",script.join('\n').toUtf8()+"\n"),"CLI replay saved");
    QProcess cli; cli.setWorkingDirectory(root.absolutePath());
    cli.start(root.filePath("bin/evolver.exe"),{"-p1",root.filePath("fe/cube.fe")});
    check(cli.waitForStarted(5000),"fresh CLI at identical p1");
    cli.write(script.join('\n').toUtf8()+"\n"); cli.closeWriteChannel();
    const bool ended=wait([&] { return cli.state()==QProcess::NotRunning; },60000);
    if(!ended) { cli.kill(); cli.waitForFinished(5000); }
    const auto cliOut=cli.readAllStandardOutput();
    save("cli-stdout.txt",cliOut); save("cli-stderr.txt",cli.readAllStandardError());
    check(ended && cli.exitCode()==0,"fresh CLI replay successful");
    for(const auto &name : segments) {
        bool same=true; int lines=0;
        for(const auto &line : read(out.filePath(name+"-gui-out.txt")).split('\n')) {
            const auto t=line.trimmed();
            if(t.isEmpty()) continue;
            ++lines; same &= cliOut.contains(t);
        }
        check(same && lines>0,name+": every printed line ("+QString::number(lines)+") also printed by fresh CLI");
    }
    shell.grab().save(out.filePath("window.png"));
    save("stdout.txt",active.stdoutBytes); save("stderr.txt",active.stderrBytes);
    save("typed-stdout.txt",second.stdoutBytes); save("typed-stderr.txt",second.stderrBytes);
    second.stop(); QTest::qWait(200);
    log<<"checks "<<count<<"\nRESULT "<<(passed?"PASS":"FAIL")<<'\n';
    return passed?0:1;
}
