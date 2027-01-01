// Guided tutorials, overlay coach (overlay-coach-plan.md milestone 9, D-251):
// the Problem 5 lesson played from Start in a real window against the real
// engine, with the learner's controls only.
//
//   1. Tour, the ellipse quiz (one wrong answer first), the Design try (fails
//      with the template's AR 2 and th 30, passes after AR 1.5 and th 40 in
//      Properties), Detach.
//   2. The four-blank exercise: gap_constant 0 first (the gap explanation),
//      then the right answers; the disposable engine check passes.
//   3. The pin_axis quiz on line 1699; Apply and open Evolve with the checked copy.
//   4. The solve try: g 10 first gives Not yet with the seed V* named; Retry
//      from seed reopens a fresh copy; fluid_solve, report, Check passes and
//      E* agrees with planning/gui/validation/tutorial-coach/p5-reference.txt.
//   5. The Lref quiz (0.941, then 0.97007); the hotspot (free surface, then a
//      contact-line edge found by projecting a published constraint edge).
//   6. The recap lists every step.
// Run at 100% and with QT_SCALE_FACTOR=2.
#include "engine.h"
#include "appsettings.h"
#include "shell.h"
#include "modelhistory.h"
#include "tutorial/card.h"
#include "tutorial/coach.h"
#include "tutorial/player.h"
#include "tutorial/exerciseview.h"
#include "ide/editorworkspace.h"
#include "ide/feeditor.h"
#include "verifycapture.h"
#include "verify_workspacecommon.h"
#include "viewport.h"
#include <QAbstractButton>
#include <QComboBox>
#include <QDir>
#include <QDockWidget>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QLabel>
#include <QLineF>
#include <QLineEdit>
#include <QPushButton>
#include <QSettings>
#include <QTextStream>
#include <QTreeWidget>
#include <QWindow>
#include <QtTest/QTest>

namespace {
// planning/gui/validation/tutorial-coach/p5-reference.txt: the CLI replay of
// the seed with fluid_solve (bin/evolver.exe, 2.70a).
constexpr double referenceEstar = 0.2935424927;
// fluid_solve stops before the minimum, and where it stops depends on rounding:
// a change of 1e-14 in V* moves E* by up to 3e-8 (FIX-475). The minimum on the
// same mesh, from repeated solve commands, is 0.2935383, 4.2e-6 lower.
constexpr double referenceScatter = 1e-7, equilibriumEstar = 0.2935383, stoppingGap = 1e-5;
constexpr double aa = 1.1880891049665099, bb = 0.7920594033107907;
} // namespace

