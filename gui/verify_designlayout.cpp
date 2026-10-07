#include "shell.h"
#include "engine.h"
#include "ribbon.h"
#include "verifycapture.h"
#include "fluid/browseroverlay.h"
#include "fluid/originplanes.h"
#include <QComboBox>
#include <QCoreApplication>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QProcess>
#include <QProcessEnvironment>
#include <QPushButton>
#include <QStyle>
#include <QStyleOptionViewItem>
#include <QTextStream>
#include <QToolBar>
#include <QToolButton>
#include <QTreeWidgetItemIterator>
#include <QWindow>
#include <QtTest/QTest>

int verifyDesignLayout(Shell &shell, Engine &engine, const QString &directory)
{
    QDir().mkpath(directory);
    QDir out(QFileInfo(directory).absoluteFilePath());
    QFile file(out.filePath("checks.txt"));
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text))
        return 2;
    QTextStream log(&file);
    log.setRealNumberPrecision(17);
    bool passed = true;
    auto check = [&](bool ok, const QString &name) {
        log << (ok ? "PASS " : "FAIL ") << name << '\n';
        log.flush();
        passed &= ok;
    };
    auto wait = [&](auto predicate, int limit = 30000) {
        QElapsedTimer clock;
        clock.start();
        while (!predicate() && clock.elapsed() < limit)
            QTest::qWait(20);
        return predicate();
    };
    auto settle = [&] {
        const bool ready = wait([&] { return engine.ready && !engine.busy() && engine.inputContext().isEmpty(); });
        QTest::qWait(150);
        return ready && engine.ready && !engine.busy();
    };
    check(settle(), "real engine ready");
    check(QGuiApplication::platformName() == "windows" && shell.isVisible() && shell.windowHandle()->isExposed() && shell.frameGeometry().right() < 0 && shell.frameGeometry().bottom() < 0, "real window exposed off desktop");
    check(shell.viewport->isValid(), "real graphics context");
    const QString renderer = shell.viewport->renderer.toLower();
    check(!renderer.isEmpty() && !renderer.contains("software") && !renderer.contains("llvmpipe") && !renderer.contains("gdi generic"), "real hardware OpenGL");
    log << "renderer " << shell.viewport->renderer << " GL " << shell.viewport->version << '\n';
    log << "scale " << qEnvironmentVariable("QT_SCALE_FACTOR", "1") << '\n';
    const auto history = shell.historyRecords.size();
    auto mode = shell.findChild<QComboBox *>("workspaceMode");
    check(mode != nullptr, "workspace switch exists");
    if (!mode)
        return 1;
    mode->setCurrentIndex(2);
    QTest::qWait(300);
    // Task 23a: the empty Untitled design shows the ground grid and origin axes.
    shell.viewport->update();
    QTest::qWait(100);
    log << "start-up design features " << shell.design.features.size() << " sketches " << shell.design.sketches.size() << " grid lines " << shell.viewport->designGridLines() << " grid step " << shell.viewport->designGridStep() << " grid half " << shell.viewport->designGridHalfSize() << '\n';
    check(shell.design.features.isEmpty() && shell.design.sketches.isEmpty(), "Design starts on an empty Untitled design");
    check(shell.viewport->designGridLines() > 0, "Design ground grid drawn by default");
    check(shell.viewport->designAxesDrawn(), "Design origin axes drawn");
    check(Verify::captureWindow(&shell, out, "origin-grid"), "full window capture origin grid");
    auto responsive = [&](const QString &name) {
        auto pages = shell.ribbon->findChild<QWidget *>("designRibbonPages");
        QVector<int> expandedWidths;
        QVector<int> collapsedWidths;
        QStringList names;
        for (auto group : shell.ribbon->findChildren<QWidget *>()) {
            if (!group->objectName().startsWith("ribbonGroup_DESIGN_"))
                continue;
            expandedWidths.append(group->sizeHint().width());
            const auto collapsed = group->parentWidget()->findChildren<QToolButton *>(QString(), Qt::FindDirectChildrenOnly);
            collapsedWidths.append(collapsed.isEmpty() ? 0 : collapsed.first()->sizeHint().width());
            names.append(group->objectName().mid(QString("ribbonGroup_DESIGN_").size()));
        }
        const auto collapsed = Ribbon::collapse(expandedWidths, collapsedWidths, pages->width());
        QStringList expected;
        for (int i = 0; i < collapsed.size(); ++i)
            if (collapsed[i])
                expected.append(names[i]);
        check(shell.ribbon->property("collapsedGroups").toStringList() == expected, "responsive right-to-left ribbon collapse " + name);
    };
    for (const QSize size : {QSize(1366, 768), QSize(1600, 960), QSize(1920, 1080)}) {
        const QSize minimum = shell.minimumSize();
        // Native off-desktop sizing may otherwise clamp to the monitor work area.
        shell.setMinimumSize(size);
        shell.resize(size);
        QTest::qWait(300);
        shell.resetLayout();
        QTest::qWait(300);
        const QString dimensions = QString("%1x%2").arg(size.width()).arg(size.height());
        check(wait([&] { return shell.size() == size; }, 2000), "exact logical client size " + dimensions);
        auto pages = shell.ribbon->findChild<QWidget *>("designRibbonPages");
        log << "sizes " << dimensions << " shell " << shell.width() << 'x' << shell.height() << " viewport " << shell.viewport->width() << 'x' << shell.viewport->height() << " ribbon " << shell.ribbon->width() << 'x' << shell.ribbon->height() << " pages " << pages->width() << 'x' << pages->height() << '\n';
        int expandedSum = 0;
        int collapsedSum = 0;
        for (auto group : shell.ribbon->findChildren<QWidget *>()) {
            if (!group->objectName().startsWith("ribbonGroup_DESIGN_"))
                continue;
            expandedSum += group->sizeHint().width();
            const auto collapsed = group->parentWidget()->findChildren<QToolButton *>(QString(), Qt::FindDirectChildrenOnly);
            if (!collapsed.isEmpty())
                collapsedSum += collapsed.first()->sizeHint().width();
            log << "group " << group->objectName() << " expandedHint " << group->sizeHint().width() << " expandedActual " << group->width() << " collapsedHint " << (collapsed.isEmpty() ? -1 : collapsed.first()->sizeHint().width()) << '\n';
        }
        log << "group width sums expanded " << expandedSum << " collapsed " << collapsedSum << " collapsedGroups " << shell.ribbon->property("collapsedGroups").toStringList().join(',') << '\n';
        if (size.width() >= 1600) {
            const auto share = Verify::viewportShare(&shell, shell.viewport);
            log << "viewport " << dimensions << " height " << share.height << " area " << share.area << '\n';
            check(share.height >= 0.75, "viewport height share " + dimensions);
            check(share.area >= 0.60, "viewport area share " + dimensions);
        }
        bool readable = true;
        bool described = true;
        bool captions = true;
        for (auto button : shell.ribbon->findChildren<QToolButton *>()) {
            if (!button->isVisible() || button->text().isEmpty())
                continue;
            log << "button " << button->text() << " style " << int(button->toolButtonStyle()) << " width " << button->width() << '\n';
            if (button->toolButtonStyle() == Qt::ToolButtonIconOnly && !button->icon().isNull()) {
                described &= !button->toolTip().isEmpty() && !button->accessibleName().isEmpty();
                continue;
            }
            const int required = button->fontMetrics().horizontalAdvance(button->text()) + 8;
            if (button->width() < required) {
                log << "narrow button " << button->text() << " width " << button->width() << " required " << required << '\n';
                readable = false;
            }
            if (button->objectName().startsWith("ribbonGroupLabel_")) {
                const int indicator = button->style()->pixelMetric(QStyle::PM_MenuButtonIndicator, nullptr, button);
                const bool fits = button->height() >= button->fontMetrics().height() && button->width() >= button->fontMetrics().horizontalAdvance(button->text()) + indicator && button->parentWidget()->rect().contains(button->geometry());
                log << "caption " << button->text() << " height " << button->height() << " font height " << button->fontMetrics().height() << " fits parent " << fits << '\n';
                captions &= fits;
            }
        }
        check(readable, "visible ribbon text fits " + dimensions);
        check(described, "icon-only ribbon actions have tooltip and accessible name " + dimensions);
        check(captions, "ribbon captions fit vertically and within group " + dimensions);
        responsive(dimensions);
        check(Verify::captureWindow(&shell, out, "layout-" + dimensions), "full window capture " + dimensions);
        shell.setMinimumSize(minimum);
    }
    shell.resize(1000, 768);
    QTest::qWait(300);
    shell.resetLayout();
    QTest::qWait(300);
    responsive("constrained width");
    check(!shell.ribbon->property("collapsedGroups").toStringList().isEmpty(), "ribbon groups collapsed at constrained width");
    check(Verify::captureWindow(&shell, out, "layout-constrained"), "full window capture constrained width");
    const QSize minimum = shell.minimumSize();
    shell.setMinimumSize(1920, 1080);
    shell.resize(1920, 1080);
    QTest::qWait(300);
    shell.resetLayout();
    QTest::qWait(300);
    check(shell.browser->mask() == QRegion(shell.browser->rowRegion() + QRegion(shell.browser->headerRect())), "browser mask equals row and header regions");
    auto tree = shell.browser->tree();
    QRect widest;
    bool rowLabels = true;
    for (QTreeWidgetItemIterator it(tree); *it; ++it) {
        const QModelIndex index = tree->indexFromItem(*it);
        const QRect cell = tree->visualRect(index);
        if (!cell.isValid() || !tree->viewport()->rect().intersects(cell))
            continue;
        const QRect backing = tree->backingRect(index);
        QStyleOptionViewItem option;
        option.initFrom(tree->viewport());
        option.rect = cell;
        option.font = tree->font();
        option.fontMetrics = tree->fontMetrics();
        option.text = index.data(Qt::DisplayRole).toString();
        option.features = QStyleOptionViewItem::HasDisplay;
        option.icon = qvariant_cast<QIcon>(index.data(Qt::DecorationRole));
        const int iconExtent = tree->style()->pixelMetric(QStyle::PM_SmallIconSize, nullptr, tree);
        option.decorationSize = tree->iconSize().isValid() ? tree->iconSize() : QSize(iconExtent, iconExtent);
        if (!option.icon.isNull())
            option.features |= QStyleOptionViewItem::HasDecoration;
        if (index.data(Qt::CheckStateRole).isValid())
            option.features |= QStyleOptionViewItem::HasCheckIndicator;
        const QRect text = tree->style()->subElementRect(QStyle::SE_ItemViewItemText, &option, tree);
        const QPoint baseline(text.left(), text.top() + (text.height() - option.fontMetrics.height()) / 2 + option.fontMetrics.ascent());
        const QRect glyphs = option.fontMetrics.tightBoundingRect(option.text).translated(baseline);
        const QRect mapped(tree->viewport()->mapToGlobal(glyphs.topLeft()) - shell.browser->mapToGlobal(QPoint()), glyphs.size());
        const bool contained = QRegion(mapped).subtracted(shell.browser->mask()).isEmpty();
        log << "browser label " << option.text << " glyph bounds " << mapped.x() << ',' << mapped.y() << ',' << mapped.width() << ',' << mapped.height() << " inside mask " << contained << '\n';
        rowLabels &= contained;
        if (backing.width() > widest.width())
            widest = QRect(tree->viewport()->mapTo(shell.browser, backing.topLeft()), backing.size());
    }
    check(rowLabels, "browser row labels fit inside painted mask");
    check(widest.isValid(), "visible browser row backing exists");
    const QPoint beyond(widest.right() + 40, widest.center().y());
    check(widest.isValid() && !shell.browser->mask().contains(beyond), "point 40 pixels right of widest row outside mask");
    const QPoint pixel = shell.viewport->mapFromGlobal(shell.browser->mapToGlobal(beyond));
    log << "browser global " << shell.browser->mapToGlobal(QPoint()).x() << ',' << shell.browser->mapToGlobal(QPoint()).y() << " viewport global " << shell.viewport->mapToGlobal(QPoint()).x() << ',' << shell.viewport->mapToGlobal(QPoint()).y() << " browser point " << beyond.x() << ',' << beyond.y() << " mapped point " << pixel.x() << ',' << pixel.y() << '\n';
    check(shell.viewport->rect().contains(pixel), "browser pass-through point inside viewport");
    const int picks = shell.viewport->property("designPickCount").toInt();
    QTest::mouseClick(shell.viewport, Qt::LeftButton, Qt::NoModifier, pixel);
    QTest::qWait(50);
    check(shell.viewport->property("designPickCount").toInt() == picks + 1, "browser pass-through click reaches Design picking");
    check(shell.runDesignAction("design.sketch_new"), "New sketch action");
    auto chooser = shell.findChild<QWidget *>("sketchPlaneChooser");
    auto plane = shell.findChild<QPushButton *>("sketchPlaneXY");
    check(chooser && chooser->isVisible() && plane && plane->isVisible(), "New sketch shows visible plane chooser");
    if (chooser && chooser->isVisible() && plane && plane->isVisible())
        QTest::mouseClick(plane, Qt::LeftButton);
    QTest::qWait(50);
    log << "tab after New sketch " << shell.ribbon->currentTab() << '\n';
    check(shell.ribbon->currentTab() == "SKETCH", "contextual SKETCH tab current");
    QTest::qWait(300);
    check(Verify::captureWindow(&shell, out, "sketch-tab"), "full window capture sketch tab");
    shell.setMinimumSize(minimum);
    check(shell.runDesignAction("design.sketch_finish"), "Finish sketch action");
    check(shell.ribbon->currentTab() == "DESIGN", "DESIGN tab current after Finish");
    // Task 23a: pick the sketch plane in the viewport.
    QToolButton *createSketch = nullptr;
    for (auto button : shell.ribbon->findChildren<QToolButton *>("ribbon_design_sketch_new"))
        if (button->isVisible())
            createSketch = button;
    check(createSketch != nullptr, "ribbon Create Sketch button visible");
    if (createSketch)
        QTest::mouseClick(createSketch, Qt::LeftButton);
    QTest::qWait(100);
    check(shell.viewport->designPlanePick && chooser && chooser->isVisible(), "Create Sketch shows the origin planes and the chooser");
    // Orbit while the planes show, so no origin plane is seen edge-on.
    shell.viewport->orbit(60, -80);
    QTest::qWait(100);
    check(shell.viewport->designPlanePick, "origin planes stay while orbiting");
    const double half = shell.viewport->designPlaneHalfSize();
    const QMatrix4x4 clip = shell.viewport->projectionMatrix() * shell.viewport->camera.modelView();
    QPoint xzPixel(-1, -1);
    for (const double u : {0.5, -0.5, 0.25, -0.25, 0.75, -0.75}) {
        for (const double w : {0.5, -0.5, 0.25, -0.25, 0.75, -0.75}) {
            const double point[3] = {u * half, 0, w * half};
            QPointF projected;
            if (xzPixel.x() >= 0 || !shell.viewport->projectPoint(point, &projected))
                continue;
            const QPoint candidate = projected.toPoint();
            if (shell.viewport->rect().adjusted(20, 20, -20, -20).contains(candidate) && Fluid::originPlaneAt(clip, shell.viewport->size(), candidate, half) == Fluid::OriginPlane::XZ)
                xzPixel = candidate;
        }
    }
    log << "plane half " << half << " XZ pixel " << xzPixel.x() << ',' << xzPixel.y() << '\n';
    check(xzPixel.x() >= 0, "a point inside the XZ square projects to an unoccluded pixel");
    // QWidget's unpressed move uses QCursor, which Windows clamps to the desktop.
    QTest::mouseMove(shell.windowHandle(), shell.viewport->mapTo(&shell, xzPixel));
    QTest::qWait(100);
    log << "hovered plane " << shell.viewport->designPlaneHover << '\n';
    check(shell.viewport->designPlaneHover == int(Fluid::OriginPlane::XZ), "hover highlights XZ");
    QTest::qWait(200);
    check(Verify::captureWindow(&shell, out, "plane-pick"), "full window capture plane pick");
    const auto sketchesBefore = shell.design.sketches.size();
    QTest::mouseClick(shell.viewport, Qt::LeftButton, Qt::NoModifier, xzPixel);
    QTest::qWait(100);
    const bool created = shell.design.sketches.size() == sketchesBefore + 1;
    check(created && shell.design.sketches.last().plane == Fluid::SketchPlane::XZ, "viewport click creates a sketch on XZ");
    check(shell.ribbon->currentTab() == "SKETCH", "SKETCH tab visible after the plane click");
    check(!shell.viewport->designPlanePick && chooser && !chooser->isVisible(), "plane click hides the planes and the chooser");
    check(shell.runDesignAction("design.sketch_finish"), "Finish the XZ sketch");
    const auto undoBefore = shell.designUndo.count();
    const auto sketchesBeforeEsc = shell.design.sketches.size();
    if (createSketch)
        QTest::mouseClick(createSketch, Qt::LeftButton);
    QTest::qWait(100);
    check(shell.viewport->designPlanePick, "Create Sketch again shows the planes");
    QTest::keyClick(shell.viewport, Qt::Key_Escape);
    QTest::qWait(100);
    check(!shell.viewport->designPlanePick && chooser && !chooser->isVisible(), "Esc hides the planes and the chooser");
    check(shell.design.sketches.size() == sketchesBeforeEsc && shell.designUndo.count() == undoBefore, "Esc adds no sketch and no Undo entry");
    check(shell.ribbon->currentTab() != "SKETCH", "no SKETCH tab after Esc");
    shell.ribbon->setCurrentTab("FLUID");
    shell.renderDesign();
    check(shell.ribbon->currentTab() == "FLUID", "ordinary render preserves selected noncontextual tab");
    shell.ribbon->setCurrentTab("DESIGN");
    auto workflow = shell.findChild<QToolBar *>("workflow");
    auto workspace = shell.findChild<QToolBar *>("workspace");
    auto host = shell.findChild<QToolBar *>("designRibbonHost");
    check(workflow && workspace && host, "workspace toolbars exist");
    mode->setCurrentIndex(0);
    QTest::qWait(50);
    check(workflow && workspace && host && workflow->isVisible() && workspace->isVisible() && !host->isVisible(), "Simulation shows workflow and workspace and hides Design ribbon");
    mode->setCurrentIndex(2);
    QTest::qWait(50);
    check(workflow && workspace && host && !workflow->isVisible() && !workspace->isVisible() && host->isVisible(), "Design hides workflow and workspace and shows Design ribbon");
    check(shell.historyRecords.size() == history, "no engine command from layout or Design");
    if (!qEnvironmentVariableIsSet("EVOLVER_LAYOUT_CHILD")) {
        for (const QString &scale : {QString("1.5"), QString("2")}) {
            QProcess child;
            auto environment = QProcessEnvironment::systemEnvironment();
            environment.insert("QT_SCALE_FACTOR", scale);
            environment.insert("EVOLVER_LAYOUT_CHILD", "1");
            child.setProcessEnvironment(environment);
            child.setWorkingDirectory(QDir::currentPath());
            child.start(QCoreApplication::applicationFilePath(), {"--engine", engine.executablePath(), "--model", "fe/cube.fe", "--directory", ".", "--verify-design-layout", out.filePath("scale-" + scale), "-qwindowgeometry", "1600x960+-4000+-4000"});
            const bool done = child.waitForStarted(10000) && child.waitForFinished(120000);
            if (!done) {
                child.kill();
                child.waitForFinished(5000);
            }
            check(done && child.exitStatus() == QProcess::NormalExit && child.exitCode() == 0, "Design layout at QT_SCALE_FACTOR " + scale);
        }
    }
    log << "RESULT " << (passed ? "PASS" : "FAIL") << '\n';
    return passed ? 0 : 1;
}
