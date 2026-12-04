// Guided tutorials, milestone 5 (planning/gui/tutorial-preview/tutorial-system-plan.md):
// independent practice and author tools in the real window, against the real
// engine.
//
//   1. Predict, run, explain (evolve-predict): a Run before a prediction does
//      not count; a wrong prediction shows the published before and after
//      energies and the discussion; a retry that matches completes on
//      Continue; the energies equal an independent CLI run; Hint then the
//      manual link; a refine predicted "unchanged". No print or recalc is sent.
//   2. Diagnose and repair (editor-repair): Show the problem selects the
//      Editor's Problems entry and goes to its line; an unrepaired check is
//      "try again" with the engine's message; the repaired copy passes in the
//      disposable engine; the live session is untouched.
//   3. Transfer (evolve-transfer): guided refine and run, then a challenge with
//      nothing outlined: an operation out of order resets it, a second refine
//      breaks it, a fresh load of the practice copy restarts it, and two runs
//      of five complete it.
//   4. The recap classes each step (independent, hint, manual, revealed).
//   5. Author tools: the catalog view lists the loader's catalog; Validate and
//      preview names the file, module, step and field of a fault, then
//      previews a valid lesson from its last step with the practice model and
//      saves no progress.
#include "engine.h"
#include "shell.h"
#include "tutorial/catalogview.h"
#include "tutorial/exerciseview.h"
#include "tutorial/lesson.h"
#include "tutorial/player.h"
#include "verifycapture.h"
#include "ide/editorworkspace.h"
#include "ide/feeditor.h"
#include "ide/problemspanel.h"
#include <Qsci/qsciscintillabase.h>
#include <QAction>
#include <QApplication>
#include <QComboBox>
#include <QUrl>
#include <cmath>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QLabel>
#include <QProcess>
#include <QPushButton>
#include <QRadioButton>
#include <QRegularExpression>
#include <QSettings>
#include <QSpinBox>
#include <QTableWidget>
#include <QTextStream>
#include <QTreeWidget>
#include <QWindow>
#include <QtTest/QTest>

namespace Tutorial { class Overlay; }

