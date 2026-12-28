// D-297 Task 21: a tutorial on the user's open model, with the real engine.
// The model comes back to 1e-12 from the checkpoint the start saved; a busy
// engine refuses the start; a model loaded meanwhile is named; and closing the
// application during the tutorial leaves a checkpoint another window restores.
#include "engine.h"
#include "learn/learndetail.h"
#include "learn/learnwindow.h"
#include "learn/progress.h"
#include "shell.h"
#include "tutorial/card.h"
#include "tutorial/player.h"
#include "verify_learnwalk.h"
#include "verifycapture.h"
#include "viewport.h"

#include <QAction>
#include <QApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QLabel>
#include <QMessageBox>
#include <QPushButton>
#include <QRadioButton>
#include <QTextStream>
#include <QtTest/QTest>
#include <array>
#include <cmath>
#include <memory>

namespace {
using Points = QVector<std::array<double, 3>>;

Points pointsOf(const Shell &shell)
{
    QHash<quint64, std::array<double, 3>> byId;
    for (const auto &f : shell.viewport->snapshot().facets)
        if (f.constraintNumber < 0)
            for (int i = 0; i < 3; ++i) byId.insert(f.vertexId[i], {f.point[i][0], f.point[i][1], f.point[i][2]});
    return Points(byId.cbegin(), byId.cend());
}

// The largest distance from a point of one set to the nearest of the other (a
// reload may number the vertices again); infinite when the counts differ.
double apart(const Points &a, const Points &b)
{
    if (a.isEmpty() || a.size() != b.size()) return INFINITY;
    double worst = 0;
    for (const auto &[from, to] : {std::pair(&a, &b), std::pair(&b, &a)})
        for (const auto &p : *from) {
            double best = INFINITY;
            for (const auto &q : *to) best = qMin(best, std::hypot(p[0] - q[0], p[1] - q[1], p[2] - q[2]));
            worst = qMax(worst, best);
        }
    return worst;
}

QByteArray fileHash(const QString &path)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? QCryptographicHash::hash(file.readAll(), QCryptographicHash::Sha256) : QByteArray();
}

const char *lesson = R"J({
  "format_version": 3, "kind": "evolver-tutorial", "id": "own-check", "title": "Work on a surface",
  "summary": "A tutorial for this route.", "objective": "Run on two kinds of model.",
  "category": "tool", "level": "basic", "minutes": 2, "runs_on": ["practice", "own"],
  "practice": {"model": "practice-cube.fe"}, "checkpoints": {"seed": "seed.fe"},
  "modules": ["look", "guess", "reach", "end"],
  "library": {
    "look": {"kind": "read", "workspace": "Evolve", "title": "Look at the model", "text": "Look."},
    "guess": {"kind": "predict", "workspace": "Evolve", "title": "Predict", "text": "Predict, then run.",
      "complete": "prediction.explained", "target": "evolve.run", "solution": "It falls.",
      "predict": {"value": "total_energy", "label": "Total energy", "question": "The energy will...",
        "choices": ["decrease", "increase", "unchanged"], "tolerance": 1e-12, "run": "engine.runSucceeded", "retry": "fresh",
        "explain": {"decrease": "It falls.", "increase": "No.", "unchanged": "No."}, "discussion": "Try again."}},
    "reach": {"kind": "try", "workspace": "Evolve", "title": "Solve", "text": "Solve.", "solution": "g",
      "try": {"goal": "Reach it.", "checkpoint": "seed", "criteria": [{"label": "Energy", "value": "total_energy", "below": -1}]}},
    "end": {"kind": "read", "workspace": "Evolve", "title": "End", "text": "Done."}
  }})J";
} // namespace