int verifyTutorialP5(Shell &shell, Engine &engine, const QString &directory)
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
        return ok;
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
    // D-269: History saves the result of fluid_solve with a hidden dump right after it.
    auto settled = [&] { return engine.ready && !engine.busy() && engine.inputContext().isEmpty() && engine.haveState &&
                                !(shell.modelHistory && shell.modelHistory->settling()); };
    auto rect = [](const QRect &r) { return QString("%1,%2 %3x%4").arg(r.x()).arg(r.y()).arg(r.width()).arg(r.height()); };
    auto *player = shell.tutorial;

    check(wait(settled), "real engine ready with the start model");
    shell.resize(1600, 960);
    QTest::qWait(400);
    check(shell.isVisible() && shell.windowHandle() && shell.windowHandle()->isExposed(), "real Qt window exposed");
    const QString scale = qEnvironmentVariable("QT_SCALE_FACTOR");
    note(QString("device pixel ratio %1, QT_SCALE_FACTOR=%2").arg(shell.devicePixelRatioF()).arg(scale.isEmpty() ? QString("(unset)") : scale));
    shell.buildEditorWorkspace();
    if (!player || !player->card() || !shell.editorWorkspace) { log << "RESULT FAIL\n"; return 1; }
    auto *ws = shell.editorWorkspace;
    ws->askYesNo = [](const QString &) { return true; };
    shell.confirmDiscard = [](const QString &) { return true; };
    player->practiceRoot = out.filePath("practice");
    QDir(player->practiceRoot).removeRecursively();
    const Tutorial::PresentationScope presentation("coach");
    appSettings().remove("tutorials/progress");
    qunsetenv("EVOLVER_TUTORIAL_REDUCE_MOTION");
    auto *card = player->card();
    auto *coach = player->overlay();
    auto *primary = card->primaryButton();
    auto current = [&] { return player->session().current(); };
    auto rest = [&] {
        return wait([&] {
            return !player->settling() && !coach->animating() && card->isVisible()
                   && card->geometry().topLeft() == player->cardPlacement().rect.topLeft();
        }, 3000);
    };
    // A step in another workspace offers Go to W on the card; the learner takes it.
    auto arrive = [&](int workspace) {
        rest();
        if (player->hopping()) {
            QTest::mouseClick(primary, Qt::LeftButton);
            WorkspaceEvidence::settle(shell, workspace);
        }
        QTest::qWait(200);
        rest();
        // A target out of view: the card offers Show target, as a learner would take it.
        if (primary->text() == "Show target") {
            QTest::mouseClick(primary, Qt::LeftButton);
            QTest::qWait(300);
            rest();
        }
    };
    auto next = [&](int step) {
        QTest::mouseClick(primary, Qt::LeftButton);
        return wait([&] { return current() == step; }, 5000);
    };
    auto choice = [&](int i) -> QAbstractButton * {
        for (auto *b : card->findChildren<QAbstractButton *>(QString("tutorialQuizChoice_%1").arg(i)))
            if (b->isVisible()) return b;
        return nullptr;
    };
    auto answer = [&](int pick) {
        if (auto *b = choice(pick)) QTest::mouseClick(b, Qt::LeftButton);
        QTest::mouseClick(primary, Qt::LeftButton);
        QTest::qWait(80);
        return card->feedbackText();
    };
    auto consoleSend = [&](const QString &command) {
        auto *input = shell.findChild<QLineEdit *>("consoleInput");
        if (!input || !input->isVisible()) return false;
        input->setFocus();
        input->clear();
        QTest::keyClicks(input, command);
        QTest::keyClick(input, Qt::Key_Return);
        return true;
    };

    // ---- Start -------------------------------------------------------------
    QString why;
    check(shell.openTutorial(":/tutorials/p5-elliptic/lesson.json", &why), "the Problem 5 lesson opens and validates " + why);
    check(card->isVisible() && primary->text().startsWith("Start"), "the introduction offers Start: " + primary->text());
    QTest::mouseClick(primary, Qt::LeftButton);
    check(wait([&] { return player->session().state() == Tutorial::Session::State::Active && current() == 1; }, 8000)
              || wait([&] { return current() == 0 && player->session().state() == Tutorial::Session::State::Active; }, 100),
          "Start opens the practice design");
    if (current() == 0) next(1);   // the reading step's Continue, if Start only began the lesson
    const QString designCopy = player->practiceDesignCopy();
    check(QFileInfo(shell.designPath) == QFileInfo(designCopy) && designCopy.contains("elliptic-tube"),
          "Design shows the practice copy of the tube " + QDir::toNativeSeparators(designCopy));

    // ---- 2. Tour -------------------------------------------------------------
    arrive(2);
    check(current() == 1 && card->stepLabel()->text().contains("TOUR"), "step 2 is the tour: " + card->stepLabel()->text());
    Verify::captureWindow(&shell, out, "step02-tour");
    int stops = 0;
    while (primary->text() == "Next" && stops < 8) {
        QTest::mouseClick(primary, Qt::LeftButton);
        rest();
        ++stops;
    }
    check(stops == 4 && primary->text() == "Finish tour", QString("four Next clicks reach the fifth stop, Finish tour (%1)").arg(stops));
    check(next(2), "Finish tour completes the tour (tour.finished)");

    // ---- 3. Ellipse quiz -------------------------------------------------------
    arrive(2);
    QString fb = answer(0);
    check(card->feedbackState() == Tutorial::Card::Feedback::TryAgain && fb.contains("perimeter would grow"),
          "gets longer: Try again with its explanation: " + fb);
    fb = answer(1);
    check(card->feedbackState() == Tutorial::Card::Feedback::Correct && fb.contains("0.79206"), "gets shorter: Correct: " + fb);
    check(next(3), "Next completes the quiz (quiz.passed)");

    // ---- 4. Design try -----------------------------------------------------------
    arrive(2);
    check(primary->text() == "Check my result", "the Design try offers Check my result");
    QTest::mouseClick(primary, Qt::LeftButton);
    QTest::qWait(100);
    auto results = player->tryResults();
    check(!player->tryPassed() && results.size() == 3 && results[0].state == Tutorial::CriterionResult::Fail
              && results[1].state == Tutorial::CriterionResult::Fail && results[1].message.contains("th is 30")
              && results[2].state == Tutorial::CriterionResult::Pass,
          "with the template values AR and th fail, th 30 named: "
              + (results.size() > 1 ? results[0].message + " | " + results[1].message : QString()));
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
    check(setParameter("AR", "3/2") && setParameter("th", "20 + 20"), "the learner enters equivalent expressions for AR and th in Properties");
    rest();
    QTest::mouseClick(primary, Qt::LeftButton);
    QTest::qWait(100);
    Verify::captureWindow(&shell, out, "step04-try");
    check(player->tryPassed() && card->feedbackState() == Tutorial::Card::Feedback::Correct,
          "Check my result passes: " + card->feedbackText());
    check(next(4), "Next completes the Design try (try.passed)");

    // ---- 5. Detach ---------------------------------------------------------------
    arrive(2);
    QAbstractButton *detach = nullptr;
    auto findDetach = [&] {
        for (auto *b : shell.findChildren<QAbstractButton *>("designStudy_detach"))
            if (b->isVisible() && b->isEnabled()) return b;
        return static_cast<QAbstractButton *>(nullptr);
    };
    if (!(detach = findDetach())) {
        if (auto *study = shell.findChild<QDockWidget *>("designStudyDock")) { study->show(); study->raise(); }
        QTest::qWait(400);
        detach = findDetach();
    }
    if (detach) QTest::mouseClick(detach, Qt::LeftButton);
    check(detach && wait([&] { return current() == 5; }, 8000), "Detach in the Study panel completes the step (design.detachedDocumentOpened)");

    // ---- 6. The four blanks --------------------------------------------------------
    arrive(1);
    check(wait([&] { return player->exercise() && player->exercise()->alive(); }, 8000), "the exercise opens the practice copy");
    auto *view = player->exercise();
    auto *ed = view ? view->editor() : nullptr;
    if (!view || !ed) { log << "RESULT FAIL\n"; return 1; }
    check(view->ranges().size() == 4 && QFileInfo(player->exerciseDocument()).fileName().startsWith("p5-enddrop-exercise"),
          "four empty slots in " + QFileInfo(player->exerciseDocument()).fileName());
    QTest::qWait(300);
    view->select(1);
    QTest::qWait(200);
    auto *box = view->choiceBox(1);
    check(box && box->isVisible() && box->count() == 3, "gap_constant shows a drop-down with 0 and 1");
    auto pick = [&](const QString &text) {
        const int row = box->findText(text);
        box->setFocus();
        box->setCurrentIndex(row);
        emit box->activated(row);   // as a choice in the popup does
        QTest::qWait(100);
    };
    auto type = [&](int blank, const QString &text) {
        view->select(blank);
        QTest::qWait(50);
        QTest::keyClicks(ed, text);
        QTest::qWait(80);
    };
    // Move the caret away before each click. The far side of the displayed
    // blank extends over ordinary source text.
    const QStringList angleInputs = {"40", "4e1", "40.0"};
    for (int i = 0; i < angleInputs.size(); ++i) {
        view->select(0);
        if (i > 0) QTest::keyClick(ed, Qt::Key_Backspace);
        QTest::keyClick(ed, Qt::Key_Home);
        const QRect slot = view->rect(0);
        if (!check(!slot.isEmpty(), "the empty contact-angle slot is visible")) return 1;
        const int x = i == 0 ? slot.left() + 1 : i == 1 ? slot.center().x() : slot.right() - 1;
        QTest::mouseClick(view->viewport(), Qt::LeftButton, {}, QPoint(x, slot.center().y()));
        QTest::keyClicks(ed, angleInputs[i]);
        QTest::qWait(80);
        if (!check(view->answer(0) == angleInputs[i], "clicking inside the slot records " + angleInputs[i])) return 1;
    }
    view->select(1);
    if (box) pick("0");
    type(2, "(bb * aa)");
    type(3, "1/2");
    rest();
    check(view->rect(0).isEmpty() && primary->text() == "Check answer" && primary->isEnabled(),
          "Check answer remains available at the last blank, with the contact angle scrolled away");
    note("answers: " + view->answers().join(" | ") + "; primary " + primary->text());
    QTest::mouseClick(primary, Qt::LeftButton);
    QTest::qWait(300);
    wait([&] { return !player->checkRunning() && !player->checkResult().startsWith("Checking"); }, 90000);
    check(!player->exercisePassed() && player->checkResult().contains("curved wall"),
          "gap_constant 0 is explained: " + player->checkResult());
    if (box) pick("1");
    type(0, "41.0");
    QTest::mouseClick(primary, Qt::LeftButton);
    const bool wrongAngle = wait([&] { return !player->checkRunning() && player->checkResult().contains("th = 41"); }, 30000);
    check(wrongAngle && !player->exercisePassed(), "the engine rejects a valid expression with the wrong angle: " + player->checkResult());
    type(0, "40.0");
    QTest::mouseClick(primary, Qt::LeftButton);
    QTest::qWait(100);
    const bool exercisePassed = wait([&] { return !player->checkRunning() && player->exercisePassed() && !player->checkResult().startsWith("Checking"); }, 120000);
    check(exercisePassed, "equivalent expressions pass in the disposable engine: " + player->checkResult());
    Verify::captureWindow(&shell, out, "step06-blanks");
    check(next(6), "Next completes the exercise (exercise.passed)");

    // ---- 7. pin_axis quiz on line 1699 ---------------------------------------------
    arrive(1);
    // Line 1699 is far below the blanks: the card offers Show target, which scrolls to it.
    note("line quiz primary: " + primary->text());
    if (primary->text() == "Show target") {
        QTest::mouseClick(primary, Qt::LeftButton);
        QTest::qWait(300);
        rest();
    }
    const QRect line = player->targetRect("editor.line:1699");
    check(line.isValid() && line.height() < 80 && player->ringTarget() == line,
          "Show target scrolls to editor.line:1699 and rings that one line: " + rect(line));
    fb = answer(1);
    check(card->feedbackState() == Tutorial::Card::Feedback::TryAgain && fb.contains("body target"), "change its volume: Try again: " + fb);
    fb = answer(0);
    check(card->feedbackState() == Tutorial::Card::Feedback::Correct && fb.contains("zero mode"), "slide along the tube: Correct: " + fb);
    check(next(7), "Next completes the pin_axis quiz");

    // ---- 8. Apply and open Evolve ------------------------------------------------------
    arrive(1);
    const int practiceTab = ws->indexOfPath(player->checkedPractice());
    if (practiceTab >= 0) ws->setCurrent(practiceTab);
    QTest::qWait(200);
    auto *apply = shell.findChild<QAbstractButton *>("ideApplyOpenEvolve");
    const quint64 generationApply = engine.stateGeneration;
    if (apply && apply->isVisible() && apply->isEnabled()) QTest::mouseClick(apply, Qt::LeftButton);
    check(wait([&] { return current() == 8; }, 60000) && wait(settled, 60000) && engine.stateGeneration > generationApply,
          "Apply and open Evolve loads the checked copy (evolve.appliedPracticeShown)");
    note("loaded " + QDir::toNativeSeparators(shell.loadedModelPath) + QString(", %1 published facets")
             .arg(shell.viewport ? shell.viewport->snapshot().facets.size() : -1));
    check(QFileInfo(shell.loadedModelPath) == QFileInfo(player->checkedPractice()), "the live session holds the checked practice copy");

    // ---- 9. Solve try ------------------------------------------------------------------
    arrive(0);
    check(primary->text() == "Check my result", "the solve try offers Check my result");
    check(consoleSend("g 10") && wait(settled, 120000), "the learner runs g 10 instead of fluid_solve");
    QTest::qWait(300);
    rest();
    QTest::mouseClick(primary, Qt::LeftButton);
    QTest::qWait(100);
    results = player->tryResults();
    note("after g 10: " + (results.size() == 3 ? results[0].measured + " / " + results[1].measured + " / " + results[0].message : player->tryNote()));
    check(!player->tryPassed() && results.size() == 3 && results[0].state == Tutorial::CriterionResult::Fail
              && results[0].message.contains("0.4905") && results[2].state == Tutorial::CriterionResult::Fail,
          "Not yet: V* fails with the seed value named and no fluid_solve");
    check(primary->text() == "Retry from seed", "a failed try offers Retry from seed");
    const quint64 generationRetry = engine.stateGeneration;
    const QString seedCopy = player->checkpointCopy("seed");
    QTest::mouseClick(primary, Qt::LeftButton);
    check(wait(settled, 60000) && wait([&] { return engine.stateGeneration > generationRetry; }, 30000)
              && QFileInfo(shell.loadedModelPath) == QFileInfo(seedCopy),
          "Retry reopens a fresh copy of the seed: " + QFileInfo(seedCopy).fileName());
    rest();
    QElapsedTimer solveClock;
    solveClock.start();
    check(consoleSend("fluid_solve") && wait([&] { return !settled(); }, 5000), "the learner sends fluid_solve");
    const bool solved = wait(settled, 600000);
    check(solved, QString("fluid_solve finishes (%1 s)").arg(solveClock.elapsed() / 1000.0, 0, 'f', 1));
    check(consoleSend("report") && wait(settled, 60000), "the learner sends report");
    QTest::qWait(400);
    rest();
    QTest::mouseClick(primary, Qt::LeftButton);
    QTest::qWait(100);
    results = player->tryResults();
    Verify::captureWindow(&shell, out, "step09-solve");
    note("solve: " + (results.size() == 3 ? results[0].measured + " / " + results[1].measured : player->tryNote()));
    check(player->tryPassed() && card->feedbackState() == Tutorial::Card::Feedback::Correct, "Check my result passes after fluid_solve");
    const double energy = engine.stateValues.value("total_energy").toString().toDouble();
    const double estar = energy / (aa * bb);
    note(QString("published total_energy %1, E* %2, reference %3").arg(energy, 0, 'g', 17).arg(estar, 0, 'g', 12).arg(referenceEstar, 0, 'g', 10));
    check(qAbs(estar - referenceEstar) <= referenceScatter, "E* equals the CLI reference (p5-reference.txt) to 1e-7, the scatter from rounding");
    check(estar >= equilibriumEstar && estar - equilibriumEstar <= stoppingGap, "E* is above the converged minimum by at most 1e-5");
    check(next(9), "Next completes the solve try");

    // ---- 10. Lref numeric -----------------------------------------------------------
    arrive(0);
    QLineEdit *numberField = nullptr;
    for (auto *e : card->findChildren<QLineEdit *>("tutorialQuizNumber"))
        if (e->isVisible()) numberField = e;
    check(numberField != nullptr, "the numeric quiz shows its field");
    if (numberField) {
        numberField->setFocus();
        QTest::keyClicks(numberField, "0.941");
        QTest::keyClick(numberField, Qt::Key_Return);
        QTest::qWait(80);
        check(card->feedbackState() == Tutorial::Card::Feedback::TryAgain && card->feedbackText().contains("square root"),
              "0.941 gets its feedback: " + card->feedbackText());
        numberField->clear();
        QTest::keyClicks(numberField, "0.97007");
        QTest::mouseClick(primary, Qt::LeftButton);
        QTest::qWait(80);
        check(card->feedbackState() == Tutorial::Card::Feedback::Correct, "0.97007 is correct");
    }
    check(next(10), "Next completes the Lref quiz");

    // ---- 11. Hotspot -----------------------------------------------------------------
    arrive(0);
    wait([&] { return shell.viewport && shell.viewport->hasSnapshot(); }, 8000);
    rest();
    check(coach->capturing(), "the hotspot quiz captures viewport clicks");
    const auto &scene = shell.viewport->snapshot();
    QPoint surface, contact, besideContact;
    double area = 0;
    for (const auto &fc : scene.facets) {
        QPointF p[3];
        bool ok = true;
        for (int i = 0; i < 3 && ok; ++i) ok = shell.viewport->projectPoint(fc.point[i], &p[i]);
        if (!ok) continue;
        const double a = qAbs((p[1].x() - p[0].x()) * (p[2].y() - p[0].y()) - (p[2].x() - p[0].x()) * (p[1].y() - p[0].y()));
        const QPoint c = shell.viewport->mapTo(&shell, ((p[0] + p[1] + p[2]) / 3).toPoint());
        if (a > area && shell.tutorialRegionAt("evolve.viewport", c) == "free-surface") { area = a; surface = c; }
    }
    int contactEdges = 0;
    auto tryEdge = [&](const double *a, const double *b, qint32 type) {
        const qint32 rim = EvolverDisplay::constraintEdge | EvolverDisplay::singleEdge | EvolverDisplay::boundaryEdge;
        if (!(type & rim) || (type & EvolverDisplay::fixedEdge)) return;
        ++contactEdges;
        if (!besideContact.isNull()) return;
        QPointF start, end;
        if (!shell.viewport->projectPoint(a, &start) || !shell.viewport->projectPoint(b, &end)) return;
        const QLineF edge(start, end);
        if (qFuzzyIsNull(edge.length())) return;
        const QPointF normal = edge.normalVector().unitVector().p2() - start;
        const QPointF mid = edge.center();
        const auto regionAt = [&](const QPointF &pixel) {
            return shell.tutorialRegionAt("evolve.viewport", shell.viewport->mapTo(&shell, pixel.toPoint()));
        };
        if (regionAt(mid) == "contact-line" && regionAt(mid + 4 * normal) == "contact-line"
            && regionAt(mid - 4 * normal) == "contact-line") {
            contact = shell.viewport->mapTo(&shell, mid.toPoint());
            besideContact = shell.viewport->mapTo(&shell, (mid + 4 * normal).toPoint());
        }
    };
    for (const auto &e : scene.edges) tryEdge(e.point[0], e.point[1], e.type);
    for (const auto &f : scene.facets)
        for (int i = 0; i < 3; ++i) tryEdge(f.point[i], f.point[(i + 1) % 3], f.edgeType[i]);
    note(QString("%1 published contact-line segments (constraint or rim edges); free surface at %2,%3; contact line at %4,%5")
             .arg(contactEdges).arg(surface.x()).arg(surface.y()).arg(contact.x()).arg(contact.y()));
    check(!surface.isNull() && !contact.isNull(), "the hotspot recognizes the free surface, the contact line and points on both sides of the line");
    QTest::mouseClick(coach, Qt::LeftButton, {}, coach->mapFrom(&shell, surface));
    QTest::qWait(100);
    check(player->lastRegion() == "free-surface" && card->feedbackState() == Tutorial::Card::Feedback::TryAgain
              && card->feedbackText().contains("free surface"),
          "a free-surface click: Try again with its explanation: " + card->feedbackText());
    QTest::mouseClick(coach, Qt::LeftButton, {}, coach->mapFrom(&shell, besideContact));
    QTest::qWait(100);
    check(player->lastRegion() == "contact-line" && player->quizPassed(), "a click four pixels beside the contact line passes");
    Verify::captureWindow(&shell, out, "step11-hotspot");
    check(next(11), "Next completes the hotspot quiz");

    // ---- 12. Recap ---------------------------------------------------------------------
    rest();
    QTest::mouseClick(primary, Qt::LeftButton);
    check(wait([&] { return player->session().state() == Tutorial::Session::State::Finished; }, 3000), "the recap finishes the lesson");
    const QString recap = card->textLabel()->text();
    note("recap: " + QString(recap).replace("<br>", " | "));
    QStringList missing;
    for (const auto &s : player->session().lesson().steps)
        if (s.kind != "read" && s.kind != "recap" && !recap.contains(s.title.toHtmlEscaped()) && !recap.contains(s.title)) missing << s.title;
    check(missing.isEmpty(), "the recap lists every step" + (missing.isEmpty() ? QString() : ": missing " + missing.join(", ")));
    Verify::captureWindow(&shell, out, "step12-recap");
    QTest::mouseClick(primary, Qt::LeftButton);

    log << (passed ? "RESULT PASS\n" : "RESULT FAIL\n");
    return passed ? 0 : 1;
}
