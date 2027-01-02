#include "verify_workspacecommon.h"
#include "commandhistory.h"
#include "shell.h"
#include "modelhistory.h"
#include "ribbon.h"
#include "engine.h"
#include "viewport.h"
#include "viewporthud.h"
#include "verifycapture.h"
#include "authoring/validation.h"
#include "fluid/sketchcontroller.h"
#include "fluid/browseroverlay.h"
#include "fluid/oracles.h"
#include "fluid/profiles.h"
#include "fluid/vecmath.h"
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QJsonDocument>
#include <QLineEdit>
#include <QListWidget>
#include <QDialog>
#include <QProcess>
#include <QProcessEnvironment>
#include <QPushButton>
#include <QScrollArea>
#include <QRegularExpression>
#include <QTextStream>
#include <QToolButton>
#include <QMenu>
#include <QTimer>
#include <QPainter>
#include <QTreeWidgetItemIterator>
#include <QWindow>
#include <QtTest/QTest>

int verifySketch(Shell &shell, Engine &engine, const QString &directory)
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
    auto captureSketch = [&](const QString &name) {
        // QWidget::grab omits QPainter annotations on this QOpenGLWidget.
        // Compose its real framebuffer and then render its sibling overlays
        // so the whole-window evidence contains the actual geometry as well.
        auto picture = shell.grab();
        const bool windowSaved = picture.save(out.filePath(name + ".png"));
        const auto framebuffer = shell.viewport->grabFramebuffer();
        const bool framebufferSaved = framebuffer.save(out.filePath(name + "-framebuffer.png"));
        QPainter painter(&picture);
        const QRect area(shell.viewport->mapTo(&shell, QPoint()), shell.viewport->size());
        painter.drawImage(area, framebuffer);
        const auto centre = shell.viewport->parentWidget();
        for (auto overlay : centre->findChildren<QWidget *>(QString(), Qt::FindDirectChildrenOnly)) {
            if (overlay != shell.viewport && overlay->isVisible())
                overlay->render(&painter, overlay->mapTo(&shell, QPoint()));
        }
        painter.end();
        return picture.save(out.filePath(name + "-composited.png")) && windowSaved && framebufferSaved;
    };
    auto wait = [&](auto predicate, int limit = 30000) {
        QElapsedTimer clock;
        clock.start();
        while (!predicate() && clock.elapsed() < limit)
            QTest::qWait(20);
        return predicate();
    };
    auto settle = [&](Engine &e, int limit = 30000) {
        // A ready notification may schedule a private History save. Require
        // a quiet interval before sampling the revision or the solve result.
        QElapsedTimer quiet;
        return wait([&] {
            if (!e.ready || e.busy() || !e.inputContext().isEmpty() ||
                (&e == &engine && shell.modelHistory && shell.modelHistory->settling())) {
                quiet.invalidate();
                return false;
            }
            if (!quiet.isValid()) quiet.start();
            return quiet.elapsed() >= 150;
        }, limit);
    };
    auto number = [](QJsonValue v) { return v.isString() ? v.toString().toDouble() : v.toDouble(NAN); };
    auto compare = [&](double a, double b, double tolerance, const QString &text) {
        const double relative = std::fabs(a - b) / qMax(std::fabs(b), 1e-30);
        log << text << " measured " << a << " expected " << b << " relative " << relative << " tolerance " << tolerance << '\n';
        check(std::isfinite(relative) && relative <= tolerance, text);
    };
    check(settle(engine), "real engine ready");
    check(QGuiApplication::platformName() == "windows" && shell.isVisible() && shell.windowHandle()->isExposed() && shell.frameGeometry().right() < 0 && shell.frameGeometry().bottom() < 0, "real window exposed off desktop");
    check(shell.viewport->isValid(), "real graphics context");
    const QString renderer = shell.viewport->renderer.toLower();
    check(!renderer.isEmpty() && !renderer.contains("software") && !renderer.contains("llvmpipe") && !renderer.contains("gdi generic"), "real hardware OpenGL");
    log << "renderer " << shell.viewport->renderer << " GL " << shell.viewport->version << '\n';
    if (auto autosave = shell.findChild<QCheckBox *>("checkpointAutosaveEnabled"))
        autosave->setChecked(false);
    shell.setMinimumSize(1600, 960);
    shell.resize(1600, 960);
    auto mode = WorkspaceEvidence::selector(shell);
    check(mode != nullptr, "workspace control exists");
    if (!mode)
        return 1;
    mode->setCurrentIndex(2);
    auto initial = FluidDesign::empty();
    initial.units.system = "si"; // This physical Water fixture predates the dimensionless default.
    initial.gravity.enabled = false;
    initial.mesh.targetLength = "0.2";
    initial.study.iterations = 50;
    shell.applyDesignEdit(initial, "Sketch route fixture");
    shell.designUndo.clear();
    const auto historyStart = shell.historyRecords.size();
    const auto generation = engine.stateGeneration;
    const auto revision = engine.stateRevision;
    const auto originalCamera = engine.stateValues["view_matrix"];
    int clicks = 0;
    int moves = 0;
    int keys = 0;
    int digits = 0;
    auto budget = [&](const QString &name, int maxClicks, int maxMoves, int maxKeys, int maxDigits = 0) {
        log << "input budget " << name << " clicks " << clicks << '/' << maxClicks << " moves " << moves << '/' << maxMoves << " keys " << keys << '/' << maxKeys << " typed " << digits << '/' << maxDigits << '\n';
        check(clicks <= maxClicks && moves <= maxMoves && keys <= maxKeys && digits <= maxDigits, name + " input budget");
        clicks = 0;
        moves = 0;
        keys = 0;
        digits = 0;
    };
    bool inputLost = false;
    // Make this window the active window and give the viewport focus when
    // nothing has it. Windows may refuse the foreground to a background
    // process, so retry requestActivate within a bound and log the outcome.
    auto activate = [&](const QString &why) {
        QElapsedTimer clock;
        clock.start();
        int attempts = 0;
        while (!(shell.isActiveWindow() && QApplication::focusWidget()) && clock.elapsed() < 3000) {
            ++attempts;
            shell.raise();
            shell.activateWindow();
            if (auto handle = shell.windowHandle())
                handle->requestActivate();
            QTest::qWait(50);
            if (shell.isActiveWindow() && !QApplication::focusWidget())
                shell.viewport->setFocus();
        }
        const bool active = shell.isActiveWindow() && QApplication::focusWidget();
        log << "activate " << why << " attempts " << attempts << " active " << shell.isActiveWindow() << " focus " << (QApplication::focusWidget() ? QApplication::focusWidget()->metaObject()->className() : "none") << " ms " << clock.elapsed() << '\n';
        log.flush();
        return active;
    };
    // A lost focus retries activation once; if that fails the block stops
    // counting and typing, and only the first failure is logged.
    auto focused = [&]() -> QWidget * {
        if (inputLost)
            return nullptr;
        auto focus = QApplication::focusWidget();
        if (!focus && activate("retry before key"))
            focus = QApplication::focusWidget();
        if (!focus) {
            inputLost = true;
            check(false, "keyboard input has focus");
        }
        return focus;
    };
    auto key = [&](int code, Qt::KeyboardModifiers modifiers = Qt::NoModifier) {
        auto focus = focused();
        if (!focus)
            return;
        QTest::keyClick(focus, Qt::Key(code), modifiers);
        ++keys;
        QTest::qWait(30);
    };
    auto type = [&](const QString &text) {
        auto focus = focused();
        if (!focus)
            return;
        check(qobject_cast<QLineEdit *>(focus) != nullptr, "typed input targets value box");
        QTest::keyClicks(focus, text);
        digits += int(text.size());
        QTest::qWait(30);
    };
    auto click = [&](QPointF p, Qt::KeyboardModifiers modifiers = Qt::NoModifier) {
        const QPoint pixel = shell.viewport->sketchPixel(p).toPoint();
        check(shell.viewport->rect().contains(pixel), "sketch click inside viewport");
        QTest::mouseClick(shell.viewport, Qt::LeftButton, modifiers, pixel);
        ++clicks;
        QTest::qWait(40);
    };
    auto move = [&](QPointF p) {
        const QPoint pixel = shell.viewport->sketchPixel(p).toPoint();
        check(shell.viewport->rect().contains(pixel), "sketch move inside viewport");
        // QWidget's unpressed move uses QCursor, which Windows clamps to the desktop.
        QTest::mouseMove(shell.windowHandle(), shell.viewport->mapTo(&shell, pixel));
        ++moves;
        QTest::qWait(30);
    };
    auto action = [&](const QString &id) {
        auto b = shell.ribbon->button(id);
        check(b && b->isEnabled(), "enabled ribbon action " + id);
        if (b && b->isEnabled())
            QTest::mouseClick(b, Qt::LeftButton);
        if (shell.commandDialog)
            shell.commandDialog->accept();
        ++clicks;
        QTest::qWait(50);
    };
    auto button = [&](const QString &name) {
        QTest::qWait(100);
        auto b = shell.findChild<QPushButton *>(name);
        check(b && b->isEnabled() && b->isVisible(), "visible enabled control " + name);
        if (b && b->isEnabled() && b->isVisible())
            QTest::mouseClick(b, Qt::LeftButton);
        ++clicks;
        QTest::qWait(70);
    };
    auto start = [&](double ppu = 3) {
        shell.finishSketch();
        check(shell.newSketch(SketchPlane::XY, "0"), "new XY sketch");
        QTest::qWait(400);
        shell.viewport->zoomBy(ppu / shell.viewport->sketchPixelsPerUnit());
        QTest::qWait(400);
        shell.viewport->setFocus();
        inputLost = false;
        check(activate("start"), "window active with focus at sketch start");
        const auto &s = shell.design.sketches.last();
        check(s.points.size() == 1 && s.points[0].id == 0 && s.points[0].x == 0 && s.points[0].y == 0 && s.constraints.size() == 1 && s.constraints[0].kind == ConstraintKind::Fixed && s.constraints[0].refs == QVector<int>{0}, "new sketch has fixed origin zero");
        check(shell.sketchController && shell.viewport->sketchController == shell.sketchController.get(), "controller and viewport attached");
        check(shell.viewport->hud && shell.viewport->hud->isVisible(), "HUD visible while sketching");
    };
    auto windowClick = [&](QPointF p, Qt::KeyboardModifiers modifiers = Qt::NoModifier) {
        const auto pixel = shell.viewport->sketchPixel(p).toPoint();
        // D-244: the click must reach the viewport, not a HUD or strip drawn
        // over it; the shared workspace bar left the viewport shorter.
        const auto target = shell.childAt(shell.viewport->mapTo(&shell, pixel));
        check(shell.viewport->rect().contains(pixel) && (target == shell.viewport || shell.viewport->isAncestorOf(target)), "natural sketch click inside viewport");
        QTest::mouseClick(shell.windowHandle(), Qt::LeftButton, modifiers, shell.viewport->mapTo(&shell, pixel));
        ++clicks;
        QTest::qWait(50);
    };
    auto visibleAction = [&](const QString &id) {
        auto control = shell.ribbon->button(id);
        check(control && control->isVisible() && control->isEnabled(), "production visible ribbon action " + id);
        if (control && control->isVisible() && control->isEnabled())
            QTest::mouseClick(shell.windowHandle(), Qt::LeftButton, Qt::NoModifier, control->mapTo(&shell, control->rect().center()));
        ++clicks;
        QTest::qWait(50);
    };
    auto menuAction = [&](const QString &group, const QString &id, bool keyboard = false) {
        auto label = shell.ribbon->findChild<QToolButton *>("ribbonGroupLabel_SKETCH_" + group);
        check(label && label->isVisible() && label->menu(), "visible sketch group menu " + group);
        if (!label || !label->isVisible() || !label->menu())
            return;
        auto target = shell.ribbon->button(id)->defaultAction();
        check(label->menu()->actions().contains(target) && target->isEnabled(), "reachable enabled menu action " + id);
        QTimer::singleShot(100, &shell, [&, label, target] {
            check(label->menu()->isVisible(), "production menu opened by pointer " + group);
            check(captureSketch("usability-menu-" + group), "sketch menu capture " + group);
            check(label->menu()->grab().save(out.filePath("usability-popup-" + group + ".png")), "menu popup capture " + group);
            QTest::mouseClick(label->menu()->windowHandle(), Qt::LeftButton, Qt::NoModifier, label->menu()->actionGeometry(target).center());
            ++clicks;
        });
        if (keyboard) {
            label->setFocus(Qt::TabFocusReason);
            QTest::keyClick(label, Qt::Key_Space);
            ++keys;
        } else {
            QTest::mouseClick(shell.windowHandle(), Qt::LeftButton, Qt::NoModifier, label->mapTo(&shell, label->rect().center()));
            ++clicks;
        }
        QTest::qWait(200);
    };
    auto selectedTool = [&](SketchTool expected, const QString &where) {
        int checked = 0;
        const QStringList names = {"select", "line", "rectangle", "circle", "arc", "dimension"};
        for (int i = 0; i < names.size(); ++i) {
            auto control = shell.ribbon->button("design.sketch_tool_" + names[i]);
            checked += control->isChecked();
            check(control->isChecked() == (i == int(expected)) && control->defaultAction()->isChecked() == control->isChecked(), "tool state " + names[i] + " " + where);
        }
        check(checked == 1 && shell.sketchController->tool() == expected, "one controller tool selected " + where);
    };
    if (!qEnvironmentVariableIsSet("EVOLVER_SKETCH_CHILD") && !qEnvironmentVariableIsSet("EVOLVER_SKETCH_CIRCLE_CHILD")) {
        start(7);
        const auto emptyBytes = shell.design.serialize();
        const int emptyUndo = shell.designUndo.index();
        selectedTool(SketchTool::Select, "start");
        auto perpendicularButton = shell.ribbon->button("design.sketch_constraint_perpendicular");
        check(perpendicularButton->isEnabled() && perpendicularButton->toolTip().contains("two lines"), "perpendicular can be chosen before selecting geometry with guidance");
        menuAction("CREATE", "design.sketch_tool_select", true);
        menuAction("CREATE", "design.sketch_tool_line");
        selectedTool(SketchTool::Line, "visible menu");
        check(shell.design.serialize() == emptyBytes && shell.designUndo.index() == emptyUndo, "tool selection changes no document or Undo");
        windowClick({-45, -15}, Qt::ShiftModifier);
        windowClick({-30, -5}, Qt::ShiftModifier);
        visibleAction("design.sketch_tool_select");
        selectedTool(SketchTool::Select, "visible ribbon");
        key(Qt::Key_L);
        selectedTool(SketchTool::Line, "shortcut after ribbon");
        windowClick({-20, -15}, Qt::ShiftModifier);
        windowClick({-13, 0}, Qt::ShiftModifier);
        key(Qt::Key_Escape);
        key(Qt::Key_Escape);
        selectedTool(SketchTool::Select, "Escape");
        const auto beforeConstraint = shell.design.serialize();
        const int constraintUndo = shell.designUndo.index();
        menuAction("CONSTRAINTS", "design.sketch_constraint_perpendicular");
        windowClick({-37.5, -10});
        check(shell.design.serialize() == beforeConstraint, "first constraint reference creates no document edit");
        windowClick({-16.5, -7.5});
        check(perpendicularButton->isEnabled(), "constraint-first picks accumulate without Shift");
        const auto &sketch = shell.design.sketches.last();
        bool perpendicular = false;
        for (const auto &c : sketch.constraints)
            perpendicular |= c.kind == ConstraintKind::Perpendicular && c.refs == QVector<int>{sketch.entities[0].id, sketch.entities[1].id};
        const auto u = pointPosition(sketch, sketch.entities[0].b) - pointPosition(sketch, sketch.entities[0].a);
        const auto v = pointPosition(sketch, sketch.entities[1].b) - pointPosition(sketch, sketch.entities[1].a);
        log << "usability perpendicular dot " << QPointF::dotProduct(u, v) << '\n';
        check(perpendicular && std::fabs(QPointF::dotProduct(u, v)) < 1e-9 && shell.designUndo.index() == constraintUndo + 1, "visible menu solves perpendicular with one Undo at 1e-9");
        check(captureSketch("usability-perpendicular"), "perpendicular interaction capture");
        check(shell.viewport->grabFramebuffer().save(out.filePath("usability-perpendicular-viewport.png")), "perpendicular framebuffer capture");
        visibleAction("design.undo");
        check(shell.design.serialize() == beforeConstraint, "constraint Undo restores exact bytes");
        selectedTool(SketchTool::Select, "Undo");
        visibleAction("design.redo");
        selectedTool(SketchTool::Select, "Redo");
        start(7);
        visibleAction("design.sketch_tool_circle");
        windowClick({30, 10});
        move({35, 10});
        windowClick({35, 10});
        menuAction("DIMENSION", "design.sketch_tool_dimension");
        selectedTool(SketchTool::Dimension, "dimension menu");
        windowClick({35, 10});
        windowClick({36, 22});
        check(QApplication::focusWidget() == shell.findChild<QLineEdit *>("sketchInput_0"), "dimension placement immediately focuses value for typing");
        if (qobject_cast<QLineEdit *>(QApplication::focusWidget())) {
            type("2*8");
            check(captureSketch("usability-diameter-expression"), "focused diameter expression capture");
            key(Qt::Key_Return);
        }
        bool diameter = false;
        for (const auto &c : shell.design.sketches.last().constraints)
            diameter |= c.kind == ConstraintKind::Diameter && c.expression == "2*8" && !c.driven;
        const double diameterRadius = shell.design.sketches.last().entities.first().radius;
        log << "usability diameter radius " << diameterRadius << " error " << diameterRadius - 8 << " relative " << std::fabs(diameterRadius - 8) / 8 << " residual " << shell.sketchController->status().residual << '\n';
        check(diameter && std::fabs(diameterRadius - 8) <= 1e-12, "visible menu diameter expression drives radius eight at absolute 1e-12");
        check(captureSketch("usability-diameter"), "diameter interaction capture");
        check(shell.viewport->grabFramebuffer().save(out.filePath("usability-diameter-viewport.png")), "diameter framebuffer capture");
        const auto diameterBytes = shell.design.serialize();
        const int diameterUndo = shell.designUndo.index();
        const auto dimensions = shell.sketchController->view().dimensions;
        check(!dimensions.isEmpty(), "placed diameter is drawn on the canvas");
        const auto label = dimensions.isEmpty() ? QPointF(36, 22) : dimensions.first().label;
        windowClick(label);
        check(QApplication::focusWidget() == shell.findChild<QLineEdit *>("sketchInput_0"), "canvas dimension click focuses its expression");
        if (qobject_cast<QLineEdit *>(QApplication::focusWidget())) {
            type("unknown+");
            key(Qt::Key_Return);
            check(QApplication::focusWidget() == shell.findChild<QLineEdit *>("sketchInput_0") && shell.design.serialize() == diameterBytes && shell.designUndo.index() == diameterUndo, "invalid dimension retains focus and exact document without Undo");
            key(Qt::Key_Escape);
            check(shell.sketchController->view().inputs.isEmpty() && QApplication::focusWidget() == shell.viewport && shell.design.serialize() == diameterBytes, "dimension Escape cancels without edit and returns viewport focus");
            windowClick(label);
            type("20");
            key(Qt::Key_Return);
            log << "usability edited diameter radius " << shell.design.sketches.last().entities.first().radius << " error " << shell.design.sketches.last().entities.first().radius - 10 << " residual " << shell.sketchController->status().residual << '\n';
            check(shell.design.sketches.last().constraints.size() == 2 && shell.design.sketches.last().constraints.last().expression == "20" && std::fabs(shell.design.sketches.last().entities.first().radius - 10) <= 1e-12 && shell.designUndo.index() == diameterUndo + 1, "canvas diameter edit changes existing driving dimension once at absolute 1e-12");
            const auto editedDiameter = shell.design.serialize();
            visibleAction("design.undo");
            check(shell.design.serialize() == diameterBytes, "canvas dimension Undo restores exact previous geometry and expression");
            selectedTool(SketchTool::Dimension, "dimension Undo");
            visibleAction("design.redo");
            check(shell.design.serialize() == editedDiameter, "canvas dimension Redo restores exact edited bytes");
            selectedTool(SketchTool::Dimension, "dimension Redo");
        }
        QTimer::singleShot(100, &shell, [&] {
            auto menu = qobject_cast<QMenu *>(QApplication::activePopupWidget());
            check(menu && menu->isVisible(), "production sketch context menu opens");
            if (!menu)
                return;
            QAction *select = nullptr;
            for (auto entry : menu->actions()) {
                if (entry->objectName() == "design.sketch_tool_dimension")
                    check(entry->isChecked(), "context menu marks controller Dimension");
                if (entry->objectName() == "design.sketch_tool_select")
                    select = entry;
            }
            check(select != nullptr, "context menu offers Select");
            if (select)
                QTest::mouseClick(menu->windowHandle(), Qt::LeftButton, Qt::NoModifier,
                                  QPoint(menu->width()/2,menu->height()/6)); // Select, twelve o'clock.
            else
                menu->close();
            ++clicks;
        });
        const auto contextPoint = shell.viewport->sketchPixel({-20, -20}).toPoint();
        QTest::mouseClick(shell.windowHandle(), Qt::RightButton, Qt::NoModifier, shell.viewport->mapTo(&shell, contextPoint));
        ++clicks;
        QTest::qWait(200);
        selectedTool(SketchTool::Select, "context menu");
        start(7);
        visibleAction("design.sketch_tool_line");
        windowClick({-20, -10}, Qt::ShiftModifier);
        windowClick({-8, -2}, Qt::ShiftModifier);
        key(Qt::Key_Escape);
        key(Qt::Key_D);
        selectedTool(SketchTool::Dimension, "D shortcut");
        windowClick({-14, -6});
        windowClick({-14, 5});
        check(QApplication::focusWidget() == shell.findChild<QLineEdit *>("sketchInput_0"), "line dimension placement focuses expression");
        if (qobject_cast<QLineEdit *>(QApplication::focusWidget())) {
            type("18");
            key(Qt::Key_Return);
        }
        const auto &lineSketch = shell.design.sketches.last();
        const auto &line = lineSketch.entities.first();
        const double lineLength = QLineF(pointPosition(lineSketch, line.a), pointPosition(lineSketch, line.b)).length();
        log << "usability line length " << lineLength << " error " << lineLength - 18 << " residual " << shell.sketchController->status().residual << '\n';
        check(lineSketch.constraints.last().kind == ConstraintKind::Distance && lineSketch.constraints.last().expression == "18" && std::fabs(lineLength - 18) <= 1e-12, "line driving dimension solves to eighteen at absolute 1e-12");
        for (const auto &size : {QSize(1366, 768), QSize(1600, 960), QSize(1920, 1080)}) {
            shell.setMinimumSize(size);
            shell.resize(size);
            QTest::qWait(200);
            bool spacing = true;
            for (auto caption : shell.ribbon->findChildren<QToolButton *>()) {
                if (!caption->objectName().startsWith("ribbonGroupLabel_SKETCH_") || !caption->isVisible())
                    continue;
                const int indicator = caption->property("menuIndicatorWidth").toInt();
                const int textWidth = caption->fontMetrics().horizontalAdvance(caption->text());
                spacing &= indicator > 0 && caption->width() >= textWidth + indicator + 6 && caption->parentWidget()->rect().contains(caption->geometry());
                log << "sketch caption " << caption->text() << " width " << caption->width() << " text " << textWidth << " indicator " << indicator << '\n';
            }
            const auto dimensions = QString::number(size.width()) + "x" + QString::number(size.height());
            check(spacing, "SKETCH text and real menu indicators fit " + dimensions);
            check(captureSketch("usability-sketch-" + dimensions), "selected tool spacing capture " + dimensions);
        }
        visibleAction("design.sketch_finish");
        int checkedAfterFinish = 0;
        for (const auto &name : QStringList{"select", "line", "rectangle", "circle", "arc", "dimension"})
            checkedAfterFinish += shell.ribbon->button("design.sketch_tool_" + name)->isChecked();
        check(checkedAfterFinish == 0, "Finish clears all tool indications");
        start();
        visibleAction("design.sketch_tool_arc");
        mode->setCurrentIndex(0);
        check(!shell.sketchController && !shell.ribbon->button("design.sketch_tool_arc")->isChecked(), "workspace switch clears active tool indication");
        mode->setCurrentIndex(2);
        shell.setMinimumSize(1600, 960);
        shell.resize(1600, 960);
        budget("visible sketch usability", 34, 1, 11, 15);
        start(7);
        key(Qt::Key_L);
        windowClick({-45, -15}, Qt::ShiftModifier);
        windowClick({-30, -5}, Qt::ShiftModifier);
        key(Qt::Key_Escape);
        windowClick({-20, -15}, Qt::ShiftModifier);
        windowClick({-13, 0}, Qt::ShiftModifier);
        key(Qt::Key_Escape);
        key(Qt::Key_Escape);
        windowClick({-37.5, -10});
        windowClick({-16.5, -7.5}, Qt::ShiftModifier);
        const auto glyph = shell.sketchController->view().glyphs.first();
        windowClick(glyph.anchor, Qt::ShiftModifier);
        check(shell.sketchController->view().selection.entities.size() == 2 && shell.sketchController->view().selection.constraints == QVector<int>{glyph.constraintId}, "pointer selection includes two lines and a constraint glyph");
        check(perpendicularButton->isEnabled() && perpendicularButton->toolTip().contains("constraint labels"), "mixed geometry and glyph selection keeps constraint choice available with guidance");
        const auto mixedBytes = shell.design.serialize();
        const int mixedUndo = shell.designUndo.index();
        shell.openActionSearch();
        QTest::qWait(100);
        auto search = shell.findChild<QDialog *>("actionSearch");
        auto filter = search ? search->findChild<QLineEdit *>("actionSearchFilter") : nullptr;
        auto results = search ? search->findChild<QListWidget *>("actionSearchResults") : nullptr;
        auto open = search ? search->findChild<QPushButton *>("actionSearchOpen") : nullptr;
        check(search && filter && results && open, "production action search opens for alternate constraint execution");
        if (search && filter && results && open) {
            const auto beforeSearch = shell.historyRecords.size();
            QTest::keyClicks(filter, "Perpendicular constr");
            check(shell.historyRecords.size() == beforeSearch, "typing a search dispatches no engine settings");
            digits += int(QString("Perpendicular constr").size());
            check(results->count() == 1 && results->currentItem()->data(Qt::UserRole).toString() == "design.sketch_constraint_perpendicular", "action search selects registered perpendicular");
            QTest::mouseClick(search->windowHandle(), Qt::LeftButton, Qt::NoModifier, open->mapTo(search, open->rect().center()));
            ++clicks;
            QTest::qWait(100);
        }
        check(shell.design.serialize() == mixedBytes && shell.designUndo.index() == mixedUndo, "action search starts geometry picking from mixed selection without document or Undo change");
        budget("alternate constraint execution", 8, 0, 4, 20);
        start(7);
        visibleAction("design.sketch_tool_circle");
        windowClick({30, 10});
        windowClick({35, 10});
        visibleAction("design.sketch_tool_dimension");
        windowClick({35, 10});
        windowClick({36, 22});
        type("10");
        key(Qt::Key_Return);
        windowClick({35, 10});
        windowClick({36, -5});
        auto makeDriven = shell.findChild<QPushButton *>("sketchMakeDriven");
        const auto beforeInvalid = shell.design.serialize();
        const int invalidUndo = shell.designUndo.index();
        for (const auto &invalid : QStringList{"unknown+", "0", "-4"}) {
            key(Qt::Key_A, Qt::ControlModifier);
            type("pending_diameter = 20");
            key(Qt::Key_Return);
            check(makeDriven && makeDriven->isVisible() && shell.sketchController->view().offerDriven, "conflicting diameter offers production Make driven before " + invalid);
            key(Qt::Key_A, Qt::ControlModifier);
            type(invalid);
            key(Qt::Key_Return);
            auto input = shell.findChild<QLineEdit *>("sketchInput_0");
            check(input && QApplication::focusWidget() == input && !shell.sketchController->view().offerDriven && makeDriven && !makeDriven->isVisible(), "rejected diameter retains focus and withdraws driven offer: " + invalid);
            if (makeDriven)
                makeDriven->click();
            check(shell.design.serialize() == beforeInvalid && shell.designUndo.index() == invalidUndo, "alternate driven button dispatch preserves document and Undo after " + invalid);
            key(Qt::Key_A, Qt::ControlModifier);
            type("pending_diameter = 20");
            key(Qt::Key_Return);
            check(makeDriven && makeDriven->isVisible(), "fresh refusal offers Make driven before unsubmitted " + invalid);
            key(Qt::Key_A, Qt::ControlModifier);
            type(invalid);
            if (makeDriven && makeDriven->isVisible()) {
                QTest::mouseClick(shell.windowHandle(), Qt::LeftButton, Qt::NoModifier, makeDriven->mapTo(&shell, makeDriven->rect().center()));
                ++clicks;
            }
            input = shell.findChild<QLineEdit *>("sketchInput_0");
            check(input && QApplication::focusWidget() == input && !shell.sketchController->view().offerDriven && shell.design.serialize() == beforeInvalid && shell.designUndo.index() == invalidUndo, "pointer Make driven refuses current invalid text before Enter: " + invalid);
        }
        key(Qt::Key_A, Qt::ControlModifier);
        type("pending_diameter = 20");
        key(Qt::Key_Return);
        if (makeDriven && makeDriven->isVisible()) {
            QTest::mouseClick(shell.windowHandle(), Qt::LeftButton, Qt::NoModifier, makeDriven->mapTo(&shell, makeDriven->rect().center()));
            ++clicks;
        }
        check(shell.design.sketches.last().constraints.last().driven && shell.design.sketches.last().constraints.last().expression == "pending_diameter" && shell.designUndo.index() == invalidUndo + 1, "unchanged valid Make driven pointer conversion commits one reference Undo");
        visibleAction("design.undo");
        check(shell.design.serialize() == beforeInvalid, "reference conversion Undo restores exact pre-offer document");
        windowClick({35, 10});
        windowClick({36, -5});
        type("pending_diameter = 20");
        key(Qt::Key_Return);
        key(Qt::Key_A, Qt::ControlModifier);
        type("current_diameter = 12");
        if (makeDriven && makeDriven->isVisible()) {
            QTest::mouseClick(shell.windowHandle(), Qt::LeftButton, Qt::NoModifier, makeDriven->mapTo(&shell, makeDriven->rect().center()));
            ++clicks;
        }
        bool currentParameter = false;
        bool staleParameter = false;
        for (const auto &parameter : shell.design.parameters) {
            currentParameter |= parameter.name == "current_diameter" && parameter.expression == "12";
            staleParameter |= parameter.name == "pending_diameter";
        }
        check(shell.design.sketches.last().constraints.last().driven && shell.design.sketches.last().constraints.last().expression == "current_diameter" && currentParameter && !staleParameter && shell.designUndo.index() == invalidUndo + 1 && shell.design.sketches.last().entities.first().radius == 5, "changed valid Make driven pointer converts current text to reference without a driving commit or stale parameters");
        key(Qt::Key_Escape);
        budget("rejected dimension completion", 16, 0, 27, 213);
        if (qEnvironmentVariableIsSet("EVOLVER_SKETCH_USABILITY_CHILD")) {
            for (const auto &row : shell.historyRecords)
                log << row.request << ' ' << row.origin << ' ' << row.command << '\n';
            log << "RESULT " << (passed ? "PASS" : "FAIL") << '\n';
            return passed ? 0 : 1;
        }
        shell.applyDesignEdit(initial, "Sketch regression fixture after usability");
        shell.designUndo.clear();
    }
    auto rectangle = [&](const QString &width, const QString &height) {
        key(Qt::Key_R);
        click({0, 0});
        move({25, 15});
        key(Qt::Key_Tab);
        check(QApplication::focusWidget() == shell.findChild<QLineEdit *>("sketchInput_0"), "Tab focuses width");
        type(width);
        key(Qt::Key_Tab);
        check(QApplication::focusWidget() == shell.findChild<QLineEdit *>("sketchInput_1"), "Tab focuses height");
        type(height);
        key(Qt::Key_Return);
    };
    start();
    rectangle("40", "20");
    const Id rectangleId = shell.design.sketches.last().id;
    check(shell.design.sketches.last().entities.size() == 4, "rectangle has four lines");
    check(shell.sketchController->status().status == SketchStatus::FullyConstrained, "rectangle fully constrained");
    bool far = false;
    for (const auto &p : shell.design.sketches.last().points)
        far |= std::fabs(p.x - 40) <= 1e-12 && std::fabs(p.y - 20) <= 1e-12;
    check(far, "rectangle far corner 40,20 within 1e-12");
    budget("rectangle", 1, 1, 5, 4);
    check(Verify::captureWindow(&shell, out, "rectangle"), "full window rectangle capture");
    if (qEnvironmentVariableIsSet("EVOLVER_SKETCH_CHILD"))
        return passed ? 0 : 1;
    auto naturalCircle = [&] {
        start();
        key(Qt::Key_C);
        const QPoint centre = shell.viewport->sketchPixel({60, 10}).toPoint();
        const QPoint edge = shell.viewport->sketchPixel({65, 10}).toPoint();
        QTest::mouseClick(shell.windowHandle(), Qt::LeftButton, Qt::NoModifier, shell.viewport->mapTo(&shell, centre));
        ++clicks;
        move({65, 10});
        auto box = shell.findChild<QLineEdit *>("sketchInput_0");
        check(box != nullptr, "natural circle diameter value box visible");
        if (box) {
            const QRect rect(shell.viewport->mapFromGlobal(box->mapToGlobal(QPoint())), box->size());
            const auto &view = shell.sketchController->view();
            check(!view.pendingCurves.isEmpty(), "natural circle has pending curve");
            if (view.pendingCurves.isEmpty())
                return;
            if (!view.inputs.isEmpty()) {
                const auto anchor = shell.viewport->sketchPixel(view.inputs.first().anchor).toPoint();
                log << "natural circle projected anchor " << anchor.x() << ',' << anchor.y() << " box " << rect.x() << ',' << rect.y() << ',' << rect.width() << ',' << rect.height() << " pointer " << edge.x() << ',' << edge.y() << " curve radius " << (view.pendingCurves.isEmpty() ? -1 : view.pendingCurves.first().radius) << '\n';
            }
            const auto &curve = view.pendingCurves.first();
            const QPointF projectedCentre = shell.viewport->sketchPixel(curve.centre);
            const double radius = QLineF(projectedCentre, shell.viewport->sketchPixel(curve.centre + QPointF(curve.radius, 0))).length();
            const double rightGap = rect.left() - projectedCentre.x() - radius;
            const double aboveGap = projectedCentre.y() - radius - rect.bottom() - 1;
            log << "natural circle logical gaps right " << rightGap << " above " << aboveGap << " scale " << qEnvironmentVariable("QT_SCALE_FACTOR", "1") << '\n';
            // 18 +/- 1 logical px; the projection carries float noise (19.000017
            // measured at QT_SCALE_FACTOR 2), so the bounds allow 0.01 px.
            const auto inBand = [](double gap) { return gap >= 17 - 0.01 && gap <= 19 + 0.01; };
            check(!rect.contains(edge) && inBand(rightGap) && inBand(aboveGap) && shell.viewport->rect().contains(rect), "natural circle radius target clear with 18 logical pixel gaps");
        }
        QTest::mouseClick(shell.windowHandle(), Qt::LeftButton, Qt::NoModifier, shell.viewport->mapTo(&shell, edge));
        ++clicks;
        check(shell.design.sketches.last().entities.size() == 1 && shell.design.sketches.last().entities.first().kind == EntityKind::Circle, "natural window hit routing creates circle");
        check(Verify::captureWindow(&shell, out, "natural-circle"), "full window natural circle capture");
        budget("natural circle", 2, 1, 1);
    };
    if (qEnvironmentVariableIsSet("EVOLVER_SKETCH_CIRCLE_CHILD")) {
        naturalCircle();
        return passed ? 0 : 1;
    }

    // Other drawing fixtures use their own sketches so open lines cannot break the rectangle.
    start();
    auto after = shell.design;
    after.parameters.append({Authoring::newAuthorId(), "r_tank", "40", false});
    shell.applyDesignEdit(after, "Diameter parameter");
    key(Qt::Key_C);
    click({60, 10});
    const auto diameterBox = shell.findChild<QLineEdit *>("sketchInput_0");
    const auto radiusPixel = shell.viewport->sketchPixel({65, 10}).toPoint();
    if (diameterBox) {
        const QRect box(shell.viewport->mapFromGlobal(diameterBox->mapToGlobal(QPoint())), diameterBox->size());
        log << "circle radius click " << radiusPixel.x() << ',' << radiusPixel.y() << " diameter overlay " << box.x() << ',' << box.y() << ',' << box.width() << ',' << box.height() << " overlap " << box.contains(radiusPixel) << '\n';
    }
    click({65, 10});
    key(Qt::Key_D);
    click({65, 10});
    click({70, 20});
    key(Qt::Key_Tab);
    type("2*r_tank");
    key(Qt::Key_Return);
    bool diameter = false;
    for (const auto &c : shell.design.sketches.last().constraints)
        diameter |= c.kind == ConstraintKind::Diameter && c.expression == "2*r_tank";
    save("circle.evfd", shell.design.serialize());
    check(Verify::captureWindow(&shell, out, "circle"), "circle input capture");
    check(diameter && !shell.design.sketches.last().entities.isEmpty() && std::fabs(shell.design.sketches.last().entities.first().radius - 40) <= 1e-12, "circle diameter expression gives radius 40 within 1e-12");
    budget("circle diameter", 4, 0, 4, 8);
    naturalCircle();

    start(7);
    key(Qt::Key_L);
    click({-45, -15}, Qt::ShiftModifier);
    click({-30, -5}, Qt::ShiftModifier);
    key(Qt::Key_Escape);
    key(Qt::Key_L);
    click({-20, -15}, Qt::ShiftModifier);
    click({-13, 0}, Qt::ShiftModifier);
    key(Qt::Key_Escape);
    key(Qt::Key_Escape);
    click({-37.5, -10});
    click({-16.5, -7.5}, Qt::ShiftModifier);
    action("design.sketch_constraint_perpendicular");
    const auto &perp = shell.design.sketches.last();
    bool perpendicular = false;
    if (perp.entities.size() == 2) {
        const auto &a = perp.entities[0];
        const auto &b = perp.entities[1];
        const auto u = pointPosition(perp, a.b) - pointPosition(perp, a.a);
        const auto v = pointPosition(perp, b.b) - pointPosition(perp, b.a);
        log << "perpendicular dot " << QPointF::dotProduct(u, v) << '\n';
        perpendicular = std::fabs(QPointF::dotProduct(u, v)) < 1e-9;
    }
    check(perpendicular, "selected free lines perpendicular dot below 1e-9");
    budget("perpendicular", 7, 0, 5);

    start(8);
    QStringList profileErrors;
    const int profilesBefore = int(profiles(shell.design.sketches.last(), &profileErrors).size());
    const int undoBefore = shell.designUndo.count();
    key(Qt::Key_L);
    click({-30, -20});
    click({-10, -20});
    click({-10, 0});
    click({-30, 0});
    click({-30, -20});
    check(profiles(shell.design.sketches.last(), &profileErrors).size() == profilesBefore + 1 && profileErrors.isEmpty(), "four segment chain closes one additional profile");
    check(shell.designUndo.count() == undoBefore + 1, "multi segment chain is one Undo entry");
    budget("chain close", 5, 0, 1);
    const auto closed = shell.design.serialize();
    shell.designUndo.undo();
    check(shell.design.sketches.last().entities.isEmpty() && shell.sketchController->view().pendingLines.isEmpty(), "Undo resets controller and chain");
    shell.designUndo.redo();
    check(shell.design.serialize() == closed && shell.sketchController->view().pendingLines.isEmpty(), "Redo restores exact chain and resets controller");
    key(Qt::Key_L);
    const QPoint endpoint = shell.viewport->sketchPixel({-30, -20}).toPoint();
    const QPointF nearby = shell.viewport->sketchCoordinate(endpoint + QPoint(5, 0));
    move(nearby);
    check(shell.sketchController->view().snap.kind == SnapKind::Endpoint, "hover five logical pixels from endpoint snaps visibly");
    check(Verify::captureWindow(&shell, out, "snap-hover"), "full window snap hover capture");
    budget("snap visible", 0, 1, 1);

    start(10);
    // Turn off grid snapping so this checks the 2 degree inference itself.
    auto gridSnap = shell.findChild<QToolButton *>("sketchSnap_grid");
    if (auto scroll = shell.findChild<QScrollArea *>("sketchPaletteScroll")) {
        scroll->ensureWidgetVisible(gridSnap);
        QTest::qWait(50);
    }
    QTest::mouseClick(gridSnap, Qt::LeftButton);
    check(!gridSnap->isChecked(), "grid snapping disabled through scrolled palette");
    check(shell.viewport->hasFocus(), "palette snap click preserves sketch keyboard focus");
    ++clicks;
    key(Qt::Key_L);
    click({-20, -15});
    click(QPointF(-20, -15) + QPointF(20 * std::cos(2 * M_PI / 180), 20 * std::sin(2 * M_PI / 180)));
    bool horizontal = false;
    for (const auto &c : shell.design.sketches.last().constraints)
        horizontal |= c.kind == ConstraintKind::Horizontal;
    check(horizontal, "two degree line creates Horizontal constraint");
    budget("inference", 3, 0, 1);
    key(Qt::Key_Escape);
    const int entityCount = int(shell.design.sketches.last().entities.size());
    const int switchUndo = shell.designUndo.count();
    key(Qt::Key_L);
    click({-30, -25});
    mode->setCurrentIndex(0);
    QTest::qWait(50);
    check(!shell.sketchController && !shell.viewport->sketchController && shell.design.sketches.last().entities.size() == entityCount && shell.designUndo.count() == switchUndo && shell.ribbon->currentTab() != "SKETCH", "workspace switch cancels pending geometry without entity or Undo and clears both pointers and SKETCH tab");
    mode->setCurrentIndex(2);
    activate("after workspace switch back");
    budget("workspace switch mid draw", 1, 0, 2);

    shell.designSelection = rectangleId;
    shell.renderDesign();
    action("design.create_9");
    check(!shell.design.features.isEmpty() && shell.design.features.last().kind == FeatureKind::Extrude, "Extrude takes selected rectangle profile");
    if (shell.design.features.isEmpty())
        return 1;
    const Id referencedId = shell.design.features.last().id;
    const QString referencedName = shell.design.features.last().name;
    shell.editSketch(rectangleId);
    QTest::qWait(400);
    activate("after edit sketch");
    shell.viewport->zoomBy(3 / shell.viewport->sketchPixelsPerUnit());
    QTest::qWait(50);
    action("design.sketch_tool_select");
    click({20, 0});
    check(shell.sketchController->view().selection.entities.size() == 1, "rectangle line selected for delete");
    key(Qt::Key_Delete);
    check(shell.design.sketches.first().entities.size() == 3, "Delete removes one referenced rectangle line");
    if (shell.design.sketches.first().entities.size() != 3)
        return 1;
    shell.finishSketch();
    activate("after finish sketch");
    shell.showDesignPanel("Study");
    button("designStudy_generate");
    log << "broken profile diagnostic " << shell.studyStatus << " generated " << bool(shell.generatedStudy) << '\n';
    check(Verify::captureWindow(&shell, out, "broken-profile"), "broken profile capture");
    check(shell.generatedStudy && shell.generatedStudy->errors.join(';').contains(referencedName) && shell.generatedStudy->errors.join(';').contains("profile"), "Generate broken profile diagnostic names referenced feature");
    bool listed = false;
    for (QTreeWidgetItemIterator it(shell.browser->tree()); *it; ++it)
        listed |= (*it)->text(0) == referencedName;
    check(listed && shell.design.feature(referencedId), "Browser retains broken profile feature");
    shell.designUndo.undo();
    check(shell.design.sketches.first().entities.size() == 4, "Undo restores referenced rectangle");
    log << "runtime generation " << generation << " -> " << engine.stateGeneration
        << " revision " << revision << " -> " << engine.stateRevision
        << " same view " << (engine.stateValues["view_matrix"] == originalCamera) << '\n';
    for (auto i = historyStart; i < shell.historyRecords.size(); ++i) {
        const auto &row = shell.historyRecords.at(i);
        log << row.request << ' ' << row.origin << ' ' << row.command << ' ' << row.outcome << '\n';
    }
    check(engine.stateGeneration == generation && engine.stateRevision == revision && engine.stateValues["view_matrix"] == originalCamera, "sketch editing and local camera leave runtime unchanged");
    budget("delete referenced geometry", 4, 0, 1);

    // The original 1x1 extruded-drop numerical fixture is a separate real-input sketch.
    after = shell.design;
    after.features.clear();
    shell.applyDesignEdit(after, "Remove diagnostic extrusion fixture");
    start(10);
    rectangle("1", "1");
    const Id physicsId = shell.design.sketches.last().id;
    check(shell.design.sketches.last().entities.size() == 4, "real input creates original unit square physics fixture");
    shell.finishSketch();
    activate("after finish sketch");
    check(!shell.sketchController && !shell.viewport->sketchController, "Finish clears both controller pointers");
    check(shell.viewport->hud && shell.viewport->hud->isVisible(), "Finish restores HUD");
    shell.designSelection = physicsId;
    shell.renderDesign();
    action("design.create_9");
    const Id dropId = shell.design.features.last().id;
    after = shell.design;
    for (auto &f : after.features)
        if (f.id == dropId) {
            f.name = "Extruded drop";
            f.distance = "1";
            f.origin = {"-0.5", "-0.5", "2"};
        }
    Feature plate;
    plate.id = Authoring::newAuthorId();
    plate.name = "Plate";
    plate.kind = FeatureKind::Plate;
    plate.role = Role::Wall;
    plate.dims = {{"width", "6"}, {"depth", "6"}, {"thickness", "0.2"}};
    after.features.append(plate);
    after.angles = {{after.fluids[1].id, plate.id, "90"}};
    shell.applyDesignEdit(after, "Set drop placement fixture");
    shell.designSelection = dropId;
    shell.renderDesign();
    check(shell.runDesignAction("design.place"), "production Place on face starts");
    DesignPick moving;
    moving.hit = true;
    moving.feature = dropId;
    moving.face = 0;
    DesignPick target;
    target.hit = true;
    target.feature = plate.id;
    target.face = 1;
    shell.pickDesignFace(moving);
    shell.pickDesignFace(target);
    if (shell.commandDialog)
        shell.commandDialog->accept();
    QStringList errors;
    const auto solids = evaluate(shell.design, &errors);
    double volume = 0;
    double bottom = NAN;
    for (const auto &s : solids)
        if (s.feature == dropId) {
            volume = s.volume;
            bottom = s.faces[0].surface.point.z;
        }
    check(errors.isEmpty() && std::fabs(bottom) < 1e-12, "extruded liquid placed onto plate");
    QString why;
    check(shell.saveDesign(out.filePath("drop.evfd"), &why), "drop .evfd saved: " + why);
    shell.showDesignPanel("Study");
    button("designStudy_generate");
    check(shell.generatedStudy && shell.generatedStudy->errors.isEmpty(), "extruded drop production Generate: " + shell.studyStatus);
    if (!shell.generatedStudy || !shell.generatedStudy->errors.isEmpty())
        return 1;
    const auto study = *shell.generatedStudy;
    save("drop.fe", emitDatafile(study));
    button("designStudy_apply");
    check(wait([&] { return !shell.studyValidation; }) && settle(engine) && shell.loadedDesignHash == shell.design.sha256Hex(), "production Apply validates and reloads");
    check(shell.dispatch("conj_grad on", "Sketch verification") && settle(engine), "CG through shared dispatcher");
    button("designStudy_solve");
    check(settle(engine, 600000), "production Solve completes");
    const double targetVolume = volume / std::pow(study.scales.L0, 3);
    const double energy = number(engine.stateValues["total_energy"]);
    compare(energy + study.energyConstant, sphericalCap(targetVolume, 90).energy, 0.005, "extruded drop relaxes to spherical cap energy within 0.5 percent");
    save("drop-state.json", QJsonDocument(engine.stateValues).toJson());
    check(Verify::captureWindow(&shell, out, "relaxed-drop"), "full window relaxed drop capture");
    Engine probe(nullptr);
    probe.options = {"-p1", "-x"};
    probe.launch(engine.executablePath(), out.filePath("drop.fe"), engine.workingDirectory());
    check(settle(probe), "independent engine loads extruded source");
    check(probe.submit("conj_grad on; fluid_solve") && settle(probe, 600000), "independent extruded drop solve");
    compare(number(probe.stateValues["total_energy"]), energy, 1e-12, "independent engine agrees with production solve");
    save("independent-stdout.txt", probe.stdoutBytes);
    save("independent-stderr.txt", probe.stderrBytes);
    probe.stop();
    wait([&] { return probe.finished; });
    save("drop.cmd", "conj_grad on\nfluid_solve\nprintf \"FM5_ENERGY %.17g\\n\",total_energy\nq\nq\n");
    QProcess cli;
    cli.setWorkingDirectory(engine.workingDirectory());
    cli.start(QFileInfo(engine.executablePath()).dir().filePath("evolver.exe"), {"-p1", "-x", "-f", out.filePath("drop.cmd"), out.filePath("drop.fe")});
    check(wait([&] { return cli.state() == QProcess::NotRunning; }, 600000) && cli.exitCode() == 0, "fresh CLI replay completes");
    const auto stdoutBytes = cli.readAllStandardOutput();
    save("cli-stdout.txt", stdoutBytes);
    save("cli-stderr.txt", cli.readAllStandardError());
    const auto match = QRegularExpression("FM5_ENERGY ([-+0-9.eE]+)").match(QString::fromUtf8(stdoutBytes));
    compare(match.hasMatch() ? match.captured(1).toDouble() : NAN, energy, 1e-12, "CLI energy equals GUI engine");
    budget("physics drawing and study controls", 5, 1, 5, 2);

    QProcess child;
    auto environment = QProcessEnvironment::systemEnvironment();
    environment.insert("QT_SCALE_FACTOR", "2");
    environment.insert("EVOLVER_SKETCH_CHILD", "1");
    child.setProcessEnvironment(environment);
    child.setWorkingDirectory(QDir::currentPath());
    child.start(QCoreApplication::applicationFilePath(), {"--engine", engine.executablePath(), "--model", "fe/cube.fe", "--directory", ".", "--verify-sketch", out.filePath("scale-2"), "-qwindowgeometry", "1600x960+-4000+-4000"});
    const bool childDone = wait([&] { return child.state() == QProcess::NotRunning; }, 120000);
    if (!childDone) {
        child.kill();
        child.waitForFinished(5000);
    }
    save("scale-2-stdout.txt", child.readAllStandardOutput());
    save("scale-2-stderr.txt", child.readAllStandardError());
    check(childDone && child.exitStatus() == QProcess::NormalExit && child.exitCode() == 0, "rectangle at QT_SCALE_FACTOR 2");
    environment.remove("EVOLVER_SKETCH_CHILD");
    environment.insert("EVOLVER_SKETCH_CIRCLE_CHILD", "1");
    child.setProcessEnvironment(environment);
    child.start(QCoreApplication::applicationFilePath(), {"--engine", engine.executablePath(), "--model", "fe/cube.fe", "--directory", ".", "--verify-sketch", out.filePath("scale-2-circle"), "-qwindowgeometry", "1600x960+-4000+-4000"});
    const bool circleDone = wait([&] { return child.state() == QProcess::NotRunning; }, 120000);
    if (!circleDone) {
        child.kill();
        child.waitForFinished(5000);
    }
    save("scale-2-circle-stderr.txt", child.readAllStandardError());
    check(circleDone && child.exitStatus() == QProcess::NormalExit && child.exitCode() == 0, "natural circle gap and window hit routing at QT_SCALE_FACTOR 2");

    after = shell.design;
    after.features.clear();
    shell.applyDesignEdit(after, "Finish physics fixture before interaction gates");
    start(8);
    const Id dragId = shell.design.sketches.last().id;
    after = shell.design;
    auto &chain = after.sketches.last();
    for (int i = 0; i < 149; ++i) {
        chain.points.append({i + 1, -35 + i * 0.4, -20 + (i % 2) * 0.2});
        chain.entities.append({i, EntityKind::Line, i, i + 1});
        const auto distance = QLineF(pointPosition(chain, i), pointPosition(chain, i + 1)).length();
        if (i % 2 == 0)
            chain.constraints.append({i + 1, ConstraintKind::Distance, {i, i + 1}, QString::number(distance, 'g', 17), false, std::nullopt});
    }
    check(chain.points.size() == 150 && chain.entities.size() == 149, "constrained chain has 150 points and 300 coordinate unknowns");
    shell.applyDesignEdit(after, "150 point drag fixture");
    action("design.sketch_tool_select");
    const QPoint from = shell.viewport->sketchPixel(pointPosition(shell.design.sketches.last(), 149)).toPoint();
    const QPointF expectedDrag = shell.viewport->sketchCoordinate(from + QPoint(0, 20));
    const int dragUndo = shell.designUndo.count();
    QTest::mousePress(shell.viewport, Qt::LeftButton, Qt::NoModifier, from);
    ++clicks;
    for (int i = 1; i <= 5; ++i) {
        const bool deferredBefore = shell.viewport->property("sketchDragDeferred").toBool();
        const auto beforeMove = shell.design.serialize();
        QElapsedTimer timer;
        timer.start();
        QTest::mouseMove(shell.viewport, from + QPoint(0, i * 4));
        ++moves;
        const double elapsed = timer.nsecsElapsed() / 1e6;
        const double controllerMs = shell.viewport->property("sketchMoveMilliseconds").toDouble();
        log << "solveDrag move " << i << " controller milliseconds " << controllerMs << " event milliseconds " << elapsed << " deferred " << shell.viewport->property("sketchDragDeferred").toBool() << '\n';
        if (controllerMs > 8)
            check(shell.viewport->property("sketchDragDeferred").toBool(), "slow drag switches viewport to update on release");
        if (deferredBefore)
            check(shell.design.serialize() == beforeMove && controllerMs == 0, "deferred move leaves document unchanged until release");
    }
    QTest::mouseRelease(shell.viewport, Qt::LeftButton, Qt::NoModifier, from + QPoint(0, 20));
    log << "solveDrag release controller milliseconds " << shell.viewport->property("sketchMoveMilliseconds").toDouble() << '\n';
    ++clicks;
    check(shell.designUndo.count() == dragUndo + 1, "multi move drag is one Undo entry");
    const auto movedPoint = pointPosition(shell.design.sketches.last(), 149);
    log << "drag expected " << expectedDrag.x() << ',' << expectedDrag.y() << " actual " << movedPoint.x() << ',' << movedPoint.y() << '\n';
    check(QLineF(shell.viewport->sketchPixel(movedPoint), from + QPoint(0, 20)).length() < 1, "real drag moves free point 20 pixels");
    const auto dragged = shell.design.serialize();
    shell.designUndo.undo();
    shell.designUndo.redo();
    check(shell.design.serialize() == dragged && shell.sketchController->view().pendingLines.isEmpty(), "drag Undo Redo resets controller and restores exact sketch");
    budget("drag speed", 3, 5, 0);
    shell.finishSketch();
    shell.editSketch(dragId);
    QTest::qWait(400);
    activate("after edit sketch");
    shell.viewport->zoomBy(8 / shell.viewport->sketchPixelsPerUnit());
    const int separateUndo = shell.designUndo.count();
    key(Qt::Key_L);
    click({-40, 10});
    click({-30, 15});
    key(Qt::Key_Escape);
    shell.finishSketch();
    shell.editSketch(dragId);
    QTest::qWait(400);
    activate("after edit sketch");
    shell.viewport->zoomBy(8 / shell.viewport->sketchPixelsPerUnit());
    key(Qt::Key_L);
    click({-20, 15});
    click({-10, 20});
    key(Qt::Key_Escape);
    check(shell.designUndo.count() == separateUndo + 2, "separate edit session gestures never merge");
    budget("separate sessions", 4, 0, 4);
    start(10);
    const int invalidUndo = shell.designUndo.count();
    key(Qt::Key_R);
    click({0, 0});
    move({10, 10});
    key(Qt::Key_Tab);
    type("unknown_parameter+");
    key(Qt::Key_Tab);
    check(QApplication::focusWidget() == shell.findChild<QLineEdit *>("sketchInput_0"), "invalid Tab retains value box focus");
    key(Qt::Key_Return);
    check(shell.design.sketches.last().entities.isEmpty() && shell.designUndo.count() == invalidUndo, "invalid Enter creates no fallback geometry or Undo");
    key(Qt::Key_Tab);
    key(Qt::Key_Escape);
    check(QApplication::focusWidget() == shell.viewport, "value box Escape returns viewport focus");
    key(Qt::Key_Escape);
    check(shell.sketchController->view().pendingLines.isEmpty(), "Escape cancels pending rectangle");
    budget("invalid palette input", 1, 1, 7, 18);
    struct Flag {
        const char *name;
        bool Viewport::*value;
    };
    const Flag flags[] = {
        {"sketchShowGrid", &Viewport::sketchShowGrid},
        {"sketchShowProfile", &Viewport::sketchShowProfile},
        {"sketchShowPoints", &Viewport::sketchShowPoints},
        {"sketchShowDimensions", &Viewport::sketchShowDimensions},
        {"sketchShowConstraints", &Viewport::sketchShowConstraints},
    };
    for (const auto &flag : flags) {
        auto control = shell.findChild<QCheckBox *>(flag.name);
        const bool before = shell.viewport->*(flag.value);
        check(control && control->isVisible(), QString("visible display option ") + flag.name);
        if (control) {
            QTest::mouseClick(control, Qt::LeftButton, Qt::NoModifier, QPoint(10, control->height() / 2));
            ++clicks;
            check(shell.viewport->*(flag.value) != before, QString("display flag changes ") + flag.name);
            QTest::mouseClick(control, Qt::LeftButton, Qt::NoModifier, QPoint(10, control->height() / 2));
            ++clicks;
            check(shell.viewport->*(flag.value) == before, QString("display flag restored ") + flag.name);
        }
    }
    budget("display flags", 10, 0, 0);
    shell.viewport->setFocus();
    key(Qt::Key_L);
    click({-30, -20}, Qt::ShiftModifier);
    click({-10, -15}, Qt::ShiftModifier);
    key(Qt::Key_Escape);
    key(Qt::Key_L);
    click({-25, 5}, Qt::ShiftModifier);
    click({-15, 10}, Qt::ShiftModifier);
    key(Qt::Key_Escape);
    key(Qt::Key_Escape);
    click({-30, -20});
    click({-10, -15}, Qt::ShiftModifier);
    auto onCurve = shell.ribbon->button("design.sketch_constraint_on_curve");
    check(onCurve && onCurve->isEnabled() && onCurve->toolTip().contains("point and a curve"), "OnCurve stays available with guidance for two-point selection");
    click({-25, 5});
    click({-20, -17.5}, Qt::ShiftModifier);
    const auto onCurveSelection = shell.sketchController->view().selection;
    log << "OnCurve selection points " << onCurveSelection.points.size() << " curves " << onCurveSelection.entities.size() << " constraints " << onCurveSelection.constraints.size() << '\n';
    save("selection-tools.evfd", shell.design.serialize());
    check(onCurve && onCurve->isEnabled(), "OnCurve accepts point and curve selection");
    action("design.sketch_constraint_on_curve");
    bool pointOnCurve = false;
    for (const auto &c : shell.design.sketches.last().constraints)
        pointOnCurve |= c.kind == ConstraintKind::PointOnEntity;
    check(pointOnCurve, "OnCurve creates point on entity constraint");
    budget("OnCurve selection", 9, 0, 5);
    save("engine-stdout.txt", engine.stdoutBytes);
    save("engine-stderr.txt", engine.stderrBytes);
    log << "RESULT " << (passed ? "PASS" : "FAIL") << '\n';
    return passed ? 0 : 1;
}
