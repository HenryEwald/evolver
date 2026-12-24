// Phase 23: the installed package. Run by packaging/windows/selftest.ps1
// from the installed GUI, with no EVOLVERPATH and no developer tools on PATH.
// It checks that the GUI resolves its engine, samples and manual from the
// install directory alone, starts the engine in a writable working directory
// outside the install directory, opens a sample by name, evolves, asks the
// engine for help, saves a snapshot under a non-ASCII name, reloads it with
// the same energy, and that File > Exit ends the engine with exit code 0.
#include "actions.h"
#include "cad/importjob.h"
#include "engine.h"
#include "install.h"
#include "shell.h"
#include "viewport.h"

#include <QAction>
#include <QApplication>
#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QOpenGLContext>
#include <QPlainTextEdit>
#include <QProcess>
#include <QStatusBar>
#include <QTemporaryDir>
#include <QTemporaryFile>
#include <QTextStream>
#include <QUrl>
#include <QtTest/QTest>
#include <cmath>

int verifyPackage(Shell &shell,Engine &,const QString &,const QString &directory)
{
    qApp->setQuitOnLastWindowClosed(false);
    QDir().mkpath(directory);
    QFile checks(QDir(directory).filePath("checks.txt"));
    if(!checks.open(QIODevice::WriteOnly|QIODevice::Text)) return 2;
    QTextStream log(&checks);
    bool passed=true; int count=0;
    auto check=[&](bool ok,const QString &name) {
        ++count; log<<(ok?"PASS ":"FAIL ")<<name<<'\n'; log.flush(); passed&=ok;
    };
    auto save=[&](const QString &name,const QByteArray &bytes) {
        QFile file(QDir(directory).filePath(name));
        return file.open(QIODevice::WriteOnly|QIODevice::Truncate) && file.write(bytes)==bytes.size();
    };
    auto wait=[&](auto condition,int timeout=60000) {
        QElapsedTimer elapsed; elapsed.start();
        while(!condition() && elapsed.elapsed()<timeout) QTest::qWait(20);
        return condition();
    };
    auto engine=[&]() -> Engine & { return *shell.engine; };
    auto idle=[&] { return engine().ready && !engine().busy() && engine().inputContext().isEmpty(); };
    auto value=[&](const char *key) { return engine().stateValues.value(key).toString(); };
    // A loaded model is followed by the shell's own `autodisplay on` (D-030).
    auto settled=[&] {
        return wait([&] { return idle() && engine().haveState &&
            (!engine().stateValues.value("model_present").toBool() || engine().haveGeometry); }) &&
            wait([&] { QTest::qWait(150); return idle(); });
    };
    auto printed=[&](const QString &command) {
        const auto before=engine().stdoutBytes.size();
        if(!shell.dispatch(command,"Package self-test")) return QString("<not sent>");
        wait([&] { return idle(); });
        qsizetype last=-1;
        wait([&] { const auto now=engine().stdoutBytes.size();
                   const bool quiet=now==last; last=now; QTest::qWait(250); return quiet && idle(); });
        return QString::fromUtf8(engine().stdoutBytes.mid(before)).replace("\r\n","\n");
    };
    auto same=[](const QString &a,const QString &b) {
        return QString::compare(QDir::cleanPath(a),QDir::cleanPath(b),Qt::CaseInsensitive)==0;
    };

    // ---- the installed layout ----------------------------------------------
    const auto root=Install::root();
    const auto appDir=QCoreApplication::applicationDirPath();
    log<<"install root "<<QDir::toNativeSeparators(appDir)<<'\n';
    log<<"working directory "<<QDir::toNativeSeparators(engine().workingDirectory())<<'\n';
    log<<"engine EVOLVERPATH "<<engine().searchPath()<<'\n';
    log<<"GUI EVOLVERPATH \""<<qEnvironmentVariable("EVOLVERPATH")<<"\"\n";
    check(!root.isEmpty() && same(root,appDir),
          "the GUI recognizes its install directory (engine, fe/cube.fe and doc/commands.htm beside it)");
    check(qEnvironmentVariable("EVOLVERPATH").isEmpty(),
          "the GUI was started without an EVOLVERPATH of its own");
    check(same(engine().executablePath(),QDir(root).filePath("evolver-engine.exe")),
          "the engine is the installed evolver-engine.exe");
    const auto entries=engine().searchPath().split(QDir::listSeparator(),Qt::SkipEmptyParts);
    auto onPath=[&](const QString &dir) {
        for(const auto &e : entries) if(same(e,dir)) return true;
        return false;
    };
    check(onPath(QDir(root).filePath("fe")) && onPath(QDir(root).filePath("doc")),
          "the engine's EVOLVERPATH holds the installed fe and doc directories");
    const auto work=engine().workingDirectory();
    check(!work.isEmpty() && !same(work,root) && QFileInfo(work).isDir(),
          "the engine works outside the install directory");
    {
        // Review R0 (FIX-093): an exclusively created probe with a unique
        // name; only that file is removed, never an existing user file.
        QTemporaryFile probe(QDir(work).filePath("package-write-probe-XXXXXX.txt"));
        const bool wrote=probe.open() && probe.write("x")==1;
        probe.close();
        check(wrote,"the working directory is writable");
    }
    check(same(QDir::currentPath(),work),"the GUI's own directory is the engine working directory");
    // D-259 Task 13: the optional CAD import (STEP and IGES) component.
    const QString helper=QDir(root).filePath("evolver-cadimport.exe");
    if(QFileInfo::exists(helper)) {
        log<<"CAD import component: installed\n";
        check(same(Cad::cadHelperPath(),helper),"the GUI finds the installed CAD import helper");
        QProcess usage;
        usage.setStandardOutputFile(QProcess::nullDevice());
        usage.start(helper,{});
        const bool ran=usage.waitForFinished(30000) && usage.exitStatus()==QProcess::NormalExit;
        check(ran && usage.exitCode()==1,"the helper starts with its installed OCCT DLLs (usage, exit 1)");
        check(QFileInfo::exists(QDir(root).filePath("licenses/LICENSE_LGPL_21.txt"))
                  && QFileInfo::exists(QDir(root).filePath("licenses/OCCT_LGPL_EXCEPTION.txt")),
              "the OCCT licence and exception notices are installed");
    } else {
        log<<"CAD import component: not installed\n";
        check(Cad::cadHelperPath().isEmpty(),"without the component, STEP and IGES are offered as needing it");
    }
    const auto docRoot=Actions::documentationRoot();
    check(same(docRoot,QDir(root).filePath("doc")),"the GUI's manual is the installed doc directory");
    {
        const auto spec=Actions::find("session.quit");
        const QUrl url(spec?Actions::manualUrl(*spec,docRoot):QString());
        QFile page(url.toLocalFile());
        check(url.isLocalFile() && page.open(QIODevice::ReadOnly) &&
              QString::fromLatin1(page.readAll()).contains("name=\""+url.fragment()+"\""),
              "a manual link opens the installed page at its anchor: "+url.toString());
    }
    check(same(Install::openDirectory(work),QDir(root).filePath("fe")) ||
          !QDir(work).entryList({"*.fe"},QDir::Files).isEmpty(),
          "Open model starts in the installed samples unless the working directory has datafiles");

    // ---- open a sample by name and evolve ----------------------------------
    check(wait([&] { return engine().inputContext()=="file_name" && engine().stateName=="NO_MODEL"; }),
          "the engine waits at its file-name prompt with no model");
    if(!passed) return 1;
    // The file-name prompt takes an answer bound to the live prompt (FIX-077).
    const auto prompt=shell.currentPrompt();
    auto stale=prompt;
    ++stale.id;
    check(!shell.dispatchAnswer("cube.fe","Package self-test",stale),
          "a mismatched filename prompt id is refused");
    check(passed && prompt.context=="file_name" &&
          shell.dispatchAnswer("cube.fe","Package self-test",prompt),
          "the bare name cube.fe answers the startup prompt");
    if(!passed) return 1;
    check(settled() && engine().stateValues.value("model_present").toBool() &&
          value("total_energy")=="6","cube.fe resolves through the installed EVOLVERPATH (energy 6)");
    check(shell.viewport->isValid() && shell.viewport->context() &&
          shell.viewport->context()->isValid() && engine().haveGeometry,
          "a real OpenGL context shows the published geometry");
    shell.dispatch("g 5","Package self-test");
    settled();
    const auto evolved=value("total_energy");
    log<<"energy after g 5 "<<evolved<<'\n';
    check(evolved.toDouble()>0 && evolved.toDouble()<6,"g 5 lowers the energy");
    const auto help=printed("help refine");
    save("help-refine.txt",help.toUtf8());
    check(help.contains("refine",Qt::CaseInsensitive) && !help.contains("EVOLVERPATH") &&
          !help.contains("Cannot find help"),"the engine's help reads the installed manual");

    // ---- save and reload under a non-ASCII name ----------------------------
    // Review R0 (FIX-093): the snapshot goes into a new private directory
    // this run creates, never over a file of the same name in Documents.
    // selftest.ps1 reads the "snapshot" line and removes only that file.
    QTemporaryDir own(QDir(work).filePath("package-self-test-XXXXXX"));
    own.setAutoRemove(false);
    const bool ownDirectory=own.isValid() && same(QFileInfo(own.path()).absolutePath(),work);
    check(ownDirectory,"a private snapshot directory is created in the working directory");
    // FIX-299: without it the snapshot path would be relative and could name
    // the user's own file, so stop before saving. selftest.ps1 also gets no
    // "snapshot" line and removes nothing.
    if(!ownDirectory) {
        log<<"RESULT FAIL "<<count<<" checks, stopped before saving\n";
        return 1;
    }
    const auto snapshot=QDir(own.path()).filePath(QString::fromUtf8("package self-test \xC3\xBC\xE6\xB5\x8B.dmp"));
    const bool unused=!QFileInfo::exists(snapshot) && !QFileInfo(snapshot).isSymLink();
    check(unused,"the snapshot name is new in its private directory");
    if(!unused) {
        log<<"RESULT FAIL "<<count<<" checks, stopped before saving\n";
        return 1;
    }
    log<<"snapshot "<<QDir::toNativeSeparators(snapshot)<<'\n';
    check(shell.saveSnapshot(snapshot) && settled() && QFileInfo(snapshot).size()>0,
          "Save snapshot writes "+QDir::toNativeSeparators(snapshot));
    check(shell.openModel(snapshot) && settled() &&
          engine().stateValues.value("model_present").toBool(),"Open reloads the snapshot");
    const auto reloaded=value("total_energy");
    log<<"energy after reload "<<reloaded<<'\n';
    check(std::fabs(reloaded.toDouble()-evolved.toDouble())<=1e-12*std::fabs(evolved.toDouble()),
          "the reloaded energy equals the saved one within 1e-12 relative");
    check(shell.grab().save(QDir(directory).filePath("package.png")),"window screenshot saved");
    save("transcript.txt",shell.transcript->toPlainText().toUtf8());

    // ---- File > Exit -----------------------------------------------------------
    auto exitAction=shell.findChild<QAction *>("exitAction");
    int observedCode=-1;
    shell.exitObserved=[&](int code,qint64) { observedCode=code; };
    if(exitAction) exitAction->trigger();
    check(exitAction && wait([&] { return !shell.isVisible(); },30000),"File > Exit closes the window");
    check(engine().finished && !engine().failed && engine().hasExited() && engine().exitCode()==0 &&
          observedCode==0,"the engine ended itself with exit code 0");
    save("engine-stdout.txt",engine().stdoutBytes);
    save("engine-stderr.txt",engine().stderrBytes);

    log<<"RESULT "<<(passed?"PASS ":"FAIL ")<<count<<" checks\n";
    log.flush();
    return passed?0:1;
}
