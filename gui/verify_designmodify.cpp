// D-259 route --verify-design-modify (Tasks 24-27): DESIGN > MODIFY.
// A 60 x 60 x 5 mm plate wall, a 4 mm post wall at x = 20, a R 8 port
// extrusion and a converted plane face (Patch). Each Modify command opens
// from the ribbon action on the selected feature, commits in one Undo step
// and is undone: Combine makes the port a Cut of the plate with a pinned rim;
// Pattern makes four posts about Z, the copies follow an edit of the source
// post, and Mirror reflects it across YZ; Split keeps both halves of the plate,
// each with a cut face; Offset face adds a second Patch 3 mm along the face's
// outward normal; refusals keep the dialog open and change nothing. With the
// plate split to its positive half and a drop on it (zero gravity), Checks
// shows 0 issues, and Generate, Preview and Apply run in the real engine.
// Captures at 100% and, in a child process, at QT_SCALE_FACTOR 2. Real
// window off the desktop; no synthesized OS input.
#include "verify_workspacecommon.h"
#include "shell.h"
#include "engine.h"
#include "viewport.h"
#include "verifycapture.h"
#include "fluid/designchecks.h"
#include "fluid/generator.h"
#include "fluid/commanddialog.h"
#include "authoring/validation.h"
#include <QCheckBox>
#include <QComboBox>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QLabel>
#include <QLineEdit>
#include <QPointer>
#include <QProcess>
#include <QPushButton>
#include <QTemporaryDir>
#include <QTextStream>
#include <QWindow>
#include <QtTest/QTest>

namespace {
const char *childVariable = "EVOLVER_DESIGN_MODIFY_CHILD";
}

