// D-204: live geometry. A long command redraws the real viewport while it
// runs, the final boundary frame replaces the live one, Stop still works
// mid-stream, and the numbers match a fresh plain CLI.
#include "engine.h"
#include "feedback.h"
#include "refreshprobe.h"
#include "tutorial/lessonmap.h"
#include "shell.h"
#include "viewport.h"
#include <algorithm>
#include <QAction>
#include <QCheckBox>
#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QGuiApplication>
#include <QLineEdit>
#include <QProcess>
#include <QProcessEnvironment>
#include <QRegularExpression>
#include <QSet>
#include <QTextStream>
#include <QTimer>
#include <QToolButton>
#include <functional>
#include <QWindow>
#include <QtTest/QTest>
#include <cmath>

// FIX-113: the gap between two filtered events is charged to the earlier
// event's receiver and type (its delivery plus anything it ran inline).
struct EventTrace:QObject {
    QElapsedTimer clock; qint64 last=-1,beat=-1; QString what; QStringList slow,window;
    QTimer heart;
    EventTrace() { heart.setTimerType(Qt::PreciseTimer); heart.setInterval(2);
        QObject::connect(&heart,&QTimer::timeout,[this] { const auto now=clock.elapsed();
            if(beat>=0&&now-beat>=30) slow<<QString("gap %1 ms at %2: %3").arg(now-beat).arg(now).arg(window.join(" | "));
            beat=now; window.clear(); }); }
    void start() { clock.start(); heart.start(); }
    bool eventFilter(QObject *o,QEvent *e) override {
        const auto now=clock.elapsed();
        if(last>=0&&now-last>=10) window<<QString("%1 ms after %2").arg(now-last).arg(what);
        last=now; what=QString("%1(%2) type %3").arg(o->metaObject()->className(),o->objectName()).arg(int(e->type()));
        return false;
    }
};

