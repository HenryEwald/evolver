// gui/verify_designsavefollow.cpp
// The Design save review, and (D-244) that a user's workspace switch after a
// Save sends no command and replaces no document, in the real window against
// the real engine. Before D-244 the switch made the engine follow the saved
// Design file and Design follow the engine's datafile.
#include "verify_workspacecommon.h"
#include "commandhistory.h"
#include "shell.h"
#include "engine.h"
#include "cad/cadshell.h"
#include "cad/refcache.h"
#include "verifycapture.h"
#include <QApplication>
#include <QComboBox>
#include <QDialog>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QFrame>
#include <QLabel>
#include <QPushButton>
#include <QStatusBar>
#include <QTemporaryDir>
#include <QTextStream>
#include <QTimer>
#include <QToolButton>
#include <QMenu>
#include <QAction>
#include <QtTest/QTest>
#ifdef Q_OS_WIN
#include <fcntl.h>
#include <io.h>
#include <share.h>
#include <sys/stat.h>
#endif

namespace {
Fluid::FluidDesign looseDrop()
{
    using namespace Fluid;
    auto d = FluidDesign::empty();
    // This fixture tests refusal under physical gravity, not the zero-g default.
    d.units.system = "si";
    d.gravity.bond.clear();
    d.mesh.targetLength = "0.2";
    Feature drop;
    drop.id = Authoring::newAuthorId();
    drop.name = "Drop";
    drop.fluid = d.fluids[1].id;
    drop.dims = {{"width", "1"}, {"depth", "1"}, {"height", "1"}};
    d.features = {drop};
    return d;
}
Fluid::FluidDesign restingDrop()
{
    using namespace Fluid;
    auto d = looseDrop();
    Feature wall;
    wall.id = Authoring::newAuthorId();
    wall.name = "Plate";
    wall.kind = FeatureKind::Plate;
    wall.role = Role::Wall;
    wall.dims = {{"width", "10"}, {"depth", "10"}, {"thickness", "1"}};
    d.features.prepend(wall);
    d.angles = {{d.features[1].fluid, wall.id, "90"}};
    return d;
}
}

