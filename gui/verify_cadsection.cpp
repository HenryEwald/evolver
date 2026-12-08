// D-259 route --verify-cad-section (Task 15): Section to sketch. The bracket
// STL is imported as a reference, selected, and cut at mid-thickness through
// the DESIGN > INSERT > Section to sketch dialog; the new sketch carries the
// fitted outline (5 lines, 2 arcs) and hole (1 circle) with its source, in
// one Undo step. A plane that misses the part is refused with the design
// unchanged. The sketch is then extruded into a solid. Captures at 100% and,
// in a child process, at QT_SCALE_FACTOR 2. Real window off the desktop; no
// synthesized OS input.
#include "verify_workspacecommon.h"
#include "shell.h"
#include "engine.h"
#include "viewport.h"
#include "verifycapture.h"
#include "cad/cadshell.h"
#include "cad/facespanel.h"
#include "cad/importdialog.h"
#include "fluid/designcommandmodel.h"
#include "fluid/profiles.h"
#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QLabel>
#include <QLineEdit>
#include <QProcess>
#include <QPushButton>
#include <QTemporaryDir>
#include <QTextStream>
#include <QWindow>
#include <QtTest/QTest>

namespace {
const char *childVariable = "EVOLVER_CAD_SECTION_CHILD";
}

int verifyCadSection(Shell &shell, Engine &engine, const QString &directory)
{
    using namespace Fluid;
    QDir().mkpath(directory);
    QDir out(QFileInfo(directory).absoluteFilePath());
    QFile file(out.filePath("checks.txt"));
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text))
        return 2;
    QTextStream log(&file);
    bool passed = true;
    auto check = [&](bool ok, const QString &text) {
        log << (ok ? "PASS " : "FAIL ") << text << '\n';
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
    const QString scale = qEnvironmentVariable("QT_SCALE_FACTOR", "1");
    check(wait([&] { return engine.ready && !engine.busy(); }), "real engine ready");
    log << "platform " << QGuiApplication::platformName() << " renderer " << shell.viewport->renderer << '\n';
    check(QGuiApplication::platformName() == "windows" && shell.isVisible() && shell.windowHandle()->isExposed()
          && shell.frameGeometry().right() < 0 && shell.frameGeometry().bottom() < 0, "real window exposed off desktop");
    check(shell.viewport->isValid(), "real graphics context");
    if (auto autosave = shell.findChild<QCheckBox *>("checkpointAutosaveEnabled"))
        autosave->setChecked(false);
    shell.setMinimumSize(1600, 960);
    shell.resize(1600, 960);
    auto mode = WorkspaceEvidence::selector(shell);
    check(mode != nullptr, "workspace switch exists");
    if (!mode)
        return 1;
    mode->setCurrentIndex(2);
    QTest::qWait(200);
    check(shell.designMode, "Design workspace");
    auto start = FluidDesign::empty();
    start.units = Units{};
    start.features.clear();
    shell.applyDesignEdit(start, "CAD section route fixture");
    shell.designUndo.clear();

    QTemporaryDir scratch;
    const QDir work(scratch.path());
    QString why;
    check(scratch.isValid() && shell.saveDesign(work.filePath("start.evfd"), &why), "design saved in the scratch folder: " + why);
    auto capture = [&](const QString &name) {
        const double isometric[3] = {1, -1, 1};
        shell.viewport->standardView(isometric);
        QTest::qWait(500);
        shell.viewport->fit();
        wait([&] { return !shell.viewport->navigation.animating(); });
        QTest::qWait(150);
        check(Verify::captureWindow(&shell, out, name), "whole-window capture " + name + " at scale " + scale);
    };

    const QString path = work.filePath("bracket-binary.stl");
    {
        QFile in(":/cad/bracket-binary.stl"), copy(path);
        check(in.open(QIODevice::ReadOnly) && copy.open(QIODevice::WriteOnly) && copy.write(in.readAll()) > 0, "bracket fixture copied");
    }
    bool settled = false;
    auto dialog = Cad::openImportDialog(shell, path);
    if (dialog) {
        dialog->settled = [&] { settled = true; };
        wait([&] { return (settled && dialog->ready()) || !dialog->failure().isEmpty(); });
        QTest::qWait(100);
    }
    auto ok = dialog ? dialog->findChild<QPushButton *>("cadImportOk") : nullptr;
    check(ok && ok->isEnabled(), "bracket reads");
    if (!ok)
        return 1;
    QTest::mouseClick(ok, Qt::LeftButton);
    check(wait([&] { return shell.design.references.size() == 1; }), "bracket imported");
    if (shell.design.references.size() != 1)
        return 1;
    const auto reference = shell.design.references[0];
    log << "reference units " << reference.source.units << '\n';
    check(reference.source.units == "mm", "bracket units guessed as mm");

    // Without a selected reference the action explains what to select.
    shell.designSelection.clear();
    shell.renderDesign();
    QTest::qWait(100);
    check(!shell.runDesignAction("design.section_to_sketch") && !shell.findChild<QDialog *>("cadSectionDialog"),
          "Section to sketch without a reference opens no dialog");

    shell.designSelection = reference.id;
    shell.renderDesign();
    QTest::qWait(200);
    const auto withReference = shell.design.serialize();
    const int undoIndex = shell.designUndo.index();
    check(shell.runDesignAction("design.section_to_sketch"), "DESIGN > INSERT > Section to sketch opens");
    auto section = shell.findChild<QDialog *>("cadSectionDialog");
    auto plane = section ? section->findChild<QComboBox *>("cadSectionField_plane") : nullptr;
    auto offset = section ? section->findChild<QLineEdit *>("cadSectionField_offset") : nullptr;
    auto tolerance = section ? section->findChild<QLineEdit *>("cadSectionField_tolerance") : nullptr;
    auto apply = section ? section->findChild<QPushButton *>("cadSectionOk") : nullptr;
    auto note = section ? section->findChild<QLabel *>("cadSectionNote") : nullptr;
    check(section && plane && offset && tolerance && apply && note, "the dialog has plane, offset, tolerance and OK");
    if (!section || !plane || !offset || !tolerance || !apply || !note)
        return 1;
    check(plane->count() == 3 && plane->currentText() == "XY" && tolerance->text() == "0.05",
          "defaults: plane XY of XY, XZ, YZ; tolerance 0.05 mm (" + tolerance->text() + ")");
    capture("section-dialog");

    // A plane above the part cuts nothing: refused, the dialog stays open.
    offset->setText("50");
    apply->click();
    QTest::qWait(100);
    check(section->isVisible() && note->text() == "The plane does not cut the reference" && shell.design.serialize() == withReference
              && shell.designUndo.index() == undoIndex,
          "a plane that misses the part is refused and changes nothing: " + note->text());

    offset->setText("5");
    apply->click();
    check(wait([&] { return shell.design.sketches.size() == 1; }), "mid-thickness section adds one sketch");
    if (shell.design.sketches.size() != 1)
        return 1;
    const Sketch s = shell.design.sketches[0];
    int lines = 0, arcs = 0, circles = 0;
    for (const auto &e : s.entities) {
        lines += e.kind == EntityKind::Line;
        arcs += e.kind == EntityKind::Arc;
        circles += e.kind == EntityKind::Circle;
    }
    log << "sketch " << s.name << ": " << lines << " lines, " << arcs << " arcs, " << circles << " circles, " << s.constraints.size() << " constraints\n";
    check(lines == 5 && arcs == 2 && circles == 1, "the sketch fits 5 lines, 2 arcs and 1 circle");
    check(s.plane == SketchPlane::XY && s.offset == "5" && s.source.kind == "section" && s.source.reference == reference.id && s.source.plane == "XY",
          "the sketch lies on XY at 5 and records its source section");
    QStringList profileWhy;
    const auto loops = profiles(s, &profileWhy);
    check(profileWhy.isEmpty() && loops.size() == 1 && loops[0].holes.size() == 1, "one closed profile with a hole: " + profileWhy.join("; "));
    check(shell.designUndo.index() == undoIndex + 1 && shell.designUndo.undoText() == "Section to sketch", "one Undo step \"Section to sketch\"");
    check(!section->isVisible() || wait([&] { return !shell.findChild<QDialog *>("cadSectionDialog"); }, 2000), "the dialog closes");
    shell.designUndo.undo();
    QTest::qWait(100);
    check(shell.design.serialize() == withReference, "Undo removes the sketch");
    shell.designUndo.redo();
    QTest::qWait(100);
    check(shell.design.sketches.size() == 1, "Redo restores it");

    // Extrude the section into a solid wall 10 mm thick.
    CommandContext c;
    c.sketch = shell.design.sketches[0].id;
    const auto extruded = applyCommand(shell.design, CommandKind::Extrude, {{"distance", "10"}, {"role", "Wall"}}, c, &why);
    check(extruded.has_value(), "Extrude the section: " + why);
    if (extruded) {
        shell.applyDesignEdit(*extruded, "Extrude");
        QStringList errors;
        const auto solids = evaluate(shell.design, &errors);
        check(errors.isEmpty() && solids.size() == 1 && solids[0].faces.size() >= 10,
              QString("the extruded bracket evaluates: %1 faces %2").arg(solids.value(0).faces.size()).arg(errors.join("; ")));
    }
    shell.designSelection = reference.id;
    shell.renderDesign();
    capture("section-extruded");

    // Task 16: Project imported edges and the silhouette into a new XY sketch.
    check(shell.newSketch(SketchPlane::XY, "0") && shell.sketchController, "a new XY sketch is being edited");
    if (shell.sketchController) {
        const auto countProjected = [&] {
            int n = 0;
            for (const auto &e : shell.design.sketches.last().entities)
                n += e.projected;
            return n;
        };
        const auto beforeProject = shell.design.serialize();
        const int projectUndo = shell.designUndo.index();
        check(shell.runDesignAction("design.sketch_project_edges"), "SKETCH > Project imported edges");
        const int edges = countProjected();
        log << "imported edges: " << edges << " projected entities\n";
        check(edges > 8 && shell.designUndo.index() == projectUndo + 1, "the bracket outline and hole project in one Undo step");
        capture("project-edges");
        shell.designUndo.undo();
        QTest::qWait(100);
        check(shell.design.serialize() == beforeProject, "Undo removes the projected edges");
        check(shell.runDesignAction("design.sketch_project_silhouette"), "SKETCH > Project silhouette");
        const int outline = countProjected();
        log << "silhouette: " << outline << " projected entities\n";
        check(outline == edges, "seen along z, the silhouette is the same outline as the sharp edges");
        shell.designUndo.undo();
        QTest::qWait(100);
        check(shell.design.serialize() == beforeProject, "Undo removes the silhouette");
        shell.finishSketch();
        check(!shell.runDesignAction("design.sketch_project_edges"), "Project imported edges needs a sketch being edited");
    }

    if (!qEnvironmentVariableIsSet(childVariable)) {
        QProcess child;
        auto environment = QProcessEnvironment::systemEnvironment();
        environment.insert("QT_SCALE_FACTOR", "2");
        environment.insert(childVariable, "1");
        child.setProcessEnvironment(environment);
        child.setWorkingDirectory(QDir::currentPath());
        child.start(QCoreApplication::applicationFilePath(), {"--engine", engine.executablePath(), "--model", "fe/cube.fe", "--directory", ".", "--verify-cad-section", out.filePath("scale-2"), "-qwindowgeometry", "1600x960+-4000+-4000"});
        const bool done = child.waitForStarted(10000) && child.waitForFinished(300000);
        if (!done) {
            child.kill();
            child.waitForFinished(5000);
        }
        check(done && child.exitStatus() == QProcess::NormalExit && child.exitCode() == 0, "CAD section at QT_SCALE_FACTOR 2");
    }
    log << "RESULT " << (passed ? "PASS" : "FAIL") << '\n';
    return passed ? 0 : 1;
}
