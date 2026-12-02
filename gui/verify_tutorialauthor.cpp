// Guided tutorials, milestone 5 exit check (tutorial-system-plan.md, "Delivery
// and acceptance"): a second author builds a lesson from reusable modules and
// a fixture with no C++ edits, and it is replayed with the keyboard only.
//
//   1. The lesson folder is written only from the author guide's examples
//      (gui/tutorials/README.md, the blocks marked `<!-- example: PATH -->`).
//   2. Validate and preview reports it valid.
//   3. Replay with the keyboard only: Ctrl+Alt+T to reach the dock, Space,
//      Tab and arrows in it, F10 for Step, typing and F8 in the Editor.
//   4. Tagged controls still take pointer and keyboard input under the
//      overlay. Run it again with QT_SCALE_FACTOR=2 for 200% display scale.
#include "engine.h"
#include "shell.h"
#include "tutorial/exerciseview.h"
#include "tutorial/lesson.h"
#include "tutorial/player.h"
#include "verifycapture.h"
#include "verify_workspacecommon.h"
#include "ide/editorworkspace.h"
#include "ide/feeditor.h"
#include <QAbstractButton>
#include <QApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QLabel>
#include <QPushButton>
#include <QRadioButton>
#include <QRegularExpression>
#include <QSettings>
#include <QTextStream>
#include <QWindow>
#include <QtTest/QTest>