int verifyTutorialPractice(Shell &shell, Engine &engine, const QString &directory)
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
    auto label = [&](const char *name) { auto *l = shell.findChild<QLabel *>(name); return l && l->isVisible() ? l->text() : QString(); };
    auto trigger = [&](const char *name) {
        auto *a = shell.findChild<QAction *>(name);
        if (!a || !a->isEnabled()) return false;
        a->trigger();
        return true;
    };
    auto energy = [&] { return engine.stateValues.value("total_energy").toString(); };
    auto current = [&] { return player->session().current(); };
    using SB = QsciScintillaBase;

    check(wait(settled), "real engine ready with the start model");
    shell.resize(1600, 960);
    QTest::qWait(400);
    check(shell.isVisible() && shell.windowHandle() && shell.windowHandle()->isExposed(), "real Qt window exposed");
    shell.buildEditorWorkspace();
    check(player && shell.editorWorkspace, "the shell has a tutorial player and the Editor");
    if (!player || !shell.editorWorkspace) { log << "RESULT FAIL\n"; return 1; }
    shell.editorWorkspace->askYesNo = [](const QString &) { return true; };
    player->practiceRoot = out.filePath("practice");
    // This route drives the Lesson panel's buttons; the coach card (D-251, the
    // default) has its own route, --verify-tutorial-coach.
    const Tutorial::PresentationScope presentation("panel");
    QDir(player->practiceRoot).removeRecursively();
    QSettings("SurfaceEvolver", "evolver-gui").remove("tutorials/progress");
    QStringList opened;
    player->openUrl = [&](const QString &url) { opened << url; return true; };   // no browser in a route

    // ---- 1. Predict, run, explain -------------------------------------------------
    check(shell.openTutorial(":/tutorials/evolve-predict.json"), "the prediction lesson opens");
    const int history0 = int(shell.historyRecords.size());
    check(click("tutorialStart") && wait(settled) && wait([&] { return energy() == "6"; }, 15000),
          "Start loads the practice cube; the published energy is 6");
    check(click("tutorialContinue") && current() == 1, "the reading step continues to the prediction");
    QTest::qWait(200);
    check(label("tutorialPredictQuestion").contains("ten iterations") && button("tutorialPredictRecord")->isVisible(),
          "the dock asks the question and offers Record prediction");
    // A Run before any prediction does not count.
    check(trigger("runAction") && wait(settled), "a Run sent before predicting finishes");
    QTest::qWait(150);
    check(current() == 1 && label("tutorialPredictResult").contains("record your prediction first"),
          "a run before the prediction does not count, and the dock says so");
    const QString e1 = energy();
    // A wrong prediction.
    auto *increase = shell.findChild<QRadioButton *>("tutorialPredict_increase");
    if (increase) QTest::mouseClick(increase, Qt::LeftButton, {}, QPoint(8, increase->height() / 2));
    check(increase && increase->isChecked() && click("tutorialPredictRecord") && player->prediction() == "increase",
          "the learner records 'increase'");
    check(trigger("runAction") && wait(settled) && wait([&] { return !player->predictionAfter().isEmpty(); }, 5000),
          "the learner's Run finishes and the after value is read");
    const QString e2 = energy();
    log << "energies: start 6, after the uncounted run " << e1 << ", after the wrong-prediction run " << e2 << '\n';
    check(player->predictionBefore() == e1 && player->predictionAfter() == e2,
          "before and after are the energies the engine published around this run: " + e1 + " -> " + e2);
    check(!player->predictionPassed() && label("tutorialPredictResult").contains("does not match")
              && label("tutorialPredictResult").contains("Think about what gradient descent does")
              && label("tutorialPredictResult").contains(e1) && label("tutorialPredictResult").contains(e2)
              && !button("tutorialContinue")->isVisible(),
          "a wrong prediction quotes both values and the discussion, and offers no Continue");
    check(player->session().help(1).retries == 1, "the wrong prediction is recorded as a retry");
    // Progressive help: Hint, then the manual link.
    check(!button("tutorialManual")->isVisible() && click("tutorialHint") && button("tutorialManual")->isVisible(),
          "the manual link appears after the first hint");
    check(click("tutorialManual") && opened.size() == 1 && opened[0].contains("single.htm#g")
              && QFileInfo::exists(QUrl(opened[0]).toLocalFile()) && label("tutorialHelp").contains("Manual: single.htm#g"),
          "Manual opens the local manual page and anchor: " + opened.value(0));
    check(button("tutorialSolution")->text() == "Reveal answer", "an answer step's last stage is Reveal answer");
    // Retry, matching.
    check(button("tutorialPredictRetry")->text().contains("fresh") && click("tutorialPredictRetry") && player->prediction().isEmpty()
              && wait(settled) && wait([&] { return energy() == "6"; }, 15000),
          "Predict again clears the prediction and reopens a fresh practice cube (energy 6)");
    auto *decrease = shell.findChild<QRadioButton *>("tutorialPredict_decrease");
    if (decrease) QTest::mouseClick(decrease, Qt::LeftButton, {}, QPoint(8, decrease->height() / 2));
    check(click("tutorialPredictRecord") && player->prediction() == "decrease", "the learner records 'decrease'");
    check(trigger("runAction") && wait(settled) && wait([&] { return player->predictionPassed(); }, 5000),
          "the next Run matches the prediction");
    const QString e3 = energy();
    check(player->predictionBefore() == "6" && player->predictionAfter() == e3 && label("tutorialPredictResult").contains("That matches")
              && label("tutorialPredictResult").contains("sphere"),
          "the match quotes 6 -> " + e3 + " and explains the decrease");
    check(Verify::captureWindow(&shell, out, "prediction-correct"), "captured the matched prediction");
    check(click("tutorialContinue") && current() == 2, "Continue completes the prediction step");
    // Independent reference: the same commands in the CLI.
    {
        QProcess cli;
        const QString exe = QDir::current().absoluteFilePath("bin/evolver");
        cli.start(exe, {QDir::current().absoluteFilePath("gui/tutorials/fixtures/cube.fe")});
        cli.write("g 10\nprint total_energy\ng 10\nprint total_energy\nq\nq\n");
        cli.closeWriteChannel();
        const bool ran = cli.waitForFinished(30000);
        const QString text = QString::fromLocal8Bit(cli.readAllStandardOutput());
        const auto values = QRegularExpression("Enter command:\\s+([0-9.eE+-]+)\\s*\\n").globalMatch(text);
        QStringList printed;
        for (auto it = values; it.hasNext();) printed << it.next().captured(1);
        log << "CLI " << QDir::toNativeSeparators(exe) << ": printed " << printed.join(", ") << '\n';
        check(ran && printed.size() == 2 && std::abs(printed[0].toDouble() - e3.toDouble()) <= 1e-12 * std::abs(e3.toDouble())
                  && std::abs(printed[1].toDouble() - e2.toDouble()) <= 1e-12 * std::abs(e2.toDouble()),
              "the published energies after 10 and 20 iterations equal the CLI's (relative 1e-12)");
    }
    // Refine predicted unchanged.
    auto *same = shell.findChild<QRadioButton *>("tutorialPredict_unchanged");
    if (same) QTest::mouseClick(same, Qt::LeftButton, {}, QPoint(8, same->height() / 2));
    check(click("tutorialPredictRecord") && trigger("refineAction") && wait(settled)
              && wait([&] { return player->predictionPassed(); }, 5000),
          "a refine predicted 'unchanged' matches");
    check(player->predictionBefore() == player->predictionAfter() && label("tutorialPredictResult").contains("stayed the same"),
          "refinement leaves the published energy unchanged: " + player->predictionAfter());
    check(click("tutorialContinue") && current() == 3 && click("tutorialContinue")
              && player->session().state() == Tutorial::Session::State::Finished,
          "the lesson finishes");
    const QStringList recap = player->recap();
    log << "recap: " << recap.join(" | ") << '\n';
    check(recap.value(1).contains("with the manual, after one retry") && recap.value(2).contains("independently")
              && recap.value(0).contains("independently") && label("tutorialIntro").contains(recap.value(1)),
          "the recap shows the prediction with the manual after one retry, the refine independently");
    bool reads = false;
    QStringList sent;
    for (int i = history0; i < shell.historyRecords.size(); ++i) {
        sent << shell.historyRecords[i].command;
        reads |= shell.historyRecords[i].command.contains("print") || shell.historyRecords[i].command.contains("recalc");
    }
    log << "commands sent during the lesson: " << sent.join(" ; ") << '\n';
    check(!reads && sent.size() == 6,
          "the lesson sent no print or recalc: only Start's load, two Runs, the retry's fresh load, a Run and Refine");
    click("tutorialContinue");

    // ---- 2. Diagnose and repair ------------------------------------------------
    const QString liveModel = shell.loadedModelPath, liveEnergy = energy();
    check(shell.openTutorial(":/tutorials/editor-repair.json") && click("tutorialStart") && click("tutorialContinue") && current() == 1,
          "the repair lesson starts and reaches the repair step");
    QTest::qWait(300);
    auto *view = player->exercise();
    auto *ed = view ? view->editor() : nullptr;
    const QString doc = player->exerciseDocument();
    check(view && ed && ed->text().contains("12  4 9") && shell.workspace() == Shell::Workspace::Editor,
          "the practice copy with the authored fault is open in the Editor: " + QDir::toNativeSeparators(doc));
    check(button("tutorialShowProblem")->isVisible() && button("tutorialCheck")->text() == "Check repair"
              && !button("tutorialNextBlank")->isVisible(),
          "the dock offers Show the problem and Check repair, and no blank navigation");
    const int index = shell.editorWorkspace->indexOfPath(doc);
    check(wait([&] {
              for (const auto &p : shell.editorWorkspace->problemsAt(index)) if (p.message.contains("vertex 9")) return true;
              return false;
          }, 20000),
          "the Editor's preview engine lists the fault in Problems");
    QStringList rows;
    for (const auto &p : shell.editorWorkspace->problemsAt(index)) rows << QString("%1: %2").arg(p.range.line + 1).arg(p.message);
    log << "Problems rows: " << rows.join(" | ") << '\n';
    check(click("tutorialShowProblem"), "Show the problem finds the entry");
    auto *tree = shell.editorWorkspace->problemsPanel()->tree();
    const int caretLine = int(ed->SendScintilla(SB::SCI_LINEFROMPOSITION, ed->SendScintilla(SB::SCI_GETCURRENTPOS)));
    check(tree->currentItem() && shell.editorWorkspace->problemsPanel()->isVisible() && label("tutorialCheckResult").contains("vertex 9"),
          "the Problems entry is selected and quoted: " + label("tutorialCheckResult"));
    check(ed->text().split('\n').value(caretLine).contains("12  4 9"), QString("the caret is on the faulty line (%1)").arg(caretLine + 1));
    check(click("tutorialCheck") && wait([&] { return !player->checkRunning(); }, 20000)
              && label("tutorialCheckResult").contains("still rejects") && label("tutorialCheckResult").contains("vertex 9"),
          "an unrepaired check is try again with the engine's message");
    {
        const QByteArray bytes = ed->text().toUtf8();
        const qint64 at = bytes.indexOf("12  4 9") + 6;
        ed->SendScintilla(SB::SCI_SETSELECTION, (unsigned long)(at + 1), long(at));
        ed->setFocus(Qt::OtherFocusReason);
        QTest::keyClicks(ed, "8");
        QTest::qWait(100);
    }
    const QString line26 = ed->text().split('\n').value(25);
    check(line26.trimmed() == "12  4 8", "the learner types the repair: line 26 reads '" + line26 + "'");
    log << "exercise view line 26: '" << QString::fromUtf8(player->exercise()->text()).split('\n').value(25)
        << "', same editor " << (player->exercise()->editor() == ed) << ", check enabled " << button("tutorialCheck")->isEnabled() << '\n';
    const bool clicked = click("tutorialCheck");
    check(clicked && wait([&] { return !player->checkRunning(); }, 20000) && player->exercisePassed()
              && label("tutorialCheckResult").contains("Correct") && label("tutorialCheckResult").contains("vertex 4"),
          "the repaired copy passes in the disposable engine with the explanation: " + label("tutorialCheckResult"));

    check(shell.loadedModelPath == liveModel && energy() == liveEnergy, "the live session's model and energy are untouched");
    check(click("tutorialContinue") && current() == 2 && click("tutorialContinue")
              && player->session().state() == Tutorial::Session::State::Finished,
          "the repair lesson finishes");
    log << "repair recap: " << player->recap().join(" | ") << '\n';
    check(player->recap().value(1).contains("Repair the vertex reference — independently"), "the repair is recapped as independent");
    click("tutorialContinue");

    // ---- 3. Transfer ----------------------------------------------------------
    check(shell.openTutorial(":/tutorials/evolve-transfer.json") && click("tutorialStart") && wait(settled)
              && wait([&] { return energy() == "6"; }, 15000),
          "the transfer lesson starts on a fresh practice cube");
    check(trigger("refineAction") && wait(settled) && wait([&] { return current() == 1; }, 3000), "the guided Refine completes");
    check(trigger("runAction") && wait(settled) && wait([&] { return current() == 2; }, 3000), "the guided Run completes");
    QTest::qWait(300);
    auto *overlay = shell.findChild<QWidget *>("tutorialOverlay");
    check(player->session().currentStep()->challenge.present() && player->targetRect(player->session().currentStep()->target).isNull()
              && shell.findChild<QWidget *>("tutorialNotes") && !shell.findChild<QWidget *>("tutorialNotes")->isVisible(),
          "the challenge outlines nothing and shows no tags");
    check(label("tutorialChallengeProgress").contains("▸ Open a fresh practice cube"), "the dock lists the operations");
    check(Verify::captureWindow(&shell, out, "challenge"), "captured the challenge");
    Q_UNUSED(overlay);
    check(trigger("runAction") && wait(settled) && player->challengeProgress().done == 0
              && label("tutorialChallengeProgress").contains("out of order"),
          "a Run before the fresh load is out of order");
    check(shell.openModel(player->practiceCopy(), "Open recent") && wait(settled) && player->challengeProgress().done == 1,
          "opening the practice copy again completes the fresh load");
    check(trigger("refineAction") && wait(settled) && player->challengeProgress().done == 2, "one refine");
    check(trigger("refineAction") && wait(settled) && player->challengeProgress().done == 0,
          "a second refine breaks the sequence: " + label("tutorialChallengeProgress").section('\n', -1));
    check(click("tutorialHint") && label("tutorialHelp").contains("Open recent"), "a hint is given on demand");
    check(shell.openModel(player->practiceCopy(), "Open recent") && wait(settled) && trigger("refineAction") && wait(settled)
              && player->challengeProgress().done == 2,
          "a fresh load and one refine again");
    if (auto *count = shell.findChild<QSpinBox *>("runCount")) count->setValue(5);
    check(trigger("runAction") && wait(settled) && player->challengeProgress().iterations == 5
              && label("tutorialChallengeProgress").contains("5 of 10"),
          "a Run of five counts five of ten iterations");
    check(trigger("runAction") && wait(settled) && wait([&] { return player->session().state() == Tutorial::Session::State::Finished; }, 3000),
          "a second Run of five completes the challenge and the lesson");
    if (auto *count = shell.findChild<QSpinBox *>("runCount")) count->setValue(10);
    log << "transfer recap: " << player->recap().join(" | ") << '\n';
    check(player->recap().value(0).contains("independently") && player->recap().value(2).contains("Now on your own — with a hint"),
          "the recap: guided steps independent, the challenge with a hint");
    click("tutorialContinue");

    // ---- 5. Author tools -------------------------------------------------------
    shell.showTutorialCatalog();
    QTest::qWait(300);
    auto *catalog = dynamic_cast<Tutorial::CatalogView *>(shell.tutorialCatalog);
    check(catalog && catalog->isVisible() && catalog->targetsTable()->rowCount() == Tutorial::targets().size() + 2
              && catalog->eventsTable()->rowCount() == Tutorial::events().size()
              && catalog->checkersTable()->rowCount() == Tutorial::checkers().size(),
          "the author catalog lists every target (and blank: and feature:), event and checker");
    bool rowsMatch = catalog != nullptr;
    for (int i = 0; catalog && i < Tutorial::targets().size(); ++i)
        rowsMatch &= catalog->targetsTable()->item(i, 0)->text() == Tutorial::targets()[i].id
                     && catalog->targetsTable()->item(i, 2)->text() == Tutorial::targets()[i].objectName;
    check(rowsMatch, "each target row names its id and production control");
    if (catalog) {
        catalog->filter("refine");
        int shownRows = 0;
        for (int r = 0; r < catalog->eventsTable()->rowCount(); ++r) shownRows += !catalog->eventsTable()->isRowHidden(r);
        check(shownRows == 1, "the filter narrows the events to engine.refineSucceeded");
        catalog->filter(QString());
        check(Verify::captureWindow(catalog, out, "author-catalog"), "captured the author catalog");
        catalog->close();
    }
    const QString broken = out.filePath("broken-lesson.json");
    {
        QFile f(":/tutorials/evolve-predict.json");
        f.open(QIODevice::ReadOnly);
        QByteArray bytes = f.readAll();
        bytes.replace("\"run\": \"engine.runSucceeded\"", "\"run\": \"engine.refineSucceeded\"");
        bytes.replace("\"modules\": [\"predict.read\", \"predict.run\", \"predict.refine\", \"common.json#search.find\"]",
                      "\"modules\": [\"predict.read\", \"predict.run\", \"predict.refine\"]");
        bytes.replace("\"fixtures/cube.fe\"", "\"" + QDir::current().absoluteFilePath("gui/tutorials/fixtures/cube.fe").toUtf8() + "\"");
        QFile o(broken);
        o.open(QIODevice::WriteOnly);
        o.write(bytes);
    }
    QString why;
    check(!shell.openTutorialForAuthor(broken, &why) && why.contains("broken-lesson.json") && why.contains("module predict.run")
              && why.contains("field predict.run"),
          "Validate and preview names the file, module and field: " + why);
    check(button("tutorialValidate")->isVisible() && label("tutorialAuthorStatus").contains("problems"),
          "the author box offers Validate again");
    {
        QFile f(broken);
        f.open(QIODevice::ReadOnly);
        QByteArray bytes = f.readAll();
        f.close();
        bytes.replace("\"run\": \"engine.refineSucceeded\"", "\"run\": \"engine.runSucceeded\"");
        f.open(QIODevice::WriteOnly | QIODevice::Truncate);
        f.write(bytes);
    }
    check(click("tutorialValidate") && player->session().lesson().valid() && label("tutorialAuthorStatus").startsWith("Valid: 3 steps"),
          "after the fix is saved, Validate again reports a valid lesson");
    auto *combo = shell.findChild<QComboBox *>("tutorialPreviewStep");
    check(combo && combo->count() == 3, "the step picker lists the three steps");
    if (combo) combo->setCurrentIndex(2);
    shell.openModel(QDir::current().absoluteFilePath("fe/cube.fe"), "route");
    QSettings("SurfaceEvolver", "evolver-gui").remove("tutorials/progress");   // the first lesson shared this id
    wait(settled);
    check(click("tutorialPreviewStart") && wait(settled) && current() == 2 && player->previewing()
              && player->session().completedCount() == 0 && label("tutorialTitle").startsWith("Preview:"),
          "Preview from this step starts at step 3, with nothing completed");
    check(QFileInfo(shell.loadedModelPath) == QFileInfo(player->practiceCopy()) && energy() == "6",
          "the preview opened the lesson's practice model");
    check(button("tutorialPredictRecord")->isVisible(), "the previewed step is live: its prediction can be recorded");
    QTest::qWait(200);
    const QString key = "tutorials/progress/" + player->session().lesson().id;
    check(!QSettings("SurfaceEvolver", "evolver-gui").contains(key), "a preview saves no progress");
    click("tutorialExit");
    check(!QSettings("SurfaceEvolver", "evolver-gui").contains(key), "exiting a preview saves no progress either");

    log << (passed ? "RESULT PASS\n" : "RESULT FAIL\n");
    return passed ? 0 : 1;
}
