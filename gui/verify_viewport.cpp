#include "engine.h"
#include "shell.h"
#include "viewport.h"
#include "camera.h"
#include "snapshot.h"
#include <QApplication>
#include <QLineEdit>
#include <QLabel>
#include <QAction>
#include <QPlainTextEdit>
#include <QStatusBar>
#include <QFile>
#include <QFileInfo>
#include <QDir>
#include <QTextStream>
#include <QJsonDocument>
#include <QJsonObject>
#include <QElapsedTimer>
#include <QOpenGLContext>
#include <QScreen>
#include <QVector3D>
#include <QWindow>
#include <QtTest/QTest>
#include <QPushButton>
#include <cmath>
#ifdef Q_OS_WIN
#include <windows.h>
#endif

namespace {

// Largest entrywise difference between two cameras, for the log.
double cameraDifference(const Camera &a, const Camera &b)
{
    if (a.isEmpty() || b.isEmpty() || a.dimension != b.dimension) return 1e300;
    double worst = 0;
    for (int i = 0; i < a.view.size(); ++i)
        worst = qMax(worst, std::fabs(a.view.at(i) - b.view.at(i)));
    return worst;
}

#ifdef Q_OS_WIN
struct WindowScan { DWORD pid; int visible; };
BOOL CALLBACK countWindows(HWND window, LPARAM parameter)
{
    auto scan = reinterpret_cast<WindowScan *>(parameter);
    DWORD owner = 0;
    GetWindowThreadProcessId(window, &owner);
    if (owner == scan->pid && IsWindowVisible(window)) ++scan->visible;
    return TRUE;
}
// The isolated engine is built headless, so it must own no visible top-level
// window at all: a GLUT window opening beside the GUI would be exactly the
// failure this phase has to exclude.
int engineWindows(qint64 pid)
{
    if (pid <= 0) return -1;
    WindowScan scan{DWORD(pid), 0};
    EnumWindows(countWindows, reinterpret_cast<LPARAM>(&scan));
    return scan.visible;
}
#else
int engineWindows(qint64) { return -1; }
#endif

} // namespace