int verifyTutorialAuthor(Shell &shell, Engine &engine, const QString &directory)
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
    auto label = [&](const char *name) { auto *l = shell.findChild<QLabel *>(name); return l && l->isVisible() ? l->text() : QString(); };
    auto focused = [] { return QApplication::focusWidget() ? QApplication::focusWidget()->objectName() : QString("(none)"); };
    // Keyboard only: keys go to the focused widget, as a learner's would.
    auto key = [&](Qt::Key k, Qt::KeyboardModifiers m = Qt::NoModifier) {
        QWidget *target = QApplication::focusWidget() ? QApplication::focusWidget() : &shell;
        QTest::keyClick(target, k, m);
        QTest::qWait(120);
    };
    auto toDock = [&] { key(Qt::Key_T, Qt::ControlModifier | Qt::AltModifier); return focused(); };
    auto current = [&] { return player->session().current(); };

    check(wait(settled), "real engine ready with the start model");
    shell.resize(1600, 960);
    QTest::qWait(400);
    shell.activateWindow();
    QTest::qWait(200);
    check(shell.isVisible() && shell.windowHandle() && shell.windowHandle()->isExposed(), "real Qt window exposed");
    const qreal ratio = shell.devicePixelRatioF();
    const QString scale = qEnvironmentVariable("QT_SCALE_FACTOR");
    log << "device pixel ratio " << ratio << ", QT_SCALE_FACTOR=" << (scale.isEmpty() ? QString("(unset)") : scale) << '\n';
    check(scale.isEmpty() || qAbs(ratio - scale.toDouble()) < 0.01, "the window runs at the requested display scale");
    shell.buildEditorWorkspace();
    if (!player || !shell.editorWorkspace) { log << "RESULT FAIL\n"; return 1; }
    shell.editorWorkspace->askYesNo = [](const QString &) { return true; };
    player->practiceRoot = out.filePath("practice");
    // This route drives the Lesson panel's buttons; the coach card (D-251, the
    // default) has its own route, --verify-tutorial-coach.
    const Tutorial::PresentationScope presentation("panel");
    QDir(player->practiceRoot).removeRecursively();
    QSettings("SurfaceEvolver", "evolver-gui").remove("tutorials/progress");

    // 1. The folder, from the guide only.
    QFile guide(":/tutorials/README.md");
    QString text = guide.open(QIODevice::ReadOnly) ? QString::fromUtf8(guide.readAll()) : QString();
    text.replace("\r\n", "\n");   // a Windows checkout may have CRLF line ends
    const QRegularExpression block("<!-- example: ([^ ]+) -->\\n```[a-z]*\\n(.*?)```", QRegularExpression::DotMatchesEverythingOption);
    QStringList written;
    for (auto it = block.globalMatch(text); it.hasNext();) {
        const auto m = it.next();
        const QString path = out.filePath(m.captured(1));
        QDir().mkpath(QFileInfo(path).path());
        QFile f(path);
        if (f.open(QIODevice::WriteOnly)) { f.write(m.captured(2).toUtf8()); written << m.captured(1); }
    }
    log << "written from the guide: " << written.join(", ") << '\n';
    check(written.size() == 4 && written.contains("box-lesson/lesson.json") && written.contains("box-lesson/modules.json"),
          "the guide's examples make the lesson folder (lesson, shared modules and two fixtures)");
    const QString lessonPath = out.filePath("box-lesson/lesson.json");

    // 2. Validate and preview.
    QString why;
    check(shell.openTutorialForAuthor(lessonPath, &why) && label("tutorialAuthorStatus").startsWith("Valid: 3 steps"),
          "Validate and preview reports the guide's lesson valid" + (why.isEmpty() ? QString() : ": " + why));
    // 3. Replay as a learner, keyboard only.
    check(shell.openTutorial(lessonPath), "the lesson opens as a learner would open it");
    { const QString f = toDock(); check(f == "tutorialStart", "Ctrl+Alt+T puts focus on Start: " + f); }
    key(Qt::Key_Space);
    check(wait(settled) && player->session().state() == Tutorial::Session::State::Active
              && wait([&] { return engine.stateValues.value("total_energy").toString() == "10"; }, 15000),
          "Space starts the lesson on the practice box (energy 10)");
    QTest::qWait(300);
    // 4. Tagged controls under the overlay take pointer and keyboard input.
    {
        auto *bar = WorkspaceEvidence::barButton(shell, 1);
        const QRect tagged = player->targetRect("workspace.editor");
        const QPoint centre = tagged.center();
        QWidget *under = shell.childAt(centre);   // skips widgets transparent for mouse events, as delivery does
        check(!tagged.isNull() && under && (under == bar || bar->isAncestorOf(under)),
              "the widget under the tagged Editor button is the button, not the overlay: " + (under ? under->objectName() + " " + under->metaObject()->className() : QString("none")));
        QTest::mouseClick(shell.windowHandle(), Qt::LeftButton, {}, centre * 1);
        check(WorkspaceEvidence::settle(shell, 1), "a pointer click on the tagged button switches to the Editor");
        bar->setFocus(Qt::TabFocusReason);
        QTest::qWait(100);
        // The bar's arrows move focus between its buttons; Return activates one.
        QTest::keyClick(QApplication::focusWidget() ? QApplication::focusWidget() : bar, Qt::Key_Left);
        QTest::qWait(80);
        QTest::keyClick(QApplication::focusWidget() ? QApplication::focusWidget() : bar, Qt::Key_Return);
        const bool back = WorkspaceEvidence::settle(shell, 0);
        check(back && current() == 0, QString("Left then Return on the tagged bar returns to Evolve (focus %1)").arg(focused()));
        if (!back) WorkspaceEvidence::quietSwitch(shell, 0);
    }
    { const QString f = toDock(); check(f == "tutorialContinue", "Ctrl+Alt+T reaches Continue on the reading step: " + f); }
    key(Qt::Key_Space);
    check(current() == 1, "Space completes the shared module's step");
    { const QString f = toDock(); check(f == "tutorialPredict_decrease", "Ctrl+Alt+T reaches the first prediction choice: " + f); }
    key(Qt::Key_Space);
    key(Qt::Key_Tab);
    check(focused() == "tutorialPredictRecord", "Tab moves to Record prediction: " + focused());
    key(Qt::Key_Space);
    check(player->prediction() == "decrease", "the prediction is recorded from the keyboard");
    shell.activateWindow();
    QTest::keyClick(&shell, Qt::Key_F10);
    const bool matched = wait(settled) && wait([&] { return player->predictionPassed(); }, 5000);
    check(matched, "F10 takes the Step and the prediction matches: " + player->predictionResult());
    { const QString f = toDock(); check(f == "tutorialContinue", "Ctrl+Alt+T reaches Continue: " + f); }
    key(Qt::Key_Space);
    check(current() == 2 && wait([&] { return player->exercise() && player->exercise()->alive(); }, 5000)
              && shell.workspace() == Shell::Workspace::Editor,
          "the exercise opens in the Editor");
    QTest::qWait(300);
    if (!player->exercise()) { log << "RESULT FAIL\n"; return 1; }
    auto *ed = player->exercise()->editor();
    check(QApplication::focusWidget() == ed || (QApplication::focusWidget() && ed->isAncestorOf(QApplication::focusWidget())),
          "the first blank has keyboard focus: " + focused());
    key(Qt::Key_3);
    key(Qt::Key_F8);
    key(Qt::Key_2);
    check(player->exercise()->answer(0) == "3" && player->exercise()->answer(1) == "2", "typing and F8 fill both blanks");
    { const QString f = toDock(); check(f == "tutorialCheck", "Ctrl+Alt+T reaches Check answer: " + f); }
    key(Qt::Key_Space);
    const bool checked = wait([&] { return !player->checkRunning(); }, 20000) && player->exercisePassed();
    check(checked, "Space checks; the disposable engine reads target volume 2: " + label("tutorialCheckResult"));
    check(Verify::captureWindow(&shell, out, "author-exercise-passed"), "captured the passed exercise");
    { const QString f = toDock(); check(f == "tutorialContinue", "Ctrl+Alt+T reaches Continue: " + f); }
    key(Qt::Key_Space);
    check(player->session().state() == Tutorial::Session::State::Finished, "the guide's lesson finishes");
    log << "recap: " << player->recap().join(" | ") << '\n';
    check(player->recap().last().startsWith("3 of 3 steps done independently"), "the recap: all three steps independently");
    { const QString f = toDock(); check(f == "tutorialContinue", "Ctrl+Alt+T reaches Close: " + f); }
    key(Qt::Key_Space);
    check(!player->dock()->isVisible(), "Space closes the dock");

    log << (passed ? "RESULT PASS\n" : "RESULT FAIL\n");
    return passed ? 0 : 1;
}
