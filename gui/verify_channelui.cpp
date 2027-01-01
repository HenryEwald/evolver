#include "verify_workspacecommon.h"
#include "commandhistory.h"
#include "shell.h"
#include "engine.h"
#include "viewport.h"
#include "verifycapture.h"
#include "ribbon.h"
#include "actions.h"
#include <QTabBar>
#include "authoring/validation.h"
#include "fluid/checksmodel.h"
#include "fluid/fluidshape.h"
#include "fluid/gizmo.h"
#include "fluid/generator.h"
#include "fluid/placefluid.h"
#include "fluid/placefluidpanel.h"
#include "fluid/sketchcontroller.h"
#include "fluid/sectionpanel.h"
#include <QAbstractButton>
#include <QAction>
#include <QCheckBox>
#include <QComboBox>
#include <QDir>
#include <QDockWidget>
#include <QElapsedTimer>
#include <QStatusBar>
#include "ide/programrunner.h"
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QLabel>
#include <QLineEdit>
#include <QPainter>
#include <QPushButton>
#include <QScrollArea>
#include <QTableWidget>
#include <QTextStream>
#include <QToolButton>
#include <QTreeWidget>
#include <QWindow>
#include <QtTest/QTest>
#include <cmath>

// Task 40 (checkpoint B): channel authoring through the production controls in
// the real window: the Ellipse tool, Extrude as Tube wall, Tube wall
// Properties, Place fluid for each shape, Checks with an error and its Fix,
// the starting-shape radio, then Generate, Preview, Apply, Solve, Update report
// (Interface shape) and Check stability in the real engine.