int verifyLiveGeometry(Shell &shell,Engine &engine,const QString &directory)
{
    QDir out(directory);out.mkpath(".");
    QFile checks(out.filePath("checks.txt"));
    if(!checks.open(QIODevice::WriteOnly|QIODevice::Text))return 2;
    QTextStream log(&checks);bool passed=true;
    auto check=[&](bool ok,const QString &name){log<<(ok?"PASS ":"FAIL ")<<name<<'\n';log.flush();passed&=ok;};
    auto save=[&](const QString &name,const QByteArray &bytes){QFile f(out.filePath(name));return f.open(QIODevice::WriteOnly)&&f.write(bytes)==bytes.size();};
    auto settle=[&]{
        QElapsedTimer timer;timer.start();
        do {
            QTest::qWait(20);
            if(engine.failed||engine.finished)return false;
        }while((!engine.ready||engine.busy()||!shell.elementQueue.isEmpty()||shell.elementQueryInFlight)&&timer.elapsed()<90000);
        return engine.ready&&!engine.busy()&&!shell.elementQueryInFlight;
    };
    auto wait=[&](const std::function<bool()> &done,int ms){
        QElapsedTimer timer;timer.start();
        while(!done()&&timer.elapsed()<ms) QTest::qWait(20);
        return done();
    };
    auto facets=[&]{return engine.stateValues.value("counts").toObject().value("facets").toString().toInt();};
    auto energy=[&]{return engine.stateValues.value("total_energy").toString().toDouble();};
    auto type=[&](const QString &command){shell.input->setText(command);QTest::keyClick(shell.input,Qt::Key_Return);};
    check(QGuiApplication::platformName()=="windows"&&shell.windowHandle()&&shell.windowHandle()->isExposed()&&shell.frameGeometry().right()<0,"real native window exposed off desktop");
    check(shell.viewport->isValid()&&!shell.viewport->renderer.toLower().contains("software")&&!shell.viewport->renderer.toLower().contains("llvmpipe"),"real hardware OpenGL viewport");
    log<<"renderer "<<shell.viewport->renderer<<'\n';
    if(auto box=shell.findChild<QCheckBox *>("checkpointAutosaveEnabled"))box->setChecked(false);
    check(settle(),"initial engine ready");
    const auto model=QFileInfo("fe/cube.fe").absoluteFilePath();
    check(shell.runAction("startup.load",{{"path",model}},"Live geometry gate")&&settle(),"Open model loads cube.fe");
    check(engine.stateValues.value("capabilities").toObject().value("live_geometry").toBool(),"engine publishes the live_geometry capability");
    check(engine.haveGeometry&&!engine.geometryProvisional&&!shell.viewport->liveFrame,"loaded model shows a final frame");

    // A long command through the console: watch the real viewport while the
    // engine is busy. FIX-113 diagnosis: EVOLVER_LIVE_GEOMETRY_EDITOR_FIRST=1
    // builds the Editor workspace before this measured run.
    // FIX-113 trace (EVOLVER_LIVE_GEOMETRY_EDITOR_TRACE=1): from the build to
    // the end of the measured run, log heartbeat gaps of 30 ms or more with
    // the slow event deliveries inside them.
    EventTrace trace;
    if(qEnvironmentVariableIntValue("EVOLVER_LIVE_GEOMETRY_EDITOR_TRACE")) { QCoreApplication::instance()->installEventFilter(&trace); trace.start(); }
    if(qEnvironmentVariableIntValue("EVOLVER_LIVE_GEOMETRY_EDITOR_FIRST")) {
        QElapsedTimer build;build.start();
        const auto before=shell.viewport->size();
        shell.buildEditorWorkspace();
        log<<"editor build "<<build.elapsed()<<" ms\n";
        QTest::qWait(1);
        log<<"viewport "<<before.width()<<"x"<<before.height()<<" then "<<shell.viewport->width()<<"x"<<shell.viewport->height()<<" window "<<shell.width()<<"x"<<shell.height()<<"\n";
        QTest::qWait(qEnvironmentVariableIntValue("EVOLVER_LIVE_GEOMETRY_EDITOR_SETTLE"));
    }
    RefreshProbe::reset();
    // engine is busy.
    const auto liveBefore=engine.provisionalSnapshots;
    const auto stateBefore=engine.stateRevision;
    QSet<int> shownWhileBusy;int liveDraws=0;bool sawLabel=false,grabbed=false,staleState=true;
    qint64 longestGap=0;
    // D-259: the optional progress object on live frames.
    long progressFirst=-1,progressLast=-1;bool progressConsistent=true;QString progressSeen;
    QElapsedTimer run;run.start();
    type("r; r; r; r; g 300");
    QElapsedTimer gap;gap.start();
    while((!engine.busy()||engine.ready)&&run.elapsed()<5000) QTest::qWait(5);
    const bool started=engine.busy();
    quint64 lastShown=engine.geometrySnapshot;
    while(engine.busy()&&run.elapsed()<90000) {
        QTest::qWait(10);
        longestGap=std::max(longestGap,gap.restart()-10);
        if(engine.geometrySnapshot!=lastShown&&engine.geometryProvisional) {
            lastShown=engine.geometrySnapshot;++liveDraws;
            shownWhileBusy.insert(shell.viewport->snapshot().facets.size());
            sawLabel|=shell.viewport->liveFrame;
            const auto p=engine.liveProgress;
            if(p.contains("count")) {
                const long done=p.value("done").toString().toLong();
                progressConsistent&=p.value("count").toString()=="300"&&p.value("loop").toString()=="1"&&
                    p.value("depth").toString()=="1"&&done>=progressLast&&
                    std::abs(p.value("fraction").toString().toDouble()-done/300.0)<1e-12&&!p.value("energy").toString().isEmpty();
                if(progressFirst<0) progressFirst=done;
                progressLast=done;progressSeen=QJsonDocument(p).toJson(QJsonDocument::Compact);
            }
            // The frame's own revision: the boundary's state snapshot can be
            // read in the same wait, before its final frame completes.
            staleState&=engine.geometryStateRevision==stateBefore;
            if(!grabbed&&shell.viewport->snapshot().facets.size()==24*256) {
                grabbed=shell.viewport->grabFramebuffer().save(out.filePath("live-frame.png"));
            }
        }
    }
    const auto runMs=run.elapsed();
    QCoreApplication::instance()->removeEventFilter(&trace); trace.heart.stop();
    for(const auto &row:trace.slow) log<<"trace "<<row<<"\n";
    check(started,"console command started an execution");
    check(settle(),"long command completes");
    log<<"run "<<runMs<<" ms, live frames received "<<(engine.provisionalSnapshots-liveBefore)
       <<", drawn while busy "<<liveDraws<<", longest event-loop gap "<<longestGap<<" ms\n";
    check(engine.provisionalSnapshots-liveBefore>=2,"engine published at least two live frames during the run");
    check(liveDraws>=2,"viewport redrew live frames while the engine was busy");
    check(shownWhileBusy.contains(24*256),"viewport showed the refined surface before the command finished");
    check(sawLabel,"viewport labels a live frame");
    check(staleState,"live frames do not move the state revision");
    check(grabbed,"live frame captured from the real framebuffer");
    {
        // T3: where the measured run spent GUI time, slowest refresh probes first.
        auto rows=RefreshProbe::counts().keys();
        std::sort(rows.begin(),rows.end(),[](const QString &a,const QString &b) {
            return RefreshProbe::counts().value(a).ns>RefreshProbe::counts().value(b).ns; });
        for(const auto &row:rows.mid(0,12)) { const auto c=RefreshProbe::counts().value(row);
            log<<"probe "<<row<<" calls "<<c.calls<<" ms "<<c.ns/1000000<<"\n"; }
    }
    check(longestGap<100,"GUI event loop stays responsive during live frames (gap under 100 ms)");
    log<<"live progress: first done "<<progressFirst<<", last done "<<progressLast<<", last object "<<progressSeen<<"\n";
    check(progressFirst>=0&&progressLast>progressFirst&&progressConsistent,
          "live frames inside g 300 carry progress: count 300, loop 1, depth 1, done rising, fraction done/300 (D-259)");
    check(engine.liveProgress.isEmpty(),"the boundary clears the live progress");
    check(!engine.geometryProvisional&&!shell.viewport->liveFrame,"final boundary frame replaces the live frame");
    check(engine.stateRevision>stateBefore&&facets()==24*256&&shell.viewport->snapshot().facets.size()==24*256,"final state and frame show the refined surface");
    shell.viewport->grabFramebuffer().save(out.filePath("final-frame.png"));
    const double gui=energy();

    // Stop mid-stream: the cancelled boundary publishes no final frame, the
    // last live frame stays labelled, and the next command clears it.
    // T2: the Editor preview (built, not shown) receives every picture the
    // main view draws. Built after the measured run: building it leaves
    // 180-195 ms of deferred work that would land in that run (FIX-113).
    shell.buildEditorWorkspace();
    check(shell.editorPreview!=nullptr,"the Editor preview exists for the live-frame label checks");
    const auto liveStop=engine.provisionalSnapshots;
    // D-259: outside a lesson the shell's run pill shows a long command. Verify
    // routes turn feedback overlays off, so this part turns them on.
    auto *runPill=static_cast<Tutorial::Pill *>(shell.runPillWidget());
    check(runPill&&!runPill->isVisible(),"the run pill is hidden while overlays are off (every other route)");
    Feedback::setOverlaysEnabled(true);
    type("g 100000");
    run.restart();
    while(engine.provisionalSnapshots==liveStop&&run.elapsed()<30000) QTest::qWait(10);
    check(engine.busy()&&engine.provisionalSnapshots>liveStop,"live frames arrive during an open-ended run");
    check(engine.liveProgress.value("count").toString()=="100000"&&engine.liveProgress.value("loop").toString()=="1",
          "g 100000 publishes its count in the live progress (D-259)");
    const bool pillUp=runPill&&wait([&]{ return runPill->isVisible()&&runPill->ringShown()&&runPill->ringFraction()>0; },8000);
    check(pillUp&&runPill->text().startsWith("Running g"),
          "outside a lesson the run pill shows \""+(runPill?runPill->text():QString())+"\" with its progress ring");
    {
        const QRect pr=runPill->geometry();
        check(shell.width()-pr.right()-1==18&&shell.height()-pr.bottom()-1==18,"the run pill sits 18 px from the lower right corner");
        QTest::mouseClick(runPill->expandButton(),Qt::LeftButton);
        check(runPill->expanded()&&wait([&]{ return runPill->detailText().contains("/ 100000"); },5000),
              "the run pill expands into the run details: "+runPill->detailText());
        shell.grab().save(out.filePath("run-pill-expanded.png"));
    }
    if(auto stop=shell.findChild<QAction *>("stopAction")) stop->trigger();
    check(settle(),"Stop ends the run at a safe point");
    check(runPill&&wait([&]{ return !runPill->isVisible(); },3000),"the run pill hides when the run ends");
    Feedback::setOverlaysEnabled(false);
    check(engine.geometryProvisional&&shell.viewport->liveFrame,"stopped run keeps its last live frame labelled");
    // T2: the Editor preview draws the same picture, so it carries the same label.
    check(shell.editorPreview&&shell.editorPreview->liveFrame,"the Editor preview labels the stopped run's live frame too");
    type("g 1");
    check(settle()&&!engine.geometryProvisional&&!shell.viewport->liveFrame,"next completed command restores a final frame");
    check(shell.editorPreview&&!shell.editorPreview->liveFrame,"the Editor preview drops the live label with the final frame");

    QProcess cli;cli.setWorkingDirectory(QDir::currentPath());
    auto environment=QProcessEnvironment::systemEnvironment();environment.insert("EVOLVERPATH",engine.searchPath());cli.setProcessEnvironment(environment);
    const auto executable=QFileInfo(engine.executablePath()).dir().filePath("evolver.exe");
    cli.start(executable,{"-p1","-x",model});
    const bool cliStarted=cli.waitForStarted(5000);
    if(cliStarted) {
        cli.write("r; r; r; r; g 300\nprintf \"LIVE_ENERGY %.17g\\n\",total_energy\nq\nq\n");
        cli.closeWriteChannel();
    }
    bool done=cliStarted&&cli.waitForFinished(90000);
    if(!done){cli.kill();cli.waitForFinished(5000);}
    const auto output=cli.readAllStandardOutput();
    save("cli-stdout.txt",output);save("cli-stderr.txt",cli.readAllStandardError());
    check(done&&cli.exitStatus()==QProcess::NormalExit&&cli.exitCode()==0,"independent plain CLI run completes");
    const auto match=QRegularExpression("LIVE_ENERGY ([0-9.eE+-]+)").match(QString::fromUtf8(output));
    check(match.hasMatch()&&std::abs(gui-match.captured(1).toDouble())<=1e-12*std::abs(gui),"GUI energy with live frames matches plain CLI at 1e-12");
    log<<"gui energy "<<QString::number(gui,'g',17)<<" cli "<<(match.hasMatch()?match.captured(1):QString("none"))<<'\n';
    save("stdout.txt",engine.stdoutBytes);save("stderr.txt",engine.stderrBytes);save("events.jsonl",engine.records.join('\n').toUtf8());
    engine.stop();QElapsedTimer closing;closing.start();while(!engine.finished&&closing.elapsed()<10000)QTest::qWait(20);
    check(engine.finished&&!engine.failed,"clean acknowledged engine shutdown");
    shell.hide();log<<"RESULT "<<(passed?"PASS":"FAIL")<<'\n';return passed?0:1;
}
