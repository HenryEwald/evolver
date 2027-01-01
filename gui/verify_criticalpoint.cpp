// D-243 acceptance run: the Stability and Convergence docks in the real GUI
// against the real engine. Classify point, Modes, Perturb and relax, Load,
// Restore, λ_min samples and the Convergence monitor are driven through
// their production controls; every surface the tools move must come back
// to the same energy and vertex count.
//
// Models: fe/catbody.fe after its tutorial evolution (a minimum) and fe/cat.fe
// stretched to rmax 1.7 on the unstable catenoid (a saddle of index 1). The
// engine keeps its default options (-p1), so the threaded Hessian is
// exercised too (D-170 lifted).
#include "criticalpanel.h"
#include "engine.h"
#include "shell.h"
#include <QComboBox>
#include <QDir>
#include <QDockWidget>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QRegularExpression>
#include <QSpinBox>
#include <QTableWidget>
#include <QTabWidget>
#include <QTextStream>
#include <QtTest/QTest>
#include <cmath>

int verifyCriticalPoint(Shell &shell, Engine &initialEngine, const QString &directory)
{
    Engine *engine = &initialEngine;
    const auto executable = engine->executablePath(), workingDirectory = engine->workingDirectory();
    QDir().mkpath(directory);
    QDir out(QFileInfo(directory).absoluteFilePath());
    QFile checks(out.filePath("checks.txt"));
    if (!checks.open(QIODevice::WriteOnly | QIODevice::Text)) return 2;
    QTextStream log(&checks);
    bool passed = true;
    auto check = [&](bool ok, const QString &name) { log << (ok ? "PASS " : "FAIL ") << name << '\n'; log.flush(); passed &= ok; return ok; };
    auto note = [&](const QString &text) { log << "  " << text << '\n'; log.flush(); };
    auto wait = [&](auto pred, int limit) { QElapsedTimer t; t.start(); while (!pred() && t.elapsed() < limit) QTest::qWait(10); return pred(); };
    auto settle = [&](int limit = 600000) {
        return wait([&] { return engine->failed || engine->finished || (engine->ready && !engine->busy() && engine->inputContext().isEmpty()); }, limit)
               && !engine->failed && !engine->finished;
    };
    auto energy = [&] { return engine->stateValues.value("total_energy").toString().toDouble(); };
    auto vertices = [&] { return engine->stateValues.value("counts").toObject().value("vertices").toString().toLongLong(); };
    auto run = [&](const QString &command) { return shell.dispatch(command, "Critical-point verification") && settle(); };
    auto widget = [&](const char *name) { return shell.findChild<QWidget *>(QString::fromLatin1(name)); };
    auto label = [&](const char *name) { auto l = shell.findChild<QLabel *>(QString::fromLatin1(name)); return l ? l->text() : QString(); };
    auto button = [&](const char *name) { return shell.findChild<QPushButton *>(QString::fromLatin1(name)); };
    auto capture = [&](const char *dock, const QString &name) {
        if (auto w = shell.findChild<QDockWidget *>(QString::fromLatin1(dock))) w->grab().save(out.filePath(name + ".png"));
    };
    // FIX-144, FIX-233: the panel follows the engine back to idle. Ten seconds
    // of an idle engine beside a busy panel is a failure, not a slow command.
    auto back = [&](int limit) {
        QElapsedTimer idle; bool enabled = false;
        wait([&] {
            auto c = button("stabilityClassify");
            const bool resting = engine->ready && !engine->busy();
            enabled = resting && c && c->isEnabled();
            if (!resting) idle.invalidate(); else if (!idle.isValid()) idle.start();
            return enabled || engine->failed || engine->finished || (idle.isValid() && idle.elapsed() > 10000);
        }, limit);
        if (!enabled) note("last engine events: " + shell.lifecycleTrace.mid(qMax<qsizetype>(0, shell.lifecycleTrace.size() - 12)).join("; "));
        return enabled;
    };
    // A press finishes when the engine is back at a boundary and the panel's
    // Classify button is enabled again (it is disabled while a check runs).
    auto press = [&](const char *name, int limit = 600000) {
        auto b = button(name);
        if (!check(b && b->isEnabled(), QString("%1 enabled").arg(name))) {
            note(QString("panel says \"%1\"; verdict \"%2\"; tooltip \"%3\"").arg(label("stabilityReady"), label("stabilityVerdict"), b ? b->toolTip() : QString()));
            return false;
        }
        b->click();
        QTest::qWait(50);
        const bool done = back(limit);
        if (!done) note(QString("%1 did not come back: panel says \"%2\", engine ready %3, busy %4, input \"%5\"")
                            .arg(name, label("stabilityReady"), engine->ready ? "yes" : "no", engine->busy() ? "yes" : "no", engine->inputContext()));
        return done;
    };
    auto load = [&](const QString &model) {
        engine->stop();
        wait([&] { return engine->finished; }, 30000);
        engine = new Engine(&shell);
        shell.attachEngine(engine);
        engine->launch(executable, QDir(workingDirectory).filePath(model), workingDirectory);
        return settle() && wait([&] { return shell.haveEngineState() && vertices() > 0; }, 30000);
    };
    auto same = [&](double before, long long count, const QString &what) {
        const double after = energy();
        note(QString("%1: energy %2 (before %3), vertices %4 (before %5)").arg(what).arg(after, 0, 'g', 17).arg(before, 0, 'g', 17).arg(vertices()).arg(count));
        return check(std::fabs(after - before) <= 1e-12 * std::max(1.0, std::fabs(before)) && vertices() == count, what + " leaves the surface as it was");
    };

    check(settle(), "real engine ready");
    log << "engine options " << engine->options.join(' ') << '\n';

    // Convergence monitor: opens without a command.
    const auto revision = engine->stateRevision;
    check(Critical::runAction(shell, "stability.convergence"), "STUDY > MONITOR > Convergence handled");
    QTest::qWait(200);
    auto convergence = shell.findChild<QDockWidget *>("convergenceDock");
    check(convergence && convergence->isVisible(), "Convergence dock shown");
    check(engine->stateRevision == revision, "opening the monitor sends no command");

    // 1. catbody: a minimum.
    if (check(load("fe/catbody.fe"), "fe/catbody.fe loaded")) {
        for (const auto &line : {"u", "body[1].target := 4", "g 5", "r", "g 5", "V", "V", "r", "g 10"})
            if (!check(run(line), QString("catbody: %1").arg(line))) break;
        const double e0 = energy(); const long long n0 = vertices();
        check(Critical::runAction(shell, "stability.classify"), "RESULTS > STABILITY > Classify point handled");
        QTest::qWait(50);
        check(back(600000), "Classify finishes and the panel is ready again");
        note("verdict: " + label("stabilityVerdict") + " | " + label("stabilityCertificate"));
        note("status: " + label("stabilityClassifyStatus"));
        check(label("stabilityVerdict").startsWith("Minimum"), "catbody classifies as Minimum");
        check(label("stabilityClassifyStatus").contains("put back"), "Classify reports the surface put back");
        same(e0, n0, "Classify");
        auto results = shell.findChild<QTableWidget *>("stabilityResults");
        check(results && results->rowCount() >= 4, "Classify fills the results table");
        capture("stabilityDock", "classify-minimum");
        // FIX-144, FIX-233: the shell's own display command follows a check at
        // once. A page drawn while it runs must come back when it ends.
        check(settle(), "engine idle before the display command");
        shell.displayRequested = false;
        shell.requestDisplay();
        auto pages = shell.findChild<QTabWidget *>("stabilityTabs");
        if (pages) { pages->setCurrentIndex(1); pages->setCurrentIndex(0); }
        auto again = button("stabilityClassify");
        check(shell.displayRequested && !engine->ready && again && !again->isEnabled(), "the page waits while the display command runs");
        check(back(30000), "the page is ready again after the display command");

        // λ_min: one sample, then a refined mesh adds a second.
        if (auto tabs = shell.findChild<QTabWidget *>("stabilityTabs")) tabs->setCurrentIndex(3);
        QTest::qWait(100);
        auto lambda = shell.findChild<QTableWidget *>("stabilityLambdaTable");
        check(lambda && lambda->rowCount() == 1, "one λ_min sample after one Classify");
        check(run("r") && run("g 10"), "catbody refined and relaxed");
        check(label("stabilityVerdict").contains("surface changed"), "the verdict is marked stale after the user's own commands");
        check(press("stabilityClassify"), "Classify again on the refined mesh");
        note("refined verdict: " + label("stabilityVerdict"));
        check(lambda && lambda->rowCount() == 2, "a second λ_min sample after refining");
        capture("stabilityDock", "lambda-refinement");

        // The monitor saw the g steps of this engine.
        auto table = shell.findChild<QTableWidget *>("convergenceTable");
        QTest::qWait(400);
        note("monitor: " + label("convergenceSummary"));
        check(table && table->rowCount() > 0, "Convergence table lists the engine's relax traces");
        capture("convergenceDock", "convergence-engine");
    }

    // 2. cat.fe: a saddle of index 1, then Modes, Perturb, Load and Restore.
    if (check(load("fe/cat.fe"), "fe/cat.fe loaded")) {
        for (const auto &line : {"rmax := 1.7", "recalc", "r", "r", "r",
                                 "foreach vertex gui_vv where not fixed do { gui_rr := 0.57*cosh(gui_vv.z/0.57); gui_th := atan2(gui_vv.y,gui_vv.x); gui_vv.x := gui_rr*cos(gui_th); gui_vv.y := gui_rr*sin(gui_th) }",
                                 "recalc", "u", "V", "V", "u", "hessian_normal on", "hessian_seek",
                                 "hessian", "hessian", "hessian", "hessian", "hessian", "hessian"})
            if (!check(run(line), QString("cat: %1").arg(QString(line).left(40)))) break;
        const double e0 = energy(); const long long n0 = vertices();
        // FIX-483: colours of the model's own, to be found again below.
        check(run("set facet frontcolor green where id < 100") && run("set facet backcolor yellow where id > 50"), "the facets have their own colours");
        auto colours = [&] {
            const qsizetype from = shell.transcript->toPlainText().size();
            if (!run("printf \"COLOURS %d %d %d\\n\", sum(facet, id*frontcolor), sum(facet, id*backcolor), count(facet, 1)")) return QString();
            static const QRegularExpression line("COLOURS (\\d+ \\d+ \\d+)");
            QRegularExpressionMatch found;
            wait([&] { found = line.match(shell.transcript->toPlainText().mid(from)); return found.hasMatch(); }, 5000);
            return found.captured(1);
        };
        const QString own = colours();
        note("colours: " + own);
        if (auto tabs = shell.findChild<QTabWidget *>("stabilityTabs")) tabs->setCurrentIndex(0);
        check(label("stabilityVerdict") == "Not classified", "a new model clears the last verdict");
        check(press("stabilityClassify"), "Classify the stretched catenoid");
        note("verdict: " + label("stabilityVerdict") + " | " + label("stabilityCertificate"));
        check(label("stabilityVerdict").startsWith("Saddle, index 1"), "the stretched catenoid classifies as Saddle, index 1");
        same(e0, n0, "Classify");
        capture("stabilityDock", "classify-saddle");

        if (auto tabs = shell.findChild<QTabWidget *>("stabilityTabs")) tabs->setCurrentIndex(1);
        auto modes = shell.findChild<QListWidget *>("stabilityModeList");
        check(modes && modes->count() > 0 && modes->item(0)->text().contains("negative"), "mode 1 is listed as negative");
        if (modes && modes->count()) modes->setCurrentRow(0);
        check(press("stabilityShowMode"), "Show mode 1");
        note("mode: " + label("stabilityModeStatus"));
        check(std::fabs(energy() - e0) > 1e-9 && label("stabilityModeStatus").startsWith("Mode 1"), "Show mode moves the surface and reports it");
        capture("stabilityDock", "mode-1");
        check(press("stabilityRestore"), "Restore surface");
        same(e0, n0, "Show mode, then Restore");

        if (auto tabs = shell.findChild<QTabWidget *>("stabilityTabs")) tabs->setCurrentIndex(2);
        if (auto steps = shell.findChild<QSpinBox *>("stabilityPerturbSteps")) steps->setValue(60);
        check(press("stabilityPerturbRun"), "Perturb and relax both sides");
        note("perturb: " + label("stabilityPerturbStatus"));
        check(label("stabilityPerturbStatus").contains("saddle"), "Perturb finds the saddle along mode 1");
        same(e0, n0, "Perturb and relax");
        capture("stabilityDock", "perturb");
        check(press("stabilityLoadMinus"), "Load the - side");
        note(QString("loaded energy %1").arg(energy(), 0, 'g', 17));
        check(energy() < e0 && vertices() == n0, "the - side is the lower-energy relaxed surface");
        check(press("stabilityPerturbRestore"), "Restore the start");
        same(e0, n0, "Load, then Restore");

        // FIX-483: Perturb straight after Show mode, without Restore surface.
        check(!own.isEmpty() && colours() == own, "the facets have their own colours after Restore");
        check(press("stabilityShowMode") && colours() != own, "Show mode colours the facets");
        check(press("stabilityPerturbRun") && colours() == own, "Perturb puts the facet colours back");
        same(e0, n0, "Show mode, then Perturb");
        capture("stabilityDock", "perturb-after-mode");
        check(press("stabilityLoadMinus") && colours() == own, "the loaded side has the facets' own colours");
        check(press("stabilityShowMode") && colours() != own, "Show mode again");
        if (auto steps = shell.findChild<QSpinBox *>("stabilityPerturbSteps")) steps->setValue(100000);
        if (auto stop = shell.findChild<QLineEdit *>("stabilityPerturbTolerance")) stop->setText("1e-300");
        if (auto b = button("stabilityPerturbRun"); check(b && b->isEnabled(), "Perturb can run")) {
            b->click();
            QTest::qWait(1500);
            check(engine->busy() && engine->cancel(), "Perturb is stopped while a side relaxes");
            check(back(60000), "the panel is ready after the stop");
            note("stopped: " + label("stabilityPerturbStatus"));
            check(colours() == own, "a stopped Perturb leaves the facets' own colours");
            check(press("stabilityPerturbRestore") && colours() == own, "Restore after the stop");
            same(e0, n0, "a stopped Perturb, then Restore");
        }
    }

    log << (passed ? "RESULT PASS" : "RESULT FAIL") << '\n';
    log.flush();
    return passed ? 0 : 1;
}
