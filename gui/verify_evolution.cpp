// Phase 13 acceptance run: first-order evolution controls, in the real GUI
// window against the real isolated engine.
//
// What this run has to establish:
//   1. the panel's solver status is the engine's own published `solver` block,
//      digit for digit with what the interpreter itself prints;
//   2. a GUI control and the equivalent typed command reach the same energy and
//      the same constraint residual, on `cube.fe` and on `mound.fe`;
//   3. a convergence threshold is the interpreter's own test, stops on its own,
//      and moves no solver setting;
//   4. Stop ends a convergence run at a safe point, reports cancelled, changes
//      no solver setting and leaves the session usable;
//   5. reading status and drawing or clearing the plot send no command, advance
//      no state revision and change no published number.
#include "engine.h"
#include "commandhistory.h"
#include "shell.h"
#include "evolution.h"
#include "actions.h"
#include "viewport.h"
#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDir>
#include <QDockWidget>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QOpenGLContext>
#include <QPixmap>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScreen>
#include <QSpinBox>
#include <QTextStream>
#include <QWindow>
#include <QtTest/QTest>
#include <cmath>
#include <limits>

int verifyEvolution(Shell &shell, Engine &engine, const QString &directory)
{
    QDir().mkpath(directory);
    QFile checks(directory + "/checks.txt");
    if (!checks.open(QIODevice::WriteOnly | QIODevice::Text)) return 2;
    QTextStream log(&checks);
    bool passed = true;
    auto check = [&](bool ok, const QString &name) {
        log << (ok ? "PASS " : "FAIL ") << name << '\n'; log.flush(); passed &= ok;
    };
    auto wait = [&](auto condition) {
        QElapsedTimer timer; timer.start();
        while (!condition() && !engine.failed && timer.elapsed() < 60000) QTest::qWait(20);
        return condition() && !engine.failed;
    };
    auto ready = [&] { return wait([&] { return engine.ready && !engine.busy(); }); };
    auto settle = [&] {
        QTest::qWait(120);
        wait([&] { return engine.ready && !engine.busy(); });
        QTest::qWait(60);
    };
    auto type = [&](const QString &text) {
        shell.input->setFocus(); shell.input->setText(text);
        QTest::keyClick(shell.input, Qt::Key_Return);
    };
    auto label = [&](const char *name) {
        auto found = shell.findChild<QLabel *>(QString::fromLatin1(name));
        return found ? found->text() : QString();
    };
    auto field = [&](const char *name) {
        return shell.findChild<QLineEdit *>(QString::fromLatin1(name));
    };
    auto box = [&](const char *name) {
        return shell.findChild<QCheckBox *>(QString::fromLatin1(name));
    };
    auto button = [&](const char *name) {
        return shell.findChild<QPushButton *>(QString::fromLatin1(name));
    };
    auto value = [&](const char *key) {
        return engine.stateValues.value(QString::fromLatin1(key)).toString();
    };
    auto solver = [&] { return engine.stateValues.value("solver").toObject(); };
    auto solverText = [&](const char *key) {
        return solver().value(QString::fromLatin1(key)).toString();
    };
    auto residual = [&] {
        const auto bodies = engine.stateValues.value("bodies").toArray();
        for (const auto &entry : bodies) {
            const auto body = entry.toObject();
            if (!body.value("fixed_volume").toBool()) continue;
            return body.value("volume").toString().toDouble() -
                   body.value("target_volume").toString().toDouble();
        }
        return std::numeric_limits<double>::quiet_NaN();
    };
    auto bodyVolume = [&] {
        const auto bodies = engine.stateValues.value("bodies").toArray();
        return bodies.isEmpty() ? QString()
             : bodies.at(0).toObject().value("volume").toString();
    };
    auto transcriptText = [&] { return shell.transcript->toPlainText(); };
    auto printed = [&](const QString &tag, const QString &command) {
        const int before = transcriptText().size();
        auto occurrences = [&] {
            int n = 0, at = before;
            const auto text = transcriptText();
            while ((at = text.indexOf(tag, at)) >= 0) { ++n; at += tag.size(); }
            return n;
        };
        type(command);
        if (!ready()) return QString();
        wait([&] { return occurrences() >= 2; });
        const auto text = transcriptText();
        const int at = text.lastIndexOf(tag);
        if (at < before) return QString();
        return text.mid(at + tag.size(), text.indexOf('\n', at) - at - tag.size()).trimmed();
    };
    auto historyCount = [&] {
        return shell.historyList ? shell.historyList->count() : 0;
    };
    // D-269 keeps hidden state dumps for audit. Bind each visible receipt to
    // its own record, even when the dump completes during settle().
    auto shownSince = [&](int start) {
        QList<QListWidgetItem *> rows;
        for (int i = start; i < historyCount(); ++i) {
            auto *item = shell.historyList->item(i);
            if (!item->isHidden()) rows.append(item);
        }
        return rows;
    };
    auto lastHistory = [&] {
        const auto rows = shownSince(0);
        return rows.isEmpty() ? QString() : rows.last()->text();
    };
    auto succeeded = [&](int start, const QString &command) {
        const auto rows = shownSince(start);
        if (rows.size() != 1) return false;
        const auto item = rows.first();
        bool valid = false;
        const int id = item->data(Shell::historyRecordRole).toInt(&valid);
        const auto record = shell.historyRecords.value(id);
        return valid && record.command == command && record.outcome == "ok" &&
               item->data(Qt::UserRole).toString() == command && item->text().contains("Succeeded");
    };
    // Every setting the engine publishes, so a whole block can be compared
    // before and after an operation that must not move one.
    auto settingsOf = [&](const QJsonObject &s) {
        QStringList out;
        for (const char *key : {"scale_mode", "scale_limit", "scale_scale",
                                "conjugate_gradient", "ribiere", "check_increase",
                                "area_normalization", "jiggle", "jiggle_temperature",
                                "runge_kutta", "diffusion", "diffusion_coefficient"}) {
            const auto v = s.value(QString::fromLatin1(key));
            out << QString::fromLatin1(key) + "=" +
                   (v.isBool() ? (v.toBool() ? "true" : "false") : v.toString());
        }
        return out.join(' ');
    };
    auto openModel = [&](const QString &relative) {
        const auto path = QFileInfo(relative).absoluteFilePath();
        const bool sent = shell.openModel(path);
        return sent && ready() && wait([&] { return engine.haveState &&
            engine.stateValues.value("model_present").toBool(); });
    };

    // ---- 0. a real window, a real GPU context, a real engine ---------------
    check(QGuiApplication::platformName() == "windows" && shell.windowHandle()->isExposed(),
          "real native Windows window exposed");
    check(shell.viewport->isValid() && shell.viewport->context() &&
          shell.viewport->context()->isValid() && shell.viewport->frames > 0 &&
          shell.viewport->failure.isEmpty(), "actual OpenGL widget drawing");
    log << "GL renderer " << shell.viewport->renderer
        << " version " << shell.viewport->version << '\n';
    const auto renderer = shell.viewport->renderer.toLower();
    check(!renderer.isEmpty() && !renderer.contains("software") &&
          !renderer.contains("llvmpipe") && !renderer.contains("gdi generic") &&
          !renderer.contains("swiftshader"), "hardware GL context, not a rasterizer");
    check(shell.evolutionDock && shell.solverPlot,
          "the Evolution dock and its history plot exist");
    check(wait([&] { return !engine.inputContext().isEmpty() || engine.ready; }),
          "engine reached its first boundary");

    // ---- 1. the panel shows the engine's own published solver state --------
    check(openModel("fe/cube.fe"), "cube.fe loads and publishes a model");
    settle();
    check(!solver().isEmpty(), "the engine publishes a solver block for a loaded model");
    log << "solver block: " << settingsOf(solver()) << '\n';
    check(label("solverScaleMode") == solverText("scale_mode") &&
          label("solverScale") == solverText("scale") &&
          label("solverScaleLimit") == solverText("scale_limit") &&
          label("solverScaleScale") == solverText("scale_scale"),
          "the panel shows the published scale settings exactly as published");
    check(label("solverConjGradState") == "off" && label("solverRibiereState") == "on" &&
          label("solverCheckIncreaseState") == "off",
          "a freshly loaded cube reports Evolver's own defaults: "
          "conjugate gradient off, Polak-Ribiere on, increase check off");
    // Digit for digit against the interpreter's own print of the same names.
    const auto probeScale = printed("PSCALE ", "printf \"PSCALE %.17g\\n\",scale");
    const auto probeLimit = printed("PLIMIT ", "printf \"PLIMIT %.17g\\n\",scale_limit");
    const auto probeMult = printed("PMULT ", "printf \"PMULT %.17g\\n\",scale_scale");
    const auto probeTime = printed("PTIME ", "printf \"PTIME %.17g\\n\",total_time");
    log << "interpreter scale/limit/multiplier/time: " << probeScale << ' '
        << probeLimit << ' ' << probeMult << ' ' << probeTime << '\n';
    check(!probeScale.isEmpty() && probeScale == solverText("scale") &&
          probeLimit == solverText("scale_limit") &&
          probeMult == solverText("scale_scale") &&
          probeTime == solverText("total_time"),
          "every published solver REAL equals the interpreter's own %.17g print");
    check(field("solverScaleField") &&
          field("solverScaleField")->text() == solverText("scale") &&
          field("solverLimitField")->text() == solverText("scale_limit"),
          "the editable fields start at the published values");

    // ---- 2. a refresh is not a user action --------------------------------
    {
        const int before = historyCount();
        type("conj_grad on");
        check(ready(), "the typed toggle completes at a boundary");
        settle();
        check(solver().value("conjugate_gradient").toBool() &&
              box("solverConjGradBox") && box("solverConjGradBox")->isChecked(),
              "a typed toggle is reconciled into the panel's check box");
        check(succeeded(before, "conj_grad on"),
              "reconciling the box sent no command of its own");
        const int toggleBack = historyCount();
        type("conj_grad off");
        check(ready(), "the typed toggle back completes");
        settle();
        check(succeeded(toggleBack, "conj_grad off") &&
              box("solverConjGradBox") && !box("solverConjGradBox")->isChecked(),
              "and the box follows the engine back off");
    }

    // ---- 3. committing a field that holds the published value sends nothing -
    {
        const int before = historyCount();
        const int textBefore = transcriptText().size();
        auto scaleField = field("solverScaleField");
        scaleField->setText(solverText("scale"));
        button("solverScaleApply")->click();
        QTest::qWait(80);
        check(historyCount() == before,
              "Apply on an unedited field sent no command at all");
        check(transcriptText().mid(textBefore).contains("[No change:"),
              "and the panel says so instead of pretending it applied");
    }

    // ---- 4. each control changes exactly the setting it names --------------
    {
        const auto before = solver();
        field("solverLimitField")->setText("0.35");
        const int limit = historyCount();
        button("solverLimitApply")->click();
        check(ready(), "the scale-bound control completes at a boundary");
        settle();
        check(succeeded(limit, "scale_limit := 0.35") && lastHistory().contains("scale_limit := 0.35"),
              "History records the exact command the control sent: " + lastHistory());
        check(solverText("scale_limit").toDouble() == 0.35,
              "the engine published the new bound");
        check(solverText("scale_mode") == before.value("scale_mode").toString(),
              "and setting the bound did not change the scale mode");
        const int fix = historyCount();
        button("solverFixScale")->click();
        check(ready(), "Fix the scale completes");
        settle();
        check(succeeded(fix, "optimize off") && lastHistory().contains("optimize off"), "it sent `optimize off`");
        check(solverText("scale_mode") == "fixed", "the engine reports a fixed scale");
        check(solverText("scale_limit").toDouble() == 0.35,
              "fixing the scale did not move the bound");
        field("solverOptimizeField")->setText("1");
        const int optimize = historyCount();
        button("solverOptimizeApply")->click();
        check(ready(), "Optimize with bound completes");
        settle();
        check(succeeded(optimize, "optimize 1") && lastHistory().contains("optimize 1"), "it sent `optimize 1`");
        check(solverText("scale_mode") == "optimizing" &&
              solverText("scale_limit") == "1",
              "the scale is optimizing again, with the bound it was given");
        // FIX-486: the same bound again, with only the scale mode to change.
        const int fixAgain = historyCount();
        button("solverFixScale")->click();
        check(ready(), "Fix the scale completes again");
        settle();
        check(succeeded(fixAgain, "optimize off") && solverText("scale_mode") == "fixed" &&
              field("solverOptimizeField")->text() == "1", "the scale is fixed and the bound is still 1");
        const int sameBound = historyCount();
        button("solverOptimizeApply")->click();
        check(ready(), "Optimize with the same bound completes");
        settle();
        check(succeeded(sameBound, "optimize 1") && solverText("scale_mode") == "optimizing",
              "a fixed scale: `optimize 1` is sent although the bound is already 1");
        const int nothing = historyCount();
        button("solverOptimizeApply")->click();
        QTest::qWait(80);
        check(historyCount() == nothing, "once it optimizes with that bound, Apply sends nothing");
        const int ribiere = historyCount();
        box("solverRibiereBox")->click();
        check(ready(), "the Polak-Ribiere box completes");
        settle();
        check(succeeded(ribiere, "ribiere off") && lastHistory().contains("ribiere off") &&
              solver().value("ribiere").toBool() == false,
              "clicking the box sent `ribiere off` and the engine agrees");
        const int restore = historyCount();
        box("solverRibiereBox")->click();
        check(ready() && wait([&] { return solver().value("ribiere").toBool(); }) &&
              succeeded(restore, "ribiere on"),
              "and clicking it back sent `ribiere on`");
        settle();
        check(solverText("scale_mode") == "optimizing" &&
              solver().value("conjugate_gradient").toBool() == false,
              "no conjugate-gradient or scale setting moved that was not asked for");
    }

    // ---- 5. GUI control and typed command agree, on cube.fe ----------------
    // The same sequence twice on the same starting surface: once from the
    // panel and the toolbar, once typed. Both must land on the same energy
    // decimal string and the same constraint residual.
    QString guiEnergy, typedEnergy, guiVolume, typedVolume;
    double guiResidual = 0, typedResidual = 0;
    {
        check(openModel("fe/cube.fe"), "cube.fe reloaded for the comparison");
        settle();
        field("solverLimitField")->setText("0.5");
        button("solverLimitApply")->click();
        check(ready(), "bound set from the panel");
        box("solverConjGradBox")->click();
        check(ready(), "conjugate gradient turned on from the panel");
        shell.runCount->setValue(20);
        shell.findChild<QAction *>("runAction")->trigger();
        check(ready(), "Run completes");
        settle();
        guiEnergy = value("total_energy"); guiVolume = bodyVolume();
        guiResidual = residual();
        log << "GUI route: " << guiEnergy << " residual " <<
            QString::number(guiResidual, 'g', 17) << '\n';

        check(openModel("fe/cube.fe"), "cube.fe reloaded for the typed route");
        settle();
        type("scale_limit := 0.5");
        check(ready(), "typed bound completes");
        type("conj_grad on");
        check(ready(), "typed conjugate gradient completes");
        type("go 20");
        check(ready(), "typed iterations complete");
        settle();
        typedEnergy = value("total_energy"); typedVolume = bodyVolume();
        typedResidual = residual();
        log << "typed route: " << typedEnergy << " residual " <<
            QString::number(typedResidual, 'g', 17) << '\n';
        check(guiEnergy == typedEnergy && !guiEnergy.isEmpty(),
              "cube.fe: the GUI route and the typed route publish the same energy "
              "decimal string - difference 0, not a tolerance");
        check(guiVolume == typedVolume && guiResidual == typedResidual,
              "cube.fe: the same body volume and the same constraint residual");
    }

    // ---- 6. GUI control and typed command agree, on mound.fe --------------
    {
        check(openModel("fe/mound.fe"), "mound.fe loads and publishes a model");
        settle();
        check(std::isfinite(residual()), "mound.fe constrains a body volume");
        field("solverMultiplierField")->setText("0.9");
        button("solverMultiplierApply")->click();
        check(ready(), "motion multiplier set from the panel");
        settle();
        check(solverText("scale_scale").toDouble() == 0.9,
              "the engine published the multiplier the panel set");
        box("solverCheckIncreaseBox")->click();
        check(ready(), "increase check turned on from the panel");
        shell.runCount->setValue(15);
        shell.findChild<QAction *>("runAction")->trigger();
        check(ready(), "Run completes on mound.fe");
        settle();
        const auto mGui = value("total_energy");
        const auto mGuiVolume = bodyVolume();
        const double mGuiResidual = residual();
        log << "mound GUI route: " << mGui << " volume " << mGuiVolume
            << " residual " << QString::number(mGuiResidual, 'g', 17) << '\n';

        check(openModel("fe/mound.fe"), "mound.fe reloaded for the typed route");
        settle();
        type("scale_scale := 0.9");
        check(ready(), "typed multiplier completes");
        type("check_increase on");
        check(ready(), "typed increase check completes");
        type("go 15");
        check(ready(), "typed iterations complete on mound.fe");
        settle();
        const auto mTyped = value("total_energy");
        log << "mound typed route: " << mTyped << " volume " << bodyVolume()
            << " residual " << QString::number(residual(), 'g', 17) << '\n';
        check(mGui == mTyped && !mGui.isEmpty(),
              "mound.fe: the GUI route and the typed route publish the same energy "
              "decimal string");
        check(mGuiVolume == bodyVolume() && mGuiResidual == residual(),
              "mound.fe: the same body volume and the same constraint residual");
    }

    // ---- 7. convergence: the interpreter's own threshold -------------------
    QString convergedEnergy;
    {
        check(openModel("fe/cube.fe"), "cube.fe reloaded for the convergence run");
        settle();
        const auto before = settingsOf(solver());
        const int samplesBefore = shell.solverHistory.size();
        field("solverConvergeTolerance")->setText("1e-8");
        shell.findChild<QSpinBox *>("solverConvergeLimit")->setValue(200);
        const auto preview = label("solverConvergePreview");
        log << "convergence command: " << preview << '\n';
        check(preview.startsWith("{ gui_converge_previous := 0;") &&
              preview.contains("while (gui_converge_steps < 200 and") &&
              preview.contains("abs(gui_converge_previous - total_energy) > 1e-8") &&
              preview.contains("breakflag == 0"),
              "the preview is the interpreter's own DO ... WHILE test, shown before it is sent");
        const int run = historyCount();
        button("solverConvergeRun")->click();
        check(ready(), "the convergence run completes on its own");
        settle();
        check(lastHistory().contains("gui_converge_steps < 200") &&
              succeeded(run, preview),
              "History records the exact command and the engine's own outcome");
        convergedEnergy = value("total_energy");
        log << "converged energy: " << convergedEnergy << '\n';
        check(settingsOf(solver()) == before,
              "the convergence run moved no solver setting: " + settingsOf(solver()));
        check(shell.solverHistory.size() > samplesBefore,
              "the run published a boundary the plot could sample");
        // The loop's own count, read from the engine, not from the transcript.
        const auto steps = printed("PSTEPS ", "printf \"PSTEPS %d\\n\",gui_converge_steps");
        log << "iterations the engine's own loop ran: " << steps << '\n';
        check(steps == "4", "the threshold stopped the loop after 4 iterations");

        // The same count of plain iterations reaches the same place, so the
        // loop is iterations and a test, not a different solver.
        check(openModel("fe/cube.fe"), "cube.fe reloaded for the plain-iteration check");
        settle();
        type("go " + steps);
        check(ready(), "the plain iterations complete");
        settle();
        check(value("total_energy") == convergedEnergy,
              "`go " + steps + "` reaches exactly the converged energy " + convergedEnergy);
    }

    // ---- 8. Stop ends a convergence run and changes no setting ------------
    {
        check(openModel("fe/cube.fe"), "cube.fe reloaded for the Stop check");
        settle();
        const auto before = settingsOf(solver());
        const auto revisionBefore = engine.stateRevision;
        // A threshold of zero is met the moment the surface stops changing at
        // all, which the cube reaches in four iterations. A negative threshold
        // can never be met, so only Stop or the iteration limit can end this
        // run, and the limit is set far beyond what it could reach.
        field("solverConvergeTolerance")->setText("-1");
        shell.findChild<QSpinBox *>("solverConvergeLimit")->setValue(100000000);
        const auto preview = label("solverConvergePreview");
        const int run = historyCount();
        button("solverConvergeRun")->click();
        check(wait([&] { return engine.busy(); }), "the convergence run started");
        QTest::qWait(700);
        auto stop = shell.findChild<QAction *>("stopAction");
        check(stop && stop->isEnabled(), "Stop is available during the run");
        stop->trigger();
        check(wait([&] { return engine.stopPending() || engine.ready; }),
              "the Stop request reached the engine");
        check(ready(), "the run ended at a safe point");
        settle();
        const auto rows = shownSince(run);
        const auto item = rows.value(0);
        const auto convergeRow = item ? item->text() : QString();
        bool valid = false;
        const int id = item ? item->data(Shell::historyRecordRole).toInt(&valid) : -1;
        const auto cancelled = shell.historyRecords.value(id);
        log << "convergence row after Stop: " << convergeRow << '\n';
        log << "Stop row: " << lastHistory() << '\n';
        check(valid && cancelled.command == preview && cancelled.stopRequested &&
              cancelled.outcome == "cancelled" && convergeRow.contains("gui_converge_steps < 100000000") &&
              convergeRow.contains("Cancelled"),
              "the convergence run is recorded as cancelled, not as an ordinary finish");
        check(rows.size() == 2 && lastHistory().contains("[Stop]") && lastHistory().contains("cancel request"),
              "and the Stop request itself is recorded");
        check(settingsOf(solver()) == before,
              "Stop moved no solver setting: " + settingsOf(solver()));
        check(engine.stateRevision > revisionBefore,
              "the engine still published a boundary state after the stop");
        check(std::isfinite(value("total_energy").toDouble()) &&
              value("total_energy").toDouble() > 0,
              "the stopped surface has a finite positive energy: " + value("total_energy"));
        // The session is usable afterwards, and ordinary iteration still runs.
        const auto revisionAfterStop = engine.stateRevision;
        const int followup = historyCount();
        type("go 1");
        check(ready(), "an ordinary iteration is accepted after the stop");
        settle();
        check(lastHistory().contains("go 1") &&
              succeeded(followup, "go 1") &&
              engine.stateRevision > revisionAfterStop,
              "and it completes normally at a boundary: " + lastHistory());
    }

    // ---- 9. reading status and plotting change nothing ---------------------
    {
        // A model with a constrained volume, stepped one iteration at a time,
        // so both series have several boundaries of their own to draw.
        check(openModel("fe/mound.fe"), "mound.fe reloaded for the plot checks");
        settle();
        for (int i = 0; i < 5; ++i) {
            shell.findChild<QAction *>("stepAction")->trigger();
            check(ready(), QString("Step %1 of 5 completes").arg(i + 1));
            settle();
        }
        settle();
        // A plot only paints when it is visible, so the dock is raised before
        // what it drew is read back.
        shell.evolutionDock->show(); shell.evolutionDock->raise();
        QTest::qWait(120);
        const auto energyBefore = value("total_energy");
        const auto settingsBefore = settingsOf(solver());
        const auto revisionBefore = engine.stateRevision;
        const auto generationBefore = engine.stateGeneration;
        const int history = historyCount();
        const auto dispatchedBefore = shell.lastDispatched;
        const int samples = shell.solverHistory.size();
        check(samples >= 2, QString("the plot has %1 published samples to draw")
                                 .arg(samples));
        auto series = shell.findChild<QComboBox *>("solverPlotSeries");
        check(series, "the plot's series selector exists");
        // The plot lives on a scrolling page, so rather than depend on where
        // that page happens to be scrolled, each series is painted explicitly
        // into a pixmap. `render` runs the real paintEvent.
        auto repaint = [&] {
            QPixmap canvas(qMax(240, shell.solverPlot->width()),
                           qMax(140, shell.solverPlot->height()));
            canvas.fill(Qt::white);
            shell.solverPlot->render(&canvas);
            QTest::qWait(20);
        };
        for (int index = 0; index < 3; ++index) {
            series->setCurrentIndex(index);
            repaint();
        }
        series->setCurrentIndex(0);
        repaint();
        log << "plot drew " << shell.solverPlot->drawn << " of " << samples
            << " samples, range " << shell.solverPlot->low << " to "
            << shell.solverPlot->high << '\n';
        check(shell.solverPlot->drawn == samples,
              QString("the energy plot drew exactly the %1 published samples")
                  .arg(samples));
        // The plot's extremes are published energies, not values it invented.
        double lowest = shell.solverHistory.first().energy;
        double highest = lowest;
        for (const auto &sample : shell.solverHistory) {
            lowest = qMin(lowest, sample.energy);
            highest = qMax(highest, sample.energy);
        }
        check(shell.solverPlot->low == lowest && shell.solverPlot->high == highest,
              "the plot's range is the published energies' own range");
        // The residual series draws the published constraint residuals, on
        // their own axis, and those residuals really moved over the run.
        series->setCurrentIndex(2);
        repaint();
        int withResidual = 0;
        double residualLow = 0, residualHigh = 0;
        for (const auto &sample : shell.solverHistory) {
            if (!sample.haveResidual) continue;
            if (!withResidual++) residualLow = residualHigh = sample.residual;
            residualLow = qMin(residualLow, sample.residual);
            residualHigh = qMax(residualHigh, sample.residual);
        }
        log << "residual series: drew " << shell.solverPlot->drawn << " of "
            << withResidual << ", range " << QString::number(residualLow, 'g', 17)
            << " to " << QString::number(residualHigh, 'g', 17) << '\n';
        check(withResidual >= 5 && shell.solverPlot->drawn == withResidual,
              QString("the residual series drew exactly the %1 published "
                      "constraint residuals").arg(withResidual));
        check(shell.solverPlot->low == residualLow &&
              shell.solverPlot->high == residualHigh && residualLow != residualHigh,
              "its range is the published residuals' own range, and they moved");
        series->setCurrentIndex(0);
        repaint();
        check(value("total_energy") == energyBefore &&
              settingsOf(solver()) == settingsBefore &&
              engine.stateRevision == revisionBefore &&
              engine.stateGeneration == generationBefore,
              "drawing every series changed no published value, no setting, "
              "no revision and no generation");
        check(historyCount() == history && shell.lastDispatched == dispatchedBefore,
              "and it sent no command");
        // Clearing the collected samples is a GUI-side act with no engine side.
        button("solverPlotClear")->click();
        QTest::qWait(60);
        check(shell.solverHistory.isEmpty() && historyCount() == history &&
              value("total_energy") == energyBefore &&
              engine.stateRevision == revisionBefore,
              "clearing the history forgot the samples and touched the engine not at all");
        check(label("solverPlotCount").contains("0 published boundary samples"),
              "and says how many samples it holds");
        type("go 1");
        check(ready(), "one more iteration after the clear");
        settle();
        check(shell.solverHistory.size() == 1,
              "the next published boundary starts the history again");
    }

    // ---- 10. the registry describes every one of these controls ------------
    {
        bool registered = true;
        QStringList ids = {"evolve.scale", "evolve.scale_limit", "evolve.scale_scale",
                           "evolve.optimize", "evolve.fix_scale",
                           "evolve.conjugate_gradient", "evolve.ribiere",
                           "evolve.check_increase", "evolve.normalize_force",
                           "evolve.jiggle", "evolve.jiggle_temperature",
                           "evolve.runge_kutta", "evolve.diffusion",
                           "evolve.diffusion_coefficient", "evolve.converge"};
        for (const auto &id : ids) {
            const auto action = Actions::find(id);
            if (!action || action->menu != "Evolve") { registered = false;
                log << "  not a registry Evolve action: " << id << '\n'; }
        }
        check(registered, QString("all %1 evolution controls are registry actions "
                                  "in the Evolution menu").arg(ids.size()));
        bool menued = true;
        for (const auto &id : ids)
            if (!shell.findChild<QAction *>("action_" + id)) {
                menued = false;
                log << "  no menu action for " << id << '\n';
            }
        check(menued, "each one also appears as a menu item built from the registry");
        log << "registry actions: " << Actions::all().size() << '\n';
    }

    QFile transcriptFile(directory + "/transcript.txt");
    if (transcriptFile.open(QIODevice::WriteOnly | QIODevice::Text))
        transcriptFile.write(transcriptText().toUtf8());
    QFile historyFile(directory + "/history.txt");
    if (historyFile.open(QIODevice::WriteOnly | QIODevice::Text) && shell.historyList)
        for (int i = 0; i < shell.historyList->count(); ++i)
            historyFile.write(shell.historyList->item(i)->text().toUtf8() + "\n");
    if (shell.evolutionDock) { shell.evolutionDock->show(); shell.evolutionDock->raise(); }
    QTest::qWait(120);
    shell.screen()->grabWindow(shell.winId()).save(directory + "/01-evolution.png");
    log << (passed ? "ALL CHECKS PASSED" : "FAILURES ABOVE") << '\n';
    QFile marker(directory + "/done.txt");
    if (marker.open(QIODevice::WriteOnly | QIODevice::Text)) marker.write("done\n");
    return passed ? 0 : 1;
}
