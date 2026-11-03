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
#include "fluid/placefluid.h"
#include "fluid/placefluidpanel.h"
#include "fluid/sketchcontroller.h"
#include <QAbstractButton>
#include <QAction>
#include <QCheckBox>
#include <QComboBox>
#include <QDir>
#include <QDockWidget>
#include <QElapsedTimer>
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
        auto edit = shell.findChild<QLineEdit *>(name);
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
    if (auto mode = shell.findChild<QComboBox *>("workspaceMode")) mode->setCurrentIndex(2);
    QTest::qWait(300);
    shell.designUndo.setClean();
    check(shell.runDesignAction("design.new"), "new design");
    shell.resize(1600, 960);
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
    check(settle(active, 1800000), "Solve returns to a ready boundary");
    check(shell.showDesignPanel("Results"), "Results panel shown");
    QTest::qWait(300);
    button("fluidResultsUpdate");
    auto interfaceRow = [&] {
        auto table = shell.findChild<QTableWidget *>("fluidResultsTable");
        for (int r = 0; table && r < table->rowCount(); ++r)
            if (table->item(r, 0) && table->item(r, 0)->text() == "Interface shape (advisory)") return table->item(r, 1)->data(Qt::UserRole).toString();
        return QString();
    };
    check(wait([&] { return !interfaceRow().isEmpty(); }, 120000), "Update report shows Interface shape: " + interfaceRow());
    log << "interface shape " << interfaceRow() << '\n';
    capture("results-report");
    check(settle(active, 60000), "engine ready after the interface read");
    // D-170: the Results panel refuses stability in any engine started with -p
    // (this route's engine has -p1); then the refusal is the expected result.
    auto stability = shell.findChild<QPushButton *>("fluidResultsStability");
    const bool threadedRefusal = stability && !stability->isEnabled() && stability->toolTip().contains("D-170");
    log << "engine options " << shell.engine->options.join(' ') << "\n";
    if (threadedRefusal) {
        check(shell.engine->options.join(' ').contains("-p"), "Check stability refused with the D-170 text only under -p: " + stability->toolTip());
    } else {
        button("fluidResultsStability");
        check(wait([&] { return shell.fluidResultsStatus.contains("negative") || shell.fluidResultsStatus.startsWith("Stability failed"); }, 600000), "Check stability finishes");
        log << "stability " << shell.fluidResultsStatus << "\n";
        check(shell.fluidResultsStatus.contains("neutral") && shell.fluidResultsStatus.contains("lambda_min"), "Check stability shows negative, neutral and lambda_min");
    }
    capture("results-stability");
    log << (passed ? "RESULT PASS" : "RESULT FAIL") << '\n';
    return passed ? 0 : 1;
}
