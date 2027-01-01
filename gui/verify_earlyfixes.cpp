// Route --verify-early-fixes: the original cases of FIX-001, 017, 018, 019, 020, 028, 182, 183, 333, 436, 437 and 440.
// The routes that first covered them assert keyboard focus, so the runner runs them alone and in front.
// This one needs no focus and no OS input and can run beside other routes.
#include "assist/agentoverlay.h"
#include "assist/chatqueue.h"
#include "engine.h"
#include "fluid/browseroverlay.h"
#include "fluid/criticalfillpanel.h"
#include "fluid/regimepanel.h"
#include "ide/editorworkspace.h"
#include "ide/feeditor.h"
#include "ide/findbar.h"
#include "shell.h"
#include "theme.h"
#include "tutorial/card.h"
#include "tutorial/coach.h"
#include "tutorial/player.h"
#include "verifycapture.h"
#include "fluid/sweepplot.h"
#include <QAction>
#include <QDir>
#include <QDockWidget>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QLineEdit>
#include <QPushButton>
#include <QLabel>
#include <QStandardPaths>
#include <QStyleHints>
#include <QTabWidget>
#include <QTextBrowser>
#include <QTextStream>
#include <QToolButton>
#include <QTreeView>
#include <QtTest/QTest>

int verifyEarlyFixes(Shell &shell, Engine &engine, const QString &directory)
{
    QDir().mkpath(directory);
    const QDir out(QFileInfo(directory).absoluteFilePath());
    QFile checks(out.filePath("checks.txt"));
    if (!checks.open(QIODevice::WriteOnly | QIODevice::Text)) return 2;
    QTextStream log(&checks);
    bool passed = true;
    int number = 0;
    auto check = [&](bool ok, const QString &name) {
        log << (ok ? "PASS " : "FAIL ") << ++number << ". " << name << '\n';
        log.flush();
        passed &= ok;
    };
    auto wait = [&](auto condition, int limit = 15000) {
        QElapsedTimer t;
        t.start();
        while (!condition() && t.elapsed() < limit) QTest::qWait(20);
        return bool(condition());
    };
    auto rect = [](const QRect &r) { return QString("%1,%2 %3x%4").arg(r.x()).arg(r.y()).arg(r.width()).arg(r.height()); };
    auto finish = [&] {
        log << (passed ? "RESULT PASS\n" : "RESULT FAIL\n");
        log.flush();
        return passed ? 0 : 1;
    };

    check(wait([&] { return engine.ready && !engine.busy() && engine.haveState; }, 30000), "real engine ready with the start model");
    // ---- FIX-333: Step, Run and Refine stay on the Evolve toolbar in a small client (before the Editor raises the minimum width) ----
    shell.selectWorkspace(Shell::Workspace::Evolve);
    for (const QSize &size : {QSize(1000, 768), QSize(1280, 800), QSize(1600, 960)}) {
        shell.resize(size);
        QTest::qWait(300);
        QStringList hidden;
        for (const QString &name : {QString("stepAction"), QString("runAction"), QString("refineAction")}) {
            bool shown = false;
            for (auto *b : shell.findChildren<QToolButton *>())
                shown |= b->isVisible() && b->window() == &shell && b->defaultAction() && b->defaultAction()->objectName() == name
                         && b->visibleRegion().boundingRect() == b->rect();
            if (!shown) hidden << name;
        }
        check(hidden.isEmpty(), QString("Step, Run and Refine are whole on the toolbar, asked %1 px, window %2 px at pixel ratio %3: ")
                                    .arg(size.width()).arg(shell.width()).arg(shell.devicePixelRatioF()) + hidden.join(", "));
    }

    // ---- FIX-440: the arrows that open hidden menus and toolbar actions show in both themes ----
    // The strongest contrast between a pixel of `area` (window coordinates) and the area's corner.
    auto contrastIn = [&](const QImage &image, const QRect &area) {
        const double dpr = image.devicePixelRatio();
        const QRect r = QRectF(QPointF(area.topLeft()) * dpr, QSizeF(area.size()) * dpr).toRect().intersected(image.rect());
        double best = 0;
        for (int y = r.top(); y <= r.bottom(); ++y)
            for (int x = r.left(); x <= r.right(); ++x)
                best = qMax(best, Theme::contrast(image.pixelColor(x, y), image.pixelColor(r.topLeft())));
        return best;
    };
    const auto systemScheme = QGuiApplication::styleHints()->colorScheme();
    shell.resize(820, 540);
    for (const bool light : {false, true}) {
        QGuiApplication::styleHints()->setColorScheme(light ? Qt::ColorScheme::Light : Qt::ColorScheme::Dark);
        QTest::qWait(400);
        const QImage image = shell.grab().toImage();
        for (const char *name : {"qt_menubar_ext_button", "qt_toolbar_ext_button"}) {
            int shown = 0;
            double least = 99;
            for (auto *b : shell.findChildren<QToolButton *>(name)) {
                if (!b->isVisible() || b->window() != &shell) continue;
                ++shown;
                least = qMin(least, contrastIn(image, QRect(b->mapTo(&shell, QPoint(0, 0)), b->size()).adjusted(1, 1, -1, -1)));
            }
            check(shown && least >= 4.5, QString("%1: %2 %3 shown, arrow contrast %4 (at least 4.5)")
                                             .arg(light ? "light" : "dark").arg(shown).arg(name).arg(least, 0, 'f', 1));
        }
        image.save(out.filePath(light ? "fix-440-light.png" : "fix-440-dark.png"));
    }
    QGuiApplication::styleHints()->setColorScheme(systemScheme);

    shell.resize(1600, 960);
    shell.buildEditorWorkspace();
    QTest::qWait(400);
    auto *overlay = shell.agentOverlay;
    auto *player = shell.tutorial;
    auto *ws = shell.editorWorkspace;
    auto *chat = shell.chat;
    check(shell.isVisible() && overlay && player && player->card() && ws && chat, "window, overlay, coach, Editor and chat exist");
    if (!overlay || !player || !player->card() || !ws || !chat) return finish();
    ws->askYesNo = [](const QString &) { return true; };

    // ---- FIX-017: numbered highlight on two HUD buttons and the console, callout on the command field ----
    {
        const QStringList ids = {"evolve.hud_action_display.constraints", "evolve.sectionHudButton", "evolve.console"};
        overlay->highlight(ids, {{ids[0], 1}, {ids[1], 2}, {ids[2], 3}});
        overlay->callout("evolve.consoleInput", "Command", "Type an engine command here.", "auto");
        QTest::qWait(200);
        auto *layer = overlay->layer(&shell);
        check(layer && layer->isVisible() && layer->notes().size() == 4 && layer->placements().size() == 4,
              "the overlay marks both HUD buttons, the console and its command field");
        if (layer) {
            const int d = QFontMetrics(layer->font()).height() + 2;   // Coach::markerSize
            const auto controls = Tutorial::Coach::controlRects(&shell);
            QStringList bad;
            int shown = 0;
            const auto &placed = layer->placements();
            auto marker = [&](int i) { return QRect(placed[i].marker - QPoint(d / 2, d / 2), QSize(d, d)); };
            for (int i = 0; i < placed.size(); ++i) {
                if (!layer->rect().contains(marker(i))) bad << QString("marker %1 is cut off at %2").arg(i + 1).arg(rect(marker(i)));
                for (int j = 0; j < i; ++j)
                    if (marker(i).intersects(marker(j))) bad << QString("markers %1 and %2 overlap").arg(j + 1).arg(i + 1);
                if (placed[i].collapsed) continue;
                ++shown;
                if (!layer->rect().contains(placed[i].rect)) bad << QString("tag %1 leaves the window").arg(i + 1);
                for (const auto &c : controls)
                    if (placed[i].rect.intersects(c)) bad << QString("tag %1 at %2 covers a control at %3").arg(i + 1).arg(rect(placed[i].rect), rect(c));
            }
            // FIX-436: the highlighted dock around the command field does not hide the callout's text.
            check(placed.size() == 4 && !placed[3].collapsed && placed[3].rect.height() > 2 * QFontMetrics(layer->font()).height(),
                  "the callout on the command field shows its title and text: " + (placed.size() == 4 ? rect(placed[3].rect) : QString()));
            check(bad.isEmpty() && shown > 0, QString("markers are whole and apart, %1 tags cover no control: ").arg(shown) + bad.join("; "));
        }
        Verify::captureWindow(&shell, out, "fix-017-overlay");
        overlay->clear();
    }

    // ---- FIX-001: Show target on a hidden Project pane and a hidden drawer ----
    // ---- FIX-019: chips for the workspace, the lesson and its step, in the dock at its default width ----
    auto *dock = shell.findChild<QDockWidget *>("agentDock");
    {
        const QString lesson = out.filePath("editor-panels.json");
        QFile f(lesson);
        if (f.open(QIODevice::WriteOnly))
            f.write(R"({"format_version":2,"id":"verify-early-fixes","title":"Changing contact angles and sizes",
              "modules":["project","problems"],"library":{
                "project":{"kind":"read","workspace":"Editor","target":"editor.projectTree","title":"Find the Project viewer","text":"Locate Project."},
                "problems":{"kind":"read","workspace":"Editor","target":"editor.problems","title":"Problems","text":"Locate Problems."}
              }})");
        f.close();
        shell.selectWorkspace(Shell::Workspace::Editor);
        ws->activate("Files", false);
        ws->activate("Files");
        auto *tree = ws->findChild<QTreeView *>("ideProjectTree");
        auto *bottom = ws->findChild<QTabWidget *>("ideBottom");
        if (bottom) { bottom->setCurrentIndex(1); bottom->hide(); }
        check(tree && bottom && !tree->isVisible() && !bottom->isVisible(), "the Project pane and the bottom drawer start hidden");
        QString why;
        check(shell.openTutorial(lesson, &why), "the Editor lesson opens " + why);
        auto *primary = player->card()->primaryButton();
        auto reveal = [&](const QString &id) {
            wait([&] { return !player->settling() && primary->isVisible(); }, 3000);
            QTest::qWait(300);
            const bool offered = primary->text() == "Show target";
            if (offered) primary->click();
            return offered && wait([&] { return player->targetRect(id).isValid(); }, 3000);
        };
        primary->click();
        check(reveal("editor.projectTree") && tree && tree->isVisible(), "Show target reveals the hidden Project pane");
        wait([&] { return primary->text() != "Show target"; }, 3000);

        if (dock && !dock->isVisible())
            if (auto *open = shell.findChild<QAction *>("agent.dock")) open->trigger();
        auto *tabs = shell.findChild<QTabWidget *>("agentTabs");
        auto *panel = shell.findChild<QWidget *>("agentChat");
        check(dock && tabs && panel, "the Agent dock has a Chat tab");
        if (!dock || !tabs || !panel) return finish();
        tabs->setCurrentWidget(panel);
        auto chip = [&](const QString &key) {
            for (auto *c : panel->findChildren<QToolButton *>("agentChatChip_" + key))
                if (c->isVisible()) return c;
            return static_cast<QToolButton *>(nullptr);
        };
        wait([&] { return chip("workspace") && chip("lesson") && chip("step"); }, 5000);
        QTest::qWait(200);
        QStringList bad;
        QList<QRect> rows;
        for (const QString key : {"workspace", "lesson", "step"}) {
            auto *c = chip(key);
            if (!c) { bad << key + " missing"; continue; }
            const QRect r = c->geometry();
            if (c->width() < c->sizeHint().width()) bad << QString("%1 squeezed to %2 of %3 px").arg(key).arg(c->width()).arg(c->sizeHint().width());
            if (!c->parentWidget()->rect().contains(r)) bad << key + " leaves the row at " + rect(r);
            for (const auto &other : rows)
                if (other.intersects(r)) bad << key + " overlaps another chip";
            rows << r;
        }
        // A single row that cannot shrink pushes the dock wider instead: at its default of 360 px the chips must wrap.
        if (dock->width() > 400) bad << "the chips stretch the dock";
        check(bad.isEmpty(), QString("three chips read in full in a dock %1 px wide: ").arg(dock->width()) + bad.join("; "));

        // ---- FIX-018: a reply and a summary in the dock at its default size, with the three chips ----
        auto *view = panel->findChild<QTextBrowser *>("agentChatTranscript");
        chat->postAgent("The reply. It names the control and says what it does.", {}, true);
        chat->postSummary("## Session summary\n\n- Did: pointed at Pause\n- Left: nothing\n- Recorded for fixing: none\n");
        QTest::qWait(200);
        const int lines = view ? view->viewport()->height() / view->fontMetrics().lineSpacing() : 0;
        check(lines >= 8 && 2 * view->height() > panel->height(), QString("the transcript shows %1 lines, %2 of %3 px of the Chat tab").arg(lines).arg(view ? view->height() : 0).arg(panel->height()));
        Verify::captureWindow(&shell, out, "fix-018-019-chat");
        dock->hide();
        chat->endSession();

        primary->click();
        check(reveal("editor.problems") && bottom && bottom->isVisible() && bottom->currentIndex() == 0,
              "Show target reveals the hidden drawer on Problems");
        player->close();
    }

    // ---- FIX-020 and the Project tree part of FIX-028 ----
    {
        const QString folder = out.filePath("project");
        for (const char *name : {"critical-fill-0123", "regime-map-0123", "notes"}) QDir(folder).mkpath(name);
        const QString file = folder + "/mound.fe";
        QFile::remove(file);
        QFile::copy(QDir::current().filePath("fe/mound.fe"), file);
        QString why;
        check(ws->openFile(file, &why), "the Editor opens a copy of mound.fe " + why);
        auto *tree = ws->findChild<QTreeView *>("ideProjectTree");
        auto names = [&] {
            QStringList n;
            for (int i = 0; tree && i < tree->model()->rowCount(tree->rootIndex()); ++i) n << tree->model()->index(i, 0, tree->rootIndex()).data().toString();
            n.sort();
            return n;
        };
        wait([&] { return names().contains("mound.fe") && names().contains("notes"); }, 10000);
        QTest::qWait(300);
        check(names() == QStringList{"mound.fe", "notes"}, "the Project tree hides run folders and keeps the others: " + names().join(", "));

        auto *ed = ws->currentEditor();
        auto *find = ws->findBar();
        using SB = QsciScintillaBase;
        const auto diagnostic = (unsigned long)Ide::FeEditor::DiagnosticIndicator;
        const QString text = ed ? ed->text() : QString();
        const long at = long(text.left(text.indexOf("angle")).toUtf8().size());
        auto wavy = [&] {
            return ed->SendScintilla(SB::SCI_INDICATORVALUEAT, diagnostic, at) != 0
                   && ed->SendScintilla(SB::SCI_INDICGETSTYLE, diagnostic) == long(SB::INDIC_SQUIGGLE);
        };
        check(ed && find && at > 0, "the document and the find bar are ready");
        if (!ed || !find) return finish();
        ed->SendScintilla(SB::SCI_SETINDICATORCURRENT, diagnostic);
        ed->SendScintilla(SB::SCI_INDICATORFILLRANGE, (unsigned long)at, 5L);
        find->open(ed, false);
        find->findEdit()->setText("angle");
        check(wait([&] { return find->matches().size() > 0; }, 3000) && wavy(), "a problem squiggle on a match keeps its place and wavy style during Find");
        find->findEdit()->setText("no such text");
        QTest::qWait(300);
        check(find->matches().isEmpty() && wavy(), "it survives when the match marks are cleared");
        find->setEditor(nullptr);
        check(wavy(), "it survives when the find bar leaves the document");
    }

    // ---- FIX-028: run folders with the application's own default location ----
    {
        // The test profile of QStandardPaths stands in for the user's data folder.
        const QString designs = out.filePath("designs"), design = designs + "/elliptic-tube.fe";
        QDir().mkpath(designs);
        QFile::remove(design);
        QFile::copy(":/tutorials/fixtures/elliptic-tube.fe", design);
        QFile::setPermissions(design, QFile::permissions(design) | QFileDevice::WriteOwner);
        QString why;
        check(shell.openDesign(design, &why, true), "a design opens from an ordinary folder " + why);
        QTest::qWait(300);
        const QVariant fill = shell.property("criticalFillDirectory"), map = shell.property("regimeMapDirectory");
        const bool fresh = !shell.findChild<QObject *>("criticalFillSearch") && !shell.findChild<QObject *>("regimeMapRun");
        QStandardPaths::setTestModeEnabled(true);
        shell.setProperty("criticalFillDirectory", QVariant());
        shell.setProperty("regimeMapDirectory", QVariant());
        const QDir data(QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation));
        auto runs = [&] { return QDir(data.filePath("critical-fill")).entryList({"critical-fill-*"}, QDir::Dirs); };
        const QStringList before = runs();
        delete criticalFillPanel(shell);
        regimeResultsFolder(shell);
        const QString mapRoot = regimeWorkRoot(shell);
        QStringList added = runs();
        for (const auto &old : before) added.removeAll(old);
        QStandardPaths::setTestModeEnabled(false);
        shell.setProperty("criticalFillDirectory", fill);
        shell.setProperty("regimeMapDirectory", map);
        check(fresh && added.size() == 1, "a critical fill search makes its run folder under the application data folder: " + added.join(", "));
        check(!mapRoot.isEmpty() && QDir::cleanPath(mapRoot).startsWith(QDir::cleanPath(data.filePath("regime-map")) + "/"),
              "a regime map makes its run folder there too: " + mapRoot);
        const QStringList beside = QDir(designs).entryList(QDir::AllEntries | QDir::NoDotAndDotDot);
        check(beside == QStringList{"elliptic-tube.fe"}, "nothing appears beside the design: " + beside.join(", "));
        // Only the two folders this route made; rmdir refuses one that is not empty.
        for (const auto &name : added) QDir(data.filePath("critical-fill")).rmdir(name);
        if (!mapRoot.isEmpty()) QDir().rmdir(mapRoot);
    }

    // ---- FIX-182 and FIX-183: Browser check boxes and tank wall, across system theme changes ----
    {
        using namespace Fluid;
        auto d = FluidDesign::empty();
        d.units.system = "dimensionless";
        Feature tank, gas;
        tank.id = "tank"; tank.name = "Tank"; tank.kind = FeatureKind::DomedTank; tank.role = Role::Wall;
        tank.dims = {{"radius", "1"}, {"length", "0"}, {"low_aspect", "1"}, {"high_aspect", "1"}, {"wall", "0"}};
        gas.id = "gas"; gas.name = "Gas"; gas.kind = FeatureKind::Sphere; gas.role = Role::Gas;
        gas.fluid = d.fluids[1].id; gas.dims = {{"radius", "0.4"}};
        d.features = {tank, gas};
        shell.applyDesignEdit(d, "Tank and gas");
        shell.runDesignAction("design.limit_search");
        QTest::qWait(600);
        auto *tree = shell.browser->tree();
        QTreeWidgetItem *rows[2] = {};
        auto findRows = [&] {
            rows[0] = rows[1] = nullptr;
            for (QTreeWidgetItemIterator it(tree); *it; ++it)
                for (int i = 0; i < 2; ++i)
                    if ((*it)->data(0, Qt::UserRole).toString() == d.features[i].id) rows[i] = *it;
        };
        auto luma = [](const QColor &c) { return 0.299 * c.red() + 0.587 * c.green() + 0.114 * c.blue(); };
        const auto before = QGuiApplication::styleHints()->colorScheme();
        for (const bool light : {false, true, false}) {
            QGuiApplication::styleHints()->setColorScheme(light ? Qt::ColorScheme::Light : Qt::ColorScheme::Dark);
            QTest::qWait(400);
            const QString name = light ? "light" : "dark";
            const auto &t = Theme::tokens(Theme::current());
            check((Theme::current() == Theme::Scheme::Light) == light, "the system theme is " + name);
            findRows();
            // Off-desktop native screen grabs can be blank (FIX-749). Render the window as above.
            // A checked box and an unchecked one, as the user sees them.
            for (int state = 0; state < 2; ++state) {
                if (!rows[1]) break;
                rows[1]->setCheckState(0, state ? Qt::Unchecked : Qt::Checked);
                QTest::qWait(100);
                findRows();
                if (!rows[1]) break;
                const QImage image = shell.grab().toImage();
                const double dpr = shell.devicePixelRatioF();
                const QRect cell = tree->visualRect(tree->indexFromItem(rows[1]));
                const QPoint corner = tree->viewport()->mapTo(&shell, cell.topLeft());
                const int side = tree->style()->pixelMetric(QStyle::PM_IndicatorWidth, nullptr, tree);
                // Inside the frame of the box, which Fusion insets by up to 3 px and centres in the row.
                const QRect box(corner.x() + 5, corner.y() + (cell.height() - side) / 2 + 2, side - 5, side - 4);
                int base = 0, mark = 0, all = 0;
                for (int y = int(box.top() * dpr); y < int((box.bottom() + 1) * dpr); ++y)
                    for (int x = int(box.left() * dpr); x < int((box.right() + 1) * dpr); ++x, ++all) {
                        const double v = luma(image.pixelColor(x, y));
                        base += qAbs(v - luma(t.panel)) < 30;
                        mark += qAbs(v - luma(t.panel)) > 100;
                    }
                const QString seen = QString(" (%1 base, %2 mark of %3 px)").arg(base).arg(mark).arg(all);
                if (state) {
                    // The row of pixels across the left side of the box: its frame must show, or the empty box cannot be seen.
                    double frame = 0;
                    const int row = int((box.top() + box.height() / 2) * dpr);
                    for (int x = int(corner.x() * dpr); x < int(box.left() * dpr); ++x)
                        frame = qMax(frame, qAbs(luma(image.pixelColor(x, row)) - luma(image.pixelColor(int(box.center().x() * dpr), row))));
                    check(frame > 60, name + QString(": an unchecked Browser box has a visible frame (by %1 of 255)").arg(frame, 0, 'f', 1));
                    if (light) image.copy(QRectF(corner.x() * dpr - 8, corner.y() * dpr - 30 * dpr, 140 * dpr, 60 * dpr).toRect()).save(out.filePath("box-light.png"));
                    else image.copy(QRectF(corner.x() * dpr - 8, corner.y() * dpr - 30 * dpr, 140 * dpr, 60 * dpr).toRect()).save(out.filePath("box-dark.png"));
                }
                if (state) check(base > all * 0.8, name + ": an unchecked Browser box has the panel's fill" + seen);
                else check(base > all / 4 && mark > all / 20, name + ": a checked Browser box shows its mark on the panel's fill" + seen);
            }
            if (rows[1]) rows[1]->setCheckState(0, Qt::Checked);
            QTest::qWait(200);
            // FIX-437: the coloured icons beside the names, right of the check box.
            const QImage screen = shell.grab().toImage();
            findRows();
            for (int i = 0; i < 2; ++i) {
                if (!rows[i]) continue;
                const QRect cell = tree->visualRect(tree->indexFromItem(rows[i]));
                const int side = tree->iconSize().isValid() ? tree->iconSize().width() : tree->style()->pixelMetric(QStyle::PM_SmallIconSize, nullptr, tree);
                const int left = tree->style()->pixelMetric(QStyle::PM_IndicatorWidth, nullptr, tree) + 6;
                const double c = contrastIn(screen, QRect(tree->viewport()->mapTo(&shell, cell.topLeft()) + QPoint(left, 2), QSize(side, cell.height() - 4)));
                check(c >= 3, name + QString(": the %1 icon in the Browser has contrast %2 (at least 3)").arg(rows[i]->text(0)).arg(c, 0, 'f', 1));
            }
            int upper = 0, lower = 0, solid = 0;
            for (const auto &s : shell.viewport->designScene().triangles) {
                if (s.feature != "tank") continue;
                ++(s.p[0][2] + s.p[1][2] + s.p[2][2] > 0 ? upper : lower);
                solid += s.rgba[3] > 0.5f;
            }
            check(upper > 0 && lower > 0 && !solid,
                  name + QString(": both halves of the tank wall are translucent (%1 and %2 triangles, %3 opaque)")
                             .arg(upper).arg(lower).arg(solid));
            // A framebuffer that is not opaque lets the window behind it through, which overflows bright colours.
            const QImage frame = shell.viewport->grabFramebuffer();
            int through = 0;
            for (int y = 0; y < frame.height(); y += 2)
                for (int x = 0; x < frame.width(); x += 2) through += qAlpha(frame.pixel(x, y)) != 255;
            // The wall must stand out from the bare viewport, sampled halfway between gas and rim, above the rim's circle.
            QPointF top, bare(4, 4);
            const double wall[3] = {0, 0, 0.75};
            double difference = 0;
            if (shell.viewport->projectPoint(wall, &top)) {
                const double dpr = shell.viewport->devicePixelRatioF();
                auto mean = [&](QPointF at) {
                    double sum = 0;
                    for (int y = -6; y <= 6; ++y)
                        for (int x = -6; x <= 6; ++x) sum += luma(frame.pixelColor((at * dpr).toPoint() + QPoint(x, y)));
                    return sum / 169;
                };
                difference = mean(top) - mean(bare * 3);
            }
            check(difference > 25, name + QString(": the wall stands out from the viewport (by %1 of 255)").arg(difference, 0, 'f', 1));
            check(!frame.isNull() && !through, name + QString(": the window does not show through the translucent wall (%1 px)").arg(through));
            check(Verify::captureWindow(&shell, out, "tank-" + name), name + ": window captured");
        }
        QGuiApplication::styleHints()->setColorScheme(before);
        QTest::qWait(200);
    }
    // FIX-456: the two texts of an empty sweep plot stand apart at any width.
    for (int width : {140, 240, 320, 700}) {
        Fluid::SweepPlot empty;
        empty.setLengthUnitLabel("RD");
        empty.setRows({}, 2);
        empty.resize(width, qMax(300, empty.minimumHeight()));
        empty.grab().save(out.filePath(QString("sweep-empty-%1.png").arg(width)));
        const QRectF a = empty.property("captionRect").toRectF(), b = empty.property("emptyRect").toRectF();
        const int text = empty.fontMetrics().boundingRect(QRect(0, 0, width - 16, 10000), Qt::TextWordWrap,
                                                          "Valid post-push ranges; hollow = failed; amber = incomplete").height();
        check(b.isValid() && b.top() >= a.top() + text && b.bottom() <= empty.height(),
              QString("FIX-456 empty sweep plot %1 px wide: caption to %2, next text %3 to %4 of %5")
                  .arg(width).arg(a.top() + text).arg(b.top()).arg(b.bottom()).arg(empty.height()));
    }
    // FIX-455: the sweep status shows its whole wrapped text in a narrow panel.
    shell.fluidSweepStatus = "Starting shape 1/2: W4 ring — running\nPrivate seed sweep running; Stop cancels only its owned child.\n"
                             "Stage: solving\nElapsed: 4 s\nLast progress: 0 s ago";
    shell.fluidResultsTab = 1;
    shell.showDesignPanel("Results");
    shell.renderDesignPanels();
    shell.designResultsDock->show();
    shell.designResultsDock->raise();
    for (int width : {260, 320, 420}) {
        shell.resizeDocks({shell.designResultsDock}, {width}, Qt::Horizontal);
        QTest::qWait(150);
        const auto label = shell.findChild<QLabel *>("fluidSweepStatus");
        check(label && label->isVisible() && label->height() >= label->heightForWidth(label->width()),
              QString("FIX-455 the sweep status is whole in a %1 px panel: %2 of %3 px").arg(shell.designResultsDock->width())
                  .arg(label ? label->height() : 0).arg(label ? label->heightForWidth(label->width()) : 0));
    }
    check(Verify::captureWindow(&shell, out, "sweep-status"), "sweep status captured");
    return finish();
}
