// Guided tutorials, milestone 3 (planning/gui/tutorial-preview/tutorial-system-plan.md):
// an Editor-only exercise in the real window, checked by a real disposable engine.
//
//   1. Start opens a learner-owned practice copy in the real Editor with no
//      template markers; the blanks are decorated, the first is selected and
//      tagged, and the live session is not touched.
//   2. Check answer reports empty slots first and selects the earliest; a
//      wrong integer gets its authored explanation; Editor Undo restores the
//      text and the blank follows; F8 and Shift+F8 move between blanks.
//   3. The engine stage loads the learner's text in a disposable engine: a
//      wrong volume is rejected with the engine's value, an alternative valid
//      answer (2/2) passes, and the session engine, model and History are
//      unchanged.
//   4. Editing a passed answer withdraws the pass; an edit or a pause during a
//      check stops it, so a late reply cannot complete the step.
//   5. Close and Resume reattach the same document and its blanks.
//   6. Deleting the line around a blank loses it; Restore opens a fresh copy
//      and the first document keeps its text. The fresh copy passes and the
//      lesson finishes. The bundled fixture is unchanged.
#include "engine.h"
#include "commandhistory.h"
#include "appsettings.h"
#include "shell.h"
#include "tutorial/exerciseview.h"
#include "tutorial/lesson.h"
#include "tutorial/player.h"
#include "verify_workspacecommon.h"
#include "verifycapture.h"
#include "ide/editorworkspace.h"
#include "ide/feeditor.h"
#include <Qsci/qsciscintillabase.h>
#include <QApplication>
#include <QDir>
#include <QDockWidget>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QLabel>
#include <QListWidget>
#include <QPushButton>
#include <QSettings>
#include <QTextStream>
#include <QWindow>
#include <QtTest/QTest>

