// Guided tutorials (planning/gui/tutorial-preview/tutorial-system-plan.md,
// milestone 2): the native player in the real window against the real engine.
//
//   1. Help > Tutorials lists the first lessons and Open lesson file.
//   2. Every catalog target resolves to a visible production control in its
//      workspace, inside the window.
//   3. An invalid lesson does not start; the dock names file, module and field.
//   4. The Design-only lesson runs to the end with the same player: anchored
//      tags inside the window and clear of each other, a workspace-bar click
//      completing its step, the outline following a resize, pause and resume.
//   5. The Evolve-only lesson opens a learner-owned practice copy through the
//      ordinary open route, and only the learner's own successful Step and Run
//      complete their steps; a Step while paused does not.
//   6. Progress resumes after the lesson is closed and reopened, and a hidden
//      target is revealed on request.
#include "help/controllocator.h"
#include "engine.h"
#include "commandhistory.h"
#include "appsettings.h"
#include "shell.h"
#include "learn/progress.h"
#include "tutorial/lesson.h"
#include "tutorial/player.h"
#include "tutorial/placement.h"
#include "verify_workspacecommon.h"
#include "verifycapture.h"
#include "ide/editorworkspace.h"
#include <QAbstractButton>
#include <QAction>
#include <QDialog>
#include <QDir>
#include <QDockWidget>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMenuBar>
#include <QPushButton>
#include <QSettings>
#include <QSpinBox>
#include <QTextStream>
#include <QToolBar>
#include <QWindow>
#include <QtTest/QTest>

namespace Tutorial { class Overlay; }

