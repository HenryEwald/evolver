#include "verify_workspacecommon.h"
#include "commandhistory.h"
#include "shell.h"
#include "engine.h"
#include "verifycapture.h"
#include "ribbon.h"
#include <QComboBox>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QLabel>
#include <QTextStream>
#include <QToolButton>
#include <QWindow>
#include <QtTest/QTest>

int verifyDesignStart(Shell &shell, Engine &engine, const QString &directory)
{
    QDir().mkpath(directory);
    QDir out(QFileInfo(directory).absoluteFilePath());
    QFile file(out.filePath("checks.txt"));
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text))
        return 2;
    QTextStream log(&file);
    bool passed = true;
    auto check = [&](bool ok, const QString &name) {
        log << (ok ? "PASS " : "FAIL ") << name << '\n';
        log.flush();
        passed &= ok;
    };
    auto wait = [&](auto predicate, int limit = 5000) {
        QElapsedTimer clock;
        clock.start();
        while (!predicate() && clock.elapsed() < limit)
            QTest::qWait(20);
        return predicate();
    };
    auto mode = WorkspaceEvidence::selector(shell);
    check(wait([&] { return mode && mode->currentIndex() == 2; }), "Design workspace selected within 5 seconds");
    // D-244: the document strip names the design and states its disk state.
    check(shell.ribbon && shell.ribbon->documentName() == (shell.design.name.isEmpty()?QString("Untitled"):shell.design.name)
          && shell.ribbon->documentState() == "Unsaved", "ribbon document names the unsaved design");
    check(shell.design.features.isEmpty(), "new Design has no features");
    check(shell.designUndo.isClean(), "new Design Undo clean");
    check(wait([&] { return !engine.busy() && !engine.failed && !engine.finished && engine.haveState && engine.boundary == "NO_MODEL" && engine.inputContext() == "file_name" && engine.stateValues.contains("model_present") && !engine.stateValues.value("model_present").toBool(); }), "real engine ready without model");
    check(shell.historyRecords.isEmpty(), "startup sends no engine command");
    auto chip = shell.findChild<QLabel *>("engineChip");
    check(chip && chip->text() == "Ready. No model loaded", "idle no-model engine chip ready");
    log << "engine ready " << engine.ready << " busy " << engine.busy() << " haveState " << engine.haveState << " failed " << engine.failed << " boundary " << engine.boundary << " inputContext " << engine.inputContext() << " model_present available " << engine.stateValues.contains("model_present") << " model_present " << engine.stateValues.value("model_present").toBool() << '\n';
    check(QGuiApplication::platformName() == "windows" && shell.isVisible() && shell.windowHandle()->isExposed() && shell.frameGeometry().right() < 0 && shell.frameGeometry().bottom() < 0, "real window exposed off desktop");
    const QString renderer = shell.viewport->renderer.toLower();
    check(shell.viewport->isValid() && !renderer.isEmpty() && !renderer.contains("software") && !renderer.contains("llvmpipe") && !renderer.contains("gdi generic"), "real hardware OpenGL");
    log << "renderer " << shell.viewport->renderer << " GL " << shell.viewport->version << '\n';
    log << "scale " << qEnvironmentVariable("QT_SCALE_FACTOR", "1") << '\n';
    QTest::qWait(300);
    check(Verify::captureWindow(&shell, out, "start"), "full window capture start");

    QFile cube(QDir(engine.workingDirectory()).filePath("fe/cube.fe"));
    check(cube.open(QIODevice::ReadOnly), "cube datafile available for startup Apply");
    shell.design.userText=cube.readAll();
    const auto path=out.filePath("startup-apply.fe");
    QString why;
    check(!shell.saveDesign(out.absolutePath(),&why) && why.contains("path is a folder")
          && why.contains("Save As") && shell.designPath.isEmpty(),
          "Save explains a folder destination and keeps the design unsaved");
    check(!shell.saveDesign(out.filePath("missing-folder/startup-apply.fe"),&why)
          && why.contains("folder does not exist") && shell.designPath.isEmpty(),
          "Save explains a missing parent directory");
    check(shell.saveDesign(path,&why), "Design saved at the engine's file-name prompt");
    auto apply=shell.findChild<QToolButton *>("ribbonApplyOpenEvolve");
    check(apply && apply->isEnabled(), "Apply and open Evolve is available before the first model");
    if(apply) QTest::mouseClick(apply,Qt::LeftButton);
    const bool resolved=wait([&] { return !shell.handoff.pending(); },90000);
    check(resolved && shell.workspace()==Shell::Workspace::Evolve && engine.ready
          && engine.stateValues.value("model_present").toBool() && shell.loadedModelPath==path,
          "Apply loads the first model and opens Evolve ("+shell.handoffMessage+")");
    check(shell.lastAppliedRow==0 && shell.historyRecords[0].command==path,
          "startup Apply sends exactly one file-name reply through History");

    log << "RESULT " << (passed ? "PASS" : "FAIL") << '\n';
    return passed ? 0 : 1;
}
