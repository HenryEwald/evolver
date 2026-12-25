// Workspace redesign (D-244) stage 6: the visual, keyboard and display-scale
// pass, in the real window against the real engine.
//
// One run checks one display scale (Qt's device pixel ratio, set for a run
// by QT_SCALE_FACTOR). The parent run, at the window's own scale, starts a
// child run of this route at 125%, 150% and 200% and copies each child's
// checks into its own checks.txt with the scale in front.
//
// Every run, in a dark and a light scheme, at a desktop size and at the
// laptop size of its scale (1280x720 at 100%, 1280x720 at 125% = 1024x576,
// 1366x768 at 150% = 911x512, 1920x1080 at 200% = 960x540 logical px):
//   - records the logical window size, scheme, workspace, keyboard focus,
//     the permanent targets' window coordinates and any clipped control;
//   - proves each permanent target whole and one click away: the workspace
//     buttons, Evolve's four primary panels and its Console/History
//     selectors, every Design task and Apply, and the Editor's six groups;
//   - opens History with one click after the drawer is collapsed and
//     checks that Ctrl+L puts the caret in the command input.
// Then: icon sizes and distinct panel icons; tooltips and accessible names
// on icon-only controls; visible keyboard focus; Tab, arrow, Enter and
// Escape on each selector; forms at 300 and 340 px panel widths; the
// wrapped Design task row under large text; an old saved layout with a
// detached panel placed off the screen; and announcements of the selected
// task, the active document and an Apply outcome.
#include "announce.h"
#include "commandhistory.h"
#include "engine.h"
#include "responsive.h"
#include "ribbon.h"
#include "shell.h"
#include "verify_workspacecommon.h"
#include "verifycapture.h"
#include "viewport.h"
#include "viewporthud.h"
#include "workspacechrome.h"
#include "fluid/fluiddesign.h"
#include "ide/editorworkspace.h"
#include <QAbstractButton>
#include <QAccessible>
#include <QWindow>
#include <QMoveEvent>
#include <QApplication>
#include <QDir>
#include <QDockWidget>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QFormLayout>
#include <QHash>
#include <QSet>
#include <QTimer>
#include <QLineEdit>
#include <QMenu>
#include <QProcess>
#include <QPushButton>
#include <QScreen>
#include <QScrollArea>
#include <QScrollBar>
#include <QTabBar>
#include <QTextStream>
#include <QStatusBar>
#include <QToolBar>
#include <QToolButton>
#include <QTreeView>
#include <QtTest/QTest>

namespace {
QString rectText(const QRect &r) { return QString("%1,%2 %3x%4").arg(r.x()).arg(r.y()).arg(r.width()).arg(r.height()); }
QString scaleText(double scale) { return QString::number(qRound(scale * 100)) + "%"; }

// The logical size of the laptop screen this route checks at each scale.
QSize laptopSize(double scale)
{
    if (scale >= 1.9) return {960, 540};     // 1920x1080 at 200%
    if (scale >= 1.4) return {911, 512};     // 1366x768 at 150% (QA-023)
    if (scale >= 1.2) return {1024, 576};    // 1280x720 at 125%
    return {1280, 720};                      // 1280x720 at 100%
}

Fluid::FluidDesign visualDrop()
{
    using namespace Fluid;
    auto d = FluidDesign::empty();
    d.name = "Visual drop";
    d.units.system = "si";
    d.gravity.bond.clear();
    d.gravity.enabled = false;
    d.mesh.targetLength = "0.25";
    Feature drop;
    drop.id = Authoring::newAuthorId();
    drop.name = "Drop";
    drop.fluid = d.fluids[1].id;
    drop.dims = {{"width", "1"}, {"depth", "1"}, {"height", "1"}};
    d.features = {drop};
    return d;
}

// The control as the user's eye and pointer meet it: shown, in the window,
// not covered by its parents' edges.
// Records the positions a widget is moved to.
class MoveLog : public QObject {
public:
    QList<QPoint> positions;
protected:
    bool eventFilter(QObject *, QEvent *event) override
    {
        if (event->type() == QEvent::Move)
            positions << static_cast<QMoveEvent *>(event)->pos();
        return false;
    }
};

bool whole(const QWidget *w, const QWidget *window)
{
    if (!w || !w->isVisible() || w->width() <= 0 || w->height() <= 0)
        return false;
    const QRect inWindow(w->mapTo(window, QPoint()), w->size());
    return window->rect().contains(inWindow) && w->visibleRegion().boundingRect() == w->rect();
}
}

