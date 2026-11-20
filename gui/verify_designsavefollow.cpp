// gui/verify_designsavefollow.cpp
// The Design save review and the open .fe following a user's workspace switch,
// in the real window against the real engine.
#include "shell.h"
#include "engine.h"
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
#include <QTextStream>
#include <QTimer>
#include <QToolButton>
#include <QMenu>
#include <QAction>
#include <QtTest/QTest>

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
    auto mode = shell.findChild<QComboBox *>("workspaceMode");
    check(mode != nullptr, "workspace selector present");
    if (!mode) {
        log << "RESULT FAIL\n";
        return 1;
    }
    mode->setCurrentIndex(2);
    check(wait([&] { return shell.designMode; }), "Design workspace");
    // In Design the selector is hidden: the user leaves through the ribbon's
    // workspace menu.
    auto toExplore = [&] {
        auto button = shell.findChild<QToolButton *>("ribbonWorkspace");
        const auto actions = button && button->menu() ? button->menu()->actions() : QList<QAction *>();
        check(shell.designMode && !mode->isVisible() && !actions.isEmpty() && actions[0]->text() == "Explore / Evolve",
              "Design leaves through the ribbon workspace menu");
        if (!actions.isEmpty())
            actions[0]->trigger();
        check(!shell.designMode, "Explore / Evolve workspace after the ribbon choice");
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

    // 4. Design -> Explore / Evolve: the saved file opens in the engine.
    const int recordsBefore = int(shell.historyRecords.size());
    const auto generationBefore = engine.stateGeneration;
    toExplore();
    check(wait([&] { return settled() && QFileInfo(shell.loadedModelPath) == QFileInfo(restingPath) && engine.stateGeneration > generationBefore && !shell.viewport->notice.startsWith("0 facets"); }, 60000),
          "Explore / Evolve opens the Design file: " + shell.loadedModelPath + " / " + shell.viewport->notice.section('\n', 0, 0));
    QTest::qWait(400);
    check(Verify::captureWindow(&shell, out, "explore-follows-design"), "capture Explore after the switch");
    const int recordsLoaded = int(shell.historyRecords.size());
    check(recordsLoaded > recordsBefore, "the switch sent one load");

    // 5. Back and forth without changes reloads nothing.
    mode->setCurrentIndex(2);
    emit mode->activated(2);
    QTest::qWait(300);
    check(QFileInfo(shell.designPath) == QFileInfo(restingPath) && shell.design.features.size() == 2, "Design keeps the same file");
    toExplore();
    QTest::qWait(500);
    check(int(shell.historyRecords.size()) == recordsLoaded, "an unchanged file is not loaded again");

    // 6. Explore / Evolve -> Design: the engine's datafile becomes the document.
    mode->setCurrentIndex(2);
    shell.design = Fluid::FluidDesign::empty();
    shell.designPath.clear();
    shell.designUndo.clear();
    shell.designUndo.setClean();
    shell.renderDesign();
    toExplore();
    QTest::qWait(300);
    check(int(shell.historyRecords.size()) == recordsLoaded, "an untitled design leaves the engine model alone");
    mode->setCurrentIndex(2);
    emit mode->activated(2);
    check(wait([&] { return QFileInfo(shell.designPath) == QFileInfo(restingPath) && shell.design.features.size() == 2; }, 5000),
          "Design opens the file Explore / Evolve holds");
    QTest::qWait(300);
    check(Verify::captureWindow(&shell, out, "design-follows-explore"), "capture Design after the switch");

    // 7. The design-only file loads empty, and the viewport says why.
    mode->setCurrentIndex(0);
    check(wait(settled) && shell.openModel(loosePath), "open the design-only file in Explore / Evolve");
    check(wait([&] { return settled() && shell.viewport->notice.contains("no support under gravity"); }, 60000),
          "the empty model names the Generate refusal");
    QTest::qWait(300);
    check(Verify::captureWindow(&shell, out, "explore-empty-reason"), "capture the empty-model reason");

    // 8. An unsaved Design document is never replaced by a switch.
    mode->setCurrentIndex(2);
    auto edited = shell.design;
    edited.name = "Edited";
    shell.applyDesignEdit(edited, "Rename");
    mode->setCurrentIndex(2);
    emit mode->activated(2);
    QTest::qWait(300);
    check(QFileInfo(shell.designPath) == QFileInfo(restingPath) && shell.design.name == "Edited" && !shell.designUndo.isClean(),
          "a dirty Design document stays open");
    mode->setCurrentIndex(0);
    log << "RESULT " << (passed ? "PASS" : "FAIL") << '\n';
    return passed ? 0 : 1;
}
