// gui/verify_entrance.cpp
// D-313: --verify-entrance DIR. A model's entrance in the real window against
// the real engine, with motion Full (every other route forces Off). It checks:
//   1. the start screen's picture stays up until the panels are laid out, then
//      the panels and the model come in, in one movement;
//   2. nothing jumps, and the end is the picture motion Off draws;
//   3. a second model replaces the first without an empty view, and the cube
//      and the control bar stay;
//   4. a reload of the same file only fades;
//   5. input hurries an entrance; Reduced moves nothing; Off is immediate;
//   6. a panel opens and closes with the layout set once and the model gliding;
//   7. a file that does not load brings the start choices straight back.
// EVOLVER_MOTION_FRAMES=1 also writes every frame to DIR/frames for review.
#include "curtain.h"
#include "engine.h"
#include "motion.h"
#include "motionwidgets.h"
#include "shell.h"
#include "viewport.h"
#include "viewporthud.h"
#include "workspacechrome.h"
#include <QDir>
#include <QDockWidget>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QStyleHints>
#include <QTextStream>
#include <QWindow>
#include <QtTest/QTest>
#include <cmath>

#ifdef Q_OS_WIN
#define NOMINMAX
#include <windows.h>
#endif

// The window as the compositor shows it. QWidget::grab() leaves out what a
// QOpenGLWidget paints over its scene, such as the view cube.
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
        const bool drawn = PrintWindow(handle, memory, 3);   // client area, full content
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

