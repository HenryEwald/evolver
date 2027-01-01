// FIX-508: a fine design opens, changes and is saved without holding up the window.
#include "shell.h"
#include "engine.h"
#include "theme.h"
#include "viewport.h"
#include "fluid/datafilepanel.h"
#include "fluid/designpreparation.h"
#include "fluid/templates.h"
#include <QDir>
#include <QDockWidget>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QLabel>
#include <QPlainTextEdit>
#include <QStatusBar>
#include <QTextStream>
#include <QTimer>
#include <QtTest/QTest>

int verifyDesignPreparation(Shell &shell, Engine &engine, const QString &directory)
{
    QDir().mkpath(directory);
    const QDir out(QFileInfo(directory).absoluteFilePath());
    QFile file(out.filePath("checks.txt"));
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text))
        return 2;
    QTextStream log(&file);
    bool passed = true;
    auto check = [&](bool ok, const QString &description) {
        log << (ok ? "PASS " : "FAIL ") << description << '\n';
        log.flush();
        passed &= ok;
    };
    auto wait = [&](auto predicate, int limit = 10000) {
        QElapsedTimer clock;
        clock.start();
        while (!predicate() && clock.elapsed() < limit)
            QTest::qWait(5);
        return bool(predicate());
    };
    wait([&] { return engine.ready && !engine.busy(); });

    // The same work done at once, as it was before: its time and its result are the reference.
    QString why;
    auto fine = Fluid::loadTemplate(":/fluid/templates/10-two-layer.fe", &why);
    check(bool(fine), "template 10 loads: " + why);
    if (!fine)
        return 1;
    for (auto &p : fine->parameters)
        if (p.name == "oil_depth") p.expression = "0.6";
    fine->mesh.targetLength = "0.15";
    fine->userText = "// A design with text of its own is drawn from its datafile.\n";
    auto withDepth = [&](const QString &depth) {
        auto d = *fine;
        for (auto &p : d.parameters)
            if (p.name == "oil_depth") p.expression = depth;
        return d;
    };
    const auto changed = withDepth("0.7");
    struct Reference { Fluid::PreparedDesign design; Fluid::DatafileScene scene; QByteArray text; };
    const auto tokens = Theme::tokens(Theme::current());
    auto reference = [&](const Fluid::FluidDesign &d) {
        Reference r;
        r.design = Fluid::prepareDesign(d);
        r.text = Fluid::composeDatafile(d, r.design.text, nullptr);
        r.scene = Fluid::datafileScene(r.text, tokens);
        Fluid::scaleDatafileScene(r.scene, r.design.text.l0);
        return r;
    };
    QElapsedTimer clock;
    clock.start();
    const auto first = reference(*fine);
    const auto workMs = clock.elapsed();
    const auto second = reference(changed);
    check(first.design.text.errors.isEmpty() && second.design.text.errors.isEmpty(), "both designs generate " + (first.design.text.errors + second.design.text.errors).join("; "));
    log << "INFO " << first.design.study.model.facets.size() << " facets; the work done at once takes " << workMs << " ms\n";
    const QString path = out.filePath("fine.fe");
    {
        QFile f(path);
        check(f.open(QIODevice::WriteOnly) && f.write(first.text) == first.text.size(), "fine.fe is written");
    }

    if (!shell.browser)
        shell.buildDesignWorkspace();
    shell.selectWorkspace(Shell::Workspace::Design);
    QTest::qWait(500);
    shell.designMeshDock->show();
    shell.designMeshDock->raise();
    QTest::qWait(200);
    shell.designWaitMs = 15;   // the value in normal use

    // The longest time between two turns of the event loop, per step.
    qint64 longest = 0;
    QElapsedTimer turn;
    QTimer beat;
    beat.setInterval(5);
    beat.setTimerType(Qt::PreciseTimer);
    QObject::connect(&beat, &QTimer::timeout, [&] { longest = qMax(longest, turn.restart()); });
    bool busyText = false;
    QObject::connect(&beat, &QTimer::timeout, [&] { busyText |= shell.statusBar()->currentMessage().startsWith("Preparing the design"); });
    auto step = [&](const QString &name, auto action, auto finished) {
        longest = 0;
        busyText = false;
        turn.start();
        beat.start();
        clock.start();
        action();
        const auto call = clock.elapsed();
        const bool done = wait(finished);
        QTest::qWait(300);
        beat.stop();
        check(done, name + ": finishes");
        log << "INFO " << name << ": " << clock.elapsed() - 300 << " ms in all, " << call << " ms in the action, longest block " << longest << " ms\n";
        // A limit on the longest block that holds on a loaded PC. The work itself is longer.
        check(longest < 250, name + QString(": the event loop is never held for 250 ms (%1)").arg(longest));
    };
    auto label = [&] {
        const auto l = shell.findChild<QLabel *>("designMeshDiagnostics");
        return l ? l->text() : QString("no label");
    };
    auto sameTriangles = [&](const Reference &r) {
        const auto &a = shell.datafileDrawn.scene, &b = r.scene.scene;
        bool same = a.triangles.size() == b.triangles.size() && a.lines == b.lines;
        for (qsizetype i = 0; same && i < a.triangles.size(); ++i)
            same = memcmp(&a.triangles[i].p, &b.triangles[i].p, sizeof a.triangles[i].p) == 0;
        return same;
    };
    auto drawn = [&](const Reference &r) {
        return sameTriangles(r) && shell.datafileDrawn.summary == r.scene.summary && shell.datafileDrawn.lineOwners == r.scene.lineOwners &&
               shell.datafileDrawn.triangleOwner == r.scene.triangleOwner && !shell.datafileDrawn.triangleOwner.isEmpty();
    };
    auto sameDrawing = [&](const Reference &r, const QString &name) {
        check(drawn(r), name + ": the drawing equals the one made at once");
        const auto *text = shell.generatedCache.find(shell.design.sha256Hex());
        check(text && text->text == r.design.text.text, name + ": the datafile text equals the one made at once");
    };
    auto &jobs = shell.preparation();

    step("open", [&] { check(shell.openDesign(path, &why, true), "the fine design opens: " + why); },
         [&] { return drawn(first); });
    check(busyText, "open: the status line says that the design is prepared");
    check(!shell.statusBar()->currentMessage().startsWith("Preparing"), "open: that text goes away");
    sameDrawing(first, "open");

    step("mesh preview", [&] { shell.runDesignAction("design.preview_mesh"); },
         [&] { return !shell.viewport->designScene().meshLines.isEmpty(); });
    check(shell.viewport->designScene().meshLines == first.design.mesh.lines &&
          shell.viewport->designScene().contactLines == first.design.mesh.contactLines, "mesh preview: the mesh equals the one made at once");

    // Two changes while the first is still prepared: the result of the earlier one is dropped.
    const int droppedBefore = jobs.study.dropped();
    step("change twice", [&] {
        shell.applyDesignEdit(withDepth("0.65"), "Oil depth");
        QTest::qWait(60);
        check(jobs.study.pending(), "change twice: the first change is still prepared");
        check(shell.viewport->designScene().meshLines.isEmpty(), "change twice: the mesh of the earlier design is not shown");
        check(label().startsWith("Preparing the mesh preview"), "change twice: the Mesh dock says so: " + label());
        shell.applyDesignEdit(changed, "Oil depth");
    }, [&] { return drawn(second) && !shell.viewport->designScene().meshLines.isEmpty(); });
    check(jobs.study.dropped() == droppedBefore + 1, "change twice: the result of the first change is dropped");
    sameDrawing(second, "change twice");
    check(shell.viewport->designScene().meshLines == second.design.mesh.lines, "change twice: the mesh is that of the last change");

    step("Generate at once after a change", [&] {
        shell.applyDesignEdit(*fine, "Oil depth");
        check(shell.runDesignAction("design.study_generate"), "Generate succeeds: " + shell.studyStatus);
        check(shell.generatedStudy && shell.generatedDesignHash == fine->sha256Hex(), "Generate gives the study of the design on screen");
    }, [&] { return drawn(first); });

    step("Save at once after a change", [&] {
        shell.applyDesignEdit(changed, "Oil depth");
        check(shell.saveDesign(path, &why), "Save succeeds: " + why);
        QFile f(path);
        check(f.open(QIODevice::ReadOnly) && f.readAll() == second.text, "Save writes the same bytes as before");
    }, [&] { return drawn(second); });

    step("Datafile dock", [&] { shell.showDatafileDock(); },
         [&] { return shell.datafileShownHash.size() && shell.findChild<QLabel *>("datafileLinked")->text().endsWith("up to date") &&
                       !shell.datafilePanel->findChild<QPlainTextEdit *>("designDatafileEditor")->isReadOnly(); });
    QString shown = shell.datafilePanel->findChild<QPlainTextEdit *>("designDatafileEditor")->toPlainText();
    check(shown.toUtf8() == QByteArray(second.text).replace("\r\n", "\n"), "Datafile dock: the editor shows the whole text");
    log << (passed ? "PASS" : "FAIL") << " all\n";
    return passed ? 0 : 1;
}
