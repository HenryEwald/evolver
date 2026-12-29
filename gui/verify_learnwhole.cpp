// D-297 Task 49: one tutorial of each category, from an empty start and with the
// maker alone. Every press is a mouse click on what is really under the pointer,
// and every text is typed; the counts go to clicks.txt. Then the first one again,
// by keyboard alone. EVOLVER_MAKER_ONLY=whole runs only this part; whole-tools,
// whole-problems, whole-fix and whole-keys run one tutorial each, so that they
// can go side by side.
#include "verify_learnforms.h"

#include "engine.h"
#include "help/controllocator.h"
#include "ide/editorworkspace.h"
#include "ide/feeditor.h"
#include "learn/learnpages.h"
#include "learn/learnwindow.h"
#include "learn/maker.h"
#include "learn/picker.h"
#include "learn/stepchoices.h"
#include "shell.h"
#include "tutorial/card.h"
#include "tutorial/exerciseview.h"
#include "tutorial/player.h"
#include "verifycapture.h"
#include "viewport.h"

#include <Qsci/qsciscintillabase.h>

#include <QAbstractItemView>
#include <QAction>
#include <QApplication>
#include <QComboBox>
#include <QCompleter>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMouseEvent>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QRadioButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QTabBar>
#include <QTabWidget>
#include <QToolBar>
#include <QtTest/QTest>

