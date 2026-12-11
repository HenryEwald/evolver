// Phase 22: keyboard-only journeys, responsiveness during long solves and
// heavy output, small-model state latency, orbit frame rate, bounded queues
// and memory, and CLI versus bridge timing, measured against the GUI_PLAN
// section 6 targets on the named fixtures (D-137).
#include "actions.h"
#include "engine.h"
#include "selection.h"
#include "shell.h"
#include "viewport.h"
#include <QAction>
#include <QApplication>
#include <QDir>
#include <QDockWidget>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenuBar>
#include <QPlainTextEdit>
#include <QProcess>
#include <QPushButton>
#include <QSpinBox>
#include <QTextStream>
#include <QTimer>
#include <QToolBar>
#include <QWindow>
#include <QtTest/QTest>
#include <algorithm>
#ifdef Q_OS_WIN
#include <windows.h>
#include <psapi.h>
#endif

namespace {
QByteArray read(const QString &path) {
    QFile f(path); return f.open(QIODevice::ReadOnly)?f.readAll():QByteArray();
}
#ifdef Q_OS_WIN
double workingSetMB(qint64 pid)
{
    HANDLE h=OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,FALSE,DWORD(pid));
    if(!h) return -1;
    PROCESS_MEMORY_COUNTERS pmc; pmc.cb=sizeof(pmc);
    double mb=-1;
    if(K32GetProcessMemoryInfo(h,&pmc,sizeof(pmc))) mb=double(pmc.WorkingSetSize)/1048576.0;
    CloseHandle(h);
    return mb;
}
#else
double workingSetMB(qint64 pid)
{
    QFile status(QStringLiteral("/proc/%1/status").arg(pid));
    if(!status.open(QIODevice::ReadOnly)) return -1;
    const QList<QByteArray> lines=status.readAll().split('\n');
    for(const QByteArray &line:lines) {
        if(line.startsWith("VmRSS:")) return line.mid(6).trimmed().split(' ').value(0).toDouble()/1024.0;
    }
    return -1;
}
#endif
double median(QList<double> v) { if(v.isEmpty()) return -1; std::sort(v.begin(),v.end()); return v.at(v.size()/2); }
double maximum(const QList<double> &v) { return v.isEmpty()?-1:*std::max_element(v.begin(),v.end()); }
}
int verifyUsability(Shell &shell,Engine &active,const QString &executable,const QString &directory)
{
    QDir().mkpath(directory); const QDir out(QFileInfo(directory).absoluteFilePath());
    QFile checks(out.filePath("checks.txt"));
    if(!checks.open(QIODevice::WriteOnly|QIODevice::Text)) return 2;
    QTextStream log(&checks); bool passed=true; int count=0;
    QFile measures(out.filePath("measurements.txt"));
    measures.open(QIODevice::WriteOnly|QIODevice::Text);
    QTextStream m(&measures);
    auto check=[&](bool ok,const QString &name) {
        ++count; log<<(ok?"PASS ":"FAIL ")<<name<<'\n'; log.flush(); passed &= ok;
    };
    auto measure=[&](const QString &name,double value,const QString &unit,const QString &target) {
        m<<name<<" "<<QString::number(value,'f',2)<<" "<<unit<<(target.isEmpty()?QString():"  target "+target)<<'\n'; m.flush();
    };
    auto wait=[&](auto condition,int limit=120000) {
        QElapsedTimer t; t.start();
        while(!condition() && t.elapsed()<limit) QTest::qWait(5);
        return condition();
    };
    auto settle=[&](Engine &e) {
        return wait([&] { return e.ready && !e.busy() && e.inputContext().isEmpty(); }) &&
               (QTest::qWait(120),e.ready && !e.busy());
    };
    auto typed=[&](Engine &e,const QString &text) {
        if(!e.submit(text)) { log<<"NOTE submit refused: "<<text<<" ready="<<e.ready<<" busy="<<e.busy()<<" context="<<e.inputContext()<<" prompt="<<e.promptFor()<<Qt::endl; return false; }
        if(!settle(e)) { log<<"NOTE did not settle: "<<text<<" context="<<e.inputContext()<<" prompt="<<e.promptFor()<<Qt::endl; return false; }
        return true;
    };
    check(settle(active),"real engine ready");
    check(shell.isVisible() && shell.windowHandle()->isExposed(),"real Qt window exposed off desktop");
    check(shell.viewport->isValid(),"real GPU context");
    log<<"renderer "<<shell.viewport->renderer<<"\nGL "<<shell.viewport->version<<'\n';
    m<<"renderer "<<shell.viewport->renderer<<"\nGL "<<shell.viewport->version<<'\n';
    const QDir root(active.workingDirectory());
    shell.activateWindow(); shell.raise();
    check(QTest::qWaitForWindowActive(&shell,5000),"main window active for keyboard input");

    // ---- 1. Keyboard-only: every toolbar operation has a shortcut ---------
    for(auto *bar : shell.findChildren<QToolBar *>())
        for(auto *a : bar->actions()) {
            if(a->isSeparator() || a->objectName().isEmpty() || a->objectName()=="forceTerminateAction") continue;
            check(!a->shortcut().isEmpty() || a->menu(),QString("toolbar %1 has a shortcut: %2").arg(a->objectName(),a->shortcut().toString()));
        }
    bool menusMnemonic=true;
    for(auto *a : shell.menuBar()->actions()) if(a->menu() && !a->text().contains('&')) menusMnemonic=false;
    check(menusMnemonic,"every menu has an Alt mnemonic");
    // Novice: the action search (Ctrl+Shift+A) finds and runs an operation.
    const auto rev0=active.stateRevision;
    QTest::keyClick(&shell,Qt::Key_A,Qt::ControlModifier|Qt::ShiftModifier); QTest::qWait(150);
    auto *search=shell.findChild<QDialog *>("actionSearch");
    check(search && search->isVisible(),"Ctrl+Shift+A opens the action search");
    if(search) {
        auto *filter=search->findChild<QLineEdit *>("actionSearchFilter");
        QTest::keyClicks(filter,"Run iterations"); QTest::qWait(100);
        QTest::keyClick(filter,Qt::Key_Return); QTest::qWait(200);
    }
    ActionForm *goForm=nullptr;
    for(auto *child : shell.children()) if(child->objectName()=="actionForm_evolve.go")
        if(auto *f=dynamic_cast<ActionForm *>(child); f && f->isVisible()) goForm=f;
    check(goForm!=nullptr,"Enter opens the Run iterations form");
    if(goForm) { goForm->activateWindow(); QTest::qWait(100); QTest::keyClick(goForm,Qt::Key_Return); }
    check(wait([&] { return active.stateRevision>rev0; }) && settle(active),"Enter in the form runs it");
    // Step, Run, Refine, Stop by their shortcuts.
    auto shortcut=[&](const QKeySequence &key,const QString &name) {
        const auto before=active.stateRevision;
        shell.activateWindow(); QTest::qWait(50);
        QTest::keySequence(&shell,key);
        check(wait([&] { return active.stateRevision>before; }) && settle(active),name+" runs by "+key.toString());
    };
    shortcut(QKeySequence(Qt::Key_F10),"Step");
    shortcut(QKeySequence(Qt::Key_F5),"Run");
    shortcut(QKeySequence("Ctrl+R"),"Refine");
    check(active.stateValues.value("counts").toObject().value("facets").toString()=="96","Refine by keyboard gives 96 facets");
    // Expert: the console (Ctrl+L) takes typed commands.
    QTest::keyClick(&shell,Qt::Key_L,Qt::ControlModifier); QTest::qWait(100);
    auto *input=qobject_cast<QLineEdit *>(QApplication::focusWidget());
    check(input && input==shell.input,"Ctrl+L focuses the console input");
    if(input) {
        const auto before=active.stateRevision;
        QTest::keyClicks(input,"g 3"); QTest::keyClick(input,Qt::Key_Return);
        check(wait([&] { return active.stateRevision>before; }) && settle(active),"a typed command runs from the console");
    }
    // Long run, then Stop by Shift+F5.
    {
        shell.activateWindow(); QTest::qWait(50);
        auto *spin=shell.findChild<QSpinBox *>("runCount");
        spin->setFocus(); spin->selectAll(); QTest::keyClicks(spin,"100000"); QTest::qWait(50);
        check(spin->value()==100000,"run count typed: 100000");
        QTest::keySequence(&shell,QKeySequence(Qt::Key_F5));
        check(wait([&] { return active.busy(); },10000),"F5 starts the long run");
        QTest::qWait(300);
        QElapsedTimer t; t.start();
        QTest::keySequence(&shell,QKeySequence(Qt::SHIFT|Qt::Key_F5));
        const double handling=t.nsecsElapsed()/1e6;
        check(settle(active),"Shift+F5 stops the long run");
        const double cancel=t.nsecsElapsed()/1e6;
        measure("keyboard_stop_gui_handling",handling,"ms","< 100");
        measure("keyboard_stop_engine_cancellation",cancel,"ms","reported");
        check(handling<100,"Stop shortcut handled in the GUI within 100 ms");
        spin->setValue(10);
    }

    // ---- 2. Small-model state latency (cube.fe, 24 facets) ---------------
    check(typed(active,"load "+Actions::quoteString(root.filePath("fe/cube.fe"))),"cube loaded");
    {
        QList<double> finished,state,geometry,painted;
        for(int i=0;i<15;++i) {
            const auto rev=active.stateRevision; const auto geo=active.geometrySnapshots; const auto frames=shell.viewport->frames;
            QElapsedTimer t; t.start();
            check(active.submit("g 1"),"g 1 submitted");
            wait([&] { return !active.busy() && active.ready; }); finished<<t.nsecsElapsed()/1e6;
            wait([&] { return active.stateRevision>rev; }); state<<t.nsecsElapsed()/1e6;
            wait([&] { return active.geometrySnapshots>geo; },5000); geometry<<t.nsecsElapsed()/1e6;
            wait([&] { return shell.viewport->frames>frames; },5000); painted<<t.nsecsElapsed()/1e6;
            settle(active);
        }
        measure("small_state_command_finished_median",median(finished),"ms","");
        measure("small_state_published_median",median(state),"ms","< 250");
        measure("small_state_published_max",maximum(state),"ms","< 250");
        measure("small_geometry_published_median",median(geometry),"ms","");
        measure("small_painted_median",median(painted),"ms","");
        measure("small_painted_max",maximum(painted),"ms","");
        check(maximum(state)<250,"small-model state within 250 ms of each command (max)");
    }

    // ---- 3. Orbit frame rate on the typical dataset (cube r4) ------------
    check(typed(active,"r") && typed(active,"r") && typed(active,"r") && typed(active,"r"),"typical dataset: cube refined 4 times");
    const auto typicalFacets=active.stateValues.value("counts").toObject().value("facets").toString();
    m<<"typical_facets "<<typicalFacets<<'\n';
    check(typicalFacets=="6144","typical dataset has 6144 facets");
    check(typed(active,"showq") && wait([&] { return shell.viewport->hasSnapshot(); },10000),"typical geometry published");
    {
        QTest::qWait(300);
        const int frames0=shell.viewport->frames;
        QElapsedTimer t; t.start();
        while(t.elapsed()<3000) { shell.viewport->orbit(4,1); QTest::qWait(1); }
        const double fps=(shell.viewport->frames-frames0)/(t.nsecsElapsed()/1e9);
        measure("typical_orbit_fps",fps,"frames/s",">= 30");
        m<<"typical_triangles "<<shell.viewport->paintedTriangles()<<'\n';
        check(fps>=30,"orbit at 30 frames/s or better on the typical dataset");
    }
    // CLI versus bridge timing of g 20 on the typical dataset.
    {
        QElapsedTimer t; t.start();
        check(typed(active,"g 20"),"bridge g 20 on the typical dataset");
        const double bridge=t.nsecsElapsed()/1e6-120; // settle waits 120 ms after completion
        measure("bridge_g20_typical_autodisplay_on",bridge,"ms","reported");
        check(typed(active,"autodisplay off"),"autodisplay off for the solver-only timing");
        t.restart();
        check(typed(active,"g 20"),"bridge g 20 with autodisplay off");
        measure("bridge_g20_typical_autodisplay_off",t.nsecsElapsed()/1e6-120,"ms","reported");
        check(typed(active,"autodisplay on"),"autodisplay on again");
        auto cliTime=[&](const QString &commands) {
            QProcess cli; cli.setWorkingDirectory(root.absolutePath());
            QElapsedTimer c; c.start();
            cli.start(root.filePath("bin/evolver.exe"),{"-p1",root.filePath("fe/cube.fe")});
            cli.waitForStarted(5000); cli.write(commands.toUtf8()); cli.closeWriteChannel();
            cli.waitForFinished(300000);
            return c.nsecsElapsed()/1e6;
        };
        const double without=cliTime("r\nr\nr\nr\nq\nq\n"),with=cliTime("r\nr\nr\nr\ng 20\nq\nq\n");
        measure("cli_g20_typical",with-without,"ms","reported");
    }

    // ---- 4. Large model: responsiveness during a long solve and output ---
    check(typed(active,"r") && typed(active,"r"),"large dataset: cube refined 6 times");
    const auto largeFacets=active.stateValues.value("counts").toObject().value("facets").toString();
    m<<"large_facets "<<largeFacets<<'\n';
    check(largeFacets=="98304","large dataset has 98304 facets");
    QString stressConsole;
    auto responsiveness=[&](const QString &name,const QString &command,bool stop) {
        const auto consoleOutput=active.output;
        QList<double> consoleTimes;
        active.output=[&](const QString &text) {
            if(!stop) stressConsole+=text;
            QElapsedTimer c; c.start();
            if(consoleOutput) consoleOutput(text);
            consoleTimes<<c.nsecsElapsed()/1e6;
        };
        QList<double> gaps; QElapsedTimer tick; tick.start();
        QTimer timer; timer.setInterval(10);
        QObject::connect(&timer,&QTimer::timeout,[&] { gaps<<tick.nsecsElapsed()/1e6; tick.restart(); });
        timer.start();
        QElapsedTimer whole; whole.start();
        check(active.submit(command),name+": "+command+" submitted");
        double handling=-1,cancel=-1;
        if(stop) {
            wait([&] { return active.busy(); },10000); QTest::qWait(1500);
            QElapsedTimer s; s.start();
            shell.findChild<QAction *>("stopAction")->trigger();
            handling=s.nsecsElapsed()/1e6;
            wait([&] { return !active.busy() && active.ready; },120000);
            cancel=s.nsecsElapsed()/1e6;
        } else wait([&] { return !active.busy() && active.ready; },300000);
        const double total=whole.nsecsElapsed()/1e6;
        settle(active);
        // stdout and completion use separate channels. Keep measuring and
        // capturing through the final drain, not just the control boundary.
        timer.stop();
        active.output=consoleOutput;
        // A 10 ms timer: the largest gap is the longest the event loop was blocked.
        measure(name+"_event_loop_max_gap",maximum(gaps),"ms","< 100");
        measure(name+"_event_loop_median_gap",median(gaps),"ms","");
        measure(name+"_wall",total,"ms","reported");
        measure(name+"_console_insert_max",maximum(consoleTimes),"ms","reported");
        double consoleTotal=0;
        for(double value : consoleTimes) consoleTotal+=value;
        measure(name+"_console_insert_total",consoleTotal,"ms","reported");
        if(stop) {
            measure(name+"_stop_gui_handling",handling,"ms","< 100");
            measure(name+"_engine_cancellation",cancel,"ms","reported");
            check(handling<100,name+": Stop handled in the GUI within 100 ms");
        }
        check(maximum(gaps)<100,name+": GUI event loop never blocked 100 ms");
        return total;
    };
    responsiveness("large_long_solve","g 1000",true);
    {
        const auto blocks0=shell.transcript->document()->blockCount();
        responsiveness("large_output_stress","list vertices",false);
        const auto blocks=shell.transcript->document()->blockCount();
        m<<"transcript_blocks "<<blocks<<" (maximum 2000)\n";
        QPlainTextEdit reference;
        reference.setMaximumBlockCount(2000);
        reference.setPlainText(stressConsole);
        for(const auto &item : {qMakePair(QString("console-expected.txt"),reference.toPlainText()),
                               qMakePair(QString("console-actual.txt"),shell.transcript->toPlainText())}) {
            QFile f(out.filePath(item.first));
            if(f.open(QIODevice::WriteOnly)) f.write(item.second.toUtf8());
        }
        // The console holds back a final newline (no blank line at the end,
        // 2026-12-11), so it keeps one more earlier line than the reference.
        QString expected=reference.toPlainText();
        if(shell.transcript->property("consoleHeldNewline").toBool() && expected.endsWith('\n')) expected.chop(1);
        check(blocks<=2000 && blocks>=blocks0 &&
              shell.transcript->toPlainText().endsWith(expected),
              "transcript keeps the exact last 2000 blocks under heavy output");
        m<<"engine_stdout_bytes "<<active.stdoutBytes.size()<<" dropped "<<active.stdoutDropped<<'\n';
    }
    // Paged element tables and bounded memory.
    {
        check(shell.requestElementPage(ElementKey::Facet,90000) && wait([&] {
            return shell.browsePage.value("type").toString()=="facet" && shell.browsePage.value("offset").toString()=="90000"; },10000),
            "element browser pages the large model");
        const auto n=shell.browsePage.value("elements").toArray().size();
        m<<"element_page_entries "<<n<<" (page size "<<Shell::browsePageSize<<")\n";
        check(n>0 && n<=Shell::browsePageSize,"an element page holds at most one page");
        const double gui=workingSetMB(QCoreApplication::applicationPid()),eng=workingSetMB(active.childProcessId());
        measure("large_gui_working_set",gui,"MB","reported");
        measure("large_engine_working_set",eng,"MB","reported");
        check(gui>0 && eng>0,"working sets measured");
        m<<"geometry_bytes "<<active.geometryBytes.size()<<'\n';
    }
    check(typed(active,"load "+Actions::quoteString(root.filePath("fe/cube.fe"))),"back to the small model");

    // ---- 5. DPI and layout: child GUI processes at three scale factors ---
    for(const auto &scale : QStringList{"1","1.5","2"}) {
        QProcess child;
        auto env=QProcessEnvironment::systemEnvironment(); env.insert("QT_SCALE_FACTOR",scale);
        child.setProcessEnvironment(env); child.setWorkingDirectory(root.absolutePath());
        const auto dir=out.filePath("layout-"+scale);
        child.start(QCoreApplication::applicationFilePath(),{"-qwindowgeometry","1400x900+-4000+-4000",
            "--engine",executable,"--model","fe/cube.fe","--directory",".","--verify-layout",dir});
        const bool done=child.waitForStarted(10000) && child.waitForFinished(120000);
        if(!done) { child.kill(); child.waitForFinished(5000); }
        const auto text=read(QDir(dir).filePath("checks.txt"));
        for(const auto &line : text.split(char(10)))
            if(line.startsWith("visible text buttons") || line.startsWith("scale") || line.startsWith("dock tabs")) m<<"layout "<<scale<<": "<<line<<Qt::endl;
        check(done && child.exitCode()==0 && text.contains("RESULT PASS"),"layout at QT_SCALE_FACTOR "+scale+" passes");
    }
    shell.grab().save(out.filePath("window.png"));
    QFile so(out.filePath("stdout.txt")); if(so.open(QIODevice::WriteOnly)) so.write(active.stdoutBytes);
    QFile se(out.filePath("stderr.txt")); if(se.open(QIODevice::WriteOnly)) se.write(active.stderrBytes);
    log<<"checks "<<count<<"\nRESULT "<<(passed?"PASS":"FAIL")<<'\n';
    return passed?0:1;
}
