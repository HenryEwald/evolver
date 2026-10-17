// D-204: live geometry. A long command redraws the real viewport while it
// runs, the final boundary frame replaces the live one, Stop still works
// mid-stream, and the numbers match a fresh plain CLI.
#include "engine.h"
#include "shell.h"
#include "viewport.h"
#include <QAction>
#include <QCheckBox>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QLineEdit>
#include <QProcess>
#include <QProcessEnvironment>
#include <QRegularExpression>
#include <QSet>
#include <QTextStream>
#include <QWindow>
#include <QtTest/QTest>
#include <cmath>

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
    // engine is busy.
    const auto liveBefore=engine.provisionalSnapshots;
    const auto stateBefore=engine.stateRevision;
    QSet<int> shownWhileBusy;int liveDraws=0;bool sawLabel=false,grabbed=false,staleState=true;
    qint64 longestGap=0;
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
            // The frame's own revision: the boundary's state snapshot can be
            // read in the same wait, before its final frame completes.
            staleState&=engine.geometryStateRevision==stateBefore;
            if(!grabbed&&shell.viewport->snapshot().facets.size()==24*256) {
                grabbed=shell.viewport->grabFramebuffer().save(out.filePath("live-frame.png"));
            }
        }
    }
    const auto runMs=run.elapsed();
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
    check(longestGap<100,"GUI event loop stays responsive during live frames (gap under 100 ms)");
    check(!engine.geometryProvisional&&!shell.viewport->liveFrame,"final boundary frame replaces the live frame");
    check(engine.stateRevision>stateBefore&&facets()==24*256&&shell.viewport->snapshot().facets.size()==24*256,"final state and frame show the refined surface");
    shell.viewport->grabFramebuffer().save(out.filePath("final-frame.png"));
    const double gui=energy();

    // Stop mid-stream: the cancelled boundary publishes no final frame, the
    // last live frame stays labelled, and the next command clears it.
    const auto liveStop=engine.provisionalSnapshots;
    type("g 100000");
    run.restart();
    while(engine.provisionalSnapshots==liveStop&&run.elapsed()<30000) QTest::qWait(10);
    check(engine.busy()&&engine.provisionalSnapshots>liveStop,"live frames arrive during an open-ended run");
    if(auto stop=shell.findChild<QAction *>("stopAction")) stop->trigger();
    check(settle(),"Stop ends the run at a safe point");
    check(engine.geometryProvisional&&shell.viewport->liveFrame,"stopped run keeps its last live frame labelled");
    type("g 1");
    check(settle()&&!engine.geometryProvisional&&!shell.viewport->liveFrame,"next completed command restores a final frame");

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
