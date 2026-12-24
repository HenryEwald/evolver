// SE-FIT E4 (D-EXP-10): --verify-viewer DIR. The read-only viewer with no
// project: the GUI starts without a model, a folder with one saved mesh is
// opened on the Sequence tab, and the viewer is opened, rotated with mouse
// events sent to its viewport, inspected and closed. Two more frames carry
// executable input (a read section that writes files, and load_library).
// Checks that none of it runs, that no file outside this route's folder is
// written, and that the document, Undo, History and the empty live engine
// are unchanged. No global input.
#include "readonlyviewer.h"
#include "sequencepanel.h"
#include "../commandhistory.h"
#include "../engine.h"
#include "../shell.h"
#include "../viewport.h"
#include <QAbstractSpinBox>
#include <QApplication>
#include <QComboBox>
#include <QCryptographicHash>
#include <QDir>
#include <QDirIterator>
#include <QDockWidget>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QLabel>
#include <QLineEdit>
#include <QMouseEvent>
#include <QPlainTextEdit>
#include <QPointer>
#include <QProcess>
#include <QPushButton>
#include <QScreen>
#include <QTabWidget>
#include <QTableWidget>
#include <QTextEdit>
#include <QTextStream>
#include <QWheelEvent>
#include <QWindow>
#include <QtTest/QTest>