int verifyChannelAuthoring(Shell &shell, Engine &active, const QString &directory)
{
    using namespace Fluid;
    QDir().mkpath(directory);
    const QDir out(QFileInfo(directory).absoluteFilePath());
    QFile checks(out.filePath("checks.txt"));
    if (!checks.open(QIODevice::WriteOnly | QIODevice::Text))
        return 2;
    QTextStream log(&checks);
    bool passed = true;
    auto check = [&](bool ok, const QString &what) {
        log << (ok ? "PASS " : "FAIL ") << what << '\n';
        log.flush();
        passed &= ok;
        return ok;
    };
    auto wait = [&](auto condition, int limit = 30000) {
        QElapsedTimer t;
        t.start();
        while (!condition() && t.elapsed() < limit)
            QTest::qWait(20);
        return condition();
    };
    auto settle = [&](Engine &e, int limit = 30000) {
        return wait([&] { return e.ready && !e.busy() && e.inputContext().isEmpty(); }, limit) && (QTest::qWait(120), e.ready && !e.busy());
    };
    auto capture = [&](const QString &name) {
        QTest::qWait(150);
        const bool window = Verify::captureWindow(&shell, out, name);
        auto picture = shell.grab();
        QPainter painter(&picture);
        painter.drawImage(QRect(shell.viewport->mapTo(&shell, QPoint()), shell.viewport->size()), shell.viewport->grabFramebuffer());
        for (auto overlay : shell.viewport->parentWidget()->findChildren<QWidget *>(QString(), Qt::FindDirectChildrenOnly))
            if (overlay != shell.viewport && overlay->isVisible())
                overlay->render(&painter, overlay->mapTo(&shell, QPoint()));
        painter.end();
        check(window && picture.save(out.filePath(name + "-composited.png")), "whole-window capture " + name);
    };
    auto button = [&](const QString &name) {
        auto b = shell.findChild<QAbstractButton *>(name);
        const bool ok = b && b->isVisible() && b->isEnabled();
        check(ok, "control " + name + " visible and enabled");
        if (ok) b->click();
        QTest::qWait(80);
        return ok;
    };
    auto ribbon = [&](const QString &id) {
        // Click the action's tab first, as a user would.
        if (const auto *spec = Actions::find(id); spec && !spec->ribbonTab.isEmpty())
            if (auto tabs = shell.findChild<QTabBar *>("designRibbonTabs"))
                for (int i = 0; i < tabs->count(); ++i)
                    if (tabs->tabText(i) == spec->ribbonTab && tabs->currentIndex() != i) {
                        QTest::mouseClick(shell.windowHandle(), Qt::LeftButton, Qt::NoModifier, tabs->mapTo(&shell, tabs->tabRect(i).center()));
                        QTest::qWait(200);
                    }
        auto control = shell.ribbon ? shell.ribbon->button(id) : nullptr;
        const bool ok = control && control->isVisible() && control->isEnabled();
        check(ok, "ribbon " + id + " visible and enabled");
        if (ok) QTest::mouseClick(shell.windowHandle(), Qt::LeftButton, Qt::NoModifier, control->mapTo(&shell, control->rect().center()));
        QTest::qWait(150);
        return ok;
    };
    auto choose = [&](const QString &name, const QString &text) {
        auto box = shell.findChild<QComboBox *>(name);
        const int index = box ? box->findText(text) : -1;
        if (!check(box && index >= 0, "choice " + name + " offers " + text)) return false;
        box->setCurrentIndex(index);
        emit box->activated(index);
        QTest::qWait(250);
        return true;
    };
    auto type = [&](const QString &name, const QString &text) {
        // A Properties row is shown once the rebuilt panel has been laid
        // out; under load that can take longer than select()'s 200 ms.
        QPointer<QLineEdit> edit;
        wait([&] { edit = shell.findChild<QLineEdit *>(name); return edit && edit->isVisible(); }, 3000);
        if (!check(edit && edit->isVisible(), "field " + name)) return false;
        edit->setFocus();
        edit->selectAll();
        QTest::keyClicks(edit, text);
        QTest::keyClick(edit, Qt::Key_Tab);
        QTest::qWait(150);
        return true;
    };
    auto select = [&](const QString &text) {
        auto tree = shell.findChild<QTreeWidget *>("designTree");
        const auto items = tree ? tree->findItems(text, Qt::MatchExactly | Qt::MatchRecursive) : QList<QTreeWidgetItem *>();
        if (!check(!items.isEmpty(), "Browser item " + text)) return (QTreeWidgetItem *)nullptr;
        tree->setCurrentItem(items.first());
        QTest::qWait(200);
        return items.first();
    };
    auto onSketch = [&](QPointF p) { return shell.viewport->mapTo(&shell, shell.viewport->sketchPixel(p).toPoint()); };
    auto sketchClick = [&](QPointF p) {
        QTest::mouseMove(shell.windowHandle(), onSketch(p));
        QTest::qWait(40);
        QTest::mouseClick(shell.windowHandle(), Qt::LeftButton, Qt::NoModifier, onSketch(p));
        QTest::qWait(60);
    };
    // A pixel where the Design pick hits the host wall, from projected wall points.
    auto wallPixel = [&](const Id &host, double sHint) -> std::optional<QPoint> {
        Feature probe;
        probe.dims["host"] = host;
        const auto profile = fluidShapeHost(shell.design, probe, nullptr);
        if (!profile) return std::nullopt;
        const auto clip = shell.viewport->projectionMatrix() * shell.viewport->camera.modelView();
        for (int k = 0; k < 64; ++k) {
            const double s = std::fmod(sHint + (k % 32) / 32.0, 1.0);
            const Vec3 p = prismPoint(*profile, s, k < 32 ? 1.0 : 2.0);   // inside the drawn length [0, display]
            const QVector4D c = clip * QVector4D(float(p.x), float(p.y), float(p.z), 1);
            if (std::fabs(c.w()) < 1e-12) continue;
            const QPointF pixel((c.x() / c.w() + 1) / 2 * shell.viewport->width(), (1 - c.y() / c.w()) / 2 * shell.viewport->height());
            const auto pick = pickDesign(shell.viewport->designScene(), clip, shell.viewport->size(), pixel, true);
            // The point must reach the viewport, not the Place fluid frame over it.
            const QPoint inWindow = shell.viewport->mapTo(&shell, pixel.toPoint());
            // Re-pick at the integer pixel a click delivers; thin wall slivers can miss.
            const auto rounded = pickDesign(shell.viewport->designScene(), clip, shell.viewport->size(), QPointF(pixel.toPoint()), true);
            if (pick.hit && rounded.hit && rounded.feature == host && pick.feature == host && shell.viewport->rect().contains(pixel.toPoint()) && shell.childAt(inWindow) == shell.viewport) return inWindow;
        }
        return std::nullopt;
    };

    check(settle(active), "real engine ready");
    check(shell.isVisible() && shell.windowHandle() && shell.windowHandle()->isExposed(), "real window exposed");
    check(shell.viewport->isValid(), "real hardware OpenGL");
    log << "renderer " << shell.viewport->renderer << " DPR " << shell.devicePixelRatioF() << '\n';
    const auto renderer = shell.viewport->renderer.toLower();
    check(QGuiApplication::platformName() == "windows" && !renderer.isEmpty() && !renderer.contains("software") && !renderer.contains("llvmpipe"), "native hardware graphics");
    if (auto autosave = shell.findChild<QCheckBox *>("checkpointAutosaveEnabled")) autosave->setChecked(false);
    if (auto mode = WorkspaceEvidence::selector(shell)) mode->setCurrentIndex(2);
    QTest::qWait(300);
    shell.designUndo.setClean();
    check(shell.runDesignAction("design.new"), "new design");
    // The blob's pick pixel is calibrated to this Design viewport; one pixel
    // lower, the clip mesher refuses a radius-0.4 blob (4.67 degrees < 5),
    // which main reproduces with a 31 px shorter window.
    shell.resize(1600, 960 + WorkspaceEvidence::addedDesignChrome(shell));
    QTest::qWait(300);

    // 1. Ellipse sketch through the Ellipse tool (AR 2: a = 2, b = 1).
    check(shell.newSketch(SketchPlane::XY, "0"), "new XY sketch");
    QTest::qWait(400);
    shell.viewport->zoomBy(80 / shell.viewport->sketchPixelsPerUnit());
    QTest::qWait(300);
    shell.viewport->setFocus();
    ribbon("design.sketch_tool_ellipse");
    check(shell.sketchController && shell.sketchController->tool() == SketchTool::Ellipse, "Ellipse tool active");
    sketchClick({0, 0});
    sketchClick({2, 0});
    QTest::mouseMove(shell.windowHandle(), onSketch({0.5, 1}));
    QTest::qWait(150);
    capture("sketch-ellipse-preview");
    sketchClick({0.5, 1});
    const SketchEntity *ellipse = nullptr;
    if (shell.sketchController) for (const auto &e : shell.sketchController->sketch().entities) if (e.kind == EntityKind::Ellipse) ellipse = &e;
    check(ellipse && std::fabs(ellipse->radius - 1) < 0.05, QString("ellipse committed with minor radius %1").arg(ellipse ? ellipse->radius : NAN));
    capture("sketch-ellipse");
    ribbon("design.sketch_finish");
    QTest::qWait(300);
    check(!shell.design.sketches.isEmpty(), "sketch kept after Finish");

    // 2. Extrude as Tube wall, Through all, contact angle 30.
    if (!shell.design.sketches.isEmpty()) select(shell.design.sketches.last().name);
    check(shell.runDesignAction("design.create_9"), "Extrude command opens");
    QTest::qWait(300);
    choose("extrudeResult", "Tube wall (fluid inside)");
    choose("commandField_extent", "Through all (infinite)");
    type("extrudeContactAngle", "30");
    capture("extrude-tube-wall");
    button("commandDialogOk");
    QTest::qWait(400);
    const auto hosts = tubeWallHosts(shell.design);
    check(hosts.size() == 1, "one Tube wall after Extrude");
    if (hosts.isEmpty()) return 1;
    const Id host = hosts.first();
    const auto *wall = shell.design.feature(host);
    check(wall && wall->dims.value("extent") == "infinite", "Tube wall is infinite");
    bool angle = false;
    for (const auto &a : shell.design.angles) angle |= a.wall == host && a.degrees == "30";
    check(angle, "contact angle 30 written for the liquid");
    select(wall->name);
    auto profileLabel = shell.findChild<QLabel *>("designTubeProfile");
    check(profileLabel && profileLabel->text() == "Ellipse", "Tube wall Properties show the Ellipse profile");
    check(shell.findChild<QLabel *>("designTubeRepresentation") != nullptr, "representation shown without a chooser");
    capture("tube-wall-properties");

    // 3. Place fluid for each shape. The top view looks along the tube axis,
    // so the wall is edge-on: turn to the isometric view to click on it.
    shell.viewport->navigation.cancelAnimation();
    if (auto view = shell.viewport->findChild<QAction *>("viewport.isometric")) view->trigger();
    wait([&] { return !shell.viewport->navigation.animating(); }, 3000);
    shell.viewport->fit();
    QTest::qWait(300);
    const QStringList shapes = {"drop", "plug", "sleeve", "bridge", "blob"};
    const auto wallName = [&] { const auto *f = shell.design.feature(host); return f ? f->name : QString(); };
    for (const auto &shape : shapes) {
        select(wallName());
        ribbon("design.place_fluid");
        auto panel = shell.placeFluidPanel;
        if (!check(panel && panel->isVisible(), "Place fluid opens for " + shape)) continue;
        const QString card = "placeShape" + QString(shape[0].toUpper()) + shape.mid(1);
        button(card);
        if (shape == "plug") type("placeVolume", "4");
        if (shape == "sleeve") { type("placeVolume", "4"); type("placeThickness", "0.2"); }
        if (shape == "drop") type("placeVolume", "0.3");
        if (shape == "bridge") type("placeVolume", "0.5");
        if (shape == "blob") type("placeRadius", "0.4");
        if (shape == "drop" || shape == "bridge" || shape == "blob") {
            // Pick pixels on the scene the clicks will see: after the preview settles.
            wait([&] { return panel && (!panel->seedVolumeText().isEmpty() || shape == "blob"); }, 20000);
            QTest::qWait(400);
            const auto pixel = wallPixel(host, shape == "drop" ? 0.0 : 0.25);
            if (check(pixel.has_value(), "a pixel on the host wall for " + shape)) {
                const int picksBefore = shell.viewport->property("designPickCount").toInt();
                log << shape << " pixel " << pixel->x() << ',' << pixel->y() << " hover hook " << bool(shell.viewport->designHoverPicked)
                    << " scene valid " << shell.viewport->designScene().triangles.size() << '\n';
                QTest::mouseMove(shell.windowHandle(), *pixel + QPoint(1, 0));
                QTest::qWait(60);
                QTest::mouseMove(shell.windowHandle(), *pixel);
                QTest::qWait(150);
                check(!shell.viewport->designMarkers.isEmpty(), "hover marker follows the cursor for " + shape);
                QTest::mouseClick(shell.windowHandle(), Qt::LeftButton, Qt::NoModifier, *pixel);
                QTest::qWait(200);
                log << shape << " host " << host << " last pick " << shell.viewport->property("designPickLast").toString() << " last hover " << shell.viewport->property("designHoverLast").toString() << " at " << shell.viewport->property("designHoverPixel").toString() << "\n";
                log << shape << " picks " << picksBefore << " -> " << shell.viewport->property("designPickCount").toInt()
                    << " reason " << (shell.findChild<QLabel *>("placeReason") ? shell.findChild<QLabel *>("placeReason")->text() : QString()) << '\n';
                check(shape == "blob" ? !panel->request().centre.isEmpty() : !panel->request().anchorS.isEmpty(), "click on the wall sets the anchor for " + shape);
            }
        }
        const bool seeded = wait([&] { return panel && !panel->seedVolumeText().isEmpty(); }, 20000);
        check(seeded, "seed preview for " + shape + ": " + (panel ? panel->seedVolumeText() : QString()));
        if (auto label = shell.findChild<QLabel *>("placeVolumes")) log << shape << " seed label " << label->text() << " anchor " << shell.findChild<QLabel *>("placeAnchor")->text() << '|';
        if (auto label = shell.findChild<QLabel *>("placeReason")) log << " reason " << label->text() << '|';
        log << Qt::endl;
        // The seed lies inside the Tube wall: the preview draws the host wall
        // see-through so the seed's triangles are not hidden behind it.
        const bool seen = wait([&] {
            bool seed = false, opaqueHost = false;
            for (const auto &t : shell.viewport->designScene().triangles) {
                if (t.feature == host) opaqueHost |= t.rgba[3] == 1;
                else seed = true;
            }
            return seed && !opaqueHost;
        }, 20000);
        {
            int seedCount = 0, opaqueCount = 0, hostCount = 0;
            for (const auto &t : shell.viewport->designScene().triangles) {
                if (t.feature == host) { ++hostCount; opaqueCount += t.rgba[3] == 1; }
                else ++seedCount;
            }
            log << shape << " preview triangles seed " << seedCount << " host " << hostCount << " opaque host " << opaqueCount
                << " previewing " << shell.designPreviewing << '\n';
        }
        check(seen, "preview draws the " + shape + " seed through a see-through host wall");
        capture("place-" + shape);
        auto ok = shell.findChild<QPushButton *>("placeOk");
        if (ok && ok->isEnabled()) {
            const int before = int(shell.design.features.size());
            button("placeOk");
            check(int(shell.design.features.size()) == before + 1, "Place " + shape + " adds one feature");
        } else {
            log << "place " << shape << " blocked: " << (shell.findChild<QLabel *>("placeReason") ? shell.findChild<QLabel *>("placeReason")->text() : QString()) << '\n';
            check(shape == "bridge", "only the bridge may be refused on this AR 2 ellipse (" + shape + ")");
            button("placeCancel");
        }
        QTest::qWait(200);
    }
    int active_shapes = 0;
    for (const auto &f : shell.design.features) active_shapes += f.kind == FeatureKind::FluidShape && !f.suppressed;
    check(active_shapes == 1, "one active starting shape after placing several (CC-20)");

    // 4. Checks: move the blob centre outside, see seed_outside, apply its Fix.
    Id blob;
    for (const auto &f : shell.design.features) if (f.kind == FeatureKind::FluidShape && f.dims.value("shape") == "blob") blob = f.id;
    if (check(!blob.isEmpty(), "blob placed")) {
        select(shell.design.feature(blob)->name);
        type("designProperty_dim_centre", "4,0,0");
        const auto hasOutside = [&] { for (const auto &r : checkRows(shell.design)) if (r.check.code == "seed_outside") return true; return false; };
        check(wait(hasOutside, 5000), "seed_outside reported for the moved blob: centre " + shell.design.feature(blob)->dims.value("centre"));
        ribbon("design.checks");
        auto chip = shell.findChild<QPushButton *>("designChecksChip");
        check(chip && chip->isVisible() && chip->text().contains("error"), "status chip shows the error: " + (chip ? chip->text() : QString()));
        auto generate = shell.ribbon ? shell.ribbon->button("design.study_generate") : nullptr;
        check(generate && !generate->isEnabled(), "Generate disabled while an error shows");
        capture("checks-error");
        wait([&] { auto b = shell.findChild<QAbstractButton *>("checkFix_seed_outside"); return b && b->isVisible(); }, 5000);
        button("checkFix_seed_outside");
        wait([&] { return !hasOutside(); }, 5000);
        bool cleared = true;
        for (const auto &r : checkRows(shell.design)) cleared &= r.check.code != "seed_outside";
        check(cleared, "Fix clears seed_outside");
        capture("checks-fixed");
    }

    // 5. Activate the drop through its Browser radio, then solve it.
    Id drop;
    for (const auto &f : shell.design.features) if (f.kind == FeatureKind::FluidShape && f.dims.value("shape") == "drop") drop = f.id;
    if (check(!drop.isEmpty(), "drop placed")) {
        select(shell.design.feature(drop)->name);
        // The selection re-rendered the Browser: look the item up again.
        auto tree = shell.findChild<QTreeWidget *>("designTree");
        const auto items = tree ? tree->findItems(shell.design.feature(drop)->name, Qt::MatchExactly | Qt::MatchRecursive) : QList<QTreeWidgetItem *>();
        if (check(!items.isEmpty() && items.first()->data(0, Qt::UserRole + 1).toString() == "starting_shape", "drop listed under Starting shapes")) {
            items.first()->setCheckState(0, Qt::Checked);
            QTest::qWait(400);
        }
        check(!shell.design.feature(drop)->suppressed, "Browser radio activates the drop");
        int activeNow = 0;
        for (const auto &f : shell.design.features) activeNow += f.kind == FeatureKind::FluidShape && !f.suppressed;
        check(activeNow == 1, "the other shapes are suppressed");
        select(shell.design.feature(drop)->name);
        check(shell.findChild<QLabel *>("designShapeSeedVolume") != nullptr, "FluidShape Properties show the seed volume");
        capture("shape-properties");
    }
    const QString path = out.filePath("channel-authoring.evfd");
    QFile::remove(path);
    QString why;
    check(shell.saveDesign(path, &why), "design saved: " + why);
    check(shell.showDesignPanel("Study"), "Study panel shown");
    QTest::qWait(150);
    button("designStudy_generate");
    check(shell.studyStatus.startsWith("Generated"), "Generate: " + shell.studyStatus.left(200));
    button("designStudy_apply");
    check(wait([&] { return !shell.studyValidation; }, 180000) && settle(active, 60000), "Apply finishes");
    check(shell.loadedDesignHash == shell.design.sha256Hex(), "applied provenance matches the design");
    button("designStudy_solve");
    check(wait([&] { return active.busy(); }, 20000) || active.ready, "Solve reaches the engine");
    QElapsedTimer solveTime; solveTime.start();
    // FIX-072: Solve runs a multi-step Program; the engine is briefly ready
    // between its commands. The run ends when the Program runner finishes.
    const bool runnerDone = wait([&] { return !shell.programRunner->running(); }, 1800000);
    {
        const auto &runs = shell.programRunner->runs;
        log << "solve runner " << (runnerDone ? "ended" : "still running") << " at " << solveTime.elapsed() << " ms; runs " << runs.size()
            << " outcome " << (runs.isEmpty() ? QString() : runs.last().outcome) << " record " << (runs.isEmpty() ? -1 : runs.last().record)
            << " status " << shell.programRunner->status.left(300) << " ready " << active.ready << " busy " << active.busy() << '\n';
        log.flush();
    }
    // FIX-072: the Program ends at a ready boundary and the shell may send a
    // follow-up command (display, report) at once, so one settle can see the
    // engine busy again 120 ms later. Wait for a boundary that stays ready.
    const bool solved = runnerDone && wait([&] { return settle(active, 5000); }, 180000) && !shell.programRunner->running();
    // FIX-072 diagnostics: what the engine and the panels say when Solve ends.
    log << "solve " << solveTime.elapsed() << " ms ready " << active.ready << " busy " << active.busy() << " input " << active.inputContext()
        << " study " << shell.studyStatus.left(300) << " status " << shell.statusBar()->currentMessage() << '\n';
    check(solved, "Solve returns to a ready boundary");
    check(shell.showDesignPanel("Results"), "Results panel shown");
    QTest::qWait(300);
    if (auto update = shell.findChild<QWidget *>("fluidResultsUpdate")) log << "fluidResultsUpdate visible " << update->isVisible() << " enabled " << update->isEnabled() << " tip " << update->toolTip() << '\n';
    button("fluidResultsUpdate");
    // FIX-072 diagnostics: did the click dispatch, and what did the report
    // and its chained interface read leave behind?
    auto historyTail = [&] {
        QStringList tail;
        for (int i = std::max(0, int(shell.historyRecords.size()) - 4); i < shell.historyRecords.size(); ++i)
            tail << shell.historyRecords.at(i).command.left(120).replace('\n', ' ') + " => " + shell.historyRecords.at(i).outcome;
        return tail.join(" | ");
    };
    log << "after Update report: status " << shell.fluidResultsStatus << " pending " << !shell.fluidResultsPending.isEmpty() << " busy " << active.busy()
        << " history " << historyTail() << '\n';
    log.flush();
    auto interfaceRow = [&] {
        auto table = shell.findChild<QTableWidget *>("fluidResultsTable");
        for (int r = 0; table && r < table->rowCount(); ++r)
            if (table->item(r, 0) && table->item(r, 0)->text() == "Interface shape (advisory)") return table->item(r, 1)->data(Qt::UserRole).toString();
        return QString();
    };
    const bool shown = wait([&] { return !interfaceRow().isEmpty(); }, 120000);
    log << "after interface wait: status " << shell.fluidResultsStatus << " results " << bool(shell.fluidResults)
        << " shape " << (shell.fluidResults ? shell.fluidResults->interfaceShape : QString()) << " pending " << !shell.fluidResultsPending.isEmpty()
        << " busy " << active.busy() << " history " << historyTail() << '\n';
    check(shown, "Update report shows Interface shape: " + interfaceRow());
    log << "interface shape " << interfaceRow() << '\n';
    capture("results-report");
    // INSPECT Section, a second way to see inside the tube: from the side (+Y),
    // a Y cut through the axis shows the drop on the +X wall in profile.
    const double side[3] = {0, 1, 0};
    shell.viewport->standardView(side);
    QTest::qWait(700);
    if (!shell.designSectionPanel || !shell.designSectionPanel->isVisible()) shell.toggleDesignSection();
    if (check(shell.designSectionPanel && shell.designSectionPanel->section().on, "INSPECT Section turns the local section on")) {
        if (auto y = shell.designSectionPanel->findChild<QPushButton *>("designSectionAxisY")) y->click();
        QTest::qWait(300);
        capture("results-section");
        if (auto flip = shell.designSectionPanel->findChild<QPushButton *>("designSectionFlip")) flip->click();
        QTest::qWait(300);
        capture("results-section-flipped");
        shell.toggleDesignSection();
        check(!shell.designSectionPanel->section().on, "INSPECT Section turns the local section off again");
    }
    check(settle(active, 60000), "engine ready after the interface read");
    // D-243 lifted the D-170 refusal: this route's engine has -p1, and Check
    // stability runs there like anywhere else.
    log << "engine options " << shell.engine->options.join(' ') << "\n";
    button("fluidResultsStability");
    check(wait([&] { return shell.fluidResultsStatus.contains("negative") || shell.fluidResultsStatus.startsWith("Stability failed"); }, 600000), "Check stability finishes");
    log << "stability " << shell.fluidResultsStatus << "\n";
    check(shell.fluidResultsStatus.contains("neutral") && shell.fluidResultsStatus.contains("lambda_min"), "Check stability shows negative, neutral and lambda_min");
    capture("results-stability");

    // FIX-741: a sharp profile offers exact corner placement in the same panel.
    auto square=FluidDesign::empty();
    square.gravity.enabled=false; square.mesh.targetLength="0.1";
    Sketch sketch; sketch.id=Authoring::newAuthorId(); sketch.name="Square";
    sketch.points={{0,-1,-1},{1,1,-1},{2,1,1},{3,-1,1}};
    for(int i=0;i<4;++i) {
        SketchEntity line; line.kind=EntityKind::Line; line.id=i; line.a=i; line.b=(i+1)%4;
        sketch.entities<<line;
    }
    square.sketches={sketch};
    Feature squareWall; squareWall.id=Authoring::newAuthorId(); squareWall.name="Square tube";
    squareWall.kind=FeatureKind::Extrude; squareWall.role=Role::Wall; squareWall.sketch=sketch.id; squareWall.distance="20";
    squareWall.dims={{"tube","inside"},{"extent","infinite"}};
    square.features={squareWall}; square.angles={{square.fluids[1].id,squareWall.id,"60"}};
    shell.applyDesignEdit(square,"Square tube for corner placement");
    if(check(shell.showPlaceFluid() && shell.placeFluidPanel,"open Place fluid on a square tube")) {
        auto panel=shell.placeFluidPanel;
        button("placeShapeDrop");
        type("placeVolume","0.15");
        auto corners=panel->findChild<QComboBox *>("placeCorner");
        if(check(corners && corners->isVisible() && corners->count()==5,"four corners and free wall picking")) {
            corners->setCurrentIndex(2);
            corners->activated(2);
            auto commit=panel->findChild<QPushButton *>("placeOk");
            check(wait([&]{return commit && commit->isEnabled();},10000),"corner drop has a valid preview");
            if(commit && commit->isEnabled()) {
                button("placeOk");
                check(shell.design.features.size()==2 &&
                      shell.design.features.last().dims.value("anchor_s").toDouble()==0.25,
                      "committed drop starts at the second square corner");
                const auto study=Fluid::generate(shell.design);
                QFile file(out.filePath("corner-drop.fe"));
                const auto data=Fluid::emitDatafile(study);
                check(study.errors.isEmpty() && !data.isEmpty() && file.open(QIODevice::WriteOnly) &&
                      file.write(data)==data.size() && file.flush(),
                      "corner drop generates a CLI datafile "+study.errors.join(", "));
            }
        }
    }
    log << (passed ? "RESULT PASS" : "RESULT FAIL") << '\n';
    return passed ? 0 : 1;
}