int verifyEntrance(Shell &shell, Engine &engine, const QString &directory)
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
    auto *chrome = shell.workspaceChrome;
    const bool filming = qEnvironmentVariableIntValue("EVOLVER_MOTION_FRAMES") == 1;
    if (filming) QDir(directory).mkpath("frames");
    auto moving = [&] { return view.arriving() || view.arrivalHolding() || Curtain::over(&shell) || Motion::liveCount() > 0; };
    auto model = [&] { return view.hasSnapshot() && engine.ready && !engine.busy() && !chrome->startMode(); };
    // Runs `act` and follows the movement to its end.
    auto film = [&](const QString &name, int quiet, auto act) {
        QElapsedTimer clock;
        clock.start();
        int index = 0;
        act();
        qint64 still = -1;
        while (clock.elapsed() < 60000) {
            if (filming) {
                composed(shell).save(out.filePath(QString("frames/%1-%2-%3.png").arg(name).arg(index++, 3, 10, QChar('0'))
                                              .arg(int(view.arrivalFrame().film * 1000))));
            }
            QTest::qWait(filming ? 1 : 4);
            if (moving()) still = -1;
            else if (still < 0) still = clock.elapsed();
            else if (clock.elapsed() - still > quiet) break;
        }
        return int(still);
    };
    auto picture = [&] { return view.grabFramebuffer().convertToFormat(QImage::Format_RGB32); };
    const double factor = Motion::scale();
    const int entrance = int(1000 * factor);

    check(wait([&] { return chrome->startMode() && engine.inputContext() == "file_name" && !engine.busy(); }), "the start screen waits for a model");
    check(shell.windowHandle()->isExposed() && shell.frameGeometry().right() < 0 && view.isValid() &&
          !view.renderer.toLower().contains("llvmpipe"), "off-desktop real window with hardware OpenGL: " + view.renderer);
    QTest::qWait(400);

    view.setPresentation(ViewPresentation::studio());   // routes start with the overlays off

    // 7 first: the session is still empty.
    Motion::setMode(Motion::Mode::Full);
    {
        QFile bad(out.filePath("bad.fe"));
        check(bad.open(QIODevice::WriteOnly | QIODevice::Text) && bad.write("junk here\n") > 0, "a broken file is written");
        bad.close();
        shell.openModel(bad.fileName(), "Entrance verification");
        check(Curtain::over(&shell) && Curtain::over(&shell)->covering(), "the start screen's picture stays while the file is read");
        check(wait([&] { return chrome->startMode() && engine.inputContext() == "file_name" && !engine.busy() && !moving(); }), "a file that does not load ends the wait");
        auto panel = shell.findChild<QWidget *>("evolveStartPanel");
        check(panel && panel->isVisible() && !view.hasSnapshot(), "and the start choices are back");
    }

    // 1, 2. The first model.
    {
        const auto before = shell.grab();
        int biggestStep = 0, frames = 0, pieces = 0;
        bool early = false, released = false, covered = false;
        double last = 0;
        bool back = false;
        QMetaObject::Connection watch = QObject::connect(&view, &QOpenGLWidget::frameSwapped, &shell, [&] {
            const double now = view.arrivalFrame().film;
            if (auto c = Curtain::over(&shell)) covered |= !c->onTop();
            if (!view.hasSnapshot()) return;
            ++frames;
            if (auto c = Curtain::over(&shell)) pieces = qMax(pieces, c->pieceCount());
            if (!released) {
                released = !view.arrivalHolding();
                early |= !released && now > 0;
                last = now;
                return;
            }
            back |= now < last - 1e-9;
            biggestStep = qMax(biggestStep, int((now - last) * 1000));
            last = now;
        });
        QElapsedTimer clock;
        clock.start();
        shell.openModel("fe/cube.fe", "Entrance verification");
        // The toolbar and the status bar may already say the engine is busy.
        const double dpr = before.devicePixelRatio();
        const QRect place = QRectF(QPointF(view.mapTo(&shell, QPoint())) * dpr, QSizeF(view.size()) * dpr).toRect();
        const auto held = shell.grab();
        check(Curtain::over(&shell) && Curtain::over(&shell)->covering() && held.toImage().copy(place) == before.toImage().copy(place),
              "opening a file changes nothing on screen until the model is ready");
        const int end = film("open", 100, [] {});
        QObject::disconnect(watch);
        check(wait(model), "the cube is loaded");
        log << "entrance frames " << frames << ", panels " << pieces << ", ended after " << end << " ms\n";
        check(!early, "the model waits behind the picture");
        check(!covered, "no panel shows in front of the picture");
        check(pieces >= 2, QString("the panels glide in (%1)").arg(pieces));
        if (!filming) {
            check(end < entrance + Curtain::LongestWait + 600, QString("everything rests within the entrance (%1 ms)").arg(end));
            check(!back && biggestStep < 260, QString("the front only rises, without a jump (largest step %1 of 1000)").arg(biggestStep));
        }
        check(view.hud && view.hud->isVisible() && view.hud->geometry().bottom() < view.height(), "the control bar rests inside the view");
        const auto full = picture();
        composed(shell).save(out.filePath("open-rest.png"));
        check(view.presentation.showCube && view.property("cubePainted").toBool(), "the view cube is drawn");
        Motion::setMode(Motion::Mode::Off);
        view.finishArrival();
        view.update();
        QTest::qWait(100);
        check(full == picture(), "the last frame is the picture motion Off draws");
        Motion::setMode(Motion::Mode::Full);
    }

    // 3. Another model.
    auto load = [&](const QString &file) { check(shell.openModel(file, "Entrance verification"), "open " + file); };
    {
        bool empty = false, cubeGone = false, barMoved = false;
        const QPoint bar = view.hud->pos();
        auto watch = QObject::connect(&view, &QOpenGLWidget::frameSwapped, &shell, [&] {
            empty |= !view.presentsModel();
            cubeGone |= view.hasSnapshot() && !view.property("cubePainted").toBool();
            barMoved |= !view.hud->isVisible() || view.hud->pos().y() != bar.y();
        });
        const auto generation = view.shownGeneration();
        film("switch", 250, [&] { load("fe/mound.fe"); });
        QObject::disconnect(watch);
        check(wait(model) && view.shownGeneration() != generation, "the second model is loaded");
        check(!empty, "the first picture stays until the second arrives");
        check(!cubeGone && !barMoved, "the cube and the control bar stay in place");
    }
    // 4. The same file again.
    {
        double least = 1;
        auto watch = QObject::connect(&view, &QOpenGLWidget::frameSwapped, &shell, [&] { least = qMin(least, view.arrivalFrame().film); });
        const auto generation = view.shownGeneration();
        film("reload", 250, [&] { load("fe/mound.fe"); });
        QObject::disconnect(watch);
        check(wait(model) && view.shownGeneration() != generation, "the same file is loaded again");
        check(least == 1, "a reload fades and does not play the entrance");
    }
    // 5. Input, Reduced, Off.
    {
        QElapsedTimer clock;
        load("fe/cube.fe");
        check(wait([&] { return view.arriving() && view.hasSnapshot(); }, 5000), "an entrance starts");
        clock.start();
        QTest::mouseClick(&view, Qt::LeftButton, Qt::NoModifier, QPoint(20, view.height() / 2));
        const bool ended = wait([&] { return !view.arriving(); }, 5000);
        const auto took = clock.elapsed();
        check(ended && took < entrance * .25 + 400, QString("a click hurries it (%1 ms)").arg(took));
        Motion::setMode(Motion::Mode::Reduced);
        bool still = true;
        auto watch = QObject::connect(&view, &QOpenGLWidget::frameSwapped, &shell, [&] {
            still &= view.arrivalFrame().scale == 1 && !(view.arriving() && view.arrivalFrame().sweep && view.arrivalFrame().film < 1);
        });
        const int end = film("reduced", 250, [&] { load("fe/mound.fe"); });
        QObject::disconnect(watch);
        check(wait(model) && still, QString("Reduced fades and moves nothing (%1 ms)").arg(end));
        Motion::setMode(Motion::Mode::Off);
        load("fe/cube.fe");
        bool any = false;
        const auto generation = view.shownGeneration();
        check(wait([&] { any |= moving(); return model() && view.shownGeneration() != generation; }) && !any, "Off draws the model at once");
        Motion::setMode(Motion::Mode::Full);
    }
    // 6. Panels.
    {
        QTest::qWait(300);
        auto geometry = [&] {
            QStringList list;
            for (auto d : shell.findChildren<QDockWidget *>(QString(), Qt::FindDirectChildrenOnly))
                if (d->isVisible() && !d->visibleRegion().isEmpty())
                    list << QString("%1 %2,%3 %4x%5").arg(d->objectName()).arg(d->x()).arg(d->y()).arg(d->width()).arg(d->height());
            list.sort();
            return list;
        };
        const auto rest = geometry();
        QSet<int> widths;
        auto watch = QObject::connect(&view, &QOpenGLWidget::frameSwapped, &shell, [&] { widths.insert(view.width()); });
        film("panel-close", 150, [&] { chrome->setPanelCollapsed(true); });
        const auto closed = geometry();
        check(widths.size() == 1, QString("closing a panel lays the view out once (%1 widths)").arg(widths.size()));
        widths.clear();
        film("panel-open", 150, [&] { chrome->setPanelCollapsed(false); });
        check(widths.size() == 1, QString("opening a panel lays the view out once (%1 widths)").arg(widths.size()));
        QObject::disconnect(watch);
        check(geometry() == rest && closed != rest, "the panel returns to its size");
        film("drawer-close", 150, [&] { chrome->setDrawerCollapsed(true); });
        film("drawer-open", 150, [&] { chrome->setDrawerCollapsed(false); });
        check(geometry() == rest, "the drawer returns to its size");
        const auto full = picture();
        Motion::setMode(Motion::Mode::Off);
        view.finishArrival();
        view.update();
        QTest::qWait(100);
        check(full == picture(), "the model ends where motion Off draws it");
    }
    // More pictures for review: both themes, a curved, a string and a torus model.
    if (filming) {
        QGuiApplication::styleHints()->setColorScheme(Qt::ColorScheme::Light);
        QTest::qWait(300);
        const double direction[3] = {1, 1, 1};
        Motion::setMode(Motion::Mode::Full);
        for (const QString name : {"cat", "slidestr", "twointor"}) {
            film("more-" + name, 250, [&] {
                const auto generation = view.shownGeneration();
                load("fe/" + name + ".fe");
                wait([&] { return view.arriving() && view.shownGeneration() != generation; }, 5000);
                Motion::setMode(Motion::Mode::Off);
                view.standardView(direction);   // turned at once, so the front crosses a solid shape
                Motion::setMode(Motion::Mode::Full);
            });
        }
        QGuiApplication::styleHints()->setColorScheme(Qt::ColorScheme::Dark);
    }
    Motion::setMode(Motion::Mode::Off);
    log << "RESULT " << (passed ? "PASS" : "FAIL") << '\n';
    log.flush();
    engine.stop();
    wait([&] { return engine.finished; }, 10000);
    return passed ? 0 : 1;
}
