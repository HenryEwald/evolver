// Guided tutorials, overlay coach (overlay-coach-plan.md milestone 6, D-251):
// the coach card in a real window against the real engine.
//
//   1. design-tour, evolve-first-run and editor-first-datafile, every step
//      (author preview, so no step is completed for the learner): the card is
//      visible, inside the window and clear of the ringed target grown by 6 px.
//   2. A workspace hop rings the workspace button and offers Go to W; the
//      learner's click shows W and the card moves beside the target after the
//      ring held still for two frames.
//   3. Hysteresis: a 2 px panel resize does not move the card; a 40 px one does.
//   4. Reduced motion: the card reaches its final place in the first frame.
//   5. A click on a ringed control under the Dim scrim reaches it.
//   6. Pause shows the pill and hides ring and scrim; Resume restores them.
//   7. The running pill for go 200, Stop through the pill, the card returns.
//   8. The lesson map: every step under its workspace, Review.
//   9. A target in a floating Inspector is ringed in its own window.
//  10. Keyboard only: Ctrl+Alt+T, Enter, Alt+Left, Esc.
//  11. Scales: run again with QT_SCALE_FACTOR=1.5 and 2.
//  12. D-258 Task 17: a stub ui_act path refuses the step's target, Continue,
//      the card's main action and Check answer; tutorial_state reads the quiz
//      without its answers; tutorial_note marks the step with help; Ask agent
//      opens the Chat tab with lesson and step chips.
#include "engine.h"
#include "commandhistory.h"
#include "appsettings.h"
#include "shell.h"
#include "tutorial/card.h"
#include "tutorial/coach.h"
#include "tutorial/lessonmap.h"
#include "tutorial/player.h"
#include "learn/learnwindow.h"
#include "learn/progress.h"
#include "verifycapture.h"
#include "verify_workspacecommon.h"
#include "ide/editorworkspace.h"
#include "ide/feeditor.h"
#include "ide/renamepreview.h"
#include "tutorial/exerciseview.h"
#include "assist/assisthostimpl.h"
#include "help/controlhelp.h"
#include "mcp/assisthost.h"
#include "mcp/toolregistry.h"
#include "mcp/tools_assist.h"
#include <QJsonArray>
#include <QJsonDocument>
#include <QTabWidget>
#include <QComboBox>
#include <QCheckBox>
#include <QSpinBox>
#include <QAction>
#include <QApplication>
#include <QDir>
#include <QDockWidget>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QAbstractButton>
#include <QLabel>
#include <QLineEdit>
#include <QProcess>
#include <QPushButton>
#include <QRegularExpression>
#include <QScrollArea>
#include <QScrollBar>
#include <QSettings>
#include <QTextStream>
#include <QToolButton>
#include <QTreeWidget>
#include "viewport.h"
#include <QWindow>
#include <QtTest/QTest>

namespace {
// The route's own lesson: one reading step on the console, a Step, a Run,
// a hop to Design, the Inspector, and a closing step with no workspace.
const char *coachLesson = R"({
  "format_version": 1, "id": "coach-route", "title": "Coach route lesson",
  "summary": "Written by --verify-tutorial-coach.",
  "practice": {"model": "fixtures/cube.fe"},
  "modules": ["console", "step", "run", "design", "inspector", "finish"],
  "library": {
    "console": {"workspace": "Evolve", "title": "The console", "text": "Commands you type go here.",
                "target": "evolve.console", "complete": "continue"},
    "step": {"workspace": "Evolve", "title": "Take one step", "text": "Choose Step.",
             "target": "evolve.step", "complete": "engine.stepSucceeded", "requires": "model",
             "hints": ["It is in the toolbar."]},
    "run": {"workspace": "Evolve", "title": "Run", "text": "Run 200 iterations from the console, or choose Run.",
            "target": "evolve.run", "complete": "engine.runSucceeded", "requires": "model"},
    "design": {"workspace": "Design", "title": "The workspace bar", "text": "Design lives here.",
               "target": "workspace.bar", "complete": "continue"},
    "inspector": {"workspace": "Evolve", "title": "The Inspector", "text": "Published values.",
                  "target": "evolve.inspector", "complete": "continue"},
    "finish": {"title": "Done", "text": "That is the coach.", "complete": "continue"}
  }
})";
} // namespace