// Task 44 (checkpoint C): a small regime map through the production controls:
// STUDY > MAP > Regime map setup, Run (existence, real engines), the Energy
// stage, RESULTS > REPORT > Map with the existence table, a state load after
// confirmation, export, and a synthetic approved trace overlay.
#include "fluid/regimeplot.h"
#include "fluid/regimepanel.h"
#include "fluid/regimesetup.h"
#include "fluid/regimeview.h"
#include <QApplication>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMessageBox>
#include <QTimer>
namespace {
Fluid::FluidDesign regimeFixture()
{
    using namespace Fluid;
    auto d=FluidDesign::empty();d.name="Regime map AR 1.5";d.gravity.enabled=false;d.fluids[1].tension="1";
    d.mesh.targetLength="0.35";d.study.refinements=1;d.study.iterations=100;d.study.convergenceIterations=4000;d.study.conjugateGradient=true;
    // Stadium with aspect ratio 1.5 at perimeter 2 pi: half straight a = r/2, 2r + 2 pi r = 2 pi.
    const double r=M_PI/(1+M_PI),half=r/2;
    Sketch s;s.id=Authoring::newAuthorId();s.name="Stadium";s.points={{0,-half,0},{1,half,0},{2,-half,-r},{3,half,-r},{4,half,r},{5,-half,r}};
    auto entity=[&](EntityKind kind,int a,int b,int centre,double radius){SketchEntity e;e.id=int(s.entities.size());e.kind=kind;e.a=a;e.b=b;e.centre=centre;e.radius=radius;s.entities<<e;};
    entity(EntityKind::Line,2,3,-1,0);entity(EntityKind::Arc,3,4,1,r);entity(EntityKind::Line,4,5,-1,0);entity(EntityKind::Arc,5,2,0,r);d.sketches={s};
    Feature wall;wall.id=Authoring::newAuthorId();wall.name="Tube";wall.kind=FeatureKind::Extrude;wall.role=Role::Wall;wall.sketch=s.id;wall.distance="4";
    wall.dims={{"tube","inside"},{"extent","infinite"},{"gap_constant","1"}};d.features={wall};
    const QVector<QPair<QString,QString>> shapes{{"drop","0.5"},{"plug","3"},{"sleeve","2"}};
    for(const auto &[shape,volume]:shapes){Feature f;f.id=Authoring::newAuthorId();f.name=shape.left(1).toUpper()+shape.mid(1);f.kind=FeatureKind::FluidShape;f.fluid=d.fluids[1].id;f.dims={{"host",wall.id},{"shape",shape},{"volume",volume}};
        if(shape=="drop")f.dims["anchor_s"]=QString::number(half/(2*M_PI),'g',17);
        f.suppressed=shape!="plug";d.features.append(f);}
    d.parameters.append({Authoring::newAuthorId(),"th","30",true});d.angles={{d.fluids[1].id,wall.id,"th"}};
    return d;
}
}
int verifyRegimeMap(Shell &shell, Engine &active, const QString &directory)
{
    using namespace Fluid;
    QDir().mkpath(directory);
    const QDir out(QFileInfo(directory).absoluteFilePath());
    QFile checks(out.filePath("checks.txt"));
    if (!checks.open(QIODevice::WriteOnly | QIODevice::Text)) return 2;
    QTextStream log(&checks);
    bool passed = true;
    auto check = [&](bool ok, const QString &what) { log << (ok ? "PASS " : "FAIL ") << what << '\n'; log.flush(); passed &= ok; return ok; };
    auto wait = [&](auto condition, qint64 limit = 30000) { QElapsedTimer t; t.start(); while (!condition() && t.elapsed() < limit) QTest::qWait(50); return condition(); };
    auto settle = [&](Engine &e, int limit = 30000) { return wait([&] { return e.ready && !e.busy() && e.inputContext().isEmpty(); }, limit) && (QTest::qWait(120), e.ready && !e.busy()); };
    auto capture = [&](const QString &name) { QTest::qWait(250); check(Verify::captureWindow(&shell, out, name), "whole-window capture " + name); };
    auto find = [&](const QString &name) { return shell.findChild<QWidget *>(name); };
    auto ribbon = [&](const QString &id) {
        if (const auto *spec = Actions::find(id); spec && !spec->ribbonTab.isEmpty())
            if (auto tabs = shell.findChild<QTabBar *>("designRibbonTabs"))
                for (int i = 0; i < tabs->count(); ++i)
                    if (tabs->tabText(i) == spec->ribbonTab && tabs->currentIndex() != i) { QTest::mouseClick(shell.windowHandle(), Qt::LeftButton, Qt::NoModifier, tabs->mapTo(&shell, tabs->tabRect(i).center())); QTest::qWait(200); }
        auto control = shell.ribbon ? shell.ribbon->button(id) : nullptr;
        const bool ok = control && control->isVisible() && control->isEnabled();
        check(ok, "ribbon " + id + " visible and enabled");
        if (ok) QTest::mouseClick(shell.windowHandle(), Qt::LeftButton, Qt::NoModifier, control->mapTo(&shell, control->rect().center()));
        QTest::qWait(300);
        return ok;
    };
    // The Study dock rebuilds after each document edit; find controls again by name.
    auto field = [&](const QString &name, const QString &text) {
        auto e = qobject_cast<QLineEdit *>(find(name)); if (!check(e && e->isEnabled(), "field " + name)) return false;
        e->setFocus(); e->setText(text); emit e->editingFinished(); QTest::qWait(250); return true;
    };
    auto tick = [&](const QString &name, bool on) {
        auto b = qobject_cast<QCheckBox *>(find(name)); if (!check(b && b->isEnabled(), "check box " + name)) return false;
        if (b->isChecked() != on) b->click();
        QTest::qWait(250); return true;
    };
    auto confirm = [&](const QString &name) {   // accept the next modal box with this object name
        QTimer::singleShot(400, &shell, [name] { for (auto w : QApplication::topLevelWidgets()) if (auto box = qobject_cast<QMessageBox *>(w); box && box->objectName() == name && box->isVisible()) box->button(QMessageBox::Yes)->click(); });
    };

    check(settle(active), "real engine ready");
    check(shell.isVisible() && shell.windowHandle() && shell.windowHandle()->isExposed(), "real window exposed");
    check(shell.viewport->isValid(), "real hardware OpenGL");
    log << "renderer " << shell.viewport->renderer << " DPR " << shell.devicePixelRatioF() << '\n';
    const auto renderer = shell.viewport->renderer.toLower();
    check(QGuiApplication::platformName() == "windows" && !renderer.isEmpty() && !renderer.contains("software") && !renderer.contains("llvmpipe"), "native hardware graphics");
    if (auto autosave = shell.findChild<QCheckBox *>("checkpointAutosaveEnabled")) autosave->setChecked(false);
    if (auto mode = WorkspaceEvidence::selector(shell)) mode->setCurrentIndex(2);
    QTest::qWait(300);
    shell.designUndo.setClean();
    check(shell.runDesignAction("design.new"), "new design");
    shell.resize(1600, 960);
    shell.setProperty("regimeMapDirectory", out.absolutePath());
    // Task 45 has not run: the AR 1.5 stadium design is built here (card fallback).
    shell.applyDesignEdit(regimeFixture(), "Regime fixture");
    QTest::qWait(300);
    check(regimeFamilyShapes(shell.design).size() == 3, "three fluid shapes on the stadium Tube wall");
    if (regimeFamilyShapes(shell.design).size() != 3) return 1;
    const QMap<QString, QString> seeds{{"drop", "0.5"}, {"plug", "3"}, {"sleeve", "2"}};
    QStringList ids, shapes;
    for (const auto *f : regimeFamilyShapes(shell.design)) { ids << f->id; shapes << f->dims.value("shape"); }

    ribbon("design.regime_map");
    check(find("regimePanel") && find("regimePanel")->isVisible(), "Regime map panel shown in the Study dock");
    for (int k = 0; k < ids.size(); ++k) { tick("regimeFamily_" + ids[k], true); field("regimeSeeds_" + ids[k], seeds.value(shapes[k])); }
    // Wetting only (U-7): the card's 30:30:150 is refused, so 30:30:60 (ruling R-72).
    field("regimeAngles", "30:30:150");
    check(shell.design.regime.angles == "10:10:80", "non-wetting angle list refused, document unchanged");
    field("regimeAngles", "30:30:60");
    field("regimeVolumeTo", "6"); field("regimeVolumeFrom", "0.5"); field("regimeVolumeStep", "0.5"); field("regimeVolumeMinStep", "0.05");
    for (int k = 0; k < ids.size(); ++k) if (shapes[k] == "drop") tick("regimeDerived_" + ids[k], true);
    const auto &r = shell.design.regime;
    check(r.families.size() == 3 && r.angles == "30:30:60" && r.vFrom == "0.5" && r.vTo == "6" && r.vStep == "0.5" && r.vMinStep == "0.05" && r.derived.size() == 1, "regime block bound to the panel fields");
    const int undoBefore = shell.designUndo.count();
    field("regimeVolumeStep", "0.4"); field("regimeVolumeStep", "0.5");
    check(shell.designUndo.count() == undoBefore + 1, "repeated edits of one field merge into one Undo entry");
    auto estimate = qobject_cast<QLabel *>(find("regimeEstimate"));
    check(estimate && estimate->text().contains("6 jobs"), "estimate shows jobs x points: " + (estimate ? estimate->text() : QString()));
    field("regimeEngines", "4");   // the isolated route budget: two jobs at once
    capture("regime-setup");

    QElapsedTimer clock; clock.start();
    auto runButton = qobject_cast<QPushButton *>(find("regimeRun"));
    check(runButton && runButton->isEnabled(), "Run map enabled");
    if (runButton) runButton->click();
    auto status = [&] { auto l = qobject_cast<QLabel *>(find("regimeStatus")); return l ? l->text() : QString(); };
    check(wait([&] { auto t = qobject_cast<QTableWidget *>(find("regimeProgress")); return t && t->rowCount() > 0; }, 1800000), "progress rows appear");
    check(find("regimeStop") && find("regimeStop")->isEnabled(), "Stop enabled while running");
    capture("regime-progress");
    const bool finished = wait([&] { return status().startsWith("done") || status().startsWith("failed") || status().startsWith("cancelled"); }, 5LL * 3600 * 1000);
    log << "existence stage " << clock.elapsed() / 1000 << " s; " << QString(status()).replace('\n', " / ") << '\n';
    check(finished && status().startsWith("done"), "existence stage finished");
    const auto folder = regimeResultsFolder(shell);
    log << "output " << folder << '\n';
    QFile sidecar(folder + "/points.csv.json");
    check(sidecar.open(QIODevice::ReadOnly) && QJsonDocument::fromJson(sidecar.readAll()).object().value("complete") == QJsonValue(true), "every job finished: existence output complete");
    auto progress = qobject_cast<QTableWidget *>(find("regimeProgress"));
    bool allDone = progress && progress->rowCount() == 6;
    for (int i = 0; allDone && i < progress->rowCount(); ++i) allDone = progress->item(i, 5) && progress->item(i, 5)->text() != "running";
    check(allDone, "six progress rows, none running");
    check(find("regimeMapView") && find("regimeMapView")->isVisible(), "finished run opens the Map results");

    // Energy stage: no engine; winners give map cells.
    ribbon("design.regime_map");
    auto stage = qobject_cast<QComboBox *>(find("regimeStage"));
    check(stage && stage->count() == 2, "stage selector");
    if (stage) { stage->setCurrentIndex(1); emit stage->activated(1); QTest::qWait(300); }
    check(shell.design.regime.stage == "energy", "Energy stage selected");
    runButton = qobject_cast<QPushButton *>(find("regimeRun"));
    if (runButton) runButton->click();
    QTest::qWait(800);
    check(QFileInfo::exists(folder + "/winners.csv"), "energy stage wrote winners.csv");
    showRegimeMap(shell); QTest::qWait(500);
    auto map = static_cast<RegimePlot *>(find("regimeMapPlot"));
    check(map && !map->model().cells.isEmpty(), "map has cells: " + QString::number(map ? map->model().cells.size() : 0));
    // Boundaries per family from the table: a family that never starts records no_seed (drawn in the existence table, not as a line).
    QSet<QString> bounded; { QFile b(folder + "/boundaries.csv"); if (b.open(QIODevice::ReadOnly)) for (const auto &x : regimeBoundariesFromCsv(b.readAll())) { bounded.insert(x.family); log << "boundary " << x.family << " theta " << x.theta << " " << x.vOk << " to " << x.vFail << " " << x.cause << QChar(10); } }
    if (map) log << "map lines " << map->model().boundaries.size() << ", cells " << map->model().cells.size() << QChar(10);
    bool everyFamily = true; for (const auto &id : ids) everyFamily &= bounded.contains(id);
    check(everyFamily, "at least one boundary per family (" + QString::number(bounded.size()) + " families with boundaries)");
    auto table = qobject_cast<QTableWidget *>(find("regimeExistenceTable"));
    check(table && table->rowCount() >= 6 && table->item(0, 2) && !table->item(0, 2)->text().isEmpty(), "existence table filled");
    if (table) for (int i = 0; i < table->rowCount(); ++i) { QStringList row; for (int c = 0; c < table->columnCount(); ++c) row << (table->item(i, c) ? table->item(i, c)->text() : QString()); log << "existence " << row.join(" | ") << '\n'; }
    if (auto dock = shell.findChild<QDockWidget *>("regimeMapDock")) { dock->setMinimumWidth(620); QTest::qWait(300); }
    capture("regime-map");
    if (map) map->grab().save(out.filePath("regime-map-plot.png"));

    // Select a cell, inspect it, load its state after confirmation.
    if (map && !map->model().cells.isEmpty()) {
        const auto &cell = map->model().cells[map->model().cells.size() / 2];
        QTest::mouseClick(map, Qt::LeftButton, Qt::NoModifier, map->model().toScreen(cell.rect.center()).toPoint());
        QTest::qWait(300);
    }
    auto inspector = find("regimePointInspector");
    const auto label = inspector ? inspector->findChild<QLabel *>() : nullptr;
    const auto inspected = label ? label->text() : QString();
    log << "inspector " << QString(inspected).replace('\n', " / ") << '\n';
    check(inspected.contains("Class") && inspected.contains("Run"), "point inspector shows class, energies and run id");
    if (auto ev = find("regimeEvPlot")) ev->grab().save(out.filePath("regime-ev-plot.png"));
    capture("regime-inspector");
    const auto generation = active.stateGeneration;
    auto load = qobject_cast<QPushButton *>(find("regimeLoadState"));
    check(load && load->isEnabled(), "Load state enabled for a point with a dump");
    if (load && load->isEnabled()) { confirm("regimeLoadConfirm"); load->click(); }
    check(wait([&] { return active.stateGeneration != generation && active.ready && !active.busy(); }, 120000), "state loaded into the engine after confirmation");

    // Export.
    const auto exportDir = out.filePath("export"); shell.setProperty("regimeExportDirectory", exportDir);
    if (auto e = qobject_cast<QPushButton *>(find("regimeExport"))) e->click();
    QTest::qWait(500);
    check(QFileInfo::exists(exportDir + "/points.csv") && QFileInfo::exists(exportDir + "/boundaries.csv") && QFileInfo::exists(exportDir + "/winners.csv") && QFileInfo::exists(exportDir + "/points.csv.json") && QFileInfo::exists(exportDir + "/regime-map.png"), "export wrote tables, sidecars and the map PNG");

    // Compare: a synthetic approved trace in a temporary research project.
    const auto project = out.filePath("trace-project"); QDir().mkpath(project + "/figures/T-synthetic");
    QFile manifest(project + "/research.json"); manifest.open(QIODevice::WriteOnly);
    manifest.write(R"({"kind":"evolver-research-project","format_version":1,"id":"regime-route","title":"Synthetic trace","targets":[{"id":"T-synthetic","gate":{"kind":"overlay_approved"},"trace":{"approved_by":"route"}}]})"); manifest.close();
    QFile trace(project + "/figures/T-synthetic/trace.csv"); trace.open(QIODevice::WriteOnly);
    trace.write("\"V* [1]\",\"theta [deg]\"\n2,25\n3,40\n4.5,65\n"); trace.close();
    shell.setProperty("researchProject", project);
    showRegimeMap(shell); QTest::qWait(400);
    auto compare = qobject_cast<QComboBox *>(find("regimeCompareTrace"));
    const int traceIndex = compare ? compare->findText("T-synthetic") : -1;
    check(traceIndex > 0, "approved trace listed");
    if (traceIndex > 0) { compare->setCurrentIndex(traceIndex); emit compare->activated(traceIndex); QTest::qWait(300); }
    map = static_cast<RegimePlot *>(find("regimeMapPlot"));
    check(map && map->overlayLines() == 1, "trace overlaid on the map");
    capture("regime-compare");
    if (map) map->grab().save(out.filePath("regime-compare-plot.png"));
    log << "total " << clock.elapsed() / 1000 << " s\n";
    log << (passed ? "RESULT PASS" : "RESULT FAIL") << '\n';
    return passed ? 0 : 1;
}