int verifyTutorialExercise(Shell &shell, Engine &engine, const QString &directory)
{
    QDir().mkpath(directory);
    const QDir out(QFileInfo(directory).absoluteFilePath());
    QFile checks(out.filePath("checks.txt"));
    if (!checks.open(QIODevice::WriteOnly | QIODevice::Text)) return 2;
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
        while (!condition() && t.elapsed() < limit) QTest::qWait(20);
        return condition();
    };
    auto settled = [&] { return engine.ready && !engine.busy() && engine.inputContext().isEmpty() && engine.haveState; };
    auto *player = shell.tutorial;
    auto button = [&](const char *name) { return shell.findChild<QPushButton *>(name); };
    auto click = [&](const char *name) {
        auto *b = button(name);
        if (!b || !b->isVisible() || !b->isEnabled()) return false;
        QTest::mouseClick(b, Qt::LeftButton);
        QTest::qWait(60);
        return true;
    };
    // Clicks Check without spinning the event loop, so a disposable engine
    // that answers quickly cannot finish before checkRunning() is read.
    auto clickNow = [&](const char *name) {
        auto *b = button(name);
        if (!b || !b->isVisible() || !b->isEnabled()) return false;
        QTest::mouseClick(b, Qt::LeftButton);
        return true;
    };
    auto visible = [&](const char *name) { auto *b = button(name); return b && b->isVisible(); };
    auto label = [&](const char *name) { auto *l = shell.findChild<QLabel *>(name); return l && l->isVisible() ? l->text() : QString(); };
    using SB = QsciScintillaBase;

    check(wait(settled), "real engine ready with the start model");
    shell.resize(1600, 960);
    shell.activateWindow();
    QTest::qWait(400);
    check(shell.isVisible() && shell.windowHandle() && shell.windowHandle()->isExposed(), "real Qt window exposed");
    shell.buildEditorWorkspace();   // to install the route's answer to Editor questions
    check(player && shell.editorWorkspace, "the shell has a tutorial player and the Editor");
    if (!player || !shell.editorWorkspace) { log << "RESULT FAIL\n"; return 1; }
    player->practiceRoot = out.filePath("practice");
    // This route drives the Lesson panel's buttons; the coach card (D-251, the
    // default) has its own route, --verify-tutorial-coach.
    const Tutorial::PresentationScope presentation("panel");
    QDir(player->practiceRoot).removeRecursively();
    shell.editorWorkspace->askYesNo = [](const QString &) { return true; };
    appSettings().remove("tutorials/progress");
    const QString fixture = QDir::current().absoluteFilePath("gui/tutorials/fixtures/cube-exercise.fe");
    QByteArray fixtureBytes;
    {
        QFile f(fixture);
        check(f.open(QIODevice::ReadOnly) && (fixtureBytes = f.readAll()).contains("{{blank:dim}}"),
              "the source fixture template is readable: " + QDir::toNativeSeparators(fixture));
    }
    const QString liveModel = shell.loadedModelPath;
    const QString liveEnergy = engine.stateValues.value("total_energy").toString();
    const int history0 = int(shell.historyRecords.size());
    log << "live model " << QDir::toNativeSeparators(liveModel) << ", energy " << liveEnergy << '\n';

    // 1. Start.
    check(shell.openTutorial(":/tutorials/editor-first-datafile.json"), "the Editor lesson opens");
    check(label("tutorialIntro").contains("disposable") && button("tutorialStart")->text() == "Start",
          "the introduction says the check uses a disposable engine; Start opens no live model");
    check(click("tutorialStart") && player->session().state() == Tutorial::Session::State::Active,
          "Start enters the exercise step");
    QTest::qWait(400);
    auto *view = player->exercise();
    const QString doc1 = player->exerciseDocument();
    check(view && view->alive() && QFileInfo(doc1).absolutePath().startsWith(QFileInfo(player->practiceRoot).absoluteFilePath()),
          "a practice copy is attached in the learner's practice folder: " + QDir::toNativeSeparators(doc1));
    check(shell.workspace() == Shell::Workspace::Editor, "the lesson shows the Editor");
    auto *ed = view ? view->editor() : nullptr;
    const int docIndex = shell.editorWorkspace->indexOfPath(doc1);
    check(ed && docIndex >= 0 && shell.editorWorkspace->editorAt(docIndex) == ed && shell.editorWorkspace->currentEditor() == ed,
          "the copy is an ordinary, current Editor document");
    if (!ed) { log << "RESULT FAIL\n"; return 1; }
    const QString initialText = ed->text();
    check(!initialText.contains("{{") && initialText.contains("SPACE_DIMENSION \n") && initialText.contains("volume \n"),
          "the practice copy holds no template markers, only empty slots");
    check(!ed->isReadOnly(), "the practice copy is editable");
    auto selection = [&] { return qMakePair(qint64(ed->SendScintilla(SB::SCI_GETSELECTIONSTART)), qint64(ed->SendScintilla(SB::SCI_GETSELECTIONEND))); };
    auto at = [&](int i) { return qMakePair(view->ranges()[i].begin, view->ranges()[i].end); };
    check(selection() == at(0), "the first blank is selected");
    check(ed->findChild<QWidget *>("tutorialBlankLayer") && ed->findChild<QWidget *>("tutorialBlankLayer")->testAttribute(Qt::WA_TransparentForMouseEvents),
          "empty slots are drawn on a layer that takes no input");
    QTest::qWait(300);
    const QRect blankRect = player->targetRect("blank:dim");
    const QRect viewportRect(ed->viewport()->mapTo(&shell, QPoint(0, 0)), ed->viewport()->size());
    check(!blankRect.isNull() && viewportRect.contains(blankRect), "the blank target resolves to its text range inside the editor");
    auto *notes = shell.findChild<QListWidget *>("tutorialNotes");
    check(notes && notes->count() == 2 && notes->item(0)->text().startsWith("1. Embedding dimension"),
          "the dock lists the tags attached to both blanks");
    check(Verify::captureWindow(&shell, out, "exercise-start"), "captured the exercise with its blank tags");

    // 2. Local checks, Undo and blank movement.
    check(click("tutorialCheck") && label("tutorialCheckResult").contains("2 blanks are empty") && selection() == at(0),
          "Check answer reports the empty blanks and selects the earliest");
    check(ed->text() == initialText, "an empty check leaves the text as it was");
    ed->setFocus(Qt::OtherFocusReason);
    QTest::keyClicks(ed, "2");
    QTest::qWait(80);
    check(view->answer(0) == "2", "typing into the empty slot fills the blank");
    // Empty slots are reported before wrong answers (plan, exercise item 3).
    check(click("tutorialCheck") && label("tutorialCheckResult").contains("Body volume is empty") && selection() == at(1),
          "with a wrong dimension and an empty volume, the empty volume is reported and selected first");
    ed->setFocus(Qt::OtherFocusReason);
    QTest::keyClicks(ed, "0");
    QTest::qWait(80);
    check(view->answer(1) == "0", "the learner types a volume of 0");
    check(click("tutorialCheck") && label("tutorialCheckResult").contains("Try again") && label("tutorialCheckResult").contains("surface itself")
              && selection() == at(0) && !player->checkRunning(),
          "2 is rejected first, as the earliest wrong answer, with the authored explanation; no engine runs");
    check(!visible("tutorialContinue"), "no Continue before the exercise passes");
    check(view->answer(0) == "2" && view->answer(1) == "0", "the attempt is kept after a wrong answer");
    ed->setFocus(Qt::OtherFocusReason);
    QTest::keyClick(ed, Qt::Key_Z, Qt::ControlModifier);
    QTest::qWait(80);
    check(view->answer(1).isEmpty() && view->answer(0) == "2", "Editor Undo removes the volume; its blank follows");
    QTest::keyClick(ed, Qt::Key_Z, Qt::ControlModifier);
    QTest::qWait(80);
    check(ed->text() == initialText && view->answer(0).isEmpty() && view->ranges()[0].begin == view->ranges()[0].end,
          "Editor Undo restores the text and the blank follows");
    ed->SendScintilla(SB::SCI_SETSEL, (unsigned long)view->ranges()[0].begin, long(view->ranges()[0].begin));
    QTest::keyClicks(ed, "3");
    QTest::qWait(80);
    check(view->answer(0) == "3", "the learner types 3");
    ed->setFocus(Qt::OtherFocusReason);
    QTest::keyClick(ed, Qt::Key_F8);
    QTest::qWait(80);
    const bool f8 = selection() == at(1);
    check(f8, "F8 selects the next blank");
    QTest::keyClick(ed, Qt::Key_F8, Qt::ShiftModifier);
    QTest::qWait(80);
    check(selection() == at(0), "Shift+F8 goes back to the previous blank");
    check(click("tutorialNextBlank") && selection() == at(1), "Next blank in the dock does the same");
    check(click("tutorialCheck") && label("tutorialCheckResult").contains("Body volume is empty") && selection() == at(1),
          "with one blank left, Check answer names it and selects it");

    // 3. The engine stage.
    ed->setFocus(Qt::OtherFocusReason);
    QTest::keyClicks(ed, "2");
    QTest::qWait(80);
    check(view->answer(1) == "2", "the learner types a volume of 2");
    check(clickNow("tutorialCheck") && player->checkRunning() && label("tutorialCheckResult").contains("disposable engine"),
          "the volume check starts a disposable engine");
    check(wait([&] { return !player->checkRunning(); }, 70000), "the disposable check finishes");
    log << "engine check (volume 2): " << player->checkResult() << '\n';
    check(player->checkResult().contains("Try again") && player->checkResult().contains("target volume of 2") && selection() == at(1),
          "the engine's target volume of 2 is rejected and the blank is selected");
    view->select(1);
    QTest::keyClicks(ed, "2/2");
    QTest::qWait(80);
    check(view->answer(1) == "2/2", "the learner replaces it with the expression 2/2");
    check(click("tutorialCheck") && wait([&] { return !player->checkRunning(); }, 70000), "the second check finishes");
    log << "engine check (volume 2/2): " << player->checkResult() << '\n';
    check(player->exercisePassed() && player->checkResult().startsWith("Correct.") && visible("tutorialContinue"),
          "the alternative answer 2/2 passes on the engine's value and Continue appears");
    check(int(shell.historyRecords.size()) == history0 && shell.loadedModelPath == liveModel
              && engine.stateValues.value("total_energy").toString() == liveEnergy && settled(),
          "the session engine, its model, energy and History are untouched by the checks");

    // 4. An edit withdraws the pass; an edit or pause stops a running check.
    const auto volEnd = view->ranges()[1].end;
    ed->SendScintilla(SB::SCI_SETSEL, (unsigned long)volEnd, long(volEnd));
    QTest::keyClicks(ed, "0");
    QTest::qWait(80);
    check(view->answer(1) == "2/20" && !player->exercisePassed() && !visible("tutorialContinue")
              && label("tutorialCheckResult").contains("changed a checked answer"),
          "editing the passed answer withdraws the pass and Continue");
    check(clickNow("tutorialCheck") && player->checkRunning(), "a check starts");
    QTest::keyClick(ed, Qt::Key_Backspace);
    QTest::qWait(120);
    check(!player->checkRunning() && label("tutorialCheckResult").contains("stopped") && view->answer(1) == "2/2",
          "an edit during the check stops it");
    check(clickNow("tutorialCheck") && player->checkRunning(), "another check starts");
    check(click("tutorialPause") && !player->checkRunning(), "pausing stops the running check");
    QTest::qWait(1500);
    check(player->session().current() == 0 && !player->exercisePassed(), "no late reply completes the step while paused");
    check(click("tutorialPause") && click("tutorialCheck") && wait([&] { return !player->checkRunning(); }, 70000)
              && player->exercisePassed(),
          "after resuming, the check passes again");

    // 5. Close and resume reattach the same document.
    click("tutorialExit");
    check(!player->exercise() && shell.editorWorkspace->indexOfPath(doc1) >= 0 && ed->text().contains("volume 2/2"),
          "Exit removes the exercise decorations and leaves the learner's document open");
    check(shell.openTutorial(":/tutorials/editor-first-datafile.json") && click("tutorialResume"),
          "reopening the lesson offers Resume");
    QTest::qWait(300);
    view = player->exercise();
    check(view && view->editor() == ed && player->exerciseDocument() == doc1 && view->answer(0) == "3" && view->answer(1) == "2/2",
          "Resume reattaches the same document and both blanks");

    // 6. A lost blank and Restore.
    const long line = ed->SendScintilla(SB::SCI_LINEFROMPOSITION, (unsigned long)view->ranges()[0].begin);
    const long from = ed->SendScintilla(SB::SCI_POSITIONFROMLINE, (unsigned long)line);
    const long to = ed->SendScintilla(SB::SCI_POSITIONFROMLINE, (unsigned long)(line + 1));
    ed->SendScintilla(SB::SCI_SETSEL, (unsigned long)from, to);
    QTest::keyClick(ed, Qt::Key_Delete);
    QTest::qWait(120);
    const QString damaged = ed->text();
    check(view->ranges()[0].lost && !damaged.contains("SPACE_DIMENSION"), "deleting the SPACE_DIMENSION line loses its blank");
    check(visible("tutorialRestore"), "the dock offers to restore the exercise");
    check(click("tutorialCheck") && label("tutorialCheckResult").contains("Could not check") && label("tutorialCheckResult").contains("Restore"),
          "Check answer cannot check a lost blank and says so");
    check(click("tutorialRestore"), "Restore");
    QTest::qWait(300);
    view = player->exercise();
    const QString doc2 = player->exerciseDocument();
    check(view && doc2 != doc1 && QFileInfo(doc2).fileName() == "cube-exercise-2.fe" && view->editor() != ed
              && view->answer(0).isEmpty() && view->answer(1).isEmpty(),
          "a fresh copy opens as cube-exercise-2.fe with empty blanks");
    check(shell.editorWorkspace->indexOfPath(doc1) >= 0 && ed->text() == damaged && label("tutorialCheckResult").contains("keeps your text"),
          "the first document stays open with the learner's text");
    auto *ed2 = view ? view->editor() : nullptr;
    if (ed2) {
        ed2->setFocus(Qt::OtherFocusReason);
        view->select(0);
        QTest::keyClicks(ed2, "3");
        view->select(1);
        QTest::keyClicks(ed2, "1.0");
        QTest::qWait(80);
    }
    check(click("tutorialSolution") && label("tutorialHelp").contains("Embedding dimension: 3") && player->session().assisted(0),
          "Show solution reveals each blank's answer and marks the step assisted");
    check(click("tutorialCheck") && wait([&] { return !player->checkRunning(); }, 70000) && player->exercisePassed(),
          "the fresh copy passes with 3 and 1.0");
    log << "engine check (fresh copy): " << player->checkResult() << '\n';
    check(click("tutorialContinue") && player->session().current() == 1 && !player->exercise(),
          "Continue completes the exercise and leaves its decorations behind");
    QTest::qWait(300);
    check(!player->targetRect("editor.applyOpenEvolve").isNull(), "the Apply step outlines Apply and open Evolve");
    check(Verify::captureWindow(&shell, out, "exercise-apply"), "captured the Apply step");
    check(click("tutorialContinue") && player->session().state() == Tutorial::Session::State::Finished
              && label("tutorialIntro").contains("Fill in the blanks — with "),
          "the lesson finishes and the recap marks the assisted exercise (D-249 names the help)");
    click("tutorialContinue");
    {
        QFile f(fixture);
        check(f.open(QIODevice::ReadOnly) && f.readAll() == fixtureBytes, "the bundled fixture template is unchanged");
    }
    check(int(shell.historyRecords.size()) == history0 && shell.loadedModelPath == liveModel,
          "the lesson sent nothing to the session engine");
    log << (passed ? "RESULT PASS\n" : "RESULT FAIL\n");
    return passed ? 0 : 1;
}