int verifyLearnOwn(Shell &shell, Engine &, const QString &directory)
{
    QDir().mkpath(directory);
    const QDir out(QFileInfo(directory).absoluteFilePath());
    QFile checks(out.filePath("checks.txt"));
    if (!checks.open(QIODevice::WriteOnly | QIODevice::Text)) return 2;
    QTextStream log(&checks);
    bool passed = true;
    auto check = [&](bool ok, const QString &what) { passed &= ok; log << (ok ? "PASS " : "FAIL ") << what << '\n'; log.flush(); return ok; };
    auto wait = [](auto done, int limit = 60000) {
        QElapsedTimer clock;
        clock.start();
        while (!done() && clock.elapsed() < limit) QTest::qWait(10);
        return bool(done());
    };
    auto ready = [&](Shell &in) {
        return wait([&] { return in.engine->ready && in.engine->haveState && !in.engine->busy() && !in.checkpointPending && !in.restorePending; });
    };
    auto energyOf = [](const Shell &in) { return in.engine->stateValues.value("total_energy").toString().toDouble(); };
    auto run = [&](const QString &command) { return shell.dispatch(command, "Console") && ready(shell); };
    auto &player = *shell.tutorial;
    auto *card = player.card();
    using State = Tutorial::Session::State;
    auto at = [&](int step) { return player.session().state() == State::Active && player.session().current() == step; };
    auto dialog = [&] { return shell.findChild<QMessageBox *>("coachRestoreDialog"); };
    auto press = [&](const char *name) {
        auto *b = dialog() ? dialog()->findChild<QPushButton *>(name) : nullptr;
        if (b) QTest::mouseClick(b, Qt::LeftButton);
        return b && wait([&] { return !dialog(); }, 3000);
    };
    auto leaveTo = [&](const char *choice) {
        if (auto *a = card->findChild<QAction *>(choice)) a->trigger();
        return wait([&] { return dialog() && dialog()->isVisible(); }, 3000);
    };
    auto listed = [&](const QString &manifest) {
        for (const auto &c : shell.listCheckpoints())
            if (c.manifestPath == manifest) return c.valid;
        return false;
    };

    const QDir library(player.practiceRoot + "/library/own-check");
    library.mkpath(".");
    const QString cube = QFileInfo("fe/cube.fe").absoluteFilePath(), mound = QFileInfo("fe/mound.fe").absoluteFilePath();
    QFile file(library.filePath("lesson.json"));
    check(library.absolutePath().startsWith(out.absolutePath()) && file.open(QIODevice::WriteOnly) && file.write(lesson) > 0
              && QFile::copy(cube, library.filePath("practice-cube.fe")) && QFile::copy(cube, library.filePath("seed.fe")),
          "the route has its own library folder");
    file.close();
    const QString path = library.filePath("lesson.json");
    const QString practice = QDir::cleanPath(player.practiceRoot + "/own-check/practice-cube.fe");

    // The user's model: an evolved cube, which no file holds.
    check(ready(shell) && run("g 5") && run("r") && run("g 5"), "the open model is evolved");
    const double energy = energyOf(shell);
    const Points points = pointsOf(shell);
    const QString mine = shell.loadedModelPath;
    check(points.size() > 20, QString("%1 vertices are read from the view").arg(points.size()));

    // Start from Learn.
    shell.showLearn({}, "own-check");
    auto *window = shell.learnWindow;
    auto *own = window->findChild<QRadioButton *>("learnRunsOnOwn"), *copy = window->findChild<QRadioButton *>("learnRunsOnPractice");
    if (!check(own && copy && own->isEnabled() && copy->isChecked(), "Learn offers the open model; a practice copy is chosen")) return 1;
    QTest::mouseClick(own, Qt::LeftButton, {}, QPoint(10, own->height() / 2));
    check(own->isChecked(), "the open model can be chosen");
    Verify::captureWindow(window, out, "work-on");
    QTest::mouseClick(window->findChild<QPushButton *>("learnStart"), Qt::LeftButton);
    check(player.savingCheckpoint() && card->isVisible() && card->primaryButton()->text() == "Saving a checkpoint" && !card->primaryButton()->isEnabled(),
          "the card says Saving a checkpoint");
    Verify::captureWindow(&shell, out, "saving");
    check(wait([&] { return at(0); }) && player.onOwnModel(), "the first step follows the checkpoint");
    const QString manifest = player.ownCheckpoint();
    check(listed(manifest) && Shell::readCheckpoint(manifest).label == "Before tutorial: Work on a surface", "the checkpoint is in the list by the tutorial's name");
    check(shell.loadedModelPath == mine && energyOf(shell) == energy && !QFileInfo::exists(practice) && player.practiceCopy().isEmpty(), "no practice file is opened");

    // No fresh copies on the way.
    player.continueStep();
    check(at(1) && player.predict("increase") && run("g 5"), "a prediction is run on the open model");
    QStringList help;
    for (int i = 0; i < 3; ++i)
        if (auto *b = card->findChild<QPushButton *>(QString("tutorialCardHelp%1").arg(i)); b && b->isVisible()) help << b->text();
    check(help.contains("Predict again") && !help.join(' ').contains("fresh"), "Predict again offers no fresh copy: " + help.join(", "));
    const double before = energyOf(shell);
    check(player.retryPrediction() && ready(shell) && shell.loadedModelPath == mine && energyOf(shell) == before, "and keeps the model");
    check(player.predict("decrease") && run("g 5") && wait([&] { return player.predictionPassed(); }, 5000) && player.continueStep() && at(2), "the right prediction goes on");
    check(player.checkTry() && !player.tryPassed() && card->primaryButton()->text() == "Check again", "a failed try offers no lesson checkpoint");
    const auto agent = player.agentState();
    check(agent["checkpoints"].toArray().isEmpty() && !agent["step"].toObject().contains("checkpoint"), "nor does an agent see one");
    check(player.retryTry() && ready(shell) && shell.loadedModelPath == mine, "retrying the try keeps the model");

    // Leave in the middle, then change one's mind.
    check(leaveTo("tutorialCardClose") && dialog()->informativeText().contains("will be lost") && !dialog()->informativeText().contains("Another model"),
          "leaving asks, and says what is lost");
    Verify::captureWindow(dialog(), out, "leave-dialog");
    check(press("coachRestoreCancel") && at(2) && player.onOwnModel(), "Cancel goes on with the tutorial");
    check(wait([&] { const double moved = apart(points, pointsOf(shell)); return std::isfinite(moved) && moved > 1e-6; }, 5000)
              && std::fabs(energyOf(shell) - energy) > 1e-9, "the tutorial has moved the vertices");
    check(leaveTo("tutorialCardToLearn") && press("coachRestoreConfirm") && wait([&] { return !player.active(); }) && ready(shell), "Put my model back ends the tutorial");
    auto same = [&](Shell &in, const QString &what) {
        const double off = std::fabs(energyOf(in) - energy) / std::fabs(energy);
        wait([&] { return apart(points, pointsOf(in)) <= 1e-12; }, 5000);   // the view follows the state
        const double far = apart(points, pointsOf(in));
        check(off <= 1e-12 && far <= 1e-12, QString("%1: energy differs by %2 (relative), coordinates by %3").arg(what).arg(off, 0, 'g', 3).arg(far, 0, 'g', 3));
    };
    same(shell, "left in the middle, the model is back");
    check(window->isVisible() && window->currentId() == "own-check" && listed(manifest), "Learn shows the tutorial, and the checkpoint stays");
    own = window->findChild<QRadioButton *>("learnRunsOnOwn");
    check(own && own->isChecked(), "an unfinished run goes on on the open model");

    // Resume there, and finish.
    QTest::mouseClick(window->findChild<QPushButton *>("learnResume"), Qt::LeftButton);
    check(wait([&] { return at(2); }) && player.onOwnModel() && player.ownCheckpoint() != manifest, "Resume saves a checkpoint of its own");
    check(run("g 3"), "the model changes again");
    player.close();
    auto record = Learn::progress().record("own-check");
    check(record.value("runs_on").toString() == "own", "the record says where the run was");
    // The last step only: the try cannot pass.
    check(player.openForAuthor(path) && player.start(false, 3, Tutorial::RunOn::Own) && wait([&] { return at(3); }), "the last step opens");
    const double kept = energyOf(shell);
    check(kept != energy && run("g 3"), "the model changes during the last step");
    player.continueStep();
    auto *restore = card->findChild<QPushButton *>("coachRestore");
    check(player.session().state() == State::Finished && restore && restore->isVisible() && card->primaryButton()->text() == "Keep the changes",
          "the last card offers both");
    Verify::captureWindow(&shell, out, "last-card");
    QTest::mouseClick(restore, Qt::LeftButton);
    check(wait([&] { return dialog() && dialog()->isVisible(); }, 3000) && dialog()->text().contains("will be lost") && !dialog()->findChild<QPushButton *>("coachRestoreKeep"),
          "putting the model back is confirmed first");
    Verify::captureWindow(dialog(), out, "restore-dialog");
    check(press("coachRestoreConfirm") && wait([&] { return !player.active(); }) && ready(shell) && std::fabs(energyOf(shell) - kept) <= 1e-12 * std::fabs(kept),
          "the last card puts the model back");

    // A tutorial that runs on a practice copy only never takes the open model, nor replaces it unasked.
    check(player.open(":/tutorials/evolve-predict.json") && !player.start(false, 0, Tutorial::RunOn::Own) && !player.active() && !shell.engine->busy(),
          "a practice-only tutorial refuses the open model");

    // A busy engine refuses; the way on is a practice copy.
    shell.beginRestore(manifest, nullptr);
    ready(shell);
    check(player.open(path) && shell.dispatch("g 1000000", "Console") && wait([&] { return shell.engine->busy(); }, 5000), "a long run is going");
    player.start(false, 0, Tutorial::RunOn::Own);
    wait([&] { return !player.savingCheckpoint(); }, 5000);
    check(!player.savingCheckpoint() && !player.active() && card->isVisible()
              && card->feedbackText().contains("running a command") && card->primaryButton()->text() == "Use a practice copy",
          "while a command runs the start is refused with the reason: " + card->feedbackText());
    Verify::captureWindow(&shell, out, "refused");
    if (auto *stop = shell.findChild<QAction *>("stopAction")) stop->trigger();
    check(ready(shell), "the run is stopped");
    QTest::mouseClick(card->primaryButton(), Qt::LeftButton);
    check(wait([&] { return at(0); }) && ready(shell) && !player.onOwnModel() && QFileInfo(shell.loadedModelPath) == QFileInfo(practice), "Use a practice copy starts on one");
    if (auto *a = card->findChild<QAction *>("tutorialCardClose")) a->trigger();
    check(!dialog() && !player.active(), "leaving a practice copy asks nothing");

    // Another model is loaded during the tutorial.
    check(shell.openModel(cube, "Open model") && ready(shell) && player.open(path) && player.start(false, 0, Tutorial::RunOn::Own) && wait([&] { return at(0); }),
          "the tutorial starts on cube.fe");
    const QString second = player.ownCheckpoint();
    const double cubeEnergy = energyOf(shell);
    check(run("r") && leaveTo("tutorialCardClose") && !dialog()->informativeText().contains("Another model") && press("coachRestoreCancel"), "refining is not another model");
    check(shell.openModel(mound, "Open model") && ready(shell) && leaveTo("tutorialCardClose"), "mound.fe is opened meanwhile");
    const QString said = dialog() ? dialog()->informativeText() : QString();
    check(said.contains("mound.fe") && said.contains("cube.fe"), "the confirmation names both models");
    if (dialog()) Verify::captureWindow(dialog(), out, "replaced-dialog");
    check(press("coachRestoreKeep") && !player.active() && ready(shell) && QFileInfo(shell.loadedModelPath) == QFileInfo(mound) && listed(second),
          "Keep the changes leaves mound.fe, and the checkpoint stays");
    check(shell.openModel(cube, "Open model") && ready(shell) && player.open(path) && player.start(false, 0, Tutorial::RunOn::Own) && wait([&] { return at(0); })
              && shell.openModel(mound, "Open model") && ready(shell) && leaveTo("tutorialCardClose") && press("coachRestoreConfirm")
              && wait([&] { return !player.active(); }) && ready(shell) && std::fabs(energyOf(shell) - cubeEnergy) <= 1e-12 * std::fabs(cubeEnergy),
          "Put my model back returns to cube.fe from mound.fe");

    // The application closes during the tutorial.
    shell.beginRestore(manifest, nullptr);
    check(ready(shell), "the evolved model is open again");
    check(player.open(path) && player.start(false, 0, Tutorial::RunOn::Own) && wait([&] { return at(0); }) && run("g 5"), "a tutorial is running");
    const QString last = player.ownCheckpoint();
    const auto saved = Shell::readCheckpoint(last);
    const QByteArray dump = fileHash(saved.dumpPath);
    auto peer = std::make_unique<Shell>();   // it also keeps the application running
    peer->checkpointRoot = shell.checkpointDirectory();
    peer->move(-4000, -4000);
    peer->show();
    const QString executable = shell.engine->executablePath();
    shell.confirmDiscard = [](const QString &) { return true; };
    shell.close();
    check(wait([&] { return !shell.isVisible(); }), "the window closes with the tutorial running");
    check(saved.valid && Shell::readCheckpoint(last).valid && !dump.isEmpty() && fileHash(saved.dumpPath) == dump, "its checkpoint is whole");
    auto *other = new Engine(peer.get());
    peer->attachEngine(other);
    peer->noteModelLoaded(mound, -1, true);
    other->launch(executable, mound, QDir::currentPath());
    QString why;
    check(wait([&] { return other->ready && other->haveState && peer->recoveryScanned; }) && ready(*peer) && peer->beginRestore(last, &why) && ready(*peer)
              && peer->restoreReport.withinFidelity,
          "another window restores it " + why);
    same(*peer, "the model from before the closed tutorial");
    peer->close();
    wait([&] { return !peer->isVisible(); });
    log << (passed ? "RESULT PASS\n" : "RESULT FAIL\n");
    return passed ? 0 : 1;
}
