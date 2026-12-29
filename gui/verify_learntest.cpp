// D-297 Task 45: the selected step's card on the app, typed in place; the
// draft tested from the start and from a step; and back in the maker.
#include "verify_learnforms.h"

#include "engine.h"
#include "learn/learnwindow.h"
#include "learn/maker.h"
#include "learn/progress.h"
#include "shell.h"
#include "tutorial/card.h"
#include "tutorial/player.h"
#include "verifycapture.h"

#include <QAbstractButton>
#include <QElapsedTimer>
#include <QFileInfo>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QToolBar>
#include <QtTest/QTest>

void verifyLearnTest(Shell &shell, Engine &engine, const QDir &out, const std::function<bool(bool, const QString &)> &check)
{
    const auto wait = [](auto done, int limit = 5000) {
        QElapsedTimer clock;
        clock.start();
        while (!done() && clock.elapsed() < limit) QTest::qWait(20);
        return bool(done());
    };
    auto player = shell.tutorial;
    check(wait([&] { return engine.haveState && !engine.busy(); }, 20000), "the engine is ready");
    auto maker = shell.maker();
    maker->make();
    auto &draft = maker->draft();
    draft.setLessonField("title", "Three looks");
    draft.setLessonField("summary", "Look three times.");
    draft.setLessonField("objective", "See the window.");
    maker->chooseFile = [] { return QFileInfo("fe/cube.fe").absoluteFilePath(); };
    maker->findChild<QAbstractButton *>("makerPracticeChoose")->click();
    for (const QString &word : {"First", "Second", "Third", "Fourth"}) {
        const int step = draft.addStep("read");
        draft.setField(step, "title", word + " look");
        draft.setField(step, "text", word + " text.");
        draft.setField(step, "workspace", "Evolve");
        draft.setField(step, "target", "evolve.viewport");
    }
    maker->showTab("steps");
    maker->selectStep(1);

    auto card = [&] { return static_cast<Tutorial::Card *>(shell.findChild<QFrame *>("makerCard")); };
    if (!check(wait([&] { return card() && card()->isVisible(); }), "the selected step's card is on the app")) return;
    auto *title = card()->titleEdit();
    auto *text = card()->textEdit();
    const QRect dock(maker->mapTo(&shell, QPoint(0, 0)), maker->size());
    check(title->text() == "Second look" && text->toPlainText() == "Second text." && !card()->geometry().intersects(dock),
          "it shows that step, clear of the maker");
    const QRect target = player->targetRect("evolve.viewport");
    check(!target.isNull() && shell.findChild<QWidget *>("makerOverlay")->isVisible(), "and its control is ringed");
    title->setFocus();
    title->selectAll();
    QTest::keyClicks(title, "Look left");
    check(draft.step(1).value("title").toString() == "Look left" && maker->unsaved(), "a title typed on the card is the step's title");
    text->setFocus();
    text->selectAll();
    QTest::keyClicks(text, "Look to the left.");
    check(draft.step(1).value("text").toString() == "Look to the left.", "and so is its text");
    QTest::keyClick(text, Qt::Key_Z, Qt::ControlModifier);
    check(wait([&] { return text->toPlainText() == "Second text."; }) && draft.step(1).value("text").toString() == "Second text.",
          "Ctrl+Z on the card takes the typing back, as one change");
    QTest::keyClick(text, Qt::Key_Y, Qt::ControlModifier);
    check(wait([&] { return text->toPlainText() == "Look to the left."; }), "Ctrl+Y brings it back");
    QTest::qWait(200);
    Verify::captureWindow(&shell, out, "maker-card");

    const auto record = [&] { return Learn::progress().record("maker-test"); };
    auto button = [&](const QString &name) { return maker->findChild<QAbstractButton *>(name); };
    auto next = [&] { return shell.findChild<QAbstractButton *>("tutorialCardPrimary"); };
    auto playerCard = [&] { return static_cast<Tutorial::Card *>(shell.findChild<QFrame *>("tutorialCard")); };
    auto bar = [&] { return shell.findChild<QToolBar *>("makerTestBar"); };
    const auto revision = maker->revision();
    button("makerTest")->click();
    if (!check(wait([&] { return player->testing() && player->active(); }, 20000), "Test plays the draft")) return;
    QTest::qWait(400);
    check(!maker->isVisible() && !card()->isVisible() && bar() && bar()->isVisible() && player->session().current() == 0
              && playerCard()->titleLabel()->text() == "First look" && !playerCard()->stepLabel()->text().contains("PREVIEW"),
          "from the start, as a learner sees it, with a Testing bar");
    check(wait([&] { return !engine.busy(); }, 20000) && player->practiceCopy().contains("/testing/"), "with a practice copy of its own: " + player->practiceCopy());
    Verify::captureWindow(&shell, out, "maker-testing");
    auto *stop = bar()->findChild<QAbstractButton *>("makerTestStop");
    check(shell.childAt(stop->mapTo(&shell, stop->rect().center())) == stop, "Stop is above the dimmed window");
    for (int i = 0; i < 2; ++i) {
        wait([&] { return next()->isEnabled(); });
        next()->click();
        QTest::qWait(150);
    }
    check(player->session().current() == 2 && playerCard()->titleLabel()->text() == "Third look", "two steps on");
    bar()->findChild<QAbstractButton *>("makerTestStop")->click();
    check(wait([&] { return maker->isVisible() && !bar(); }) && !player->testing() && !player->active() && maker->step() == 2,
          "Stop returns to the maker, at step 3");
    check(record().isEmpty() && maker->revision() == revision, "no progress is recorded and the draft is as it was");
    check(wait([&] { return card()->isVisible() && title->text() == "Third look"; }), "the card shows step 3 again");

    button("makerTestHere")->click();
    check(wait([&] { return player->testing() && player->session().current() == 2; }, 20000), "Test from here starts at the selected step");
    wait([&] { return next()->isEnabled(); });
    next()->click();
    QTest::qWait(150);
    wait([&] { return next()->isEnabled(); });
    next()->click();
    QTest::qWait(200);
    check(player->session().state() == Tutorial::Session::State::Finished && record().isEmpty(), "it can be finished, and nothing is recorded");
    player->leave(true);   // Back to Learn, from the card
    check(wait([&] { return maker->isVisible() && maker->step() == 3; }) && !bar() && !(shell.learnWindow && shell.learnWindow->isVisible()),
          "leaving returns to the maker, at the last step");

    // A step that cannot be loaded stops Test with the reason.
    draft.setField(0, "text", "");
    button("makerTest")->click();
    QTest::qWait(100);
    auto message = maker->findChild<QLabel *>("makerMessage");
    check(!player->testing() && !player->cardOpen() && maker->isVisible() && message->text().startsWith("It cannot be tested yet"),
          "an unfinished tutorial says why: " + message->text());

    // FIX-490: a closed maker stays closed across workspaces.
    maker->hide();
    shell.selectWorkspace(Shell::Workspace::Design, Shell::WorkspaceReason::User);
    shell.selectWorkspace(Shell::Workspace::Evolve, Shell::WorkspaceReason::User);
    QTest::qWait(100);
    check(!maker->isVisible() && !card()->isVisible(), "the closed maker and its card stay closed");
}
