// D-297 Task 43: a blank and a repair are made in the tutorial maker on copies
// in the Editor, checked by the engine, and played: wrong first, then right.
#include "verify_learnforms.h"

#include "engine.h"
#include "ide/editorworkspace.h"
#include "ide/feeditor.h"
#include "learn/maker.h"
#include "learn/makerstep.h"
#include "shell.h"
#include "tutorial/card.h"
#include "tutorial/exerciseview.h"
#include "tutorial/player.h"
#include "verifycapture.h"

#include <Qsci/qsciscintillabase.h>

#include <QAbstractButton>
#include <QAction>
#include <QComboBox>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QtTest/QTest>

void verifyLearnExercise(Shell &shell, Engine &engine, const QDir &out, const std::function<bool(bool, const QString &)> &check)
{
    const auto wait = [](auto done, int limit = 5000) {
        QElapsedTimer clock;
        clock.start();
        while (!done() && clock.elapsed() < limit) QTest::qWait(20);
        return bool(done());
    };
    const auto before = engine.stateValues.value("state_revision").toString();
    auto maker = shell.maker();
    maker->make();
    auto &draft = maker->draft();
    draft.setLessonField("title", "Mend me");
    maker->showTab("steps");
    maker->findChild<QAction *>("makerAdd_blank")->trigger();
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
        if (auto w = find(name, n)) { w->setFocus(); QTest::keyClicks(w, text); }
    };
    const auto label = [&](const QString &name) { auto l = maker->form()->findChild<QLabel *>(name); return l && l->isVisible() ? l->text() : QString(); };
    const auto choose = [&](const QString &name, int i) {
        auto box = qobject_cast<QComboBox *>(find(name));
        if (!box || !check(i >= 0 && i < box->count(), name + " has the choice")) return;
        box->setCurrentIndex(i);
        emit box->activated(i);
        QTest::qWait(40);
    };
    const auto exercise = [&] { return draft.step(maker->step()).value("exercise").toObject(); };
    const auto text = [](const QJsonValue &v) { return QString::fromUtf8(QJsonDocument(QJsonObject{{"is", v}}).toJson(QJsonDocument::Compact)); };
    const auto editor = [&]() -> Ide::FeEditor * { return shell.editorWorkspace ? shell.editorWorkspace->currentEditor() : nullptr; };
    const auto select = [&](const QByteArray &around, const QByteArray &part) {
        const auto at = editor()->text().toUtf8().indexOf(around);
        const auto begin = at + around.indexOf(part);
        check(at >= 0, "the copy has \"" + around.trimmed() + "\"");
        editor()->SendScintilla(QsciScintillaBase::SCI_SETSEL, (unsigned long)begin, long(begin + part.size()));
    };
    const auto replace = [&](const QByteArray &with) { editor()->SendScintilla(QsciScintillaBase::SCI_REPLACESEL, uintptr_t(0), with.constData()); QTest::qWait(20); };
    const auto result = [&] {
        wait([&] { return find("makerExerciseCheck")->isEnabled(); }, 20000);
        return label("makerExerciseResult");
    };

    // ---- A blank

    type("makerStepTitle", "Fill it in");
    type("makerStepText", "Give the cube its volume.");
    check(label("makerExerciseState") == "No datafile yet." && !find("makerExerciseOpen")->isEnabled(), "without a file there is nothing to open");
    maker->chooseFile = [] { return QFileInfo("fe/cube.fe").absoluteFilePath(); };
    maker->findChild<QPushButton *>("makerPracticeChoose")->click();
    QTest::qWait(40);
    check(label("makerExerciseState").startsWith("From cube.fe."), "the practice file is offered: " + label("makerExerciseState"));
    click("makerExerciseOpen");
    if (!check(shell.workspace() == Shell::Workspace::Editor && editor() && maker->isVisible(), "a copy opens in the Editor beside the maker")) return;
    const int steps = draft.undoStack()->count();
    click("makerBlank");
    check(label("makerExerciseResult").startsWith("Select the text") && draft.undoStack()->count() == steps, "without a selection nothing changes");
    select("volume 1", "1");
    click("makerBlank");
    auto blanks = exercise().value("blanks").toArray();
    check(blanks == QJsonArray{QJsonObject{{"id", "blank1"}, {"label", "Blank 1"}, {"solution", "1"},
              {"check", QJsonObject{{"type", "integer"}, {"accept", QJsonArray{"1"}}, {"case", "insensitive"}}}}}
              && exercise().value("document") == "cube-blanks.fe" && draft.files().value("cube-blanks.fe").contains("volume {{blank:blank1}}")
              && draft.files().value("cube.fe").contains("volume 1"),
          "the selected text is a blank, in a file of its own: " + text(exercise()));
    check(draft.step(maker->step()).value("target") == "blank:blank1", "the card points at the first blank");
    check(editor()->text().contains("volume 1") && shell.focusWidget() == find("makerBlankAnswer"), "the copy keeps its text, and the answer is next");
    select("volume 1", "volume 1");
    click("makerBlank");
    check(label("makerExerciseResult").contains("touches another blank") && exercise().value("blanks").toArray() == blanks, "a blank over a blank is refused");
    select("volume 1", "volume");
    click("makerBlank");
    check(exercise().value("blanks").toArray().size() == 2 && draft.files().value("cube-blanks.fe").contains("{{blank:blank2}} {{blank:blank1}}"), "a second blank stands before the first");
    draft.undoStack()->undo();
    QTest::qWait(40);
    check(exercise().value("blanks").toArray() == blanks && label("makerExerciseState").startsWith("The blanks are in"), "Undo takes it back, also in the Editor: " + label("makerExerciseState"));
    draft.undoStack()->redo();
    QTest::qWait(40);

    // Text typed in the copy counts once it is kept.
    select("volume 1", "1");
    replace("1.0");
    check(wait([&] { return label("makerExerciseState").contains("not kept"); }, 2000), "an edit in the Editor is noticed");
    click("makerExerciseCheck");
    check(label("makerExerciseResult").contains("Keep the edits"), "it has to be kept before a check");
    click("makerExerciseKeep");
    blanks = exercise().value("blanks").toArray();
    check(blanks[0].toObject().value("solution") == "1.0" && blanks[0].toObject().value("check").toObject().value("accept").toArray() == QJsonArray{"1.0"}
              && draft.files().value("cube-blanks.fe").contains("{{blank:blank2}} {{blank:blank1}}"), "the answer follows what was typed in the blank: " + text(blanks));

    // The engine judges the first.
    choose("makerBlankJudge", 1);
    auto values = qobject_cast<QComboBox *>(find("makerReadValue"));
    check(wait([&] { return values->count() > 3; }, 20000), "the values come from the file");
    choose("makerReadValue", values->findData("bodies[1].target_volume"));
    auto read = exercise().value("engine").toArray().at(0).toObject();
    check(read.value("blank") == "blank1" && read.value("equals") == 1.0 && read.value("tolerance").toDouble() > 0 && read.value("tolerance").toDouble() < 1e-5,
          "the right value and a tolerance are filled in: " + text(read));
    type("makerReadWrong", "The engine reads {value}.");
    type("makerExerciseExplanation", "The body holds that volume.");
    type("makerStepHint", "Look at the last line.");
    click("makerExerciseCheck");
    QString said = result();
    check(said.startsWith("Your answers pass. With the blanks empty the engine"), "the solved file passes and the empty one does not: " + said);
    draft.setField(maker->step(), "exercise.engine[0].equals", 2);
    QTest::qWait(40);
    check(label("makerExerciseResult").isEmpty(), "a change takes the old result away");
    click("makerExerciseCheck");
    said = result();
    check(said.startsWith("Your answers do not pass.") && said.contains("The engine reads 1"), "a wrong value is found: " + said);
    draft.undoStack()->undo();
    maker->form()->focusField("exercise.engine[0].tolerance");
    check(shell.focusWidget() == find("makerReadTolerance"), "a problem in Check leads to its field");
    lookAtForm(shell, out, check, "blank", "exercise.document");

    // ---- A repair

    maker->findChild<QAction *>("makerAdd_repair")->trigger();
    type("makerStepTitle", "Mend it");
    type("makerStepText", "The file does not load. Find out why.");
    check(!shell.editorWorkspace->currentEditor() || label("makerExerciseState").startsWith("From cube.fe."), "a repair starts from the practice file");
    click("makerExerciseOpen");
    check(editor() && editor()->text().contains("volume 1") && !editor()->text().contains("volume 1.0"), "it has a copy of its own");
    select("12  4 8", "8");
    replace("9");
    const QString path = maker->desk.copies.value(draft.stepId(maker->step()));
    check(wait([&] { return maker->desk.problems(path).join(' ').contains("9"); }, 20000), "Problems lists the fault: " + maker->desk.problems(path).join(" / "));
    wait([&] { return find("makerExerciseKeep")->isEnabled(); }, 2000);
    click("makerExerciseKeep");
    auto repair = exercise().value("repair").toObject();
    check(exercise().value("document") == "cube-fault.fe" && repair.value("solved") == "cube.fe" && draft.files().value("cube-fault.fe").contains("12  4 9")
              && !repair.value("problem").toString().isEmpty(), "the faulty file and the error are kept: " + text(exercise()));
    auto shown = qobject_cast<QComboBox *>(find("makerRepairProblem"));
    check(shown && maker->desk.problems(path).contains(shown->currentText()), "the error is the one Problems shows: " + (shown ? shown->currentText() : QString()));
    click("makerExerciseCheck");
    said = result();
    check(said.startsWith("The repaired file passes. With the fault the engine stops:"), "only the repaired file passes: " + said);
    type("makerExerciseExplanation", "Edge 12 ends at vertex 8.");
    lookAtForm(shell, out, check, "repair", "exercise.document");

    // Back at the first step its copy is taken up again.
    maker->selectStep(0);
    QTest::qWait(40);
    check(label("makerExerciseState") == "The blanks are in cube-blanks.fe." && !find("makerExerciseKeep")->isEnabled(), "the first step still has its copy");
    QStringList faults;
    for (const auto &d : draft.check()) faults << d.text();
    check(faults.isEmpty(), "neither step has a problem: " + faults.join("; "));
    check(engine.stateValues.value("state_revision").toString() == before, "the live model was not touched");
    check(shell.editorWorkspace->unsavedNames().isEmpty(), "what was kept is saved in the copies: " + shell.editorWorkspace->unsavedNames().join(", "));

    // ---- Play them

    check(maker->save(), "it is saved");
    maker->close();
    auto player = shell.tutorial;
    QString problem;
    if (!check(shell.openTutorial(player->practiceRoot + "/library/mend-me/lesson.json", &problem), "it can be played " + problem)) return;
    const auto press = [&] {
        QTest::qWait(80);
        auto b = player->card()->primaryButton();
        if (check(b && b->isVisible() && b->isEnabled(), "the card's main button can be pressed: " + (b ? b->text() : QString()))) QTest::mouseClick(b, Qt::LeftButton);
        QTest::qWait(80);
        wait([&] { return !player->checkRunning(); }, 20000);
        QTest::qWait(60);
    };
    press();
    if (!check(wait([&] { return player->session().current() == 0 && player->exercise() && player->exercise()->alive(); }, 20000), "Start opens the file with its blanks")) return;
    check(!player->exercise()->text().contains("volume 1"), "the answers are not in it");
    const auto answer = [&](int blank, const QByteArray &t) {
        player->exercise()->select(blank);
        player->exercise()->editor()->SendScintilla(QsciScintillaBase::SCI_REPLACESEL, uintptr_t(0), t.constData());
        QTest::qWait(40);
    };
    answer(0, "2");
    answer(1, "Volume");
    check(player->checkAnswer() && wait([&] { return !player->checkRunning(); }, 20000), "the answers are checked");
    QTest::qWait(80);
    check(!player->exercisePassed() && player->checkResult().contains("The engine reads 2"), "a wrong volume says why not: " + player->checkResult());
    Verify::captureWindow(&shell, out, "play-blank");
    answer(0, "3/3");
    press();
    check(player->exercisePassed() && player->checkResult().contains("The body holds that volume."), "another way to write it is right: " + player->checkResult());
    press();

    if (!check(wait([&] { return player->session().current() == 1 && player->exercise() && player->exercise()->alive(); }, 20000), "the repair comes")) return;
    check(player->exercise()->text().contains("12  4 9"), "its file has the fault");
    const QString copy = player->exerciseDocument();
    wait([&] { return !maker->desk.problems(copy).isEmpty(); }, 20000);
    check(player->showProblem(), "Show the problem finds the error");
    check(player->checkAnswer() && wait([&] { return !player->checkRunning(); }, 20000) && !player->exercisePassed(), "the faulty file does not pass");
    Verify::captureWindow(&shell, out, "play-repair");
    const auto at = player->exercise()->text().indexOf("12  4 9") + 6;
    auto e = player->exercise()->editor();
    e->SendScintilla(QsciScintillaBase::SCI_SETSEL, (unsigned long)at, long(at + 1));
    e->SendScintilla(QsciScintillaBase::SCI_REPLACESEL, uintptr_t(0), "8");
    QTest::qWait(60);   // an edit is noticed in the next turn, and stops a check
    check(player->checkAnswer() && wait([&] { return !player->checkRunning(); }, 20000), "the repair is checked");
    QTest::qWait(80);
    check(player->exercisePassed() && player->checkResult().contains("Edge 12 ends at vertex 8."), "the repaired file passes: " + player->checkResult());
    press();
    check(wait([&] { return player->session().state() == Tutorial::Session::State::Finished; }), "the tutorial is done");
    player->close();
}
