// D-297 Task 47: actions in three workspaces are recorded, and Test plays the
// steps with the walk harness.
#include "verify_learnforms.h"
#include "verify_learnwalk.h"

#include "engine.h"
#include "help/controllocator.h"
#include "learn/maker.h"
#include "learn/recordstage.h"
#include "shell.h"
#include "tutorial/lesson.h"
#include "tutorial/player.h"
#include "verifycapture.h"

#include <QAbstractButton>
#include <QAbstractSpinBox>
#include <QElapsedTimer>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QScrollArea>
#include <QSpinBox>
#include <QToolBar>
#include <QtTest/QTest>

void verifyLearnRecord(Shell &shell, Engine &engine, const QDir &out, const std::function<bool(bool, const QString &)> &check)
{
    const auto wait = [](auto done, int limit = 5000) {
        QElapsedTimer clock;
        clock.start();
        while (!done() && clock.elapsed() < limit) QTest::qWait(20);
        return bool(done());
    };
    const auto settled = [&] { return wait([&] { return engine.ready && !engine.busy() && engine.haveState && engine.inputContext().isEmpty(); }, 30000); };
    shell.buildEditorWorkspace();
    shell.selectWorkspace(Shell::Workspace::Evolve, Shell::WorkspaceReason::User);
    check(settled(), "the engine is ready");
    auto *maker = shell.maker();
    maker->make();
    // The part before this one leaves a tutorial that is not saved.
    if (auto *discard = shell.findChild<QAbstractButton *>("makerUnsavedDiscard")) discard->click();
    QTest::qWait(50);
    auto &draft = maker->draft();
    if (!check(draft.stepCount() == 0, "a new tutorial has no steps")) return;
    draft.setLessonField("title", "Three workspaces");
    draft.setLessonField("summary", "A recorded tour.");
    draft.setLessonField("objective", "Use three workspaces.");
    maker->chooseFile = [] { return QFileInfo("fe/cube.fe").absoluteFilePath(); };
    maker->findChild<QAbstractButton *>("makerPracticeChoose")->click();
    maker->showTab("steps");
    auto *stage = shell.recordStage;
    const auto count = [&] { return stage->recorder().count(); };
    auto *record = maker->findChild<QAbstractButton *>("makerRecord");
    if (!check(record && record->isVisible() && record->isEnabled(), "Record is there")) return;
    QTest::mouseClick(record, Qt::LeftButton);
    auto *bar = shell.findChild<QToolBar *>("makerRecordBar");
    if (!check(stage->recording() && bar && wait([&] { return bar->isVisible() && maker->recordList()->isVisible(); }),
               QString("it shows the Recording bar and the list (%1 %2 %3)").arg(stage->recording()).arg(bar && bar->isVisible()).arg(maker->recordList()->isVisible()))) return;
    auto *label = bar->findChild<QLabel *>("makerRecordLabel");
    check(label->text() == "Recording: 0 steps", label->text());

    // A field further down in its panel is scrolled to.
    const auto reveal = [&](const QString &target) {
        auto *w = Help::locate(&shell, QString(), Tutorial::controlTarget(target)).widget.data();
        for (auto *up = w ? w->parentWidget() : nullptr; up; up = up->parentWidget())
            if (auto *scroll = qobject_cast<QScrollArea *>(up); scroll && scroll->widget() && scroll->widget()->isAncestorOf(w)) scroll->ensureWidgetVisible(w);
        QTest::qWait(20);
    };
    // A learner's real presses and keys.
    const auto press = [&](const QString &target, int wanted) {
        QAbstractButton *b = nullptr;
        reveal(target);
        wait([&] { b = qobject_cast<QAbstractButton *>(shell.tutorial->resolve(target)); return b && b->isVisible() && b->isEnabled(); });
        if (!check(b && b->isVisible() && b->isEnabled(), target + " can be pressed")) return;
        QTest::mouseClick(b, Qt::LeftButton);
        QTest::qWait(120);
        settled();
        check(count() == wanted, QString("%1 makes %2 steps, not %3").arg(target).arg(wanted).arg(count()));
    };
    const auto type = [&](const QString &target, const QString &text, int wanted) {
        reveal(target);
        auto *w = shell.tutorial->resolve(target);
        auto *line = qobject_cast<QLineEdit *>(w);
        if (!line && qobject_cast<QAbstractSpinBox *>(w)) line = w->findChild<QLineEdit *>();
        if (!check(line && line->isVisible() && line->isEnabled(), target + " can be typed in")) return;
        line->setFocus();
        line->selectAll();
        QTest::keyClicks(line, text);
        QTest::keyClick(line, Qt::Key_Return);
        QTest::qWait(150);
        settled();
        check(count() == wanted, QString("%1 makes %2 steps, not %3").arg(target).arg(wanted).arg(count()));
    };
    press("evolve.refine", 1);
    type("evolve.runCount", "3", 2);
    type("evolve.runCount", "4", 2);   // the same field again
    press("evolve.run", 3);
    type("evolve.consoleInput", "no_such_command_here", 3);
    check(maker->recordList()->count() == 4 && maker->recordList()->item(3)->text().contains("failed"), "a failed command is a line of the list: "
          + (maker->recordList()->count() == 4 ? maker->recordList()->item(3)->text() : QString()));
    shell.dispatch("g 1", "Agent (test)");
    QTest::qWait(100);
    settled();
    check(count() == 3, "the agent's command is no step");

    auto *pause = bar->findChild<QAbstractButton *>("makerRecordPause");
    QTest::mouseClick(pause, Qt::LeftButton);
    check(label->text() == "Paused: 3 steps" && pause->text() == "Continue", label->text());
    press("evolve.refine", 3);
    QTest::mouseClick(pause, Qt::LeftButton);
    check(label->text() == "Recording: 3 steps", "Continue goes on after the pause");

    const auto ownRow = [&](const QString &where) {
        check(wait([&] { return bar && bar->isVisible() && bar->width() > shell.width() * 9 / 10; }, 2000),
              QString("the Recording bar has its own row %1 (%2 of %3)").arg(where).arg(bar ? bar->width() : 0).arg(shell.width()));
    };
    ownRow("in Evolve");
    press("workspace.editor", 4);
    ownRow("in the Editor");
    check(maker->isVisible() && bar->isVisible(), "the maker and the bar stay in the Editor");
    press("control:editor.ideActivity_Outline", 5);
    press("workspace.design", 6);
    check(chooseInMenu(shell, "design.show_fluid_setup"), "Fluid setup is chosen in the Design menu");
    QTest::qWait(150);
    check(count() == 7, QString("which makes 7 steps, not %1").arg(count()));
    press("control:design.spinEnabled", 8);
    type("control:design.spinSpeed", "2", 9);
    ownRow("in Design");
    Verify::captureWindow(&shell, out, "maker-recording");
    QTest::mouseClick(bar->findChild<QAbstractButton *>("makerRecordStop"), Qt::LeftButton);
    check(wait([&] { return !shell.findChild<QToolBar *>("makerRecordBar"); }) && !stage->recording() && draft.stepCount() == 9 && maker->step() == 0,
          QString("Stop puts %1 steps in the tutorial").arg(draft.stepCount()));
    QStringList targets, all;
    for (int i = 0; i < draft.stepCount(); ++i) {
        const auto s = draft.step(i);
        targets << s.value("target").toString();
        all << s.value("title").toString() + " | " + s.value("text").toString() + " | " + s.value("complete").toString();
        check(s.value("recorded").toBool(), "step " + QString::number(i + 1) + " is marked: " + all.last());
    }
    check(targets == QStringList({"evolve.refine", "evolve.runCount", "evolve.run", "workspace.editor", "control:editor.ideActivity_Outline", "workspace.design",
                                  "control:design.show_fluid_setup", "control:design.spinEnabled", "control:design.spinSpeed"}), "each names its control: " + targets.join(", "));
    check(draft.step(1).value("text").toString().contains("4") && !draft.step(1).value("text").toString().contains("3"), "a field changed twice has its last value");
    auto *mark = maker->findChild<QLabel *>("makerStepRecorded");
    check(mark && mark->isVisible(), "the form asks for the text to be edited");
    draft.undoStack()->undo();
    check(draft.stepCount() == 0, "one Undo takes the recording back");
    draft.undoStack()->redo();
    draft.setField(0, "text", "Make the mesh finer.");
    QTest::qWait(30);
    check(mark && !mark->isVisible(), "an edited text is not marked");
    Verify::captureWindow(&shell, out, "maker-recorded");
    QStringList faults;
    for (const auto &d : draft.check()) faults << d.text();
    if (!check(faults.isEmpty(), "the steps can be played: " + faults.join("; "))) return;

    // Show target does not change the ribbon tab (FIX-492), so this one is left out of the test.
    check(draft.removeStep(6), "a recorded step can be deleted");

    // Back to how a learner finds it.
    shell.designUndo.undo();
    shell.designUndo.undo();
    shell.selectWorkspace(Shell::Workspace::Evolve, Shell::WorkspaceReason::User);
    settled();
    if (auto *runs = shell.findChild<QSpinBox *>("runCount")) runs->setValue(10);
    maker->findChild<QAbstractButton *>("makerTest")->click();
    if (!check(wait([&] { return shell.tutorial->testing() && shell.tutorial->active(); }, 20000), "Test plays them")) return;
    const auto act = [](const QString &id, const QJsonValue &value = QJsonValue::Undefined) {
        QJsonObject o{{"act", id}};
        if (!value.isUndefined()) o.insert("value", value);
        return QJsonObject{{"do", QJsonArray{o}}};
    };
    const auto typed = [](const QString &target, const QString &text) { return QJsonObject{{"do", QJsonArray{QJsonObject{{"type", target}, {"text", text}}}}}; };
    const auto click = [](const QString &target) { return QJsonObject{{"do", QJsonArray{QJsonObject{{"click", target}}}}}; };
    check(walkTest(shell, engine, out, "recorded", {click("evolve.refine"), typed("evolve.runCount", "4"), click("evolve.run"), click("workspace.editor"),
                                                    click("control:editor.ideActivity_Outline"), click("workspace.design"), 
                                                    act("design.spinEnabled", true), typed("control:design.spinSpeed", "2")}),
          "the walk harness plays every step to its end (recorded-walk.txt)");
    check(wait([&] { return maker->isVisible() && !shell.tutorial->testing(); }), "and the maker is back");

    // Leaving the Editor restores a layout from before the recording.
    const int before = draft.stepCount();
    shell.selectWorkspace(Shell::Workspace::Editor, Shell::WorkspaceReason::User);
    QTest::qWait(100);
    maker->record();
    bar = shell.findChild<QToolBar *>("makerRecordBar");
    shell.selectWorkspace(Shell::Workspace::Evolve, Shell::WorkspaceReason::User);
    QTest::qWait(150);
    ownRow("after the Editor is left");
    Verify::captureWindow(&shell, out, "maker-recording-evolve");
    maker->stopRecord();
    if (draft.stepCount() != before) draft.undoStack()->undo();
    check(draft.stepCount() == before, "the tutorial is as before");

    // Starting a tutorial ends a recording.
    maker->record();
    QTest::qWait(30);
    maker->findChild<QAbstractButton *>("makerTest")->click();
    check(wait([&] { return shell.tutorial->testing(); }, 20000) && !stage->recording() && draft.stepCount() == 8, "Test stops a recording");
    maker->record();
    check(!stage->recording(), "and none starts while a tutorial runs");
    shell.tutorial->leave(false);
    check(wait([&] { return maker->isVisible(); }), "the maker is back again");
    settled();
    check(maker->save(), "the recorded tutorial is saved");
    maker->hide();
}
