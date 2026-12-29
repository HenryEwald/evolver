// D-297 Task 48: a tutorial is shared, deleted, imported and played; one whose
// datafile runs a program is asked about first.
#include "verify_learnforms.h"

#include "engine.h"
#include "learn/learnpages.h"
#include "learn/learnwindow.h"
#include "learn/maker.h"
#include "learn/package.h"
#include "learn/share.h"
#include "shell.h"
#include "tutorial/player.h"
#include "verifycapture.h"
#include "viewport.h"

#include <QAbstractButton>
#include <QAction>
#include <QDialog>
#include <QDirIterator>
#include <QDropEvent>
#include <QElapsedTimer>
#include <QFile>
#include <QJsonArray>
#include <QLabel>
#include <QListWidget>
#include <QMimeData>
#include <QPushButton>
#include <QToolButton>
#include <QtTest/QTest>

void verifyLearnShare(Shell &shell, Engine &engine, const QDir &out, const std::function<bool(bool, const QString &)> &check)
{
    const auto wait = [](auto done, int limit = 5000) {
        QElapsedTimer clock;
        clock.start();
        while (!done() && clock.elapsed() < limit) QTest::qWait(20);
        return bool(done());
    };
    const QString root = shell.tutorial->practiceRoot, library = root + "/library", work = root + "/shared";
    QDir().mkpath(work);
    const auto write = [](const QString &path, const QByteArray &bytes) {
        QFile file(path);
        return file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size();
    };
    const auto disk = [&] {
        QStringList l;
        for (QDirIterator it(library, QDir::Files | QDir::Hidden, QDirIterator::Subdirectories); it.hasNext();) {
            it.next();
            l << it.filePath() + QString::number(it.fileInfo().size());
        }
        l.sort();
        return l;
    };
    auto &share = Learn::Share::of(shell);
    const auto sheet = [&](const QString &name) { return share.sheet() && share.sheet()->isVisible() && share.sheet()->objectName() == name ? share.sheet() : nullptr; };
    const auto text = [&](const QString &object) {
        QStringList l;
        if (share.sheet()) for (auto label : share.sheet()->findChildren<QLabel *>(object)) l << label->text();
        return l.join('\n');
    };
    const auto press = [&](const QString &object) {
        auto b = share.sheet() ? share.sheet()->findChild<QAbstractButton *>(object) : nullptr;
        if (!check(b && b->isVisible() && b->isEnabled(), object + " can be pressed")) return;
        QTest::mouseClick(b, Qt::LeftButton);
        QTest::qWait(40);
    };
    const auto pictures = [&](const QString &name) {
        for (int theme : {1, 2}) {
            if (auto scheme = shell.findChild<QAction *>("themeScheme" + QString::number(theme))) scheme->trigger();
            QTest::qWait(100);
            if (share.sheet()) Verify::captureWindow(share.sheet(), out, name + (theme == 1 ? "-dark" : "-light"));
        }
    };

    // Made in the maker, with a practice file that names a folder.
    QFile cube("fe/cube.fe");
    if (!check(cube.open(QIODevice::ReadOnly), "cube.fe is there")) return;
    const QByteArray model = cube.readAll();
    const QString plate = work + "/plate.fe";
    write(plate, "// from C:\\Users\\Somebody\\plate.fe\n" + model);
    auto *maker = shell.maker();
    maker->make();
    if (auto *discard = shell.findChild<QAbstractButton *>("makerUnsavedDiscard")) discard->click();
    QTest::qWait(50);
    auto &draft = maker->draft();
    draft.setLessonField("title", "Pass it on");
    draft.setLessonField("summary", "A tutorial to send.");
    draft.setLessonField("objective", "See it arrive.");
    draft.setLessonField("level", "intermediate");
    maker->chooseFile = [&] { return plate; };
    maker->findChild<QAbstractButton *>("makerPracticeChoose")->click();
    maker->showTab("steps");
    draft.addStep("read");
    maker->selectStep(0);
    draft.setField(0, "title", "Look");
    auto *shareButton = maker->findChild<QToolButton *>("makerShare");
    if (!check(shareButton && shareButton->isVisible() && shareButton->isEnabled(), "the maker offers Share")) return;
    QTest::mouseClick(shareButton, Qt::LeftButton);
    check(!share.sheet() && maker->shownTab() == "check" && maker->errors() > 0, "with an error it shows Check instead");
    draft.setField(0, "text", "Look at the plate.");
    const QString file = work + "/pass-it-on.evtutorial";
    QString suggested;
    share.chooseTarget = [&](const QString &s) { suggested = s; return QString(work + "/pass-it-on"); };
    QTest::mouseClick(shareButton, Qt::LeftButton);
    check(sheet("tutorialShare") && !maker->unsaved(), "without one it saves and shows the Share sheet");
    press("tutorialSheetCancel");
    check(!share.sheet() && !QFile::exists(file), "Cancel writes no file");

    auto shownEntry = [&](const QString &id) {
        for (const auto &e : shell.learnWindow->mine()->entries()) if (e.id == id) return e;
        return Learn::Entry();
    };
    const auto rowButton = [&](const QString &object, const QString &title) -> QAbstractButton * {
        for (auto b : shell.learnWindow->mine()->findChildren<QAbstractButton *>(object)) if (b->isVisible() && b->accessibleName().endsWith(" " + title)) return b;
        return nullptr;
    };
    const auto rowPress = [&](const QString &object, const QString &title) {
        auto b = rowButton(object, title);
        if (!check(b, object + " is there for " + title)) return;
        b->click();   // it can be below the fold
        QTest::qWait(40);
    };
    shell.showLearn("mine");
    QTest::qWait(80);
    auto *learn = shell.learnWindow;
    const QString id = draft.lesson().value("id").toString();
    check(!shownEntry(id).id.isEmpty(), "it is in My tutorials");
    Verify::captureWindow(learn, out, "share-mine");
    rowPress("learnMineShare", "Pass it on");
    auto *files = share.sheet() ? share.sheet()->findChild<QListWidget *>("tutorialSheetFiles") : nullptr;
    check(sheet("tutorialShare") && text("tutorialSheetTitle") == "Pass it on" && text("tutorialSheetFacts").startsWith("1 step") && files && files->count() == 1
              && files->item(0)->text().startsWith("plate.fe") && text("tutorialSheetSize").contains("kB", Qt::CaseInsensitive), "Share lists the contents and the size: " + text("tutorialSheetSize"));
    check(text("tutorialSheetWarnings").contains("plate.fe: C:\\Users\\Somebody\\plate.fe (line 1)"), "and warns of a folder: " + text("tutorialSheetWarnings"));
    pictures("share-sheet");
    press("tutorialShareSave");
    QFile made(file);
    check(!share.sheet() && made.open(QIODevice::ReadOnly) && suggested.endsWith("/" + id + ".evtutorial"), "Save file writes one .evtutorial file, suggested as " + suggested.section('/', -1));
    const QByteArray sent = made.readAll();
    made.close();

    // Delete.
    const QString bin = work + "/bin";
    if (!qEnvironmentVariableIsSet("EVOLVER_MAKER_REAL_BIN"))   // the gate leaves the user's recycle bin alone
        share.trash = [&](const QString &folder) { return QDir().rename(folder, bin); };
    const auto before = disk();
    rowPress("learnMineDelete", "Pass it on");
    check(sheet("tutorialDelete") && text("tutorialSheetTitle").contains("\"Pass it on\""), "Delete asks first");
    pictures("share-delete");
    QTest::keyClick(share.sheet()->focusWidget(), Qt::Key_Return);
    QTest::qWait(40);
    check(!share.sheet() && disk() == before, "Enter there is Cancel");
    rowPress("learnMineDelete", "Pass it on");
    press("tutorialDeleteConfirm");
    check(!share.sheet() && !QFileInfo::exists(library + "/" + id) && !rowButton("learnMineDelete", "Pass it on") && !maker->isVisible() && maker->name() == "Untitled"
              && !maker->unsaved(), "Delete takes it away, also from the maker");
    if (share.trash) check(QFile::exists(bin + "/lesson.json"), "its files went to the bin");

    // Import, from the button.
    const auto none = disk();
    const auto command = engine.stateValues.value("state_revision").toString();
    auto *import = learn->mine()->findChild<QAbstractButton *>("learnMineImport");
    if (!check(import && import->isVisible(), "My tutorials offers Import")) return;
    share.chooseImport = [&] { return file; };
    QTest::mouseClick(import, Qt::LeftButton);
    check(sheet("tutorialImport") && text("tutorialSheetTitle") == "Pass it on" && text("tutorialSheetFacts").startsWith("1 step") && text("tutorialSheetWarnings").isEmpty()
              && share.sheet()->findChild<QListWidget *>("tutorialSheetFiles")->count() == 1, "the Import sheet says what is in it");
    pictures("share-import");
    press("tutorialSheetCancel");
    check(!share.sheet() && disk() == none, "Cancel writes nothing");

    // Dropped on each view, and on Learn.
    const auto drop = [&](QWidget *on, const QString &path) {
        QMimeData mime;
        mime.setUrls({QUrl::fromLocalFile(path)});
        const QPoint at = on->rect().center();
        QDragEnterEvent enter(at, Qt::CopyAction, &mime, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(on, &enter);
        if (!enter.isAccepted()) return false;
        QDropEvent fall(at, Qt::CopyAction, &mime, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(on, &fall);
        return fall.isAccepted();
    };
    check(learn->acceptDrops() && drop(learn, file) && wait([&] { return sheet("tutorialImport"); }, 1000), "a file dropped on Learn is imported");
    check(!drop(&shell, file), "a second one is not taken while the sheet is open");
    if (share.sheet()) press("tutorialSheetCancel");
    learn->hide();
    for (auto w : {Shell::Workspace::Editor, Shell::Workspace::Design, Shell::Workspace::Evolve}) {
        shell.selectWorkspace(w, Shell::WorkspaceReason::User);
        QTest::qWait(80);
        QWidget *on = w == Shell::Workspace::Editor ? static_cast<QWidget *>(&shell) : shell.viewport;
        const bool taken = drop(on, file) && wait([&] { return sheet("tutorialImport"); }, 1000);
        check(shell.acceptDrops() && taken && share.sheet()->parentWidget() == &shell, "and on workspace " + QString::number(int(w)));
        if (share.sheet()) press("tutorialSheetCancel");
    }
    // What File > Open, Open recent and the Editor's Open call.
    check(!shell.openSharedDatafile(file, "Open") && sheet("tutorialImport"), "File > Open shows the same sheet");
    check(disk() == none, "nothing was written by any of them");
    press("tutorialImportAdd");
    check(wait([&] { return learn->isVisible(); }) && learn->currentPage() == "mine" && QFile::exists(library + "/" + id + "/plate.fe") && !shownEntry(id).id.isEmpty(),
          "Add puts it in My tutorials");
    check(!shell.tutorial->active() && !shell.tutorial->cardOpen() && engine.stateValues.value("state_revision").toString() == command, "and nothing starts");
    learn->startLesson(shownEntry(id), false, {});
    check(wait([&] { return shell.tutorial->active() && !engine.busy() && shell.loadedModelPath.endsWith("plate.fe"); }, 20000), "it can be played, with its own file");
    shell.showLearn("mine");
    QTest::qWait(60);
    rowPress("learnMineDelete", "Pass it on");
    check(sheet("tutorialRefused") && text("tutorialSheetWarnings").contains("running"), "a tutorial that runs is not deleted");
    press("tutorialSheetCancel");
    shell.tutorial->close();

    // A datafile that runs a program.
    Learn::Draft bad;
    QStringList problems, warnings;
    check(Learn::Package::read(sent, &bad, &problems, &warnings) && warnings.isEmpty(), "the shared file reads again");
    bad.setLessonField("title", "Not so <b>nice</b>");
    bad.setLessonField("id", "not-so-nice");
    bad.addFile("plate.fe", model + "\nread\nsystem \"echo hello\"\n");
    const QString risky = work + "/risky.evtutorial", broken = work + "/broken.evtutorial";
    write(risky, Learn::Package::write(bad, &problems));
    write(broken, sent.left(sent.size() / 2));
    const auto two = disk();
    share.import(risky);
    auto *cancel = share.sheet() ? share.sheet()->findChild<QPushButton *>("tutorialSheetCancel") : nullptr;
    check(sheet("tutorialImport") && text("tutorialSheetWarnings").contains("plate.fe can run other programs: system (line ")
              && text("tutorialSheetTitle") == "Not so <b>nice</b>" && share.sheet()->findChild<QLabel *>("tutorialSheetTitle")->textFormat() == Qt::PlainText,
          "a datafile with system is named: " + text("tutorialSheetWarnings"));
    check(cancel && cancel->isDefault() && share.sheet()->focusWidget() == cancel, "Cancel is the default");
    pictures("share-risky");
    if (cancel) QTest::keyClick(cancel, Qt::Key_Return);
    QTest::qWait(40);
    check(!share.sheet() && disk() == two && !QFileInfo::exists(library + "/not-so-nice"), "Cancel writes nothing");
    share.import(risky);
    press("tutorialImportAdd");
    check(QFile::exists(library + "/not-so-nice/plate.fe") && !shell.tutorial->active(), "Add anyway adds it, and it does not start");
    share.import(broken);
    check(sheet("tutorialRefused") && !text("tutorialSheetWarnings").isEmpty() && !share.sheet()->findChild<QAbstractButton *>("tutorialImportAdd"),
          "a damaged file is refused: " + text("tutorialSheetWarnings"));
    Verify::captureWindow(share.sheet(), out, "share-refused");
    press("tutorialSheetCancel");
    share.chooseImport = nullptr;
    share.chooseTarget = nullptr;
    share.trash = nullptr;
    learn->hide();
}
