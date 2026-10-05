#include "shell.h"
#include "viewport.h"
#include <QApplication>
#include <QDockWidget>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QOpenGLContext>
#include <QScreen>
#include <QWindow>
#include <QDir>
#include <QFile>
#include <QTextStream>
#include <QtTest/QTest>

int verifyShell(Shell &shell, const QString &directory)
{
    QDir().mkpath(directory);
    QFile file(directory + "/checks.txt");
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) return 2;
    QTextStream log(&file);
    bool passed = true;
    auto check = [&](bool ok, const QString &name) {
        log << (ok ? "PASS " : "FAIL ") << name << '\n';
        passed &= ok;
    };
    check(QGuiApplication::platformName() == "windows", "native Windows platform");
    check(shell.isVisible() && shell.windowHandle()->isExposed(), "window exposed");
    // The regression runner exposes the window off desktop. Measure whether
    // its full frame fits the work area independently of that placement.
    const auto available=shell.screen()->availableGeometry();
    check(available.contains(QRect(available.topLeft(),shell.frameGeometry().size())),
          "whole window frame fits desktop work area at current DPI");
    log << "Qt " << qVersion() << " logical size " << shell.width() << 'x' << shell.height()
        << " DPR " << shell.devicePixelRatioF() << " screen DPI "
        << shell.screen()->logicalDotsPerInch() << " screen available "
        << shell.screen()->availableGeometry().width() << 'x'
        << shell.screen()->availableGeometry().height() << '\n';
    check(shell.viewport->isValid() && shell.viewport->context()->isValid(), "real OpenGL context");
    log << "GL renderer: " << shell.viewport->renderer << "\nGL version: "
        << shell.viewport->version << "\nGL failure: " << shell.viewport->failure << '\n';
    const auto renderer = shell.viewport->renderer.toLower();
    check(!renderer.isEmpty() && !renderer.contains("software") && !renderer.contains("llvmpipe") &&
          !renderer.contains("gdi generic") && !renderer.contains("swiftshader"), "hardware renderer");
    check(shell.viewport->frames > 0 && shell.viewport->failure.isEmpty(), "GPU fixture drawn");
    shell.activateWindow();
    shell.raise();
    QTest::qWait(200);
    QTest::mouseClick(shell.viewport,Qt::LeftButton);
    check(shell.viewport->hasFocus(), "viewport mouse focus");
    const auto beforeRotation = shell.viewport->grabFramebuffer();
    QTest::mousePress(shell.viewport,Qt::LeftButton,Qt::NoModifier,QPoint(140,140));
    QTest::mouseMove(shell.viewport,QPoint(200,180),50);
    QTest::mouseRelease(shell.viewport,Qt::LeftButton,Qt::NoModifier,QPoint(200,180));
    QTest::qWait(100);
    check(beforeRotation != shell.viewport->grabFramebuffer(), "mouse drag rotates GPU fixture");
    QTest::keyClick(&shell,Qt::Key_L,Qt::ControlModifier);
    check(shell.input->hasFocus(), "Ctrl+L console focus");
    QTest::keyClicks(shell.input,"g 10");
    QTest::keyClick(shell.input,Qt::Key_Return);
    check(shell.input->text().isEmpty() && shell.transcript->toPlainText().contains(
        "[local fixture echo; not executed] g 10"), "console Enter local echo");
    shell.transcript->appendPlainText("[verification] asynchronous fixture output");
    check(shell.input->hasFocus(), "output preserves typing focus");
    QTest::keyClick(shell.input,Qt::Key_Tab);
    check(QApplication::focusWidget() != shell.input, "Tab keyboard navigation");
    // Double-click a native dock title bar to exercise its real event path.
    QTest::mouseDClick(shell.inspectorDock->titleBarWidget(),Qt::LeftButton,Qt::NoModifier,QPoint(80,12));
    QTest::qWait(250);
    check(shell.inspectorDock->isFloating(), "title double-click floats inspector");
    const auto floatingPosition = shell.inspectorDock->pos();
    auto title = shell.inspectorDock->titleBarWidget();
    QTest::mousePress(title,Qt::LeftButton,Qt::NoModifier,QPoint(80,12));
    // Move outside the main window's docking targets. A short move over the
    // off-desktop shell can dock the panel on release, making the following
    // double-click float it again instead of exercising a redock.
    QTest::mouseMove(title,QPoint(580,-288),50);
    QTest::mouseRelease(title,Qt::LeftButton,Qt::NoModifier,QPoint(580,-288));
    QTest::qWait(100);
    check(shell.inspectorDock->pos() != floatingPosition, "mouse drag moves floating dock");
    check(shell.inspectorDock->isFloating(), "drag ends outside docking targets");
    check(shell.grab().save(directory + "/floating.png"), "floating screenshot saved");
    QTest::mouseDClick(shell.inspectorDock->titleBarWidget(),Qt::LeftButton,Qt::NoModifier,QPoint(80,12));
    QTest::qWait(250);
    check(!shell.inspectorDock->isFloating(), "title double-click redocks inspector");
    shell.addDockWidget(Qt::LeftDockWidgetArea,shell.inspectorDock);
    shell.inspectorDock->setFloating(false);
    check(shell.dockWidgetArea(shell.inspectorDock) == Qt::LeftDockWidgetArea &&
          !shell.inspectorDock->isFloating(), "redock inspector to left");
    shell.consoleDock->hide();
    shell.resetLayout();
    QTest::qWait(250);
    check(shell.consoleDock->isVisible() && !shell.inspectorDock->isFloating() &&
          shell.dockWidgetArea(shell.inspectorDock) == Qt::RightDockWidgetArea, "reset restores docks");
    for (auto dock : {shell.modelDock,shell.inspectorDock,shell.consoleDock})
        check(dock->isVisible() && dock->width() >= dock->minimumSizeHint().width() &&
              dock->height() >= dock->minimumSizeHint().height(), dock->objectName() + " fits at current DPI");
    shell.input->setFocus();
    QTest::qWait(100);
    const auto framebuffer = shell.viewport->grabFramebuffer();
    check(!framebuffer.isNull() && framebuffer.save(directory + "/gpu.png"), "GPU framebuffer captured");
    check(shell.grab().save(directory + "/layout.png"), "layout screenshot saved");
    check(shell.screen()->grabWindow(shell.winId()).save(directory + "/window.png"),
          "native window screenshot saved");
    log << "RESULT " << (passed ? "PASS" : "FAIL") << '\n';
    return passed ? 0 : 1;
}