int verifyTutorial(Shell &shell, Engine &engine, const QString &directory)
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
    auto workspaceIndex = [](const QString &w) { return w == "Design" ? 2 : w == "Editor" ? 1 : 0; };
    auto label = [&](const char *name) { auto *l = shell.findChild<QLabel *>(name); return l && l->isVisible() ? l->text() : QString(); };

    check(wait(settled), "real engine ready with the start model");
    shell.resize(1600, 960);
    QTest::qWait(400);
    check(shell.isVisible() && shell.windowHandle() && shell.windowHandle()->isExposed(), "real Qt window exposed");
    check(player && player->dock() && player->dock()->objectName() == "tutorialDock", "the shell owns one tutorial player and dock");
    if (!player) { log << "RESULT FAIL\n"; return 1; }
    player->practiceRoot = out.filePath("practice");
    // This route drives the Lesson panel's buttons; the coach card (D-251, the
    // default) has its own route, --verify-tutorial-coach.
    const Tutorial::PresentationScope presentation("panel");

    // 1. Help menu.
    Help::needTutorialActions(&shell);   // the menu fills when it opens
    auto *menu = shell.findChild<QMenu *>("tutorialMenu");
    QStringList entries;
    if (menu) for (auto *a : menu->actions()) if (!a->isSeparator()) entries << a->text();
    log << "Help > Tutorials: " << entries.join(" | ") << '\n';
    check(menu && entries.contains("First run in Evolve") && entries.contains("Tour of the Design workspace")
              && entries.contains("Open lesson file...") && entries.value(0) == "Open Learn",
          "Help > Tutorials lists Open Learn, the first lessons and Open lesson file");
    // The engine attach retitles Help's information row; it once retitled
    // the first row, which hid the Tutorials submenu under that text.
    log << "Help > Tutorials title: " << (menu ? menu->menuAction()->text() : QString()) << '\n';
    check(menu && QString(menu->menuAction()->text()).remove('&') == "Tutorials",
          "the Tutorials submenu keeps its title after the engine attaches");
    shell.openActionSearch();
    QTest::qWait(150);
    if (auto *search = shell.findChild<QDialog *>("actionSearch")) {
        auto *filter = search->findChild<QLineEdit *>("actionSearchFilter");
        auto *results = search->findChild<QListWidget *>("actionSearchResults");
        if (filter) filter->setText("tutorial first run");
        QStringList rows;
        for (int i = 0; results && i < results->count(); ++i)
            rows << results->item(i)->data(Qt::UserRole).toString();
        log << "search tutorial first run: " << rows.join(" | ") << '\n';
        check(rows.contains("tutorial:tutorialOpen.evolve-first-run"),
              "the action search lists a bundled lesson");
        search->close();
    } else check(false, "the action search opens");

    // 2. Catalog.
    QStringList unresolved;
    QPointer<QAction> railShown;
    // The Editor's document controls exist once a document is open.
    WorkspaceEvidence::quietSwitch(shell, 1);
    check(shell.editorWorkspace && shell.editorWorkspace->openFile(QDir::current().absoluteFilePath("fe/cube.fe")),
          "the Editor opens fe/cube.fe for its document targets");
    for (const auto &t : Tutorial::targets()) {
        const int index = workspaceIndex(t.workspace);
        WorkspaceEvidence::quietSwitch(shell, index);
        // D-251: the lesson chip is shown only while a lesson is open.
        const bool chip = t.id == "workspace.lessonChip";
        if (chip) shell.openTutorial(":/tutorials/design-tour.json");
        QTest::qWait(chip ? 150 : 0);
        // D-310: Stop is shown only while a command runs, so one runs for it.
        const bool stop = t.id == "evolve.stop";
        if (stop) {
            shell.input->setText("g 100000000");
            QTest::keyClick(shell.input, Qt::Key_Return);
            wait([&] { return !player->targetRect(t.id).isNull(); });
        }
        QRect r = player->targetRect(t.id);
        if (stop) {
            if (auto *a = shell.findChild<QAction *>("stopAction")) a->trigger();
            check(wait(settled), "the command run for the Stop target ends with Stop");
        }
        if (chip) player->close();
        if (r.isNull()) {
            // A dock or toolbar may be closed in the default layout; the
            // player's own Show target is the learner's way back to it.
            // FIX-039: the Evolve panel rail is optional and off by default;
            // Window > Panel rail is the way back to it.
            if (t.objectName == "evolvePanelRail")
                if (auto *rail = shell.findChild<QAction *>("panelRailAction"); rail && !rail->isChecked()) {
                    rail->trigger();
                    railShown = rail;
                }
            for (auto *c : shell.findChildren<QWidget *>(t.objectName))
                for (QWidget *p = c; p; p = p->parentWidget())
                    if (auto *d = qobject_cast<QDockWidget *>(p)) { d->show(); d->raise(); }
            QTest::qWait(150);
            r = player->targetRect(t.id);
            log << "catalog " << t.id << ": shown on request\n";
        }
        const bool inside = !r.isNull() && shell.rect().contains(r.center());
        if (!inside) unresolved << t.id;
        log << "catalog " << t.id << " (" << (t.workspace.isEmpty() ? "any" : t.workspace) << ", " << t.objectName << "): "
            << (r.isNull() ? QString("unresolved") : QString("%1,%2 %3x%4").arg(r.x()).arg(r.y()).arg(r.width()).arg(r.height())) << '\n';
    }
    if (railShown) railShown->trigger();
    check(unresolved.isEmpty(), "every catalog target resolves to a visible control in its workspace" +
              (unresolved.isEmpty() ? QString() : ": missing " + unresolved.join(", ")));
    // The sweep opened the Study panel for its Detach row; close it again so it
    // does not cover Properties, which shares its tab group, in the Design tour.
    // The sweep ends in the Editor; Design restores its own layout on entry,
    // so change it in Design.
    WorkspaceEvidence::quietSwitch(shell, 2);
    for (auto *dock : {static_cast<QDockWidget *>(shell.designStudyDock), shell.findChild<QDockWidget *>("designFluidDock"), shell.findChild<QDockWidget *>("designMeshDock"), shell.findChild<QDockWidget *>("designResultsDock")})
        if (dock) dock->hide();
    // Hiding one tab leaves whichever tab Qt picks on top; the tour's step
    // annotates Properties, so bring its tab forward as a learner's Show target would.
    if (shell.propertiesDock) { shell.propertiesDock->show(); shell.propertiesDock->raise(); }
    WorkspaceEvidence::quietSwitch(shell, 0);

    // 3. Invalid lesson.
    const QString bad = out.filePath("bad-lesson.json");
    {
        QFile f(bad);
        f.open(QIODevice::WriteOnly);
        f.write(R"({"format_version": 1, "id": "bad", "title": "Bad",
  "modules": ["a"],
  "library": {"a": {"workspace": "Evolve", "title": "A", "text": "t", "target": "evolve.nothing", "complete": "continue"}}})");
    }
    QString why;
    check(!shell.openTutorial(bad, &why), "an invalid lesson does not open");
    check(why.contains("bad-lesson.json") && why.contains("module a") && why.contains("field target")
              && why.contains("evolve.nothing"),
          "the diagnostic names the file, module, field and the unknown target: " + why);
    check(player->dock()->isVisible() && label("tutorialIntro").contains("evolve.nothing")
              && !button("tutorialStart")->isVisible(),
          "the dock lists the diagnostic and offers no Start");

    // 4. Design-only lesson.
    appSettings().remove("tutorials/progress");
    appSettings().remove("learn/skills");
    check(shell.openTutorial(":/tutorials/design-tour.json"), "the Design tour opens");
    check(label("tutorialIntro").contains("You will learn") && button("tutorialStart")->isVisible()
              && !button("tutorialResume")->isVisible(),
          "the introduction shows the objective and Start, with nothing to resume");
    const int historyBefore = int(shell.historyRecords.size());
    check(click("tutorialStart") && player->session().state() == Tutorial::Session::State::Active,
          "Start enters the first step");
    QTest::qWait(300);
    auto *overlay = shell.findChild<QWidget *>("tutorialOverlay");
    check(overlay && overlay->isVisible() && overlay->testAttribute(Qt::WA_TransparentForMouseEvents),
          "the overlay is shown and never takes input");
    const QRect bar = player->targetRect("workspace.bar");
    check(!bar.isNull(), "step 1 outlines the workspace bar");
    auto *notes = shell.findChild<QListWidget *>("tutorialNotes");
    check(notes && notes->isVisible() && notes->count() == 3 && notes->item(0)->text().startsWith("1. Evolve"),
          "the dock lists the three attached explanations in order");
    check(click("tutorialContinue") && player->session().current() == 1, "Continue completes the reading step");
    check(!button("tutorialContinue")->isVisible() && label("tutorialProgress").contains("Completes when"),
          "an action step offers no Continue and says what completes it");
    // A click on the highlighted bar button completes the step.
    auto *designButton = WorkspaceEvidence::barButton(shell, 2);
    QTest::mouseClick(designButton, Qt::LeftButton);
    check(WorkspaceEvidence::settle(shell, 2) && player->session().current() == 2,
          "clicking the highlighted Design button switches workspace and completes the step");
    check(player->dock()->isVisible(), "the dock stays open across the workspace change");
    QTest::qWait(300);
    const QRect ribbon = player->targetRect("design.ribbon");
    check(!ribbon.isNull(), "the ribbon step resolves the Design ribbon");
    check(click("tutorialContinue") && player->session().current() == 3, "Continue moves to the browser step");
    QTest::qWait(300);
    // Tag layout: inside the window and clear of each other and of targets.
    {
        const QRect browser = player->targetRect("design.browser"), properties = player->targetRect("design.properties");
        if (browser.isNull() || properties.isNull()) {
            for (const char *name : {"designBrowser", "designProperties"}) {
                auto *w = shell.findChild<QWidget *>(name);
                QString dock;
                for (QWidget *p = w; p; p = p->parentWidget())
                    if (auto *d = qobject_cast<QDockWidget *>(p)) { dock = d->objectName() + (d->isVisible() ? " visible" : " hidden"); break; }
                log << "  " << name << ": " << (w ? (w->isVisible() ? "visible" : "hidden") : "missing") << ", region "
                    << (w ? w->visibleRegion().boundingRect().width() : -1) << "x" << (w ? w->visibleRegion().boundingRect().height() : -1)
                    << ", dock " << dock << '\n';
            }
            for (auto *d : shell.tabifiedDockWidgets(shell.propertiesDock))
                log << "  tabbed with Properties: " << d->objectName() << (d->isVisible() ? " visible" : " hidden")
                    << " exposed " << d->property("designPanelExposed").toBool() << '\n';
        }
        check(!browser.isNull() && !properties.isNull(), "both annotated Design controls resolve");
        QList<Tutorial::TagRequest> req = {{browser, QSize(220, 60), "auto"}, {properties, QSize(220, 60), "auto"}};
        const auto placed = Tutorial::placeTags(shell.rect().adjusted(4, 4, -4, -4), {browser, properties}, req);
        bool ok = placed.size() == 2;
        for (const auto &p : placed) ok &= p.collapsed || shell.rect().contains(p.rect);
        if (ok && !placed[0].collapsed && !placed[1].collapsed) ok &= !placed[0].rect.intersects(placed[1].rect);
        log << "browser tag " << (placed.value(0).collapsed ? QString("collapsed") : QString("%1,%2").arg(placed.value(0).rect.x()).arg(placed.value(0).rect.y()))
            << "; properties tag " << (placed.value(1).collapsed ? QString("collapsed") : QString("%1,%2").arg(placed.value(1).rect.x()).arg(placed.value(1).rect.y())) << '\n';
        check(ok, "tags stay inside the window and clear of each other");
        check(Verify::captureWindow(&shell, out, "design-browser-step"), "captured the Design browser step");
    }
    // Review, pause, resize.
    check(click("tutorialBack") && player->session().reviewing() && player->session().viewed() == 2
              && label("tutorialContext").contains("reviewing"),
          "Back reviews the previous step without changing the current one");
    check(click("tutorialContextButton") && !player->session().reviewing(), "Return to the current step");
    check(click("tutorialPause") && player->session().state() == Tutorial::Session::State::Paused
              && !overlay->isVisible(),
          "Pause hides the overlay");
    check(click("tutorialPause") && player->session().state() == Tutorial::Session::State::Active,
          "Resume returns to the step");
    shell.resize(1280, 820);
    QTest::qWait(500);
    const QRect browserAfter = player->targetRect("design.browser");
    check(!browserAfter.isNull() && shell.rect().contains(browserAfter.center()), "after a resize the target is re-resolved inside the window");
    check(click("tutorialContinue") && click("tutorialContinue")
              && player->session().state() == Tutorial::Session::State::Finished,
          "the Design tour finishes");
    check(Learn::progress().state(player->session().lesson().id) == Learn::Progress::State::Finished
              && Learn::progress().knows("find-design-tools") && !Learn::progress().knows("run-iterations"),
          "finishing records the lesson and its skills (D-297)");
    check(label("tutorialIntro").contains("What you did") && button("tutorialContinue")->text() == "Close",
          "the recap lists the steps and offers Close");
    check(int(shell.historyRecords.size()) == historyBefore, "the Design tour sent no command to the engine");
    check(click("tutorialContinue") && !player->dock()->isVisible() && !overlay->isVisible(), "Close hides the dock and overlay");
    shell.resize(1600, 960);
    WorkspaceEvidence::quietSwitch(shell, 0);

    // 5. Evolve-only lesson with a practice model.
    check(wait(settled), "engine ready before the Evolve lesson");
    check(shell.openTutorial(":/tutorials/evolve-first-run.json"), "the Evolve lesson opens");
    check(button("tutorialStart")->text().contains("practice"), "Start says it opens a practice model");
    const QString copy = player->practiceCopy();
    check(click("tutorialStart") && wait([&] { return settled() && QFileInfo(shell.loadedModelPath) == QFileInfo(copy); }, 60000),
          "Start loads a learner-owned practice copy through the open route: " + QDir::toNativeSeparators(copy));
    {
        QFile a(copy), b(":/tutorials/fixtures/cube.fe");
        check(a.open(QIODevice::ReadOnly) && b.open(QIODevice::ReadOnly) && a.readAll() == b.readAll(),
              "the practice copy matches the bundled fixture");
        check(QFileInfo(copy).isWritable(), "the practice copy is writable by the learner");
    }
    QTest::qWait(400);
    check(Verify::captureWindow(&shell, out, "evolve-orient"), "captured the workspace-bar step with three tags");
    check(player->session().current() == 0 && click("tutorialContinue") && click("tutorialContinue")
              && click("tutorialContinue") && player->session().current() == 3,
          "the three reading steps continue to Take one iteration");
    check(player->session().currentStep() && player->session().currentStep()->instanceId == "evolve.iterate/step",
          "the current step is the Step instance");
    auto *stepAction = shell.findChild<QAction *>("stepAction");
    QWidget *stepButton = nullptr;
    if (stepAction)
        for (auto *o : stepAction->associatedObjects())
            if (auto *tb = qobject_cast<QToolBar *>(o)) stepButton = tb->widgetForAction(stepAction);
    QTest::qWait(300);
    check(Verify::captureWindow(&shell, out, "evolve-step"), "captured the Evolve Step step");
    check(stepButton && player->targetRect("evolve.step").contains(stepButton->mapTo(&shell, stepButton->rect().center())),
          "the outline is on the toolbar's Step button");
    // A Step taken while paused does not complete the step.
    const double energy0 = engine.stateValues.value("total_energy").toString().toDouble();
    check(click("tutorialPause"), "pause before Step");
    QTest::mouseClick(stepButton, Qt::LeftButton);
    check(wait([&] { return settled() && engine.stateValues.value("total_energy").toString().toDouble() != energy0; }),
          "the paused Step still reaches the engine through the ordinary route");
    check(player->session().current() == 3, "a Step while paused does not complete the step");
    check(click("tutorialPause"), "resume");
    const int records = int(shell.historyRecords.size());
    QTest::mouseClick(stepButton, Qt::LeftButton);
    check(wait([&] { return settled() && int(shell.historyRecords.size()) == records + 1 && player->session().current() == 4; }),
          "the learner's own Step completes the step after the engine reply");
    check(label("tutorialFeedback").contains("surface area dropped"), "the completed step's explanation is shown");
    // Hints are progressive.
    check(click("tutorialHint") && label("tutorialHelp").startsWith("Hint 1:") && player->session().assisted(4),
          "a hint is shown on request and marks the step assisted");
    // Run with the count beside it.
    auto *count = shell.findChild<QSpinBox *>("runCount");
    if (count) count->setValue(10);
    auto *runAction = shell.findChild<QAction *>("runAction");
    QWidget *runButton = nullptr;
    if (runAction)
        for (auto *o : runAction->associatedObjects())
            if (auto *tb = qobject_cast<QToolBar *>(o)) runButton = tb->widgetForAction(runAction);
    check(runButton != nullptr, "Run is on the toolbar");
    if (runButton) QTest::mouseClick(runButton, Qt::LeftButton);
    check(wait([&] { return settled() && player->session().current() == 5; }, 60000), "Run completes the Run step");
    log << "energy after the lesson's Step and Run: " << engine.stateValues.value("total_energy").toString() << '\n';

    // 6. Hidden target, then resume after closing.
    auto *history = shell.findChild<QDockWidget *>("history");
    if (history) history->hide();
    QTest::qWait(400);
    check(label("tutorialContext").contains("not visible") && click("tutorialContextButton") && history && history->isVisible(),
          "a hidden target offers Show target, which opens its dock");
    click("tutorialExit");
    check(!player->dock()->isVisible(), "Exit closes the lesson");
    check(shell.openTutorial(":/tutorials/evolve-first-run.json") && button("tutorialResume")->isVisible()
              && button("tutorialResume")->text() == "Resume at step 6",
          "reopening offers to resume at the saved step");
    const int beforeResume = int(shell.historyRecords.size());
    check(click("tutorialResume") && player->session().current() == 5 && player->session().completed(3)
              && player->session().assisted(4),
          "Resume restores the step, completed and assisted record");
    QTest::qWait(300);
    check(int(shell.historyRecords.size()) == beforeResume, "resuming with the practice model still loaded sends nothing");
    check(click("tutorialContinue") && click("tutorialContinue") && player->session().current()==7,
          "History and search lead to the control help exercise");
    for(const auto &term:{"F1","Ctrl+Alt+G","Report a Bug"}) {
        const auto &session=player->session();
        check(session.current()>=0 && session.current()<session.lesson().steps.size()
              && session.lesson().steps.at(session.current()).text.contains(term) && click("tutorialContinue"),
              QString("the getting started lesson teaches ")+term);
    }
    check(player->session().state() == Tutorial::Session::State::Finished
              && label("tutorialIntro").contains("— with a hint"),
          "the Evolve lesson finishes and the recap marks the assisted step (with a hint, D-249)");
    click("tutorialContinue");
    log << (passed ? "RESULT PASS\n" : "RESULT FAIL\n");
    return passed ? 0 : 1;
}
