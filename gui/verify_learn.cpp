// D-297 Task 12: the Learn window in the real shell. Each way in (button,
// Help > Learn, its shortcut and evolver-learn: links) opens the right page at
// 1400 and 760 px; the window is not modal, keeps its page and geometry, and
// Esc closes it and gives focus back. Nothing here sends an engine command.
#include "appsettings.h"
#include "assist/chatpanel.h"
#include "automation.h"
#include "commandhistory.h"
#include "engine.h"
#include "feedback.h"
#include "fluid/checkspanel.h"
#include "help/controlhelp.h"
#include "help/controllocator.h"
#include "help/helpcard.h"
#include "help/helpfilter.h"
#include "ide/editorworkspace.h"
#include "ide/feeditor.h"
#include "ide/problemspanel.h"
#include "learn/learncard.h"
#include "learn/learndetail.h"
#include "learn/learnpages.h"
#include "actions.h"
#include "learn/learnresults.h"
#include "learn/learnwindow.h"
#include "learn/levelbadge.h"
#include "learn/link.h"
#include "learn/progress.h"
#include "shell.h"
#include "theme.h"
#include "tutorial/card.h"
#include "tutorial/player.h"
#include "verify_learnaccess.h"
#include "verify_learnwalk.h"
#include "verifycapture.h"

#include <QAction>
#include <QApplication>
#include <QDir>
#include <QDockWidget>
#include <QElapsedTimer>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QLabel>
#include <QMenuBar>
#include <QScrollArea>
#include <QScrollBar>
#include <QStackedWidget>
#include <QStatusBar>
#include <QPainter>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QRadioButton>
#include <QTextStream>
#include <QTimer>
#include <QToolButton>
#include <QTreeWidget>
#include <QtTest/QTest>

