// --verify-sketch-tools DIR (R4, Task 40): real mouse and key events drive
// the R4 create and edit tools from the SKETCH ribbon, the canvas value boxes
// and the viewport, then check geometry to 1e-12, Design Undo byte for byte
// and whole-window captures at scale 1.
#include "verify_workspacecommon.h"
#include "shell.h"
#include "engine.h"
#include "ribbon.h"
#include "viewport.h"
#include "verifycapture.h"
#include "fluid/sketchcontroller.h"
#include "fluid/sketchgeom.h"
#include "fluid/sketchsnap.h"
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QPainter>
#include <QProcess>
#include <QTextStream>
#include <QTimer>
#include <QToolButton>
#include <QWindow>
#include <QtTest/QTest>
#include <cmath>

int verifySketchTools(Shell &shell, Engine &engine, const QString &directory)
{
    using namespace Fluid;
    QDir().mkpath(directory);
    QDir out(QFileInfo(directory).absoluteFilePath());
    QFile file(out.filePath("checks.txt"));
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text))
        return 2;
    QTextStream log(&file);
    log.setRealNumberPrecision(17);
    bool passed = true;
    auto check = [&](bool ok, const QString &text) {
        log << (ok ? "PASS " : "FAIL ") << text << '\n';
        log.flush();
        passed &= ok;
    };
    auto save = [&](const QString &name, const QByteArray &bytes) {
        QFile f(out.filePath(name));
        return f.open(QIODevice::WriteOnly) && f.write(bytes) == bytes.size();
    };
    auto wait = [&](auto predicate, int limit = 30000) {
        QElapsedTimer clock;
        clock.start();
        while (!predicate() && clock.elapsed() < limit)
            QTest::qWait(20);
        return predicate();
    };
    // RD-20 whole window, plus the framebuffer composited under the overlays
    // because QWidget::grab omits the QOpenGLWidget's QPainter annotations.
    auto capture = [&](const QString &name) {
        QTest::qWait(150);
        const bool window = Verify::captureWindow(&shell, out, name);
        auto picture = shell.grab();
        const auto framebuffer = shell.viewport->grabFramebuffer();
        QPainter painter(&picture);
        painter.drawImage(QRect(shell.viewport->mapTo(&shell, QPoint()), shell.viewport->size()), framebuffer);
        const auto centre = shell.viewport->parentWidget();
        for (auto overlay : centre->findChildren<QWidget *>(QString(), Qt::FindDirectChildrenOnly))
            if (overlay != shell.viewport && overlay->isVisible())
                overlay->render(&painter, overlay->mapTo(&shell, QPoint()));
        painter.end();
        check(window && picture.save(out.filePath(name + "-composited.png")), "whole-window capture " + name);
    };
    check(wait([&] { return engine.ready && !engine.busy(); }), "real engine ready");
    log << "platform " << QGuiApplication::platformName() << " renderer " << shell.viewport->renderer << " GL " << shell.viewport->version << '\n';
    check(QGuiApplication::platformName() == "windows" && shell.isVisible() && shell.windowHandle()->isExposed() && shell.frameGeometry().right() < 0 && shell.frameGeometry().bottom() < 0, "real window exposed off desktop");
    check(shell.viewport->isValid(), "real graphics context");
    const QString renderer = shell.viewport->renderer.toLower();
    check(!renderer.isEmpty() && !renderer.contains("software") && !renderer.contains("llvmpipe") && !renderer.contains("gdi generic"), "real hardware OpenGL");
    // The device pixel ratio includes the Windows display scale and requested Qt factor.
    const double displayScale = Verify::systemScale(&shell);
    log << "scale " << qEnvironmentVariable("QT_SCALE_FACTOR", "1") << " display scale " << displayScale << " device pixel ratio " << shell.devicePixelRatioF() << '\n';
    const QString scale = qEnvironmentVariable("QT_SCALE_FACTOR", "1");
    check(std::fabs(shell.devicePixelRatioF() - scale.toDouble() * displayScale) < 1e-9, "device pixel ratio matches QT_SCALE_FACTOR " + scale + " times the display scale");
    if (auto autosave = shell.findChild<QCheckBox *>("checkpointAutosaveEnabled"))
        autosave->setChecked(false);
    shell.viewport->setPresentation(ViewPresentation::legacy());
    shell.setMinimumSize(1600, 960);
    shell.resize(1600, 960);
    auto mode = WorkspaceEvidence::selector(shell);
    check(mode != nullptr, "workspace control exists");
    if (!mode)
        return 1;
    mode->setCurrentIndex(2);
    auto initial = FluidDesign::empty();
    initial.gravity.enabled = false;
    shell.applyDesignEdit(initial, "Sketch tools route fixture");
    shell.designUndo.clear();

    int clicks = 0;
    int moves = 0;
    int keys = 0;
    int typed = 0;
    auto budget = [&](const QString &name, int maxClicks, int maxMoves, int maxKeys, int maxTyped) {
        log << "input budget " << name << " clicks " << clicks << '/' << maxClicks << " moves " << moves << '/' << maxMoves << " keys " << keys << '/' << maxKeys << " typed " << typed << '/' << maxTyped << '\n';
        check(clicks <= maxClicks && moves <= maxMoves && keys <= maxKeys && typed <= maxTyped, name + " input budget");
    };
    auto resetBudget = [&] {
        clicks = 0;
        moves = 0;
        keys = 0;
        typed = 0;
    };
    auto activate = [&] {
        QElapsedTimer clock;
        clock.start();
        while (!(shell.isActiveWindow() && QApplication::focusWidget()) && clock.elapsed() < 3000) {
            shell.raise();
            shell.activateWindow();
            if (auto handle = shell.windowHandle())
                handle->requestActivate();
            QTest::qWait(50);
            if (shell.isActiveWindow() && !QApplication::focusWidget())
                shell.viewport->setFocus();
        }
        return shell.isActiveWindow() && QApplication::focusWidget();
    };
    auto key = [&](int code, Qt::KeyboardModifiers modifiers = Qt::NoModifier) {
        auto focus = QApplication::focusWidget();
        check(focus != nullptr, "keyboard input has focus");
        if (focus)
            QTest::keyClick(focus, Qt::Key(code), modifiers);
        ++keys;
        QTest::qWait(40);
    };
    auto type = [&](const QString &text) {
        auto focus = qobject_cast<QLineEdit *>(QApplication::focusWidget());
        check(focus != nullptr, "typed input targets a canvas value box");
        if (focus)
            QTest::keyClicks(focus, text);
        typed += int(text.size());
        QTest::qWait(40);
    };
    auto onViewport = [&](QPointF p) {
        const QPoint pixel = shell.viewport->sketchPixel(p).toPoint();
        const QPoint inWindow = shell.viewport->mapTo(&shell, pixel);
        const auto hit = shell.childAt(inWindow);
        const bool onIt = shell.viewport->rect().contains(pixel) && hit == shell.viewport;
        if (!onIt)
            log << "point " << p.x() << ',' << p.y() << " pixel " << pixel.x() << ',' << pixel.y() << " covered by " << (hit ? hit->objectName() + " " + hit->metaObject()->className() : QString("nothing")) << '\n';
        check(onIt, "sketch point on the viewport");
        return inWindow;
    };
    auto windowClick = [&](QPointF p) {
        QTest::mouseClick(shell.windowHandle(), Qt::LeftButton, Qt::NoModifier, onViewport(p));
        ++clicks;
        QTest::qWait(50);
    };
    auto move = [&](QPointF p) {
        QTest::mouseMove(shell.windowHandle(), onViewport(p));
        ++moves;
        QTest::qWait(40);
    };
    auto visibleAction = [&](const QString &id) {
        auto control = shell.ribbon->button(id);
        check(control && control->isVisible() && control->isEnabled() && !control->icon().isNull(), "visible enabled ribbon action " + id);
        if (control && control->isVisible() && control->isEnabled())
            QTest::mouseClick(shell.windowHandle(), Qt::LeftButton, Qt::NoModifier, control->mapTo(&shell, control->rect().center()));
        ++clicks;
        QTest::qWait(60);
    };
    auto toolIs = [&](SketchTool expected, const QString &where) {
        const QString id = "design.sketch_tool_" + sketchToolNames().value(int(expected));
        auto control = shell.ribbon->button(id);
        check(shell.sketchController && shell.sketchController->tool() == expected && control && control->isChecked(), "tool " + id + " active and checked " + where);
    };
    auto start = [&] {
        shell.finishSketch();
        check(shell.newSketch(SketchPlane::XY, "0"), "new XY sketch");
        QTest::qWait(400);
        shell.viewport->zoomBy(3 / shell.viewport->sketchPixelsPerUnit());
        QTest::qWait(400);
        shell.viewport->setFocus();
        check(activate(), "window active with focus at sketch start");
        resetBudget();
    };
    auto sketch = [&]() -> const Sketch & {
        return shell.design.sketches.last();
    };
    auto pointAtIs = [&](QPointF expected) {
        for (const auto &p : sketch().points)
            if (std::fabs(p.x - expected.x()) <= 1e-12 && std::fabs(p.y - expected.y()) <= 1e-12)
                return p.id;
        return -1;
    };
    auto lineBetween = [&](QPointF a, QPointF b) {
        const int pa = pointAtIs(a);
        const int pb = pointAtIs(b);
        for (const auto &e : sketch().entities)
            if (e.kind == EntityKind::Line && ((e.a == pa && e.b == pb) || (e.a == pb && e.b == pa)) && pa >= 0)
                return e.id;
        return -1;
    };
    auto count = [&](EntityKind kind, bool constructionLines = false) {
        int n = 0;
        for (const auto &e : sketch().entities)
            n += e.kind == kind && e.construction == constructionLines;
        return n;
    };
    // A drawn sketch stroke differs from the cleared background somewhere
    // within two logical pixels of its sample. sketchPixel is in logical
    // pixels and the framebuffer in device pixels, so both the sample and the
    // two-pixel search radius are scaled by the framebuffer's ratio.
    auto drawnNear = [&](QPointF p, const QColor &colour = QColor(), int tolerance = 0) {
        const auto image = shell.viewport->grabFramebuffer();
        const qreal ratio = image.devicePixelRatio();
        const QPoint centre = (shell.viewport->sketchPixel(p) * ratio).toPoint();
        const int reach = int(std::ceil(2 * ratio));
        const QColor background = QColor::fromRgbF(Viewport::designClear[0], Viewport::designClear[1], Viewport::designClear[2]);
        for (int dy = -reach; dy <= reach; ++dy)
            for (int dx = -reach; dx <= reach; ++dx) {
                const QColor c = image.pixelColor(centre + QPoint(dx, dy));
                if (colour.isValid()) {
                    if (std::abs(c.red() - colour.red()) + std::abs(c.green() - colour.green()) + std::abs(c.blue() - colour.blue()) <= tolerance)
                        return true;
                } else if (std::abs(c.red() - background.red()) + std::abs(c.green() - background.green()) + std::abs(c.blue() - background.blue()) > 90) {
                    return true;
                }
            }
        return false;
    };
    // Undo restores the before bytes and Redo the after bytes, through the ribbon.
    auto undoRedo = [&](const QByteArray &before, const QString &what) {
        const auto after = shell.design.serialize();
        visibleAction("design.undo");
        check(shell.design.serialize() == before, what + " Undo restores the document byte for byte");
        visibleAction("design.redo");
        check(shell.design.serialize() == after, what + " Redo restores the edit byte for byte");
    };
    auto oneEdit = [&](int undoBefore, const QString &what) {
        check(shell.designUndo.index() == undoBefore + 1 && danglingReferences(sketch()).isEmpty(), what + " commits one Design Undo entry without dangling references");
    };

    // Ribbon: every R4 tool and the curvature constraint is a visible SKETCH control.
    start();
    for (const auto &name : sketchToolNames()) {
        auto control = shell.ribbon->button("design.sketch_tool_" + name);
        check(control && control->isVisible() && !control->icon().isNull() && control->defaultAction()->isCheckable(), "SKETCH ribbon shows tool " + name);
    }
    auto curvature = shell.ribbon->button("design.sketch_constraint_curvature");
    // FIX-630: a compact ribbon (a screen lower than 650 logical px, as at 200%) keeps CONSTRAINTS in the group's menu.
    auto foldedGroup = shell.ribbon->findChild<QToolButton *>("ribbonCollapsed_SKETCH_CONSTRAINTS");
    const bool folded = shell.ribbon->property("collapsedGroups").toStringList().contains("CONSTRAINTS");
    auto command = curvature ? curvature->defaultAction() : nullptr;
    log << "CONSTRAINTS " << (folded ? "in its menu" : "on the ribbon") << '\n';
    const bool reachable = folded ? foldedGroup && foldedGroup->isVisible() && foldedGroup->isEnabled() && foldedGroup->menu()
                                        && foldedGroup->menu()->toolTipsVisible() && foldedGroup->menu()->actions().contains(command)
                                  : curvature && curvature->isVisible() && curvature->isEnabled();
    check(reachable && command && command->isVisible() && command->isEnabled() && command->toolTip().contains("spline"), "curvature constraint available before selecting geometry with guidance");
    capture("ribbon-sketch");

    // Context menu lists the new tools.
    QStringList menuIds;
    QTimer::singleShot(150, &shell, [&] {
        auto menu = qobject_cast<QMenu *>(QApplication::activePopupWidget());
        if (menu) {
            for (auto entry : menu->actions())
                menuIds << entry->objectName();
            check(menu->grab().save(out.filePath("context-menu.png")), "context menu capture");
            menu->close();
        }
    });
    QTest::mouseClick(shell.windowHandle(), Qt::RightButton, Qt::NoModifier, onViewport({-60, -40}));
    QTest::qWait(400);
    bool listed = true;
    for (const auto &name : sketchToolNames())
        listed &= menuIds.contains("design.sketch_tool_" + name);
    check(listed, "sketch context menu lists every tool");

    // Create tools: centre rectangle, polygon, slot, spline and a point.
    int undo = shell.designUndo.index();
    visibleAction("design.sketch_tool_centre_rectangle");
    toolIs(SketchTool::CentreRectangle, "ribbon");
    windowClick({-90, 40});
    move({-70, 55});
    windowClick({-70, 55});
    oneEdit(undo, "centre rectangle");
    bool corners = true;
    for (const QPointF c : {QPointF(-110, 25), QPointF(-70, 25), QPointF(-70, 55), QPointF(-110, 55)})
        corners &= pointAtIs(c) >= 0;
    check(corners && count(EntityKind::Line) == 4 && count(EntityKind::Line, true) == 2 && lineBetween({-110, 25}, {-70, 25}) >= 0 && lineBetween({-70, 55}, {-110, 55}) >= 0, "centre rectangle corners at 1e-12 with two construction diagonals");
    check(drawnNear({-90, 25}) && drawnNear({-70, 40}), "centre rectangle drawn");

    undo = shell.designUndo.index();
    visibleAction("design.sketch_tool_polygon");
    toolIs(SketchTool::Polygon, "ribbon");
    windowClick({-30, 40});
    move({-15, 40});
    key(Qt::Key_Tab);
    auto sidesLabel = shell.findChild<QLabel *>("sketchInputLabel_0");
    check(sidesLabel && sidesLabel->isVisible() && sidesLabel->text() == "Sides", "polygon Sides box is labelled");
    type("5");
    capture("polygon-sides");
    key(Qt::Key_Return);
    oneEdit(undo, "polygon");
    QVector<QPointF> polygon;
    for (const auto &p : sketch().points)
        if (std::fabs(std::hypot(p.x + 30, p.y - 40) - 15) <= 1e-12)
            polygon << QPointF(p.x, p.y);
    check(polygon.size() == 5 && pointAtIs({-15, 40}) >= 0 && count(EntityKind::Line) == 4 + 5 && count(EntityKind::Circle, true) == 1, "polygon has five vertices on radius 15 at 1e-12");

    undo = shell.designUndo.index();
    visibleAction("design.sketch_tool_slot");
    windowClick({10, 40});
    windowClick({40, 40});
    // The Width box sits on the side opposite the cursor, so the cursor walks to
    // the side it picks in ordinary steps and the box moves out of its way.
    move({35, 36});
    move({30, 28});
    move({25, 20});
    windowClick({25, 20});
    oneEdit(undo, "slot");
    int slotArcs = 0;
    for (const auto &e : sketch().entities)
        if (e.kind == EntityKind::Arc && std::fabs(e.radius - 20) <= 1e-12) {
            const QPointF c = pointPosition(sketch(), e.centre);
            slotArcs += (std::fabs(c.x() - 10) <= 1e-12 || std::fabs(c.x() - 40) <= 1e-12) && std::fabs(c.y() - 40) <= 1e-12;
        }
    check(slotArcs == 2 && lineBetween({10, 60}, {40, 60}) >= 0 && lineBetween({40, 20}, {10, 20}) >= 0, "slot arcs radius 20 about both centres and side lines at 1e-12");
    check(drawnNear({25, 60}) && drawnNear({60, 40}), "slot drawn");

    undo = shell.designUndo.index();
    visibleAction("design.sketch_tool_spline");
    const QVector<QPointF> fit = {{-110, -10}, {-90, 5}, {-70, -15}, {-50, 0}};
    for (const auto &p : fit)
        windowClick(p);
    key(Qt::Key_Return);
    oneEdit(undo, "spline");
    const SketchEntity *spline = nullptr;
    for (const auto &e : sketch().entities)
        if (e.kind == EntityKind::Spline)
            spline = &e;
    bool fitExact = spline && spline->fit.size() == fit.size();
    for (int i = 0; fitExact && i < fit.size(); ++i)
        fitExact &= QLineF(pointPosition(sketch(), spline->fit[i]), fit[i]).length() <= 1e-12;
    check(fitExact, "spline passes its four clicked fit points at 1e-12");
    if (spline) {
        const auto samples = entitySamples(sketch(), *spline, 48);
        check(samples.size() > 2 && QLineF(samples.first(), fit.first()).length() <= 1e-12 && QLineF(samples.last(), fit.last()).length() <= 1e-12, "spline samples start and end on its fit points");
        check(drawnNear(samples[samples.size() / 3]) && drawnNear(samples[2 * samples.size() / 3]), "spline drawn from its samples");
    }

    undo = shell.designUndo.index();
    visibleAction("design.sketch_tool_point");
    windowClick({-10, -40});
    oneEdit(undo, "point");
    const int standalone = pointAtIs({-10, -40});
    bool unused = standalone >= 0;
    for (const auto &e : sketch().entities)
        unused &= !entityPointIds(e).contains(standalone);
    check(unused && drawnNear({-10, -40}), "standalone point placed at 1e-12 and drawn");
    capture("create-tools");
    save("create-tools.evfd", shell.design.serialize());

    // Fillet a corner (budget): tool, one click on the corner, Tab, radius, Enter.
    start();
    visibleAction("design.sketch_tool_line");
    windowClick({-30, -30});
    windowClick({-30, 20});
    windowClick({30, 20});
    key(Qt::Key_Escape);
    QByteArray before = shell.design.serialize();
    undo = shell.designUndo.index();
    resetBudget();
    visibleAction("design.sketch_tool_fillet");
    windowClick({-30, 20});
    key(Qt::Key_Tab);
    auto radiusLabel = shell.findChild<QLabel *>("sketchInputLabel_0");
    check(radiusLabel && radiusLabel->isVisible() && radiusLabel->text() == "Radius", "fillet Radius box is labelled");
    type("4");
    key(Qt::Key_Return);
    budget("Fillet a corner with radius 4", 2, 0, 2, 1);
    oneEdit(undo, "fillet");
    const SketchEntity *fillet = nullptr;
    for (const auto &e : sketch().entities)
        if (e.kind == EntityKind::Arc)
            fillet = &e;
    const bool filletExact = fillet && std::fabs(fillet->radius - 4) <= 1e-12 && QLineF(pointPosition(sketch(), fillet->centre), QPointF(-26, 16)).length() <= 1e-12 && pointAtIs({-30, 16}) >= 0 && pointAtIs({-26, 20}) >= 0 && pointAtIs({-30, 20}) < 0;
    if (fillet)
        log << "fillet radius " << fillet->radius << " error " << fillet->radius - 4 << '\n';
    check(filletExact, "fillet arc radius 4 about (-26, 16) with tangent points at 1e-12");
    check(drawnNear(QPointF(-26, 16) + QPointF(-4, 4) / std::sqrt(2.0)), "fillet arc drawn");
    capture("fillet");
    undoRedo(before, "fillet");

    // Trim a crossing segment (budget): T, one click on the piece.
    start();
    visibleAction("design.sketch_tool_line");
    windowClick({-40, -20});
    windowClick({20, -20});
    key(Qt::Key_Escape);
    windowClick({-10, -50});
    windowClick({-10, 10});
    key(Qt::Key_Escape);
    before = shell.design.serialize();
    undo = shell.designUndo.index();
    resetBudget();
    key(Qt::Key_T);
    toolIs(SketchTool::Trim, "T shortcut");
    windowClick({5, -20});
    budget("Trim a crossing segment", 1, 0, 1, 0);
    oneEdit(undo, "trim");
    check(pointAtIs({20, -20}) < 0 && lineBetween({-40, -20}, {-10, -20}) >= 0 && lineBetween({-10, -50}, {-10, 10}) >= 0, "trim removes the piece beyond the crossing at 1e-12");
    capture("trim");
    undoRedo(before, "trim");

    // Mirror about a line, then a rectangular pattern of the same line.
    start();
    visibleAction("design.sketch_tool_line");
    windowClick({-40, 10});
    windowClick({-20, 30});
    key(Qt::Key_Escape);
    windowClick({0, -30});
    windowClick({0, 50});
    key(Qt::Key_Escape);
    visibleAction("design.sketch_tool_select");
    windowClick({-30, 20});
    check(shell.sketchController->view().selection.entities.size() == 1, "one line selected for mirror");
    before = shell.design.serialize();
    undo = shell.designUndo.index();
    visibleAction("design.sketch_tool_mirror");
    windowClick({0, 40});
    oneEdit(undo, "mirror");
    check(lineBetween({40, 10}, {20, 30}) >= 0, "mirrored line at (40, 10)-(20, 30) at 1e-12");
    capture("mirror");
    undoRedo(before, "mirror");
    visibleAction("design.sketch_tool_select");
    windowClick({-30, 20});
    before = shell.design.serialize();
    undo = shell.designUndo.index();
    visibleAction("design.sketch_tool_pattern");
    move({-30, 0});
    key(Qt::Key_Tab);
    auto countLabel = shell.findChild<QLabel *>("sketchInputLabel_0");
    auto spacingLabel = shell.findChild<QLabel *>("sketchInputLabel_1");
    check(countLabel && countLabel->isVisible() && countLabel->text() == "Count" && spacingLabel && spacingLabel->isVisible() && spacingLabel->text() == "Spacing", "pattern Count and Spacing boxes are labelled");
    type("3");
    key(Qt::Key_Tab);
    type("15");
    capture("pattern-inputs");
    key(Qt::Key_Return);
    oneEdit(undo, "pattern");
    check(lineBetween({-25, 10}, {-5, 30}) >= 0 && lineBetween({-10, 10}, {10, 30}) >= 0, "pattern copies at spacing 15 and 30 at 1e-12");
    check(drawnNear({-15, 20}) && drawnNear({5, 25}), "pattern copies drawn");
    capture("pattern");
    undoRedo(before, "pattern");

    // Project a box face: the click picks the design face, not sketch geometry.
    shell.finishSketch();
    auto withBox = shell.design;
    Feature box;
    box.id = Authoring::newAuthorId();
    box.name = "Box 1";
    box.kind = FeatureKind::Box;
    box.role = Role::Wall;
    box.dims = {{"width", "40"}, {"depth", "20"}, {"height", "10"}};
    box.origin = {"10", "5", "0"};
    withBox.features.append(box);
    shell.applyDesignEdit(withBox, "Sketch tools route box");
    start();
    before = shell.design.serialize();
    undo = shell.designUndo.index();
    const int entitiesBefore = int(sketch().entities.size());
    resetBudget();
    key(Qt::Key_P);
    toolIs(SketchTool::Project, "P shortcut");
    windowClick({10, 5});
    budget("Project a box face", 1, 0, 1, 0);
    oneEdit(undo, "project");
    int projectedLines = 0;
    for (const auto &e : sketch().entities)
        projectedLines += e.projected && e.kind == EntityKind::Line;
    const QVector<QPointF> boxCorners = {{-10, -5}, {30, -5}, {30, 15}, {-10, 15}};
    bool fixedCorners = true;
    for (const auto &c : boxCorners) {
        const int id = pointAtIs(c);
        bool fixed = false;
        for (const auto &constraint : sketch().constraints)
            fixed |= constraint.kind == ConstraintKind::Fixed && constraint.refs == QVector<int>{id};
        fixedCorners &= id >= 0 && fixed;
    }
    check(int(sketch().entities.size()) == entitiesBefore + 4 && projectedLines == 4 && fixedCorners && lineBetween({30, -5}, {30, 15}) >= 0, "projected box face is four fixed lines at its corners to 1e-12");
    check(drawnNear({10, 15}, QColor("#c9a2f2"), 60) && drawnNear({30, 5}, QColor("#c9a2f2"), 60), "projected geometry drawn purple");
    capture("project");
    undoRedo(before, "project");

    shell.finishSketch();
    save("sketch-tools.evfd", shell.design.serialize());
    if (!qEnvironmentVariableIsSet("EVOLVER_SKETCH_TOOLS_CHILD")) {
        for (const QString &factor : {QString("1.5"), QString("2")}) {
            QProcess child;
            auto environment = QProcessEnvironment::systemEnvironment();
            environment.insert("QT_SCALE_FACTOR", factor);
            environment.insert("EVOLVER_SKETCH_TOOLS_CHILD", "1");
            child.setProcessEnvironment(environment);
            child.setWorkingDirectory(QDir::currentPath());
            child.setStandardOutputFile(out.filePath("scale-" + factor + "-stdout.txt"));
            child.setStandardErrorFile(out.filePath("scale-" + factor + "-stderr.txt"));
            child.start(QCoreApplication::applicationFilePath(), {"--engine", engine.executablePath(), "--model", "fe/cube.fe", "--directory", ".", "--verify-sketch-tools", out.filePath("scale-" + factor), "-qwindowgeometry", "1600x960+-4000+-4000"});
            const bool done = child.waitForStarted(10000) && child.waitForFinished(300000);
            if (!done) {
                child.kill();
                child.waitForFinished(5000);
            }
            check(done && child.exitStatus() == QProcess::NormalExit && child.exitCode() == 0, "sketch tools at QT_SCALE_FACTOR " + factor);
        }
    }
    log << "RESULT " << (passed ? "PASS" : "FAIL") << '\n';
    return passed ? 0 : 1;
}