int verifyTutorialCoach(Shell &shell, Engine &engine, const QString &directory)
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
    auto note = [&](const QString &text) {
        log << "     " << text << '\n';
        log.flush();
    };
    auto wait = [&](auto condition, int limit = 30000) {
        QElapsedTimer t;
        t.start();
        while (!condition() && t.elapsed() < limit) QTest::qWait(20);
        return condition();
    };
    auto settled = [&] { return engine.ready && !engine.busy() && engine.inputContext().isEmpty() && engine.haveState; };
    auto *player = shell.tutorial;
    auto rect = [](const QRect &r) { return QString("%1,%2 %3x%4").arg(r.x()).arg(r.y()).arg(r.width()).arg(r.height()); };

    check(wait(settled), "real engine ready with the start model");
    shell.resize(1600, 960);
    QTest::qWait(400);
    check(shell.isVisible() && shell.windowHandle() && shell.windowHandle()->isExposed(), "real Qt window exposed");
    const qreal ratio = shell.devicePixelRatioF();
    const QString scale = qEnvironmentVariable("QT_SCALE_FACTOR");
    note(QString("device pixel ratio %1, QT_SCALE_FACTOR=%2").arg(ratio).arg(scale.isEmpty() ? QString("(unset)") : scale));
    check(scale.isEmpty() || qAbs(ratio - scale.toDouble()) < 0.01, "the window runs at the requested display scale");
    shell.buildEditorWorkspace();
    if (!player || !player->card() || !shell.editorWorkspace) { log << "RESULT FAIL\n"; return 1; }
    shell.editorWorkspace->askYesNo = [](const QString &) { return true; };
    player->practiceRoot = out.filePath("practice");
    QDir(player->practiceRoot).removeRecursively();
    const Tutorial::PresentationScope presentation("coach");
    appSettings().remove("tutorials/progress");
    qunsetenv("EVOLVER_TUTORIAL_REDUCE_MOTION");
    auto *card = player->card();
    auto *coach = player->overlay();
    auto *primary = card->primaryButton();
    // The card at rest: settled, not gliding.
    auto rest = [&] {
        return wait([&] {
            return !player->settling() && !coach->animating() && card->isVisible()
                   && card->geometry().topLeft() == player->cardPlacement().rect.topLeft();
        }, 3000);
    };
    auto clear = [&](QString *why) {
        const QRect window = shell.rect();
        const QRect ring = player->ringTarget();
        const QRect cardRect = card->geometry();
        const bool inside = window.contains(cardRect);
        const bool overlap = !ring.isNull() && cardRect.intersects(ring.adjusted(-6, -6, 6, 6));
        *why = QString("card %1, ring %2%3").arg(rect(cardRect), rect(ring), player->cardPlacement().overlaps ? " (overlaps reported)" : "");
        return card->isVisible() && inside && (!overlap || player->cardPlacement().overlaps);
    };
    check(card->objectName() == "tutorialCard" && coach->objectName() == "tutorialOverlay", "the coach card and layer exist");

    // ---- 1. Every step of three bundled lessons ------------------------------
    for (const QString &lessonPath : {QString(":/tutorials/design-tour.json"), QString(":/tutorials/evolve-first-run.json"),
                                      QString(":/tutorials/editor-first-datafile.json")}) {
        QList<Tutorial::Diagnostic> d;
        if (!player->openForAuthor(lessonPath, &d)) { check(false, lessonPath + " opens for preview"); continue; }
        check(card->isVisible() && !player->dock()->isVisible(), lessonPath + ": the card presents the introduction and the panel stays hidden");
        const int steps = player->session().lesson().steps.size();
        int good = 0, overlaps = 0;
        QStringList bad;
        for (int i = 0; i < steps; ++i) {
            player->preview(i);
            wait(settled, 15000);
            QTest::qWait(150);
            rest();
            QString why;
            if (clear(&why)) ++good;
            else bad << QString("step %1: %2").arg(i + 1).arg(why);
            if (player->cardPlacement().overlaps) { ++overlaps; note(QString("step %1 overlaps: %2").arg(i + 1).arg(why)); }
        }
        player->close();
        check(good == steps, QString("%1: the card is visible, inside the window and clear of the target on %2 of %3 steps%4")
                                 .arg(QFileInfo(lessonPath).fileName()).arg(good).arg(steps)
                                 .arg(bad.isEmpty() ? QString() : " (" + bad.join("; ") + ")"));
        note(QString("%1 corner fallbacks").arg(overlaps));
    }

    // The route's own lesson.
    const QString lessonFile = out.filePath("coach-route.json");
    {
        QFile f(lessonFile);
        f.open(QIODevice::WriteOnly);
        f.write(coachLesson);
    }
    QDir().mkpath(out.filePath("fixtures"));
    QFile::remove(out.filePath("fixtures/cube.fe"));
    QFile::copy(":/tutorials/fixtures/cube.fe", out.filePath("fixtures/cube.fe"));
    QString why;
    check(shell.openTutorial(lessonFile, &why), "the route lesson opens: " + why);
    check(primary->isVisible() && primary->text().startsWith("Start"), "the introduction's primary is Start");
    QTest::mouseClick(primary, Qt::LeftButton);
    check(wait(settled) && wait([&] { return player->session().state() == Tutorial::Session::State::Active; }, 5000),
          "Start opens the practice model and enters step 1");
    rest();
    Verify::captureWindow(&shell, out, "card-100");
    QString w1;
    check(clear(&w1), "step 1 is placed beside the console: " + w1);

    // ---- 3. Hysteresis -------------------------------------------------------
    auto *console = shell.consoleDock;
    const QPoint before = card->pos();
    shell.resizeDocks({console}, {console->height() + 2}, Qt::Vertical);
    QTest::qWait(400);
    rest();
    check(card->pos() == before, QString("a 2 px panel resize keeps the card (%1,%2)").arg(card->pos().x()).arg(card->pos().y()));
    shell.resizeDocks({console}, {console->height() + 40}, Qt::Vertical);
    QTest::qWait(400);
    rest();
    check(card->pos() != before, QString("a 40 px panel resize moves the card to %1,%2").arg(card->pos().x()).arg(card->pos().y()));

    // ---- 10. Keyboard only: Ctrl+Alt+T, Enter ---------------------------------
    // FIX-024 pattern (review R2, FIX-003): a null focus widget made
    // QTest::keyClick fail fast with exit 0xC0000602. Restore activation
    // only when the off-desktop window has lost it, count each restore, and
    // judge the shortcut by the focus it gives, never by the restore.
    shell.activateWindow();
    int coachRestores = 0;
    if (!QApplication::focusWidget()) {
        ++coachRestores;
        QApplication::setActiveWindow(&shell);
        QTest::qWait(50);
    }
    QTest::keyClick(&shell, Qt::Key_T, Qt::ControlModifier | Qt::AltModifier);
    QTest::qWait(150);
    check(QApplication::focusWidget() == primary,
          QString("Ctrl+Alt+T focuses the card's primary action (activation restores %1)").arg(coachRestores));
    if (QApplication::focusWidget() == primary) QTest::keyClick(primary, Qt::Key_Return);
    check(wait([&] { return player->session().current() == 1; }, 2000), "Enter runs Next on the reading step");

    // ---- 5. Pointer input through the Dim scrim --------------------------------
    rest();
    check(coach->scrim() == Tutorial::Coach::ScrimPolicy::Dim && coach->testAttribute(Qt::WA_TransparentForMouseEvents)
              && qAbs(coach->dim() - 0.30) < 1e-9,
          "an action step dims at 0.30 and passes input through");
    QWidget *stepButton = player->resolve("evolve.step");
    check(stepButton && !player->ringTarget().isNull(), "the Step control is ringed at " + rect(player->ringTarget()));
    check(!primary->isEnabled() && card->findChild<QLabel *>("tutorialCardWaiting")
              && card->findChild<QLabel *>("tutorialCardWaiting")->text().contains("Waiting for Step"),
          "the card waits for Step with its primary disabled");

    // ---- 12. D-258 Task 17: the ui_act guard through a stub ui_act path --------
    // The stub stands for Task 21's ui_act: it asks the lesson guard before it
    // would operate the control and does nothing else.
    auto assist = Assist::makeAssistHost(shell);
    auto stubAct = [&](const QString &id) { return assist->lessonGuard(id); };
    auto entryFor = [](const QString &target) -> QString {
        const auto *t = Tutorial::findTarget(target);
        const auto *e = t ? Help::findByObject(t->objectName) : nullptr;
        return e ? e->id : QString();
    };
    const QString stepId = entryFor("evolve.step"), runId = entryFor("evolve.run");
    check(!stepId.isEmpty() && stubAct(stepId).contains("target"), "ui_act refuses the step's completing target " + stepId
                                                                     + ": " + stubAct(stepId));
    check(!stubAct("global.tutorialContinue").isEmpty() && !stubAct("global.tutorialCardPrimary").isEmpty()
              && !stubAct("global.tutorialCheck").isEmpty() && !stubAct("global.tutorialQuizCheck").isEmpty()
              && !stubAct("global.tutorialTryCheck").isEmpty(),
          "ui_act refuses Continue, the card's main action and Check answer during the lesson");
    check(!runId.isEmpty() && stubAct(runId).isEmpty() && stubAct("global.tutorialHint").isEmpty(),
          "ui_act may still operate " + runId + " and Hint, which do not complete the step");
    check(player->session().current() == 1, "the guard checks complete nothing");
    if (stepButton) QTest::mouseClick(stepButton, Qt::LeftButton);
    check(wait(settled) && wait([&] { return player->session().current() == 2; }, 8000),
          "a click on the ringed Step under the scrim takes the step and completes it");

    // ---- 10. Alt+Left and Esc ----------------------------------------------------
    rest();
    // The Run step's primary waits (disabled), so keyboard focus is on Back.
    auto *back = card->backButton();
    back->setFocus();
    QTest::keyClick(back, Qt::Key_Left, Qt::AltModifier);
    check(wait([&] { return player->session().reviewing() && player->session().viewed() == 1; }, 2000),
          "Alt+Left reviews the previous step");
    rest();
    check(primary->text() == "Return to the current step", "review offers Return to the current step");
    QTest::mouseClick(primary, Qt::LeftButton);
    check(wait([&] { return !player->session().reviewing(); }, 2000), "Return goes back to the current step");

    // ---- 6. Pause and the pill ----------------------------------------------------
    rest();
    back->setFocus();
    QTest::keyClick(back, Qt::Key_Escape);
    auto *pill = player->pill();
    check(wait([&] { return player->session().state() == Tutorial::Session::State::Paused; }, 2000) && pill->isVisible()
              && !card->isVisible() && !coach->isVisible() && pill->text().contains("Paused") && pill->text().contains("Step 3 of 6"),
          "Esc pauses: the pill reads \"" + pill->text() + "\" and the card, ring and scrim are hidden");
    const QRect pr = pill->geometry();
    check(shell.width() - pr.right() - 1 == 18 && shell.height() - pr.bottom() - 1 == 18, "the pill sits 18 px from the lower right corner");
    QTest::mouseClick(pill->actionButton(), Qt::LeftButton);
    check(wait([&] { return player->session().state() == Tutorial::Session::State::Active; }, 2000)
              && wait([&] { return card->isVisible() && coach->isVisible() && !player->ringTarget().isNull(); }, 2000) && !pill->isVisible(),
          "Resume restores the card, the ring and the scrim");

    // ---- 7. The running pill --------------------------------------------------------
    rest();
    const int historyBefore = int(shell.historyRecords.size());
    // go 200 (and go 20000) on the coarse practice cube finish in well under
    // 600 ms on a fast machine, so the route runs long enough for the pill and Stop.
    check(shell.dispatch("go 1000000", "Console"), "the learner sends go 1000000 from the console");
    check(wait([&] { return player->runningPill() && pill->isVisible(); }, 3000) && !card->isVisible()
              && pill->text().startsWith("Running go"),
          "after 600 ms the card collapses to \"" + pill->text() + "\"");
    QTest::qWait(1100);
    note("pill after a second: " + pill->text());
    // D-259: go 1000000 is a counted repeat, so the live frames publish its
    // fraction: the ring is drawn and grows, and the arrow opens the details.
    check(wait([&] { return pill->ringShown() && pill->ringFraction() > 0; }, 8000),
          QString("the pill draws the progress ring (fraction %1)").arg(pill->ringFraction(), 0, 'g', 6));
    const double ringBefore = pill->ringFraction();
    check(wait([&] { return pill->ringFraction() > ringBefore; }, 8000), "the ring grows as the run advances");
    const QRect collapsed = pill->geometry();
    check(pill->expandButton()->isVisible() && !pill->expanded(), "a running pill offers its details collapsed");
    Verify::captureWindow(&shell, out, "running-pill");
    QTest::mouseClick(pill->expandButton(), Qt::LeftButton);
    const QRect opened = pill->geometry();
    check(pill->expanded() && opened.width() == Tutorial::Pill::ExpandedWidth && opened.height() > collapsed.height()
              && shell.width() - opened.right() - 1 == 18 && shell.height() - opened.bottom() - 1 == 18,
          "the arrow expands the pill upward from its corner (" + rect(collapsed) + " to " + rect(opened) + ")");
    check(wait([&] { return pill->detailText().contains("/ 1000000") && pill->detailText().contains("left"); }, 8000),
          "the details show the count and an estimate: " + pill->detailText());
    Verify::captureWindow(&shell, out, "running-pill-expanded");
    QTest::mouseClick(pill->expandButton(), Qt::LeftButton);
    check(!pill->expanded() && pill->geometry().height() == collapsed.height(), "the arrow collapses the details again");
    QTest::mouseClick(pill->actionButton(), Qt::LeftButton);
    check(wait(settled, 60000) && wait([&] { return !player->runningPill() && card->isVisible(); }, 5000),
          "Stop on the pill stops the run and the card returns");
    QStringList recent;
    for (int i = historyBefore; i < int(shell.historyRecords.size()); ++i) recent << shell.historyRecords[i].command;
    note("History since the run: " + recent.join(" | "));
    check(player->session().current() == 2, "a stopped run does not complete the Run step");
    // The learner's own Run of 10 completes it.
    check(shell.dispatch("go 10", "Console") && wait(settled) && wait([&] { return player->session().current() == 3; }, 8000),
          "go 10 completes the Run step");

    // ---- 2. A workspace hop ------------------------------------------------------------
    QTest::qWait(400);
    rest();
    auto *designButton = WorkspaceEvidence::barButton(shell, 2);
    check(player->hopping() && primary->text() == "Go to Design" && designButton
              && player->ringTarget() == player->targetRect("workspace.design"),
          "the next step is in Design: the ring is on the Design button and the primary is Go to Design");
    Verify::captureWindow(&shell, out, "hop");
    QElapsedTimer hop;
    hop.start();
    QTest::mouseClick(primary, Qt::LeftButton);
    qint64 shown = -1;
    while (hop.elapsed() < 3000) {
        QTest::qWait(16);
        if (shown < 0 && WorkspaceEvidence::current(shell) == 2) shown = hop.elapsed();
        if (!player->hopping() && !player->settling() && player->ringTarget() == player->targetRect("workspace.bar")) break;
    }
    // The 400 ms budget runs from the switch the click asked for, not from
    // the click: building Design under a software renderer takes longer.
    const qint64 moved = hop.elapsed() - qMax<qint64>(0, shown);
    note(QString("Design shown %1 ms after the click").arg(shown));
    const QList<QRect> frames = player->settleTrace();
    QStringList trace;
    for (const auto &f : frames) trace << rect(f);
    note(QString("hop placed after %1 ms; settle frames: %2").arg(moved).arg(trace.join(" | ")));
    check(WorkspaceEvidence::current(shell) == 2 && moved <= 400, QString("Go to Design shows Design and the ring settles %1 ms after it is shown").arg(moved));
    check(frames.size() >= 2 && frames.last() == frames[frames.size() - 2] && frames.last() == player->ringTarget(),
          "the target held the same rectangle for the last two frames before the ring moved");
    rest();
    QString w2;
    check(clear(&w2), "after the hop the card is beside its new target: " + w2);

    // ---- 8. The lesson map ----------------------------------------------------------------
    auto *chip = shell.findChild<QToolButton *>("workspaceLessonChip");
    check(chip && chip->isVisible() && chip->text().contains("3/6"), "the lesson chip reads " + (chip ? chip->text() : QString()));
    if (chip) QTest::mouseClick(chip, Qt::LeftButton);
    auto *map = player->lessonMap();
    check(wait([&] { return map->isOpen() && map->isVisible(); }, 1000), "the chip opens the lesson map");
    QStringList groups;
    bool grouped = true;
    const auto &steps = player->session().lesson().steps;
    for (const auto &r : map->rows()) {
        groups << QString("%1:%2").arg(r.index + 1).arg(r.workspace);
        const QString expect = steps[r.index].workspace.isEmpty() ? (r.index == 0 ? "Start" : "Finish") : steps[r.index].workspace;
        grouped &= r.workspace == expect;
    }
    check(map->rows().size() == steps.size() && grouped, "the map lists every step under its workspace: " + groups.join(" "));
    QWidget *row = map->findChild<QWidget *>("tutorialMapRow_1");
    if (row) QTest::mouseClick(row, Qt::LeftButton);
    check(wait([&] { return player->session().reviewing() && player->session().viewed() == 1 && !map->isOpen(); }, 2000),
          "a map row opens that step for review and closes the map");
    player->returnToCurrent();
    QTest::mouseClick(primary, Qt::LeftButton);   // Next on the Design reading step
    check(wait([&] { return player->session().current() == 4; }, 2000), "Next completes the Design step");

    // ---- 9. A floating Inspector ---------------------------------------------------------------
    WorkspaceEvidence::userSwitch(shell, 0);
    QTest::qWait(300);
    auto *inspector = shell.inspectorDock;
    inspector->show();
    inspector->setFloating(true);
    inspector->move(shell.geometry().topLeft() + QPoint(80, 120));
    QTest::qWait(600);
    player->refresh();
    QTest::qWait(200);
    auto *floating = player->floatingCoach();
    check(floating && floating->isVisible() && floating->window() == inspector && !floating->primary().isNull(),
          "a target in the floating Inspector is ringed in its own window"
              + (floating ? " at " + rect(floating->primary()) : QString()));
    inspector->setFloating(false);
    QTest::qWait(300);
    rest();
    note("after redocking the Inspector the primary reads " + primary->text());
    if (primary->text() == "Show target") {
        QTest::mouseClick(primary, Qt::LeftButton);
        wait([&] { return primary->text() == "Next"; }, 3000);
    }

    // ---- 4. Reduced motion ------------------------------------------------------------------------
    qputenv("EVOLVER_TUTORIAL_REDUCE_MOTION", "1");
    rest();
    QTest::mouseClick(primary, Qt::LeftButton);   // Next: the closing step has no target, so the card moves to the centre
    QTest::qWait(1);
    QCoreApplication::processEvents();
    const QPoint first = card->pos();
    QTest::qWait(400);
    note(QString("reduced motion: step %1, first frame %2,%3, final %4,%5")
             .arg(player->session().current() + 1).arg(first.x()).arg(first.y()).arg(card->pos().x()).arg(card->pos().y()));
    check(player->session().current() == 5 && card->pos() == first && first == player->cardPlacement().rect.topLeft(),
          "with reduced motion the card is at its final place in the first frame");
    qunsetenv("EVOLVER_TUTORIAL_REDUCE_MOTION");
    Verify::captureWindow(&shell, out, QString("card-%1").arg(int(ratio * 100)));
    QTest::mouseClick(primary, Qt::LeftButton);
    check(wait([&] { return player->session().state() == Tutorial::Session::State::Finished; }, 2000)
              && card->stepLabel()->text().contains("COMPLETE"),
          "the last Next finishes the lesson and the card shows the recap");
    QTest::mouseClick(primary, Qt::LeftButton);
    check(wait([&] { return !card->isVisible() && !chip->isVisible(); }, 2000), "Finish closes the card and the chip");

    // ---- Task 9: a tour and quizzes in the card ---------------------------------
    const QString quizFile = out.filePath("coach-quiz.json");
    {
        QFile f(quizFile);
        f.open(QIODevice::WriteOnly);
        f.write(R"({"format_version": 2, "id": "coach-quiz", "title": "Coach quizzes",
  "modules": ["tour", "single", "multi", "numeric"],
  "library": {
    "tour": {"kind": "tour", "workspace": "Evolve", "title": "Three stops", "text": "The Evolve controls.",
             "stops": [{"target": "evolve.step", "title": "Step", "text": "One iteration."},
                       {"target": "evolve.run", "title": "Run", "text": "Many iterations."},
                       {"target": "evolve.console", "title": "Console", "text": "Type commands."}]},
    "single": {"kind": "quiz", "workspace": "Evolve", "title": "One answer", "text": "Pick one.",
               "quiz": {"type": "single", "question": "What does Step run?", "explanation": "Step is go 1.",
                        "choices": [{"text": "Ten iterations", "feedback": "That is Run with its count."},
                                    {"text": "One iteration", "correct": true}]}},
    "multi": {"kind": "quiz", "workspace": "Evolve", "title": "Two answers", "text": "Pick all that apply.",
              "quiz": {"type": "multi", "question": "Which run iterations?", "explanation": "Both iterate.",
                       "choices": [{"text": "Step", "correct": true}, {"text": "Reset layout", "feedback": "That only moves panels."},
                                   {"text": "Run", "correct": true}]}},
    "numeric": {"kind": "quiz", "workspace": "Evolve", "title": "A number", "text": "Compute.",
                "quiz": {"type": "numeric", "question": "sqrt(0.941)?", "answer": 0.97007, "tolerance": 0.001,
                         "explanation": "Lref = sqrt(a b).",
                         "feedback": [{"value": 0.941, "text": "That is a·b; take its square root."}]}}
  }})");
    }
    appSettings().remove("tutorials/progress");
    check(shell.openTutorial(quizFile, &why), "the quiz lesson opens: " + why);
    QTest::mouseClick(primary, Qt::LeftButton);
    check(wait([&] { return player->session().state() == Tutorial::Session::State::Active; }, 3000), "Start enters the tour");
    rest();
    auto dots = [&] { auto *l = card->findChild<QLabel *>("tutorialCardDots"); return l ? l->text() : QString(); };
    auto stopTitle = [&] { auto *l = card->findChild<QLabel *>("tutorialCardStop"); return l ? l->text() : QString(); };
    check(card->stepLabel()->text().contains("TOUR") && dots().count(QString::fromUtf8("\u25CF")) == 1 && stopTitle().contains("Step")
              && player->ringTarget() == player->targetRect("evolve.step") && primary->text() == "Next",
          "the tour's first stop rings Step, shows one dot of three and offers Next");
    QTest::mouseClick(primary, Qt::LeftButton);
    rest();
    check(player->session().stop() == 1 && player->ringTarget() == player->targetRect("evolve.run") && stopTitle().contains("Run"),
          "Next moves the ring to the second stop, Run");
    QTest::mouseClick(card->backButton(), Qt::LeftButton);
    rest();
    check(player->session().stop() == 0 && player->session().current() == 0 && !player->session().reviewing(),
          "Back moves one stop back inside the tour");
    QTest::mouseClick(primary, Qt::LeftButton);
    QTest::mouseClick(primary, Qt::LeftButton);
    rest();
    check(player->session().stop() == 2 && primary->text() == "Finish tour", "the last stop offers Finish tour");
    QTest::mouseClick(primary, Qt::LeftButton);
    check(wait([&] { return player->session().current() == 1; }, 2000), "Finish tour completes the tour (tour.finished)");
    rest();
    // The visible control of that name: the previous step's view may not be deleted yet.
    auto choice = [&](int i) -> QAbstractButton * {
        const auto all = card->findChildren<QAbstractButton *>(QString("tutorialQuizChoice_%1").arg(i));
        for (auto *b : all)
            if (b->isVisible()) return b;
        return nullptr;
    };
    auto answer = [&](QList<int> pick) {
        for (int i = 0; i < 4; ++i)
            if (auto *b = choice(i); b && b->isChecked() != pick.contains(i)) QTest::mouseClick(b, Qt::LeftButton);
        QTest::mouseClick(primary, Qt::LeftButton);
        QTest::qWait(60);
        return card->feedbackText();
    };
    check(choice(0) && choice(1) && primary->text() == "Check", "the single quiz shows its two choices and Check");

    // ---- 12. D-258 Task 17: tutorial_state, tutorial_note and Ask agent --------
    {
        Mcp::ToolRegistry tools;
        tools.setEnabledToolsets({"assist"});
        Mcp::registerAssistTools(tools, assist.get());
        auto callTool = [&](const QString &name, const QJsonObject &args) {
            Mcp::ToolResult out;
            tools.find(name)->handler(args, Mcp::ToolContext{}, [&](const Mcp::ToolResult &x) { out = x; });
            return out;
        };
        const Mcp::ToolResult state = callTool("tutorial_state", {});
        const QJsonObject st = state.structured, stepState = st.value("step").toObject(), quiz = stepState.value("quiz").toObject();
        const QString dumped = QString::fromUtf8(QJsonDocument(st).toJson(QJsonDocument::Compact));
        note(dumped);
        check(!state.isError && st.value("active").toBool() && st.value("lesson").toObject().value("id") == "coach-quiz"
                  && stepState.value("number") == 2 && stepState.value("kind") == "quiz"
                  && quiz.value("prompt") == "What does Step run?"
                  && quiz.value("options").toArray() == QJsonArray{"Ten iterations", "One iteration"},
              "tutorial_state reads the lesson, step 2 (quiz), its prompt and options: " + state.summary);
        check(!dumped.contains("correct") && !dumped.contains("Step is go 1") && !dumped.contains("That is Run"),
              "tutorial_state leaves out the answer, the explanation and the choice feedback");
        check(assist->runningTutorial() == "coach-quiz" && assist->tutorialLibrary() == player->practiceRoot + "/library",
              "the Learn resources know the running lesson and the folder of the user's tutorials");
        check(!player->agentGuard({}, "tutorialQuizChoice_1").isEmpty() && !stubAct("global.tutorialCardPrimary").isEmpty(),
              "ui_act refuses a quiz choice and the card's Check");
        const bool before = player->session().help(1).shown;
        const Mcp::ToolResult noted = callTool("tutorial_note", {{"kind", "help_used"}});
        check(!before && !noted.isError && player->session().help(1).shown && player->session().assisted(1),
              "tutorial_note help_used marks the step with help, as Show me does: " + noted.summary);
        check(callTool("tutorial_note", {{"kind", "other"}}).isError, "tutorial_note refuses an unknown kind");

        auto *ask = card->askButton();
        auto *panelAsk = player->dock()->findChild<QPushButton *>("tutorialAskAgent");
        check(ask && ask->isVisible() && panelAsk && !panelAsk->isHidden(), "the card and the Lesson panel offer Ask agent");
        auto *agentDock = shell.findChild<QDockWidget *>("agentDock");
        const bool dockWasShown = agentDock && agentDock->isVisible();
        if (ask) ask->click();
        auto *tabs = shell.findChild<QTabWidget *>("agentTabs");
        auto *chatPanel = shell.findChild<QWidget *>("agentChat");
        auto chip = [&](const QString &key) {
            for (auto *c : shell.findChildren<QToolButton *>("agentChatChip_" + key))
                if (c->isVisible()) return c;
            return static_cast<QToolButton *>(nullptr);
        };
        // The panel refreshes its chips on a timer: wait for the quiz step's chip.
        check(wait([&] { return chip("lesson") && chip("step") && chip("step")->toolTip().contains("2. One answer"); }, 3000)
                  && agentDock && agentDock->isVisible() && tabs
                  && tabs->currentWidget() == chatPanel && chip("step")->toolTip().contains("2. One answer")
                  && chip("lesson")->toolTip().contains("Coach quizzes"),
              "Ask agent opens the Chat tab with Lesson and Step chips: "
                  + (chip("step") ? chip("step")->toolTip().section('\n', 0, 0) : QString("(no step chip)")));
        for(const auto &key:QStringList{"workspace","lesson","step"}) {
            auto *button=chip(key);
            check(button && button->width()>=button->sizeHint().width(),"full chip width for "+key);
        }
        Verify::captureWindow(&shell, out, "ask-agent");
        check(player->session().current() == 1, "Ask agent completes nothing");
        if (agentDock && !dockWasShown) agentDock->hide();
        rest();
    }
    QString fb = answer({0});
    check(card->feedbackState() == Tutorial::Card::Feedback::TryAgain && fb.contains("That is Run with its count") && fb.contains("Try again"),
          "a wrong choice: Try again with its own feedback: " + fb);
    fb = answer({1});
    check(card->feedbackState() == Tutorial::Card::Feedback::Correct && fb.contains("Correct") && fb.contains("Step is go 1")
              && primary->text() == "Next" && !choice(0)->isEnabled(),
          "the right choice: Correct with the explanation, choices locked, Next: " + fb);
    QTest::mouseClick(primary, Qt::LeftButton);
    check(wait([&] { return player->session().current() == 2; }, 2000), "Next completes the quiz (quiz.passed)");
    rest();
    fb = answer({0, 1});
    check(card->feedbackState() == Tutorial::Card::Feedback::TryAgain && fb.contains("only moves panels"), "multi: a wrong choice explains itself: " + fb);
    fb = answer({0});
    check(card->feedbackState() == Tutorial::Card::Feedback::TryAgain && fb.contains("another answer"), "multi: a missing answer is named: " + fb);
    fb = answer({0, 2});
    check(card->feedbackState() == Tutorial::Card::Feedback::Correct && fb.contains("Both iterate"), "multi: both right answers pass: " + fb);
    QTest::mouseClick(primary, Qt::LeftButton);
    check(wait([&] { return player->session().current() == 3; }, 2000), "Next completes the multi quiz");
    rest();
    QLineEdit *numberField = nullptr;
    for (auto *e : card->findChildren<QLineEdit *>("tutorialQuizNumber"))
        if (e->isVisible()) numberField = e;
    note(QString("quiz choice widgets named tutorialQuizChoice_0 in the card now: %1")
             .arg(card->findChildren<QAbstractButton *>("tutorialQuizChoice_0").size()));
    check(numberField && card->findChild<QLabel *>("tutorialQuizUnits")->text().contains(QString::fromUtf8("\u00B1 0.001")),
          "the numeric quiz shows a field and its tolerance");
    if (auto *field = numberField) {
        field->setFocus();
        QTest::keyClicks(field, "0.941");
        QTest::keyClick(field, Qt::Key_Return);   // Return in the field checks
        QTest::qWait(60);
        fb = card->feedbackText();
        check(card->feedbackState() == Tutorial::Card::Feedback::TryAgain && fb.contains("take its square root"),
              "numeric: the expected wrong value 0.941 gets its feedback: " + fb);
        field->clear();
        QTest::keyClicks(field, "0.9701");
        QTest::mouseClick(primary, Qt::LeftButton);
        QTest::qWait(60);
        check(card->feedbackState() == Tutorial::Card::Feedback::Correct && player->quizPassed(), "numeric: 0.9701 is within 0.001");
    }
    check(player->session().help(1).attempts == 2 && player->session().help(2).attempts == 3 && player->session().help(3).attempts == 2,
          QString("attempts are counted: single %1, multi %2, numeric %3").arg(player->session().help(1).attempts)
              .arg(player->session().help(2).attempts).arg(player->session().help(3).attempts));
    QTest::mouseClick(primary, Qt::LeftButton);
    check(wait([&] { return player->session().state() == Tutorial::Session::State::Finished; }, 2000), "the last quiz finishes the lesson");
    check(assist->runningTutorial().isEmpty(), "a finished lesson no longer counts as running");
    const QString recap = card->textLabel()->text();
    note("recap: " + QString(recap).replace("<br>", " | "));
    // D-258 Task 17: tutorial_note marked the single quiz with help.
    check(recap.contains("One answer — with help, 2 tries") && recap.contains("Two answers — independently, 3 tries")
              && recap.contains("Evolve 4/4, one answer shown"),
          "the recap lists the tries, the agent's help and the per-workspace line");
    Verify::captureWindow(&shell, out, "quiz-recap");
    QTest::mouseClick(primary, Qt::LeftButton);

    // ---- Task 10: targets with a parameter, and a hotspot quiz ---------------------
    check(player->targetRect("evolve.consoleInput").isValid(), "evolve.consoleInput resolves to " + rect(player->targetRect("evolve.consoleInput")));
    const QString rowLesson = out.filePath("inspector-rows.json");
    {
        QFile f(rowLesson);
        if (f.open(QIODevice::WriteOnly)) f.write(R"({"format_version":2,"id":"verify-inspector-rows","title":"Inspector rows",
          "modules":["energy","facets"],"library":{
            "energy":{"kind":"read","workspace":"Evolve","target":"evolve.inspector:Total energy","title":"Energy","text":"Find the total energy."},
            "facets":{"kind":"read","workspace":"Evolve","target":"evolve.inspector:stateFacets","title":"Facets","text":"Find the facet count."}
          }})");
    }
    check(shell.openTutorial(rowLesson, &why), "an Inspector-row lesson opens: " + why);
    QTest::mouseClick(primary, Qt::LeftButton);
    auto inspectorRow = [&](const QString &target, const QString &name) {
        auto *field = shell.inspectorDock->findChild<QWidget *>(name);
        for (auto *p = field; p; p = p->parentWidget())
            if (auto *area = qobject_cast<QScrollArea *>(p)) {
                area->verticalScrollBar()->setValue(area->verticalScrollBar()->maximum());
                break;
            }
        rest();
        if (primary->text() == "Show target") QTest::mouseClick(primary, Qt::LeftButton);
        return wait([&] { return player->targetRect(target).isValid(); }, 3000);
    };
    check(inspectorRow("evolve.inspector:Total energy", "stateEnergy"), "Show target reveals the Inspector row named by caption");
    QTest::mouseClick(primary, Qt::LeftButton);
    check(inspectorRow("evolve.inspector:stateFacets", "stateFacets"), "Show target reveals the Inspector row named by object name");
    player->close();
    // editor.line:N: the practice document of editor-first-datafile's exercise.
    {
        QList<Tutorial::Diagnostic> dd;
        player->openForAuthor(":/tutorials/editor-first-datafile.json", &dd);
        int exerciseStep = -1;
        for (int i = 0; i < player->session().lesson().steps.size(); ++i)
            if (player->session().lesson().steps[i].exercise.present()) exerciseStep = i;
        player->preview(qMax(0, exerciseStep));
        wait([&] { return player->exercise() != nullptr; }, 8000);
        QTest::qWait(300);
        const QRect line3 = player->targetRect("editor.line:3");
        check(line3.isValid() && line3.height() < 60, "editor.line:3 resolves to one line of the practice copy: " + rect(line3));
        player->close();
    }
    // A second click on Files hides Project. Show target must never toggle
    // an already open pane closed, and must select the Problems tab.
    if (auto *ws=shell.editorWorkspace) {
        const auto path=out.filePath("editor-panels.json");
        QFile f(path);
        if (f.open(QIODevice::WriteOnly)) {
            f.write(R"({"format_version":2,"id":"verify-editor-panels","title":"Editor panels",
              "modules":["project","problems"],"library":{
                "project":{"kind":"read","workspace":"Editor","target":"editor.projectTree","title":"Project","text":"Locate Project."},
                "problems":{"kind":"read","workspace":"Editor","target":"editor.problems","title":"Problems","text":"Locate Problems."}
              }})");
            f.close();
        }
        ws->activate("Files",false);
        ws->activate("Files");
        auto *bottom=ws->findChild<QTabWidget *>("ideBottom");
        if (bottom) { bottom->setCurrentIndex(1); bottom->hide(); }
        check(shell.openTutorial(path,&why),"open Editor panels lesson "+why);
        auto reveal=[&](const QString &id) {
            rest();
            if (primary->text()=="Show target") QTest::mouseClick(primary,Qt::LeftButton);
            return wait([&] { return player->targetRect(id).isValid(); },3000);
        };
        QTest::mouseClick(primary,Qt::LeftButton);
        check(reveal("editor.projectTree"),"Show target restores the hidden Project pane");
        QTest::mouseClick(primary,Qt::LeftButton);
        check(reveal("editor.problems") && bottom && bottom->currentIndex()==0,
              "Show target restores the drawer and selects Problems");
        player->close();
        if (bottom) bottom->show();
    }
    // D-297 Task 4: catalog controls as targets, and target.changed.
    {
        WorkspaceEvidence::userSwitch(shell, 0);
        const QString path = out.filePath("controls.json");
        QFile f(path);
        if (f.open(QIODevice::WriteOnly)) {
            f.write(R"({"format_version":3,"id":"verify-controls","title":"Controls",
              "modules":["list","tick","number","press","mesh","ribbon","menu"],"library":{
                "list":{"kind":"action","workspace":"Evolve","target":"control:evolve.displayLabels","title":"List","text":"Choose labels.","complete":"target.changed"},
                "tick":{"kind":"action","workspace":"Evolve","target":"control:evolve.solverConjGradBox","title":"Tick","text":"Tick the box.","complete":"target.changed"},
                "number":{"kind":"action","workspace":"Evolve","target":"control:evolve.solverRunCount","title":"Number","text":"Set the count.","complete":"target.changed"},
                "press":{"kind":"action","workspace":"Evolve","target":"control:evolve.refine","title":"Press","text":"Refine.","complete":"target.activated"},
                "mesh":{"kind":"read","workspace":"Design","target":"control:design.designMeshOrder","title":"Mesh","text":"Find the order."},
                "ribbon":{"kind":"action","workspace":"Design","target":"control:design.show_fluid_setup","title":"Ribbon","text":"Open Fluid setup.","complete":"target.activated"},
                "menu":{"kind":"action","workspace":"Design","target":"control:design.save_as","title":"Menu","text":"Save a copy.","complete":"target.activated"}
              }})");
            f.close();
        }
        for (auto *d : shell.findChildren<QDockWidget *>())
            if (d->objectName() == "displayPanel" || d->objectName() == "evolution") d->hide();
        check(shell.openTutorial(path, &why), "a lesson with control: targets opens: " + why);
        QTest::mouseClick(primary, Qt::LeftButton);
        wait(settled);
        auto reveal = [&](const QString &id) {
            rest();
            if (primary->text() == "Show target") QTest::mouseClick(primary, Qt::LeftButton);
            const bool shown = wait([&] { return player->targetRect(id).isValid(); }, 5000);
            rest();
            QTest::qWait(200);   // the watch follows a rebuilt panel
            return shown;
        };
        auto at = [&](int index) { return player->session().current() == index; };
        auto reached = [&](int index) { return wait([&] { return at(index); }, 3000); };

        check(reveal("control:evolve.displayLabels"), "Show target opens the closed Display panel and scrolls to the list");
        auto *list = qobject_cast<QComboBox *>(player->resolve("control:evolve.displayLabels"));
        check(list && player->ringTarget().isValid() && list->count() == 2, "the list is ringed");
        check(!player->agentGuard("evolve.displayLabels", "displayLabels").isEmpty() && !player->agentGuard({}, "displayLabels").isEmpty()
                  && player->agentGuard("evolve.solverRunCount", "solverRunCount").isEmpty(),
              "an agent may not operate the control the step asks for, but may operate another");
        if (list) {
            list->setCurrentIndex(1);
            QTest::qWait(200);
            check(at(0), "a list changed by code does not count");
            list->setFocus();
            QTest::keyClick(list, Qt::Key_Up);
            check(reached(1), "a choice in the list completes the step");
            list->setCurrentIndex(0);
        }

        check(reveal("control:evolve.solverConjGradBox"), "Show target opens the closed Evolution panel at the tick box");
        auto *tick = qobject_cast<QCheckBox *>(player->resolve("control:evolve.solverConjGradBox"));
        check(tick && tick->isEnabled(), "the tick box is ringed");
        if (tick) {
            const bool before = tick->isChecked();
            tick->setChecked(!before);
            tick->setChecked(before);
            QTest::qWait(200);
            check(at(1), "a tick set by code does not count");
            tick->click();
            check(reached(2), "a click on the tick box completes the step");
            wait(settled);
            if (tick->isChecked() != before) tick->click();
            wait(settled);
        }

        check(reveal("control:evolve.solverRunCount"), "Show target shows the number field");
        auto *number = qobject_cast<QSpinBox *>(player->resolve("control:evolve.solverRunCount"));
        check(number != nullptr, "the number field is ringed");
        if (number) {
            const int before = number->value();
            shell.setFocus();
            number->setValue(before + 3);
            QTest::qWait(200);
            number->setFocus();
            QTest::keyClick(number, Qt::Key_Return);
            QTest::qWait(200);
            check(at(2), "a number set by code, then Enter, does not count");
            number->selectAll();
            QTest::keyClicks(number, QString::number(before + 5));
            QTest::qWait(200);
            check(at(2), "typing alone does not commit the number");
            QTest::keyClick(number, Qt::Key_Return);
            check(reached(3), "Enter on a new number completes the step");
            number->setValue(before);
        }

        auto *refine = shell.findChild<QAction *>("refineAction");
        check(refine && at(3), "the press step waits for Refine");
        if (refine) refine->trigger();
        check(reached(4), "the command itself completes a control: step on target.activated");
        wait(settled);
        if (shell.designMeshDock) shell.designMeshDock->hide();
        rest();
        if (primary->text().startsWith("Go to Design")) QTest::mouseClick(primary, Qt::LeftButton);
        QTest::qWait(600);
        if (shell.designMeshDock) shell.designMeshDock->hide();
        QTest::qWait(300);
        check(reveal("control:design.designMeshOrder"), "Show target finds the Design panel that builds the control");
        note("mesh order at " + rect(player->targetRect("control:design.designMeshOrder")));
        Verify::captureWindow(&shell, out, "control-target");

        // FIX-492: a command on another tab of the Design ribbon, in the menu and on the tab.
        auto *tabs = shell.findChild<QTabBar *>("designRibbonTabs");
        auto open = [&](const QString &name) {
            for (int i = 0; tabs && i < tabs->count(); ++i) if (tabs->tabText(i) == name) tabs->setCurrentIndex(i);
            QTest::qWait(200);
            return tabs && tabs->tabText(tabs->currentIndex()) == name;
        };
        check(wait([&] { return primary->text() == "Next" && primary->isEnabled(); }, 3000), "the mesh step can be left: " + primary->text());
        QTest::mouseClick(primary, Qt::LeftButton);
        check(reached(5), "the next step asks for a command of the FLUID tab");
        rest();
        check(open("DESIGN") && wait([&] { return primary->text() == "Show target"; }, 3000), "which is not on screen, so the card offers Show target: " + primary->text());
        check(reveal("control:design.show_fluid_setup") && tabs->tabText(tabs->currentIndex()) == "FLUID", "Show target opens the FLUID tab");
        check(wait([&] { return player->ringTarget().isValid() && player->ringTarget() == player->targetRect("control:design.show_fluid_setup"); }, 3000),
              "and rings the command: " + rect(player->ringTarget()));
        Verify::captureWindow(&shell, out, "ribbon-target");
        if (auto *b = qobject_cast<QAbstractButton *>(player->resolve("control:design.show_fluid_setup"))) QTest::mouseClick(b, Qt::LeftButton);
        check(reached(6), "a click on it completes the step");
        // A command that only a menu has: the card says which one.
        auto *reachLine = card->findChild<QLabel *>("coachReach");
        check(wait([&] { return reachLine->isVisible() && reachLine->text().contains("File menu &gt; Design document &gt; Save design as. ") && player->ringTarget().isNull(); }, 3000) && primary->text() == "Next",
              "a command without a button says its menu: " + reachLine->text() + " (" + primary->text() + ")");
        Verify::captureWindow(&shell, out, "menu-target");
        player->close();
    }
    // D-297 Task 5: live values, and a control in a closed dialog.
    {
        WorkspaceEvidence::userSwitch(shell, 1);
        const QString path = out.filePath("values.json");
        QFile f(path);
        if (f.open(QIODevice::WriteOnly)) {
            f.write(R"({"format_version":3,"id":"verify-values","title":"Values","practice":{"model":":/tutorials/fixtures/cube.fe"},
              "modules":["dialog","live"],"library":{
                "dialog":{"kind":"action","workspace":"Editor","target":"control:editor.ideRenameName","title":"Rename","text":"Type a name.",
                          "complete":"target.changed","success":"The energy was {value:total_energy|4}."},
                "live":{"kind":"read","workspace":"Evolve","title":"Live","text":"E = {value:total_energy}, E = {value:total_energy|4}, {value:nothing_here}."}
              }})");
            f.close();
        }
        check(shell.openTutorial(path, &why), "a lesson with live values opens: " + why);
        QTest::mouseClick(primary, Qt::LeftButton);
        wait(settled);
        rest();
        if (primary->text().startsWith("Go to Editor")) QTest::mouseClick(primary, Qt::LeftButton);
        auto *reach = card->findChild<QLabel *>("coachReach");
        auto *rename = shell.editorWorkspace ? shell.editorWorkspace->renamePreview() : nullptr;
        const auto *entry = Help::find("editor.ideRenameName");
        check(reach && wait([&] { return reach->isVisible(); }, 3000), "a control in a closed dialog shows the How to reach it line");
        if (reach && rename && entry) {
            check(reach->text().contains("How to reach it") && reach->text().contains("Editor &gt; Rename preview")
                      && reach->text().contains(entry->how.toHtmlEscaped()),
                  "the line names the dialog and gives the catalog's text: " + reach->text());
            check(primary->text() == "Next" && !primary->isEnabled() && wait([&] { return player->ringTarget().isNull(); }, 3000),
                  "the card offers no Show target that cannot work: " + primary->text() + ", ring " + rect(player->ringTarget()));
            Verify::captureWindow(&shell, out, "how-to-reach");
            rename->showPlan("Rename", "angle", true);
            auto ringed = [&] {
                auto *layer = player->floatingCoach();
                return layer && layer->isVisible() && layer->window() == rename && !layer->primary().isNull();
            };
            check(wait(ringed, 3000) && wait([&] { return !reach->isVisible(); }, 3000), "the control is ringed once the dialog opens, and the line goes");
            check(primary->text() == "Next", "the step stays as it was: " + primary->text());
            Verify::captureWindow(rename, out, "how-to-reach-dialog");
            rename->reject();
            check(wait([&] { return reach->isVisible(); }, 3000), "the line returns when the dialog closes");
            rename->showPlan("Rename", "angle", true);
            wait(ringed, 3000);
            QTest::qWait(200);
            QTest::keyClicks(rename->nameEdit(), "theta");
            QTest::keyClick(rename->nameEdit(), Qt::Key_Tab);
            check(wait([&] { return player->session().current() == 1; }, 3000), "a new name in the dialog completes the step");
            rename->reject();
        }
        rest();
        if (primary->text().startsWith("Go to Evolve")) QTest::mouseClick(primary, Qt::LeftButton);
        wait(settled);
        rest();
        auto energyText = [&] { return engine.stateValues.value("total_energy").toVariant().toString(); };
        auto energy = [&] { return energyText().toDouble(); };
        auto shows = [&] {
            return card->textLabel()->text() == QString("E = %1, E = %2, not available.")
                .arg(energyText(), QString::number(energy(), 'f', 3));
        };
        const double first = energy();
        check(shows(), "the step shows the published energy: " + card->textLabel()->text());
        check(player->feedback() == QString("The energy was %1.").arg(first, 0, 'f', 3), "the success text shows it too: " + player->feedback());
        if (auto *step = shell.findChild<QAction *>("stepAction")) step->trigger();
        check(wait([&] { return settled() && energy() != first; }) && wait(shows, 3000),
              "the text follows the next published state: " + card->textLabel()->text());
        Verify::captureWindow(&shell, out, "live-values");
        player->close();
    }
    // design.parameter:NAME on the tube fixture (template 17), after the learner selects AR in the browser.
    {
        const QString design = out.filePath("elliptic-tube.fe");
        QFile::remove(design);
        QFile::copy(":/tutorials/fixtures/elliptic-tube.fe", design);
        QFile::setPermissions(design, QFile::permissions(design) | QFileDevice::WriteOwner);
        QString why2;
        WorkspaceEvidence::userSwitch(shell, 2);
        check(shell.openDesign(design, &why2, true), "the tube fixture opens in Design: " + why2);
        QTest::qWait(500);
        QTreeWidget *tree = nullptr;
        for (auto *t : shell.findChildren<QTreeWidget *>())
            if (t->isVisible() && !t->findItems("AR", Qt::MatchExactly | Qt::MatchRecursive).isEmpty()) tree = t;
        QTreeWidgetItem *ar = tree ? tree->findItems("AR", Qt::MatchExactly | Qt::MatchRecursive).value(0) : nullptr;
        if (ar) {
            tree->scrollToItem(ar);
            QTest::mouseClick(tree->viewport(), Qt::LeftButton, {}, tree->visualItemRect(ar).center());
        }
        QTest::qWait(400);
        // Properties may share a tabbed column with another panel: raise it as Show target does.
        for (auto *e : shell.findChildren<QLineEdit *>("designParameter_AR"))
            for (QWidget *p = e; p; p = p->parentWidget())
                if (auto *dock = qobject_cast<QDockWidget *>(p)) { dock->show(); dock->raise(); break; }
        QTest::qWait(400);
        const QRect field = player->targetRect("design.parameter:AR");
        QLineEdit *edit = nullptr;
        for (auto *e : shell.findChildren<QLineEdit *>("designParameter_AR"))
            if (e->isVisible()) edit = e;
        note(QString("browser tree %1, AR item %2, field %3 visible %4 region %5 text '%6', properties dock visible %7")
                 .arg(tree ? tree->objectName() : QString("(none)")).arg(ar != nullptr).arg(edit != nullptr)
                 .arg(edit && edit->isVisible()).arg(edit ? rect(edit->visibleRegion().boundingRect()) : QString())
                 .arg(edit ? edit->text() : QString())
                 .arg(shell.findChild<QWidget *>("designProperties") && shell.findChild<QWidget *>("designProperties")->isVisible()));
        check(ar && field.isValid() && edit && edit->text() == "2",
              "selecting AR in the browser shows its Expression field, design.parameter:AR, at " + rect(field));
        check(player->targetRect("design.parameter:th").isNull(), "design.parameter:th has no field while AR is selected");
        WorkspaceEvidence::userSwitch(shell, 0);
        QTest::qWait(300);
    }
    // A hotspot quiz on the practice cube: no constraint edges there, so the
    // route lesson's correct region is the free surface.
    const QString hotFile = out.filePath("coach-hotspot.json");
    {
        QFile f(hotFile);
        f.open(QIODevice::WriteOnly);
        f.write(R"({"format_version": 2, "id": "coach-hotspot", "title": "Coach hotspot",
  "practice": {"model": "fixtures/cube.fe"},
  "modules": ["hot"],
  "library": {
    "hot": {"kind": "quiz", "workspace": "Evolve", "title": "The film", "text": "Find the soap film.", "requires": "model",
            "quiz": {"type": "hotspot", "question": "Click the free surface.", "target": "evolve.viewport",
                     "explanation": "The facets are the film.",
                     "regions": [{"id": "free-surface", "correct": true}, {"id": "wall", "feedback": "The cube has no wall."},
                                 {"id": "contact-line", "feedback": "The cube has no contact line."}]}}
  }})");
    }
    check(shell.openTutorial(hotFile, &why), "the hotspot lesson opens: " + why);
    QTest::mouseClick(primary, Qt::LeftButton);
    check(wait(settled) && wait([&] { return player->session().state() == Tutorial::Session::State::Active; }, 5000),
          "Start opens a fresh practice cube");
    wait([&] { return shell.viewport && shell.viewport->hasSnapshot(); }, 8000);
    rest();
    check(coach->capturing() && !coach->testAttribute(Qt::WA_TransparentForMouseEvents) && player->ringTarget() == player->targetRect("evolve.viewport"),
          "the hotspot quiz rings the viewport and captures its clicks");
    const int historyHot = int(shell.historyRecords.size());
    const QRect vpRect = player->targetRect("evolve.viewport");
    // A miss: the viewport's top left corner shows no model.
    const QPoint miss = vpRect.topLeft() + QPoint(8, 8);
    QTest::mouseClick(coach, Qt::LeftButton, {}, coach->mapFrom(&shell, miss));
    QTest::qWait(100);
    check(player->lastRegion() == "none" && card->feedbackState() == Tutorial::Card::Feedback::TryAgain
              && card->feedbackText().contains("model itself"),
          "a click beside the model is region none and explained: " + card->feedbackText());
    // A facet: the projected centroid of the largest published facet.
    QPoint hit;
    double area = 0;
    for (const auto &fc : shell.viewport->snapshot().facets) {
        QPointF p[3];
        bool ok = true;
        for (int i = 0; i < 3 && ok; ++i) ok = shell.viewport->projectPoint(fc.point[i], &p[i]);
        if (!ok) continue;
        const double a = qAbs((p[1].x() - p[0].x()) * (p[2].y() - p[0].y()) - (p[2].x() - p[0].x()) * (p[1].y() - p[0].y()));
        if (a > area) { area = a; hit = shell.viewport->mapTo(&shell, ((p[0] + p[1] + p[2]) / 3).toPoint()); }
    }
    QTest::mouseClick(coach, Qt::LeftButton, {}, coach->mapFrom(&shell, hit));
    QTest::qWait(100);
    check(player->lastRegion() == "free-surface" && player->quizPassed() && card->feedbackText().contains("The facets are the film"),
          QString("a click on a facet at %1,%2 is the free surface and passes").arg(hit.x()).arg(hit.y()));
    check(int(shell.historyRecords.size()) == historyHot, "the hotspot clicks sent nothing (History unchanged)");
    check(!coach->capturing(), "an answered hotspot no longer captures clicks");
    Verify::captureWindow(&shell, out, "hotspot");
    QTest::mouseClick(primary, Qt::LeftButton);
    check(wait([&] { return player->session().state() == Tutorial::Session::State::Finished; }, 2000), "Next completes the hotspot quiz");
    QTest::mouseClick(primary, Qt::LeftButton);

    // ---- Task 11: a choice blank in the Editor and a blank in the card -----------
    {
        QFile cube(":/tutorials/fixtures/cube.fe");
        cube.open(QIODevice::ReadOnly);
        QByteArray bytes = cube.readAll();
        bytes.replace("\r\n", "\n");
        const int at = bytes.indexOf("\nvertices\n");
        bytes.replace(at + 1, 8, "{{blank:section}}");
        QFile t(out.filePath("fixtures/cube-choice.fe"));
        t.open(QIODevice::WriteOnly);
        t.write(bytes);
    }
    const QString blankFile = out.filePath("coach-blanks.json");
    {
        QFile f(blankFile);
        f.open(QIODevice::WriteOnly);
        f.write(R"({"format_version": 2, "id": "coach-blanks", "title": "Coach blanks",
  "modules": ["choice", "card"],
  "library": {
    "choice": {"kind": "blank", "workspace": "Editor", "title": "The first section", "text": "Choose the section keyword.",
               "complete": "exercise.passed",
               "exercise": {"document": "fixtures/cube-choice.fe", "blanks": [
                 {"id": "section", "label": "the section keyword", "choices": ["nodes", "vertices"],
                  "check": {"type": "token", "accept": ["vertices"]},
                  "feedback": [{"answer": "nodes", "text": "Evolver calls points vertices."}]}]}},
    "card": {"kind": "quiz", "workspace": "Editor", "title": "Scale the energy", "text": "Energies are compared without units.",
             "quiz": {"type": "blank", "question": "Complete the scaling", "text": "E* = E / {{blank:len}}^2",
                      "explanation": "Lref = sqrt(a b).",
                      "blanks": [{"id": "len", "label": "the length scale", "check": {"type": "token", "accept": ["Lref"]},
                                  "feedback": [{"answer": "a", "text": "a alone is not the length scale."}]}]}}
  }})");
    }
    appSettings().remove("tutorials/progress");
    check(shell.openTutorial(blankFile, &why), "the blank lesson opens: " + why);
    QTest::mouseClick(primary, Qt::LeftButton);
    check(wait([&] { return player->exercise() && player->exercise()->alive(); }, 8000), "Start opens the practice copy with a choice blank");
    WorkspaceEvidence::settle(shell, 1);
    QTest::qWait(400);
    auto *box = player->exercise() ? player->exercise()->choiceBox(0) : nullptr;
    check(box && box->isVisible() && box->objectName() == "tutorialBlankChoice_section" && box->count() == 3,
          "the blank's slot shows a drop-down with its two choices");
    auto pick = [&](const QString &text) {
        const int row = box->findText(text);
        box->setFocus();
        box->setCurrentIndex(row);
        emit box->activated(row);   // as a choice in the popup does
        QTest::qWait(100);
    };
    if (box) pick("nodes");
    check(player->exercise()->answer(0) == "nodes", "choosing nodes writes it into the practice copy");
    QTest::mouseClick(primary, Qt::LeftButton);
    QTest::qWait(200);
    check(card->findChild<QLabel *>("tutorialCardCheckResult") && card->findChild<QLabel *>("tutorialCardCheckResult")->text().contains("vertices"),
          "Check answer explains the wrong choice: " + player->checkResult());
    // The Editor's own Undo takes the choice back.
    player->exercise()->editor()->undo();
    QTest::qWait(150);
    check(player->exercise()->answer(0).isEmpty() && box->currentIndex() == 0, "Undo in the Editor empties the slot and the drop-down");
    if (box) pick("vertices");
    QTest::mouseClick(primary, Qt::LeftButton);
    check(wait([&] { return player->exercisePassed(); }, 3000) && primary->text() == "Next", "the right choice passes the check");
    QTest::mouseClick(primary, Qt::LeftButton);
    check(wait([&] { return player->session().current() == 1; }, 3000), "Next completes the choice blank");
    rest();
    QLineEdit *len = nullptr;
    for (auto *e : card->findChildren<QLineEdit *>("tutorialCardBlank_len"))
        if (e->isVisible()) len = e;
    check(len != nullptr, "the card shows the formula with a field in its slot");
    if (len) {
        QTest::mouseClick(primary, Qt::LeftButton);
        QTest::qWait(60);
        check(card->feedbackState() == Tutorial::Card::Feedback::TryAgain && card->feedbackText().contains("is empty"),
              "an empty slot is reported: " + card->feedbackText());
        len->setFocus();
        QTest::keyClicks(len, "a");
        QTest::keyClick(len, Qt::Key_Return);
        QTest::qWait(60);
        check(card->feedbackText().contains("not the length scale"), "a wrong answer gets its feedback: " + card->feedbackText());
        len->clear();
        QTest::keyClicks(len, "Lref");
        QTest::mouseClick(primary, Qt::LeftButton);
        QTest::qWait(60);
        check(card->feedbackState() == Tutorial::Card::Feedback::Correct && card->feedbackText().contains("sqrt"),
              "Lref passes with the explanation");
        QTest::mouseClick(primary, Qt::LeftButton);
        check(wait([&] { return player->session().state() == Tutorial::Session::State::Finished; }, 2000), "the card blank completes the lesson");
        QTest::mouseClick(primary, Qt::LeftButton);
    }
    WorkspaceEvidence::userSwitch(shell, 0);

    // ---- Task 15: try it yourself -----------------------------------------------------
    const QString tryFile = out.filePath("coach-try.json");
    {
        QFile f(tryFile);
        f.open(QIODevice::WriteOnly);
        f.write(R"J({"format_version": 2, "id": "coach-try", "title": "Coach try",
  "practice": {"model": "fixtures/cube.fe"},
  "checkpoints": {"seed": "fixtures/cube.fe"},
  "modules": ["design", "evolve"],
  "library": {
    "design": {"kind": "try", "workspace": "Design", "title": "Set the tube", "text": "Set AR and th in Properties.",
               "try": {"goal": "AR = 1.5, th = 40, End drop active.",
                       "criteria": [{"label": "AR = 1.5", "value": "design:parameters.AR", "equals": 1.5, "tolerance": 1e-9,
                                     "wrong": "AR is {value}; select AR in the browser and set its Expression."},
                                    {"label": "th = 40", "value": "design:parameters.th", "equals": 40, "tolerance": 1e-9,
                                     "wrong": "th is {value}, the template's contact angle."},
                                    {"label": "End drop active", "value": "design:activeShape", "text": "End drop"}]},
               "success": "The tube is set."},
    "evolve": {"kind": "try", "workspace": "Evolve", "title": "Lower the energy", "text": "Run 10 iterations.",
               "target": "evolve.consoleInput", "solution": "go 10",
               "try": {"goal": "Run until the energy is below 5.2.", "checkpoint": "seed",
                       "criteria": [{"label": "E < 5.2", "value": "total_energy", "below": 5.2, "wrong": "The energy is {value}."},
                                    {"label": "a run finished", "event": "engine.runSucceeded"}]}}
  }})J");
    }
    {
        const QString design = out.filePath("elliptic-tube.fe");
        QFile::remove(design);
        QFile::copy(":/tutorials/fixtures/elliptic-tube.fe", design);
        QFile::setPermissions(design, QFile::permissions(design) | QFileDevice::WriteOwner);
        QString why2;
        WorkspaceEvidence::userSwitch(shell, 2);
        shell.openDesign(design, &why2, true);
        QTest::qWait(400);
    }
    appSettings().remove("tutorials/progress");
    check(shell.openTutorial(tryFile, &why), "the try lesson opens: " + why);
    QTest::mouseClick(primary, Qt::LeftButton);
    check(wait(settled) && wait([&] { return player->session().state() == Tutorial::Session::State::Active; }, 5000),
          "Start opens the practice cube");
    rest();
    if (player->hopping()) {
        QTest::mouseClick(primary, Qt::LeftButton);   // Go to Design
        WorkspaceEvidence::settle(shell, 2);
        rest();
    }
    auto *tryView = card->findChild<QWidget *>("tutorialTry");
    check(tryView && primary->text() == "Check my result", "the Design try shows its goal, three criteria and Check my result");
    QTest::mouseClick(primary, Qt::LeftButton);
    QTest::qWait(100);
    auto results = player->tryResults();
    check(player->tryChecked() && !player->tryPassed() && results.size() == 3 && results[0].state == Tutorial::CriterionResult::Fail
              && results[0].measured == "2" && results[0].message.contains("AR is 2") && results[1].measured == "30"
              && results[1].message.contains("th is 30") && results[2].state == Tutorial::CriterionResult::Pass,
          "with the template values AR and th fail and are named (AR " + (results.size() > 1 ? results[0].measured + ", th " + results[1].measured : QString()) + ")");
    check(card->feedbackState() == Tutorial::Card::Feedback::TryAgain && card->feedbackText().contains("Not yet") && primary->text() == "Check again",
          "the card says Not yet and offers Check again");
    // The learner edits Properties: AR, then th.
    auto setParameter = [&](const QString &name, const QString &value) {
        QTreeWidget *tree = nullptr;
        for (auto *t : shell.findChildren<QTreeWidget *>())
            if (t->isVisible() && !t->findItems(name, Qt::MatchExactly | Qt::MatchRecursive).isEmpty()) tree = t;
        auto *item = tree ? tree->findItems(name, Qt::MatchExactly | Qt::MatchRecursive).value(0) : nullptr;
        if (!item) return false;
        tree->scrollToItem(item);
        QTest::mouseClick(tree->viewport(), Qt::LeftButton, {}, tree->visualItemRect(item).center());
        QTest::qWait(300);
        QLineEdit *field = nullptr;
        for (auto *e : shell.findChildren<QLineEdit *>("designParameter_" + name))
            if (e->isVisible()) field = e;
        if (!field) {
            for (auto *e : shell.findChildren<QLineEdit *>("designParameter_" + name))
                for (QWidget *p = e; p; p = p->parentWidget())
                    if (auto *dock = qobject_cast<QDockWidget *>(p)) { dock->show(); dock->raise(); break; }
            QTest::qWait(300);
            for (auto *e : shell.findChildren<QLineEdit *>("designParameter_" + name))
                if (e->isVisible()) field = e;
        }
        if (!field) return false;
        field->setFocus();
        field->selectAll();
        QTest::keyClicks(field, value);
        QTest::keyClick(field, Qt::Key_Return);
        QTest::qWait(300);
        return true;
    };
    const int undoBefore = shell.designUndo.count();
    check(setParameter("AR", "1.5") && setParameter("th", "40"), "the learner sets AR 1.5 and th 40 in Properties");
    check(shell.designUndo.count() == undoBefore + 2, "two Design edits are on the Design Undo stack");
    rest();
    check(!player->tryChecked(), "a Design edit clears the earlier result (design.valueChanged)");
    QTest::mouseClick(primary, Qt::LeftButton);
    QTest::qWait(100);
    check(player->tryPassed() && card->feedbackState() == Tutorial::Card::Feedback::Correct && card->feedbackText().contains("The tube is set"),
          "Check my result passes and shows the success text");
    QTest::mouseClick(primary, Qt::LeftButton);
    check(wait([&] { return player->session().current() == 1; }, 2000), "Next completes the Design try (try.passed)");
    rest();
    if (player->hopping()) {
        QTest::mouseClick(primary, Qt::LeftButton);   // Go to Evolve
        WorkspaceEvidence::settle(shell, 0);
        rest();
    }
    QTest::mouseClick(primary, Qt::LeftButton);
    QTest::qWait(100);
    results = player->tryResults();
    check(results.size() == 2 && results[0].state == Tutorial::CriterionResult::Fail && results[0].measured == "6"
              && results[1].state == Tutorial::CriterionResult::Fail,
          "before a run the Evolve try fails with the energy 6 and no run");
    check(primary->text() == "Retry from seed", "a failed try with a checkpoint offers Retry from seed");
    const quint64 generationBefore = engine.stateGeneration;
    const QString seedCopy = player->checkpointCopy("seed");
    QTest::mouseClick(primary, Qt::LeftButton);
    check(wait(settled) && wait([&] { return engine.stateGeneration > generationBefore; }, 10000)
              && QFileInfo(shell.loadedModelPath) == QFileInfo(seedCopy) && seedCopy.contains("/checkpoints/"),
          QString("Retry reopens a fresh copy of the seed (%1, generation %2 -> %3)").arg(QFileInfo(seedCopy).fileName())
              .arg(generationBefore).arg(engine.stateGeneration));
    check(player->session().help(1).retries == 1 && !player->tryChecked(), "the retry is counted and the result cleared");
    // A late snapshot: a run stopped through the pill, then Retry at once.
    rest();
    check(shell.dispatch("go 1000000", "Console"), "the learner starts a long run");
    check(wait([&] { return player->runningPill(); }, 3000), "the running pill appears");
    QTest::mouseClick(player->pill()->actionButton(), Qt::LeftButton);
    check(wait([&] { return !player->runningPill() && card->isVisible(); }, 30000), "Stop ends the run and the card returns");
    const quint64 stoppedGeneration = engine.stateGeneration;
    check(primary->text() == "Check my result", "after the stopped run the try is unchecked");
    QTest::mouseClick(primary, Qt::LeftButton);   // a check of the stopped run's snapshot
    QTest::qWait(100);
    results = player->tryResults();
    note("stopped run: E " + (results.isEmpty() ? QString() : results[0].measured) + ", run criterion "
         + (results.size() > 1 ? QString::number(int(results[1].state)) : QString()));
    check(!player->tryPassed() && results.size() == 2 && results[1].state == Tutorial::CriterionResult::Fail,
          "a stopped run does not satisfy the run criterion, so the step does not pass");
    QTest::mouseClick(primary, Qt::LeftButton);   // Retry from seed, before anything else is published
    QTest::mouseClick(primary, Qt::LeftButton);   // Check at once
    results = player->tryResults();
    note(QString("check right after Retry: generation %1 (stopped run %2), E state %3 %4")
             .arg(engine.stateGeneration).arg(stoppedGeneration).arg(results.isEmpty() ? -1 : int(results[0].state))
             .arg(results.isEmpty() ? QString() : results[0].measured + " " + results[0].message));
    note("note after that check: " + player->tryNote());
    // Either the check is refused while the reopen's load runs, or it reads
    // no value from before the fresh copy: never a pass on the old snapshot.
    check(!player->tryPassed()
              && ((results.isEmpty() && player->tryNote().contains("still running"))
                  || (!results.isEmpty() && results[0].state != Tutorial::CriterionResult::Pass)),
          "a check right after Retry does not pass on the old run's snapshot");
    check(wait(settled) && wait([&] { return engine.stateGeneration > stoppedGeneration; }, 10000), "the fresh seed copy is published");
    rest();
    // Show me fills the console input and sends nothing.
    const int historyShow = int(shell.historyRecords.size());
    QWidget *showMe = nullptr;
    for (int i = 0; i < 3; ++i)
        if (auto *b = card->findChild<QPushButton *>(QString("tutorialCardHelp%1").arg(i)); b && b->isVisible() && b->text() == "Show me") showMe = b;
    check(showMe != nullptr, "Show me is offered");
    if (showMe) QTest::mouseClick(showMe, Qt::LeftButton);
    QTest::qWait(200);
    auto *consoleInput = shell.findChild<QLineEdit *>("consoleInput");
    check(consoleInput && consoleInput->text() == "go 10" && int(shell.historyRecords.size()) == historyShow,
          "Show me types go 10 into the console input and sends nothing (History unchanged)");
    // The learner presses Enter.
    consoleInput->setFocus();
    QTest::keyClick(consoleInput, Qt::Key_Return);
    check(wait([&] { return int(shell.historyRecords.size()) == historyShow + 1; }, 3000) && wait(settled, 30000), "Enter sends go 10");
    QTest::qWait(300);
    rest();
    QTest::mouseClick(primary, Qt::LeftButton);
    QTest::qWait(100);
    results = player->tryResults();
    const QString energy = engine.stateValues.value("total_energy").toString();
    check(player->tryPassed() && results.size() == 2 && results[0].state == Tutorial::CriterionResult::Pass
              && results[1].state == Tutorial::CriterionResult::Pass,
          "after the learner's go 10 the try passes: E " + (results.isEmpty() ? QString() : results[0].measured));
    // A fresh CLI replay of the same commands, 10 digits.
    const QString cli = QFileInfo(engine.executablePath()).dir().filePath("evolver.exe");
    QProcess replay;
    replay.setWorkingDirectory(QFileInfo(seedCopy).path());
    replay.start(cli, {seedCopy});
    replay.write("g 10\nprint total_energy\nq\nq\n");
    replay.closeWriteChannel();
    replay.waitForFinished(60000);
    const QString printed = QString::fromLocal8Bit(replay.readAllStandardOutput());
    QRegularExpression last("Enter command:\\s*([-+0-9.eE]+)\\s*\\n");
    QString cliEnergy;
    for (auto it = last.globalMatch(printed); it.hasNext();) cliEnergy = it.next().captured(1);
    const double a = energy.toDouble(), b = cliEnergy.toDouble();
    note("published " + energy + ", CLI " + cliEnergy + " (" + cli + ")");
    check(!cliEnergy.isEmpty() && qAbs(a - b) <= 1e-10 * qMax(1.0, qAbs(b)), "the passing energy equals a fresh CLI replay to 10 digits");
    QTest::mouseClick(primary, Qt::LeftButton);
    check(wait([&] { return player->session().state() == Tutorial::Session::State::Finished; }, 2000), "Next completes the Evolve try");
    note("recap: " + QString(card->textLabel()->text()).replace("<br>", " | "));
    check(card->textLabel()->text().contains("Lower the energy — with help, after 2 retries"),
          "the recap marks the retried try");
    QTest::mouseClick(primary, Qt::LeftButton);

    // ---- D-297 Task 23: known steps, and what comes next ------------------------
    {
        const QString path = out.filePath("known.json");
        QFile f(path);
        if (f.open(QIODevice::WriteOnly)) {
            f.write(R"({"format_version":3,"id":"verify-known","title":"Known","skills":["search-actions"],
              "modules":["one","group","last"],"library":{
                "one":{"kind":"read","title":"One","text":"x","skip_if":["run-iterations"]},
                "group":{"skip_if":["predict-energy"],"steps":[
                  {"id":"a","kind":"read","workspace":"Editor","title":"A","text":"x"},{"id":"b","kind":"read","title":"B","text":"x"}]},
                "last":{"kind":"read","title":"Last","text":"x","skill":"switch-workspaces","skip_if":["run-iterations"]}
              }})");
            f.close();
        }
        auto &skills = Learn::progress();
        for (const char *s : {"run-iterations", "predict-energy", "search-actions", "switch-workspaces"}) skills.forget(s);
        auto button = [&](const char *name) {
            auto *b = card->findChild<QPushButton *>(name);
            return b && b->isVisible() ? b : nullptr;
        };
        auto at = [&](int step) { return player->session().state() == Tutorial::Session::State::Active && player->session().current() == step; };
        auto click = [&](QPushButton *b) {
            if (!b) return false;
            QTest::mouseClick(b, Qt::LeftButton);
            QTest::qWait(50);
            return true;
        };
        auto begin = [&] { return shell.openTutorial(path, &why) && click(primary) && at(0); };
        check(begin() && !button("coachSkip") && primary->text() == "Next", "an unknown skill offers no Skip: " + why);
        player->close();
        skills.learn("run-iterations", "verify");
        skills.learn("predict-energy", "verify");
        check(begin() && button("coachSkip") && card->feedbackText().contains("You already know this") && primary->text() == "Do it anyway",
              "a known step says so and offers Skip and Do it anyway: " + card->feedbackText());
        Verify::captureWindow(&shell, out, "known-step");
        check(click(button("coachSkip")) && at(1) && player->session().skipped(0) && !player->session().completed(0), "Skip passes the step, not done");
        check(button("coachSkip") && card->feedbackText().contains("2 steps") && primary->text() == "Do it anyway",
              "a known group is offered as a whole, before any change of workspace: " + card->feedbackText());
        check(click(button("coachSkip")) && at(3) && player->session().skipped(1) && player->session().skipped(2), "Skip passes the whole group");
        check(click(primary) && at(3) && !button("coachSkip") && primary->text() == "Finish", "Do it anyway shows the step as usual");
        check(click(primary) && player->session().state() == Tutorial::Session::State::Finished, "and it completes as usual");
        const QString recap = card->textLabel()->text();
        check(recap.contains("One — skipped, known") && recap.contains("Last — independently") && recap.contains("3 skipped, known"),
              "the last card says skipped, known: " + recap);
        check(recap.contains("Skills from this tutorial") && recap.contains("switch between them") && recap.contains("find any operation by name")
                  && !recap.contains("predict how") && skills.knows("switch-workspaces"), "it names the skills shown, not the skipped ones");
        const auto *next = Learn::bundled().after("verify-known", skills.finishedIds());
        check(next && button("coachNextLesson") && button("coachNextLesson")->text().contains(QString(next->title).replace('&', "&&")) && button("coachBackToLearn"),
              "it offers the next tutorial and Back to Learn");
        Verify::captureWindow(&shell, out, "last-card-next");
        const QString nextId = next ? next->id : QString();
        check(click(button("coachNextLesson")) && !player->active() && wait([&] { return shell.learnWindow && shell.learnWindow->isVisible(); }, 3000)
                  && shell.learnWindow->currentId() == nextId, "Next opens Learn at that tutorial: " + nextId);
        if (shell.learnWindow) shell.learnWindow->close();
        // The Tutorial panel offers the same.
        player->setPresentation("panel");
        check(shell.openTutorial(path, &why) && player->start(), "the lesson opens in the Tutorial panel");
        auto *skip = shell.findChild<QPushButton *>("tutorialContextButton"), *anyway = shell.findChild<QPushButton *>("tutorialSkipAnyway");
        auto *goOn = shell.findChild<QPushButton *>("tutorialContinue");
        check(skip && anyway && goOn && !skip->isHidden() && skip->text() == "Skip" && !anyway->isHidden() && goOn->isHidden(), "the panel offers Skip and Do it anyway");
        if (skip) skip->click();
        check(at(1), "the panel's Skip passes the step");
        if (anyway) anyway->click();
        check(at(1) && anyway && anyway->isHidden() && player->skipOffer() == 0, "the panel's Do it anyway keeps the step");
        player->close();
        player->setPresentation("coach");
        for (const char *s : {"run-iterations", "predict-energy", "search-actions", "switch-workspaces"}) skills.forget(s);
        skills.reset("verify-known");
    }

    log << (passed ? "RESULT PASS\n" : "RESULT FAIL\n");
    return passed ? 0 : 1;
}