// No card in `in` cuts its text; the log names those that do.
static bool cardsWhole(QWidget *in, QTextStream &log)
{
    bool whole = true;
    for (auto b : in->findChildren<QAbstractButton *>()) {
        if (!b->isVisible() || !dynamic_cast<Learn::Card *>(b)) continue;
        for (auto label : b->findChildren<QLabel *>()) {
            if (label->isHidden()) continue;
            const int need = label->wordWrap() ? label->heightForWidth(label->width()) : label->sizeHint().height();
            const bool ok = label->height() >= need && label->geometry().right() < b->width() && label->geometry().bottom() < b->height()
                            && (label->wordWrap() || label->width() >= label->sizeHint().width());
            if (!ok) log << "cut: " << b->objectName() << " \"" << label->text() << "\"\n";
            whole &= ok;
        }
    }
    return whole;
}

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
    const auto access = [&] { verifyLearnAccess(shell, engine, out, [&](bool ok, const QString &what) { check(ok, what); return ok; }); };
    if (qEnvironmentVariable("EVOLVER_LEARN_ONLY") == "access") {   // for other scales; the route runs all
        access();
        log << (passed ? "RESULT PASS\n" : "RESULT FAIL\n");
        return passed ? 0 : 1;
    }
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
    check(!Learn::bundledBuilt(), "the start builds no tutorial index");
    shell.input->setFocus();
    QElapsedTimer opening;
    opening.start();
    button->click();
    auto *window = shell.learnWindow;
    if (window) window->repaint();
    const double firstOpening = double(opening.nsecsElapsed()) / 1e6;
    log << QString("MEASURED first opening: %1 ms\n").arg(firstOpening, 0, 'f', 1);
    check(firstOpening < 300, QString("the first opening takes under 300 ms: %1 ms").arg(firstOpening, 0, 'f', 1));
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
    // Typing at once, before the idle time that loads the manual, then on.
    double longest = 0;
    QStringList keys;
    for (const char c : QByteArray("how do i use hessian")) {
        QElapsedTimer clock;
        clock.start();
        QTest::keyClick(search, c);
        window->repaint();
        const double took = double(clock.nsecsElapsed()) / 1e6;
        keys << QString::number(took, 'f', 1);
        longest = qMax(longest, took);
    }
    log << "MEASURED each key, ms: " << keys.join(' ') << '\n';
    check(longest < 50, QString("each key takes under 50 ms: %1 ms").arg(longest, 0, 'f', 1));
    check(wait([&] {
              const auto &matches = window->results()->matches();
              return !matches.isEmpty() && matches.last().kind == Learn::Match::Manual;
          }, 5000), "the manual's rows follow without another key: " + QString::number(window->results()->matches().size()));
    search->clear();
    if (qEnvironmentVariable("EVOLVER_LEARN_ONLY") == "speed") {
        double file = 0;   // a key may wait for one file of the manual that is being loaded
        for (auto manual = Ide::ManualIndex::begin(Actions::documentationRoot()); !manual.complete();) {
            QElapsedTimer clock;
            clock.start();
            manual.loadNext();
            file = qMax(file, double(clock.nsecsElapsed()) / 1e6);
        }
        log << QString("MEASURED slowest manual file: %1 ms\n").arg(file, 0, 'f', 1);
        for (int row = 1; row < rail->count(); ++row)
            for (int again = 0; again < 2; ++again) {
                rail->setCurrentRow(0);
                window->repaint();
                QElapsedTimer clock;
                clock.start();
                rail->setCurrentRow(row);
                window->repaint();
                log << QString("MEASURED page %1, %2 time: %3 ms\n").arg(window->currentPage(), again ? "second" : "first")
                           .arg(double(clock.nsecsElapsed()) / 1e6, 0, 'f', 1);
            }
        log << (passed ? "RESULT PASS\n" : "RESULT FAIL\n");
        return passed ? 0 : 1;
    }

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

    // Task 13: Home for a new user, then with one unfinished and one finished tutorial.
    Learn::progress().resetAll();
    const auto &index = Learn::bundled();
    auto home = window->findChild<QWidget *>("learnHome");
    auto homeScroll = window->findChild<QScrollArea *>("learnHomeScroll");
    auto resume = window->findChild<QPushButton *>("learnContinue");
    auto area = window->findChild<QWidget *>("learnContinueArea"), next = window->findChild<QWidget *>("learnNext");
    auto cards = [&](QWidget *in) {
        QList<Learn::LessonCard *> list;
        for (auto b : in->findChildren<QAbstractButton *>())
            if (auto card = dynamic_cast<Learn::LessonCard *>(b); card && card->isVisible()) list << card;
        return list;
    };
    auto cardFor = [&](const QString &id) -> Learn::LessonCard * {
        for (auto card : cards(home)) if (card->lessonId() == id && !next->isAncestorOf(card)) return card;
        return nullptr;
    };
    check(home && homeScroll && resume && area && next, "Home has its parts");
    if (!home || !homeScroll || !resume || !area || !next) { log << "RESULT FAIL\n"; return 1; }
    auto uncut = [&](QWidget *in) { return cardsWhole(in, log); };
    auto picture = [&](const QString &state) {
        for (int width : {1400, 1080, 760}) {
            window->resize(width, 720);
            QTest::qWait(60);
            const QString at = QString(" (%1, %2 px)").arg(state).arg(width);
            check(homeScroll->horizontalScrollBar()->maximum() == 0 && home->width() <= homeScroll->viewport()->width(),
                  "Home needs no horizontal scroll bar" + at);
            QSet<int> lefts;
            for (auto b : home->findChildren<QAbstractButton *>())
                if (b->isVisible() && b->objectName().startsWith("learnWay_")) lefts << b->x();
            const bool whole = uncut(home);
            check(lefts.size() >= 2 && lefts.size() <= 4 && lefts.size() == Learn::CardGrid::columnsFor(home->contentsRect().width() - 8),
                  QString("cards stand in %1 columns").arg(lefts.size()) + at);
            check(whole, "no card cuts its text" + at);
            if (width == 1080) continue;
            for (int theme : {1, 2}) {
                if (auto scheme = shell.findChild<QAction *>("themeScheme" + QString::number(theme))) scheme->trigger();
                QTest::qWait(120);
                const QString name = QString("home-%1-%2-%3").arg(state).arg(width).arg(theme == 1 ? "dark" : "light");
                Verify::captureWindow(window, out, name);
                homeScroll->verticalScrollBar()->setValue(homeScroll->verticalScrollBar()->maximum());
                QTest::qWait(30);
                Verify::captureWindow(window, out, name + "-end");
                homeScroll->verticalScrollBar()->setValue(0);
            }
        }
    };
    shell.showLearn("home");
    QTest::qWait(60);
    const Learn::Topic *startHere = nullptr;
    for (const auto &t : index.topics()) if (t.id == "start") startHere = &t;
    QStringList shown;
    bool plain = true;
    for (auto card : cards(home)) {
        shown << card->lessonId();
        plain &= card->stateText().isEmpty() && card->objectName() == "learnCard_" + card->lessonId() && !card->accessibleName().isEmpty();
    }
    check(startHere && shown == startHere->lessons && plain, "a new user sees the Start here topic, with no state on its cards");
    check(!area->isVisible() && !next->isVisible(), "a new user has nothing to continue and no next tutorial");
    int tools = 0, problems = 0, topics = 0;
    for (const auto &e : index.entries()) { tools += e.category == "tool"; problems += e.category == "problem"; }
    for (const auto &t : index.topics()) topics += !t.lessons.isEmpty();
    auto countOf = [&](const QString &page) {
        auto way = home->findChild<QAbstractButton *>("learnWay_" + page);
        auto label = way ? way->findChild<QLabel *>("learnWayCount") : nullptr;
        return label ? label->text().section(' ', 0, 0) : QString();
    };
    check(countOf("tools") == QString::number(tools) && countOf("problems") == QString::number(problems)
              && countOf("topics") == QString::number(topics) && !countOf("fix").isEmpty(), "the four ways in show their counts");
    for (const QString page : {"tools", "problems", "topics", "fix"}) {
        shell.showLearn("home");
        auto way = home->findChild<QAbstractButton *>("learnWay_" + page);
        if (way) { way->setFocus(); QTest::keyClick(way, Qt::Key_Return); }
        check(window->currentPage() == page, "Enter on a way in opens " + page);
    }
    shell.showLearn("home");
    picture("new");

    auto record = [&](const QString &id, int step, bool finished, const QString &at) {
        const auto *e = index.find(id);
        Learn::progress().save(id, QJsonObject{{"lesson", id}, {"content_version", e->contentVersion}, {"step", e->stepIds.value(step)},
                                               {"finished", finished}, {"saved_at", at}});
    };
    record("evolve-first-run", 0, true, "2026-12-28T10:00:00.000Z");
    record("evolve-predict", 2, false, "2026-12-28T11:00:00.000Z");
    QTest::qWait(60);
    const auto *unfinished = index.find("evolve-predict");
    const QString stepText = QString("Step 3 of %1").arg(unfinished->steps);
    auto done = cardFor("evolve-first-run"), started = cardFor("evolve-predict"), untouched = cardFor("design-tour");
    check(done && started && untouched && done->stateText() == "Finished" && started->stateText() == stepText && untouched->stateText().isEmpty(),
          "an open Home follows progress: Finished, " + stepText + " and nothing");
    auto note = window->findChild<QLabel *>("learnContinueNote");
    check(area->isVisible() && note && note->text().startsWith(stepText) && resume->accessibleName() == "Continue " + unfinished->title,
          "Continue offers the unfinished tutorial");
    const auto nextCards = cards(next);
    const auto *follows = index.after("evolve-predict", {"evolve-first-run"});
    check(next->isVisible() && follows && nextCards.size() == 1 && nextCards[0]->lessonId() == follows->id,
          "Next for you follows the tutorial being continued");
    picture("used");

    // Task 14: Tools and Problems, with every filter against the index.
    auto shownIn = [&](QWidget *page) {
        QStringList ids;
        for (auto section : page->findChildren<QWidget *>("learnSection"))
            if (section->isVisible()) for (auto card : cards(section)) ids << card->lessonId();
        return ids;
    };
    auto choose = [&](QWidget *page, const QString &filter, const QString &value) {
        auto b = page->findChild<QToolButton *>(filter + "_" + value);
        if (b && b->isVisible()) QTest::mouseClick(b, Qt::LeftButton);
        return b && b->isChecked();
    };
    const QStringList levels = {"", "basic", "intermediate", "advanced"};
    for (const QString pageId : {"tools", "problems"}) {
        const bool isTools = pageId == "tools";
        const QString category = isTools ? "tool" : "problem";
        shell.showLearn(pageId);
        QTest::qWait(60);
        auto page = window->findChild<QWidget *>(isTools ? "learnTools" : "learnProblems");
        check(page && page->isVisible() && bool(page->findChild<QWidget *>("learnFilterWorkspace")) == isTools, pageId + " has its filters");
        if (!page) continue;
        auto none = page->findChild<QWidget *>("learnFilterNone");
        for (const QString &workspace : isTools ? QStringList{"", "Evolve", "Design", "Editor"} : QStringList{""})
            for (int level = 0; level < 4; ++level) {
                const bool set = (!isTools || choose(page, "learnFilterWorkspace", workspace)) && choose(page, "learnFilterLevel", QString::number(level));
                QTest::qWait(20);
                QStringList expected;
                bool counts = true;
                for (const auto &group : index.groups(category)) {
                    int n = 0;
                    for (const auto &e : index.entries())
                        if (e.category == category && e.group == group && (workspace.isEmpty() || e.workspace == workspace)
                            && (!level || e.level == levels[level])) { expected << e.id; ++n; }
                    for (auto section : page->findChildren<QWidget *>("learnSection"))
                        if (section->property("group").toString() == group)
                            counts &= section->isVisible() == (n > 0)
                                      && section->findChild<QLabel *>("learnSectionCount")->text() == QString::number(n);
                }
                check(set && counts && shownIn(page) == expected && none->isVisible() == expected.isEmpty(),
                      QString("%1 filtered by \"%2\" and level %3 shows the %4 of the index").arg(pageId, workspace).arg(level).arg(expected.size()));
            }
        // Every workspace and level has a tutorial since Task 61, so no filter here is empty.
        if (isTools) choose(page, "learnFilterWorkspace", "Editor");
        choose(page, "learnFilterLevel", isTools ? "3" : "1");
        const auto filtered = shownIn(page);
        shell.showLearn("topics");
        window->hide();
        shell.showLearn(pageId);
        QTest::qWait(30);
        check(!filtered.isEmpty() && shownIn(page) == filtered && !none->isVisible(), pageId + " keeps its filters after another page and a close");
        Verify::captureWindow(window, out, pageId + (isTools ? "-none" : "-basic"));
        if (isTools) {
            auto clear = page->findChild<QPushButton *>("learnFilterClear");
            clear->setFocus();
            QTest::keyClick(clear, Qt::Key_Return);
        } else {
            choose(page, "learnFilterLevel", "0");
            page->findChild<QToolButton *>("learnFilterLevel_0")->setFocus();
        }
        QTest::qWait(30);
        int all = 0;
        for (const auto &e : index.entries()) all += e.category == category;
        check(all && shownIn(page).size() == all && !none->isVisible() && window->isVisible()
                  && qobject_cast<QToolButton *>(window->focusWidget()), pageId + (isTools ? ": Clear shows all and leaves the focus on a filter" : ": All shows every problem again"));
        QTest::keyClick(window->focusWidget(), Qt::Key_Right);
        check(shownIn(page).size() < all, pageId + ": an arrow key moves the choice");
        choose(page, isTools ? "learnFilterWorkspace" : "learnFilterLevel", isTools ? "" : "0");
        if (isTools) {
            QTest::mouseClick(page->findChild<QPushButton *>("learnFindControl"), Qt::LeftButton);
            check(window->focusWidget() == search, "Find a control goes to the search field");
        }
        auto scroll = page->findChild<QScrollArea *>(page->objectName() + "Scroll");
        for (int width : {1400, 760}) {
            window->resize(width, 720);
            QTest::qWait(60);
            bool inside = true;
            for (auto b : page->findChildren<QAbstractButton *>())
                if (b->isVisible() && b->objectName().startsWith("learnFi"))
                    inside &= page->rect().contains(QRect(b->mapTo(page, QPoint()), b->size())) && b->width() >= b->sizeHint().width();
            check(window->width() == width && inside && scroll->horizontalScrollBar()->maximum() == 0 && uncut(page),
                  pageId + QString(" fits at %1 px").arg(width));
            for (int theme : {1, 2}) {
                if (auto scheme = shell.findChild<QAction *>("themeScheme" + QString::number(theme))) scheme->trigger();
                QTest::qWait(120);
                const QString name = theme == 1 ? "dark" : "light";
                bool follows = true;
                for (int level = 1; level < 4; ++level)
                    follows &= page->findChild<QToolButton *>("learnFilterLevel_" + QString::number(level))->icon().pixmap(Learn::LevelIcon).toImage()
                               == Learn::levelIcon(level).pixmap(Learn::LevelIcon).toImage();
                if (!isTools)
                    for (auto card : cards(page)) {
                        const auto picture = card->findChildren<QLabel *>().value(0)->pixmap();
                        const auto wanted = Theme::drawing(index.find(card->lessonId())->icon, Learn::Card::DrawingSize, card->devicePixelRatioF());
                        follows &= !wanted.isNull() && picture.toImage() == wanted.toImage();
                    }
                check(follows, pageId + QString(" pictures follow the %1 theme at %2 px").arg(name).arg(width));
                Verify::captureWindow(window, out, QString("%1-%2-%3").arg(pageId).arg(width).arg(name));
            }
        }
    }
    // Task 15: Topics, Fix something and My tutorials. The path and the rows are
    // also checked on pages of their own, with more tutorials than are written yet.
    auto lessonFile = [](const QString &id, const QString &title, const QString &summary, const QJsonObject &fields) {
        const QJsonObject read{{"kind", "read"}, {"title", "Read this"}, {"text", "Some text."}, {"workspace", "Evolve"}};
        QJsonObject o{{"format_version", 3}, {"kind", "evolver-tutorial"}, {"id", id}, {"title", title}, {"summary", summary},
                      {"objective", "Read two steps."}, {"modules", QJsonArray{"a", "b"}}, {"library", QJsonObject{{"a", read}, {"b", read}}}};
        for (auto it = fields.begin(); it != fields.end(); ++it) o.insert(it.key(), it.value());
        return QJsonDocument(o).toJson();
    };
    auto inThemes = [&](QWidget *of, const QString &name) {
        for (int theme : {1, 2}) {
            if (auto scheme = shell.findChild<QAction *>("themeScheme" + QString::number(theme))) scheme->trigger();
            QTest::qWait(120);
            Verify::captureWindow(of, out, name + (theme == 1 ? "-dark" : "-light"));
        }
    };
    auto stepsIn = [](QWidget *in) {
        QList<Learn::PathStep *> list;
        for (auto b : in->findChildren<QAbstractButton *>()) if (auto s = dynamic_cast<Learn::PathStep *>(b)) list << s;
        return list;
    };
    auto rowsIn = [](QWidget *in) {
        QList<Learn::LessonRow *> list;
        for (auto b : in->findChildren<QAbstractButton *>())
            if (auto r = dynamic_cast<Learn::LessonRow *>(b); r && r->isVisible()) list << r;
        return list;
    };
    using Mark = Learn::PathStep::Mark;
    // evolve-first-run is finished and evolve-predict is at step 3 (the records above).
    shell.showLearn("topics");
    QTest::qWait(60);
    auto topicsPage = window->findChild<QWidget *>("learnTopics");
    int listed = 0;
    for (const auto &t : index.topics()) {
        auto box = topicsPage->findChild<QWidget *>("learnTopic_" + t.id);
        check(bool(box) == !t.lessons.isEmpty(), "topic " + t.id + (box ? " is listed" : " has no tutorial yet and is left out"));
        if (!box) continue;
        ++listed;
        int done = 0;
        bool open = false, right = true;
        const auto steps = stepsIn(box);
        QStringList ids;
        for (auto s : steps) {
            ids << s->lessonId();
            const bool ticked = Learn::progress().finishedIds().contains(s->lessonId());
            right &= s->mark() == (ticked ? Mark::Finished : open ? Mark::Open : Mark::Next);
            open |= !ticked;
            done += ticked;
        }
        check(ids == t.lessons && right && box->findChild<QLabel *>("learnTopicDone")->text().startsWith(QString("%1 of %2 done").arg(done).arg(t.lessons.size())),
              QString("topic %1 shows its path in order with %2 done").arg(t.id).arg(done));
    }
    const auto startSteps = stepsIn(topicsPage->findChild<QWidget *>("learnTopic_start"));
    check(listed == topics && startSteps.size() > 2 && startSteps[0]->stateText() == "Finished" && startSteps[1]->stateText() == stepText
              && startSteps[2]->stateText().isEmpty() && startSteps[1]->accessibleDescription().contains("Next"),
          "the path says Finished, the step reached and what is next");
    record("evolve-predict", 0, true, "2026-12-28T12:00:00.000Z");
    QTest::qWait(60);
    check(startSteps[1]->mark() == Mark::Finished && startSteps[2]->mark() == Mark::Next && startSteps[2]->stateText() == "Next",
          "an open Topics page follows progress");
    bool bold = true;
    for (auto s : stepsIn(topicsPage))
        for (auto label : s->findChildren<QLabel *>())
            if (label->text() == s->accessibleName()) bold &= label->fontInfo().bold() == (s->mark() == Mark::Next);
    check(bold, "only the next tutorial has a bold title");
    auto topicsScroll = window->findChild<QScrollArea *>("learnTopicsScroll");
    for (int width : {1400, 760}) {
        window->resize(width, 720);
        QTest::qWait(60);
        bool tight = true;
        for (auto s : stepsIn(topicsPage)) {
            int need = 0;
            for (auto other : stepsIn(s->parentWidget())) need = qMax(need, other->heightForWidth(other->width()));
            tight &= s->height() == need;
        }
        check(tight, QString("the steps are no taller than their text at %1 px").arg(width));
        check(topicsScroll->horizontalScrollBar()->maximum() == 0 && uncut(topicsPage), QString("Topics fits at %1 px").arg(width));
        inThemes(window, QString("topics-%1").arg(width));
    }

    QHash<QString, QByteArray> files;
    QStringList paths;
    const QStringList longTitles = {"Shape a tank with a form", "Cut a cavity in a solid tank", "Spin a tank", "Choose a mesh target",
                                    "Find where a shape stops existing", "Study a family of designs", "Save and replay sequences"};
    QJsonArray pathIds;
    for (int i = 0; i < longTitles.size(); ++i) {
        const QString id = QString("long-%1").arg(i);
        files["/" + id] = lessonFile(id, longTitles[i], "A summary.", {{"category", "tool"}, {"minutes", 9}, {"level", levels[1 + i % 3]}});
        paths << "/" + id;
        pathIds << id;
    }
    struct Guide { QString id, group, title, cause; };
    const QList<Guide> guides = {
        {"fix-up", "Evolve", "Energy goes up or the surface jumps", "Usually the motion scale is too large, or the start is far from settled."},
        {"fix-spike", "Evolve", "Spikes or slivers in the mesh", "Edges became too short or too long while the surface moved."},
        {"fix-load", "Editor", "A datafile will not load", "One early mistake often causes the errors after it."},
        {"fix-wall", "Design", "Liquid passes through a wall", "The surface is missing a wall constraint, or the mesh is coarse near it."}};
    for (const auto &g : guides) {
        files["/" + g.id] = lessonFile(g.id, g.title, g.cause, {{"category", "fix"}, {"group", g.group}, {"level", "basic"}, {"minutes", 3}});
        paths << "/" + g.id;
    }
    files["/topics"] = QJsonDocument(QJsonObject{{"groups", QJsonObject{{"fix", QJsonArray{"Evolve", "Editor", "Design"}}}},
        {"topics", QJsonArray{QJsonObject{{"id", "long"}, {"title", "Forms, studies and export"}, {"summary", "Seven tutorials."}, {"lessons", pathIds}}}}}).toJson();
    QStringList faults;
    const auto sample = Learn::Index::build(paths, "/topics", [&](const QString &path, QByteArray *bytes) {
        *bytes = files.value(path);
        return files.contains(path);
    }, &faults);
    check(faults.isEmpty() && sample.entries().size() == longTitles.size() + guides.size(), "the sample tutorials load " + faults.join("; "));
    {
        QScrollArea frame(&shell);
        frame.setWindowFlag(Qt::Window);
        frame.setWidgetResizable(true);
        auto page = new Learn::TopicsPage(sample);
        frame.setWidget(page);
        frame.resize(680, 300);   // the room a page has in the smallest window
        frame.show();
        QTest::qWait(100);
        check(stepsIn(page).size() == 7 && frame.horizontalScrollBar()->maximum() == 0 && uncut(page), "a path of seven fits the smallest window");
        inThemes(&frame, "topics-seven");
    }
    {
        QScrollArea frame(&shell);
        frame.setWindowFlag(Qt::Window);
        frame.setWidgetResizable(true);
        auto page = new Learn::FixPage(sample);
        QString chosen;
        page->chosen = [&](const QString &id) { chosen = id; };
        frame.setWidget(page);
        frame.resize(680, 460);
        frame.show();
        QTest::qWait(100);
        QStringList titles, groupsShown, expected;
        for (auto row : rowsIn(page)) titles << row->accessibleName();
        for (auto label : page->findChildren<QLabel *>("learnFixGroup")) groupsShown << label->text();
        for (const auto &g : guides) expected << g.title;
        check(titles == expected && groupsShown == QStringList({"Evolve", "Editor", "Design"}), "Fix something lists symptoms by workspace");
        const auto intro = page->findChild<QLabel *>("learnFixIntro")->text();
        check(intro.contains("model you have open") && intro.contains("checkpoint"), "it says what the guides work on");
        check(frame.horizontalScrollBar()->maximum() == 0 && uncut(page), "the guides fit the smallest window");
        QTest::keyClick(rowsIn(page).value(1), Qt::Key_Return);
        check(chosen == "fix-spike", "Enter on a guide chooses it");
        inThemes(&frame, "fix-filled");
    }
    shell.showLearn("fix");
    QTest::qWait(60);
    int fixes = 0;
    for (const auto &e : index.entries()) fixes += e.category == "fix";
    auto fixPage = window->findChild<QWidget *>("learnFix");
    check(fixPage->isVisible() && rowsIn(fixPage).size() == fixes
              && fixPage->findChild<QLabel *>("learnFixIntro")->text().contains("no guides yet") == !fixes, "Fix something holds the bundled guides");
    inThemes(window, "fix");

    // My tutorials: an empty folder, then one with two tutorials and a broken file.
    const QDir libraryDir(shell.tutorial->practiceRoot + "/library");
    check(QDir::cleanPath(libraryDir.absolutePath()).startsWith(out.absolutePath()) && !libraryDir.exists(), "the route's library folder is its own and empty");
    window->hide();
    shell.showLearn("mine");
    QTest::qWait(60);
    auto minePage = window->mine();
    auto noneYet = minePage->findChild<QWidget *>("learnMineNone");
    auto make = minePage->findChild<QPushButton *>("learnMineMake"), ask = minePage->findChild<QPushButton *>("learnMineAsk");
    const bool agentNow = shell.automation && !shell.automation->client().isEmpty();
    check(noneYet->isVisible() && rowsIn(minePage).isEmpty() && make->isVisible() && !agentNow && !ask->isVisible(),
          "an empty library says so, with Make one and, without an agent, no Ask the agent");
    inThemes(window, "mine-empty");
    const auto realAgent = minePage->agentAttached;
    minePage->agentAttached = [] { return true; };
    check(wait([&] { return ask->isVisible(); }, 2000), "Ask the agent appears when an agent attaches");
    inThemes(window, "mine-agent");
    QTest::mouseClick(ask, Qt::LeftButton);
    QTest::qWait(60);
    auto agentDock = shell.findChild<QDockWidget *>("agentDock");
    auto chatInput = shell.findChild<QPlainTextEdit *>("agentChatInput");
    check(window->isHidden() && agentDock && agentDock->isVisible() && chatInput && shell.focusWidget() == chatInput, "it opens the Agent chat");
    if (agentDock) agentDock->hide();
    minePage->agentAttached = realAgent;
    shell.showLearn("mine");
    check(!ask->isVisible(), "and goes when the agent leaves");
    window->hide();

    auto put = [&](const QString &id, const QByteArray &bytes) {
        libraryDir.mkpath(id);
        QFile file(libraryDir.filePath(id + "/lesson.json"));
        return file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size();
    };
    const QJsonObject details{{"category", "tool"}, {"level", "intermediate"}, {"minutes", 4}};
    check(put("my-second", lessonFile("my-second", "Tilt the plate & <b>look</b>", "Made by hand.", details))
              && put("my-first", lessonFile("my-first", "Drop on my plate", "A drop on the plate from the lab, with its own angle.", details))
              && put("broken", "{"), "the library folder is filled");
    shell.showLearn("mine");
    QTest::qWait(60);
    auto mineRows = rowsIn(minePage);
    check(!noneYet->isVisible() && mineRows.size() == 2 && mineRows[0]->lessonId() == "my-first" && mineRows[1]->lessonId() == "my-second"
              && minePage->entries()[0].origin == Learn::Origin::Library, "a filled library lists what loads, by title");
    int extra = 0;
    for (auto b : minePage->findChildren<QPushButton *>()) extra += b->isVisible();
    bool each = extra == 8;
    for (const char *name : {"learnMineEdit", "learnMineShare", "learnMineDelete"}) each &= minePage->findChildren<QPushButton *>(name).size() == 2;
    check(each, "each has Edit, Share and Delete, below Make one and Import");
    QList<int> counts;
    for (int i = 0; i < rail->count(); ++i) counts << rail->item(i)->data(Qt::UserRole + 1).toInt();
    check(counts == QList<int>({0, Learn::countOn("tools"), Learn::countOn("problems"), Learn::countOn("topics"), Learn::countOn("fix"), 2}),
          "the rail counts what each page holds");
    for (int width : {1400, 760}) {
        window->resize(width, 720);
        QTest::qWait(60);
        check(window->findChild<QScrollArea *>("learnMineScroll")->horizontalScrollBar()->maximum() == 0 && uncut(minePage),
              QString("My tutorials fits at %1 px").arg(width));
        inThemes(window, QString("mine-%1").arg(width));
    }
    mineRows[0]->setFocus();
    const auto &own = minePage->entries()[0];
    Learn::progress().save(own.id, QJsonObject{{"lesson", own.id}, {"content_version", own.contentVersion}, {"step", own.stepIds.value(1)},
                                              {"finished", false}, {"saved_at", "2026-12-28T13:00:00.000Z"}});
    QTest::qWait(60);
    check(mineRows[0]->stateText() == "Step 2 of 2" && window->focusWidget() == mineRows[0], "a row follows progress and keeps the focus");
    QTest::keyClick(mineRows[0], Qt::Key_Return);
    QTest::qWait(60);
    auto detail = static_cast<Learn::DetailPane *>(window->findChild<QWidget *>("learnDetail"));
    auto start = window->findChild<QPushButton *>("learnStart"), again = window->findChild<QPushButton *>("learnResume");
    auto closeDetail = window->findChild<QPushButton *>("learnDetailBack");
    check(detail && start && again && closeDetail, "the details have their buttons");
    if (!detail || !start || !again || !closeDetail) { log << "RESULT FAIL\n"; return 1; }
    auto line = [&](const QString &name) { auto l = detail->findChild<QLabel *>(name); return l && l->isVisible() ? l->text() : QString(); };
    // Rebuilt contents are deleted a moment later: let that happen first.
    auto settle = [] { QTest::qWait(60); };
    check(window->isVisible() && detail->isVisible() && window->currentId() == "my-first" && line("learnDetailTitle") == "Drop on my plate"
              && line("learnDetailState") == "Step 2 of 2" && line("learnDetailSteps").count("<li") == 2, "Enter on a row shows the tutorial's details");
    check(again->isVisible() && again->text() == "Resume at step 2" && start->text() == "Start over" && window->focusWidget() == again
              && !detail->findChild<QWidget *>("learnRunsOn"), "an unfinished tutorial offers Resume, then Start over, and no choice of model");
    // Start, leave at step 2, resume there, start over: read steps, so no command.
    auto coach = shell.tutorial->card();
    auto leave = [&](const char *choice) {
        QTest::mouseClick(coach->findChild<QToolButton *>("tutorialCardLeave"), Qt::LeftButton);
        settle();
        auto menu = coach->findChild<QMenu *>("tutorialCardLeaveMenu");
        const bool open = menu && menu->isVisible() && menu->actions().size() == 2;
        if (menu) Verify::captureWindow(menu, out, "leave-menu");
        if (auto a = coach->findChild<QAction *>(choice)) a->trigger();
        if (menu) menu->hide();
        settle();
        return open;
    };
    auto atStep = [&](const QString &id, int step) {
        const auto &s = shell.tutorial->session();
        return window->isHidden() && coach->isVisible() && s.state() == Tutorial::Session::State::Active && s.lesson().id == id && s.current() == step;
    };
    QTest::mouseClick(start, Qt::LeftButton);
    settle();
    check(atStep("my-first", 0), "Start over begins at step 1, with no second Start");
    QTest::mouseClick(coach->primaryButton(), Qt::LeftButton);
    settle();
    check(atStep("my-first", 1), "Next leads to step 2");
    Verify::captureWindow(&shell, out, "coach-card");
    check(leave("tutorialCardToLearn"), "the cross of the coach card asks where to go");
    check(window->isVisible() && !shell.tutorial->active() && !coach->isVisible() && window->currentPage() == "mine" && detail->isVisible()
              && window->currentId() == "my-first" && again->text() == "Resume at step 2" && window->focusWidget() == again,
          "Back to Learn shows the tutorial left at step 2, with Resume");
    QTest::keyClick(again, Qt::Key_Return);
    settle();
    check(atStep("my-first", 1), "Resume goes on at step 2");
    leave("tutorialCardClose");
    check(window->isHidden() && !shell.tutorial->active() && !coach->isVisible(), "Close the tutorial stays in the workspace");
    shell.showLearn();
    settle();
    start->setFocus();
    QTest::keyClick(start, Qt::Key_Space);
    settle();
    check(atStep("my-first", 0), "Start over begins at step 1 again");
    for (int i = 0; i < 3; ++i) { QTest::mouseClick(coach->primaryButton(), Qt::LeftButton); settle(); }
    shell.showLearn();
    settle();
    check(!shell.tutorial->active() && line("learnDetailState") == "Finished" && !again->isVisible() && start->text() == "Start again"
              && window->focusWidget() == start, "a finished tutorial offers Start again");
    // One that runs on two models and needs three others.
    record("evolve-predict", 2, false, "2026-12-28T11:00:00.000Z");
    put("my-first", lessonFile("my-first", "Drop on my plate", "A drop on the plate from the lab, with its own angle.",
                               QJsonObject{{"category", "tool"}, {"level", "intermediate"}, {"minutes", 4}, {"runs_on", QJsonArray{"practice", "own"}},
                                           {"prerequisites", QJsonArray{"evolve-first-run", "evolve-predict", "design-tour"}},
                                           {"skills", QJsonArray{"run-iterations", "predict-energy"}}}));
    window->hide();
    shell.showLearn();
    settle();
    auto own2 = detail->findChild<QRadioButton *>("learnRunsOnOwn"), copy = detail->findChild<QRadioButton *>("learnRunsOnPractice");
    check(own2 && copy && copy->isVisible() && copy->isChecked() && own2->isEnabled(), "two models: a practice copy is chosen, the open model can be");
    auto beforeRow = [&](const QString &id) { return detail->findChild<QAbstractButton *>("learnBefore_" + id); };
    auto beforeState = [&](const QString &id) { auto b = beforeRow(id); return b ? b->findChild<QLabel *>("learnBeforeState")->text() : QString(); };
    check(beforeState("evolve-first-run") == "Finished" && beforeState("evolve-predict") == stepText && beforeState("design-tour") == "Not started",
          "Before this shows how far the user is with each");
    check(line("learnDetailSkills").contains(">Take one iteration") && !line("learnDetailSkills").contains("You can"), "You will lists the skills");
    auto detailScroll = window->findChild<QScrollArea *>("learnDetailScroll");
    for (int width : {1400, 1239, 760}) {
        window->resize(width, 720);
        settle();
        const bool beside = width >= Learn::LearnWindow::DetailBeside;
        check(stack->isVisible() == beside && detail->isVisible() && (!beside || detail->width() == Learn::LearnWindow::DetailWidth)
                  && closeDetail->text() == (beside ? "Close" : "Back to My tutorials"),
              QString("the details stand %1 at %2 px").arg(beside ? "beside the page" : "in its place").arg(width));
        check(window->width() == width && detailScroll->horizontalScrollBar()->maximum() == 0 && uncut(detail) && (!beside || uncut(minePage)),
              QString("the details fit at %1 px").arg(width));
        if (width != 1239) inThemes(window, QString("detail-%1").arg(width));
    }
    beforeRow("evolve-predict")->setFocus();
    QTest::keyClick(beforeRow("evolve-predict"), Qt::Key_Return);
    settle();
    check(window->currentId() == "evolve-predict" && line("learnDetailTitle") == index.find("evolve-predict")->title && beforeRow("evolve-first-run")
              && again->isVisible() && again->text() == "Resume at step 3", "a tutorial listed under Before this opens its own details");
    QTest::mouseClick(closeDetail, Qt::LeftButton);
    check(!detail->isVisible() && stack->isVisible() && window->currentPage() == "mine" && window->currentId().isEmpty(), "Back returns to the page");
    shell.showLearn({}, "my-first");
    check(detail->isVisible() && window->currentPage() == "mine", "the user's own tutorial is found by its id");
    QDir(libraryDir).removeRecursively();
    window->hide();
    shell.showLearn();
    settle();
    check(!detail->isVisible() && window->currentPage() == "mine", "details of a deleted tutorial are not kept");
    check(noneYet->isVisible() && rowsIn(minePage).isEmpty(), "a folder emptied outside Learn is read again");
    window->hide();
    // Back to the records the checks below expect.
    Learn::progress().reset("my-first");
    record("evolve-predict", 2, false, "2026-12-28T11:00:00.000Z");
    QTest::qWait(30);

    // Every drawing on one sheet, also those whose tutorials are not written yet.
    QStringList drawings = {"ev-shape-drop", "ev-shape-bridge", "ev-shape-plug", "ev-tank", "ev-bubble", "ev-film"};
    for (const auto &f : QDir(":/icons/evolver").entryList({"ev-problem-*.svg"})) drawings << QFileInfo(f).completeBaseName();
    check(drawings.size() == 17, "each of the 17 problem types has a drawing");
    for (int theme : {1, 2}) {
        if (auto scheme = shell.findChild<QAction *>("themeScheme" + QString::number(theme))) scheme->trigger();
        QTest::qWait(60);
        QImage sheet(9 * 130, 2 * 130, QImage::Format_RGB32);
        sheet.fill(Theme::tokens(Theme::current()).panel);
        QPainter g(&sheet);
        bool drawn = true;
        for (int i = 0; i < drawings.size(); ++i) {
            const auto one = Theme::drawing(drawings[i], Learn::Card::DrawingSize, 2);
            drawn &= !one.isNull();
            g.drawPixmap(9 + i % 9 * 130, 9 + i / 9 * 130, one);
        }
        g.end();
        check(drawn && sheet.save(out.filePath(QString("drawings-%1.png").arg(theme == 1 ? "dark" : "light"))), "the drawings render");
    }
    shell.showLearn("home");

    // A card shows the details by click, Enter and Space. Back returns to it.
    struct Press { QString name; std::function<void()> go; QString id; };
    const QList<Press> presses = {
        {"a click on a card", [&] { QTest::mouseClick(untouched, Qt::LeftButton); }, "design-tour"},
        {"a click on a card's text", [&] { QTest::mouseClick(untouched->findChildren<QLabel *>().value(1), Qt::LeftButton); }, "design-tour"},
        {"Enter on a card", [&] { untouched->setFocus(); QTest::keyClick(untouched, Qt::Key_Return); }, "design-tour"},
        {"Space on a card", [&] { untouched->setFocus(); QTest::keyClick(untouched, Qt::Key_Space); }, "design-tour"}};
    for (const auto &press : presses) {
        shell.showLearn("home");
        QTest::qWait(30);
        press.go();
        QTest::qWait(60);
        const bool shows = window->isVisible() && detail->isVisible() && window->currentPage() == "home" && window->currentId() == press.id
                           && window->focusWidget() == start && start->text() == "Start" && !again->isVisible();
        QTest::keyClick(closeDetail, Qt::Key_Return);
        check(shows && !detail->isVisible() && window->focusWidget() == untouched, press.name + " shows " + press.id + ", and Back returns to it");
    }
    shell.showLearn("home");
    search->setFocus();
    QTest::keyClick(search, Qt::Key_Return);
    check(window->isVisible() && !shell.tutorial->active() && !detail->isVisible(), "Enter in the search field presses no button");
    Learn::progress().resetAll();
    QTest::qWait(60);
    check(!area->isVisible() && !next->isVisible() && cardFor("evolve-first-run")->stateText().isEmpty(), "a reset clears Home");
    window->hide();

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
        again.open();
        check(again.size() == QSize(1000, 640) && again.currentPage() == "home", "a new window takes the saved size");
    }
    shell.showLearn();
    check(window->currentPage() == "tools", "it opens again at the last page");
    window->hide();

    // Task 17: search. Results stand in place of the page while the field has text.
    using Results = Learn::SearchResults;
    auto results = window->results();
    auto found = window->findChild<QListWidget *>("learnResults");
    auto nothing = window->findChild<QLabel *>("learnNoResults");
    check(results && found && nothing && results->manual().size() > 100, "the search has its list and the whole manual");
    const auto kindOf = [&](int row) { return found->item(row) ? found->item(row)->data(Results::RowRole).toInt() : -1; };
    const auto rowOf = [&](int kind, int from = 0) {
        for (int i = from; i < found->count(); ++i) if (kindOf(i) == kind) return i;
        return -1;
    };
    const auto matchAt = [&](int row) {
        return kindOf(row) == Results::Result ? results->matches()[found->item(row)->data(Results::MatchRole).toInt()] : Learn::Match{};
    };
    const auto rowFor = [&](const QString &id) {
        for (int i = 0; i < found->count(); ++i) if (matchAt(i).id == id) return i;
        return -1;
    };
    const auto headers = [&] {
        QStringList list;
        for (int i = 0; i < found->count(); ++i) if (kindOf(i) == Results::Header) list << found->item(i)->text().section(" (", 0, 0);
        return list;
    };
    const auto key = [&](int k) { QTest::keyClick(search, Qt::Key(k)); };
    window->resize(1080, 720);
    shell.showLearn("topics");
    settle();
    QTest::keyClicks(search, "hessian");
    settle();
    check(results->isVisible() && !stack->isVisible() && window->focusWidget() == search, "typing shows the results in place of the page");
    // A tutorial about the Hessian must lead.
    const bool written = index.find("hessian-step") || index.find("stability");
    const QString first = matchAt(1).id;
    check(headers() == (written ? QStringList{"Tutorials", "Quick guides for controls", "Manual"} : QStringList{"Quick guides for controls", "Manual"})
              && (!written || first == "hessian-step" || first == "stability"),
          "\"hessian\" gives " + headers().join(", ") + "; first " + first);
    check(kindOf(0) == Results::Header && found->currentRow() == 1 && !matchAt(1).titleSpans.isEmpty(), "the first result is chosen and its words are marked");
    const int more = rowOf(Results::More);
    check(more > 0 && rowFor("design.ribbon_stability_classify") + rowFor("stability.classify") < 0, "a long section is cut, with a Show all row");
    // Down passes over section titles, so it takes fewer presses than there are rows.
    for (int i = 0; i < more && found->currentRow() < more; ++i) key(Qt::Key_Down);
    check(found->currentRow() == more, "Down reaches Show all");
    key(Qt::Key_Return);
    settle();
    int classify = -1;
    for (int i = 0; i < found->count(); ++i) if (matchAt(i).title == "Classify point") classify = i;
    check(classify > more && found->currentRow() == more && kindOf(more) == Results::Result, "Show all lists the rest, with the Classify point guide");
    if (classify > 0) {
        const QString id = matchAt(classify).id;
        found->scrollToItem(found->item(classify));
        QTest::mouseClick(found->viewport(), Qt::LeftButton, {}, found->visualItemRect(found->item(classify)).center());
        settle();
        auto guide = static_cast<Learn::GuidePane *>(window->findChild<QWidget *>("learnGuide"));
        check(guide && guide->isVisible() && !results->isVisible() && window->currentId() == id && guide->guide().title == "Classify point",
              "a click on it opens the quick guide " + id);
        QTest::mouseClick(window->findChild<QPushButton *>("learnGuideBack"), Qt::LeftButton);
        check(results->isVisible() && window->focusWidget() == search && search->text() == "hessian", "Back returns to the results");
        search->clear();
    }

    // Keys: headers are passed over, the ends hold, Esc clears and then closes.
    search->setFocus();
    QTest::keyClicks(search, "refine");
    settle();
    const int control = rowOf(Results::Header, 1);
    check(matchAt(1).kind == Learn::Match::Tutorial && control > 1, "a search finds tutorials and controls");
    key(Qt::Key_Up);
    check(found->currentRow() == 1, "Up stays at the first result");
    while (found->currentRow() < control - 1) key(Qt::Key_Down);
    key(Qt::Key_Down);
    const bool over = found->currentRow() == control + 1;
    key(Qt::Key_Up);
    check(over && found->currentRow() == control - 1, "Down and Up pass over a section's title");
    for (int i = 0; i < 20; ++i) key(Qt::Key_PageDown);
    check(found->currentRow() == found->count() - 1 && found->viewport()->rect().contains(found->visualItemRect(found->currentItem())),
          "Page Down reaches the last row and shows it");
    for (int i = 0; i < 20; ++i) key(Qt::Key_PageUp);
    check(found->currentRow() == 1 && found->verticalScrollBar()->value() == 0, "Page Up returns to the top");
    const QString lesson = matchAt(1).id;
    key(Qt::Key_Return);
    settle();
    check(detail->isVisible() && window->currentId() == lesson && !results->isVisible() && !stack->isVisible() && closeDetail->text() == "Back to results",
          "Enter opens the tutorial's details");
    QTest::mouseClick(closeDetail, Qt::LeftButton);
    check(results->isVisible() && !detail->isVisible() && window->focusWidget() == search && search->text() == "refine", "Back returns to the results");
    window->resize(1400, 720);
    key(Qt::Key_Return);
    settle();
    check(results->isVisible() && detail->isVisible(), "a wide window shows the details beside the results");
    inThemes(window, "search-detail");
    {
        QTest::keyClick(window->focusWidget(), Qt::Key_Escape);
        check(window->isVisible() && search->text().isEmpty() && stack->isVisible() && !results->isVisible() && !detail->isVisible()
                  && window->focusWidget() == search && window->currentPage() == "topics", "Esc clears the search and shows the page");
        key(Qt::Key_Escape);
        check(window->isHidden(), "Esc again closes the window");
    }

    // A manual page opens at its anchor.
    shell.showLearn("home");
    QUrl opened;
    window->openManual = [&](const QUrl &url) { opened = url; };
    QTest::keyClicks(search, "hessian_normal");
    int page = -1;
    for (int i = 0; i < found->count() && page < 0; ++i) if (matchAt(i).kind == Learn::Match::Manual && !matchAt(i).id.isEmpty()) page = i;
    check(page > 0, "a manual page is found");
    if (page > 0) {
        found->setCurrentRow(page);
        const QString id = matchAt(page).id;
        key(Qt::Key_Return);
        check(opened.isLocalFile() && QFileInfo::exists(opened.toLocalFile()) && opened.fileName() + '#' + opened.fragment() == id,
              "Enter opens the manual at " + opened.fileName() + '#' + opened.fragment());
        check(window->isVisible() && results->isVisible(), "and the results stay");
    }
    window->openManual = nullptr;

    // Nothing found, without and with an agent, whose row is the last one.
    search->clear();
    QTest::keyClicks(search, "zzqqxx");
    settle();
    check(nothing->isVisible() && nothing->text().contains("zzqqxx") && !found->isVisible(), "no result says so");
    key(Qt::Key_Return);
    check(window->isVisible() && window->currentPage() == "home", "Enter without a result does nothing");
    inThemes(window, "search-none");
    const auto agentWas = results->agentAttached;
    results->agentAttached = [] { return true; };
    search->clear();
    QTest::keyClicks(search, "refine");
    check(kindOf(found->count() - 1) == Results::Ask && rowOf(Results::Ask) == found->count() - 1, "with an agent, Ask the agent is the last row");
    search->clear();
    QTest::keyClicks(search, "zzqqxx drop");
    search->setText("zzqqxx yyqq");
    settle();
    check(nothing->isVisible() && found->count() == 1 && kindOf(0) == Results::Ask, "with no result, only Ask the agent is offered");
    inThemes(window, "search-ask");
    chatInput->setPlainText("My draft");
    key(Qt::Key_Return);
    settle();
    check(window->isHidden() && agentDock->isVisible() && chatInput->toPlainText() == "My draft\nzzqqxx yyqq" && shell.focusWidget() == chatInput,
          "it puts the question into the Agent chat, after a draft");
    chatInput->clear();
    agentDock->hide();
    results->agentAttached = agentWas;
    shell.showLearn();
    settle();
    check(results->isVisible() && !found->isVisible() && search->selectedText() == search->text(), "Learn opens again at the results, without the agent's row");

    for (int width : {1400, 760}) {
        window->resize(width, 720);
        search->setText("contact angle");
        settle();
        check(window->width() == width && found->horizontalScrollBar()->maximum() == 0, QString("the results fit at %1 px").arg(width));
        inThemes(window, QString("search-%1").arg(width));
    }
    // From a key to the painted list, best of three so that another program's load does not count.
    window->resize(1080, 720);
    double slowest = 0;
    for (const QString text : {"h", "he", "hessian", "se", "set", "how do I refine the mesh", "contact angel"}) {
        double best = 1e9;
        for (int i = 0; i < 3; ++i) {
            search->clear();
            window->repaint();
            QElapsedTimer clock;
            clock.start();
            search->setText(text);
            window->repaint();
            best = qMin(best, double(clock.nsecsElapsed()) / 1e6);
        }
        log << QString("MEASURED \"%1\": %2 ms, %3 results\n").arg(text).arg(best, 0, 'f', 1).arg(results->matches().size());
        slowest = qMax(slowest, best);
    }
    check(slowest < 1000.0 / 60, QString("results update within one frame: %1 ms").arg(slowest, 0, 'f', 1));
    rail->setCurrentRow(rail->currentRow() ? 0 : 1);
    check(search->text().isEmpty() && stack->isVisible() && !results->isVisible(), "choosing a page ends the search");
    window->hide();

    // Task 18: quick guides, Show me where, and the way in from the help card.
    auto guide = static_cast<Learn::GuidePane *>(window->findChild<QWidget *>("learnGuide"));
    auto showMe = window->findChild<QPushButton *>("learnGuideShow"), manual = window->findChild<QPushButton *>("learnGuideManual");
    auto closeGuide = window->findChild<QPushButton *>("learnGuideBack");
    check(guide && showMe && manual && closeGuide, "the quick guide has its buttons");
    if (!guide || !showMe || !manual || !closeGuide) { log << "RESULT FAIL\n"; return 1; }
    auto guideText = [&](const QString &name) {
        auto l = guide->findChild<QLabel *>(name);
        return l && l->isVisible() ? l->text() : QString();
    };
    shell.resize(1400, 900);   // Refine stands in the toolbar, not in its overflow
    shell.selectWorkspace(Shell::Workspace::Evolve);
    const QString refineId = "evolve.refine";
    const auto *refine = Help::find(refineId);
    const auto teaching = index.teaching(refineId);
    check(refine && !teaching.isEmpty(), "tutorials teach Refine");
    if (!refine || teaching.isEmpty()) { log << "RESULT FAIL\n"; return 1; }
    shell.showLearn({}, refineId);
    settle();
    check(guide->isVisible() && !detail->isVisible() && window->currentId() == refineId && guideText("learnGuideTitle") == refine->title
              && guideText("learnGuideText_what") == Help::HelpCard::richText(refine->what) && guideText("learnGuideText_where").startsWith("Evolve")
              && guideText("learnGuideText_command").contains(refine->command) && window->focusWidget() == showMe,
          "a control's id opens its quick guide: " + guideText("learnGuideText_where"));
    for (int width : {1400, 1239, 760}) {
        window->resize(width, 720);
        settle();
        const bool beside = width >= Learn::LearnWindow::DetailBeside;
        check(stack->isVisible() == beside && guide->isVisible() && (!beside || guide->width() == Learn::LearnWindow::DetailWidth)
                  && closeGuide->text() == (beside ? "Close" : "Back to Tools") && window->width() == width && uncut(guide)
                  && guide->findChild<QScrollArea *>("learnGuideScroll")->horizontalScrollBar()->maximum() == 0,
              QString("the quick guide fits at %1 px").arg(width));
        if (width != 1239) inThemes(window, QString("guide-%1").arg(width));
    }
    QUrl page18;
    window->openManual = [&](const QUrl &url) { page18 = url; };
    QTest::mouseClick(manual, Qt::LeftButton);
    window->openManual = nullptr;
    check(page18.isLocalFile() && QFileInfo::exists(page18.toLocalFile()) && page18.fragment() == refine->manual.section('#', 1), "Open manual opens its page");
    auto row = guide->findChild<QAbstractButton *>("learnCard_" + teaching.first()->id);
    check(row && row->isVisible(), "the guide lists a tutorial that uses the control");
    if (row) {
        QTest::mouseClick(row, Qt::LeftButton);
        settle();
        check(detail->isVisible() && !guide->isVisible() && window->currentId() == teaching.first()->id, "and opens its details");
    }
    // Every guide can be made and laid out, and no text is wider than the pane.
    window->resize(1400, 720);
    window->showGuide(*refine);
    int wide = 0, empty = 0;
    for (const auto &entry : Help::catalog()) {
        guide->setGuide(Learn::quickGuide(entry, index), {});   // without looking up where the control is
        guide->findChild<QWidget *>("learnGuideContents")->layout()->activate();
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        if (guide->findChild<QScrollArea *>("learnGuideScroll")->horizontalScrollBar()->maximum() > 0) { log << "wide: " << entry.id << '\n'; ++wide; }
        empty += guideText("learnGuideTitle").isEmpty() || guideText("learnGuideText_what").isEmpty();
    }
    check(!wide && !empty, "every catalogued control has a guide that fits");
    QString linked;
    window->showGuide(*refine);
    settle();
    if (auto links = guide->findChild<QLabel *>("learnGuideRelated"); links && !guide->guide().related.isEmpty()) {
        linked = guide->guide().related.first().id;
        emit links->linkActivated(linked);
    }
    settle();
    check(!linked.isEmpty() && window->currentId() == linked && guide->isVisible(), "a related control opens its own guide");

    // Show me where. It rings the control, records nothing and ends with Done.
    auto &player = *shell.tutorial;
    auto shows = [&](const QString &id) {
        shell.showLearn({}, id);
        settle();
        QTest::mouseClick(showMe, Qt::LeftButton);
        wait([&] { return !player.ringTarget().isNull() && !player.settling(); }, 4000);
        return window->isHidden() && player.guiding() && player.session().lesson().id == "guide." + id && coach->isVisible();
    };
    auto rings = [&](const QString &id) {
        const auto at = Help::locate(&shell, {}, id);
        return at.visible && player.ringTarget().intersects(at.rect);
    };
    const auto recordsBefore = Learn::progress().record("guide." + refineId);
    check(shows(refineId) && rings(refineId) && coach->primaryButton()->text() == "Done", "Show me where hides Learn and rings Refine");
    Verify::captureWindow(&shell, out, "guide-ring");
    QTest::mouseClick(coach->primaryButton(), Qt::LeftButton);
    settle();
    check(!player.active() && !coach->isVisible() && window->isHidden() && Learn::progress().record("guide." + refineId) == recordsBefore && recordsBefore.isEmpty(),
          "Done closes it and records nothing");
    shows(refineId);
    leave("tutorialCardToLearn");
    check(window->isVisible() && guide->isVisible() && window->currentId() == refineId && !player.active(), "Back to Learn shows the guide again");
    window->hide();
    // Another workspace, and a panel that may not have been opened yet.
    const QString far = "design.ribbon_stability_classify";
    check(shows(Help::find(far) ? far : QString("stability.classify")) && shell.workspace() == Shell::Workspace::Design,
          "a Design control is shown in Design");
    log << "reach: " << player.reachText() << '\n';
    check(!player.ringTarget().isNull() || !player.reachText().isEmpty(), "it is ringed, or the card says how to reach it");
    Verify::captureWindow(&shell, out, "guide-ring-design");
    player.close();
    shell.selectWorkspace(Shell::Workspace::Evolve);
    settle();
    // A tutorial that is running closes first and can be resumed.
    window->startLesson(*index.find("design-tour"), false, {});
    settle();
    const bool ran = player.active() && player.session().lesson().id == "design-tour";
    check(ran && shows(refineId) && Learn::resumeStep(*index.find("design-tour"), Learn::progress()) >= 0
              && shell.statusBar()->currentMessage().contains(index.find("design-tour")->title), "a running tutorial keeps its step, and the status bar says so");
    player.close();
    Learn::progress().reset("design-tour");

    // The help card: Quick guide, and links to the tutorials.
    auto refineButton = Help::locate(&shell, "evolve", refineId).widget;
    const bool opens = refineButton && shell.controlHelp->showHelp(refineButton, true);
    auto card = shell.controlHelp->card();
    auto quick = card ? card->findChild<QPushButton *>("helpCardGuide") : nullptr;
    auto links = card ? card->findChild<QLabel *>("helpCardText_tutorials") : nullptr;
    check(opens && quick && quick->isVisible() && links && links->isVisible() && links->text().count("<a href") == qMin(3, int(teaching.size())),
          "the help card has Quick guide and its tutorials");
    if (quick && links) {
        Verify::captureWindow(&shell, out, "help-card");
        QTest::mouseClick(quick, Qt::LeftButton);
        settle();
        check(!card->isShowing() && window->isVisible() && window->currentId() == refineId && guide->isVisible(), "Quick guide opens Learn at the guide");
        window->hide();
        shell.controlHelp->showHelp(refineButton, true);
        links = card->findChild<QLabel *>("helpCardText_tutorials");
        emit links->linkActivated("evolver-learn:" + teaching.first()->id);
        settle();
        check(!card->isShowing() && window->isVisible() && window->currentId() == teaching.first()->id && detail->isVisible(), "a tutorial link opens its details");
        window->hide();
    }
    check(shell.historyRecords.size() == commands, "no command was sent");

    // Continue goes on at once, here with a practice model that the engine opens.
    record("evolve-predict", 2, false, "2026-12-28T11:00:00.000Z");
    for (bool enter : {false, true}) {
        shell.tutorial->close();
        shell.showLearn("home");
        settle();
        if (enter) { resume->setFocus(); QTest::keyClick(resume, Qt::Key_Return); }
        else QTest::mouseClick(resume, Qt::LeftButton);
        const QString practice = shell.tutorial->practiceCopy();
        const bool loaded = wait([&] { return !engine.busy() && engine.haveState && QFileInfo(shell.loadedModelPath) == QFileInfo(practice); }, 60000);
        settle();
        check(loaded && atStep("evolve-predict", 2), QString(enter ? "Enter" : "A click") + " on Continue resumes at step 3 with the practice model");
    }
    leave("tutorialCardToLearn");
    check(window->isVisible() && window->currentId() == "evolve-predict" && again->text() == "Resume at step 3" && again->isVisible(),
          "Back to Learn shows the continued tutorial");
    window->hide();

    // Task 19: the menu, the actions and the action search come from the index.
    shell.tutorial->close();
    QStringList names, expected{"tutorialOpenLearn", ""};
    for (const auto &topic : index.topics())
        if (topic.id == "start")
            for (const auto &id : topic.lessons) expected << Learn::openActionName(*index.find(id));
    expected << "" << "tutorialOpenFile" << "tutorialValidatePreview" << "tutorialAuthorCatalog";
    if (auto *menu = shell.findChild<QMenu *>("tutorialMenu")) {
        menu->popup(shell.mapToGlobal(QPoint(200, 60)));   // it fills when it opens
        for (auto *a : menu->actions()) names << a->objectName();
        QTest::qWait(150);
        menu->grab().save(out.filePath("tutorial-menu.png"));
        menu->hide();
    }
    check(names == expected && expected.size() > 6, "Help > Tutorials: " + names.join(' '));
    shell.findChild<QAction *>("tutorialOpenLearn")->trigger();
    check(window->isVisible(), "Open Learn opens the window");
    window->hide();
    QStringList wrong;
    for (const auto &e : index.entries()) {
        auto *open = shell.findChild<QAction *>(Learn::openActionName(e));
        if (open && open->parent() == &shell) open->trigger();
        if (!open || open->parent() != &shell || shell.tutorial->session().lesson().id != e.id) wrong << e.id;
        shell.tutorial->close();
    }
    check(wrong.isEmpty(), "every tutorial has its own action: " + wrong.join(' '));
    shell.openActionSearch();
    settle();
    auto *finder = shell.findChild<QDialog *>("actionSearch");
    auto *filter = finder ? finder->findChild<QLineEdit *>("actionSearchFilter") : nullptr;
    auto *rows = finder ? finder->findChild<QListWidget *>("actionSearchResults") : nullptr;
    check(filter && rows, "the action search opens");
    if (filter && rows) {
        auto row = [&](const QString &name) {
            for (int i = 0; i < rows->count(); ++i)
                if (rows->item(i)->data(Qt::UserRole).toString() == "tutorial:" + name) return rows->item(i);
            return static_cast<QListWidgetItem *>(nullptr);
        };
        filter->setText("tutorial");
        wrong.clear();
        for (const auto &e : index.entries()) {
            auto *item = row(Learn::openActionName(e));
            const int level = Learn::levelNumber(e.level);
            if (!item || !item->text().contains(e.title) || !item->text().endsWith("   Learn")
                || (level && !item->text().contains(Learn::levelWord(level) + " tutorial"))) wrong << e.id;
        }
        check(wrong.isEmpty(), "the action search lists every tutorial with its level and place: " + wrong.join(' '));
        check(row("tutorialOpenFile") && row("tutorialAuthorCatalog"), "it also lists the author's menu rows");
        settle();
        finder->grab().save(out.filePath("action-search.png"));
        // One that is not in the menu.
        filter->setText("diagnose repair");
        auto *repair = row("tutorialOpen.editor-repair");
        check(repair, "a tutorial outside the menu is found");
        if (repair) {
            rows->setCurrentItem(repair);
            QTest::keyClick(rows, Qt::Key_Return);
            settle();
            check(shell.tutorial->session().lesson().id == "editor-repair", "Enter opens it");
        } else finder->close();
        shell.tutorial->close();
    }

    // Task 24: a notice offers the fix guide that fits its text. The guides are
    // the check's own; the bundled ones are tried on the design check.
    {
        const QString unknown = "learn_route_undefined", other = "print vertex[9999].x", missing = out.filePath("no-such-model.fe");
        auto offered = [&](const QString &id, const QString &source, const QString &match) {
            files["/" + id] = lessonFile(id, "Guide " + id, "A cause.", {{"category", "fix"}, {"group", "Evolve"}, {"level", "basic"}, {"minutes", 3},
                {"offer_on", QJsonArray{QJsonObject{{"source", source}, {"match", match}}}}});
            return "/" + id;
        };
        const QStringList guidePaths = {offered("offer-load", "load-error", "."), offered("offer-engine", "engine-error", "syntax error"),
                                        offered("offer-editor", "editor-problem", "no_refne"), offered("offer-design", "design-check", ".")};
        QStringList guideFaults;
        const auto guideIndex = Learn::Index::build(guidePaths, "/topics", [&](const QString &path, QByteArray *bytes) {
            *bytes = files.value(path);
            return files.contains(path);
        }, &guideFaults);
        check(guideIndex.entries().size() == guidePaths.size(), "the test guides load " + guideFaults.join("; "));
        Feedback::setOverlaysEnabled(true);
        shell.selectWorkspace(Shell::Workspace::Evolve);
        settle();
        auto *banner = shell.errorBanner;
        auto *offer = shell.findChild<QPushButton *>("errorFixGuide");
        auto idle = [&] { return wait([&] { return engine.ready && !engine.busy(); }, 20000); };
        auto fails = [&](const QString &command) {
            banner->dismiss();
            wait([&] { return !banner->isVisible(); }, 3000);
            idle();
            shell.dispatch(command, "test");
            const bool shown = wait([&] { return banner->open() && banner->command() == command; }, 20000);
            idle();
            QTest::qWait(400);
            log << "banner: " << banner->label->text().simplified() << '\n';
            return shown;
        };
        // One guide's details, not a running tutorial.
        auto openedGuide = [&](const QString &id) {
            settle();
            const bool ok = window->isVisible() && window->currentPage() == "fix" && window->currentId() == id && !shell.tutorial->active();
            window->hide();
            return ok;
        };
        auto menuGuide = [&](QWidget *of, const QPoint &at) {   // chooses Fix guide in the row's menu
            bool found = false;
            QTest::qWait(500);   // hiding Learn activates the main window, which closes a menu
            QTimer::singleShot(200, &shell, [&] {
                auto *menu = qobject_cast<QMenu *>(QApplication::activePopupWidget());
                log << "menu: " << (menu ? QString::number(menu->actions().size()) : QString("none")) << '\n';
                if (!menu) return;
                for (auto *a : menu->actions())
                    if (a->text() == "Fix guide") { found = true; menu->setActiveAction(a); QTest::keyClick(menu, Qt::Key_Return); return; }
                menu->close();
            });
            emit of->customContextMenuRequested(at);
            return found;
        };
        check(banner && offer, "the error banner has a Fix guide button");
        if (banner && offer) {
            check(fails(unknown) && offer->isHidden(), "without a matching guide a failed command shows no Fix guide");
            shell.fixGuides = &guideIndex;
            check(fails(unknown) && offer->isVisible() && offer->text() == "Fix guide"
                      && shell.rect().contains(QRect(offer->mapTo(&shell, QPoint()), offer->size())),
                  "with one it does");
            Verify::captureWindow(&shell, out, "fix-offer-banner");
            check(window->isHidden(), "nothing opens by itself");
            offer->click();
            check(openedGuide("offer-engine"), "the button opens the guide's details and starts nothing");
            check(banner->open(), "the banner stays");
            check(fails(other) && offer->isHidden(), "an error the guide does not fit hides the button again");
            banner->dismiss();

            // FIX-487: a warning offers its guide in a notice, once for each command.
            shell.fixGuides = nullptr;
            QFile never(out.filePath("never.fe"));
            if (never.open(QIODevice::WriteOnly))
                never.write("quantity never fixed = -1 method vertex_scalar_integral\nscalar_integrand: x^2\n"
                            "vertices\n1 -1 0 0 fixed\n2 0.5 0.4 0 never\n3 1 0 0 fixed\nedges\n1 1 2\n2 2 3\n");
            never.close();
            auto warned = [&](const QString &command, const QString &code, const QString &start, const QString &id, int atLeast) {
                idle();
                const auto told = shell.notices->history().size() ? shell.notices->history().first().time : QDateTime();
                const int before = int(engine.diagnostics.size());
                shell.dispatch(command, "test");
                idle();
                QTest::qWait(300);
                int warnings = 0, offers = 0;
                for (int i = before; i < engine.diagnostics.size(); ++i) warnings += engine.diagnostics[i].severity == "warning" && engine.diagnostics[i].code == code;
                for (const auto &n : shell.notices->history()) offers += (!told.isValid() || n.time > told) && n.action == "Fix guide" && n.text.startsWith(start);
                log << command << ": " << warnings << " warnings, " << offers << " offers\n";
                check(warnings >= atLeast && offers == 1, "warning " + code + " offers its guide once: " + command);
                NoticeCard *card = nullptr;
                for (auto *c : shell.notices->cards()) if (c->notice().text.startsWith(start)) card = c;
                check(card && card->isVisible() && window->isHidden() && !banner->open(), "in a notice; no error banner, and nothing opens by itself");
                if (!card) return;
                Verify::captureWindow(&shell, out, "fix-offer-" + code);
                QTest::mouseClick(card, Qt::LeftButton, Qt::NoModifier, card->actionRect().center());
                check(openedGuide(id), "its button opens " + id);
            };
            idle();
            check(shell.runFileScope("load", never.fileName()) && idle(), "a model whose constraint cannot be met loads");
            warned("g 4", "1055", "Volume or quantity", "fix-vol", 4);
            warned("g 2", "1055", "Volume or quantity", "fix-vol", 2);
            check(shell.runFileScope("load", QDir(engine.workingDirectory()).filePath("fe/cube.fe")) && idle(), "the cube loads");
            shell.dispatch("optimize off; scale := 50; check_increase on", "test");
            warned("g", "1865", "Motion would have increased energy", "fix-up", 1);
            shell.fixGuides = &guideIndex;
        }

        // Editor Problems: the row's menu and its details.
        shell.buildEditorWorkspace();
        shell.selectWorkspace(Shell::Workspace::Editor);
        const QString typo = out.filePath("typo.fe");
        QFile typed(typo);
        if (typed.open(QIODevice::WriteOnly))
            typed.write("vertices\n1 0 0 0\n2 1 0 0\n3 0 1 0\nedges\n1 1 2 no_refne\n2 2 3\n3 3 1\nfaces\n1 1 2 3\n");
        typed.close();
        QString why;
        auto *ide = shell.editorWorkspace;
        check(ide->openFile(typo, &why), "the Editor opens a datafile with a typing error " + why);
        auto *problems = ide->problemsPanel();
        auto rowOf = [&] {
            for (int i = 0; i < problems->shown().size(); ++i)
                if (problems->shown()[i].message.contains("no_refne")) return i;
            return -1;
        };
        const bool listed = wait([&] { return rowOf() >= 0; }, 10000);
        check(listed, "Problems lists it");
        if (listed) {
            if (auto *bottom = shell.findChild<QTabWidget *>("ideBottom")) bottom->setCurrentWidget(problems);
            settle();
            auto *item = problems->tree()->topLevelItem(rowOf());
            check(item->toolTip(2).contains("fix guide"), "its details name the guide");
            check(menuGuide(problems->tree(), problems->tree()->visualItemRect(item).center()) && openedGuide("offer-editor"),
                  "its menu opens the guide");
            ide->currentEditor()->setCursorPosition(problems->shown()[rowOf()].range.line, 0);
            bool inMenu = false;
            ide->showMenu = [&](const QPoint &, QMenu *menu) {
                for (auto *a : menu->actions())
                    if (a->text() == "Fix guide") { inMenu = true; a->trigger(); return; }
            };
            ide->quickFixAtCaret();
            ide->showMenu = nullptr;
            check(inMenu && openedGuide("offer-editor"), "so does the quick fix menu at the line");
        }

        // Design checks: a sphere of liquid with nothing to hold it.
        shell.selectWorkspace(Shell::Workspace::Design);
        auto design = Fluid::FluidDesign::empty();
        design.mesh.targetLength = "0.1";
        design.gravity.enabled = true;
        design.gravity.bond = "1";
        Fluid::Feature ball;
        ball.id = "learn-route-ball";
        ball.name = "Ball";
        ball.fluid = design.fluids[1].id;
        ball.kind = Fluid::FeatureKind::Sphere;
        ball.dims = {{"radius", "1"}};
        design.features = {ball};
        shell.applyDesignEdit(design, "Test design");
        showDesignChecks(shell);
        settle();
        auto *message = shell.findChild<QLabel *>("checkSelect_no_support");
        check(message && message->text().contains("href='guide'"), "a design check shows the guide in its row");
        if (message) {
            Verify::captureWindow(&shell, out, "fix-offer-checks");
            emit message->linkActivated("guide");
            check(openedGuide("offer-design"), "the link opens it");
            message = shell.findChild<QLabel *>("checkSelect_no_support");   // a render replaces the rows
            const bool chosen = message && menuGuide(message, message->rect().center());
            check(chosen, "the row's menu has it too");
            check(openedGuide("offer-design"), "and opens it");
        }
        shell.fixGuides = nullptr;
        refreshDesignChecks(shell);
        settle();
        message = shell.findChild<QLabel *>("checkSelect_no_support");
        if (message) emit message->linkActivated("guide");
        check(message && openedGuide("fix-gen"), "the bundled guide for a blocked design opens from the same row");
        const Learn::Index noGuides;
        shell.fixGuides = &noGuides;
        refreshDesignChecks(shell);
        settle();
        message = shell.findChild<QLabel *>("checkSelect_no_support");
        check(message && !message->text().contains("href='guide'") && message->contextMenuPolicy() == Qt::DefaultContextMenu,
              "without a guide the row is as before");
        shell.fixGuides = nullptr;

        // Last, as it leaves no model: a load that fails is a load error.
        if (banner && offer) {
            shell.fixGuides = &guideIndex;
            shell.selectWorkspace(Shell::Workspace::Evolve);
            banner->dismiss();
            QFile broken(missing);
            if (broken.open(QIODevice::WriteOnly)) broken.write("vertices\n1 0 0 0\nedges\n1 1 9\n");
            broken.close();
            idle();
            check(shell.runFileScope("load", missing) && wait([&] { return banner->open(); }, 20000) && offer->isVisible(), "a failed load offers its guide");
            log << "banner: " << banner->label->text().simplified() << '\n';
            offer->click();
            check(openedGuide("offer-load"), "it is the guide for loads, not for commands");
            banner->dismiss();
        }
        shell.fixGuides = nullptr;
        Feedback::setOverlaysEnabled(false);
    }
    access();
    log << (passed ? "RESULT PASS\n" : "RESULT FAIL\n");
    return passed ? 0 : 1;
}

