// D-179: finished sketches, direct solid-face support and dimension handles.
// Real window input; authoring previews must never dispatch an engine command.
#include "verify_workspacecommon.h"
#include "commandhistory.h"
#include "shell.h"
#include "engine.h"
#include "ribbon.h"
#include "viewport.h"
#include "verifycapture.h"
#include "fluid/profiles.h"
#include "fluid/units.h"
#include "fluid/vecmath.h"
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QLineEdit>
#include <QPainter>
#include <QPushButton>
#include <QTextStream>
#include <QToolButton>
#include <QTreeWidget>
#include <QWindow>
#include <QtTest/QTest>

int verifyDesignInteraction(Shell &shell, Engine &engine, const QString &directory)
{
    using namespace Fluid;
    QDir().mkpath(directory);
    QDir out(QFileInfo(directory).absoluteFilePath());
    QFile file(out.filePath("checks.txt"));
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text))
        return 2;
    QTextStream log(&file);
    bool passed = true;
    const auto check = [&](bool ok, const QString &text) {
        log << (ok ? "PASS " : "FAIL ") << text << '\n';
        log.flush();
        passed &= ok;
    };
    const auto wait = [&](auto predicate, int limit = 30000) {
        QElapsedTimer timer;
        timer.start();
        while (!predicate() && timer.elapsed() < limit)
            QTest::qWait(20);
        return predicate();
    };
    check(wait([&] { return engine.ready && !engine.busy(); }), "real engine ready");
    auto &view = *shell.viewport;
    check(QGuiApplication::platformName() == "windows" && shell.windowHandle()->isExposed() && shell.frameGeometry().right() < 0,
          "real native window exposed off desktop");
    const auto renderer = view.renderer.toLower();
    check(view.isValid() && !renderer.isEmpty() && !renderer.contains("software") && !renderer.contains("llvmpipe") && !renderer.contains("gdi generic"), "hardware OpenGL");
    log << "renderer " << view.renderer << " GL " << view.version << " factor " << qEnvironmentVariable("QT_SCALE_FACTOR", "1")
        << " DPR " << shell.devicePixelRatioF() << '\n';
    if (auto autosave = shell.findChild<QCheckBox *>("checkpointAutosaveEnabled"))
        autosave->setChecked(false);
    const int history = shell.historyRecords.size();
    auto mode = WorkspaceEvidence::selector(shell);
    check(mode != nullptr, "workspace selector");
    if (!mode)
        return 1;
    mode->setCurrentIndex(2);
    shell.setPropertiesCollapsed(true);
    view.setPresentation(ViewPresentation::legacy());
    shell.resize(1600, 960);
    QTest::qWait(150);
    shell.applyDesignEdit(FluidDesign::empty(), "Interaction fixture");
    shell.designUndo.clear();
    const auto click = [&](QWidget *widget, QPoint at, Qt::KeyboardModifiers modifiers = Qt::NoModifier) {
        if (widget == &view)
            check(view.rect().contains(at) && shell.childAt(view.mapTo(&shell, at)) == &view, "canvas pick reaches the viewport");
        QTest::mouseClick(shell.windowHandle(), Qt::LeftButton, modifiers, widget->mapTo(&shell, at));
        QTest::qWait(60);
    };
    const auto action = [&](const QString &id, const QString &tab) {
        shell.ribbon->setCurrentTab(tab);
        QTest::qWait(30);
        auto button = shell.ribbon->button(id);
        const bool available = button && button->isVisible() && button->isEnabled();
        check(available, "production ribbon " + id);
        if (available)
            click(button, button->rect().center());
        return available;
    };
    const auto settle = [&] { check(wait([&] { return !view.navigation.animating(); }), "local camera settled"); };
    const auto frame = [&] {
        view.fit();
        settle();
        const double direction[] = {1, 1, 1};
        view.standardView(direction);
        settle();
        QTest::qWait(50);
    };
    const auto capture = [&](const QString &name) {
        QTest::qWait(100);
        check(Verify::captureWindow(&shell, out, name), "whole window " + name);
        auto picture = shell.grab();
        QPainter painter(&picture);
        painter.drawImage(QRect(view.mapTo(&shell, QPoint()), view.size()), view.grabFramebuffer());
        for (auto overlay : view.parentWidget()->findChildren<QWidget *>(QString(), Qt::FindDirectChildrenOnly))
            if (overlay != &view && overlay->isVisible())
                overlay->render(&painter, overlay->mapTo(&shell, QPoint()));
        painter.end();
        check(picture.save(out.filePath(name + "-composited.png")), "viewport annotations " + name);
    };
    const auto answer = [&](bool accept) {
        auto dialog = shell.commandDialog;
        auto button = dialog ? dialog->findChild<QPushButton *>(accept ? "commandDialogOk" : "commandDialogCancel") : nullptr;
        check(button && button->isEnabled(), accept ? "OK enabled" : "Cancel enabled");
        if (button)
            click(button, button->rect().center());
    };
    const auto drag = [&](int index, QPointF target) {
        const auto from = view.commandHandlePixel(index);
        const auto a = view.mapTo(&shell, from.toPoint());
        const auto b = view.mapTo(&shell, target.toPoint());
        check(view.rect().contains(from.toPoint()) && shell.childAt(a) == &view, "handle accessible in viewport");
        QTest::mousePress(shell.windowHandle(), Qt::LeftButton, Qt::NoModifier, a);
        for (int i = 1; i <= 8; ++i) {
            QTest::mouseMove(shell.windowHandle(), a + (b - a) * i / 8, 15);
            QTest::qWait(20);
        }
        QTest::mouseRelease(shell.windowHandle(), Qt::LeftButton, Qt::NoModifier, b);
        QTest::qWait(80);
    };
    const auto handleIndex = [&](const QString &key) {
        for (int i = 0; i < view.commandHandles.size(); ++i)
            if (view.commandHandles[i].key == key)
                return i;
        return -1;
    };
    const auto field = [&](const QString &key) {
        return shell.commandDialog ? shell.commandDialog->findChild<QLineEdit *>("commandField_" + key) : nullptr;
    };
    const auto lengthDrag = [&](const QString &key, double units) {
        const int index = handleIndex(key);
        check(index >= 0, "visible dimension handle " + key);
        if (index < 0)
            return;
        const auto handle = view.commandHandles[index];
        const double metres = toSI(Quantity::Length, effectiveUnits(shell.design.units).length, units);
        const auto point = handle.anchor + handle.direction * (handle.value * handle.factor + metres);
        const double xyz[] = {point.x, point.y, point.z};
        QPointF target;
        check(view.projectPoint(xyz, &target), "drag target projects");
        drag(index, target);
    };
    action("design.create_0", "DESIGN");
    frame();
    const auto empty = shell.design.serialize();
    const int undo = shell.designUndo.count();
    lengthDrag("width", 0.2);
    check(field("width") && field("width")->text().toDouble() > 1.2, "box width changes through its arrow");
    check(shell.design.serialize() == empty && shell.designUndo.count() == undo, "primitive drag is a preview only");
    capture("box-dimension-preview");
    answer(false);
    check(shell.design.serialize() == empty && view.commandHandles.isEmpty(), "Cancel restores geometry and removes handles");
    action("design.create_0", "DESIGN");
    const auto primitiveCamera = view.camera;
    answer(true);
    check(!view.camera.differsFrom(primitiveCamera,0) && !view.navigation.animating(), "accepting the first feature preserves the preview camera exactly");
    frame();
    const Id box = shell.design.features.isEmpty() ? Id() : shell.design.features[0].id;
    check(!box.isEmpty(), "box created by production command");
    if (box.isEmpty())
        return 1;
    shell.designMovingFace = {};
    action("design.sketch_new", "DESIGN");
    check(view.designPlanePick, "Create Sketch waits for a support pick");
    const double unit = toSI(Quantity::Length, effectiveUnits(shell.design.units).length, 1);
    const double top[] = {0, 0, unit};
    QPointF topPixel;
    check(view.projectPoint(top, &topPixel), "box top projects");
    const auto beforeSupport = shell.design.serialize();
    auto offset = shell.findChild<QLineEdit *>("sketchPlaneOffset");
    check(offset != nullptr, "support offset field available");
    if (offset) {
        offset->setText("unknown_offset");
        click(&view, topPixel.toPoint());
        check(shell.design.serialize() == beforeSupport && !shell.sketchController && view.designPlanePick,
              "invalid support offset keeps the picker and document unchanged");
        offset->setText("0");
    }
    // FIX-115: the top centre lies on the XZ and YZ origin planes, which take
    // priority over a face by design; click a top-face pixel off both planes.
    QPoint facePixel = topPixel.toPoint();
    bool faceFound = false;
    {
        const auto clip = view.projectionMatrix() * view.camera.modelView();
        for (int radius = 6; radius <= 90 && !faceFound; radius += 6)
            for (int k = 0; k < 16 && !faceFound; ++k) {
                const double angle = 2 * M_PI * k / 16;
                const QPoint p = topPixel.toPoint() + QPoint(int(radius * std::cos(angle)), int(radius * std::sin(angle)));
                if (!view.rect().contains(p) || shell.childAt(view.mapTo(&shell, p)) != &view)
                    continue;
                const auto pick = pickDesign(view.designScene(), clip, view.size(), QPointF(p), true);
                if (!pick.hit || pick.feature != box || pick.normal.z < 0.9)
                    continue;
                QTest::mouseMove(shell.windowHandle(), view.mapTo(&shell, p));
                QTest::qWait(30);
                if (view.designPlaneHover < 0) {
                    facePixel = p;
                    faceFound = true;
                }
            }
    }
    log << "face pixel " << facePixel.x() << ',' << facePixel.y() << " found " << faceFound << '\n';
    check(faceFound, "a box top-face pixel lies off the origin planes");
    click(&view, facePixel);
    settle();
    log << "face click: sketches " << shell.design.sketches.size();
    for (const auto &sk : shell.design.sketches)
        log << " plane " << int(sk.plane) << " face feature " << sk.faceFeature << " box " << box;
    log << " controller " << (shell.sketchController != nullptr) << '\n';
    check(shell.sketchController && shell.design.sketches.size() == 1 && shell.design.sketches[0].plane == SketchPlane::Face && shell.design.sketches[0].faceFeature == box,
          "clicking box face starts a supported planar sketch directly");
    if (!shell.sketchController)
        return 1;
    // Leave room around the support corners for the Browser and Sketch Palette.
    view.zoomBy(0.65);
    QTest::qWait(50);
    action("design.sketch_tool_rectangle", "SKETCH");
    click(&view, view.sketchPixel({0.2, 0.2}).toPoint(), Qt::ShiftModifier);
    click(&view, view.sketchPixel({0.8, 0.8}).toPoint(), Qt::ShiftModifier);
    check(shell.sketchController->sketch().entities.size() == 4, "real input draws a rectangle on the box face");
    const auto beforeDimension = shell.design.serialize();
    const int dimensionUndo = shell.designUndo.count();
    action("design.sketch_tool_dimension", "SKETCH");
    click(&view, view.sketchPixel({0.2,0.2}).toPoint());
    check(shell.sketchController->view().dimensionPoints.size() == 1, "first dimension point retains its marker");
    const auto secondPoint = view.mapTo(&shell,view.sketchPixel({0.8,0.8}).toPoint());
    const auto labelPoint = view.mapTo(&shell,view.sketchPixel({0.5,1.15}).toPoint());
    QTest::mousePress(shell.windowHandle(),Qt::LeftButton,Qt::NoModifier,secondPoint);
    QTest::mouseMove(shell.windowHandle(),labelPoint);
    QTest::qWait(60);
    const auto dimensionPreview = shell.sketchController->view().dimensionPreview;
    check(dimensionPreview && dimensionPreview->kind == ConstraintKind::HorizontalDistance &&
          shell.sketchController->view().dimensionPoints.size() == 2, "dragging the second point previews horizontal measurement and both reference markers");
    capture("sketch-dimension-drag-preview");
    QTest::mouseRelease(shell.windowHandle(),Qt::LeftButton,Qt::NoModifier,labelPoint);
    QTest::qWait(60);
    auto dimensionInput = shell.findChild<QLineEdit *>("sketchInput_0");
    check(dimensionInput && dimensionInput->isVisible() && dimensionInput->hasFocus(), "dimension drag release places and focuses expression input");
    if (dimensionInput)
        QTest::keyClick(dimensionInput,Qt::Key_Escape);
    check(shell.design.serialize() == beforeDimension && shell.designUndo.count() == dimensionUndo &&
          !shell.sketchController->view().dimensionPreview && shell.sketchController->view().dimensionPoints.isEmpty(),
          "canceling dimension preview clears markers without changing document or Undo");
    action("design.sketch_tool_line", "SKETCH");
    action("design.sketch_construction", "SKETCH");
    click(&view, view.sketchPixel({0, 0}).toPoint(), Qt::ShiftModifier);
    click(&view, view.sketchPixel({0, 1}).toPoint(), Qt::ShiftModifier);
    bool constructionAxis = false;
    for (const auto &entity : shell.sketchController->sketch().entities)
        constructionAxis |= entity.kind == EntityKind::Line && entity.construction;
    check(constructionAxis, "real canvas input creates the revolve construction axis");
    shell.runDesignAction("design.sketch_tool_select");
    const Id sketchId = shell.sketchEditing;
    capture("face-sketch-edit");
    action("design.sketch_finish", "SKETCH");
    check(!shell.sketchController && !view.designScene().sketchEdges.isEmpty(), "Finish Sketch retains its 2D display in the 3D viewport");
    shell.designSelection.clear();
    shell.renderDesign();
    frame();
    capture("finished-sketch-3d");
    // A real framebuffer probe establishes that the retained display is drawn,
    // rather than merely present in a scene container.
    const auto image = view.grabFramebuffer();
    int blue = 0;
    for (int y = 0; y < image.height(); ++y)
        for (int x = 0; x < image.width(); ++x) {
            const auto c = image.pixelColor(x, y);
            blue += std::abs(c.red() - 127) < 5 && std::abs(c.green() - 178) < 5 && std::abs(c.blue() - 255) < 5;
        }
    check(blue > 30, "finished sketch blue curves appear in hardware framebuffer");
    const auto edge = view.designScene().sketchEdges.first();
    const double midpoint[] = {(edge.p[0] + edge.p[3]) / 2, (edge.p[1] + edge.p[4]) / 2, (edge.p[2] + edge.p[5]) / 2};
    QPointF curvePixel;
    view.projectPoint(midpoint, &curvePixel);
    click(&view, curvePixel.toPoint());
    check(shell.designSelection == sketchId, "a finished curve selects its sketch in the 3D viewport");
    const auto visibleBytes = shell.design.serialize();
    const int visibleUndo = shell.designUndo.count();
    auto tree = shell.findChild<QTreeWidget *>("designTree");
    const auto toggleSketch = [&] {
        QTreeWidgetItem *item = nullptr;
        for (QTreeWidgetItemIterator it(tree); tree && *it; ++it)
            if ((*it)->data(0, Qt::UserRole).toString() == sketchId)
                item = *it;
        check(item && (item->flags() & Qt::ItemIsUserCheckable), "sketch has a Browser visibility control");
        if (item) {
            tree->setCurrentItem(item);
            tree->setFocus();
            QTest::keyClick(tree, Qt::Key_Space);
            QTest::qWait(80);
        }
    };
    toggleSketch();
    check(view.designScene().sketchEdges.isEmpty() && shell.design.serialize() == visibleBytes && shell.designUndo.count() == visibleUndo,
          "hiding a sketch removes curves and picks without a document edit");
    toggleSketch();
    check(!view.designScene().sketchEdges.isEmpty(), "showing the sketch restores its curves");
    shell.designSelection = sketchId;
    shell.renderDesign();
    action("design.create_9", "DESIGN");
    const double normal[] = {0, 0, 1};
    view.standardView(normal);
    settle();
    const int endOn = handleIndex("distance");
    check(endOn >= 0, "normal-to-sketch view retains extrusion arrow");
    if (endOn >= 0) {
        const QPointF endOnPixel = view.commandHandlePixel(endOn);
        log << "end-on handle " << endOnPixel.x() << ',' << endOnPixel.y() << " distance before " << (field("distance") ? field("distance")->text() : QString("none")) << '\n';
        drag(endOn, endOnPixel + QPointF(0, -20));
        log << "end-on distance after " << (field("distance") ? field("distance")->text() : QString("none")) << '\n';
        check(field("distance") && field("distance")->text().toDouble() > 1, "end-on screen arrow changes extrusion length");
        capture("extrude-end-on");
        field("distance")->setText("1");
    }
    frame();
    const auto beforeExtrude = shell.design.serialize();
    const int extrudeUndo = shell.designUndo.count();
    lengthDrag("distance", 0.25);
    const double distance = field("distance") ? field("distance")->text().toDouble() : 0;
    check(distance > 1.1 && distance < 1.4, "extrusion arrow changes distance with model scale");
    check(shell.design.serialize() == beforeExtrude && shell.designUndo.count() == extrudeUndo, "extrusion drag leaves Design and Undo unchanged until OK");
    capture("extrude-arrow");
    const auto extrudeCamera = view.camera;
    answer(true);
    check(!view.camera.differsFrom(extrudeCamera,0) && !view.navigation.animating(), "accepting Extrude preserves the preview camera exactly");
    check(shell.design.features.size() == 2 && shell.designUndo.count() == extrudeUndo + 1, "extrusion OK commits one Undo entry");
    const auto withExtrude = shell.design.serialize();
    shell.designUndo.undo();
    check(shell.design.serialize() == beforeExtrude, "extrusion Undo restores exact document");
    shell.designUndo.redo();
    check(shell.design.serialize() == withExtrude, "extrusion Redo restores exact document");
    const Id extrudeId = shell.design.features.last().id;
    check(shell.openCommandEdit(extrudeId), "existing extrusion opens for editing");
    frame();
    lengthDrag("distance", 0.1);
    answer(false);
    check(shell.design.serialize() == withExtrude, "editing extrusion Cancel preserves its exact record");
    shell.designSelection = sketchId;
    shell.renderDesign();
    action("design.create_10", "DESIGN");
    if (field("angle"))
        field("angle")->setText("180");
    frame();
    const int angleIndex = handleIndex("angle");
    check(angleIndex >= 0, "revolve displays angular arrow");
    if (angleIndex >= 0) {
        const auto handle = view.commandHandles[angleIndex];
        const double radians = 135 * M_PI / 180;
        const auto point = handle.anchor + handle.radial * std::cos(radians) + cross(handle.direction, handle.radial) * std::sin(radians);
        const double xyz[] = {point.x, point.y, point.z};
        QPointF target;
        check(view.projectPoint(xyz, &target), "revolve angular drag target projects");
        drag(angleIndex, target);
    }
    const double angle = field("angle") ? field("angle")->text().toDouble() : 0;
    log << "revolve dragged angle " << angle << '\n';
    check(angle > 125 && angle < 145, "angular arrow changes revolve portion to 135 degrees");
    check(shell.design.serialize() == withExtrude, "revolve drag remains a proposal");
    capture("revolve-arrow");
    const int revolveUndo = shell.designUndo.count();
    answer(true);
    check(shell.design.features.size() == 3 && shell.designUndo.count() == revolveUndo + 1, "revolve commits exactly one Undo entry");
    check(view.commandHandles.isEmpty(), "finished command clears its arrows");
    // Pinned curves have edges and no fill triangles; retain their existing Move gizmo.
    check(shell.runDesignAction("design.create_6"), "registered Ring command opens");
    if (field("origin_x"))
        field("origin_x")->setText("2");
    answer(true);
    const auto *ring = shell.design.feature(shell.designSelection);
    bool ringFill = false;
    for (const auto &triangle : view.designScene().triangles)
        ringFill |= triangle.feature == shell.designSelection;
    check(ring && ring->kind == FeatureKind::Ring && ring->role == Role::PinnedEdge && !ringFill,
          "Ring fixture has pick edges and no fill triangles");
    action("design.move", "DESIGN");
    frame();
    view.zoomBy(0.7);
    QTest::qWait(80);
    const auto pinnedBefore = shell.design.serialize();
    const QPointF axisEnd = view.designAxisPixel(0);
    check(view.designGizmoEnabled && view.rect().contains(axisEnd.toPoint()) && shell.childAt(view.mapTo(&shell, axisEnd.toPoint())) == &view,
          "edge-only ring retains an accessible Move gizmo");
    const auto gizmoImage = view.grabFramebuffer();
    const auto red = gizmoImage.pixelColor((axisEnd * view.devicePixelRatioF()).toPoint());
    check(red.red() > red.green() + 40 && red.red() > red.blue() + 40, "edge-only ring Move arrow is drawn in the framebuffer");
    const auto a = view.mapTo(&shell, axisEnd.toPoint());
    const auto b = a + QPoint(-25, 15);
    QTest::mousePress(shell.windowHandle(), Qt::LeftButton, Qt::NoModifier, a);
    QTest::mouseMove(shell.windowHandle(), b, 30);
    QTest::mouseRelease(shell.windowHandle(), Qt::LeftButton, Qt::NoModifier, b);
    QTest::qWait(80);
    check(field("dx") && std::fabs(field("dx")->text().toDouble()) > 0 && shell.design.serialize() == pinnedBefore,
          "ring Move drag updates the existing dialog preview");
    capture("pinned-ring-move");
    answer(false);
    check(shell.design.serialize() == pinnedBefore, "ring Move Cancel restores its exact document");
    check(shell.historyRecords.size() == history && engine.ready && !engine.busy(), "all authoring gestures leave engine History and state untouched");
    const auto share = Verify::viewportShare(&shell, &view);
    log << "viewport share height " << share.height << " area " << share.area << '\n';
    check(share.height >= 0.75 && share.area >= 0.60, "viewport layout budget retained");
    log << "RESULT " << (passed ? "PASS" : "FAIL") << '\n';
    return passed ? 0 : 1;
}
