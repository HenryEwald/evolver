// D-297 Task 12: the Learn window in the real shell. Each way in (button,
// Help > Learn, its shortcut and evolver-learn: links) opens the right page at
// 1400 and 760 px; the window is not modal, keeps its page and geometry, and
// Esc closes it and gives focus back. Nothing here sends an engine command.
#include "appsettings.h"
#include "assist/chatpanel.h"
#include "commandhistory.h"
#include "engine.h"
#include "help/helpcard.h"
#include "help/helpfilter.h"
#include "learn/learnwindow.h"
#include "learn/link.h"
#include "shell.h"
#include "theme.h"
#include "tutorial/player.h"
#include "verify_learnwalk.h"
#include "verifycapture.h"

#include <QAction>
#include <QDir>
#include <QElapsedTimer>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMenuBar>
#include <QStackedWidget>
#include <QTextStream>
#include <QToolButton>
#include <QtTest/QTest>

int verifyLearn(Shell &shell, Engine &engine, const QString &directory)
{
    QDir().mkpath(directory);
    const QDir out(QFileInfo(directory).absoluteFilePath());
    QFile checks(out.filePath("checks.txt"));
    if (!checks.open(QIODevice::WriteOnly | QIODevice::Text)) return 2;
    QTextStream log(&checks);
    bool passed = true;
    auto check = [&](bool ok, const QString &what) { passed &= ok; log << (ok ? "PASS " : "FAIL ") << what << '\n'; log.flush(); };
    auto wait = [](auto done, int limit) {
        QElapsedTimer clock;
        clock.start();
        while (!done() && clock.elapsed() < limit) QTest::qWait(20);
        return done();
    };
    check(wait([&] { return engine.ready && !engine.busy() && engine.haveState; }, 30000), "real engine ready");
    shell.resize(1400, 900);
    QTest::qWait(300);
    const int commands = shell.historyRecords.size();

    auto button = shell.findChild<QToolButton *>("learnButton"), agent = shell.findChild<QToolButton *>("agentChip");
    auto action = shell.findChild<QAction *>("learnOpen");
    check(button && button->isVisible() && agent && button->mapTo(&shell, QPoint()).x() < agent->mapTo(&shell, QPoint()).x()
              && button->text() == "Learn", "the Learn button stands before Agent");
    bool inHelp = false;
    for (auto a : shell.menuBar()->actions())
        if (a->menu() && a->text().remove('&') == "Help") inHelp = a->menu()->actions().contains(action);
    check(action && inHelp && action->shortcut() == QKeySequence("Ctrl+Alt+G"), "Help > Learn has Ctrl+Alt+G");
    int sharing = 0;
    for (auto a : shell.findChildren<QAction *>()) sharing += a->shortcuts().contains(QKeySequence("Ctrl+Alt+G"));
    check(sharing == 1, "no other action uses Ctrl+Alt+G");
    if (!button || !action) { log << "RESULT FAIL\n"; return 1; }

    check(!shell.learnWindow, "the window is not built before its first use");
    shell.input->setFocus();
    button->click();
    auto *window = shell.learnWindow;
    check(window && window->isVisible() && window->objectName() == "learnWindow" && window->currentPage() == "home",
          "the first opening shows Home");
    if (!window) { log << "RESULT FAIL\n"; return 1; }
    check(window->size() == QSize(1080, 720) && window->minimumSize() == QSize(760, 520), "default and smallest size");
    check(!window->isModal() && window->windowModality() == Qt::NonModal && shell.isEnabled(), "the main window stays usable");
    auto rail = window->findChild<QListWidget *>("learnRail");
    auto stack = window->findChild<QStackedWidget *>("learnPages");
    auto search = window->findChild<QLineEdit *>("learnSearch");
    check(rail && stack && search && rail->count() == Learn::pages().size() && stack->count() == rail->count(),
          "rail, pages and search are there");
    if (!rail || !stack || !search) { log << "RESULT FAIL\n"; return 1; }
    check(window->focusWidget() == search, "search has the focus");

    auto escape = [&](const QString &name) {
        QTest::keyClick(window->focusWidget() ? window->focusWidget() : window, Qt::Key_Escape);
        check(window->isHidden() && shell.focusWidget() == shell.input, "Esc closes and focus returns: " + name);
    };
    escape("first opening");

    for (int width : {1400, 760}) {
        const QString at = QString(" at %1 px").arg(width);
        shell.resize(width, 900);   // no narrower than the main window allows
        QTest::qWait(200);
        log << "main window " << shell.width() << " px for " << width << '\n';
        check(button->isVisible() && shell.rect().contains(QRect(button->mapTo(&shell, QPoint()), button->size())),
              "the Learn button is inside the main window" + at);
        Verify::captureWindow(&shell, out, QString("shell-%1").arg(width));
        window->resize(width, 720);
        // Each way in, from another page than the one it should show.
        struct Way { QString name; std::function<void()> go; QString page, id; };
        QList<Way> ways = {
            {"button", [&] { button->click(); }, "fix", {}},
            {"Help > Learn", [&] { action->trigger(); }, "fix", {}},
            {"lesson link", [&] { shell.openLearnLink("evolver-learn:design-tour"); }, "tools", "design-tour"},
            {"problem link", [&] { shell.openLearnLink("evolver-learn:aae518-project5-course"); }, "problems", "aae518-project5-course"},
            {"control link", [&] { shell.openLearnLink("evolver-learn:control/global.agentChip"); }, "tools", "global.agentChip"},
            {"chat link", [&] { Assist::openChatLink(shell, "evolver-learn:page/topics"); }, "topics", {}},
            {"tutorial step link", [&] { shell.tutorial->openUrl("evolver-learn:page/mine"); }, "mine", {}},
            {"help card link", [&] { shell.controlHelp->openUrl("evolver-learn:page/problems"); }, "problems", {}},
            {"showLearn with an id alone", [&] { shell.showLearn({}, "evolve-first-run"); }, "tools", "evolve-first-run"}};
        for (const auto &p : Learn::pages())
            ways << Way{"page link " + p.id, [&shell, id = p.id] { shell.openLearnLink("evolver-learn:page/" + id); }, p.id, {}};
        for (const auto &way : ways) {
            shell.showLearn("fix");
            window->hide();
            shell.input->setFocus();
            way.go();
            QTest::qWait(30);
            check(window->isVisible() && window->width() == width && window->currentPage() == way.page
                      && window->currentId() == way.id && Learn::pages()[stack->currentIndex()].id == way.page,
                  way.name + " opens " + way.page + at);
            escape(way.name + at);
        }
        shell.showLearn("problems", "aae518-project5-course");
        QTest::qWait(80);
        bool named = true, fits = true;
        for (int i = 0; i < rail->count(); ++i) {
            const auto *item = rail->item(i);
            const auto &title = Learn::pages()[i].title;
            named &= item->data(Qt::AccessibleTextRole).toString() == title
                     && (width < 900 ? item->text().isEmpty() && item->toolTip() == title : item->text() == title);
            const QRect r = rail->visualItemRect(item);
            fits &= !item->icon().isNull() && r.width() >= rail->iconSize().width() && rail->viewport()->rect().contains(r);
        }
        check(window->compactRail() == (width < 900) && named && fits, "rail shows " + QString(width < 900 ? "icons only" : "icons and names") + at);
        for (int theme : {1, 2}) {
            if (auto scheme = shell.findChild<QAction *>("themeScheme" + QString::number(theme))) scheme->trigger();
            QTest::qWait(120);
            bool recoloured = true;
            for (int i = 0; i < rail->count(); ++i)
                recoloured &= rail->item(i)->icon().pixmap(18, 18).toImage() == Theme::icon(Learn::pages()[i].icon).pixmap(18, 18).toImage();
            const auto lens = search->actions();
            for (auto a : lens)
                if (a->property("themeIcon").toString() == "search")
                    recoloured &= a->icon().pixmap(18, 18).toImage() == Theme::icon("search").pixmap(18, 18).toImage();
            check(recoloured, QString("icons follow the %1 theme").arg(theme == 1 ? "dark" : "light") + at);
            Verify::captureWindow(window, out, QString("learn-%1-%2").arg(width).arg(theme == 1 ? "dark" : "light"));
        }
        window->hide();
    }

    shell.showLearn("topics");
    const auto before = window->currentPage();
    check(shell.openLearnLink("evolver-learn:no-such-lesson") && window->currentPage() == before,
          "an unknown target is refused inside the app");
    check(!shell.openLearnLink("https://example.com") && !shell.openLearnLink("evolver-settings:theme"), "other links pass through");
    const auto rich = Help::HelpCard::richText("See [the tour](evolver-learn:design-tour) and [a page](https://example.com)");
    check(rich.contains("<a href=\"evolver-learn:design-tour\">the tour</a>") && !rich.contains("href=\"https"),
          "help text turns an evolver-learn: link into a link");
    rail->setCurrentRow(1);
    check(window->currentPage() == "tools" && stack->currentIndex() == 1, "the rail changes the page");
    window->resize(1000, 640);
    window->hide();
    check(!appSettings().value("learn/geometry").toByteArray().isEmpty(), "closing saves learn/geometry");
    {
        Learn::LearnWindow again(&shell);
        check(again.size() == QSize(1000, 640) && again.currentPage() == "home", "a new window takes the saved size");
    }
    shell.showLearn();
    check(window->currentPage() == "tools", "it opens again at the last page");
    window->hide();
    check(shell.historyRecords.size() == commands, "no command was sent");
    log << (passed ? "RESULT PASS\n" : "RESULT FAIL\n");
    return passed ? 0 : 1;
}