// D-297 Task 20: every page at the sizes the mockup was compared at, for a
// learner with one finished and one unfinished tutorial. For 100% and 150%,
// run the route with QT_SCALE_FACTOR set for the screen.
int verifyLearnReview(Shell &shell, Engine &, const QString &directory)
{
    QDir().mkpath(directory);
    const QDir out(QFileInfo(directory).absoluteFilePath());
    QFile checks(out.filePath("checks.txt"));
    if (!checks.open(QIODevice::WriteOnly | QIODevice::Text)) return 2;
    QTextStream log(&checks);
    bool passed = true;
    auto check = [&](bool ok, const QString &what) { passed &= ok; log << (ok ? "PASS " : "FAIL ") << what << '\n'; log.flush(); };
    Learn::progress().resetAll();
    auto record = [](const QString &id, int step, bool finished, const QString &at) {
        const auto *e = Learn::bundled().find(id);
        Learn::progress().save(id, QJsonObject{{"lesson", id}, {"content_version", e->contentVersion}, {"step", e->stepIds.value(step)},
                                               {"finished", finished}, {"saved_at", at}});
    };
    record("evolve-first-run", 0, true, "2026-12-28T10:00:00.000Z");
    record("evolve-predict", 2, false, "2026-12-28T11:00:00.000Z");
    QList<QPair<QString, QString>> views;
    for (const auto &p : Learn::pages()) views << qMakePair(p.id, QString());
    views << qMakePair(QString("tools"), QString("evolve-predict")) << qMakePair(QString("problems"), QString("p5-elliptic-end-drop"))
          << qMakePair(QString("tools"), QString("evolve.refine"));
    shell.showLearn("home");
    auto *window = shell.learnWindow;
    log << "device pixel ratio " << window->devicePixelRatioF() << '\n';
    for (int theme : {1, 2}) {
        if (auto scheme = shell.findChild<QAction *>("themeScheme" + QString::number(theme))) scheme->trigger();
        for (int width : {1400, 900}) {
            window->resize(width, 720);
            for (const auto &view : views) {
                shell.showLearn(view.first, view.second);
                QTest::qWait(120);
                bool level = true;
                for (auto scroll : window->findChildren<QScrollArea *>())
                    level &= !scroll->isVisible() || scroll->horizontalScrollBar()->maximum() == 0;
                const QString name = QString("review-%1-%2-%3").arg(view.second.isEmpty() ? view.first : view.first + "-" + view.second.section('.', -1))
                                         .arg(width).arg(theme == 1 ? "dark" : "light");
                check(window->width() == width && window->currentPage() == view.first && window->currentId() == view.second
                          && level && cardsWhole(window, log) && Verify::captureWindow(window, out, name), name);
            }
        }
    }
    window->hide();
    log << (passed ? "RESULT PASS\n" : "RESULT FAIL\n");
    return passed ? 0 : 1;
}
