#include "engine.h"
#include "shell.h"
#include "viewport.h"
#include <QApplication>
#include <QLineEdit>
#include <QFile>
#include <QFileInfo>
#include <QDir>
#include <QTextStream>
#include <QJsonDocument>
#include <QJsonArray>
#include <QElapsedTimer>
#include <QOpenGLContext>
#include <QAction>
#include <QScreen>
#include <QWindow>
#include <QtTest/QTest>
#include <cmath>
#ifdef Q_OS_WIN
#include <windows.h>
#endif
int verifyBridge(Shell &shell,Engine &engine,const QString &directory)
{
    QDir().mkpath(directory); QFile checks(directory+"/checks.txt");
    if(!checks.open(QIODevice::WriteOnly|QIODevice::Text)) return 2;
    QTextStream log(&checks); bool passed=true;
    auto check=[&](bool ok,const QString &name) {
        log<<(ok?"PASS ":"FAIL ")<<name<<'\n'; log.flush(); passed&=ok;
    };
    auto wait=[&](auto condition) {
        QElapsedTimer timer; timer.start();
        while(!condition() && !engine.failed && timer.elapsed()<15000) QTest::qWait(20);
        return condition() && !engine.failed;
    };
    check(QGuiApplication::platformName()=="windows" && shell.windowHandle()->isExposed(),
          "real native Windows console exposed");
    check(shell.viewport->isValid() && shell.viewport->context()->isValid() &&
          shell.viewport->frames>0 && shell.viewport->failure.isEmpty(),"actual OpenGL widget drawing");
    log<<"GL renderer "<<shell.viewport->renderer<<" version "<<shell.viewport->version<<'\n';
    check(!shell.viewport->renderer.toLower().contains("software") &&
          !shell.viewport->renderer.toLower().contains("llvmpipe"),"hardware GL fixture (geometry phase 08)");
    if(!engine.ready && engine.boundary=="NO_MODEL") {
        shell.input->setText(QFileInfo("fe/cube.fe").absoluteFilePath());
        QTest::keyClick(shell.input,Qt::Key_Return);
        check(shell.input->text().isEmpty(),"console answers NO_MODEL filename prompt");
    }
    check(wait([&] { return engine.ready; }),"real engine startup at READY_MAIN");
    const QString load="load \"cube\"";
    shell.input->setText(load); QTest::keyClick(shell.input,Qt::Key_Return);
    check(wait([&] { return engine.ready; }),"real GUI load via interpreter loadjumpbuf");
    if(!engine.ready) {
        engine.stop(); wait([&] { return engine.finished; });
        log<<"RESULT FAIL\n"; return 1;
    }
    for(const auto &command : {"printf \"BRIDGE load %.17g\\n\",total_energy","g 10",
            "printf \"BRIDGE g10 %.17g\\n\",total_energy","r","g 10",
            "printf \"BRIDGE energy %.17g counts %d %d %d %d\\n\",total_energy,vertex_count,edge_count,facet_count,body_count",
            "v","C"}) {
        const auto before=engine.records.size();
        shell.input->setFocus(); shell.input->setText(command);
        QTest::keyClick(shell.input,Qt::Key_Return);
        check(shell.input->text().isEmpty(),QString("console submitted ")+command);
        check(wait([&] { return engine.ready && engine.records.size()>before; }),
              QString("verified completion ")+command);
        check(shell.input->hasFocus(),"output preserves input focus");
    }
    QTest::qWait(200); // transcript arrival is not a completion authority
    check(engine.stdoutBytes.contains("BRIDGE load 6") &&
          engine.stdoutBytes.contains("BRIDGE g10 5.1124931277273973"),"real load and first evolution energies");
    check(engine.stdoutBytes.contains("BRIDGE energy 4.9046537626615123 counts 50 144 96 1"),
          "real printed refined energy/counts match p1 baseline (energy tolerance 1e-12)");
    check(engine.stdoutBytes.contains("1.00000000429515") &&
          engine.stdoutBytes.contains("3.27089373812904"),"body volume and pressure match baseline");
    check(engine.stdoutBytes.contains("Checks completed."),"real consistency check");
    shell.input->setText("this_is_not_a_command");
    QTest::keyClick(shell.input,Qt::Key_Return);
    check(wait([&] { return engine.ready; }),"syntax error returns to READY_MAIN");
    shell.input->setText("printf \"Graphics command: more> Enter command: \"");
    QTest::keyClick(shell.input,Qt::Key_Return);
    check(wait([&] { return engine.ready; }),"prompt-looking output leaves engine ready");
    const auto graphicsStart=engine.records.size();
    shell.input->setText("s"); QTest::keyClick(shell.input,Qt::Key_Return);
    check(wait([&] { return engine.records.size()>graphicsStart &&
        engine.records.last().contains("\"input_context\":\"graphics\""); }),
        "real graphics input context appears in GUI");
    shell.input->setText("q"); QTest::keyClick(shell.input,Qt::Key_Return);
    check(wait([&] { return engine.ready; }),"graphics q returns to surface console");
    const auto subStart=engine.records.size();
    shell.input->setText("subcommand"); QTest::keyClick(shell.input,Qt::Key_Return);
    check(wait([&] { return engine.records.size()>subStart &&
        engine.records.last().contains("\"input_context\":\"subshell\""); }),
        "real nested subshell context appears in GUI");
    shell.input->setText("q"); QTest::keyClick(shell.input,Qt::Key_Return);
    check(wait([&] { return engine.ready; }),"subshell q returns to surface console");
    const auto stopStart=engine.records.size();
    shell.input->setText("g 1000000");
    QTest::keyClick(shell.input,Qt::Key_Return);
    check(wait([&] { return engine.records.size()>stopStart &&
        engine.records.last().contains("command_started"); }),"long run starts");
    auto stop=shell.findChild<QAction *>("stopAction");
    check(stop!=nullptr,"Stop action present");
    if(stop) stop->trigger();
    check(wait([&] { return engine.ready; }),"cooperative Stop reaches READY_MAIN");
    check(engine.records.join('\n').contains("\"message_type\":\"cancel_ack\"") &&
          engine.records.join('\n').contains("\"outcome\":\"cancelled\""),
          "Stop acknowledgment and cancelled completion distinct");
    shell.input->setText("print 67890");
    QTest::keyClick(shell.input,Qt::Key_Return);
    check(wait([&] { return engine.ready; }) && engine.stdoutBytes.contains("67890"),
          "valid command works after error and Stop");
    shell.screen()->grabWindow(shell.winId()).save(directory+"/window.png");
    check(!engine.records.isEmpty(),"structured event evidence retained");
    shell.close(); check(wait([&] { return engine.finished; }),"clean shutdown acknowledgment and child exit");
    check(!shell.isVisible(),"window close waits for engine exit");
    check(engine.stderrBytes.contains("this_is_not_a_command"),
          "syntax diagnostic preserved on stderr");
    for(const auto &pair : {qMakePair("stdout.txt",engine.stdoutBytes),qMakePair("stderr.txt",engine.stderrBytes)}) {
        QFile file(directory+"/"+pair.first); if(file.open(QIODevice::WriteOnly)) file.write(pair.second);
    }
    QFile events(directory+"/events.jsonl");
    if(events.open(QIODevice::WriteOnly)) events.write((engine.records.join('\n')+"\n").toUtf8());
    log<<"RESULT "<<(passed?"PASS":"FAIL")<<'\n'; return passed?0:1;
}
int verifyStartupFailure(Shell &shell,Engine &engine,const QString &directory)
{
    QDir().mkpath(directory); QFile checks(directory+"/checks.txt");
    if(!checks.open(QIODevice::WriteOnly|QIODevice::Text)) return 2;
    QTextStream log(&checks);
    QElapsedTimer timer; timer.start();
    while(!engine.failed && timer.elapsed()<6000) QTest::qWait(20);
    const bool pass=engine.failed && shell.isVisible() &&
        shell.findChild<QAction *>("restartEngineAction") &&
        shell.findChild<QAction *>("stopAction") && shell.input->isEnabled();
    log<<(pass?"PASS":"FAIL")<<" startup failure leaves visible GUI and recovery controls\n";
    shell.screen()->grabWindow(shell.winId()).save(directory+"/window.png");
    log<<"RESULT "<<(pass?"PASS":"FAIL")<<'\n';
    return pass?0:1;
}
int verifyWorkerCrash(Shell &shell,Engine &engine,const QString &directory)
{
    QDir().mkpath(directory); QFile checks(directory+"/checks.txt");
    if(!checks.open(QIODevice::WriteOnly|QIODevice::Text)) return 2;
    QTextStream log(&checks); bool passed=true;
    auto check=[&](bool ok,const QString &name) {
        log<<(ok?"PASS ":"FAIL ")<<name<<'\n'; log.flush(); passed&=ok;
    };
    auto wait=[&](auto condition) {
        QElapsedTimer timer; timer.start();
        while(!condition() && timer.elapsed()<10000) QTest::qWait(20);
        return condition();
    };
    check(wait([&] { return engine.ready; }),"real worker starts");
#ifdef Q_OS_WIN
    HANDLE child=OpenProcess(PROCESS_TERMINATE,FALSE,static_cast<DWORD>(engine.childProcessId()));
    const bool killed=child && TerminateProcess(child,77);
    if(child) CloseHandle(child);
    check(killed,"worker forcibly crashes in native Windows process");
#else
    check(false,"native Windows worker crash required");
#endif
    check(wait([&] { return engine.failed && engine.finished; }) && shell.isVisible(),
          "crash marks old session failed and leaves GUI visible");
    auto restart=shell.findChild<QAction *>("restartEngineAction");
    check(restart!=nullptr,"fresh-session restart action present");
    if(restart) restart->trigger();
    check(wait([&] { return shell.engine!=&engine && shell.engine->ready; }),
          "fresh isolated worker reaches READY_MAIN");
    shell.input->setText("print 98760"); QTest::keyClick(shell.input,Qt::Key_Return);
    check(wait([&] { return shell.engine->ready && shell.engine->stdoutBytes.contains("98760"); }),
          "valid command works in new session");
    shell.screen()->grabWindow(shell.winId()).save(directory+"/window.png");
    shell.close(); check(wait([&] { return shell.engine->finished; }),"new worker closes cleanly");
    log<<"RESULT "<<(passed?"PASS":"FAIL")<<'\n'; return passed?0:1;
}
