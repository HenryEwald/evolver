#include "verify_workspacecommon.h"
#include "commandhistory.h"
#include "shell.h"
#include "engine.h"
#include "ribbon.h"
#include "verifycapture.h"
#include "theme.h"
#include "viewport.h"
#include "viewporthud.h"
#include "fluid/browseroverlay.h"
#include "fluid/originplanes.h"
#include "fluid/startcard.h"
#include <QApplication>
#include <QComboBox>
#include <QCoreApplication>
#include <QDockWidget>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QLineEdit>
#include <QLabel>
#include <QProcess>
#include <QProcessEnvironment>
#include <QPushButton>
#include <QScrollBar>
#include <QStyle>
#include <QStyleOptionViewItem>
#include <QTextStream>
#include <QToolBar>
#include <QToolButton>
#include <QTreeWidgetItemIterator>
#include <QWindow>
#include <QtTest/QTest>
#include <cmath>
#include <optional>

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
    auto mode = WorkspaceEvidence::selector(shell);
    check(mode != nullptr, "workspace switch exists");
    if (!mode)
        return 1;
    if (qEnvironmentVariableIsSet("EVOLVER_LAYOUT_SHRINK")) {
        // Session 11: qa-explore found the full Design HUD wider than a
        // 683x489 viewport (1024x640 at 150%) on the first Design visit.
        // As qa-explore does: shrink a large Explore window, then enter Design.
        shell.showNormal();
        shell.resize(683, 427);
        QTest::qWait(400);
        if (auto dark = shell.findChild<QAction *>("themeScheme1"))
            dark->trigger();
        QCoreApplication::processEvents();
        shell.viewport->setPresentation(ViewPresentation::studio());
        QCoreApplication::processEvents();
        mode->setCurrentIndex(2);
        QTest::qWait(500);
        auto hud = shell.viewportCentre->findChild<QWidget *>("viewportHud");
        const QRect area(QPoint(), shell.viewport->size());
        bool whole = hud && hud->isVisible() && area.contains(hud->geometry());
        int shown = 0;
        if (hud)
            for (auto button : hud->findChildren<QToolButton *>()) {
                if (!button->isVisible())
                    continue;
                ++shown;
                log << "HUD " << button->objectName() << " at " << button->x() << ',' << button->y() << ' ' << button->width() << 'x' << button->height() << '\n';
                whole &= hud->rect().contains(button->geometry());
            }
        log << "shrunk window " << shell.width() << 'x' << shell.height() << " viewport " << area.width() << 'x' << area.height()
            << " HUD " << (hud ? hud->x() : -1) << ',' << (hud ? hud->y() : -1) << ' ' << (hud ? hud->width() : -1) << 'x' << (hud ? hud->height() : -1) << '\n';
        check(shown > 0 && whole, "shrunk window: every Design HUD control lies inside the HUD and the viewport");
        check(Verify::captureWindow(&shell, out, "shrink"), "full window capture shrunk window");
        log << "RESULT " << (passed ? "PASS" : "FAIL") << '\n';
        return passed ? 0 : 1;
    }
    shell.viewport->setPresentation(ViewPresentation::legacy());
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
    auto browserEvidence = [&](const QString &name) {
        const QRect panel(shell.viewport->mapFromGlobal(shell.browser->mapToGlobal(shell.browser->panelRect().topLeft())), shell.browser->panelRect().size());
        auto count = shell.browser->findChild<QLabel *>("designTriangleCount");
        const QRect status = count ? QRect(shell.viewport->mapFromGlobal(count->mapToGlobal(QPoint())), count->size()) : QRect();
        log << "Browser " << name << " panel " << panel.x() << ',' << panel.y() << ',' << panel.width() << ',' << panel.height() << " count " << status.x() << ',' << status.y() << ',' << status.width() << ',' << status.height() << '\n';
        check(count && count->isVisible() && count->toolTip() == QString("%1 display triangles").arg(shell.viewport->designScene().triangles.size()) && panel.contains(status), "Browser displays complete current triangle count " + name);
        auto modeChip = shell.browser->findChild<QWidget *>("designModeChip");
        bool distinct = false;
        for (auto label : modeChip->findChildren<QLabel *>()) {
            if (label == count || !label->text().contains("Design view"))
                continue;
            const QRect camera(shell.viewport->mapFromGlobal(label->mapToGlobal(QPoint())), label->size());
            distinct = panel.contains(camera) && !camera.intersects(status);
        }
        check(distinct, "Browser camera and triangle facts fit without overlap " + name);
        check(shell.browser->mask() == QRegion(shell.browser->panelRect()), "Browser complete rectangular mask " + name);
        const QImage browserPixels = shell.browser->grab().toImage();
        const QRect bounds = shell.browser->panelRect();
        const QColor left = browserPixels.pixelColor(QPoint(2, 2) * browserPixels.devicePixelRatio());
        const QColor right = browserPixels.pixelColor(QPoint(bounds.right() - 2, bounds.bottom() - 2) * browserPixels.devicePixelRatio());
        check(left.alpha() >= 180 && left.alpha() < 255 && right == left, "Browser one translucent backing covers opposite corners " + name);
        check(count && count->width() >= count->fontMetrics().horizontalAdvance(count->text()), "Browser count text fits its widget " + name);
        check(Verify::captureWindow(&shell, out, "browser-" + name), "full window Browser capture " + name);
    };
    browserEvidence("empty");
    // The Design viewport clears to one dark colour in every theme; the guide
    // colours must read against it in System, Dark and Light.
    auto luminance = [](const QColor &c) {
        auto channel = [](double v) {
            return v <= 0.03928 ? v / 12.92 : std::pow((v + 0.055) / 1.055, 2.4);
        };
        return 0.2126 * channel(c.redF()) + 0.7152 * channel(c.greenF()) + 0.0722 * channel(c.blueF());
    };
    auto contrast = [&](const QColor &a, const QColor &b) {
        const double la = luminance(a);
        const double lb = luminance(b);
        return (qMax(la, lb) + 0.05) / (qMin(la, lb) + 0.05);
    };
    const Theme::Scheme previousScheme = Theme::current();
    for (const auto scheme : {std::optional<Theme::Scheme>(), std::optional<Theme::Scheme>(Theme::Scheme::Dark), std::optional<Theme::Scheme>(Theme::Scheme::Light)}) {
        Theme::setOverride(scheme);
        const QString name = !scheme ? "System" : *scheme == Theme::Scheme::Dark ? "Dark" : "Light";
        const auto colours = Viewport::designGuideColours();
        const QColor clear = QColor::fromRgbF(Viewport::designClear[0], Viewport::designClear[1], Viewport::designClear[2]);
        const double minor = contrast(colours.minor, clear);
        const double major = contrast(colours.major, clear);
        const double origin = contrast(colours.origin, clear);
        double axes = 1e9;
        for (const auto &axis : colours.axis)
            axes = qMin(axes, contrast(axis, clear));
        log << "guide contrast " << name << " minor " << minor << " major " << major << " axes " << axes << " origin " << origin << '\n';
        check(colours.background == clear, "guide background is the viewport clear colour " + name);
        check(minor > 1.1 && major > minor, "grid major lines contrast more than minor lines " + name);
        check(axes >= 3, "origin axes contrast at least 3:1 " + name);
        check(origin >= 4.5, "origin point contrast at least 4.5:1 " + name);
        bool planeLabels = true;
        for (const auto &planeColor : colours.plane)
            planeLabels &= contrast(planeColor, QColor(20, 26, 36)) >= 4.5;
        check(planeLabels, "all plane labels contrast at least 4.5:1 " + name);
    }
    // Keep the scheme the route started with.
    Theme::setOverride(previousScheme);
    auto responsive = [&](const QString &name) {
        auto pages = shell.ribbon->findChild<QWidget *>("designRibbonPages");
        QVector<int> expandedWidths;
        QVector<int> collapsedWidths;
        QVector<int> first;
        QStringList names;
        for (auto group : shell.ribbon->findChildren<QWidget *>()) {
            if (!group->objectName().startsWith("ribbonGroup_DESIGN_"))
                continue;
            // D-259: the CAD groups INSERT and SHAPE fold first (RibbonBar::relayout).
            const QString groupName = group->objectName().mid(QString("ribbonGroup_DESIGN_").size());
            if (groupName == "INSERT" || groupName == "SHAPE")
                first.append(int(expandedWidths.size()));
            expandedWidths.append(group->sizeHint().width());
            const auto collapsed = group->parentWidget()->findChildren<QToolButton *>(QString(), Qt::FindDirectChildrenOnly);
            collapsedWidths.append(collapsed.isEmpty() ? 0 : collapsed.first()->sizeHint().width());
            names.append(group->objectName().mid(QString("ribbonGroup_DESIGN_").size()));
        }
        const auto collapsed = Ribbon::collapse(expandedWidths, collapsedWidths, pages->width(), first);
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
                const int indicator = button->property("menuIndicatorWidth").toInt();
                const bool fits = indicator > 0 && button->height() >= button->fontMetrics().height() && button->width() >= button->fontMetrics().horizontalAdvance(button->text()) + indicator + 6 && button->parentWidget()->rect().contains(button->geometry());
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
    if (auto console = shell.findChild<QDockWidget *>("console")) {
        // QA-023: a 1366x768 screen at 150% gives 911x512 logical px, the
        // supported minimum (ledger decision 9). Showing the Console dock in
        // Design, as Window > Console or Ctrl+L does, must not grow the window.
        const QSize small(911, 512);
        const bool consoleHidden = !console->isVisible();
        shell.resize(small);
        wait([&] { return shell.size() == small; }, 2000);
        if (consoleHidden)
            console->toggleViewAction()->trigger();
        wait([&] { return console->isVisible(); }, 2000);
        QTest::qWait(80);
        shell.resize(small);
        wait([&] { return shell.size() == small; }, 1000);
        QCoreApplication::processEvents();
        log << "NOTE Design with Console at 911x512: window " << shell.width() << 'x' << shell.height()
            << ", minimum hint " << shell.minimumSizeHint().height() << ", central " << shell.centralWidget()->minimumSizeHint().height()
            << ", viewport minimum " << shell.viewport->minimumSizeHint().height() << '/' << shell.viewport->minimumHeight()
            << ", console dock " << console->height() << " (min " << console->minimumSizeHint().height() << ")\n";
        check(console->isVisible() && shell.width() <= small.width() && shell.height() <= small.height() && shell.minimumSizeHint().height() <= small.height(),
              "Design with the Console dock fits a 911x512 window");
        check(Verify::captureWindow(&shell, out, "layout-911x512-console"), "full window capture 911x512 with Console");
        {   // QA-024: in that short viewport no Design overlay may be squeezed
            // below its own minimum: the expanded Browser keeps its header and
            // at least one row, and the start card shows whole or not at all.
            auto tree = shell.browser->tree();
            const QRect header = shell.browser->headerRect();
            const bool browserWhole = shell.browser->collapsed() || (tree && tree->isVisible() && tree->geometry().top() >= header.bottom()
                && tree->geometry().bottom() < shell.browser->height() && tree->height() >= tree->sizeHintForRow(0));
            auto card = shell.viewportCentre->findChild<QWidget *>("designStartCard");
            const bool cardWhole = !card || !card->isVisible() || card->height() >= card->minimumSizeHint().height();
            log << "NOTE short Design viewport " << shell.viewportCentre->width() << 'x' << shell.viewportCentre->height()
                << ": Browser " << shell.browser->width() << 'x' << shell.browser->height() << " collapsed " << shell.browser->collapsed()
                << " header bottom " << header.bottom() << " tree " << (tree ? tree->geometry().top() : -1) << '+' << (tree ? tree->height() : -1)
                << "; start card " << (card && card->isVisible() ? QString("%1 (min %2)").arg(card->height()).arg(card->minimumSizeHint().height()) : QString("hidden"))
                << '\n';
            auto rectText = [](QWidget *w) { return w && w->isVisible() ? QString("%1,%2 %3x%4").arg(w->x()).arg(w->y()).arg(w->width()).arg(w->height()) : QString("hidden"); };
            log << "NOTE short Design overlays: hud " << rectText(shell.viewportCentre->findChild<QWidget *>("viewportHud"))
                << ", history " << rectText(shell.viewportCentre->findChild<QWidget *>("designHistory"))
                << ", browser " << rectText(shell.browser) << ", card " << rectText(card) << '\n';
            check(browserWhole, "short Design viewport: the Browser shows its header and whole rows, or folds");
            check(cardWhole, "short Design viewport: the start card shows at full height or hides");
            // QA-025: the folded Browser's expand button must draw its chevron.
            auto expand = shell.browser->findChild<QToolButton *>("browserCollapse");
            check(!shell.browser->collapsed() || (expand && expand->isVisible() && !expand->icon().isNull() && expand->toolTip() == "Expand Browser"),
                  "the folded Browser shows a visible Expand Browser button icon");
        }
        if (consoleHidden)
            console->toggleViewAction()->trigger();
        QTest::qWait(80);
        if (consoleHidden) {
            // QA-024: with the Console hidden again the room returns, so the
            // Browser folded for height unfolds and the start card comes back.
            auto card = shell.viewportCentre->findChild<QWidget *>("designStartCard");
            wait([&] { return !shell.browser->collapsed(); }, 2000);
            log << "NOTE after hiding the Console: centre " << shell.viewportCentre->width() << 'x' << shell.viewportCentre->height()
                << ", Browser collapsed " << shell.browser->collapsed() << ", start card " << (card && card->isVisible());
            auto rectOf = [](QWidget *w) { return w && w->isVisible() ? QString("%1,%2 %3x%4").arg(w->x()).arg(w->y()).arg(w->width()).arg(w->height()) : QString("hidden"); };
            if (auto start = dynamic_cast<StartCard *>(card))
                log << ", card dismissed " << start->dismissed() << " form " << start->formSizeHint(false).width() << 'x'
                    << start->formSizeHint(false).height() << " min " << start->formMinimumHeight(false) << " compact min "
                    << start->formMinimumHeight(true) << ", history " << rectOf(shell.viewportCentre->findChild<QWidget *>("designHistory"))
                    << ", hud " << rectOf(shell.viewportCentre->findChild<QWidget *>("viewportHud"))
                    << ", browser " << rectOf(shell.browser)
                    << ", content " << shell.designFacts().hasContent << " references " << shell.design.references.size()
                    << " sketching " << !shell.sketchEditing.isEmpty() << " chooser " << rectOf(shell.viewportCentre->findChild<QWidget *>("sketchPlaneChooser"))
                    << " dialog " << (shell.commandDialog && shell.commandDialog->isVisible());
            log << '\n';
            // QA-009: the card belongs to an empty design only; earlier steps of
            // this route may already have given the design content.
            const bool empty = !shell.designFacts().hasContent;
            check(!console->isVisible() && !shell.browser->collapsed() && card
                      && (empty ? card->isVisible() && card->height() >= card->minimumSizeHint().height() : !card->isVisible()),
                  "with room again the Browser unfolds and the start card shows");
        }
    }
    const QSize minimum = shell.minimumSize();
    shell.setMinimumSize(1920, 1080);
    shell.resize(1920, 1080);
    QTest::qWait(300);
    shell.resetLayout();
    QTest::qWait(300);
    check(shell.browser->mask() == QRegion(shell.browser->panelRect()), "browser mask equals complete panel rectangle");
    auto tree = shell.browser->tree();
    QRect widest;
    bool rowLabels = true;
    for (QTreeWidgetItemIterator it(tree); *it; ++it) {
        const QModelIndex index = tree->indexFromItem(*it);
        const QRect cell = tree->visualRect(index);
        if (!cell.isValid() || !tree->viewport()->rect().intersects(cell))
            continue;
        const QRect backing = tree->contentRect(index);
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
    auto collapseBrowser = shell.browser->findChild<QToolButton *>("browserCollapse");
    const int expandedHeight = shell.browser->panelRect().height();
    check(collapseBrowser != nullptr, "Browser collapse control exists");
    if (collapseBrowser)
        QTest::mouseClick(collapseBrowser, Qt::LeftButton);
    QTest::qWait(50);
    check(shell.browser->collapsed() && shell.browser->panelRect().height() < expandedHeight && shell.browser->mask() == QRegion(shell.browser->panelRect()), "Browser collapse shrinks rectangular header backing");
    browserEvidence("collapsed");
    if (collapseBrowser)
        QTest::mouseClick(collapseBrowser, Qt::LeftButton);
    QTest::qWait(50);
    check(!shell.browser->collapsed() && shell.browser->panelRect().height() == expandedHeight, "Browser expansion restores panel bounds");
    const QPoint beyond(shell.browser->panelRect().right() + 40, shell.browser->headerRect().bottom() + 20);
    check(!shell.browser->mask().contains(beyond), "point 40 pixels right of panel outside mask");
    const QPoint pixel = shell.viewport->mapFromGlobal(shell.browser->mapToGlobal(beyond));
    check(shell.viewport->rect().contains(pixel), "browser pass-through point inside viewport");
    const int picks = shell.viewport->property("designPickCount").toInt();
    QTest::mouseClick(shell.windowHandle(), Qt::LeftButton, Qt::NoModifier, shell.viewport->mapTo(&shell, pixel));
    QTest::qWait(50);
    check(shell.viewport->property("designPickCount").toInt() == picks + 1, "outside-panel window click reaches Design picking");
    const QPoint inside = shell.browser->mapTo(&shell, QPoint(shell.browser->panelRect().right() - 2, shell.browser->headerRect().bottom() + 2));
    const int insidePicks = shell.viewport->property("designPickCount").toInt();
    QTest::mouseClick(shell.windowHandle(), Qt::LeftButton, Qt::NoModifier, inside);
    QTest::qWait(50);
    check(shell.viewport->property("designPickCount").toInt() == insidePicks, "inside-panel window click belongs to Browser");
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
    auto arrowEvidence = [&](const QString &name) {
        const QImage image = shell.viewport->grabFramebuffer();
        const double ratio = double(image.width()) / shell.viewport->width();
        const double origin[3] = {0, 0, 0};
        QPointF centre;
        shell.viewport->projectPoint(origin, &centre);
        for (int axis = 0; axis < 3; ++axis) {
            double end[3] = {0, 0, 0};
            end[axis] = shell.viewport->designPositiveAxisLength();
            QPointF positive;
            const bool projected = shell.viewport->projectPoint(end, &positive);
            const auto arrow = shell.viewport->designOriginArrow(axis);
            const QString axisName = QString("+%1 ").arg(QChar('X' + axis)) + name;
            check(projected && arrow.size() == 3 && QLineF(arrow.first(), positive).length() < 0.01 && QLineF(centre, positive).length() > QLineF(centre, (arrow[1] + arrow[2]) / 2).length(), "positive world-axis arrow direction " + axisName);
            if (arrow.size() != 3)
                continue;
            const QPointF sample = (arrow[0] + arrow[1] + arrow[2]) / 3;
            const QPoint device = (sample * ratio).toPoint();
            const QColor expected = Viewport::designGuideColours().axis[axis];
            const QColor actual = image.rect().contains(device) ? image.pixelColor(device) : QColor();
            const int difference = qAbs(actual.red() - expected.red()) + qAbs(actual.green() - expected.green()) + qAbs(actual.blue() - expected.blue());
            log << "arrow " << axisName << " tip " << positive.x() << ',' << positive.y() << " base width " << QLineF(arrow[1], arrow[2]).length() << " pixel difference " << difference << '\n';
            check(image.rect().contains(device) && difference < 30 && qAbs(QLineF(arrow[1], arrow[2]).length() - 9) < 0.01, "positive arrowhead pixels and logical size " + axisName);
        }
        check(image.save(out.filePath("axes-" + name + "-framebuffer.png")), "framebuffer positive axes capture " + name);
        check(Verify::captureWindow(&shell, out, "axes-" + name), "full window positive axes capture " + name);
    };
    arrowEvidence("orbit");
    shell.viewport->zoomBy(1.25);
    QTest::qWait(100);
    arrowEvidence("zoom");
    for (const auto scheme : {std::optional<Theme::Scheme>(), std::optional<Theme::Scheme>(Theme::Scheme::Dark), std::optional<Theme::Scheme>(Theme::Scheme::Light)}) {
        const QString themeName = !scheme ? "System" : *scheme == Theme::Scheme::Dark ? "Dark" : "Light";
        Theme::setOverride(scheme);
        QTest::qWait(100);
        const QImage pixels = shell.viewport->grabFramebuffer();
        QVector<QColor> samples;
        const double halfSize = shell.viewport->designPlaneHalfSize();
        const auto matrix = shell.viewport->projectionMatrix() * shell.viewport->camera.modelView();
        for (int planeIndex = 0; planeIndex < 3; ++planeIndex) {
            QPoint found(-1, -1);
            for (const double u : {-0.65, -0.4, 0.4, 0.65}) {
                for (const double v : {-0.65, -0.4, 0.4, 0.65}) {
                    double xyz[3] = {0, 0, 0};
                    xyz[planeIndex == 2 ? 1 : 0] = u * halfSize;
                    xyz[planeIndex == 0 ? 1 : 2] = v * halfSize;
                    QPointF point;
                    if (!shell.viewport->projectPoint(xyz, &point))
                        continue;
                    const QPoint candidate = point.toPoint();
                    if (shell.viewport->rect().adjusted(30, 30, -30, -30).contains(candidate) && Fluid::originPlaneAt(matrix, shell.viewport->size(), candidate, halfSize) == Fluid::OriginPlane(planeIndex))
                        found = candidate;
                }
            }
            check(found.x() >= 0, QString("unoccluded plane interior %1 theme %2").arg(planeIndex).arg(themeName));
            const QPoint device = (QPointF(found) * (double(pixels.width()) / shell.viewport->width())).toPoint();
            const QColor sample = pixels.rect().contains(device) ? pixels.pixelColor(device) : QColor();
            samples.append(sample);
            log << "plane " << planeIndex << " theme " << themeName << " interior " << found.x() << ',' << found.y() << " pixel " << sample.name() << '\n';
        }
        const auto distance = [](QColor a, QColor b) {
            return qAbs(a.red() - b.red()) + qAbs(a.green() - b.green()) + qAbs(a.blue() - b.blue());
        };
        check(distance(samples[0], samples[1]) >= 12 && distance(samples[0], samples[2]) >= 12 && distance(samples[1], samples[2]) >= 12, QString("three distinct rendered plane colors theme %1").arg(themeName));
        check(pixels.save(out.filePath("planes-theme-" + themeName + "-framebuffer.png")), "framebuffer plane colors capture " + themeName);
        check(Verify::captureWindow(&shell, out, "planes-theme-" + themeName), "full window plane colors capture");
    }
    Theme::setOverride(previousScheme);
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
    const QImage beforeHover = shell.viewport->grabFramebuffer();
    // QWidget's unpressed move uses QCursor, which Windows clamps to the desktop.
    QTest::mouseMove(shell.windowHandle(), shell.viewport->mapTo(&shell, xzPixel));
    QTest::qWait(100);
    log << "hovered plane " << shell.viewport->designPlaneHover << '\n';
    check(shell.viewport->designPlaneHover == int(Fluid::OriginPlane::XZ), "hover highlights XZ");
    const QImage hoveredPixels = shell.viewport->grabFramebuffer();
    const QPoint hoverDevice = (QPointF(xzPixel) * (double(hoveredPixels.width()) / shell.viewport->width())).toPoint();
    const QColor beforeColor = beforeHover.pixelColor(hoverDevice);
    const QColor hoverColor = hoveredPixels.pixelColor(hoverDevice);
    const int hoverDifference = qAbs(beforeColor.red() - hoverColor.red()) + qAbs(beforeColor.green() - hoverColor.green()) + qAbs(beforeColor.blue() - hoverColor.blue());
    log << "plane hover pixel before " << beforeColor.name() << " after " << hoverColor.name() << " difference " << hoverDifference << '\n';
    check(hoverDifference >= 15, "hover visibly brightens the rendered XZ plane");
    check(hoveredPixels.save(out.filePath("plane-hover-framebuffer.png")), "framebuffer plane hover capture");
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
    auto createBox = shell.ribbon->button("design.create_0");
    check(createBox && createBox->isVisible(), "production Box control visible");
    if (createBox)
        QTest::mouseClick(createBox, Qt::LeftButton);
    if (shell.commandDialog)
        shell.commandDialog->accept();
    QTest::qWait(150);
    check(!shell.design.features.isEmpty() && !shell.viewport->designScene().triangles.isEmpty(), "nonempty Design has feature geometry");
    browserEvidence("nonempty");
    // The tree may open with its branches folded; start from all branches
    // expanded so the clicks below fold, then unfold, every component
    // (QTreeView::expandAll emits no itemExpanded, so the Browser would not
    // relayout; expand each top-level branch as a click does.)
    for (int i = 0; i < tree->topLevelItemCount(); ++i)
        if (tree->topLevelItem(i)->childCount())
            tree->topLevelItem(i)->setExpanded(true);
    QTest::qWait(150);
    const int fullPanelHeight = shell.browser->panelRect().height();
    auto toggleBranches = [&] {
        for (int i = tree->topLevelItemCount() - 1; i >= 0; --i) {
            auto item = tree->topLevelItem(i);
            if (!item->childCount())
                continue;
            const QRect row = tree->visualItemRect(item);
            QTest::mouseClick(tree->viewport(), Qt::LeftButton, Qt::NoModifier, QPoint(row.left() - tree->indentation() / 2, row.center().y()));
            QTest::qWait(50);
        }
    };
    toggleBranches();
    log << "NOTE Browser panel height full " << fullPanelHeight << " collapsed " << shell.browser->panelRect().height()
        << " top-level " << tree->topLevelItemCount() << " expanded " << [&] { int n = 0; for (int i = 0; i < tree->topLevelItemCount(); ++i) n += tree->topLevelItem(i)->isExpanded(); return n; }() << '\n';
    check(shell.browser->panelRect().height() < fullPanelHeight, "collapsed tree components shrink Browser bounds");
    toggleBranches();
    check(shell.browser->panelRect().height() >= fullPanelHeight, "expanded tree components restore Browser bounds");
    tree->setMaximumHeight(80);
    QTest::qWait(100);
    check(tree->verticalScrollBar()->maximum() > 0, "resized Browser tree exposes real scrolling");
    QTest::keyClick(tree->verticalScrollBar(), Qt::Key_End);
    QTest::qWait(50);
    check(tree->verticalScrollBar()->value() == tree->verticalScrollBar()->maximum() && tree->verticalScrollBar()->value() > 0, "Browser scrollbar input scrolls displayed contents");
    browserEvidence("tree-scrolled");
    tree->setMaximumHeight(QWIDGETSIZE_MAX);
    QTest::qWait(50);
    browserEvidence("tree-restored");

    const auto undoBefore = shell.designUndo.count();
    const auto sketchesBeforeEsc = shell.design.sketches.size();
    if (createSketch)
        QTest::mouseClick(createSketch, Qt::LeftButton);
    QTest::qWait(100);
    check(shell.viewport->designPlanePick, "Create Sketch again shows the planes");
    // A real Esc goes to whatever has focus after the ribbon click.
    auto pressEscape = [&](const QString &where) {
        QWidget *focused = QApplication::focusWidget();
        log << "Esc " << where << " focus " << (focused ? focused->metaObject()->className() : "none") << ' ' << (focused ? focused->objectName() : QString()) << " viewport focused " << (focused == shell.viewport) << '\n';
        QTest::keyClick(focused ? focused : static_cast<QWidget *>(&shell), Qt::Key_Escape);
        QTest::qWait(100);
        check(!shell.viewport->designPlanePick && chooser && !chooser->isVisible(), "Esc " + where + " hides the planes and the chooser");
        check(shell.design.sketches.size() == sketchesBeforeEsc && shell.designUndo.count() == undoBefore, "Esc " + where + " adds no sketch and no Undo entry");
        check(shell.ribbon->currentTab() != "SKETCH", "no SKETCH tab after Esc " + where);
    };
    pressEscape("after the ribbon click");
    if (createSketch)
        QTest::mouseClick(createSketch, Qt::LeftButton);
    QTest::qWait(100);
    auto offsetField = chooser ? chooser->findChild<QWidget *>("sketchPlaneOffset") : nullptr;
    check(shell.viewport->designPlanePick && offsetField, "Create Sketch a third time shows the planes");
    if (offsetField) {
        QTest::mouseClick(offsetField, Qt::LeftButton);
        QTest::keyClicks(offsetField, "1");
        QTest::qWait(50);
    }
    check(offsetField && QApplication::focusWidget() == offsetField, "offset field has focus after typing");
    pressEscape("from the offset field");
    if (auto field = qobject_cast<QLineEdit *>(offsetField))
        field->setText("0");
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
        // 1024x640 at 150%: below the 900x500 minimum, but a charter size.
        QProcess child;
        auto environment = QProcessEnvironment::systemEnvironment();
        environment.insert("QT_SCALE_FACTOR", "1.5");
        environment.insert("EVOLVER_LAYOUT_CHILD", "1");
        environment.insert("EVOLVER_LAYOUT_SHRINK", "1");
        child.setProcessEnvironment(environment);
        child.setWorkingDirectory(QDir::currentPath());
        child.start(QCoreApplication::applicationFilePath(), {"--engine", engine.executablePath(), "--model", "fe/cube.fe", "--directory", ".", "--verify-design-layout", out.filePath("shrink"), "-qwindowgeometry", "1600x960+-4000+-4000"});
        const bool done = child.waitForStarted(10000) && child.waitForFinished(120000);
        if (!done) {
            child.kill();
            child.waitForFinished(5000);
        }
        check(done && child.exitStatus() == QProcess::NormalExit && child.exitCode() == 0, "Design layout after shrinking to 683x427 at QT_SCALE_FACTOR 1.5");
    }
    log << "RESULT " << (passed ? "PASS" : "FAIL") << '\n';
    return passed ? 0 : 1;
}