int verifyViewport(Shell &shell, Engine &engine, const QString &directory)
{
    // Pixel evidence is compared in the phase-17 Legacy picture (viewport design VD-5).
    shell.viewport->setPresentation(ViewPresentation::legacy());
    // Phase 09: the real GUI renders the real engine's real captured geometry
    // in the same window as its console, and the camera it navigates is the
    // engine's own view_matrix.
    QDir().mkpath(directory);
    QFile checks(directory + "/checks.txt");
    if (!checks.open(QIODevice::WriteOnly | QIODevice::Text)) return 2;
    QTextStream log(&checks);
    bool passed = true;
    auto check = [&](bool ok, const QString &name) {
        log << (ok ? "PASS " : "FAIL ") << name << '\n'; log.flush(); passed &= ok;
    };
    auto wait = [&](auto condition) {
        QElapsedTimer timer; timer.start();
        while (!condition() && !engine.failed && timer.elapsed() < 20000) QTest::qWait(20);
        return condition() && !engine.failed;
    };
    auto type = [&](const QString &text) {
        shell.input->setFocus(); shell.input->setText(text);
        QTest::keyClick(shell.input, Qt::Key_Return);
    };
    auto run = [&](const QString &command) {
        type(command);
        return wait([&] { return engine.ready; });
    };
    auto snapshots = [&] { return engine.geometrySnapshots; };
    auto awaitSnapshot = [&](quint64 before) {
        return wait([&] { return engine.geometrySnapshots > before &&
                                 shell.viewport->hasSnapshot(); });
    };
    // Wait for the engine's graphics prompt to appear among the records added
    // since `from`. Pausing a fixed time instead would race: a command_started
    // arrives before the prompt, and a letter typed too early is refused as
    // busy and silently does nothing.
    auto awaitGraphics = [&](quint64 from) {
        return wait([&] {
            const auto base=engine.recordNumber-engine.records.size();
            if(from<base) return false;
            for (qsizetype i = from-base; i < engine.records.size(); ++i)
                if (engine.records.at(i).contains("\"input_context\":\"graphics\""))
                    return true;
            return false;
        });
    };

    check(QGuiApplication::platformName() == "windows" && shell.windowHandle()->isExposed(),
          "real native Windows window exposed");
    check(shell.viewport->isValid() && shell.viewport->context() &&
          shell.viewport->context()->isValid() && shell.viewport->frames > 0 &&
          shell.viewport->failure.isEmpty(), "actual OpenGL widget drawing");
    log << "GL renderer " << shell.viewport->renderer
        << " version " << shell.viewport->version << '\n';
    const auto renderer = shell.viewport->renderer.toLower();
    check(!renderer.isEmpty() && !renderer.contains("software") &&
          !renderer.contains("llvmpipe") && !renderer.contains("gdi generic") &&
          !renderer.contains("swiftshader"), "hardware GL context, not a rasterizer");

    if (!engine.ready && engine.boundary == "NO_MODEL") {
        type(QFileInfo("fe/cube.fe").absoluteFilePath());
    }
    check(wait([&] { return engine.ready; }), "real engine startup at READY_MAIN");
    if (!engine.ready) { log << "RESULT FAIL\n"; return 1; }

    // The shell asks the engine to display once a model exists; that is an
    // ordinary toggle command, echoed in the transcript, not a poll.
    check(wait([&] { return shell.viewport->hasSnapshot(); }),
          "the viewport renders a real published snapshot in the console window");
    check(shell.transcript->toPlainText().contains("autodisplay on"),
          "the display request is visible in the transcript");
    const auto &first = shell.viewport->snapshot();
    const auto facetsPublished = engine.stateValues.value("counts").toObject()
                                     .value("facets").toString().toULongLong();
    check(quint64(first.facets.size()) == facetsPublished && facetsPublished > 0,
          "the drawn facet count equals the engine's authoritative facet count");
    check(first.viewDimension > 0 && !shell.viewport->published.isEmpty(),
          "the snapshot published the engine's camera");
    log << "space_dimension " << first.spaceDimension << " view_dimension "
        << first.viewDimension << " facets " << first.facets.size()
        << " edges " << first.edges.size() << '\n';

    // No GLUT window may open in bridge mode.
    const int engineWindowCount = engineWindows(engine.childProcessId());
    log << "visible top-level windows owned by the engine process: "
        << engineWindowCount << '\n';
    check(engineWindowCount == 0, "the isolated engine opens no window of its own");

    // The cube evolves in the same window as its console.
    const auto beforeEvolve = snapshots();
    const auto pixelsBefore = shell.viewport->grabFramebuffer();
    check(run("g 10"), "g 10 completes through the console");
    check(awaitSnapshot(beforeEvolve), "evolving republishes geometry into the viewport");
    QTest::qWait(150);
    check(pixelsBefore != shell.viewport->grabFramebuffer(),
          "the rendered image actually changed as the cube evolved");
    check(wait([&] { return engine.stateValues.value("total_energy").toString()
                                .toDouble() < 6.0; }),
          "the published energy fell below the loaded cube's 6");

    const auto beforeRefine = snapshots();
    const auto facetsBefore = quint64(shell.viewport->snapshot().facets.size());
    check(run("r"), "refine completes through the console");
    check(awaitSnapshot(beforeRefine), "refinement republishes geometry");
    check(quint64(shell.viewport->snapshot().facets.size()) == 4 * facetsBefore,
          "the refined snapshot draws four primitives per original facet");
    shell.screen()->grabWindow(shell.winId()).save(directory + "/evolved.png");

    // ---- camera agreement -------------------------------------------------
    // The engine's own graphics command and a pointer drag must be the same
    // operation, because the GUI camera *is* view_matrix[][]. Assigning that
    // array does not make the engine redisplay, so the engine's camera is read
    // back from the interpreter itself rather than waited for on the wire.
    const int dimension = shell.viewport->published.dimension;
    auto readView = [&](const QString &tag) {
        Camera result;
        const QString path = QDir(directory).filePath("view-" + tag + ".txt");
        QFile::remove(path);
        QString body;
        for (int i = 0; i < dimension; ++i)
            for (int j = 0; j < dimension; ++j)
                body += QString("printf \"VM %.17g\\n\",view_matrix[%1][%2]; ")
                            .arg(i + 1).arg(j + 1);
        if (!run("{ " + body + "} >>> \"" + QDir::fromNativeSeparators(path) + "\"")) return result;
        QFile file(path);
        if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) return result;
        const auto text = QString::fromUtf8(file.readAll());
        // Split on the tag itself rather than on line breaks: the separator is
        // the engine's, and a wrong assumption about it must not look like a
        // camera mismatch.
        QVector<double> values;
        const auto parts = text.split("VM ", Qt::SkipEmptyParts);
        for (const auto &part : parts) {
            bool ok = false;
            const double value = part.trimmed().toDouble(&ok);
            if (ok) values.append(value);
        }
        if (values.size() != dimension * dimension) return result;
        result.dimension = dimension;
        result.view = values;
        return result;
    };

    const Camera origin = readView("origin");
    check(!origin.isEmpty(), "the interpreter reports its own view_matrix");
    check(cameraDifference(origin, shell.viewport->published) == 0.0,
          "the published camera equals the interpreter's view_matrix exactly");

    const auto beforeSpin = snapshots();
    auto mark = engine.recordNumber;
    type("s");
    check(awaitGraphics(mark), "typed s reaches the engine's graphics prompt");
    mark = engine.recordNumber;
    type("r");
    check(awaitGraphics(mark), "the graphics prompt returns after the typed r");
    check(run("q"), "typed q leaves the graphics prompt for READY_MAIN");
    check(awaitSnapshot(beforeSpin), "the graphics-mode view change republishes geometry");
    const Camera typedSpin = shell.viewport->published;
    check(cameraDifference(typedSpin, origin) > 1e-9,
          "the typed graphics command actually moved the engine camera");
    check(cameraDifference(readView("typed"), typedSpin) == 0.0,
          "the snapshot after s/r/q carries the interpreter's new view_matrix");

    // Put the engine camera back, then reach the same place with the pointer.
    shell.viewport->camera = origin;
    shell.viewport->previewing = true;
    check(shell.viewport->commitCamera(), "the GUI commits a camera as engine commands");
    check(wait([&] { return engine.ready; }), "the camera commit completes at a boundary");
    check(cameraDifference(readView("restored"), origin) <= 1e-12,
          "the engine's view_matrix is exactly the camera the GUI committed");

    shell.viewport->setFocus();
    // A drag that starts on the model orbits about the picked point, so start
    // where nothing is picked: then it orbits about the scene centre, as r does.
    // The fixed (160,140) used before D-238 can land on the model.
    QPoint from(160, 140);
    log << "pixel 160,140 picks the model: " << shell.viewport->pickAt(from).hit << '\n';
    // degreesPerPixel is 0.5, so twelve pixels is the engine's own 6-degree step.
    const QPoint step(int(6.0 / Viewport::degreesPerPixel), 0);
    auto empty = [&](const QPoint &p) {
        return !shell.viewport->pickAt(p).hit &&
               shell.viewport->cubeHit(p).kind == ViewCube::HitKind::None;
    };
    bool found = false;
    for (int y = 20; y < shell.viewport->height() - 20 && !found; y += 10)
        for (int x = 20; x + step.x() < shell.viewport->width() - 20 && !found; x += 10)
            if (empty(QPoint(x, y)) && empty(QPoint(x, y) + step)) { from = QPoint(x, y); found = true; }
    check(found, QString("an empty pixel to start the drag from: %1,%2").arg(from.x()).arg(from.y()));
    const QPoint to = from + step;
    QTest::mousePress(shell.viewport, Qt::LeftButton, Qt::NoModifier, from);
    QTest::mouseMove(shell.viewport, to, 40);
    const double dragged = cameraDifference(shell.viewport->camera, typedSpin);
    log << "pointer drag vs typed graphics r, largest entry difference: "
        << QString::number(dragged, 'g', 6) << " (viewport " << shell.viewport->width() << 'x'
        << shell.viewport->height() << ", moved from the restored camera "
        << QString::number(cameraDifference(shell.viewport->camera, origin), 'g', 6) << ")\n";
    check(dragged <= 1e-9, "a pointer drag reaches the same camera as the typed r");
    check(shell.viewport->previewing, "dragging previews locally without an engine round trip");
    QTest::mouseRelease(shell.viewport, Qt::LeftButton, Qt::NoModifier, to);
    check(wait([&] { return engine.ready && !shell.viewport->previewing; }),
          "releasing commits the drag at an engine boundary");
    const double committed = cameraDifference(readView("dragged"), typedSpin);
    log << "engine view_matrix after the drag vs after the typed r, largest entry difference: "
        << QString::number(committed, 'g', 6) << '\n';
    check(committed <= 1e-9,
          "the engine's own camera after the drag equals the one the typed r produced");

    // Vertical input must move toward the pointer/key direction on screen.
    // With an identity camera, positive model x is the near-facing depth axis.
    const Camera beforeVertical=shell.viewport->camera;
    Camera vertical;
    vertical.setIdentity(4);
    shell.viewport->camera=vertical;
    const double front[3]={1,0,0};
    QPointF beforePixel,afterPixel;
    check(shell.viewport->projectPoint(front,&beforePixel),"vertical rotation reference projects");
    shell.viewport->orbit(0,12);
    check(shell.viewport->projectPoint(front,&afterPixel) && afterPixel.y()>beforePixel.y(),
          "downward drag moves the front of the model downward on screen");
    shell.viewport->camera=vertical;
    QTest::keyClick(shell.viewport,Qt::Key_Up);
    check(wait([&] { return engine.ready; }),"Up arrow camera commit completes");
    check(shell.viewport->projectPoint(front,&afterPixel) && afterPixel.y()<beforePixel.y(),
          "Up arrow rotates the front of the model upward on screen");
    QTest::keyClick(shell.viewport,Qt::Key_Down);
    check(wait([&] { return engine.ready; }),"Down arrow camera commit completes");
    check(cameraDifference(shell.viewport->camera,vertical)<=1e-12,
          "Down arrow reverses the Up arrow rotation");
    shell.viewport->camera=beforeVertical;
    shell.viewport->previewing=true;
    check(shell.viewport->commitCamera() && wait([&] { return engine.ready; }),
          "restore camera after vertical direction checks");

    // Zoom agrees too: one wheel notch is the graphics 'z' step.
    const Camera beforeZoom = readView("prezoom");
    Camera expectedZoom = beforeZoom;
    expectedZoom.zoom(Viewport::zoomPerNotch);
    mark = engine.recordNumber;
    type("s");
    check(awaitGraphics(mark), "the graphics prompt opens for the zoom");
    mark = engine.recordNumber;
    type("z");
    check(awaitGraphics(mark), "the graphics prompt returns after the typed z");
    check(run("q"), "leaving the graphics prompt after z");
    const double zoomDifference = cameraDifference(readView("zoomed"), expectedZoom);
    log << "typed graphics z vs one viewport zoom notch, largest entry difference: "
        << QString::number(zoomDifference, 'g', 6) << '\n';
    check(zoomDifference <= 1e-9, "one viewport zoom notch equals the typed graphics z");

    // ---- fit --------------------------------------------------------------
    if (auto fit = shell.findChild<QAction *>("fitViewAction")) fit->trigger();
    check(wait([&] { return engine.ready; }), "Fit commits a camera at a boundary");
    const Camera fitted = shell.viewport->camera;
    check(cameraDifference(readView("fitted"), fitted) <= 1e-12,
          "the engine holds exactly the camera Fit computed");
    {
        const auto &scene = shell.viewport->snapshot();
        double low[3], high[3];
        bool inside = scene.bounds(low, high) && !fitted.isEmpty();
        const auto modelView = fitted.modelView();
        for (const auto &f : scene.facets)
            for (int i = 0; i < 3 && inside; ++i) {
                const auto mapped = modelView.map(QVector3D(float(f.point[i][0]),
                    float(f.point[i][1]), float(f.point[i][2])));
                for (int k = 0; k < 3; ++k)
                    if (std::fabs(mapped[k]) > 1.0f + 1e-4f) inside = false;
            }
        check(inside, "after Fit every drawn corner lies inside the engine's [-1,1] cube");
    }
    shell.screen()->grabWindow(shell.winId()).save(directory + "/fitted.png");

    // An oblique camera, so the capture shows real shading rather than a view
    // straight down a model axis, where every visible normal faces the viewer.
    {
        Camera oblique = fitted;
        oblique.spin(30.0 * 3.14159265358979323846 / 180);
        oblique.tip(25.0 * 3.14159265358979323846 / 180);
        shell.viewport->camera = oblique;
        shell.viewport->previewing = true;
        check(shell.viewport->commitCamera(), "an oblique camera commits");
        check(wait([&] { return engine.ready; }), "the oblique camera completes at a boundary");
        check(cameraDifference(readView("oblique"), oblique) <= 1e-12,
              "the engine holds exactly the oblique camera");
        QTest::qWait(200);
        shell.viewport->grabFramebuffer().save(directory + "/oblique.png");
    }

    mark=engine.recordNumber;type("s");
    check(awaitGraphics(mark),"graphics prompt for refused camera commit");
    const auto promptHistory=shell.historyRecords.size();
    shell.viewport->orbit(5,2);
    check(!shell.viewport->commitCamera() && shell.viewport->previewing,
          "prompt boundary refuses camera and retains preview");
    auto chip=shell.findChild<QWidget *>("cameraCommitChip");
    auto commitButton=shell.findChild<QPushButton *>("cameraCommitButton");
    check(chip && !chip->isHidden() && commitButton,"uncommitted camera chip offers explicit Commit");
    check(shell.historyRecords.size()==promptHistory,"refused camera sends nothing to History");
    check(run("q") && shell.viewport->previewing,"leaving prompt never auto-commits camera preview");
    const auto retryHistory=shell.historyRecords.size();
    if(commitButton)QTest::mouseClick(commitButton,Qt::LeftButton);
    check(wait([&]{return engine.ready;}) && !shell.viewport->previewing &&
          shell.historyRecords.size()==retryHistory+1 && chip && chip->isHidden(),
          "explicit Commit sends one camera command and hides chip");

    // A later ordinary command still works, and the engine still owns truth.
    check(run("print 31416"), "a later console command still completes");
    check(wait([&] { return engine.stdoutBytes.contains("31416"); }),
          "its output reached the transcript");
    check(engineWindows(engine.childProcessId()) == 0,
          "the engine still owns no window after all view operations");
    check(shell.viewport->failure.isEmpty(), "no OpenGL failure during the session");
    log << "camera commits made by the viewport: " << shell.viewport->commits << '\n';

    {   // QA-005: at 1024x640 the HUD and its collapse button stay inside the viewport.
        const QSize wide = shell.size();
        shell.resize(1024, 640);
        for (int i = 0; i < 30 && shell.width() != 1024; ++i) QTest::qWait(10);
        QTest::qWait(100);
        auto *hud = shell.viewport->findChild<QWidget *>("viewportHud");
        auto *collapse = shell.viewport->findChild<QWidget *>("hud_viewport.collapse");
        const QRect area = shell.viewport->rect();
        const QRect hudRect = hud ? hud->geometry() : QRect();
        const QRect button = collapse && hud ? QRect(collapse->mapTo(shell.viewport, QPoint()), collapse->size()) : QRect();
        int shown = 0;
        if (hud) for (auto *b : hud->findChildren<QWidget *>()) if (b->objectName().startsWith("hud_") && b->isVisibleTo(hud)) ++shown;
        log << "MEASURED 1024x640: window " << shell.width() << "x" << shell.height() << ", viewport " << area.width()
            << ", HUD " << hudRect.x() << "+" << hudRect.width() << ", collapse " << button.x() << "+" << button.width()
            << ", shown HUD buttons " << shown << '\n';
        check(hud && hud->isVisible() && area.contains(hudRect) && collapse && collapse->isVisible() && area.contains(button) && shown > 1,
              "at 1024x640 the HUD and its collapse button fit inside the viewport");
        shell.resize(wide);
        for (int i = 0; i < 30 && shell.size() != wide; ++i) QTest::qWait(10);
        QTest::qWait(100);
        int all = 0, shownWide = 0;
        if (hud) for (auto *b : hud->findChildren<QWidget *>()) if (b->objectName().startsWith("hud_")) { ++all; if (b->isVisibleTo(hud)) ++shownWide; }
        log << "MEASURED wide again: viewport " << shell.viewport->width() << ", shown HUD buttons " << shownWide << " of " << all << '\n';
        check(hud && collapse && area.width() < shell.viewport->width() && shell.viewport->rect().contains(hud->geometry()) && shownWide == all,
              "the HUD shows every control again after the window widens");
    }

    QTest::qWait(300);
    shell.screen()->grabWindow(shell.winId()).save(directory + "/window.png");
    shell.viewport->grabFramebuffer().save(directory + "/viewport.png");
    for (const auto &pair : {qMakePair("stdout.txt", engine.stdoutBytes),
                             qMakePair("stderr.txt", engine.stderrBytes)}) {
        QFile file(directory + "/" + pair.first);
        if (file.open(QIODevice::WriteOnly)) file.write(pair.second);
    }
    QFile events(directory + "/events.jsonl");
    if (events.open(QIODevice::WriteOnly))
        events.write((engine.records.join('\n') + "\n").toUtf8());
    QFile manifest(directory + "/geometry-manifest.json");
    if (manifest.open(QIODevice::WriteOnly))
        manifest.write(QJsonDocument(engine.geometryManifest).toJson());

    shell.close();
    check(wait([&] { return engine.finished; }), "clean shutdown and child exit");
    log << "RESULT " << (passed ? "PASS" : "FAIL") << '\n';
    return passed ? 0 : 1;
}
