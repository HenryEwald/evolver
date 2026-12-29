// D-297 Task 39: the tutorial maker in the real window. A tutorial is made, its
// steps ordered and its About filled in; closing asks once; a copy of a bundled
// tutorial can be started; and a draft left by a crash is offered.
#include "engine.h"
#include "learn/learnpages.h"
#include "learn/learnwindow.h"
#include "learn/makerabout.h"
#include "learn/maker.h"
#include "shell.h"
#include "tutorial/player.h"
#include "verify_learnwalk.h"
#include "verifycapture.h"
#include "viewport.h"

#include <QAction>
#include <QCheckBox>
#include <QComboBox>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QSpinBox>
#include <QTabWidget>
#include <QTextStream>
#include <QToolButton>
#include <QtTest/QTest>

int verifyLearnMaker(Shell &shell, Engine &engine, const QString &directory)
{
    const QDir out(directory);
    QFile report(out.filePath("checks.txt"));
    if (!report.open(QIODevice::WriteOnly | QIODevice::Text)) return 1;
    QTextStream log(&report);
    bool passed = true;
    auto check = [&](bool ok, const QString &what) { passed &= ok; log << (ok ? "PASS " : "FAIL ") << what << '\n'; log.flush(); return ok; };
    auto wait = [](auto done, int limit = 5000) {
        QElapsedTimer clock;
        clock.start();
        while (!done() && clock.elapsed() < limit) QTest::qWait(20);
        return bool(done());
    };
    auto finish = [&] { log << (passed ? "RESULT PASS\n" : "RESULT FAIL\n"); return passed ? 0 : 1; };
    const QString root = shell.tutorial->practiceRoot, libraryPath = root + "/library";
    if (!check(QDir::cleanPath(QFileInfo(root).absoluteFilePath()).startsWith(out.absolutePath()), "the route has its own tutorials folder")) return finish();
    check(wait([&] { return engine.haveState && !engine.busy(); }, 20000), "the engine is ready");
    const auto commands = engine.stateValues.value("state_revision").toString();
    const int designIndex = shell.designUndo.index();

    // Ways in: Make one.
    shell.showLearn("mine");
    auto learn = shell.learnWindow;
    auto mine = learn->mine();
    auto make = mine->findChild<QPushButton *>("learnMineMake");
    if (!check(make && make->isVisible() && !shell.makerDock, "My tutorials offers Make one, and no maker exists before it is used")) return finish();
    QTest::mouseClick(make, Qt::LeftButton);
    auto maker = shell.makerDock;
    if (!check(maker && maker->isVisible() && !learn->isVisible() && shell.dockWidgetArea(maker) == Qt::RightDockWidgetArea,
               "Make one closes Learn and opens the maker at the right")) return finish();
    auto button = [&](const QString &name) { return maker->findChild<QAbstractButton *>(name); };
    auto click = [&](const QString &name) {
        auto b = button(name);
        if (!b || !b->isEnabled() || !b->isVisible()) { check(false, name + " can be pressed"); return; }
        QTest::mouseClick(b, Qt::LeftButton);
    };
    auto tabs = maker->findChild<QTabWidget *>("makerTabs");
    auto title = maker->findChild<QLineEdit *>("makerTitle");
    auto steps = maker->findChild<QListWidget *>("makerSteps"), checks = maker->findChild<QListWidget *>("makerChecks");
    auto message = maker->findChild<QLabel *>("makerMessage"), name = maker->findChild<QLabel *>("makerName");
    auto &draft = maker->draft();
    auto lesson = [&](const QString &key) { return draft.lesson().value(key); };
    QStringList tabNames;
    for (int i = 0; i < tabs->count(); ++i) tabNames << tabs->tabText(i).section(' ', 0, 0);
    check(tabNames == QStringList({"Steps", "About", "Check"}) && shell.focusWidget() == title && name->text() == "Untitled" && !maker->unsaved(),
          "a new tutorial starts at its title, with nothing unsaved");
    check(!button("makerTest")->isVisible() && !button("makerRecord")->isVisible(), "Test and Record are not there before they work");
    auto inThemes = [&](const QString &what) {
        for (int theme : {1, 2}) {
            if (auto scheme = shell.findChild<QAction *>("themeScheme" + QString::number(theme))) scheme->trigger();
            QTest::qWait(150);
            Verify::captureWindow(&shell, out, what + (theme == 1 ? "-dark" : "-light"));
        }
    };

    QTest::qWait(100);
    check(maker->height() > shell.viewport->height() * 3 / 4 && maker->width() >= 380, QString("it has a column of its own, %1 by %2 px").arg(maker->width()).arg(maker->height()));

    // About.
    QTest::keyClicks(title, "Tilt a plate");
    check(lesson("title").toString() == "Tilt a plate" && name->text() == "Tilt a plate *" && draft.undoStack()->count() == 1,
          "typing a title is one change");
    QTest::keyClick(title, Qt::Key_Z, Qt::ControlModifier);
    check(title->text().isEmpty() && !maker->unsaved() && shell.designUndo.index() == designIndex, "Ctrl+Z in a field takes it back, in the maker only");
    QTest::keyClick(title, Qt::Key_Y, Qt::ControlModifier);
    check(title->text() == "Tilt a plate", "Ctrl+Y brings it back");
    auto summary = maker->findChild<QPlainTextEdit *>("makerSummary"), objective = maker->findChild<QPlainTextEdit *>("makerObjective");
    QTest::keyClicks(summary, "See a drop slide.");
    QTest::keyClicks(objective, "Find the angle at which a drop slides.");
    auto choose = [&](const QString &box, const QString &text) {
        auto c = maker->findChild<QComboBox *>(box);
        const int i = c ? c->findText(text) : -1;
        if (i < 0) { check(false, box + " offers " + text); return; }
        c->setCurrentIndex(i);
        emit c->activated(i);
    };
    choose("makerCategory", "Problems");
    choose("makerGroup", "Drops");
    check(lesson("category").toString() == "problem" && lesson("group").toString() == "Drops", "category and group are chosen");
    choose("makerCategory", "Tools");
    check(lesson("category").toString() == "tool" && !draft.lesson().contains("group"), "another category drops a group it does not have");
    click("makerUndo");
    check(lesson("category").toString() == "problem" && lesson("group").toString() == "Drops", "and one Undo brings both back");
    for (int n = 1; n <= 3; ++n) {
        click("makerLevel_" + QString::number(n));
        int on = 0;
        for (int k = 1; k <= 3; ++k) on += button("makerLevel_" + QString::number(k))->isChecked();
        check(lesson("level").toString() == Tutorial::levelNames()[n - 1] && on == 1 && !button("makerLevel_" + QString::number(n))->icon().isNull(),
              "level " + QString::number(n) + " is the only one chosen");
    }
    click("makerLevel_3");
    check(button("makerLevel_3")->isChecked() && lesson("level").toString() == "advanced", "a second click leaves it chosen");
    const auto skill = Learn::bundled().skillIds().value(0);
    choose("makerSkill", Learn::bundled().skillText(skill));
    const auto &first = Learn::bundled().entries()[0], &second = Learn::bundled().entries()[1];
    choose("makerBefore", first.title);
    choose("makerBefore", second.title);
    check(lesson("skills").toArray() == QJsonArray{skill} && lesson("prerequisites").toArray() == QJsonArray({first.id, second.id})
              && maker->findChild<QComboBox *>("makerBefore")->findText(first.title) < 0, "a skill and two tutorials to do first are added");
    QTest::mouseClick(maker->findChildren<QToolButton *>("makerBeforeRemove").value(0), Qt::LeftButton);
    check(lesson("prerequisites").toArray() == QJsonArray{second.id}, "one is removed again");
    QTest::qWait(30);
    auto practice = maker->findChild<QCheckBox *>("makerRunsPractice"), own = maker->findChild<QCheckBox *>("makerRunsOwn");
    own->click();
    check(lesson("runs_on").toArray() == QJsonArray({"practice", "own"}), "it can also run on open work");
    own->click();
    practice->click();
    check(practice->isChecked() && lesson("runs_on").toArray() == QJsonArray{"practice"}, "the last choice under Runs on stays on");
    const QString cube = QFileInfo("fe/cube.fe").absoluteFilePath();
    maker->chooseFile = [&] { return cube; };
    click("makerPracticeChoose");
    auto practiceFile = maker->findChild<QLabel *>("makerPracticeFile");
    check(lesson("practice").toObject().value("model").toString() == "cube.fe" && draft.files().value("cube.fe").size() == QFileInfo(cube).size()
              && practiceFile->text() == "cube.fe", "a practice file is copied into the tutorial");
    click("makerPracticeClear");
    check(!draft.lesson().contains("practice"), "and can be taken out");
    click("makerUndo");
    check(practiceFile->text() == "cube.fe", "Undo puts it back");
    inThemes("about");

    // Steps.
    maker->showTab("steps");
    check(maker->findChild<QLabel *>("makerNoSteps")->isVisible(), "the Steps tab says there are none");
    QStringList kinds, added;
    for (const auto &k : Learn::kindInfos()) {
        auto a = maker->findChild<QAction *>("makerAdd_" + k.id);
        if (!check(a && a->text().contains(k.use) && !a->icon().isNull(), "Add step says when to use " + k.name)) continue;
        a->trigger();
        kinds << k.id;
    }
    for (int i = 0; i < draft.stepCount(); ++i) added << draft.step(i).value("kind").toString();
    check(kinds.size() == 10 && added == kinds && steps->count() == 10 && maker->step() == 9 && steps->currentRow() == 9, "the ten kinds are added in order");
    auto menu = maker->findChild<QMenu *>("makerAddMenu");
    menu->popup(shell.mapToGlobal(QPoint(40, 200)));
    QTest::qWait(80);
    Verify::captureWindow(menu, out, "add-menu");
    menu->hide();
    auto ids = [&] { QStringList l; for (int i = 0; i < draft.stepCount(); ++i) l << draft.stepId(i); return l; };
    auto order = ids();
    // What QListWidget does for a drop: row 9 goes before row 2.
    steps->model()->moveRow({}, 9, {}, 2);
    order.move(9, 2);
    check(wait([&] { return ids() == order; }, 1000) && maker->step() == 2 && steps->item(2)->text() == "3. Untitled", "a step dragged up lands where it was dropped");
    steps->model()->moveRow({}, 0, {}, 5);
    order.move(0, 4);
    check(wait([&] { return ids() == order; }, 1000) && maker->step() == 4, "and one dragged down");
    steps->setFocus();
    QTest::keyClick(steps, Qt::Key_Up, Qt::AltModifier);
    order.move(4, 3);
    check(ids() == order && maker->step() == 3 && shell.focusWidget() == steps, "Alt+Up moves a step and keeps the focus");
    click("makerStepDown");
    order.move(3, 4);
    check(ids() == order, "Move down does the reverse");
    click("makerStepDuplicate");
    check(draft.stepCount() == 11 && maker->step() == 5, "Duplicate puts the copy after the step");
    QTest::keyClick(steps, Qt::Key_Delete);
    check(ids() == order, "Delete removes it");
    QTest::keyClick(steps, Qt::Key_Z, Qt::ControlModifier);
    check(draft.stepCount() == 11, "Ctrl+Z brings it back");
    QTest::keyClick(steps, Qt::Key_Y, Qt::ControlModifier);
    maker->showTab("about");
    auto suggest = button("makerMinutesSuggest");
    const int minutes = Learn::suggestedMinutes(draft);
    check(minutes == 17 && suggest->text().contains("17"), "minutes are suggested from the steps");
    click("makerMinutesSuggest");
    check(lesson("minutes").toInt() == minutes && maker->findChild<QSpinBox *>("makerMinutes")->value() == minutes && !suggest->isVisible(), "and taken with one click");
    maker->showTab("steps");
    inThemes("steps");
    maker->showTab("check");
    check(wait([&] { return tabs->tabText(2).startsWith("Check ("); }, 2000) && checks->count() > 5, "Check lists what is missing: " + tabs->tabText(2));
    inThemes("check");
    int row = -1;
    for (int i = 0; i < checks->count(); ++i) if (checks->item(i)->text().startsWith("Step 6")) row = i;
    if (check(row >= 0, "a problem names its step")) {
        emit checks->itemActivated(checks->item(row));
        check(tabs->currentIndex() == 0 && maker->step() == 5, "and leads to it");
    }

    // The dock at its narrowest, and in every workspace.
    for (const auto id : {"about", "steps"}) {
        maker->showTab(id);
        shell.resizeDocks({maker}, {maker->minimumWidth()}, Qt::Horizontal);
        QTest::qWait(80);
        check(maker->findChild<QScrollArea *>("makerAboutScroll")->horizontalScrollBar()->maximum() == 0 && button("makerSave")->isVisible()
                  && maker->widget()->rect().contains(QRect(button("makerSave")->mapTo(maker->widget(), QPoint()), button("makerSave")->size())),
              QString("the %1 tab fits at %2 px").arg(id).arg(maker->width()));
        Verify::captureWindow(&shell, out, QString("narrow-") + id);
    }
    for (auto w : {Shell::Workspace::Editor, Shell::Workspace::Design, Shell::Workspace::Evolve}) {
        shell.selectWorkspace(w);
        QTest::qWait(120);
        bool alone = maker->isVisible() && maker->height() > 300;
        for (auto dock : shell.findChildren<QDockWidget *>())
            if (dock != maker && dock->isVisible() && !dock->isFloating() && shell.dockWidgetArea(dock) == Qt::RightDockWidgetArea)
                alone &= dock->geometry().right() < maker->x();
        check(alone, "the maker keeps its own column in workspace " + QString::number(int(w)));
        Verify::captureWindow(&shell, out, "workspace-" + QString::number(int(w)));
    }

    // Closing asks once.
    auto dialog = [&] { return maker->findChild<QMessageBox *>("makerUnsaved"); };
    auto answer = [&](const QString &which) {
        auto b = dialog() ? dialog()->findChild<QPushButton *>(which) : nullptr;
        if (b) QTest::mouseClick(b, Qt::LeftButton);
        return b && wait([&] { return !dialog(); }, 3000);
    };
    check(shell.unsavedDocuments().contains("the tutorial \"Tilt a plate\""), "Exit would name the unsaved tutorial");
    maker->close();
    check(maker->isVisible() && dialog() && dialog()->isVisible() && dialog()->text().contains("Tilt a plate"), "closing with changes asks first");
    maker->close();
    check(maker->findChildren<QMessageBox *>("makerUnsaved").size() == 1, "and asks only once");
    if (dialog()) Verify::captureWindow(dialog(), out, "unsaved");
    check(answer("makerUnsavedCancel") && maker->isVisible() && maker->unsaved() && !QDir(libraryPath).exists(), "Cancel keeps the maker and writes nothing");
    maker->close();
    check(answer("makerUnsavedSave") && !maker->isVisible() && QFile::exists(libraryPath + "/tilt-a-plate/lesson.json")
              && QFile::exists(libraryPath + "/tilt-a-plate/cube.fe"), "Save writes the tutorial and its file, then closes");
    check(!shell.unsavedDocuments().join(' ').contains("tutorial") && QDir(root + "/maker").entryList(QDir::Files).isEmpty(), "nothing unsaved or kept is left");

    // Edit your own: unfinished, so it cannot be started but it can be found.
    shell.showLearn("mine");
    QTest::qWait(60);
    auto edits = mine->findChildren<QPushButton *>("learnMineEdit");
    check(mine->entries().isEmpty() && mine->findChild<QWidget *>("learnMineUnfinished") && edits.size() == 1, "My tutorials shows an unfinished tutorial with Edit");
    Verify::captureWindow(learn, out, "mine-unfinished");
    if (edits.isEmpty()) return finish();
    QTest::mouseClick(edits[0], Qt::LeftButton);
    check(maker->isVisible() && !learn->isVisible() && ids() == order && !maker->unsaved() && tabs->currentIndex() == 0, "Edit opens it as it was saved");
    // Only the reading step stays, and gets its text, so that it loads.
    while (draft.stepCount() > 1) {
        maker->selectStep(draft.step(0).value("kind").toString() == "read" ? 1 : 0);
        click("makerStepDelete");
    }
    draft.setField(0, "title", "Look");
    draft.setField(0, "text", "Look at the plate.");
    QTest::keyClick(steps, Qt::Key_S, Qt::ControlModifier);
    check(!maker->unsaved() && message->text() == "Saved in My tutorials." && maker->library().list().size() == 1 && maker->library().unfinished().isEmpty(),
          "Ctrl+S saves it under the same name, now complete: " + message->text());

    // Copy a bundled tutorial.
    const auto *bundledEntry = Learn::bundled().find("mesh-target");
    if (!check(bundledEntry, "a bundled tutorial with a practice design is there")) return finish();
    shell.showLearn({}, bundledEntry->id);
    QTest::qWait(60);
    auto copy = learn->findChild<QPushButton *>("learnCopy");
    if (!check(copy && copy->isVisible(), "a bundled tutorial offers Copy to my tutorials")) return finish();
    Verify::captureWindow(learn, out, "copy");
    copy->click();   // it can be below the fold
    check(maker->isVisible() && !maker->unsaved() && lesson("title").toString() == bundledEntry->title + " (my version)"
              && draft.stepCount() == bundledEntry->steps && lesson("id").toString() != bundledEntry->id && maker->library().list().size() == 2,
          "the copy is saved under its own name and opened");
    const QString copyPath = libraryPath + "/" + lesson("id").toString() + "/lesson.json";
    QString why;
    check(shell.openTutorial(copyPath, &why), "the copy can be played " + why);
    shell.tutorial->close();
    shell.showLearn("mine");
    QTest::qWait(60);
    check(mine->entries().size() == 2 && mine->findChildren<QPushButton *>("learnMineEdit").size() == 2 && make->isVisible(), "both are in My tutorials, with Make one");
    learn->hide();

    // Another way in asks as well, and Discard loses only the changes.
    draft.setLessonField("title", "Changed");
    maker->make();
    check(answer("makerUnsavedDiscard") && maker->name() == "Untitled" && QFile::exists(copyPath) && maker->library().list().size() == 2, "Discard opens the new one and leaves the saved one");

    // A crash: the kept file is there while the change is unsaved.
    draft.setLessonField("title", "Half an idea");
    maker->showTab("steps");
    maker->findChild<QAction *>("makerAdd_read")->trigger();
    const QDir kept(root + "/maker");
    check(wait([&] { return kept.entryList({"*.json"}, QDir::Files).size() == 1; }, 4000), "the change is kept within seconds");
    QTest::qWait(1200);
    check(Learn::Autosave(root).left().isEmpty(), "a draft that is open is not offered");
    const QString file = kept.filePath(kept.entryList({"*.json"}, QDir::Files).value(0)), aside = out.filePath("kept.json"), left = kept.filePath("left.json");
    check(QFile::copy(file, aside), "the kept file is set aside, as a crash would leave it");
    maker->close();
    check(answer("makerUnsavedDiscard") && !maker->isVisible() && kept.entryList(QDir::Files).isEmpty(), "Discard on closing removes the kept draft");
    check(QFile::copy(aside, left), "the file of the crash is back");
    shell.showLearn("mine");
    QTest::qWait(60);
    auto recover = mine->findChild<QPushButton *>("learnMineRecover");
    if (!check(recover && recover->isVisible() && recover->accessibleName().contains("Half an idea"), "My tutorials offers the draft of the crash")) return finish();
    for (int theme : {1, 2}) {
        if (auto scheme = shell.findChild<QAction *>("themeScheme" + QString::number(theme))) scheme->trigger();
        QTest::qWait(120);
        Verify::captureWindow(learn, out, theme == 1 ? "kept-dark" : "kept-light");
    }
    QTest::mouseClick(recover, Qt::LeftButton);
    check(maker->isVisible() && maker->name() == "Half an idea" && draft.stepCount() == 1 && maker->unsaved() && !QFile::exists(left)
              && kept.entryList({"*.json"}, QDir::Files).size() == 1, "Open brings it back, still unsaved and still kept");
    Verify::captureWindow(&shell, out, "recovered");
    check(maker->save() && QFile::exists(libraryPath + "/half-an-idea/lesson.json") && kept.entryList(QDir::Files).isEmpty(), "Save ends it");
    QFile::copy(aside, left);
    shell.showLearn("mine");
    QTest::qWait(60);
    const auto asks = shell.confirmDiscard;
    bool agree = false;
    shell.confirmDiscard = [&](const QString &) { return agree; };
    QTest::mouseClick(mine->findChild<QPushButton *>("learnMineDiscard"), Qt::LeftButton);
    check(QFile::exists(left), "Discard asks before it deletes a kept draft");
    agree = true;
    QTest::mouseClick(mine->findChild<QPushButton *>("learnMineDiscard"), Qt::LeftButton);
    QTest::qWait(60);
    check(!QFile::exists(left) && !mine->findChild<QPushButton *>("learnMineRecover"), "and then it is gone");
    shell.confirmDiscard = asks;
    learn->hide();

    maker->close();
    check(!maker->isVisible() && !dialog(), "a saved tutorial closes without a question");
    check(engine.stateValues.value("state_revision").toString() == commands && shell.designUndo.index() == designIndex, "the model and the design were not touched");
    return finish();
}
