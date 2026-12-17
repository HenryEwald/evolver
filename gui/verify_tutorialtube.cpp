// Guided tutorials, milestone 4 (planning/gui/tutorial-preview/tutorial-system-plan.md):
// the cross-workspace tube lesson in the real window against the real engine.
//
//   1. Start opens a learner-owned copy of the elliptic tube design in Design
//      and loads nothing.
//   2. Feature pins: "Free surface" and "Wall" are pinned to visible points of
//      the End drop and the Tube, checked with the Design view's own pick.
//      They follow a window resize and withdraw when the feature is suppressed.
//   3. Detach from another design does not complete the step; Show target
//      opens the Study panel and Detach from the practice design does.
//   4. The exercise is built from the detached source: one blank after
//      space_dimension. 2 is rejected with its explanation; 3 passes in a
//      disposable engine.
//   5. Apply: another document, a failed load and an Apply interrupted by
//      Pause leave the step open. Only Apply of the checked practice copy
//      advances.
//   6. Step: a reply that arrives while paused completes nothing; the next
//      Step finishes the lesson. Its energy matches a fresh CLI run of the
//      same practice copy.
#include "engine.h"
#include "commandhistory.h"
#include "appsettings.h"
#include "shell.h"
#include "tutorial/exerciseview.h"
#include "tutorial/lesson.h"
#include "tutorial/player.h"
#include "verify_workspacecommon.h"
#include "verifycapture.h"
#include "fluid/gizmo.h"
#include "fluid/templates.h"
#include "ide/editorworkspace.h"
#include "ide/feeditor.h"
#include <Qsci/qsciscintillabase.h>
#include <QAbstractButton>
#include <QAction>
#include <QApplication>
#include <QDir>
#include <QDockWidget>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QLabel>
#include <QListWidget>
#include <QProcess>
#include <QRegularExpression>
#include <QPushButton>
#include <QSettings>
#include <QTextStream>
#include <QWindow>
#include <QtTest/QTest>
#include <cmath>