int verifyDesignSaveFollow(Shell &shell, Engine &engine, const QString &directory)
{
    QDir().mkpath(directory);
    QDir out(QFileInfo(directory).absoluteFilePath());
    QFile file(out.filePath("checks.txt"));
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text))
        return 2;
    QTextStream log(&file);
    bool passed = true;
    auto check = [&](bool ok, const QString &name) {
        log << (ok ? "PASS " : "FAIL ") << name << '\n';
        log.flush();
        passed &= ok;
    };
    auto wait = [&](auto predicate, int limit = 30000) {
        QElapsedTimer clock;
        clock.start();
        while (!predicate() && clock.elapsed() < limit)
            QTest::qWait(20);
        return predicate();
    };
    auto settled = [&] { return engine.ready && !engine.busy() && engine.haveState; };
    check(wait([&] { return !engine.busy() && engine.haveState && (engine.ready || engine.inputContext() == "file_name"); }), "real engine ready");
    // D-244: the fixed workspace bar is the user's switch in every workspace.
    auto mode = WorkspaceEvidence::selector(shell);
    check(mode != nullptr && mode->isVisible(), "workspace bar present");
    if (!mode) {
        log << "RESULT FAIL\n";
        return 1;
    }
    mode->setCurrentIndex(2);
    check(wait([&] { return shell.designMode; }), "Design workspace");
    // In Design the bar stays visible: the user leaves with one click on Evolve.
    auto toExplore = [&] {
        auto evolve = WorkspaceEvidence::barButton(shell, 0);
        check(shell.designMode && evolve && evolve->isVisible() && evolve->text() == "Evolve",
              "Design leaves through the workspace bar's Evolve button");
        WorkspaceEvidence::userSwitch(shell, 0);
        check(!shell.designMode && !shell.editorMode, "Evolve workspace after the bar click");
    };

    // The review is modal: answer it from a timer while exec() runs.
    struct Seen { bool shown = false; QString title, button; QStringList details; int cards = 0, errorCards = 0; bool hasHint = false; };
    auto answer = [&](const QString &stem, bool save, Seen *seen) {
        auto poll = new QTimer(&shell);
        auto clock = new QElapsedTimer;
        clock->start();
        QObject::connect(poll, &QTimer::timeout, &shell, [&, poll, clock, stem, save, seen] {
            auto dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget());
            if (!dialog || dialog->objectName() != "saveReview" || !dialog->isVisible()) {
                if (clock->elapsed() > 8000) {
                    poll->stop();
                    poll->deleteLater();
                    delete clock;
                }
                return;
            }
            poll->stop();
            poll->deleteLater();
            delete clock;
            seen->shown = true;
            for (auto label : dialog->findChildren<QLabel *>()) {
                if (label->objectName() == "saveReviewTitle")
                    seen->title = label->text();
                if (label->objectName() == "saveIssueDetail")
                    seen->details << label->text();
                if (label->objectName() == "saveIssueHint")
                    seen->hasHint = true;
            }
            for (auto card : dialog->findChildren<QFrame *>("saveIssue")) {
                ++seen->cards;
                seen->errorCards += card->property("error").toBool();
            }
            auto button = dialog->findChild<QPushButton *>(save ? "saveReviewSave" : "saveReviewCancel");
            if (auto primary = dialog->findChild<QPushButton *>("saveReviewSave"))
                seen->button = primary->text();
            QTest::qWait(250);
            Verify::captureWindow(dialog, out, stem);
            if (button)
                button->click();
        });
        poll->start(50);
    };

    // 1. A liquid with nothing under it: Generate refuses, the review says why.
    const auto loosePath = out.filePath("loose-drop.fe");
    QFile::remove(loosePath);
    shell.design = looseDrop();
    shell.designPath = loosePath;
    shell.designUndo.clear();
    shell.renderDesign();
    Seen cancelled;
    answer("review-errors", false, &cancelled);
    const bool cancelSaved = shell.runDesignAction("design.save");
    check(cancelled.shown && cancelled.title == "No model will be generated", "unsupported liquid shows the error review: " + cancelled.title);
    check(cancelled.cards == 1 && cancelled.errorCards == 1 && cancelled.hasHint && cancelled.button == "Save design only", "one error card with advice and a Save design only button");
    check(!cancelSaved && !QFile::exists(loosePath), "Cancel writes nothing");
    Seen kept;
    answer("review-errors-save", true, &kept);
    check(shell.runDesignAction("design.save") && kept.shown && QFile::exists(loosePath), "Save design only writes the file");
    auto bytesOf = [](const QString &path) { QFile f(path); return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray(); };
    const auto looseBytes = bytesOf(loosePath);
    check(looseBytes.contains("/* evolver-design 1") && !looseBytes.contains("// >>> design "), "the saved file holds the design and no model");
    const auto beforeApply = shell.historyRecords.size();
    check(!shell.runDesignAction("design.study_apply") && shell.studyValidation.isNull() &&
          shell.studyStatus.contains("has no support under gravity") &&
          shell.studyStatus.contains("Add a Wall") && shell.historyRecords.size()==beforeApply,
          "Apply shows the generation error and a repair hint without submitting a load");

    // 2. Warnings only: the model is generated; the review lists the caveat.
    const auto restingPath = out.filePath("resting-drop.fe");
    QFile::remove(restingPath);
    shell.design = restingDrop();
    shell.design.mesh.targetLength = "0.5";
    shell.designPath = restingPath;
    shell.designUndo.clear();
    shell.renderDesign();
    Seen warned;
    answer("review-warnings", true, &warned);
    const bool warnedSaved = shell.runDesignAction("design.save");
    log << "warnings review: " << warned.details.join(" | ") << '\n';
    check(warnedSaved && warned.shown && warned.title == "Check these warnings" && warned.errorCards == 0 && warned.cards >= 1 && warned.button == "Save",
          "mesh-length warning shows the warnings review: " + warned.title);
    check(bytesOf(restingPath).contains("// >>> design vertices"), "warnings-only save holds the generated model");

    // 3. A clean design saves without a review. The resting drop always warns
    // that its open-boundary (wetted) centroid is unavailable, so the clean
    // case keeps the Plate suppressed and gravity off: a closed free drop.
    shell.design.mesh.targetLength = "0.2";
    shell.design.gravity.enabled = false;
    shell.design.features[0].suppressed = true;
    Seen quiet;
    answer("review-none", true, &quiet);
    const bool quietSaved = shell.runDesignAction("design.save");
    log << "clean review: shown " << quiet.shown << " saved " << quietSaved << " status " << shell.statusBar()->currentMessage() << " | " << quiet.details.join(" | ") << '\n';
    check(quietSaved && !quiet.shown, "a design without problems saves without a review");
    QTest::qWait(200);

    // 4. D-244: Design -> Evolve after Save sends no command; the engine
    // keeps its model until the user opens or applies the file.
    const int recordsBefore = int(shell.historyRecords.size());
    const auto generationBefore = engine.stateGeneration;
    const auto modelBefore = shell.loadedModelPath;
    toExplore();
    QTest::qWait(500);
    check(int(shell.historyRecords.size()) == recordsBefore && engine.stateGeneration == generationBefore &&
          shell.loadedModelPath == modelBefore,
          QString("the switch sends no command and keeps the live model (history %1 -> %2, generation %3 -> %4)")
              .arg(recordsBefore).arg(shell.historyRecords.size()).arg(generationBefore).arg(engine.stateGeneration));
    check(Verify::captureWindow(&shell, out, "explore-after-design-save"), "capture Evolve after the switch");
    check(wait(settled) && shell.openModel(restingPath) &&
          wait([&] { return settled() && QFileInfo(shell.loadedModelPath) == QFileInfo(restingPath) && engine.stateGeneration > generationBefore && !shell.viewport->notice.startsWith("0 facets"); }, 60000),
          "an explicit Open loads the saved Design file: " + shell.loadedModelPath + " / " + shell.viewport->notice.section('\n', 0, 0));
    const int recordsLoaded = int(shell.historyRecords.size());
    check(recordsLoaded == recordsBefore + 1, "the Open sent one load");

    // 5. Back and forth without changes reloads nothing.
    WorkspaceEvidence::userSwitch(shell, 2);
    QTest::qWait(300);
    check(QFileInfo(shell.designPath) == QFileInfo(restingPath) && shell.design.features.size() == 2, "Design keeps the same file");
    toExplore();
    QTest::qWait(500);
    check(int(shell.historyRecords.size()) == recordsLoaded, "an unchanged file is not loaded again");

    // 6. D-244: Evolve -> Design keeps Design's own document; the engine's
    // datafile is not imported by a switch.
    mode->setCurrentIndex(2);
    shell.design = Fluid::FluidDesign::empty();
    shell.designPath.clear();
    shell.designUndo.clear();
    shell.designUndo.setClean();
    shell.renderDesign();
    toExplore();
    QTest::qWait(300);
    check(int(shell.historyRecords.size()) == recordsLoaded, "an untitled design leaves the engine model alone");
    WorkspaceEvidence::userSwitch(shell, 2);
    QTest::qWait(400);
    check(shell.designMode && shell.designPath.isEmpty() && shell.design.features.isEmpty() &&
          int(shell.historyRecords.size()) == recordsLoaded,
          "Design keeps its untitled document; the live datafile is not imported");
    check(Verify::captureWindow(&shell, out, "design-keeps-document"), "capture Design after the switch");

    // 7. The design-only file loads empty, and the viewport says why.
    mode->setCurrentIndex(0);
    check(wait(settled) && shell.openModel(loosePath), "open the design-only file in Evolve");
    check(wait([&] { return settled() && shell.viewport->notice.contains("no support under gravity"); }, 60000),
          "the empty model names the Generate refusal");
    QTest::qWait(300);
    check(Verify::captureWindow(&shell, out, "explore-empty-reason"), "capture the empty-model reason");

    // 8. An unsaved Design document is never replaced by a switch.
    mode->setCurrentIndex(2);
    QString why;
    check(shell.openDesign(restingPath, &why), "the resting drop reopened in Design " + why);
    auto edited = shell.design;
    edited.name = "Edited";
    shell.applyDesignEdit(edited, "Rename");
    const int recordsDirty = int(shell.historyRecords.size());
    toExplore();
    WorkspaceEvidence::userSwitch(shell, 2);
    QTest::qWait(300);
    check(QFileInfo(shell.designPath) == QFileInfo(restingPath) && shell.design.name == "Edited" && !shell.designUndo.isClean() &&
          int(shell.historyRecords.size()) == recordsDirty,
          "a dirty Design document stays open and the round trip sends no command");
    // 9. F1 (FIX-081): another program changes the design's file. Save asks;
    // declining keeps that version and the dirty document; replacing keeps
    // the other version beside the file as a .external copy.
    {
        const QByteArray other = bytesOf(restingPath) + "\n// edited by another program\n";
        {
            QFile f(restingPath);
            check(f.open(QIODevice::WriteOnly) && f.write(other) == other.size(), "F1 another program rewrites the design file");
        }
        int asked = 0;
        QString question;
        shell.confirmReplaceFile = [&](const QString &q) { ++asked; question = q; return false; };
        Seen declinedReview;
        answer("review-f1-declined", true, &declinedReview);
        const bool declinedSaved = shell.runDesignAction("design.save");
        log << "F1 save question: " << question << '\n';
        const bool declined = !declinedSaved && asked == 1 && bytesOf(restingPath) == other && !shell.designUndo.isClean() &&
                              shell.design.name == "Edited";
        check(declined, "F1 declined Save keeps the other program's bytes and the dirty design");
        shell.confirmReplaceFile = [&](const QString &q) { ++asked; question = q; return true; };
        Seen replacedReview;
        answer("review-f1-replaced", true, &replacedReview);
        const bool replacedSaved = shell.runDesignAction("design.save");
        const auto copies = QDir(out.path()).entryList({"resting-drop.fe.external-*"}, QDir::Files);
        const bool kept = copies.size() == 1 && bytesOf(out.filePath(copies.value(0))) == other;
        const bool replaced = replacedSaved && asked == 2 && bytesOf(restingPath) != other &&
                              bytesOf(restingPath).contains("Edited") && shell.designUndo.isClean() && kept;
        check(replaced, "F1 explicit replace saves the design and keeps the other version beside it");
        Seen againReview;
        answer("review-f1-again", true, &againReview);
        const bool againSaved = shell.runDesignAction("design.save");
        check(againSaved && asked == 2, "F1 a file Design wrote is saved again without a question");
        shell.confirmReplaceFile = nullptr;
    }

    // 10. FIX-081: Apply of a .evfd never replaces a datafile it did not write.
    // FIX-156: its check runs none of the design's own commands.
    {
        const auto design = out.filePath("sibling.evfd"), generated = out.filePath("sibling.generated.fe");
        const auto canary = QDir(engine.workingDirectory()).filePath("design-check-canary.txt");
        QFile::remove(design);
        QFile::remove(canary);
        const QByteArray foreign = "// another author's datafile\nvertices\n1 0 0 0\n2 1 0 0\nedges\n1 1 2\n";
        {
            QFile f(generated);
            check(f.open(QIODevice::WriteOnly) && f.write(foreign) == foreign.size(), "an unowned .generated.fe is in the way");
        }
        auto next = shell.design;
        next.userText = "\nread\nprintf \"ran\\n\" >>> \"design-check-canary.txt\"\n";
        shell.applyDesignEdit(next, "Commands");
        QString saveWhy;
        check(shell.saveDesign(design, &saveWhy), "the design saves as .evfd " + saveWhy);
        int asked = 0;
        shell.confirmReplaceFile = [&](const QString &) { ++asked; return false; };
        const int before = int(shell.historyRecords.size());
        check(shell.previewDesignStudy(true) && wait([&] { return shell.studyValidation.isNull(); }, 60000), "Apply validates");
        log << "sibling Apply: " << shell.studyStatus << '\n';
        check(asked == 1 && shell.studyStatus.startsWith("Not applied") && bytesOf(generated) == foreign &&
                  int(shell.historyRecords.size()) == before,
              "FIX-081 a declined Apply keeps the unowned datafile and loads nothing");
        check(!QFile::exists(canary), "FIX-156 the check before Apply runs no command of the design");
        QFile::remove(canary);
        shell.confirmReplaceFile = nullptr;
    }

    // 11. FIX-086: Save As with a CAD reference.
    {
        QTemporaryDir folder;
        QDir work(folder.path());
        work.mkpath("a");
        work.mkpath("b");
        Cad::RefData data;
        data.units = "m";
        data.format = "stl";
        data.mesh.v = {{0, 0, 0}, {1, 0, 0}, {0, 1, 0}, {0, 0, 1}};
        data.mesh.t = {{0, 2, 1}, {0, 1, 3}, {0, 3, 2}, {1, 2, 3}};
        Fluid::ReferenceBody body;
        body.name = "part.stl";
        body.source.path = work.filePath("part.stl");
        QString cadWhy;
        const auto first = work.filePath("a/part.evfd"), second = work.filePath("b/part.evfd");
        check(shell.saveDesign(first, &cadWhy) && Cad::commitImport(shell, data, body, &cadWhy) && shell.saveDesign(first, &cadWhy),
              "a design with one reference saved as a/part.evfd " + cadWhy);
        const auto firstCache = Cad::resolveCache(shell, shell.design.references.first());
        const auto cacheName = QFileInfo(firstCache).fileName();
        const auto secondCache = work.filePath("b/part.refs/" + cacheName);
        const auto x = [&] { const auto *d = Cad::referenceData(shell, shell.design.references.first()); return d ? d->mesh.v.value(0).x : -1; };
        // Equal basenames: b/part.evfd is a copy whose reference sits at x = 5.
        auto moved = data;
        for (auto &v : moved.mesh.v)
            v.x += 5;
        check(QFile::copy(first, second) && Cad::writeCache(secondCache, moved, &cadWhy) && shell.openDesign(second, &cadWhy, true) && x() == 5,
              "b/part.evfd shows its own reference " + cadWhy);
        const auto designBytes = bytesOf(second), cacheBytes = bytesOf(secondCache);
        check(shell.openDesign(first, &cadWhy, true) && x() == 0, "a/part.evfd shows its own reference " + cadWhy);
#ifdef Q_OS_WIN
        // The design file cannot be replaced: its caches go back as they were.
        int held = -1;
        _wsopen_s(&held, reinterpret_cast<const wchar_t *>(QDir::toNativeSeparators(second).utf16()), _O_RDONLY | _O_BINARY, _SH_DENYWR, _S_IREAD);
        const bool refused = held >= 0 && !shell.saveDesign(second, &cadWhy);
        if (held >= 0)
            _close(held);
        check(refused && bytesOf(second) == designBytes && bytesOf(secondCache) == cacheBytes && QFileInfo(shell.designPath) == QFileInfo(first),
              "FIX-086 a failed Save As leaves the destination's design and cache as they were: " + cadWhy);
#endif
        cadWhy.clear();
        check(shell.saveDesign(second, &cadWhy) && bytesOf(secondCache) == bytesOf(firstCache) && x() == 0,
              QString("FIX-086 Save As onto an equal basename shows this design's reference, not the replaced one (x %1) ").arg(x()) + cadWhy);
        // c/part.fe and c/part.evfd would share c/part.refs.
        work.mkpath("c");
        const auto sibling = work.filePath("c/part.fe"), siblingCache = work.filePath("c/part.refs/" + cacheName);
        check(shell.saveDesign(sibling, &cadWhy) && Cad::writeCache(siblingCache, moved, &cadWhy) && shell.openDesign(first, &cadWhy, true),
              "c/part.fe has its own reference " + cadWhy);
        const auto siblingBytes = bytesOf(siblingCache);
        cadWhy.clear();
        const bool shared = shell.saveDesign(work.filePath("c/part.evfd"), &cadWhy);
        check(!shared && cadWhy.contains("part.fe") && bytesOf(siblingCache) == siblingBytes && !QFile::exists(work.filePath("c/part.evfd")),
              "FIX-086 Save As beside a design that owns the same .refs folder is refused: " + cadWhy);
        check(shell.openDesign(restingPath, &cadWhy, true), "back to the resting drop " + cadWhy);
    }
    mode->setCurrentIndex(0);
    log << "RESULT " << (passed ? "PASS" : "FAIL") << '\n';
    return passed ? 0 : 1;
}