int verifyViewer(Shell &shell, Engine &engine, const QString &directory)
{
    QDir().mkpath(directory);
    const QDir out(QFileInfo(directory).absoluteFilePath());
    QFile file(out.filePath("checks.txt"));
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) return 2;
    QTextStream log(&file);
    bool passed = true;
    auto check = [&](bool ok, const QString &name) {
        log << (ok ? "PASS " : "FAIL ") << name << Qt::endl;
        passed &= ok;
    };
    auto waitFor = [&](auto pred, int limit = 30000) {
        QElapsedTimer t; t.start();
        while (!pred() && t.elapsed() < limit) QTest::qWait(20);
        return bool(pred());
    };
    // Names, sizes, times and contents of every file below a folder.
    auto digest = [](const QString &path) {
        QStringList rows;
        QDirIterator it(path, QDir::Files | QDir::Hidden, QDirIterator::Subdirectories);
        while (it.hasNext()) {
            QFile f(it.next());
            const QByteArray body = f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
            rows << it.filePath() + '|' + QString::number(it.fileInfo().lastModified().toMSecsSinceEpoch()) + '|' +
                        QString::fromLatin1(QCryptographicHash::hash(body, QCryptographicHash::Sha256).toHex());
        }
        rows.sort();
        return rows;
    };
    auto noModel = [&] {
        return !engine.busy() && !engine.failed && !engine.finished && engine.haveState && engine.boundary == "NO_MODEL" &&
               !engine.stateValues.value("model_present").toBool();
    };

    // ---- 1. started with no project ----
    check(waitFor(noModel), "the GUI started with no model: the live engine waits at NO_MODEL");
    check(shell.loadedModelPath.isEmpty() && shell.designPath.isEmpty() && shell.historyRecords.isEmpty(),
          "no model, no design file and an empty History");
    check(shell.isVisible() && shell.windowHandle() && shell.windowHandle()->isExposed() && shell.frameGeometry().right() < 0,
          "real window exposed off the desktop");

    // ---- 2. the folder: a plain mesh and two frames with executable input ----
    const QString fixture = QDir(engine.workingDirectory())
                                .filePath("planning/gui/validation/se-fit-export/fixtures/bubble/bubble_1.dmp");
    const QString frames = out.filePath("frames"), canary = out.filePath("canary");
    for (const QString &d : {frames, canary}) { QDir(d).removeRecursively(); QDir().mkpath(d); }
    QFile cube(QDir(engine.workingDirectory()).filePath("fe/cube.fe"));
    QByteArray mesh = cube.open(QIODevice::ReadOnly) ? cube.readAll().replace("\r\n", "\n") : QByteArray();
    if (const int at = mesh.indexOf("\nread"); at >= 0) mesh.truncate(at + 1);
    auto write = [&](const QString &name, const QByteArray &body) {
        QFile f(QDir(frames).filePath(name));
        return f.open(QIODevice::WriteOnly) && f.write(body) == body.size();
    };
    const QByteArray target = QDir::fromNativeSeparators(canary).toUtf8();
    check(!mesh.isEmpty() && QFile::copy(fixture, QDir(frames).filePath("bubble_1.dmp")) &&
              write("script_2.fe", mesh + "\nread printf \"same line\" >>> \"" + target + "/line.txt\"\n"
                                          "r\ndump \"" + target + "/dump.fe\"\nprintf \"ran\" >>> \"" + target + "/printf.txt\"\n") &&
              write("library_3.fe", "load_library \"" + target + "/none.dll\"\n" + mesh),
          "folder built: a saved mesh, a mesh with a read section that refines and writes, and one with load_library");
    const QStringList frames0 = digest(frames);

    // ---- 3. baseline of everything that must not change ----
    check(shell.selectWorkspace(Shell::Workspace::Design) && shell.showDesignPanel("Results"), "Design workspace, Results dock shown");
    QTest::qWait(200);
    const auto design0 = shell.design.serialize();
    const int undo0 = shell.designUndo.count(), shells0 = int(QApplication::topLevelWidgets().size());
    const quint64 rev0 = engine.stateRevision, gen0 = engine.stateGeneration;
    const QString store = shell.checkpointDirectory();
    const QStringList store0 = store.isEmpty() ? QStringList() : digest(store);
    log << "  checkpoint store " << (store.isEmpty() ? QString("default") : store) << Qt::endl;

    // ---- 4. open the folder on the Sequence tab ----
    auto *c = SequenceController::of(&shell);
    c->chooseFolder = [&] { return frames; };
    auto *tabs = shell.designResultsDock ? shell.designResultsDock->findChild<QTabWidget *>("fluidResultsTabs") : nullptr;
    for (int i = 0; tabs && i < tabs->count(); ++i) if (tabs->tabText(i) == "Sequence") tabs->setCurrentIndex(i);
    QTest::qWait(50);
    auto button = [&](const char *name) { return tabs ? tabs->findChild<QPushButton *>(name) : nullptr; };
    check(button("sequence_openViewer") && !button("sequence_openViewer")->isEnabled(), "the viewer button is disabled before a mesh is open");
    check(button("sequence_choose") && button("sequence_choose")->isEnabled(), "Choose folder... is enabled with no project");
    if (button("sequence_choose")) button("sequence_choose")->click();
    auto state = [&](const QString &name) {
        for (const auto &f : c->listing().frames) if (f.name == name) return f.state;
        return Sequence::State::Unread;
    };
    auto indexOf = [&](const QString &name) {
        for (int i = 0; i < c->listing().frames.size(); ++i) if (c->listing().frames[i].name == name) return i;
        return -1;
    };
    auto settled = [&] {
        for (const auto &f : c->listing().frames) if (f.state == Sequence::State::Unread || f.state == Sequence::State::Reading) return false;
        return c->listing().frames.size() == 3 && c->readerEngines() == 0;
    };
    check(waitFor(settled, 60000), "three frames read; the reader engine is closed");

    // ---- 5. nothing in the files ran ----
    const int plain = indexOf("bubble_1.dmp"), script = indexOf("script_2.fe"), library = indexOf("library_3.fe");
    check(state("bubble_1.dmp") == Sequence::State::Ready && c->frameTriangles(plain) == 96, "the saved mesh is ready with 96 triangles");
    check(state("script_2.fe") == Sequence::State::Ready && c->frameTriangles(script) == 24,
          QString("the frame with a read section shows its written mesh, not the refined one (%1 triangles, 24 written)")
              .arg(c->frameTriangles(script)));
    check(digest(canary).isEmpty(), "its commands wrote no file");
    const QString why = library >= 0 ? c->listing().frames[library].problem : QString();
    check(state("library_3.fe") == Sequence::State::Malformed && why.contains("5904"), "load_library is refused: " + why.simplified());

    // ---- 6. open, inspect, rotate ----
    c->select(plain);
    QTest::qWait(100);
    check(button("sequence_openViewer") && button("sequence_openViewer")->isEnabled(), "the viewer button is enabled for the saved mesh");
    if (button("sequence_openViewer")) button("sequence_openViewer")->click();
    QPointer<ReadonlyViewer> viewer(c->viewerWindow());
    Viewport *view = viewer ? viewer->viewport() : nullptr;
    const bool shown = view && waitFor([&] { return viewer->windowHandle() && viewer->windowHandle()->isExposed() && view->frames > 0; }, 10000);
    check(shown && view->isValid() && view->failure.isEmpty() && viewer->frameGeometry().right() < 0, "the viewer painted in a real OpenGL window");
    if (!shown) { log << "RESULT FAIL" << Qt::endl; return 1; }
    check(viewer->sourceName() == "bubble_1.dmp" && view->exportPreviewScene().triangles.size() == 96 &&
              viewer->infoText().contains("96 triangles") && viewer->infoText().contains("Read-only"),
          "it names the file, its triangle count and the read-only state");
    int inputs = int(viewer->findChildren<QLineEdit *>().size() + viewer->findChildren<QTextEdit *>().size() +
                     viewer->findChildren<QPlainTextEdit *>().size() + viewer->findChildren<QAbstractSpinBox *>().size() +
                     viewer->findChildren<QComboBox *>().size());
    int shells = 0;
    for (QWidget *top : QApplication::topLevelWidgets()) shells += dynamic_cast<Shell *>(top) != nullptr;
    check(inputs == 0 && viewer->findChildren<QPushButton *>().size() == 1 && !viewer->findChild<QProcess *>() && shells == 1,
          "no editable field, one Close button, no process, and one workspace window");
    check(!view->submitSection && !view->designDragStarted && !view->designDragged && !view->commandHandleStarted &&
              !view->designPicked && !view->designKey && !view->contextRequested && !view->picked,
          "no edit, pick, key, section or context-menu handler is connected to its viewport");
    auto shot = [&](const char *name) { viewer->screen()->grabWindow(viewer->winId()).save(out.filePath(name)); };
    shot("viewer.png");
    auto send = [&](QEvent::Type type, QPointF at, Qt::MouseButton b, Qt::MouseButtons held) {
        QMouseEvent e(type, at, QPointF(view->mapToGlobal(at.toPoint())), b, held, Qt::NoModifier);
        QApplication::sendEvent(view, &e);
    };
    auto drag = [&](Qt::MouseButton b) {
        const Camera before = view->camera;
        const QImage picture = view->grabFramebuffer();
        const QPointF from(view->width() * 0.5, view->height() * 0.5);
        send(QEvent::MouseButtonPress, from, b, b);
        for (int i = 1; i <= 8; ++i) { send(QEvent::MouseMove, from + QPointF(16 * i, 7 * i), Qt::NoButton, b); QTest::qWait(15); }
        send(QEvent::MouseButtonRelease, from + QPointF(128, 56), b, Qt::NoButton);
        QTest::qWait(200);
        return view->camera.differsFrom(before, 1e-6) && view->grabFramebuffer() != picture;
    };
    check(drag(Qt::LeftButton), "a left drag rotates the picture, as its tooltip says");
    shot("viewer-rotated.png");
    const Camera beforeWheel = view->camera;
    const QPointF centre(view->width() * 0.5, view->height() * 0.5);
    QWheelEvent wheel(centre, QPointF(view->mapToGlobal(centre.toPoint())), {}, QPoint(0, 240), Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
    QApplication::sendEvent(view, &wheel);
    QTest::qWait(300);
    check(view->camera.differsFrom(beforeWheel, 1e-6), "the wheel zooms, as its tooltip says");
    for (int key : {int(Qt::Key_Delete), int(Qt::Key_Return), int(Qt::Key_Escape)}) QTest::keyClick(view, Qt::Key(key));
    QTest::keyClick(view, Qt::Key_S, Qt::ControlModifier);
    QTest::keyClick(view, Qt::Key_Z, Qt::ControlModifier);
    QTest::qWait(200);
    check(viewer && view->exportPreviewScene().triangles.size() == 96 && QApplication::activeModalWidget() == nullptr,
          "Delete, Enter, Esc, Ctrl+S and Ctrl+Z in the viewer change nothing and open no dialog");

    // ---- 7. close, and nothing was written or changed ----
    if (auto *close = viewer->findChild<QPushButton *>("readonlyViewer_close")) close->click();
    check(waitFor([&] { return viewer.isNull(); }, 5000) && !c->viewerWindow() && shell.isVisible(), "Close destroys the viewer; the main window stays");
    check(shell.design.serialize() == design0 && shell.designUndo.count() == undo0 && shell.designPath.isEmpty() && shell.loadedModelPath.isEmpty(),
          "the Design document, its Undo and its unsaved state are unchanged; no model was loaded");
    check(noModel() && engine.stateRevision == rev0 && engine.stateGeneration == gen0 && shell.historyRecords.isEmpty(),
          "the live engine still has no model, the same revision and an empty History");
    check(digest(frames) == frames0 && digest(canary).isEmpty(), "the opened folder is byte and time identical; no file was written by a frame");
    check(!store.isEmpty() && digest(store) == store0, "no autosave or checkpoint was written");
    log << "  top-level widgets " << shells0 << " -> " << QApplication::topLevelWidgets().size() << Qt::endl;

    log << (passed ? "RESULT PASS" : "RESULT FAIL") << Qt::endl;
    return passed ? 0 : 1;
}
