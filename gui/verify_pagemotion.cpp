// gui/verify_pagemotion.cpp
#include "curtain.h"
#include "engine.h"
#include "motion.h"
#include "motionwidgets.h"
#include "ribbon.h"
#include "shell.h"
#include "viewport.h"
#include "viewporthud.h"
#include "ide/editorworkspace.h"
#include <QDir>
#include <QDockWidget>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QTabBar>
#include <QTextStream>
#include <QToolBar>
#include <QWindow>
#include <QtTest/QTest>

#ifdef Q_OS_WIN
#define NOMINMAX
#include <windows.h>
#endif

// The window as the compositor shows it (see verify_entrance.cpp).
static QImage composed(QWidget &window)
{
#ifdef Q_OS_WIN
    const auto handle = HWND(window.winId());
    RECT r;
    if (GetClientRect(handle, &r) && r.right > 0 && r.bottom > 0) {
        QImage image(r.right, r.bottom, QImage::Format_RGB32);
        BITMAPINFO info{};
        info.bmiHeader.biSize = sizeof info.bmiHeader;
        info.bmiHeader.biWidth = r.right;
        info.bmiHeader.biHeight = -r.bottom;
        info.bmiHeader.biPlanes = 1;
        info.bmiHeader.biBitCount = 32;
        const HDC screen = GetDC(nullptr), memory = CreateCompatibleDC(screen);
        const HBITMAP bitmap = CreateCompatibleBitmap(screen, r.right, r.bottom);
        const auto old = SelectObject(memory, bitmap);
        const bool drawn = PrintWindow(handle, memory, 3);
        SelectObject(memory, old);
        GetDIBits(memory, bitmap, 0, UINT(r.bottom), image.bits(), &info, DIB_RGB_COLORS);
        DeleteObject(bitmap);
        DeleteDC(memory);
        ReleaseDC(nullptr, screen);
        if (drawn) return image;
    }
#endif
    return window.grab().toImage();
}

