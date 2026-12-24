// Route --verify-early-fixes: the original cases of FIX-001, 017, 018, 019, 020 and 028.
// The routes that first covered them assert keyboard focus, so the runner runs them alone and in front.
// This one needs no focus and no OS input and can run beside other routes.
#include "assist/agentoverlay.h"
#include "assist/chatqueue.h"
#include "engine.h"
#include "fluid/criticalfillpanel.h"
#include "fluid/regimepanel.h"
#include "ide/editorworkspace.h"
#include "ide/feeditor.h"
#include "ide/findbar.h"
#include "shell.h"
#include "tutorial/card.h"
#include "tutorial/coach.h"
#include "tutorial/player.h"
#include "verifycapture.h"
#include <QAction>
#include <QDir>
#include <QDockWidget>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QLineEdit>
#include <QPushButton>
#include <QStandardPaths>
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
    return finish();
}
