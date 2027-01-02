// --verify-boot-screen DIR (D-309). This one route starts with the loading
// screen, off the desktop, so the real start-up path is measured: time to the
// first frame, even frames while the GUI thread builds the window, captions
// that follow the work, and Evolve behind it. It then skips a second splash,
// fades a still one, and draws the mockup's moments off screen.
#include "boot/bootscene.h"
#include "boot/bootsplash.h"
#include "commandhistory.h"
#include "engine.h"
#include "fluid/browseroverlay.h"
#include "ide/editorworkspace.h"
#include "shell.h"
#include <QApplication>
#include <QDir>
#include <QDockWidget>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QLineEdit>
#include <QOffscreenSurface>
#include <QOpenGLContext>
#include <QOpenGLFramebufferObject>
#include <QPainter>
#include <QTextStream>
#include <QToolBar>
#include <QtTest/QTest>
#ifdef Q_OS_WIN
#include <windows.h>
#include <dwmapi.h>
#endif

int verifyBootScreen(Shell &shell, Engine &engine, const QString &directory)
{
    QDir().mkpath(directory);
    const QDir out(QFileInfo(directory).absoluteFilePath());
    QFile file(out.filePath("checks.txt"));
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) return 2;
    QTextStream log(&file);
    bool passed = true;
    const auto check = [&](bool ok, const QString &name) {
        log << (ok ? "PASS " : "FAIL ") << name << Qt::endl;
        passed &= ok;
    };
    const auto waitFor = [](auto predicate, int limit) {
        QElapsedTimer t;
        t.start();
        while (!predicate() && t.elapsed() < limit) QTest::qWait(10);
        return bool(predicate());
    };
    const auto frameRect = [](QWindow *window, bool visible) {
#ifdef Q_OS_WIN
        RECT r{};
        const HWND handle = reinterpret_cast<HWND>(window->winId());
        if (visible) DwmGetWindowAttribute(handle, DWMWA_EXTENDED_FRAME_BOUNDS, &r, sizeof r);
        else GetWindowRect(handle, &r);
        return QRect(QPoint(r.left, r.top), QPoint(r.right, r.bottom));
#else
        return visible ? window->frameGeometry() : window->geometry();
#endif
    };
    const auto statistics = [&](const Boot::Splash::Trace &trace, const QString &name) {
        auto sorted = trace.frameMs;
        std::sort(sorted.begin(), sorted.end());
        const auto at = [&](double q) { return sorted.empty() ? 0.0 : double(sorted[size_t(q * double(sorted.size() - 1))]); };
        log << "INFO " << name << ": " << sorted.size() << " frames, median " << at(0.5) << " ms, 99% " << at(0.99)
            << " ms, longest " << at(1) << " ms; backdrop " << trace.backdropMs << " ms, window " << trace.windowMs << " ms, first frame " << trace.firstFrameMs
            << " ms, leaves " << trace.leaveMs << " ms, ends " << trace.endMs << " ms" << Qt::endl;
        for (const auto &[when, draw, swap] : trace.stalls)
            log << "INFO " << name << " long frame at " << when << " ms: drawing " << draw << " ms, swapping " << swap << " ms" << Qt::endl;
        return std::array<double, 3>{at(0.5), at(0.99), at(1)};
    };

    // ---- 1. the real start ----
    Boot::Splash *splash = Boot::Splash::newest();
    check(splash, "the start shows the loading screen");
    if (!splash) return 1;
    const bool covering = !splash->over() && !splash->leaving();
    check(covering, "the window is complete while the loading screen still covers it");
    if (covering) {
        const QRect mine = frameRect(splash, false), theirs = frameRect(shell.windowHandle(), true);
        log << "INFO splash " << mine.x() << ',' << mine.y() << ' ' << mine.width() << 'x' << mine.height() << ", window "
            << theirs.x() << ',' << theirs.y() << ' ' << theirs.width() << 'x' << theirs.height() << Qt::endl;
        check(mine == theirs, "it covers the main window exactly");
        check(mine.right() < 0 && mine.bottom() < 0, "off the desktop");
#ifdef Q_OS_WIN
        check(GetWindow(reinterpret_cast<HWND>(splash->winId()), GW_OWNER) == reinterpret_cast<HWND>(shell.winId()),
              "the main window owns it, so it stays above");
#endif
    }
    check(waitFor([&] { return splash->over(); }, 15000), "the loading screen ends by itself");
    const auto trace = splash->trace;
    log << "INFO renderer " << trace.renderer << "; process start to splash " << trace.processMs << " ms" << Qt::endl;
    const auto live = statistics(trace, "start");
    for (const auto &[ms, text] : trace.captions) log << "INFO caption " << ms << " ms " << text << Qt::endl;
    check(trace.backdropMs > 0 && trace.backdropMs < 150, "the background shows within 0.15 s of QApplication");
    check(trace.firstFrameMs > 0 && trace.firstFrameMs < 700, "the moving picture shows within 0.7 s");
    check(live[0] < 18 && live[1] < 40, "frames stay even while the window is built");
    QStringList captions;
    for (const auto &entry : trace.captions) captions << entry.second;
    check(captions.first() == Boot::caption(0) && captions.last() == "Engine ready", "captions run from Starting the engine to Engine ready");
    check(trace.strays.isEmpty(), "no other window flashes up meanwhile " + trace.strays.join(", "));
    check(trace.barAtLeave >= 1, "the bar is full before the picture leaves");
    check(shell.workspace() == Shell::Workspace::Evolve && !shell.designMode && !shell.editorMode, "the program lands on Evolve");
    check(shell.browser && shell.editorWorkspace, "Design and the Editor are already built");
    check(!shell.editorWorkspace->isVisible() && !shell.browser->isVisible(), "and neither shows in Evolve");
    check(waitFor([&] { return engine.haveState && !engine.busy() && engine.boundary == "NO_MODEL"; }, 5000) && !engine.failed,
          "the engine waits for a model");
    check(shell.historyRecords.isEmpty(), "loading sends no engine command");
    check(shell.isVisible() && shell.isEnabled() && shell.windowHandle()->isExposed(), "the main window is ready for use");
    shell.grab().save(out.filePath("landing.png"));
    QElapsedTimer opening;
    opening.start();
    shell.selectWorkspace(Shell::Workspace::Design, Shell::WorkspaceReason::User);
    QCoreApplication::processEvents();
    log << "INFO first switch to Design " << opening.restart() << " ms" << Qt::endl;
    shell.selectWorkspace(Shell::Workspace::Editor, Shell::WorkspaceReason::User);
    QCoreApplication::processEvents();
    log << "INFO first switch to Editor " << opening.elapsed() << " ms" << Qt::endl;
    shell.selectWorkspace(Shell::Workspace::Evolve, Shell::WorkspaceReason::User);

    // ---- 2. skip, and keys typed meanwhile ----
    Boot::Splash::Options options;
    options.frame = shell.frameGeometry();
    options.activate = false;
    {
        auto second = Boot::Splash::open(options);
        check(bool(second), "a second loading screen opens");
        if (second) {
            second->attach(&shell);
            shell.input->clear();
            shell.input->setFocus();
            QTest::qWait(300);
            QTest::keyClick(shell.windowHandle(), Qt::Key_G);
            check(shell.input->text().isEmpty() && !second->leaving(), "a typed letter does not reach the window or skip");
            QElapsedTimer t;
            t.start();
            QTest::keyClick(shell.windowHandle(), Qt::Key_Escape);
            check(waitFor([&] { return second->leaving(); }, 500) && t.elapsed() < 150, "Escape skips at once");
            check(waitFor([&] { return second->over(); }, 4000), "and the picture gives way");
            log << "INFO skip took " << t.elapsed() << " ms" << Qt::endl;
            statistics(second->trace, "skip");
        }
    }
    // ---- 3. Reduced motion ----
    options.animated = false;
    options.fadeMs = 120;
    {
        auto third = Boot::Splash::open(options);
        check(bool(third), "a still loading screen opens");
        if (third) {
            third->attach(&shell);
            QTest::qWait(200);
            QElapsedTimer t;
            t.start();
            third->setLoaded(Boot::EngineFailed);
            check(waitFor([&] { return third->over(); }, 2000) && t.elapsed() < 600, "Reduced motion ends with a short fade, no droplets");
            check(third->trace.captions.back().second == "The engine did not start", "a failed engine is named");
        }
    }
    check(shell.isVisible() && shell.windowHandle()->isExposed(), "the main window outlives its loading screens");

    // ---- 4. the mockup's moments (six seconds of loading), off screen ----
    QOffscreenSurface surface;
    surface.create();
    QOpenGLContext context;
    context.setFormat(surface.requestedFormat());
    check(context.create() && context.makeCurrent(&surface), "off-screen OpenGL");
    {
        Boot::Scene scene;
        check(scene.initialize(), "shaders build " + scene.error);
        const QSize size(1280, 826);
        QOpenGLFramebufferObject target(size);
        // The turn reaches past the icon's tile and is never cut off.
        for (int i = 0; i <= 24; ++i) {
            Boot::Frame frame;
            const double t = 2.1 + i * 0.04;
            frame.pose = Boot::poseAt(t);
            scene.draw(frame, size, target.handle());
            const QImage image = target.toImage();
            image.copy(460, 150, 360, 360).save(out.filePath(QString("flip%1.png").arg(int(std::lround(t * 100)), 4, 10, QChar('0'))));
            int edge = 0;
            for (int k = 0; k < 300; ++k)
                for (const QPoint p : {QPoint(490 + k, 181), QPoint(490 + k, 478), QPoint(491, 180 + k), QPoint(788, 180 + k)})
                    edge = std::max(edge, qRed(image.pixel(p)));
            if (edge > 60) check(false, QString("the hourglass is cut off at %1 s").arg(t));
        }
        const QDir references("planning/gui/validation/boot-screen/reference");
        for (const double t : {0.05, 0.9, 1.8, 2.5, 3.5, 4.5, 6.5, 7.3, 7.8, 8.3, 8.8, 9.8}) {
            Boot::Frame frame;
            frame.pose = Boot::poseAt(t);
            const double changes[] = {0, 2, 4, 6};
            for (int i = 0; i < 4; ++i) if (t >= changes[i]) { frame.step = i; frame.captionMix = Boot::clamp((t - changes[i]) / 0.3); }
            frame.bar = Boot::ease(t / 6);
            frame.melt = Boot::clamp((t - 7) / Boot::MeltSeconds);
            scene.draw(frame, size, target.handle());
            const QImage image = target.toImage();
            const QString name = QString("t%1.png").arg(int(std::lround(t * 100)), 4, 10, QChar('0'));
            image.save(out.filePath(name));
            if (t > 9) {
                bool empty = true;
                for (int y = 0; y < image.height(); y += 3) for (int x = 0; x < image.width(); x += 3) empty &= qAlpha(image.pixel(x, y)) == 0;
                check(empty, "nothing is left at the end");
                continue;
            }
            // The references show the revealed window as magenta.
            QImage mine(size, QImage::Format_RGB32);
            mine.fill(QColor(255, 0, 255));
            {
                QPainter painter(&mine);
                painter.drawImage(0, 0, image.convertToFormat(QImage::Format_ARGB32_Premultiplied));
            }
            mine = mine.scaled(320, 206, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
            const QImage wanted = QImage(references.filePath(name)).convertToFormat(QImage::Format_RGB32);
            double sum = 0;
            int count = 0;
            if (wanted.size() == mine.size())
                for (int y = 0; y < mine.height(); ++y) for (int x = 0; x < mine.width(); ++x) {
                    const QRgb a = mine.pixel(x, y), b = wanted.pixel(x, y);
                    sum += std::abs(qRed(a) - qRed(b)) + std::abs(qGreen(a) - qGreen(b)) + std::abs(qBlue(a) - qBlue(b));
                    count += 3;
                }
            const double mean = count ? sum / count : 255;
            check(mean < 2, QString("%1 matches the mockup, mean difference %2 of 255").arg(name).arg(mean, 0, 'f', 2));
        }
    }
    context.doneCurrent();
    log << "RESULT " << (passed ? "PASS" : "FAIL") << '\n';
    return passed ? 0 : 1;
}