int verifyWorkspaceVisual(Shell &shell, Engine &engine, const QString &directory)
{
    QDir().mkpath(directory);
    const QDir out(QFileInfo(directory).absoluteFilePath());
    QFile checks(out.filePath("checks.txt"));
    if (!checks.open(QIODevice::WriteOnly | QIODevice::Text))
        return 2;
    QTextStream log(&checks);
    bool passed = true;
    auto check = [&](bool ok, const QString &name) {
        log << (ok ? "PASS " : "FAIL ") << name << '\n';
        log.flush();
        passed &= ok;
    };
    auto wait = [&](auto condition, int limit = 30000) {
        QElapsedTimer t;
        t.start();
        while (!condition() && t.elapsed() < limit)
            QTest::qWait(20);
        return condition();
    };
    auto settled = [&] { return engine.ready && !engine.busy() && engine.inputContext().isEmpty() && engine.haveState; };
    const bool child = qEnvironmentVariableIsSet("EVOLVER_VISUAL_CHILD");
    auto *chrome = shell.workspaceChrome;
    auto dockNamed = [&](const QString &name) { return shell.findChild<QDockWidget *>(name, Qt::FindDirectChildrenOnly); };
    auto bar = [&](int i) { return WorkspaceEvidence::barButton(shell, i); };
    auto choose = [&](int i) {
        auto b = bar(i);
        if (!b || !b->isVisible())
            return false;
        QTest::mouseClick(b, Qt::LeftButton);
        return WorkspaceEvidence::settle(shell, i);
    };
    auto click = [&](QAbstractButton *b) {
        if (!b || !b->isVisible() || !b->isEnabled())
            return false;
        QTest::mouseClick(b, Qt::LeftButton);
        QTest::qWait(120);
        return true;
    };
    auto scheme = [&](int i) {
        if (auto a = shell.findChild<QAction *>("themeScheme" + QString::number(i)))
            a->trigger();
        QTest::qWait(150);
    };
    auto resizeTo = [&](QSize size) {
        shell.showNormal();
        shell.resize(size);
        QTest::qWait(350);
        QCoreApplication::processEvents();
    };

    check(wait(settled), "real engine ready with fe/cube.fe");
    // Design builds its ribbon the first time it is shown.
    if (chrome && !shell.ribbon) {
        choose(2);
        choose(0);
    }
    if (!chrome || !shell.ribbon) {
        check(false, "this build has the D-244 workspace chrome");
        return 1;
    }
    const double scale = shell.devicePixelRatioF();
    const QString at = scaleText(scale);
    const QRect screen = shell.screen()->availableGeometry();
    {
        log << "MEASURED scale " << at << " (device pixel ratio " << scale << ", QT_SCALE_FACTOR "
            << qEnvironmentVariable("QT_SCALE_FACTOR", "unset") << ") screen " << rectText(screen) << " logical px, platform "
            << QGuiApplication::platformName() << '\n';
    }
    const QSize desktop = QSize(1600, 960).boundedTo(screen.size());
    const QSize laptop = laptopSize(scale).boundedTo(screen.size());
    const QString cube = QFileInfo(shell.loadedModelPath).fileName();
    check(cube == "cube.fe", at + ": the live model is cube.fe");

    // As in workspace-navigation, exercise the optional Window > Panel rail
    // in its enabled state. The default layout may leave it hidden.
    chrome->setRailEnabled(true);
    // ---- Permanent targets at each scheme and size ----------------------
    const QStringList schemes{"System", "Dark", "Light"};
    for (const int schemeIndex : {1, 2}) {
        scheme(schemeIndex);
        for (const QSize &size : {desktop, laptop}) {
            resizeTo(size);
            const QString where = QString("%1 %2 %3x%4").arg(at, schemes[schemeIndex]).arg(size.width()).arg(size.height());
            log << "MEASURED " << where << ": window " << shell.width() << 'x' << shell.height() << " logical, "
                << shell.width() * scale << 'x' << shell.height() * scale << " device px\n";
            for (int w = 0; w < 3; ++w) {
                const bool switched = choose(w);
                QTest::qWait(250);
                // Each workspace must keep the screen's size: a minimum taller
                // or wider than the screen pushes the window's edge off it.
                resizeTo(size);
                const QString name = WorkspaceEvidence::names().value(w);
                QStringList targets, clipped;
                if (shell.width() > size.width() || shell.height() > size.height()) {
                    clipped << QString("window %1x%2, minimum %3x%4").arg(shell.width()).arg(shell.height())
                                   .arg(shell.minimumSizeHint().width()).arg(shell.minimumSizeHint().height());
                    QStringList heights;
                    auto add = [&](QWidget *x, const QString &label) {
                        if (x && x->isVisible())
                            heights << QString("%1 %2 (min %3)").arg(label).arg(x->height()).arg(x->minimumSizeHint().height());
                    };
                    add(shell.menuWidget(), "header");
                    add(shell.centralWidget(), "centre");
                    add(shell.findChild<QWidget *>("evolvePanelRail"), "rail");
                    add(shell.findChild<QWidget *>("evolveRailSecondary"), "rail list");
                    for (auto t : shell.findChildren<QToolBar *>(Qt::FindDirectChildrenOnly))
                        add(t, "toolbar " + t->objectName());
                    for (auto d : shell.findChildren<QDockWidget *>(Qt::FindDirectChildrenOnly))
                        if (!d->isFloating())
                            add(d, "dock " + d->objectName());
                    add(shell.statusBar(), "status bar");
                    log << "MEASURED " << where << ' ' << name << " heights: " << heights.join("; ") << '\n';
                }
                auto target = [&](QWidget *widget, const QString &label) {
                    if (!widget) {
                        clipped << label + " (missing)";
                        return;
                    }
                    targets << label + " " + rectText(QRect(widget->mapTo(&shell, QPoint()), widget->size()));
                    if (!whole(widget, &shell))
                        clipped << label;
                };
                for (int b = 0; b < 3; ++b)
                    target(bar(b), WorkspaceEvidence::names().value(b) + " button");
                if (w == 0) {
                    for (const auto &panel : WorkspaceChrome::primaryPanels())
                        target(chrome->selector(panel), panel + " row");
                    for (const auto &pane : WorkspaceChrome::drawerPanes())
                        target(chrome->selector(pane), pane + " selector");
                }
                if (w == 2) {
                    auto tabs = dynamic_cast<TaskTabBar *>(shell.ribbon->findChild<QTabBar *>("designRibbonTabs"));
                    for (int i = 0; tabs && i < tabs->count(); ++i) {
                        const QRect r = tabs->taskRect(i);
                        targets << tabs->tabText(i) + " task " + rectText(QRect(tabs->mapTo(&shell, r.topLeft()), r.size()));
                        if (!tabs->visibleRegion().boundingRect().contains(r) || !shell.rect().contains(QRect(tabs->mapTo(&shell, r.topLeft()), r.size())))
                            clipped << tabs->tabText(i) + " task";
                    }
                    if (auto apply = shell.findChild<QToolButton *>("ribbonApplyOpenEvolve"); apply && !apply->isHidden())
                        target(apply, "Apply and open Evolve");
                }
                if (w == 1) {
                    QStringList groups;
                    for (auto g : shell.findChildren<QWidget *>()) {
                        const auto object = g->objectName();
                        const bool full = object.startsWith("ribbonGroup_Editor_"), fold = object.startsWith("ribbonCollapsed_Editor_");
                        if ((full || fold) && g->isVisible()) {
                            groups << object.mid(full ? 19 : 23);
                            target(g, object);
                        }
                    }
                    if (groups.size() != 6)
                        clipped << QString("Editor groups %1 of 6").arg(groups.size());
                }
                auto focus = QApplication::focusWidget();
                log << "MEASURED " << where << ' ' << name << ": focus " << (focus ? focus->objectName() + " (" + focus->metaObject()->className() + ")" : QString("none"))
                    << "; targets " << targets.join("; ") << "; clipped " << (clipped.isEmpty() ? QString("none") : clipped.join(", ")) << '\n';
                check(switched && clipped.isEmpty(), where + " " + name + ": one click shows it and every permanent target is whole"
                      + (clipped.isEmpty() ? QString() : " (clipped " + clipped.join(", ") + ")"));
                // Ctrl+L puts the caret in the command input, here too.
                WorkspaceEvidence::activate(shell);
                QTest::keyClick(&shell, Qt::Key_L, Qt::ControlModifier);
                QTest::qWait(200);
                check(shell.input->isVisible() && QApplication::focusWidget() == shell.input,
                      where + " " + name + ": Ctrl+L focuses the visible command input");
                if (w == 2)
                    if (auto console = dockNamed("console"))
                        console->hide();
            }
            // Evolve: each primary panel one click away, History one click
            // after the drawer is collapsed.
            // Opening a panel or a drawer pane keeps the window's size: a
            // window that grows on a short screen loses its bottom edge.
            choose(0);
            resizeTo(size);
            QStringList missed;
            auto kept = [&](const QString &what) {
                QTest::qWait(100);
                if (shell.size() != size)
                    missed << QString("%1 grew the window to %2x%3").arg(what).arg(shell.width()).arg(shell.height());
            };
            for (const auto &panel : WorkspaceChrome::primaryPanels()) {
                if (!click(chrome->selector(panel)) || !dockNamed(panel)->isVisible())
                    missed << panel;
                kept(panel);
            }
            chrome->setDrawerCollapsed(true);
            QTest::qWait(150);
            const bool collapsed = chrome->drawerCollapsed();
            const bool history = click(chrome->selector("history")) && dockNamed("history")->isVisible();
            kept("history");
            check(missed.isEmpty() && collapsed && history,
                  where + ": one click opens each primary panel, and History after the drawer is collapsed, and the window keeps its size"
                  + (missed.isEmpty() ? QString() : " (missed " + missed.join(", ") + ")"));
            chrome->openDrawer(dockNamed("console"));
            chrome->openPanel(dockNamed("inspector"));
            QTest::qWait(250);
            log << "MEASURED " << where << ": window " << shell.width() << 'x' << shell.height()
                << " after the panels, Console and Inspector open\n";
            // The rail replaced Qt's dock tabs: with one panel open, no dock
            // tab bar shows in Evolve. (Qt parks unused tab bars outside the
            // window, still "visible"; only those inside it are shown.)
            QStringList tabBars;
            for (auto t : shell.findChildren<QTabBar *>(Qt::FindDirectChildrenOnly))
                if (t->isVisible() && t->count() > 0 && shell.rect().intersects(t->geometry()))
                    tabBars << QString("%1 at %2 (%3 tabs, first %4)").arg(t->metaObject()->className(), rectText(t->geometry()))
                                   .arg(t->count()).arg(t->tabText(0));
            check(tabBars.isEmpty(), where + ": after each primary panel has been opened, Inspector is open and no dock tab bar shows"
                  + (tabBars.isEmpty() ? QString() : " (" + tabBars.join("; ") + ")"));
            Verify::captureWindow(&shell, out, QString("evolve-%1-%2x%3").arg(schemes[schemeIndex].toLower()).arg(size.width()).arg(size.height()));
            choose(2);
            QTest::qWait(150);
            Verify::captureWindow(&shell, out, QString("design-%1-%2x%3").arg(schemes[schemeIndex].toLower()).arg(size.width()).arg(size.height()));
            choose(0);
        }
    }
    resizeTo(desktop);
    scheme(2);
    choose(0);

    // ---- Icons -------------------------------------------------------------
    {
        QStringList sizes, wrong;
        auto expect = [&](QAbstractButton *b, int px, const QString &label) {
            if (!b)
                return;
            sizes << QString("%1 %2").arg(label).arg(b->iconSize().width());
            if (b->iconSize() != QSize(px, px))
                wrong << QString("%1 %2 (want %3)").arg(label).arg(b->iconSize().width()).arg(px);
        };
        for (const auto &panel : WorkspaceChrome::primaryPanels() + WorkspaceChrome::secondaryPanels() + WorkspaceChrome::drawerPanes())
            expect(chrome->selector(panel), 16, panel + " selector");
        choose(2);
        QTest::qWait(150);
        if (auto hud = shell.viewport ? shell.viewport->hud : nullptr)
            for (auto b : hud->findChildren<QToolButton *>())
                if (b->isVisible())
                    expect(b, 20, b->objectName());
        for (auto b : shell.ribbon->findChildren<QToolButton *>())
            if (b->isVisible() && b->objectName().startsWith("ribbon_design_") && b->parentWidget() && !qobject_cast<QWidget *>(b->parentWidget())->property("gridGroup").toBool()
                && b->width() > 24)
                expect(b, 22, b->objectName());
        if (auto tree = shell.findChild<QTreeView *>("designTree")) {
            const int extent = tree->iconSize().isValid() ? tree->iconSize().width() : tree->style()->pixelMetric(QStyle::PM_SmallIconSize, nullptr, tree);
            sizes << QString("designTree %1").arg(extent);
            if (extent != 16)
                wrong << QString("designTree %1 (want 16)").arg(extent);
        }
        choose(1);
        QTest::qWait(150);
        for (auto b : shell.findChildren<QToolButton *>())
            if (b->isVisible() && (b->objectName().startsWith("ribbon_editor_") || b->objectName().startsWith("ribbonCollapsed_Editor_")))
                expect(b, 22, b->objectName());
            else if (b->isVisible() && b->objectName().startsWith("ideActivity_"))
                expect(b, 16, b->objectName());
        choose(0);
        log << "MEASURED icon sizes: " << sizes.join("; ") << '\n';
        check(wrong.isEmpty(), "icons are 16 px on selectors and Browser items, 20 on the HUD and 22 on ribbon actions"
              + (wrong.isEmpty() ? QString() : " (" + wrong.join(", ") + ")"));
        // The panel icons are distinct pictures.
        QStringList names;
        QHash<QString, QString> seen;
        bool distinct = true;
        for (const auto &panel : WorkspaceChrome::primaryPanels() + QStringList{"history"}) {
            auto b = chrome->selector(panel);
            const QString icon = b ? b->property("themeIcon").toString() : QString();
            names << panel + "=" + icon;
            distinct &= b && !icon.isEmpty() && !seen.contains(icon);
            seen.insert(icon, panel);
        }
        const QString feature = shell.findChild<QWidget *>("designHistory") ? QString("designHistory") : QString();
        log << "MEASURED panel icons: " << names.join(", ") << '\n';
        check(distinct, "Inspector, Evolution, Mesh, Selection and History have distinct icons");
    }

    // ---- Icon-only controls: tooltip and accessible name -----------------
    {
        QStringList missing;
        int counted = 0;
        for (int w = 0; w < 3; ++w) {
            choose(w);
            QTest::qWait(200);
            for (auto b : shell.findChildren<QAbstractButton *>()) {
                if (!b->isVisible() || b->visibleRegion().isEmpty() || b->window() != &shell)
                    continue;
                auto tool = qobject_cast<QToolButton *>(b);
                const bool iconOnly = QString(b->text()).remove('&').trimmed().isEmpty() || (tool && tool->toolButtonStyle() == Qt::ToolButtonIconOnly);
                if (!iconOnly || b->icon().isNull())
                    continue;
                ++counted;
                auto face = QAccessible::queryAccessibleInterface(b);
                const QString spoken = face ? face->text(QAccessible::Name) : QString();
                const QString tip = b->toolTip().isEmpty() && tool && tool->defaultAction() ? tool->defaultAction()->toolTip() : b->toolTip();
                if (spoken.trimmed().isEmpty() || tip.trimmed().isEmpty())
                    missing << QString("%1 %2 (%3%4)").arg(WorkspaceEvidence::names().value(w), b->objectName().isEmpty() ? QString(b->metaObject()->className()) : b->objectName(),
                                                           spoken.isEmpty() ? "no name" : "named", tip.isEmpty() ? ", no tooltip" : "");
            }
        }
        choose(0);
        log << "MEASURED icon-only controls checked: " << counted << '\n';
        check(missing.isEmpty(), QString("every visible icon-only control has a tooltip and an accessible name (%1 checked)").arg(counted)
              + (missing.isEmpty() ? QString() : ": " + missing.join(", ")));
    }

    // ---- Visible keyboard focus --------------------------------------------
    {
        QStringList faint, measured;
        // Qt's styles draw keyboard focus once the window has seen a Tab
        // press (WA_KeyboardFocusChange), as after a keyboard user's first
        // Tab; a pointer-only session shows none. Press Tab once for real.
        WorkspaceEvidence::activate(shell);
        bar(0)->setFocus(Qt::OtherFocusReason);
        QTest::keyClick(bar(0), Qt::Key_Tab);
        log << "MEASURED keyboard focus mode after a Tab press: " << shell.testAttribute(Qt::WA_KeyboardFocusChange) << '\n';
        QStringList disabled;
        auto focusShows = [&](QWidget *w, const QString &label) {
            if (!w || !w->isVisible() || !(w->focusPolicy() & Qt::TabFocus))
                return;
            if (!w->isEnabled()) {   // takes no focus in this state; Apply is checked again once enabled
                disabled << label;
                return;
            }
            WorkspaceEvidence::activate(shell);
            shell.setFocus(Qt::OtherFocusReason);
            QTest::qWait(60);
            const QImage before = w->grab().toImage();
            w->setFocus(Qt::TabFocusReason);
            QTest::qWait(80);
            const QImage after = w->grab().toImage();
            measured << label;
            if (!w->hasFocus() || before == after)
                faint << label;
        };
        for (int b = 0; b < 3; ++b)
            focusShows(bar(b), WorkspaceEvidence::names().value(b) + " button");
        for (const auto &panel : WorkspaceChrome::primaryPanels() + WorkspaceChrome::drawerPanes())
            focusShows(chrome->selector(panel), panel + " selector");
        if(auto active=chrome->activePanel()) focusShows(active->findChild<QWidget *>("panelCollapse"), "Collapse panel");
        choose(2);
        QTest::qWait(150);
        for (const char *name : {"designRibbonTabs", "ribbonDocument", "ribbon_save", "ribbon_undo", "ribbon_redo", "ribbonApplyOpenEvolve",
                                 "ribbonOpenDesign", "ribbonNewDesign", "browserCollapse"})
            focusShows(shell.findChild<QWidget *>(name), name);
        if (auto hud = shell.viewport ? shell.viewport->hud : nullptr)
            for (auto b : hud->findChildren<QToolButton *>())
                if (b->isVisible()) {
                    focusShows(b, b->objectName());
                    break;
                }
        choose(1);
        QTest::qWait(150);
        for (const char *name : {"ideActivity_Files", "ideActivity_Search", "ideApplyOpenEvolve", "ideOpenLiveSource"})
            focusShows(shell.findChild<QWidget *>(name), name);
        choose(0);
        log << "MEASURED focus drawn for: " << measured.join(", ") << "; disabled here: " << disabled.join(", ") << '\n';
        check(!measured.isEmpty() && faint.isEmpty(), QString("keyboard focus is drawn on every chrome control that takes it (%1 checked)").arg(measured.size())
              + (faint.isEmpty() ? QString() : ": no visible change on " + faint.join(", ")));
    }

    // ---- Keyboard only: Tab enters each selector; arrows, Enter, Escape ---
    {
        choose(0);
        chrome->openPanel(dockNamed("inspector"));
        chrome->openDrawer(dockNamed("console"));
        QTest::qWait(150);
        WorkspaceEvidence::activate(shell);
        bar(0)->setFocus(Qt::TabFocusReason);
        QTest::qWait(50);
        QSet<QString> reached;
        QStringList order;
        for (int i = 0; i < 400 && reached.size() < 3; ++i) {
            auto f = QApplication::focusWidget();
            if (!f)
                break;
            QString group;
            if (f->property("workspaceButton").toBool())
                group = "workspace bar";
            else if (f->property("railRow").toBool())
                group = "panel rail";
            else if (f->objectName().startsWith("drawerSelector_"))
                group = "drawer selectors";
            if (!group.isEmpty() && !reached.contains(group)) {
                reached.insert(group);
                order << group + " after " + QString::number(i) + " Tab";
            }
            QTest::keyClick(f, Qt::Key_Tab);
        }
        log << "MEASURED Evolve Tab order: " << order.join(", ") << '\n';
        check(reached.size() == 3, "in Evolve, Tab reaches the workspace bar, the panel rail and the Console/History selectors");
        // Arrows move within the drawer selectors and Enter opens.
        auto console = chrome->selector("console"), history = chrome->selector("history");
        console->setFocus(Qt::TabFocusReason);
        QTest::qWait(30);
        WorkspaceEvidence::keyOnFocus(shell, Qt::Key_Right);  // FIX-024: never a null widget
        const bool moved = QApplication::focusWidget() == history;
        WorkspaceEvidence::keyOnFocus(shell, Qt::Key_Return);
        QTest::qWait(150);
        check(moved && dockNamed("history")->isVisible() && dockNamed("console")->isHidden(),
              "Right moves from Console to History and Enter opens History");
        chrome->openDrawer(dockNamed("console"));
        // Design: Tab enters the task row; Right selects the next task.
        choose(2);
        QTest::qWait(150);
        shell.ribbon->setCurrentTab("DESIGN");
        auto tabs = dynamic_cast<TaskTabBar *>(shell.ribbon->findChild<QTabBar *>("designRibbonTabs"));
        bar(2)->setFocus(Qt::TabFocusReason);
        bool onTasks = false;
        for (int i = 0; i < 60 && !onTasks; ++i) {
            WorkspaceEvidence::keyOnFocus(shell, Qt::Key_Tab);
            onTasks = QApplication::focusWidget() == tabs;
        }
        Announce::clear();
        if (onTasks)
            QTest::keyClick(tabs, Qt::Key_Right);
        QTest::qWait(150);
        check(onTasks && shell.ribbon->currentTab() == "FLUID", "in Design, Tab reaches the task row and Right selects FLUID");
        check(Announce::recent().contains("FLUID task"), "the selected task is announced (" + Announce::recent().join(" | ") + ")");
        shell.ribbon->setCurrentTab("DESIGN");
        // Escape closes a transient menu and focus returns to its button.
        auto hud = shell.viewport ? shell.viewport->hud : nullptr;
        QToolButton *menuButton = nullptr;
        if (hud)
            for (auto b : hud->findChildren<QToolButton *>())
                if (b->isVisible() && (b->menu() || (b->defaultAction() && b->defaultAction()->menu()))
                    && b->popupMode() == QToolButton::InstantPopup && (b->focusPolicy() & Qt::TabFocus))
                    menuButton = b;
        bool opened = false, closed = false, back = false;
        if (menuButton) {
            menuButton->setFocus(Qt::TabFocusReason);
            QTest::qWait(30);
            QTimer::singleShot(250, &shell, [&] {
                auto popup = QApplication::activePopupWidget();
                opened = popup != nullptr;
                if (popup)
                    QTest::keyClick(popup, Qt::Key_Escape);
            });
            QTest::keyClick(menuButton, Qt::Key_Space);
            QTest::qWait(400);
            closed = !QApplication::activePopupWidget();
            back = QApplication::focusWidget() == menuButton;
        }
        log << "MEASURED transient menu " << (menuButton ? menuButton->objectName() : QString("none")) << " opened " << opened << " closed " << closed
            << " focus back " << back << '\n';
        check(menuButton && opened && closed && back, "Space opens a viewport menu, Escape closes it and focus returns to its button");
        // Typing in the command input is the input's, not a shortcut's.
        choose(0);
        const int history0 = int(shell.historyRecords.size());
        shell.input->clear();
        shell.input->setFocus(Qt::OtherFocusReason);
        QTest::keyClicks(shell.input, "g 5");
        const bool typed = shell.input->text() == "g 5";
        shell.input->clear();
        check(typed && int(shell.historyRecords.size()) == history0, "letters typed in the command input stay in the input and send nothing");
        QStringList shortcuts;
        for (const auto &[keys, label] : QList<QPair<QString, QString>>{{"F10", "Step"}, {"F5", "Run"}, {"Shift+F5", "Stop"}, {"Ctrl+R", "Refine"}}) {
            bool found = false;
            for (auto a : shell.findChildren<QAction *>())
                if (a->shortcut() == QKeySequence(keys))
                    found = true;
            shortcuts << keys + (found ? " present" : " missing") + " (" + label + ")";
            check(found, "the " + keys + " shortcut (" + label + ") is still bound");
        }
        log << "MEASURED shortcuts: " << shortcuts.join(", ") << '\n';
    }

    // ---- Forms at narrow panel widths --------------------------------------
    {
        choose(0);
        QStringList report, failed;
        for (const auto &panel : WorkspaceChrome::primaryPanels()) {
            auto d = dockNamed(panel);
            chrome->openPanel(d);
            QTest::qWait(150);
            for (const int width : {300, 340}) {
                shell.resizeDocks({d}, {width}, Qt::Horizontal);
                QTest::qWait(250);
                QCoreApplication::processEvents();
                int overflow = 0;
                bool scrollbar = false;
                QStringList unstacked;
                for (auto scroll : d->findChildren<QScrollArea *>()) {
                    if (!scroll->isVisible())
                        continue;
                    overflow = qMax(overflow, Responsive::overflow(scroll));
                    scrollbar |= scroll->horizontalScrollBar()->isVisible();
                }
                if (width < Responsive::StackWidth)
                    for (auto form : d->findChildren<QFormLayout *>())
                        if (form->parentWidget() && form->parentWidget()->isVisible() && !form->property("compactNumericRows").toBool() && form->rowWrapPolicy() != QFormLayout::WrapAllRows)
                            unstacked << form->parentWidget()->objectName();
                report << QString("%1 at %2 (dock %3): overflow %4%5%6").arg(panel).arg(width).arg(d->width()).arg(overflow)
                              .arg(scrollbar ? ", horizontal scroll bar" : "").arg(unstacked.isEmpty() ? QString() : ", side-by-side " + unstacked.join("/"));
                if (overflow > 0 || scrollbar || !unstacked.isEmpty())
                    failed << QString("%1 at %2").arg(panel).arg(width);
            }
        }
        log << "MEASURED forms: " << report.join("; ") << '\n';
        check(failed.isEmpty(), "the four primary panels have no form-level horizontal scroll at 300 px and noncompact forms stack labels above fields below 360 px"
              + (failed.isEmpty() ? QString() : " (" + failed.join(", ") + ")"));
        shell.resizeDocks({dockNamed("inspector")}, {330}, Qt::Horizontal);
        chrome->openPanel(dockNamed("inspector"));
    }

    // ---- The wrapped task row under large text -----------------------------
    // The application style sheet owns fonts, so QApplication::setFont does
    // not reach styled widgets; larger text is a style sheet font rule, as a
    // user's text-size preference would be. Rules that set their own size (the
    // group captions) keep it.
    {
        choose(2);
        shell.ribbon->setCurrentTab("DESIGN");
        const QString sheet = qApp->styleSheet();
        const double base = QApplication::font().pointSizeF() > 0 ? QApplication::font().pointSizeF() : 9;
        const double points = base * 1.75;
        qApp->setStyleSheet(sheet + QString("\n* { font-size: %1pt; }").arg(points));
        QTest::qWait(400);
        auto tabs = dynamic_cast<TaskTabBar *>(shell.ribbon->findChild<QTabBar *>("designRibbonTabs"));
        auto apply = shell.findChild<QToolButton *>("ribbonApplyOpenEvolve");
        auto measure = [&](const QSize &size, const QString &label) {
            resizeTo(size);
            QTest::qWait(250);
            QStringList hidden, unreached, rects;
            for (int i = 0; tabs && i < tabs->count(); ++i) {
                const QRect r = tabs->taskRect(i);
                const QRect inWindow(tabs->mapTo(&shell, r.topLeft()), r.size());
                rects << tabs->tabText(i) + " " + rectText(inWindow);
                if (!tabs->visibleRegion().boundingRect().contains(r) || !shell.rect().contains(inWindow))
                    hidden << tabs->tabText(i);
            }
            for (int i = 0; tabs && i < tabs->count(); ++i) {
                const QString name = tabs->tabText(i);
                QTest::mouseClick(tabs, Qt::LeftButton, Qt::NoModifier, tabs->taskRect(i).center());
                QTest::qWait(150);
                if (shell.ribbon->currentTab() != name)
                    unreached << name;
            }
            shell.ribbon->setCurrentTab("DESIGN");
            QTest::qWait(150);
            const bool applyWhole = apply && apply->isVisible() && whole(apply, &shell);
            log << "MEASURED " << label << " text at " << points << " pt, window " << shell.width() << 'x' << shell.height() << ": task lines "
                << (tabs ? tabs->lines() : 0) << ", strip lines " << (shell.ribbon->stripWrapped() ? 2 : 1) << ", ribbon height " << shell.ribbon->height()
                << ", Apply " << (apply ? rectText(QRect(apply->mapTo(&shell, QPoint()), apply->size())) : QString("none"))
                << "; tasks " << rects.join("; ") << '\n';
            Verify::captureWindow(&shell, out, "design-large-text-" + QString::number(shell.width()) + "x" + QString::number(shell.height()));
            check(tabs && hidden.isEmpty() && unreached.isEmpty() && applyWhole,
                  QString("with %1 pt text at %2x%3 every Design task is whole and one click selects it, and Apply is whole (%4 task lines, %5 strip lines)")
                      .arg(points).arg(shell.width()).arg(shell.height()).arg(tabs ? tabs->lines() : 0).arg(shell.ribbon->stripWrapped() ? 2 : 1)
                  + (hidden.isEmpty() ? QString() : "; hidden " + hidden.join(",")) + (unreached.isEmpty() ? QString() : "; not selected " + unreached.join(",")));
        };
        measure(laptop, "large");
        // The narrowest window Design allows, with the same text.
        measure(QSize(1, laptop.height()), "large, narrowest");
        check(tabs && !tabs->usesScrollButtons() && (tabs->lines() > 1 || shell.ribbon->stripWrapped()),
              QString("at the narrowest window the row wraps (%1 task lines, %2 strip lines) and never shows scroll arrows")
                  .arg(tabs ? tabs->lines() : 0).arg(shell.ribbon->stripWrapped() ? 2 : 1));
        // Forced narrow: the tabs must wrap rather than scroll.
        const int narrow = tabs ? tabs->linesFor(tabs->minimumSizeHint().width() + 4) : 0;
        check(tabs && narrow > 1, QString("at the task row's own minimum width it wraps onto %1 lines").arg(narrow));
        qApp->setStyleSheet(sheet);
        QTest::qWait(400);
        shell.ribbon->setCurrentTab("DESIGN");
        resizeTo(desktop);
        check(tabs && tabs->lines() == 1 && !shell.ribbon->stripWrapped() && shell.ribbon->height() == (shell.ribbon->compact() ? 96 : 124),
              QString("with the usual text at the desktop size the task row and the strip take one line each and the ribbon is %1 px")
                  .arg(shell.ribbon->height()));
    }

    // ---- An old saved layout with a detached panel off the screen -------
    // Verification keeps every real window off the desktop (main.cpp,
    // VerificationWindows), so a floating panel already sits off every
    // screen, as one saved on a monitor that is gone. WorkspaceChrome::
    // restored() must move it onto the window's screen; the harness then puts
    // it back off the desktop, so the route records the moves restored() makes.
    {
        choose(0);
        const QByteArray now = shell.saveState();
        auto checkpoints = dockNamed("checkpoints");
        for (const auto &name : WorkspaceChrome::primaryPanels() + WorkspaceChrome::secondaryPanels())
            dockNamed(name)->show();
        checkpoints->setFloating(true);
        checkpoints->show();
        QTest::qWait(300);
        const QRect saved = checkpoints->frameGeometry();
        bool offEverything = true;
        for (auto s : QGuiApplication::screens())
            offEverything &= !s->availableGeometry().intersects(saved);
        const QByteArray old = shell.saveState();
        MoveLog moves;
        checkpoints->installEventFilter(&moves);
        shell.restoreState(old);
        chrome->restored();
        QTest::qWait(300);
        checkpoints->removeEventFilter(&moves);
        QStringList seen;
        bool broughtBack = false;
        for (const QPoint &p : moves.positions) {
            seen << QString("%1,%2").arg(p.x()).arg(p.y());
            broughtBack |= screen.contains(QRect(p, checkpoints->frameGeometry().size()).center());
        }
        QAction *reset = nullptr;
        for (auto a : shell.findChildren<QAction *>())
            if (QString(a->text()).remove('&') == "Reset layout")
                reset = a;
        const bool reachable = reset && reset->isEnabled() && whole(bar(0), &shell) && whole(bar(2), &shell);
        log << "MEASURED detached Checkpoints saved at " << rectText(saved) << " (off every screen " << offEverything << "); restored() moved it to "
            << (seen.isEmpty() ? QString("nowhere") : seen.join(" then ")) << "; screen " << rectText(screen) << '\n';
        check(offEverything && checkpoints->isFloating() && checkpoints->isVisible() && broughtBack,
              "restoring a layout whose detached panel lies off every screen moves the panel onto the window's screen, still floating");
        check(reachable, "after that layout Reset layout and the workspace bar stay reachable");
        checkpoints->setFloating(false);
        shell.restoreState(now);
        chrome->restored();
        QTest::qWait(200);
    }

    // ---- Announcements: the active document and an Apply outcome -------
    if (!child) {
        choose(2);
        QTest::qWait(150);
        const QString designFile = out.filePath("visual-drop.fe");
        QFile::remove(designFile);
        shell.design = visualDrop();
        shell.designPath.clear();
        shell.designUndo.clear();
        shell.renderDesign();
        QTest::qWait(150);
        Announce::clear();
        shell.designPath = designFile;
        const bool saved = shell.runDesignAction("design.save") && QFile::exists(designFile);
        QTest::qWait(200);
        check(saved && Announce::recent().contains("Design document visual-drop.fe"),
              "saving under a new name announces the active document (" + Announce::recent().join(" | ") + ")");
        Announce::clear();
        auto apply = shell.findChild<QToolButton *>("ribbonApplyOpenEvolve");
        if (apply && apply->isEnabled()) {   // keyboard focus on the enabled Apply
            WorkspaceEvidence::activate(shell);
            shell.setFocus(Qt::OtherFocusReason);
            QTest::qWait(60);
            const QImage before = apply->grab().toImage();
            apply->setFocus(Qt::TabFocusReason);
            QTest::qWait(80);
            check(apply->hasFocus() && apply->grab().toImage() != before, "keyboard focus is drawn on the enabled Apply and open Evolve");
        } else
            check(false, "Apply and open Evolve is enabled for the saved design");
        const bool started = apply && apply->isEnabled() && click(apply);
        wait([&] { return !shell.handoff.pending(); }, 60000);
        wait(settled, 30000);
        QTest::qWait(300);
        check(started && Announce::recent().contains("Applied visual-drop.fe."),
              "Apply and open Evolve announces its outcome (" + Announce::recent().join(" | ") + ")");
        check(WorkspaceEvidence::current(shell) == 0 && QFileInfo(shell.loadedModelPath).fileName() == "visual-drop.fe",
              "after it Evolve shows visual-drop.fe live");
    }

    // ---- The other scales, each a child run of this route -----------------
    if (!child && !qEnvironmentVariableIsSet("EVOLVER_VISUAL_NO_SCALES")) {   // the variable is a debugging aid
        bool hasMultiplier = false;
        const double multiplier = qEnvironmentVariable("QT_SCALE_FACTOR").toDouble(&hasMultiplier);
        const double nativeScale = hasMultiplier && multiplier > 0 ? scale / multiplier : scale;
        for (const QString &factor : {QString("1"), QString("1.25"), QString("1.5"), QString("2")}) {
            if (qAbs(factor.toDouble() - scale) < 0.01) continue;
            QProcess run;
            auto environment = QProcessEnvironment::systemEnvironment();
            environment.insert("QT_SCALE_FACTOR", QString::number(factor.toDouble() / nativeScale));
            environment.insert("EVOLVER_VISUAL_CHILD", "1");
            run.setProcessEnvironment(environment);
            run.setWorkingDirectory(QDir::currentPath());
            const QString dir = out.filePath("scale-" + factor);
            run.start(QCoreApplication::applicationFilePath(),
                      {"--engine", engine.executablePath(), "--model", "fe/cube.fe", "--directory", ".", "--verify-workspace-visual", dir});
            const bool done = run.waitForStarted(10000) && run.waitForFinished(300000);
            if (!done) {
                run.kill();
                run.waitForFinished(5000);
            }
            QFile childChecks(QDir(dir).filePath("checks.txt"));
            int copied = 0;
            if (childChecks.open(QIODevice::ReadOnly | QIODevice::Text))
                for (const auto &line : QString::fromUtf8(childChecks.readAll()).split('\n')) {
                    if (line.startsWith("PASS ") || line.startsWith("FAIL ")) {
                        log << line.left(5) << "[child " << factor << "] " << line.mid(5) << '\n';
                        ++copied;
                        passed &= line.startsWith("PASS ");
                    } else if (line.startsWith("MEASURED ")) {
                        log << "MEASURED [child " << factor << "] " << line.mid(9) << '\n';
                    }
                }
            check(done && run.exitStatus() == QProcess::NormalExit && copied > 0,
                  QString("the child run at QT_SCALE_FACTOR %1 finished (%2 checks)").arg(factor).arg(copied));
        }
    }
    log << "summary " << (passed ? "passed" : "failed") << '\n';
    log.flush();
    return passed ? 0 : 1;
}