int verifyTutorialTube(Shell &shell, Engine &engine, const QString &directory)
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
    auto button = [&](const char *name) { return shell.findChild<QAbstractButton *>(name); };
    auto click = [&](const char *name) {
        auto *b = button(name);
        if (!b || !b->isVisible() || !b->isEnabled()) return false;
        QTest::mouseClick(b, Qt::LeftButton);
        QTest::qWait(60);
        return true;
    };
    auto label = [&](const char *name) { auto *l = shell.findChild<QLabel *>(name); return l && l->isVisible() ? l->text() : QString(); };
    auto current = [&] { return player->session().current(); };
    using SB = QsciScintillaBase;

    check(wait(settled), "real engine ready with the start model");
    shell.resize(1600, 960);
    QTest::qWait(400);
    check(shell.isVisible() && shell.windowHandle() && shell.windowHandle()->isExposed(), "real Qt window exposed");
    shell.buildEditorWorkspace();
    check(player && shell.editorWorkspace, "the shell has a tutorial player and the Editor");
    if (!player || !shell.editorWorkspace) { log << "RESULT FAIL\n"; return 1; }
    player->practiceRoot = out.filePath("practice");
    // This route drives the Lesson panel's buttons; the coach card (D-251, the
    // default) has its own route, --verify-tutorial-coach.
    const Tutorial::PresentationScope presentation("panel");
    QDir(player->practiceRoot).removeRecursively();
    auto *ws = shell.editorWorkspace;
    ws->askYesNo = [](const QString &) { return true; };   // save before Apply; discard on close
    shell.confirmDiscard = [](const QString &) { return true; };
    appSettings().remove("tutorials/progress");
    const QString fixture = QDir::current().absoluteFilePath("gui/tutorials/fixtures/elliptic-tube.fe");
    QByteArray fixtureBytes;
    {
        QFile f(fixture);
        check(f.open(QIODevice::ReadOnly) && (fixtureBytes = f.readAll()).contains("evolver-fluid-design"),
              "the bundled practice design is readable: " + QDir::toNativeSeparators(fixture));
    }
    const QString liveModel = shell.loadedModelPath;
    const auto generation0 = engine.stateGeneration;
    const int history0 = int(shell.historyRecords.size());
    log << "live model " << QDir::toNativeSeparators(liveModel) << ", generation " << generation0 << '\n';

    // 1. Start.
    QString why;
    check(shell.openTutorial(":/tutorials/tube-first-step.json", &why), "the tube lesson opens and validates " + why);
    check(button("tutorialStart") && button("tutorialStart")->text() == "Start with a practice design"
              && label("tutorialIntro").contains("unsaved changes") && label("tutorialIntro").contains("5 steps"),
          "the introduction states the practice design, the unsaved-changes prompt and the five steps");
    check(click("tutorialStart") && player->session().state() == Tutorial::Session::State::Active && current() == 0,
          "Start enters the first step");
    const QString designCopy = player->practiceDesignCopy();
    check(shell.workspace() == Shell::Workspace::Design && QFileInfo(shell.designPath) == QFileInfo(designCopy)
              && QFileInfo(designCopy).absolutePath().startsWith(QFileInfo(player->practiceRoot).absoluteFilePath()),
          "Design shows the learner's practice design " + QDir::toNativeSeparators(designCopy));
    check(engine.stateGeneration == generation0 && int(shell.historyRecords.size()) == history0 && shell.loadedModelPath == liveModel,
          "opening the practice design loads nothing into the engine");

    // 2. Feature pins.
    check(wait([&] { return !shell.viewport->designScene().triangles.isEmpty(); }, 10000), "the Design view draws the tube");
    QTest::qWait(500);
    auto featureId = [&](const QString &name) {
        for (const auto &f : shell.design.features) if (f.name == name) return f.id;
        return Fluid::Id{};
    };
    auto pinHits = [&](const QString &name) {
        const QRect r = player->targetRect("feature:" + name);
        if (r.isNull()) return false;
        const QPoint pixel = shell.viewport->mapFrom(&shell, r.center());
        const auto clip = shell.viewport->projectionMatrix() * shell.viewport->camera.modelView();
        const auto pick = Fluid::pickDesign(shell.viewport->designScene(), clip, shell.viewport->size(), QPointF(pixel));
        log << "pin " << name << " at " << r.center().x() << "," << r.center().y() << " picks "
            << (pick.hit ? (pick.feature == featureId(name) ? "the same feature" : "another feature") : "nothing") << '\n';
        return pick.hit && pick.feature == featureId(name) && shell.viewport->rect().contains(pixel);
    };
    check(pinHits("End drop"), "the Free surface pin sits on a visible point of the End drop");
    check(pinHits("Tube"), "the Wall pin sits on a visible point of the Tube");
    auto *notes = shell.findChild<QListWidget *>("tutorialNotes");
    check(notes && notes->count() == 2 && notes->item(0)->text().startsWith("1. Free surface") && notes->item(1)->text().startsWith("2. Wall"),
          "the dock lists both feature explanations in order");
    check(!player->targetRect("design.viewport").isNull(), "the primary target outlines the Design view");
    check(Verify::captureWindow(&shell, out, "tube-pins"), "captured the pinned tube");
    shell.resize(1360, 860);
    QTest::qWait(600);
    check(pinHits("End drop") && pinHits("Tube"), "after a window resize both pins re-resolve on their features");
    shell.resize(1600, 960);
    QTest::qWait(600);
    {
        auto after = shell.design;
        for (auto &f : after.features) if (f.name == "End drop") f.suppressed = true;
        shell.applyDesignEdit(after, "tutorial route: suppress the drop");
        QTest::qWait(500);
        check(player->targetRect("feature:End drop").isNull() && pinHits("Tube") && notes && notes->count() == 2,
              "suppressing the drop withdraws its pin; the Wall pin stays and the dock keeps both explanations");
        shell.designUndo.undo();
        QTest::qWait(500);
        check(pinHits("End drop") && shell.designUndo.isClean(), "Undo shows the drop and its pin again");
    }
    check(click("tutorialContinue") && current() == 1, "Continue moves to Detach");

    // 3. Detach: another design does not count.
    const auto library = Fluid::templateLibrary();
    check(!library.isEmpty() && shell.newDesignFromTemplate(library.first().resource, &why), "a different design opens from a template");
    check(shell.showDesignPanel("Study"), "the Study panel opens");
    QTest::qWait(200);
    const int docs0 = ws->documentCount();
    const bool wrongDetach = click("designStudy_detach");
    log << "feedback: " << player->feedback() << '\n';
    check(wrongDetach && current() == 1 && player->feedback().contains("not this lesson's practice design"),
          "Detach of another design leaves the step open and says why");
    check(ws->documentCount() == docs0 + 1, "that Detach still opened its own document, as Detach always does");
    ws->closeDocument(ws->currentIndex());
    check(shell.openDesign(designCopy, &why), "the learner reopens the practice design");
    shell.selectWorkspace(Shell::Workspace::Design, Shell::WorkspaceReason::User);
    if (shell.designStudyDock) shell.designStudyDock->hide();
    QTest::qWait(300);
    check(player->targetRect("design.detach").isNull() && button("tutorialContextButton") && button("tutorialContextButton")->isVisible()
              && button("tutorialContextButton")->text() == "Show target",
          "with the Study panel closed, the dock offers Show target");
    const bool shown = click("tutorialContextButton") && wait([&] { return !player->targetRect("design.detach").isNull(); }, 3000);
    {
        auto *d = button("designStudy_detach");
        log << "after Show target: Study dock " << (shell.designStudyDock && shell.designStudyDock->isVisible() ? "visible" : "hidden")
            << ", Detach " << (d ? (d->isVisible() ? "visible" : "hidden") : "missing") << ", context \"" << label("tutorialContext") << "\"\n";
        if (d) {
            const QRect vr = d->visibleRegion().boundingRect();
            QWidget *r = player->resolve("design.detach");
            log << "  Detach geometry " << d->geometry().x() << "," << d->geometry().y() << " " << d->width() << "x" << d->height()
                << ", visible region " << vr.width() << "x" << vr.height() << ", same window " << (d->window() == &shell)
                << ", resolved " << (r == d ? "this button" : r ? "another widget" : "nothing")
                << ", twins " << shell.findChildren<QWidget *>("designStudy_detach").size()
                << ", dock exposed " << (shell.designStudyDock ? shell.designStudyDock->property("designPanelExposed").toBool() : false)
                << ", floating " << (shell.designStudyDock && shell.designStudyDock->isFloating()) << '\n';
        }
    }
    check(shown, "Show target opens the Study panel and outlines Detach");
    QStringList problems;
    const QByteArray detachBytes = shell.designFileBytes(&problems);
    check(click("designStudy_detach") && current() == 2 && shell.workspace() == Shell::Workspace::Editor,
          "Detach of the practice design completes the step and shows the Editor");
    {
        QFile f(player->detachedSource());
        check(f.open(QIODevice::ReadOnly) && f.readAll() == detachBytes && problems.isEmpty(),
              "the detached source is kept beside the practice design: " + QDir::toNativeSeparators(player->detachedSource()));
    }
    check(engine.stateGeneration == generation0 && int(shell.historyRecords.size()) == history0, "Detach loads nothing");

    // 4. The exercise, built from the detached source.
    QTest::qWait(300);
    auto *view = player->exercise();
    const QString practice = player->exerciseDocument();
    check(view && view->alive() && QFileInfo(practice).fileName() == "elliptic-tube-practice.fe",
          "the exercise opens a practice copy named after the design: " + QDir::toNativeSeparators(practice));
    auto *ed = view ? view->editor() : nullptr;
    if (!ed) { log << "RESULT FAIL\n"; return 1; }
    QString expected = QString::fromUtf8(detachBytes).replace("\r\n", "\n");
    expected.replace(QRegularExpression("^linear$", QRegularExpression::MultilineOption), "linear\nspace_dimension ");
    check(ed->text() == expected, "the practice copy is the detached source with one empty slot after space_dimension");
    QTest::qWait(300);
    check(!player->targetRect("blank:dim").isNull(), "the blank's tag resolves inside the Editor");
    ed->setFocus(Qt::OtherFocusReason);
    QTest::keyClicks(ed, "2");
    QTest::qWait(80);
    check(click("tutorialCheck") && label("tutorialCheckResult").contains("Try again") && label("tutorialCheckResult").contains("surface itself")
              && !player->checkRunning(),
          "2 is rejected with the authored explanation; no engine runs");
    QTest::keyClick(ed, Qt::Key_Z, Qt::ControlModifier);
    QTest::qWait(80);
    check(view->answer(0).isEmpty() && ed->text() == expected, "Editor Undo restores the empty slot");
    QTest::keyClicks(ed, "3");
    QTest::qWait(80);
    // Clicked without spinning the event loop: a fast disposable engine could
    // otherwise finish inside click()'s wait before checkRunning() is read.
    auto *checkButton = button("tutorialCheck");
    const bool checkClicked = checkButton && checkButton->isVisible() && checkButton->isEnabled();
    if (checkClicked) QTest::mouseClick(checkButton, Qt::LeftButton);
    check(checkClicked && player->checkRunning(), "3 starts the disposable engine check");
    check(wait([&] { return !player->checkRunning(); }, 90000), "the disposable check finishes");
    log << "engine check: " << player->checkResult() << '\n';
    check(player->exercisePassed() && player->checkResult().startsWith("Correct."), "3 passes on the engine's space_dimension");
    check(int(shell.historyRecords.size()) == history0 && shell.loadedModelPath == liveModel, "the check did not touch the session");
    check(click("tutorialContinue") && current() == 3 && QFileInfo(player->checkedPractice()) == QFileInfo(practice),
          "Continue moves to Apply with the checked copy recorded");
    QTest::qWait(300);
    check(!player->targetRect("editor.applyOpenEvolve").isNull(), "the Apply step outlines Apply and open Evolve");
    check(Verify::captureWindow(&shell, out, "tube-apply"), "captured the Apply step");

    // A failed load leaves the engine at its datafile prompt, so idle is not "settled".
    auto applyIdle = [&] { return !shell.handoff.pending() && engine.ready && !engine.busy(); };
    auto applyCurrent = [&] {
        auto *b = button("ideApplyOpenEvolve");
        if (!b || !b->isVisible() || !b->isEnabled()) return false;
        QTest::mouseClick(b, Qt::LeftButton);
        return true;
    };
    auto toEditor = [&](const QString &path) {
        shell.selectWorkspace(Shell::Workspace::Editor, Shell::WorkspaceReason::User);
        const int i = ws->indexOfPath(path);
        if (i >= 0) ws->setCurrent(i);
        QTest::qWait(200);
        if (i >= 0) ed = ws->editorAt(i);   // the document's editor, fetched again
        return i >= 0 && ws->currentIndex() == i && ed;
    };

    // 5a. Apply of another document.
    const QString cube = QDir::current().absoluteFilePath("fe/cube.fe");
    check(ws->openFile(cube, &why) && toEditor(cube), "the learner opens fe/cube.fe in the Editor");
    const bool cubeApplied = applyCurrent() && wait(applyIdle, 30000);
    log << "feedback: " << player->feedback() << '\n';
    check(cubeApplied && current() == 3 && player->feedback().contains("not your practice copy"),
          "Apply of fe/cube.fe loads it but leaves the step open");
    // 5b. A failed load of the practice copy.
    check(toEditor(practice), "the practice copy is selected again");
    ed->SendScintilla(SB::SCI_DOCUMENTSTART);
    ed->setFocus(Qt::OtherFocusReason);
    QTest::keyClicks(ed, "vertices");
    QTest::keyClick(ed, Qt::Key_Return);
    QTest::keyClicks(ed, "1 0 0 0 bogus_attribute");
    QTest::keyClick(ed, Qt::Key_Return);
    QTest::qWait(100);
    check(applyCurrent() && wait(applyIdle, 30000), "Apply of a broken practice copy is answered");
    log << "after the broken Apply: handoff \"" << shell.handoffMessage << "\", feedback \"" << player->feedback() << "\"\n";
    check(current() == 3 && player->session().state() == Tutorial::Session::State::Active
              && (player->feedback().contains("still open") || player->feedback().contains("changed after your check")),
          "a failed or changed Apply leaves the step open with the reason");
    // Restore the checked text: delete the two typed lines in the Editor.
    toEditor(practice);
    QString checkedText = expected;
    checkedText.replace("space_dimension \n", "space_dimension 3\n");
    {
        const QByteArray now = ed->text().toUtf8();
        const qsizetype keep = now.indexOf(checkedText.toUtf8());
        log << "typed prefix: " << QString::fromUtf8(now.left(qMax<qsizetype>(0, keep))).replace('\n', "\\n") << '\n';
        if (keep > 0) {
            ed->setFocus(Qt::OtherFocusReason);
            ed->SendScintilla(SB::SCI_SETSEL, 0UL, long(keep));
            QTest::keyClick(ed, Qt::Key_Delete);
            QTest::qWait(80);
        }
    }
    check(ed->text() == checkedText, "deleting the typed lines restores the checked text");
    // 5c. An Apply interrupted by Pause.
    check(applyCurrent() && click("tutorialPause") && player->session().state() == Tutorial::Session::State::Paused,
          "the learner applies the copy and pauses at once");
    check(wait(applyIdle, 30000) && current() == 3, "the Apply that finished during the pause completes nothing");
    check(click("tutorialPause") && player->session().state() == Tutorial::Session::State::Active, "Resume");
    // 5d. The matching Apply.
    check(toEditor(practice) && applyCurrent() && wait([&] { return applyIdle() && current() == 4; }, 30000),
          "Apply of the checked practice copy completes the step");
    check(shell.workspace() == Shell::Workspace::Evolve && QFileInfo(shell.loadedModelPath) == QFileInfo(practice),
          "Evolve shows the live practice copy " + QDir::toNativeSeparators(shell.loadedModelPath));

    // 6. Step, with a late reply.
    auto *step = shell.findChild<QAction *>("stepAction");
    check(step && step->isEnabled(), "Step is available");
    const QString energy0 = engine.stateValues.value("total_energy").toString();
    if (step) step->trigger();
    check(click("tutorialPause"), "the learner pauses right after Step");
    check(wait(settled, 30000) && current() == 4 && player->session().state() == Tutorial::Session::State::Paused,
          "the Step reply that arrives during the pause completes nothing");
    check(click("tutorialPause"), "Resume");
    const QString energy1 = engine.stateValues.value("total_energy").toString();
    if (step) step->trigger();
    check(wait([&] { return settled() && player->session().state() == Tutorial::Session::State::Finished; }, 30000),
          "the next Step finishes the lesson");
    const QString energy2 = engine.stateValues.value("total_energy").toString();
    log << "energies: loaded " << energy0 << ", after the paused Step " << energy1 << ", after the counted Step " << energy2 << '\n';
    check(label("tutorialIntro").contains("Take one gradient step"), "the recap lists the lesson's steps");
    // An independent reference: a fresh CLI on the same copy, two iterations.
    const QString cli = QFileInfo(engine.executablePath()).dir().filePath("evolver.exe");
    if (QFileInfo::exists(cli)) {
        QProcess p;
        p.setWorkingDirectory(QFileInfo(practice).absolutePath());
        p.start(cli, {QFileInfo(practice).fileName()});
        p.write("g 1\ng 1\nprintf \"TUTORIAL_ENERGY %.17g\\n\", total_energy\nq\nq\n");
        p.closeWriteChannel();
        p.waitForFinished(60000);
        const QString text = QString::fromLocal8Bit(p.readAllStandardOutput());
        const auto m = QRegularExpression("TUTORIAL_ENERGY ([-+0-9.eE]+)").match(text);
        const double reference = m.hasMatch() ? m.captured(1).toDouble() : NAN;
        const double gui = energy2.toDouble();
        const double rel = std::fabs(gui - reference) / qMax(1e-300, std::fabs(reference));
        log << "CLI " << QDir::toNativeSeparators(cli) << ": energy after two iterations " << m.captured(1) << ", GUI " << energy2
            << ", relative difference " << QString::number(rel, 'g', 3) << '\n';
        check(m.hasMatch() && rel <= 1e-12, "the GUI energy after two Steps matches a fresh CLI run at 1e-12 relative");
    } else {
        log << "CLI not found beside the engine: " << QDir::toNativeSeparators(cli) << " (reference not run)\n";
        check(false, "a CLI reference is available");
    }
    check(Verify::captureWindow(&shell, out, "tube-finished"), "captured the finished lesson");
    click("tutorialContinue");
    {
        QFile f(fixture);
        check(f.open(QIODevice::ReadOnly) && f.readAll() == fixtureBytes, "the bundled practice design is unchanged");
    }
    log << (passed ? "RESULT PASS\n" : "RESULT FAIL\n");
    return passed ? 0 : 1;
}