int verifyDesignModify(Shell &shell, Engine &engine, const QString &directory)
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
        return ok;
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
    auto capture = [&](const QString &name) {
        const double isometric[3] = {1, -1, 1};
        shell.viewport->standardView(isometric);
        QTest::qWait(400);
        shell.viewport->fit();
        wait([&] { return !shell.viewport->navigation.animating(); });
        QTest::qWait(150);
        check(Verify::captureWindow(&shell, out, name), "whole-window capture " + name + " at scale " + scale);
    };

    auto start = FluidDesign::empty();
    start.units = Units{};
    start.gravity.enabled = false;
    start.mesh.targetLength = "2";
    Feature plate;
    plate.id = Authoring::newAuthorId();
    plate.name = "Plate";
    plate.kind = FeatureKind::Box;
    plate.role = Role::Wall;
    plate.dims = {{"width", "60"}, {"depth", "60"}, {"height", "5"}};
    Feature post = plate;
    post.id = Authoring::newAuthorId();
    post.name = "Post";
    post.dims = {{"width", "4"}, {"depth", "4"}, {"height", "10"}};
    post.origin.x = "20";
    post.origin.z = "5";
    Sketch port;
    port.id = Authoring::newAuthorId();
    port.name = "Port sketch";
    port.offset = "-10";
    port.points = {{0, -15, -15}};
    SketchEntity circle;
    circle.id = 0;
    circle.kind = EntityKind::Circle;
    circle.centre = 0;
    circle.radius = 8;
    port.entities = {circle};
    Feature tool;
    tool.id = Authoring::newAuthorId();
    tool.name = "Port";
    tool.kind = FeatureKind::Extrude;
    tool.role = Role::Wall;
    tool.sketch = port.id;
    tool.distance = "30";
    Feature face;
    face.id = Authoring::newAuthorId();
    face.name = "Shelf";
    face.kind = FeatureKind::Patch;
    face.role = Role::Wall;
    face.dims = {{"surface", "plane"}, {"px", "0"}, {"py", "0"}, {"pz", "20"}, {"ax", "0"}, {"ay", "0"}, {"az", "1"}};
    face.loops = {PatchLoop{{{"-30", "20", "20"}, {"-10", "20", "20"}, {"-10", "30", "20"}, {"-30", "30", "20"}}, {0, 0, 0, 0}}};
    start.sketches = {port};
    start.features = {plate, post, tool, face};
    shell.applyDesignEdit(start, "Design modify route fixture");
    shell.designUndo.clear();
    QTemporaryDir scratch;
    QString saveWhy;
    check(scratch.isValid() && shell.saveDesign(QDir(scratch.path()).filePath("modify.evfd"), &saveWhy), "design saved in a scratch folder: " + saveWhy);
    const auto base = shell.design.serialize();
    QStringList errors;
    check(evaluate(shell.design, &errors).size() == 4 && errors.isEmpty(), "fixture: four bodies " + errors.join("; "));

    auto dialog = [&] { return shell.commandDialog; };
    auto ok = [&] { return shell.findChild<QPushButton *>("commandDialogOk"); };
    auto open = [&](const Id &feature, const QString &action) {
        shell.designSelection = feature;
        shell.renderDesign();
        const bool opened = shell.runDesignAction(action);
        QTest::qWait(300);
        return check(opened && dialog() && dialog()->isVisible(), action + " opens on the selection");
    };
    auto choose = [&](const QString &name, const QString &text) {
        auto box = shell.findChild<QComboBox *>(name);
        const int index = box ? box->findText(text) : -1;
        if (!check(box && index >= 0, "choice " + name + " offers " + text))
            return false;
        box->setCurrentIndex(index);
        emit box->activated(index);
        QTest::qWait(300);
        return true;
    };
    auto segment = [&](const QString &name) {
        auto b = shell.findChild<QPushButton *>("commandOperation_" + name);
        if (!check(b && b->isVisible(), "segment " + name + " shown"))
            return false;
        b->click();
        QTest::qWait(300);
        return true;
    };
    auto type = [&](const QString &name, const QString &text) {
        QPointer<QLineEdit> edit;
        wait([&] { edit = shell.findChild<QLineEdit *>(name); return edit && edit->isVisible(); }, 3000);
        if (!check(edit && edit->isVisible(), "field " + name))
            return false;
        edit->setFocus();
        edit->selectAll();
        QTest::keyClicks(edit, text);
        QTest::qWait(200);
        return true;
    };
    auto shown = [&](const QString &key) {
        auto w = shell.findChild<QWidget *>("commandField_" + key);
        return w && w->isVisible();
    };
    auto commit = [&] {
        const int before = shell.designUndo.index();
        if (ok() && ok()->isEnabled())
            ok()->click();
        QTest::qWait(400);
        return shell.designUndo.index() == before + 1;
    };
    auto undo = [&](const QString &what) {
        shell.designUndo.undo();
        QTest::qWait(200);
        check(shell.design.serialize() == base, "Undo removes " + what);
    };
    auto solids = [&] { errors.clear(); return evaluate(shell.design, &errors); };

    // Combine: the port becomes a Cut of the plate with a pinned rim.
    if (open(tool.id, "design.combine")) {
        segment("Cut");
        check(shown("target") && shown("rim"), "Cut shows Target and Hole rim");
        choose("commandField_rim", "Pinned edge");
        capture("combine-dialog");
        check(commit(), "Combine commits in one Undo step");
        int rims = 0;
        const auto s = solids();
        for (const auto &b : s)
            for (const auto &f : b.faces)
                for (const auto &r : f.rims)
                    rims += r.role == "pinned";
        check(s.size() == 3 && rims == 2, QString("the port holes both plate faces with a pinned rim (%1 rims) ").arg(rims) + errors.join("; "));
        undo("the Combine");
    }
    if (open(tool.id, "design.combine")) {
        segment("Join");
        check(!shown("rim"), "Join hides the Hole rim");
        auto target = shell.findChild<QComboBox *>("commandField_target");
        check(target && target->findText("Port") < 0 && target->findText("Plate") >= 0, "Target offers the other bodies, never the tool itself");
        if (dialog())
            dialog()->reject();
        QTest::qWait(200);
        check(shell.design.serialize() == base, "a cancelled Combine changes nothing");
    }

    // Pattern: four posts about Z; the copies follow the source.
    if (open(post.id, "design.pattern")) {
        choose("commandField_pattern", "Circular");
        check(shown("count") && shown("angle") && !shown("dx") && !shown("offset"), "Circular shows Count and Total angle only");
        type("commandField_count", "4");
        capture("pattern-dialog");
        check(commit(), "Pattern commits in one Undo step");
        check(solids().size() == 7, "four posts: " + errors.join("; "));
        capture("pattern-posts");
        auto taller = shell.design;
        for (auto &f : taller.features)
            if (f.id == post.id)
                f.dims["height"] = "15";
        shell.applyDesignEdit(taller, "Taller post");
        double top = 0;
        for (const auto &b : solids())
            if (b.feature == post.id)
                for (const auto &f : b.faces)
                    for (const auto &l : f.loops)
                        for (const auto &p : l.points)
                            top = std::max(top, p.z);
        check(std::fabs(top - 0.020) < 1e-12, "the copies follow the source's new height");
        shell.designUndo.undo();
        undo("the Pattern");
    }
    if (open(post.id, "design.pattern")) {
        choose("commandField_pattern", "Mirror");
        check(shown("offset") && !shown("count"), "Mirror shows the plane offset");
        choose("commandField_axis", "YZ");
        check(commit(), "Mirror commits");
        bool across = false;
        for (const auto &b : solids())
            if (b.feature == post.id)
                for (const auto &f : b.faces)
                    for (const auto &l : f.loops)
                        for (const auto &p : l.points)
                            across = across || p.x < -0.017;
        check(across, "the mirror image sits at x = -20 mm");
        undo("the Mirror");
    }

    // Split: both halves of the plate, each with a cut face.
    if (open(plate.id, "design.split")) {
        choose("commandField_plane", "YZ");
        choose("commandField_keep", "Both sides");
        check(commit(), "Split commits in one Undo step");
        int cuts = 0, halves = 0;
        for (const auto &b : solids())
            if (b.feature == plate.id) {
                ++halves;
                for (const auto &f : b.faces)
                    cuts += f.splitFace;
            }
        check(halves == 2 && cuts == 2, QString("two halves, two cut faces (%1, %2)").arg(halves).arg(cuts));
        QTest::qWait(200);
        auto modifiers = shell.findChild<QLabel *>("designModifiers");
        bool undefined = false;
        for (auto label : shell.findChildren<QLabel *>())
            undefined = undefined || (label->isVisible() && label->text().contains("undefined name"));
        check(modifiers && modifiers->text().contains("Split at YZ") && !undefined, "Properties shows the split as one line, no expression errors");
        capture("split-both");
        undo("the Split");
    }

    // Offset face: a second Patch 3 mm along the outward normal.
    if (open(face.id, "design.offset_face")) {
        type("commandField_distance", "3");
        check(commit(), "Offset face commits in one Undo step");
        const Feature &o = shell.design.features.last();
        check(o.kind == FeatureKind::Patch && o.id != face.id && std::fabs(std::fabs(o.dims.value("pz").toDouble() - 20) - 3) < 1e-12,
              "the new Patch lies 3 mm from the face: pz " + o.dims.value("pz"));
        undo("the offset face");
    }
    if (open(plate.id, "design.offset_face")) {
        type("commandField_distance", "3");
        check(ok() && !ok()->isEnabled(), "Offset face refuses a body that is not a Patch");
        if (dialog())
            dialog()->reject();
        QTest::qWait(200);
    }

    // The positive half of the plate under a drop: Checks, Generate, Preview, Apply.
    {
        auto after = shell.design;
        after.features.removeIf([&](const Feature &f) { return f.id == tool.id || f.id == face.id || f.id == post.id; });
        auto &p = after.features[0];
        p.dims["split_plane"] = "yz";
        p.dims["split_offset"] = "-20";
        p.dims["split_keep"] = "positive";
        Feature drop;
        drop.id = Authoring::newAuthorId();
        drop.name = "Drop";
        drop.kind = FeatureKind::Cylinder;
        drop.fluid = after.fluids.value(1).id;
        drop.dims = {{"radius", "8"}, {"height", "6"}};
        drop.origin.z = "5";
        after.features << drop;
        shell.applyDesignEdit(after, "Split plate and drop");
    }
    QStringList issues;
    for (const auto &c : designChecks(shell.design))
        issues << c.code + " " + c.message;
    check(issues.isEmpty(), "Checks: 0 issues " + issues.join("; "));
    capture("split-drop");
    shell.showDesignPanel("Study");
    QTest::qWait(150);
    auto study = [&](const char *name) {
        auto b = shell.findChild<QPushButton *>(name);
        if (b && b->isEnabled())
            b->click();
        return b != nullptr;
    };
    check(study("designStudy_generate") && shell.generatedStudy && shell.generatedStudy->errors.isEmpty(),
          "Generate: " + (shell.generatedStudy ? shell.generatedStudy->errors.join("; ") : shell.studyStatus));
    check(study("designStudy_preview") && wait([&] { return !shell.studyValidation; }, 120000) && shell.studyStatus.startsWith("Preview accepted"),
          "Preview in a disposable engine: " + shell.studyStatus);
    check(study("designStudy_apply") && wait([&] { return !shell.studyValidation; }, 120000)
              && wait([&] { return engine.ready && !engine.busy(); }, 120000) && shell.loadedDesignHash == shell.design.sha256Hex(),
          "Apply loads the generated model: " + shell.studyStatus);

    if (!qEnvironmentVariableIsSet(childVariable)) {
        QProcess child;
        auto environment = QProcessEnvironment::systemEnvironment();
        environment.insert("QT_SCALE_FACTOR", "2");
        environment.insert(childVariable, "1");
        child.setProcessEnvironment(environment);
        child.setWorkingDirectory(QDir::currentPath());
        child.start(QCoreApplication::applicationFilePath(), {"--engine", engine.executablePath(), "--model", "fe/cube.fe", "--directory", ".", "--verify-design-modify", out.filePath("scale-2"), "-qwindowgeometry", "1600x960+-4000+-4000"});
        const bool done = child.waitForStarted(10000) && child.waitForFinished(600000);
        if (!done) {
            child.kill();
            child.waitForFinished(5000);
        }
        check(done && child.exitStatus() == QProcess::NormalExit && child.exitCode() == 0, "design modify at QT_SCALE_FACTOR 2");
    }
    log << "RESULT " << (passed ? "PASS" : "FAIL") << '\n';
    return passed ? 0 : 1;
}