int verifyPageMotion(Shell &shell, Engine &engine, const QString &directory)
{
    QDir().mkpath(directory);
    const QDir out(QFileInfo(directory).absoluteFilePath());
    QFile checks(out.filePath("checks.txt"));
    if (!checks.open(QIODevice::WriteOnly | QIODevice::Text)) return 2;
    QTextStream log(&checks);
    bool passed = true;
    auto check = [&](bool ok, const QString &name) {
        log << (ok ? "PASS " : "FAIL ") << name << '\n';
        log.flush();
        passed &= ok;
    };
    auto wait = [&](auto ready, int limit = 15000) {
        QElapsedTimer clock;
        clock.start();
        while (!ready() && !engine.failed && clock.elapsed() < limit) QTest::qWait(5);
        return bool(ready());
    };
    auto &view = *shell.viewport;
    const bool filming = qEnvironmentVariableIntValue("EVOLVER_MOTION_FRAMES") == 1;
    if (filming) QDir(directory).mkpath("frames");
    auto moving = [&] { return view.arriving() || view.arrivalHolding() || Curtain::over(&shell) || Motion::liveCount() > 0; };
    // Where every part of the page is, in the window.
    auto layout = [&] {
        QMap<QString, QRect> parts;
        auto add = [&](QWidget *w) {
            if (w && !w->objectName().isEmpty() && w->isVisible() && !w->isWindow() &&
                w->objectName() != "motionCrossfade" && w->objectName() != "curtainSheet")
                parts.insert(w->objectName(), QRect(w->mapTo(&shell, QPoint()), w->size()));
        };
        for (auto w : shell.findChildren<QWidget *>(QString(), Qt::FindDirectChildrenOnly)) add(w);
        if (view.parentWidget()) for (auto w : view.parentWidget()->findChildren<QWidget *>(QString(), Qt::FindDirectChildrenOnly)) add(w);
        for (auto w : view.findChildren<QWidget *>(QString(), Qt::FindDirectChildrenOnly)) add(w);
        if (shell.editorWorkspace) for (auto name : {"ideSide", "ideCentre", "ideRight", "ideBottom", "ideTabs", "ideEditors", "ideMinimap", "ideSplitHost", "idePreview", "ideInspector", "idePreviewView"})
            add(shell.findChild<QWidget *>(name));
        return parts;
    };
    struct Shot { QImage image; int at; };
    auto film = [&](const QString &name, auto act, int quiet = 500) {
        QElapsedTimer clock;
        clock.start();
        QVector<Shot> shots;
        log << "== " << name << '\n';
        auto before = layout();
        act();
        log << "   act " << clock.elapsed() << " ms\n";
        before = layout();
        qint64 still = -1;
        QStringList late;
        bool wasSettled = false;
        while (clock.elapsed() < 20000) {
            if (filming) {
                const auto image = composed(shell);
                if (shots.isEmpty() || shots.last().image != image) shots.append({image, int(clock.elapsed())});
            }
            QTest::qWait(1);
            const auto now = layout();
            // From the moment the change is played the page is laid out.
            const auto sheet = Motion::crossfadeOverlay(&shell);
            const auto curtain = Curtain::over(&shell);
            const auto unroll = Motion::crossfadeOverlay(shell.editorWorkspace);
            const auto played = [](QWidget *w) { return !w || w->property("crossfadeStarted").toBool(); };
            const bool settled = played(sheet) && played(unroll) && !(curtain && curtain->covering());
            for (auto it = now.cbegin(); it != now.cend(); ++it)
                if (!before.contains(it.key())) log << "   " << clock.elapsed() << " shown " << it.key() << '\n';
                else if (before[it.key()] != it.value()) {
                    // The control bar glides with an Evolve entrance.
                    if (wasSettled && it.key() != "viewportHud") late << it.key();
                    const auto a = before[it.key()], b = it.value();
                    log << "   " << clock.elapsed() << " moved " << it.key() << ' ' << a.x() << ',' << a.y() << ' ' << a.width() << 'x' << a.height()
                        << " -> " << b.x() << ',' << b.y() << ' ' << b.width() << 'x' << b.height() << '\n';
                }
            for (auto it = before.cbegin(); it != before.cend(); ++it)
                if (!now.contains(it.key())) log << "   " << clock.elapsed() << " gone " << it.key() << '\n';
            before = now;
            wasSettled = settled;
            if (moving()) still = -1;
            else if (still < 0) { still = clock.elapsed(); log << "   " << still << " rest\n"; }
            else if (clock.elapsed() - still > quiet) break;
        }
        check(still >= 0, name + ": comes to rest");
        check(late.isEmpty(), name + ": nothing moves once its picture is taken" + (late.isEmpty() ? QString() : " (" + late.join(", ") + ")"));
        // What is left on screen is what a fresh drawing of it gives.
        if (!view.visibleRegion().isEmpty())
            check(view.property("cubePainted").toBool() == !view.cubePictureMissing(), name + ": the view keeps its cube");
        const QImage rest = composed(shell);
        shell.update();
        view.update();
        QTest::qWait(60);
        const QImage fresh = composed(shell);
        int differ = 0;
        for (int y = 0; y < qMin(rest.height(), fresh.height()); y += 2)
            for (int x = 0; x < qMin(rest.width(), fresh.width()); x += 2) differ += rest.pixel(x, y) != fresh.pixel(x, y);
        check(rest.size() == fresh.size() && differ <= 40, name + QString(": at rest the window is its ordinary picture (%1 of the samples differ)").arg(differ));
        for (int i = 0; i < shots.size(); ++i)
            shots[i].image.save(out.filePath(QString("frames/%1-%2-%3.png").arg(name).arg(i, 3, 10, QChar('0')).arg(shots[i].at, 4, 10, QChar('0'))));
        log.flush();
    };
    using W = Shell::Workspace;
    auto go = [&](W w) { shell.selectWorkspace(w, Shell::WorkspaceReason::User); };
    check(wait([&] { return engine.inputContext() == "file_name" && !engine.busy(); }), "the engine waits for a model");
    QTest::qWait(500);
    Motion::setMode(Motion::Mode::Full);
    QString why;
    // The three parts do not depend on each other, so they can run side by side.
    const QString part = qEnvironmentVariable("EVOLVER_PAGE_MOTION_PART");
    const auto wanted = [&](const char *name) { return part.isEmpty() || part == QLatin1String(name); };
    if (wanted("pages")) {
    film("01-design-first", [&] { go(W::Design); });
    film("02-editor-first", [&] { go(W::Editor); });
    film("03-evolve-start", [&] { go(W::Evolve); });
    film("04-open-cube", [&] { shell.openSharedDatafile("fe/cube.fe", "Page motion", &why); });
    wait([&] { return engine.ready && !engine.busy(); });
    QTest::qWait(300);
    film("05-evolve-design", [&] { go(W::Design); });
    film("06-design-evolve", [&] { go(W::Evolve); });
    film("07-evolve-editor", [&] { go(W::Editor); }, 2500);
    film("08-editor-design", [&] { go(W::Design); });
    film("09-design-editor", [&] { go(W::Editor); });
    film("10-editor-evolve", [&] { go(W::Evolve); });
    film("11-evolve-design-again", [&] { go(W::Design); });
    film("12-interrupted", [&] { go(W::Evolve); QTest::qWait(Motion::duration(Motion::Emphasis) / 2); go(W::Editor); }, 1500);
    Motion::setMode(Motion::Mode::Reduced);
    film("13-reduced-design", [&] { go(W::Design); });
    film("14-reduced-evolve", [&] { go(W::Evolve); });
    Motion::setMode(Motion::Mode::Off);
    for (auto w : {W::Design, W::Editor, W::Evolve, W::Design}) {
        go(w);
        check(!Motion::crossfadeOverlay(&shell) && !view.arriving() && shell.workspace() == w, "Off: the page is there at once");
    }
    Motion::setMode(Motion::Mode::Full);
    }
    if (wanted("design")) {
    go(W::Design);
    QTest::qWait(1200);
    film("20-template", [&] { shell.newDesignFromTemplate(":/fluid/templates/01-sessile-drop.fe", &why); });
    film("21-template2", [&] { shell.newDesignFromTemplate(":/fluid/templates/05-plate-bridge.fe", &why); });
    for (const QString tab : {"FLUID", "MESH", "STUDY", "RESULTS", "DESIGN"}) {
        auto tabs = shell.ribbon->findChild<QTabBar *>("designRibbonTabs");
        for (int i = 0; i < tabs->count(); ++i)
            if (tabs->tabText(i) == tab) film("22-tab-" + tab, [&] { QTest::mouseClick(tabs, Qt::LeftButton, Qt::NoModifier, tabs->tabRect(i).center()); });
    }
    film("23-collapse", [&] { shell.setPropertiesCollapsed(true); });
    film("24-expand", [&] { shell.setPropertiesCollapsed(false); });
    film("25-new", [&] { shell.startUntitledDesign(Shell::WorkspaceReason::User); });
    Motion::setMode(Motion::Mode::Reduced);
    film("26-reduced-template", [&] { shell.newDesignFromTemplate(":/fluid/templates/01-sessile-drop.fe", &why); });
    Motion::setMode(Motion::Mode::Off);
    shell.newDesignFromTemplate(":/fluid/templates/05-plate-bridge.fe", &why);
    check(!Motion::crossfadeOverlay(&shell) && !view.arriving(), "Off: a design is there at once");
    Motion::setMode(Motion::Mode::Full);
    }
    if (wanted("editor")) {
    film("30-editor", [&] { go(W::Editor); });
    auto &editor = *shell.editorWorkspace;
    film("31-open-mound", [&] { editor.openFile("fe/cube.fe", &why); editor.openFile("fe/mound.fe", &why); }, 2500);
    film("32-tab", [&] { editor.setCurrent(0); }, 1500);
    film("33-side-hide", [&] { editor.activate("Files", true); editor.activate("Files", true); });
    film("34-side-show", [&] { editor.activate("Files", true); });
    film("35-split", [&] { editor.setSplit(true); });
    film("36-split-off", [&] { editor.setSplit(false); });
    film("37-editor-evolve", [&] { go(W::Evolve); });
    }
    Motion::setMode(Motion::Mode::Off);
    log << "RESULT " << (passed ? "PASS" : "FAIL") << '\n';
    log.flush();
    engine.stop();
    wait([&] { return engine.finished; }, 10000);
    return passed ? 0 : 1;
}
