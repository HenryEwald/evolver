// D-297 Task 44: a goal and a challenge are made in the tutorial maker, from
// what the engine and the design have now, and played: first short of it, then
// right.
#include "verify_learnforms.h"

#include "engine.h"
#include "learn/maker.h"
#include "learn/makerrows.h"
#include "learn/makerstep.h"
#include "shell.h"
#include "tutorial/card.h"
#include "tutorial/player.h"
#include "verifycapture.h"

#include <QScrollArea>
#include <QAbstractButton>
#include <QAction>
#include <QComboBox>
#include <QElapsedTimer>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSpinBox>
#include <QtTest/QTest>

void verifyLearnGoals(Shell &shell, Engine &engine, const QDir &out, const std::function<bool(bool, const QString &)> &check)
{
    const auto wait = [](auto done, int limit = 5000) {
        QElapsedTimer clock;
        clock.start();
        while (!done() && clock.elapsed() < limit) QTest::qWait(20);
        return bool(done());
    };
    const auto settled = [&] { return engine.ready && engine.haveState && !engine.busy() && engine.inputContext().isEmpty(); };
    const auto send = [&](const QString &command) {
        wait(settled, 20000);
        const bool sent = check(shell.dispatch(command, "Console"), command + " is sent");
        QTest::qWait(40);
        check(wait(settled, 20000), command + " finishes");
        QTest::qWait(100);   // its state is published
        return sent;
    };
    auto maker = shell.maker();
    if (!check(shell.openModel(QFileInfo("fe/cube.fe").absoluteFilePath(), "Open recent") && wait(settled, 20000), "the author opens the cube")) return;
    maker->make();
    auto &draft = maker->draft();
    draft.setLessonField("title", "Reach it");
    maker->chooseFile = [] { return QFileInfo("fe/cube.fe").absoluteFilePath(); };
    maker->findChild<QPushButton *>("makerPracticeChoose")->click();
    maker->showTab("steps");
    maker->findChild<QAction *>("makerAdd_try")->trigger();
    QTest::qWait(60);
    const auto find = [&](const QString &name, int n = 0) -> QWidget * {
        QWidget *found = nullptr;
        wait([&] {
            int k = n;
            for (auto w : maker->form()->findChildren<QWidget *>(name))
                if (!found && w->isVisible() && !k--) found = w;
            return found != nullptr;
        }, 500);
        if (!found) check(false, name + " is in the form");
        return found;
    };
    const auto click = [&](const QString &name, int n = 0) {
        if (auto b = qobject_cast<QAbstractButton *>(find(name, n)); b && check(b->isEnabled(), name + " can be pressed")) { b->click(); QTest::qWait(40); }
    };
    const auto type = [&](const QString &name, const QString &text, int n = 0) {
        if (auto w = find(name, n)) {
            w->setFocus();
            if (auto line = qobject_cast<QLineEdit *>(w)) line->selectAll();
            QTest::keyClicks(w, text);
        }
    };
    const auto choose = [&](const QString &name, int i, int n = 0) {
        auto box = qobject_cast<QComboBox *>(find(name, n));
        if (!box || !check(i >= 0 && i < box->count(), name + " has the choice")) return;
        box->setCurrentIndex(i);
        emit box->activated(i);
        QTest::qWait(40);
    };
    const auto box = [&](const QString &name, int n = 0) { return qobject_cast<QComboBox *>(find(name, n)); };
    const auto text = [](const QJsonValue &v) { return QString::fromUtf8(QJsonDocument(QJsonObject{{"is", v}}).toJson(QJsonDocument::Compact)); };
    const auto said = [&](int n = 0) {
        const auto all = maker->form()->findChildren<QLabel *>("makerTrySaid");
        return n < all.size() && !all[n]->isHidden() ? all[n]->text() : QString();
    };
    const auto criterion = [&](int i) { return draft.step(maker->step()).value("try").toObject().value("criteria").toArray().at(i).toObject(); };

    // ---- A goal

    type("makerStepTitle", "Get there");
    type("makerStepText", "Make the cube round.");
    type("makerTryGoal", "Bring the energy down.");
    check(!find("makerTryAddOutcome")->isEnabled(), "no outcome can be added before one is seen");
    click("makerTryAdd");
    check(shell.focusWidget() == find("makerTryValue"), "Add value leads to the list of values");
    click("makerTryNow");
    check(said() == "Choose a value first.", "without a value there is nothing to fill in: " + said());
    choose("makerTryValue", box("makerTryValue")->findData("total_energy"));
    check(box("makerTryValue")->currentText().startsWith("Total energy: 6") && criterion(0).value("label") == "Total energy", "the list shows what the engine has: " + box("makerTryValue")->currentText());
    click("makerTryNow");
    check(criterion(0).value("equals").toDouble() == 6 && criterion(0).value("tolerance").toDouble() == 0.06 && said().contains("suggestion"),
          "the current value and a suggested tolerance are filled in: " + text(criterion(0)) + " " + said());
    type("makerTryTolerance", "0.2");
    check(criterion(0).value("tolerance").toDouble() == 0.2 && said().isEmpty(), "an own tolerance is no suggestion");
    choose("makerTryRelation", 1);
    check(criterion(0).value("below").toDouble() == 6 && !criterion(0).contains("equals") && !criterion(0).contains("tolerance") && said().contains("Leave some room"),
          "below keeps the number: " + text(criterion(0)) + " " + said());
    if (auto number = find("makerTryNumber")) {
        number->setFocus();
        QTest::keyClick(number, Qt::Key_A, Qt::ControlModifier);
        QTest::keyClick(number, Qt::Key_Delete);
        check(criterion(0).value("below") == QJsonValue("") && box("makerTryRelation")->currentData() == "below", "an empty number stays below");
        QTest::keyClicks(number, "5.1");
    }
    check(criterion(0).value("below").toDouble() == 5.1 && said().isEmpty(), "a number is typed: " + text(criterion(0)));
    type("makerTryWhy", "It is still {value}.");

    // A value of the design, which can be a text.
    click("makerTryAdd");
    auto values = box("makerTryValue", 1);
    const int count = values->findData("counts.facets");
    choose("makerTryValue", count, 1);
    click("makerTryNow", 1);
    check(criterion(1).value("equals").toDouble() == 24 && criterion(1).value("tolerance") == QJsonValue(0) && said(1).contains("count"), "a count has to be met exactly: " + text(criterion(1)));
    check(values->findData("design:parameterValues.AR") < 0, "a value of a design needs an open design");
    QString why;
    check(shell.openDesign(QFileInfo("gui/tutorials/fixtures/elliptic-tube.fe").absoluteFilePath(), &why, true), "the author opens a design " + why);
    const auto refresh = [&] { static_cast<Learn::ValueBox *>(values)->refresh(); };
    refresh();
    choose("makerTryValue", values->findData("design:parameterValues.AR"), 1);
    click("makerTryNow", 1);
    check(criterion(1).value("equals") == QJsonValue(2) && criterion(1).value("label") == "Design parameter AR" && values->currentText() == "Design parameter AR: 2", "a design parameter is measured: " + text(criterion(1)));
    choose("makerTryValue", values->findData("design:features.End drop.suppressed"), 1);
    check(criterion(1).value("text") == "false" && !criterion(1).contains("equals") && box("makerTryRelation", 1)->currentData() == "text" && find("makerTryText")->isVisible(), "a text is compared exactly: " + text(criterion(1)));
    shell.selectWorkspace(Shell::Workspace::Evolve);
    click("makerTryRemove", 1);
    check(draft.step(maker->step()).value("try").toObject().value("criteria").toArray().size() == 1, "it can be removed");

    // FIX-491: the console's short spelling is a run too.
    maker->watchOutcomes(true);
    send("g 5");
    check(maker->goals.seen == QStringList({"engine.commandSucceeded\tg 5", "engine.runSucceeded\tg 5"}), "g 5 in the console counts as a run: " + maker->goals.seen.join(", "));
    maker->watchOutcomes(false);
    maker->goals.seen.clear();

    // Outcomes: only what is seen while Test or Record watches.
    send("g 1");
    check(maker->goals.seen.isEmpty(), "nothing is noted before Test or Record starts");
    maker->watchOutcomes(true);
    send("r");
    send("go 5");
    check(maker->goals.seen.size() == 4, "what finished is noted: " + maker->goals.seen.join(", "));
    maker->watchOutcomes(false);
    send("g 2");
    check(maker->goals.seen.size() == 4, "and nothing after it ends");
    click("makerTryAddOutcome");
    auto outcomes = box("makerTryOutcome");
    QStringList offered;
    for (int i = 0; i < outcomes->count(); ++i) offered << outcomes->itemText(i);
    check(offered == QStringList({"\"r\" finished", "The mesh was refined", "\"go 5\" finished", "A run finished", "Choose an outcome"}), "they are offered: " + offered.join(", "));
    choose("makerTryOutcome", 2);
    check(criterion(1).value("event") == "engine.commandSucceeded" && !criterion(1).value("command").toString().isEmpty() && criterion(1).value("label") == "\"go 5\" finished"
              && outcomes->count() == 4, "one command is a goal: " + text(criterion(1)));
    type("makerTryName", "Five iterations", 1);
    choose("makerTryOutcome", 1);
    check(criterion(1).value("event") == "engine.refineSucceeded" && !criterion(1).contains("command") && criterion(1).value("label") == "Five iterations", "an own name stays: " + text(criterion(1)));
    draft.undoStack()->undo();
    QTest::qWait(40);
    check(criterion(1).value("event") == "engine.commandSucceeded" && box("makerTryOutcome")->currentText() == "\"go 5\" finished", "Undo takes the choice back");
    // FIX-500: a pattern for more than the recorded command.
    const auto found = [&] { auto l = qobject_cast<QLabel *>(find("makerTryFound")); return l ? l->text() : QString(); };
    check(found() == "Matches the recorded command: go 5", "the pattern field says what it matches: " + found());
    type("makerTryPattern", "^go [0-9]+$");
    check(criterion(1).value("command") == "^go [0-9]+$" && found() == "Matches the recorded command: go 5", "a wider pattern is kept: " + text(criterion(1)) + ", " + found());
    for (QWidget *w = find("makerTryFound"), *up = w; up; up = up->parentWidget())
        if (auto *scroll = qobject_cast<QScrollArea *>(up)) scroll->ensureWidgetVisible(w, 0, 120);
    QTest::qWait(50);
    Verify::captureWindow(&shell, out, "maker-goal-pattern");
    type("makerTryPattern", "^go 7$");
    check(criterion(1).value("command") == "^go 7$" && found() == "Does not match the recorded command: go 5", "one that misses it says so: " + found());
    for (const char *p : {".*", "go (", ""}) {
        if (auto line = qobject_cast<QLineEdit *>(find("makerTryPattern"))) { line->setFocus(); line->selectAll(); line->insert(p); emit line->textEdited(p); }
        check(criterion(1).value("command") == "^go 7$" && found().startsWith("Not used. "), QString("\"%1\" is refused: ").arg(p) + found());
    }
    type("makerTryPattern", "^go [0-9]+$");
    check(found() == "Matches the recorded command: go 5", "the recorded command is still known: " + found());
    maker->form()->focusField("try.criteria[1].command");
    check(shell.focusWidget() == find("makerTryPattern"), "a problem with the pattern leads to its field");
    maker->form()->focusField("try.criteria[1].label");
    check(shell.focusWidget() == find("makerTryName", 1), "a problem in Check leads to its field");
    lookAtForm(shell, out, check, "try", "try.goal");

    // ---- A challenge

    maker->findChild<QAction *>("makerAdd_challenge")->trigger();
    type("makerStepTitle", "On your own");
    type("makerStepText", "Repeat it without help.");
    const auto operations = [&] { return draft.step(maker->step()).value("challenge").toObject().value("operations").toArray(); };
    click("makerOperationAdd");
    click("makerOperationAdd");
    click("makerOperationAdd");
    check(operations().size() == 3 && find("makerOperation", 2) == shell.focusWidget(), "Add operation leads to the new one");
    if (auto n = qobject_cast<QSpinBox *>(find("makerOperationCount", 1))) n->setValue(5);
    type("makerOperationName", "Run five in all", 2);
    check(!find("makerOperationUp", 0)->isEnabled() && !find("makerOperationDown", 2)->isEnabled(), "the ends cannot move further");
    choose("makerOperation", 1, 1);
    check(operations().at(1) == QJsonObject{{"event", "engine.refineSucceeded"}}, "a refinement in between: " + text(operations()));
    click("makerOperationDown", 1);
    check(operations().at(1).toObject().value("iterations") == 5 && operations().at(1).toObject().value("label") == "Run five in all", "the order can change: " + text(operations()));
    click("makerOperationUp", 2);
    const QJsonArray wanted{QJsonObject{{"event", "model.loaded"}}, QJsonObject{{"event", "engine.refineSucceeded"}},
        QJsonObject{{"event", "engine.runSucceeded"}, {"iterations", 5}, {"label", "Run five in all"}}};
    check(operations() == wanted, "and back: " + text(operations()));
    maker->form()->focusField("challenge.operations[2].iterations");
    check(shell.focusWidget() == find("makerOperationCount"), "a problem in the challenge leads to its field");
    lookAtForm(shell, out, check, "challenge", "challenge.operations[0]");
    QStringList faults;
    for (const auto &d : draft.check()) faults << d.text();
    check(faults.isEmpty(), "neither step has a problem: " + faults.join("; "));

    // ---- Play them

    check(maker->save(), "it is saved");
    maker->close();
    auto player = shell.tutorial;
    QString problem;
    if (!check(shell.openTutorial(player->practiceRoot + "/library/reach-it/lesson.json", &problem), "it can be played " + problem)) return;
    const auto press = [&] {
        QTest::qWait(80);
        auto b = player->card()->primaryButton();
        if (check(b && b->isVisible() && b->isEnabled(), "the card's main button can be pressed: " + (b ? b->text() : QString()))) QTest::mouseClick(b, Qt::LeftButton);
        QTest::qWait(80);
    };
    press();
    if (!check(wait([&] { return settled() && player->session().current() == 0; }, 20000), "Start loads the cube")) return;
    QTest::qWait(200);
    send("g 1");
    press();
    check(!player->tryPassed(), "one iteration is not enough");
    QTest::qWait(60);
    QStringList shown;
    for (auto l : player->card()->findChildren<QLabel *>()) if (l->isVisible()) shown << l->text();
    check(shown.join(" | ").contains("It is still"), "the card says why not: " + shown.join(" | "));
    Verify::captureWindow(&shell, out, "play-try");
    send("r");
    send("go 5");
    press();
    check(player->tryPassed(), "the goal is reached");
    press();
    if (!check(wait([&] { return player->session().current() == 1; }), "the challenge comes")) return;
    check(shell.openModel(player->practiceCopy(), "Open recent") && wait([&] { return settled() && player->challengeProgress().done == 1; }, 20000), "a fresh model counts first");
    send("r");
    send("g 2");
    check(player->challengeProgress().done == 2 && player->challengeProgress().iterations == 2, "iterations add up");
    Verify::captureWindow(&shell, out, "play-challenge");
    send("g 3");
    check(wait([&] { return player->session().state() == Tutorial::Session::State::Finished; }), "the tutorial is done");
    player->close();
}