void verifyLearnWhole(Shell &shell, Engine &engine, const QDir &out, const std::function<bool(bool, const QString &)> &check)
{
    const auto wait = [](auto done, int limit = 5000) {
        QElapsedTimer clock;
        clock.start();
        while (!done() && clock.elapsed() < limit) QTest::qWait(20);
        return bool(done());
    };
    const auto settled = [&] { return engine.ready && engine.haveState && !engine.busy() && engine.inputContext().isEmpty(); };
    QFile table(out.filePath("clicks.txt"));
    if (!check(table.open(QIODevice::WriteOnly | QIODevice::Text), "the counts can be written")) return;
    const QString only = qEnvironmentVariable("EVOLVER_MAKER_ONLY").section("whole-", 1);
    const auto wanted = [&](const QString &part) { return only.isEmpty() || only == part; };
    int clicks = 0, typed = 0, scrolls = 0;
    QString phase;
    const auto count = [&](const QString &what) {
        table.write(QString("%1 | %2 | clicks %3 | characters %4 | scrolls %5\n").arg(phase, what).arg(clicks).arg(typed).arg(scrolls).toUtf8());
        table.flush();
        clicks = typed = scrolls = 0;
    };

    // ---- A hand on the mouse

    const auto reach = [&](QWidget *w) {
        for (auto *up = w->parentWidget(); up; up = up->parentWidget())
            if (auto *area = qobject_cast<QScrollArea *>(up); area && area->widget() && area->widget()->isAncestorOf(w)
                && !area->viewport()->rect().contains(QRect(w->mapTo(area->viewport(), QPoint()), w->size()))) {
                area->ensureWidgetVisible(w, 0, 20);
                ++scrolls;
                QTest::qWait(30);
            }
    };
    // Presses at a point of a widget, if it is what the pointer would meet there.
    const auto press = [&](QWidget *w, const QString &what, QPoint at = QPoint(-1, -1)) {
        if (!check(w && wait([&] { return w->isVisible() && w->isEnabled(); }, 3000), what + " can be used")) return false;
        reach(w);
        // A choice answers on its circle and text, not on the empty room after them.
        if (at.x() < 0) at = qobject_cast<QRadioButton *>(w) ? QPoint(10, w->height() / 2) : w->rect().center();
        auto *under = w->window()->childAt(w->mapTo(w->window(), at));
        if (!check(!under || under == w || w->isAncestorOf(under), what + " is not covered (" + (under ? under->objectName() + " " + under->metaObject()->className() : QString()) + ")")) return false;
        QTest::mouseClick(under ? under : w, Qt::LeftButton, {}, (under ? under : w)->mapFrom(w, at));
        ++clicks;
        QTest::qWait(60);
        return true;
    };
    auto maker = shell.maker();
    const auto find = [&](const QString &name, int n = 0) -> QWidget * {
        QWidget *found = nullptr;
        wait([&] {
            int k = n;
            for (auto w : maker->findChildren<QWidget *>(name))
                if (!found && w->isVisible() && !k--) found = w;
            return found != nullptr;
        }, 1500);
        return found;
    };
    const auto tap = [&](const QString &name, int n = 0) { return press(find(name, n), name); };
    const auto keys = [&](const QString &text) {
        if (auto *w = shell.focusWidget()) QTest::keyClicks(w, text);
        typed += text.size();
    };
    const auto fill = [&](const QString &name, const QString &text, int n = 0) {
        auto *w = find(name, n);
        // A field that has the focus already needs no click.
        if (!w || !(shell.focusWidget() == w || w->isAncestorOf(shell.focusWidget()))) if (!press(w, name)) return;
        if (auto *line = qobject_cast<QLineEdit *>(shell.focusWidget())) line->selectAll();
        else if (auto *many = qobject_cast<QPlainTextEdit *>(shell.focusWidget())) many->selectAll();
        keys(text);
    };
    const auto choose = [&](const QString &name, const std::function<bool(QComboBox *, int)> &is, const QString &what, int n = 0) {
        auto *box = qobject_cast<QComboBox *>(find(name, n));
        if (!press(box, name)) return;
        int row = -1;
        for (int i = 0; i < box->count() && row < 0; ++i) if (is(box, i)) row = i;
        if (!check(row >= 0, name + " offers " + what)) { box->hidePopup(); return; }
        QTest::qWait(QApplication::doubleClickInterval() + 30);   // a release just after the list opens is not taken
        auto *view = box->view();
        if (view->isVisible()) {
            const auto index = box->model()->index(row, box->modelColumn(), box->rootModelIndex());
            view->scrollTo(index);
            QTest::mouseMove(view->viewport(), view->visualRect(index).center());
            QTest::mouseClick(view->viewport(), Qt::LeftButton, {}, view->visualRect(index).center());
        }
        ++clicks;
        check(wait([&] { return box->currentIndex() == row || is(box, box->currentIndex()); }, 1000), what + " is chosen in " + name + ": " + box->currentText());
        QTest::qWait(40);
    };
    const auto byText = [](const QString &text) { return [text](QComboBox *b, int i) { return b->itemText(i) == text; }; };
    const auto byData = [](const QString &id) { return [id](QComboBox *b, int i) { return b->itemData(i).toString() == id; }; };
    const auto tab = [&](int index) {
        auto *bar = maker->findChild<QTabWidget *>("makerTabs")->tabBar();
        press(bar, "the tab " + bar->tabText(index), bar->tabRect(index).center());
    };
    auto &draft = maker->draft();
    const auto add = [&](const QString &kind, const QString &title, const QString &text) {
        auto *menu = maker->findChild<QMenu *>("makerAddMenu");
        auto *action = maker->findChild<QAction *>("makerAdd_" + kind);
        const int before = draft.stepCount();
        if (!press(find("makerAdd"), "Add step") || !check(menu->isVisible(), "Add step opens its menu")) return;
        QTest::mouseClick(menu, Qt::LeftButton, {}, menu->actionGeometry(action).center());
        ++clicks;
        check(wait([&] { return draft.stepCount() == before + 1 && maker->step() == before; }), "a " + kind + " step comes after the others");
        QTest::qWait(60);
        fill("makerStepTitle", title);
        fill("makerStepText", text);
    };
    const auto faults = [&] {
        tab(2);
        QTest::qWait(60);
        QStringList l;
        auto *list = maker->findChild<QListWidget *>("makerChecks");
        for (int i = 0; i < list->count(); ++i) l << list->item(i)->text();
        return l;
    };
    const auto card = [&] { return shell.tutorial->card(); };
    const auto step = [&] { return shell.tutorial->session().current(); };
    const auto next = [&] {
        QTest::qWait(80);
        auto *b = card() ? card()->primaryButton() : nullptr;
        wait([&] { return b && b->isVisible() && b->isEnabled(); }, 10000);
        press(b, "the card's button " + (b ? "\"" + b->text() + "\"" : QString()));
        QTest::qWait(80);
        wait([&] { return !shell.tutorial->checkRunning(); }, 20000);
        QTest::qWait(60);
    };
    const auto finished = [&] { return wait([&] { return shell.tutorial->session().state() == Tutorial::Session::State::Finished; }, 10000); };
    const auto send = [&](const QString &command) {
        wait(settled, 20000);
        check(shell.dispatch(command, "Console"), command + " is sent");
        QTest::qWait(60);
        wait(settled, 20000);
        QTest::qWait(150);
    };
    const auto test = [&](int steps) {
        tap("makerTest");
        const bool on = check(wait([&] { return shell.tutorial->testing() && shell.tutorial->active() && step() == 0; }, 20000), "Test plays it: "
                              + (maker->isVisible() ? maker->findChild<QLabel *>("makerMessage")->text() : QString()))
            && check(shell.tutorial->session().lesson().steps.size() == steps, QString("all %1 steps").arg(steps));
        wait(settled, 20000);
        QTest::qWait(300);
        return on;
    };
    const auto back = [&] {
        check(finished(), "every step is done");
        auto *bar = shell.findChild<QToolBar *>("makerTestBar");
        press(bar ? bar->findChild<QWidget *>("makerTestStop") : nullptr, "Stop in the Testing bar");
        check(wait([&] { return maker->isVisible() && !shell.tutorial->testing(); }), "the maker is back");
        QTest::qWait(100);
        QStringList left;
        if (auto *ide = shell.editorWorkspace)
            for (int i = 0; i < ide->documentCount(); ++i) if (ide->pathAt(i).contains("/testing/")) left << ide->pathAt(i);
        check(left.isEmpty(), "no copy of the test stays open in the Editor " + left.join(", "));
    };
    // From My tutorials, as a new author would. Returns with the About page filled in.
    const auto begin = [&](const QString &title, const QString &summary, const QString &objective, const QString &category, const QString &group,
                           const QString &level, const QString &file) {
        if (shell.learnWindow) shell.learnWindow->hide();
        maker->hide();
        shell.selectWorkspace(Shell::Workspace::Evolve, Shell::WorkspaceReason::User);
        QTest::qWait(100);
        clicks = typed = scrolls = 0;
        shell.showLearn("mine");
        QTest::qWait(80);
        clicks = 2;   // Learn in the menu bar, then My tutorials
        press(shell.learnWindow->mine()->findChild<QPushButton *>("learnMineMake"), "Make one");
        if (auto *discard = shell.findChild<QAbstractButton *>("makerUnsavedDiscard")) discard->click();
        QTest::qWait(60);
        check(maker->isVisible() && draft.stepCount() == 0 && draft.lesson().value("title").toString().isEmpty() && maker->shownTab() == "about", "it starts empty, at About");
        fill("makerTitle", title);
        fill("makerSummary", summary);
        choose("makerCategory", byText(category), category);
        choose("makerGroup", byText(group), group);
        tap("makerLevel_" + level);
        fill("makerObjective", objective);
        maker->chooseFile = [file] { return QFileInfo(file).absoluteFilePath(); };
        tap("makerPracticeChoose");
        clicks += 2;   // the file and Open, in the dialog
        count("About");
    };
    const auto complete = [&](const QString &id) {
        if (auto *suggest = find("makerMinutesSuggest")) press(suggest, "the suggested minutes");
        const auto left = faults();
        check(left == QStringList{"No problems found."}, "Check finds nothing: " + left.join(" / "));
        tap("makerSave");
        const auto *own = &maker->library();
        bool listed = false;
        for (const auto &e : own->list()) listed |= e.id == id;
        check(!maker->unsaved() && listed, "it is saved as a finished tutorial, " + id);
        count("Minutes, Check, Save");
        for (int theme : {1, 2}) {
            if (auto scheme = shell.findChild<QAction *>("themeScheme" + QString::number(theme))) scheme->trigger();
            tab(0);
            for (int i = 0; i < draft.stepCount(); ++i) {
                maker->selectStep(i);
                QTest::qWait(200);   // its card follows
                check(maker->findChild<QScrollArea *>("makerFormScroll")->horizontalScrollBar()->maximum() == 0, QString("form %1 does not scroll sideways").arg(i + 1));
                Verify::captureWindow(&shell, out, QString("whole-%1-%2%3").arg(id).arg(i + 1).arg(theme == 1 ? "-dark" : "-light"));
            }
        }
    };

    check(shell.openModel(QFileInfo("fe/cube.fe").absoluteFilePath(), "Open recent") && wait(settled, 20000), "the author has the cube open");

    // ---- Tools: a control to use, and a question

    if (wanted("tools")) {
    phase = "Tools";
    begin("Refine a cube", "Make the mesh of a cube finer.", "Refine a surface and say what it does to the facets.", "Tools", "Mesh and elements", "1", "fe/cube.fe");
    tab(0);
    add("read", "The mesh", "Each face of the cube is cut into flat triangles.");
    count("Read step");
    add("action", "Make it finer", "Choose Refine once.");
    tap("makerStepPick");
    auto *refine = Help::locate(&shell, QString(), "evolve.refine").widget.data();
    if (check(maker->picker->active() && refine && refine->isVisible(), "Pick on screen waits for a click")) {
        const QPoint at = refine->rect().center();
        const auto mouse = [&](QEvent::Type type, Qt::MouseButton button, Qt::MouseButtons down) {
            QMouseEvent e(type, QPointF(at), QPointF(refine->mapToGlobal(at)), button, down, {});
            QApplication::sendEvent(refine, &e);
        };
        mouse(QEvent::MouseMove, Qt::NoButton, Qt::NoButton);
        mouse(QEvent::MouseButtonPress, Qt::LeftButton, Qt::LeftButton);
        mouse(QEvent::MouseButtonRelease, Qt::LeftButton, Qt::NoButton);
        ++clicks;
        QTest::qWait(80);
    }
    check(draft.step(1).value("target") == "evolve.refine", "the button is picked");
    choose("makerStepDone", byData("engine.refineSucceeded"), "a refined mesh");
    count("Do step");
    add("quiz", "What happened", "Look at one of the old triangles.");
    fill("makerQuizQuestion", "How many facets does one facet become?");
    fill("makerChoiceText", "Two", 0);
    fill("makerChoiceText", "Four", 1);
    tap("makerChoiceRight", 1);
    fill("makerChoiceWhy", "Every edge is cut in two, not one of them.");
    fill("makerQuizExplanation", "Each edge is cut in two, which makes four.");
    count("Quiz step");
    add("recap", "Done", "Refine cuts every edge in two.");
    count("Recap step");
    if (test(4)) {
        Verify::captureWindow(&shell, out, "whole-test");
        next();
        press(shell.tutorial->resolve("evolve.refine"), "Refine");
        check(wait([&] { return settled() && step() == 2; }, 20000) || (next(), step() == 2), "the refined mesh is noticed");
        press(card()->findChild<QWidget *>("tutorialQuizChoice_1"), "the answer Four");
        for (int i = 0; i < 4 && !(shell.tutorial->session().state() == Tutorial::Session::State::Finished); ++i) next();
        back();
    }
    count("Test");
    tab(1);
    complete("refine-a-cube");
    }

    // ---- Problems: what is done is recorded, then a prediction and a goal

    if (wanted("problems")) {
    phase = "Problems";
    begin("Round a cube", "Let a cube of film become a sphere.", "Bring a film near its least area.", "Problems", "Films and foams", "2", "fe/cube.fe");
    tab(0);
    add("read", "A cube of film", "A film with this volume wants the least area.");
    count("Read step");
    tap("makerRecord");
    auto *bar = shell.findChild<QToolBar *>("makerRecordBar");
    if (!check(bar && bar->isVisible(), "Record starts")) return;
    press(shell.tutorial->resolve("evolve.refine"), "Refine");
    wait(settled, 20000);
    QTest::qWait(200);
    press(bar->findChild<QWidget *>("makerRecordStop"), "Stop in the Recording bar");
    check(wait([&] { return !maker->recording(); }) && draft.stepCount() == 2 && maker->step() == 1, QString("one step was recorded (%1), and it is selected").arg(draft.stepCount()));
    fill("makerStepTitle", "Refine first");
    fill("makerStepText", "Choose Refine, so that the film can bend.");
    count("Recorded step");
    add("predict", "Before you run", "Say what ten iterations do.");
    choose("makerPredictValue", byData("total_energy"), "the energy");
    fill("makerPredictQuestion", "After ten iterations, the energy...");
    fill("makerPredictWhy", "Each iteration goes downhill.", 0);
    fill("makerPredictWhy", "The step was too large.", 1);
    fill("makerPredictDiscussion", "Which way does an iteration move?");
    count("Predict step");
    add("try", "Nearly a sphere", "Refine and run until the energy is close to that of a sphere.");
    fill("makerTryGoal", "An energy below 4.9");
    tap("makerTryAdd");
    choose("makerTryValue", byData("total_energy"), "the energy");
    choose("makerTryRelation", byData("below"), "below");
    fill("makerTryNumber", "4.9");
    fill("makerTryWhy", "It is still {value}. Refine once more, then run.");
    count("Try step");
    add("recap", "Done", "A sphere of this volume has the energy 4.836.");
    count("Recap step");
    if (test(5)) {
        next();
        press(shell.tutorial->resolve("evolve.refine"), "Refine");
        check(wait([&] { return settled() && step() == 2; }, 20000), "the refined mesh is noticed");
        press(card()->findChild<QWidget *>("tutorialCardPredict_decrease"), "the prediction");
        next();
        press(shell.tutorial->resolve("evolve.run"), "Run");
        check(wait([&] { return settled() && shell.tutorial->predictionPassed(); }, 20000), "the run answers the prediction");
        next();
        check(step() == 3, "the goal comes");
        next();
        check(!shell.tutorial->tryPassed(), "ten iterations are not enough");
        send("r; g 30; r; g 60");
        next();
        check(shell.tutorial->tryPassed(), "the goal can be reached: " + engine.stateValues.value("total_energy").toString());
        for (int i = 0; i < 3 && shell.tutorial->session().state() != Tutorial::Session::State::Finished; ++i) next();
        back();
    }
    count("Test");
    tab(1);
    complete("round-a-cube");
    }

    // ---- Fix something: a datafile with a fault

    if (wanted("fix")) {
    phase = "Fix";
    begin("Mend a face", "Repair an edge that names a missing vertex.", "Find an edge with a wrong vertex.", "Fix something", "Editor", "1", "fe/cube.fe");
    tab(0);
    add("read", "An error on loading", "The engine names the line it stopped at.");
    count("Read step");
    add("repair", "Mend it", "The file does not load. Find out why.");
    tap("makerExerciseOpen");
    auto *copy = shell.editorWorkspace ? shell.editorWorkspace->currentEditor() : nullptr;
    if (!check(copy && shell.workspace() == Shell::Workspace::Editor && maker->isVisible(), "the copy opens beside the maker")) return;
    const auto swap = [&](Ide::FeEditor *e, const QByteArray &line, const QByteArray &with) {
        const auto at = e->text().toUtf8().indexOf(line);
        if (!check(at >= 0, "the file has " + line)) return;
        e->SendScintilla(QsciScintillaBase::SCI_SETSEL, (unsigned long)(at + line.size() - 1), long(at + line.size()));
        e->setFocus();
        QTest::keyClicks(e, with);
        clicks += 2;   // a double click on the number
        typed += with.size();
        QTest::qWait(80);
    };
    swap(copy, "12  4 8", "9");
    const QString path = maker->desk.copies.value(draft.stepId(maker->step()));
    check(wait([&] { return !maker->desk.problems(path).isEmpty(); }, 20000), "Problems has the fault");
    wait([&] { return find("makerExerciseKeep")->isEnabled(); }, 3000);
    tap("makerExerciseKeep");
    fill("makerExerciseExplanation", "Edge 12 ends at vertex 8.");
    tap("makerExerciseCheck");
    auto *said = maker->findChild<QLabel *>("makerExerciseResult");
    check(wait([&] { return said->isVisible() && said->text().startsWith("The repaired file passes."); }, 20000), "the engine agrees: " + said->text());
    count("Repair step");
    add("recap", "Done", "Each edge names two vertices of the list above it.");
    count("Recap step");
    if (test(3)) {
        next();
        check(wait([&] { return step() == 1 && shell.tutorial->exercise() && shell.tutorial->exercise()->alive(); }, 20000), "the faulty file opens");
        next();
        check(!shell.tutorial->exercisePassed(), "it does not pass as it is");
        swap(shell.tutorial->exercise()->editor(), "12  4 9", "8");
        next();
        check(shell.tutorial->exercisePassed(), "the repaired one does: " + shell.tutorial->checkResult());
        for (int i = 0; i < 3 && shell.tutorial->session().state() != Tutorial::Session::State::Finished; ++i) next();
        back();
    }
    count("Test");
    tab(1);
    complete("mend-a-face");
    }

    // ---- The first one again, without the mouse

    if (wanted("keys")) {
    phase = "Keyboard";
    int pressed = 0;
    if (shell.learnWindow) shell.learnWindow->hide();
    maker->hide();
    shell.selectWorkspace(Shell::Workspace::Evolve, Shell::WorkspaceReason::User);
    QTest::qWait(100);
    // Where the user's next key goes.
    const auto focus = [&]() -> QWidget * {
        if (auto *w = QApplication::activePopupWidget()) return w;
        if (shell.learnWindow && shell.learnWindow->isVisible()) return shell.learnWindow->focusWidget() ? shell.learnWindow->focusWidget() : shell.learnWindow;
        return shell.focusWidget() ? shell.focusWidget() : &shell;
    };
    const auto key = [&](Qt::Key k, Qt::KeyboardModifiers m = Qt::NoModifier) { QTest::keyClick(focus(), k, m); ++pressed; QTest::qWait(15); };
    const auto type = [&](const QString &text) { QTest::keyClicks(focus(), text); typed += text.size(); QTest::qWait(15); };
    const auto at = [&](const QString &name) { return focus()->objectName() == name; };
    const auto to = [&](const QString &name, bool backward = false) {
        for (int i = 0; i < 90 && !at(name); ++i) key(backward ? Qt::Key_Backtab : Qt::Key_Tab, backward ? Qt::ShiftModifier : Qt::NoModifier);
        return check(at(name), "Tab reaches " + name + (at(name) ? QString() : ", not " + focus()->objectName()));
    };
    const auto pickItem = [&](const QString &name, const std::function<bool(QComboBox *, int)> &is) {
        if (!to(name)) return;
        auto *box = qobject_cast<QComboBox *>(focus());
        for (int i = 0; i < box->count() && !(box->currentIndex() >= 0 && is(box, box->currentIndex())); ++i) key(Qt::Key_Down);
        check(box->currentIndex() >= 0 && is(box, box->currentIndex()), "Down chooses in " + name + ": " + box->currentText());
    };
    const auto addKey = [&](const QString &kind, const QString &title, const QString &text) {
        auto *menu = maker->findChild<QMenu *>("makerAddMenu");
        if (!at("qt_tabwidget_tabbar")) {
            key(Qt::Key_T, Qt::ControlModifier | Qt::AltModifier);
            check(at("makerSteps"), "Ctrl+Alt+T leads from the form to the list of steps");
        }
        if (!to("makerAdd")) return;
        QTest::keyClick(focus(), Qt::Key_Space);
        ++pressed;
        for (int i = 0; i < 12 && menu->isVisible() && !(menu->activeAction() && menu->activeAction()->objectName() == "makerAdd_" + kind); ++i) { QTest::keyClick(menu, Qt::Key_Down); ++pressed; }
        QTest::keyClick(menu, Qt::Key_Return);
        ++pressed;
        check(wait([&] { return at("makerStepTitle"); }, 2000), "a " + kind + " step opens at its title");
        type(title);
        key(Qt::Key_Tab);
        type(text);
    };
    const auto toCard = [&] { key(Qt::Key_T, Qt::ControlModifier | Qt::AltModifier); QTest::qWait(60); };
    const auto told = [&](const QString &what) {
        table.write(QString("%1 | %2 | keys %3 | characters %4\n").arg(phase, what).arg(pressed).arg(typed).toUtf8());
        table.flush();
        pressed = typed = 0;
    };
    typed = 0;
    // Another program can have the keyboard, and a shortcut needs the active window.
    for (int i = 0; i < 5 && !shell.isActiveWindow(); ++i) { shell.activateWindow(); wait([&] { return shell.isActiveWindow(); }, 400); }
    key(Qt::Key_G, Qt::ControlModifier | Qt::AltModifier);
    if (!check(wait([&] { return shell.learnWindow && shell.learnWindow->isVisible(); }), "Ctrl+Alt+G opens Learn")) return;
    to("learnRail");
    for (int i = 0; i < 10 && shell.learnWindow->currentPage() != "mine"; ++i) key(Qt::Key_Down);
    check(shell.learnWindow->currentPage() == "mine", "Down leads to My tutorials");
    to("learnMineMake");
    key(Qt::Key_Space);
    if (!check(wait([&] { return maker->isVisible(); }) && at("makerTitle"), "Space on Make one opens the maker at its title")) return;
    type("Refine by keyboard");
    key(Qt::Key_Tab);
    type("Make the mesh finer.");
    pickItem("makerCategory", byText("Tools"));
    pickItem("makerGroup", byText("Mesh and elements"));
    to("makerLevel_1");
    key(Qt::Key_Space);
    to("makerObjective");
    type("Refine a surface.");
    maker->chooseFile = [] { return QFileInfo("fe/cube.fe").absoluteFilePath(); };
    to("makerPracticeChoose");
    key(Qt::Key_Space);
    check(draft.files().contains("cube.fe"), "Space chooses the practice file");
    told("Learn, About");
    to("qt_tabwidget_tabbar", true);
    key(Qt::Key_Left);
    addKey("read", "The mesh", "Each face is cut into triangles.");
    told("Read step");
    addKey("action", "Make it finer", "Choose Refine once.");
    to("makerStepControl");
    type("refine (evo");
    auto *line = qobject_cast<QLineEdit *>(shell.focusWidget());
    const auto *info = Tutorial::findTarget("evolve.refine");
    if (auto *list = line && line->completer() ? line->completer()->popup() : nullptr; check(info && list && wait([&] { return list->isVisible(); }, 1500), "typing lists the controls")) {
        for (int i = 0; i < 30 && list->currentIndex().data().toString() != Learn::controlLabel("evolve.refine"); ++i) key(Qt::Key_Down);
        key(Qt::Key_Return);
    }
    pickItem("makerStepDone", byData("engine.refineSucceeded"));
    check(draft.step(1).value("target") == "evolve.refine" && draft.step(1).value("complete") == "engine.refineSucceeded", "the step has its control and its end");
    told("Do step");
    addKey("quiz", "What happened", "Look at one old triangle.");
    to("makerQuizQuestion");
    type("How many facets does one become?");
    to("makerChoiceText");
    type("Two");
    do key(Qt::Key_Tab); while (!at("makerChoiceText") && pressed < 200);
    type("Four");
    to("makerChoiceRight", true);
    key(Qt::Key_Space);
    if (!draft.step(2).value("quiz").toObject().value("choices").toArray().at(1).toObject().value("correct").toBool()) key(Qt::Key_Down);
    check(draft.step(2).value("quiz").toObject().value("choices").toArray().at(1).toObject().value("correct").toBool(), "the right answer is marked");
    told("Quiz step");
    addKey("recap", "Done", "Refine cuts every edge in two.");
    told("Recap step");
    to("makerTest", true);
    key(Qt::Key_Return);
    if (check(wait([&] { return shell.tutorial->testing() && shell.tutorial->active(); }, 20000), "Enter on Test plays it")) {
        wait(settled, 20000);
        QTest::qWait(300);
        toCard();
        check(card()->isAncestorOf(shell.focusWidget()), "Ctrl+Alt+T leads to the card");
        key(Qt::Key_Space);
        check(wait([&] { return step() == 1; }), "Space goes on");
        shell.viewport->setFocus();
        key(Qt::Key_R, Qt::ControlModifier);
        if (!check(wait([&] { return step() == 2 && settled(); }, 20000), "Ctrl+R refines and the step is done")) { toCard(); key(Qt::Key_Space); }
        toCard();
        check(at("tutorialQuizChoice_0"), "Ctrl+Alt+T leads to the first choice of a question");
        key(Qt::Key_Down);
        key(Qt::Key_Space);
        for (int i = 0; i < 5 && shell.tutorial->session().state() != Tutorial::Session::State::Finished; ++i) { toCard(); key(Qt::Key_Space); QTest::qWait(250); }
        check(finished(), "every step is done by keyboard");
        Verify::captureWindow(&shell, out, "whole-keys-finished");
        toCard();
        for (int i = 0; i < 30 && shell.tutorial->testing() && !(focus()->objectName() == "makerTestStop"); ++i) key(Qt::Key_Tab);
        check(at("makerTestStop") , "Tab reaches Stop in the Testing bar, focus is " + focus()->objectName());
        key(Qt::Key_Space);
        check(wait([&] { return maker->isVisible() && !shell.tutorial->testing(); }), "and Space returns to the maker");
        QTest::qWait(100);
    }
    told("Test");
    // Recording: into the maker from the app, and out of the recording again.
    shell.viewport->setFocus();
    toCard();
    check(maker->isAncestorOf(shell.focusWidget()), "Ctrl+Alt+T leads from the app to the maker: " + focus()->objectName());
    to("makerRecord", true);
    key(Qt::Key_Return);
    check(maker->recording(), "Enter on Record starts it");
    shell.viewport->setFocus();
    key(Qt::Key_R, Qt::ControlModifier);
    wait(settled, 20000);
    QTest::qWait(200);
    toCard();
    check(at("makerRecordStop"), "Ctrl+Alt+T leads to Stop in the Recording bar: " + focus()->objectName());
    key(Qt::Key_Space);
    check(wait([&] { return !maker->recording(); }) && draft.stepCount() == 5, QString("Ctrl+R made one step (%1)").arg(draft.stepCount()));
    toCard();
    key(Qt::Key_Z, Qt::ControlModifier);
    check(draft.stepCount() == 4, "Ctrl+Z takes it back");
    toCard();
    to("qt_tabwidget_tabbar", true);
    key(Qt::Key_Right);
    to("makerMinutesSuggest");
    key(Qt::Key_Space);
    to("qt_tabwidget_tabbar", true);
    key(Qt::Key_Right);
    QTest::qWait(60);
    auto *list = maker->findChild<QListWidget *>("makerChecks");
    QStringList left;
    for (int i = 0; i < list->count(); ++i) left << list->item(i)->text();
    key(Qt::Key_S, Qt::ControlModifier);
    check(!maker->unsaved() && maker->errors() == 0, "Ctrl+S saves it, without errors: " + left.join(" / "));
    told("Record, minutes, Check, Save");
    }
}
