// D-259 route --verify-design-booleans (Task 20): Extrude with an Operation.
// A 60 x 60 x 5 mm plate wall and a R 10 port sketch; the Extrude dialog's
// segmented Operation control shows Target for Join, Cut and Intersect and
// the Hole rim rows for Cut (the bore contact angle only for a bored rim).
// Each operation is committed or refused and undone: New makes a body, Join
// merges a wall into the plate, Cut with a pinned rim holes the plate, a
// crossing Intersect is refused with its reason. With the Cut kept, a liquid
// column standing on the hole is added (zero gravity), Checks shows 0
// issues, and Generate, Preview and Apply run in the real engine with the
// rim written as a circular boundary. The Cut tool shows as a vermillion
// ghost. Captures at 100% and, in a child process, at QT_SCALE_FACTOR 2.
// Real window off the desktop; no synthesized OS input.
#include "verify_workspacecommon.h"
#include "shell.h"
#include "engine.h"
#include "viewport.h"
#include "verifycapture.h"
#include "fluid/designchecks.h"
#include "fluid/generator.h"
#include "fluid/commanddialog.h"
#include "authoring/validation.h"
#include <QRegularExpression>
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
const char *childVariable = "EVOLVER_DESIGN_BOOLEANS_CHILD";
}

int verifyDesignBooleans(Shell &shell, Engine &engine, const QString &directory)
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

    // The plate, a port sketch on XY at z = -10, and gravity off.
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
    Sketch port;
    port.id = Authoring::newAuthorId();
    port.name = "Port sketch";
    port.offset = "-10";
    port.points = {{0, 0, 0}};
    SketchEntity circle;
    circle.id = 0;
    circle.kind = EntityKind::Circle;
    circle.centre = 0;
    circle.radius = 10;
    port.entities = {circle};
    start.sketches = {port};
    start.features = {plate};
    shell.applyDesignEdit(start, "Design booleans route fixture");
    shell.designUndo.clear();
    // Apply writes its datafile beside the design: keep both in a scratch folder.
    QTemporaryDir scratch;
    QString saveWhy;
    check(scratch.isValid() && shell.saveDesign(QDir(scratch.path()).filePath("booleans.evfd"), &saveWhy), "design saved in a scratch folder: " + saveWhy);
    const auto base = shell.design.serialize();

    auto rowsShown = [&] {
        QStringList keys;
        for (const QString key : {"targets", "rim", "bore_angle"})
            if (auto w = shell.findChild<QWidget *>("commandField_" + key); w && w->isVisible())
                keys << key;
        return keys;
    };
    auto dialog = [&] { return shell.commandDialog; };
    auto openExtrude = [&] {
        shell.designSelection = port.id;
        shell.renderDesign();
        const bool opened = shell.runDesignAction("design.create_9");
        QTest::qWait(300);
        return opened && dialog();
    };
    auto operation = [&](const QString &name) {
        auto b = shell.findChild<QPushButton *>("commandOperation_" + name);
        if (!check(b && b->isVisible(), "segment " + name + " shown"))
            return false;
        b->click();
        QTest::qWait(300);
        return true;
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
    auto ok = [&] { return shell.findChild<QPushButton *>("commandDialogOk"); };
    auto reason = [&] {
        for (auto label : dialog() ? dialog()->findChildren<QLabel *>() : QList<QLabel *>())
            if (label->isVisible() && label->text().contains("refused"))
                return label->text();
        return QString();
    };

    // New: a separate body; the Operation is a segmented control of four.
    check(openExtrude(), "DESIGN > CREATE > Extrude opens on the port sketch");
    const auto segments = dialog() ? dialog()->findChildren<QPushButton *>(QRegularExpression("^commandOperation_")) : QList<QPushButton *>();
    check(segments.size() == 4 && shell.findChild<QPushButton *>("commandOperation_New")->isChecked(), "Operation: New, Join, Cut, Intersect; New selected");
    check(rowsShown().isEmpty(), "New shows no Target or rim rows: " + rowsShown().join(","));
    type("commandField_distance", "30");
    capture("extrude-new");
    if (ok() && ok()->isEnabled())
        ok()->click();
    QTest::qWait(400);
    check(shell.design.features.size() == 2 && shell.design.features.last().operation == "new", "New adds a body");
    shell.designUndo.undo();
    QTest::qWait(200);
    check(shell.design.serialize() == base, "Undo removes it");

    // Join: a Wall cylinder merged into the plate.
    check(openExtrude(), "Extrude reopens");
    operation("Join");
    check(rowsShown() == QStringList{"targets"}, "Join shows Target only: " + rowsShown().join(","));
    choose("commandField_role", "Wall");
    type("commandField_distance", "30");
    if (ok() && ok()->isEnabled())
        ok()->click();
    QTest::qWait(400);
    QStringList errors;
    auto solids = evaluate(shell.design, &errors);
    check(shell.design.features.size() == 2 && shell.design.features.last().operation == "join" && solids.size() == 1
              && solids[0].joined.contains(shell.design.features.last().id),
          "Join merges the wall into the plate: " + errors.join("; "));
    shell.designUndo.undo();
    QTest::qWait(200);
    check(shell.design.serialize() == base, "Undo removes the join");

    // Intersect of crossing bodies is refused with its reason.
    check(openExtrude(), "Extrude reopens");
    operation("Intersect");
    type("commandField_distance", "30");
    QTest::qWait(300);
    const QString refused = reason();
    log << "Intersect: " << refused << '\n';
    check(ok() && !ok()->isEnabled() && refused.contains("Intersect refused"), "a crossing Intersect is refused with its reason");
    if (dialog())
        dialog()->reject();
    QTest::qWait(200);
    check(shell.design.serialize() == base, "the refused Intersect changes nothing");

    // Cut with a pinned rim.
    check(openExtrude(), "Extrude reopens");
    operation("Cut");
    check(rowsShown() == QStringList({"targets", "rim"}), "Cut shows Target and Hole rim: " + rowsShown().join(","));
    choose("commandField_rim", "Bore as wall");
    check(rowsShown().contains("bore_angle"), "a bored rim shows its contact angle");
    choose("commandField_rim", "Pinned edge");
    check(!rowsShown().contains("bore_angle"), "a pinned rim hides it");
    type("commandField_distance", "30");
    capture("extrude-cut-dialog");
    const int undoBefore = shell.designUndo.index();
    if (ok() && ok()->isEnabled())
        ok()->click();
    QTest::qWait(400);
    solids = evaluate(shell.design, &errors);
    int rims = 0;
    for (const auto &s : solids)
        for (const auto &f : s.faces)
            for (const auto &r : f.rims)
                rims += r.role == "pinned";
    check(shell.designUndo.index() == undoBefore + 1 && shell.design.features.last().operation == "cut" && solids.size() == 1 && rims == 2,
          "Cut with a pinned rim holes the plate's two faces in one Undo step: " + errors.join("; "));
    // The tool is drawn as a translucent vermillion ghost.
    int ghost = 0;
    for (const auto &t : shell.viewport->designScene().triangles)
        ghost += t.feature == shell.design.features.last().id && t.rgba[3] < 0.5f && t.rgba[0] > 0.8f;
    check(ghost > 0, QString("the Cut tool is drawn as a ghost (%1 triangles)").arg(ghost));
    const auto withCut = shell.design.serialize();
    shell.designUndo.undo();
    QTest::qWait(200);
    check(shell.design.serialize() == base, "Undo removes the cut");
    shell.designUndo.redo();
    QTest::qWait(200);
    check(shell.design.serialize() == withCut, "Redo restores it");

    // A liquid column on the hole, then Checks, Generate, Preview and Apply.
    {
        auto after = shell.design;
        Feature liquid;
        liquid.id = Authoring::newAuthorId();
        liquid.name = "Meniscus";
        liquid.kind = FeatureKind::Cylinder;
        liquid.fluid = after.fluids.value(1).id;
        liquid.dims = {{"radius", "10"}, {"height", "8"}};
        liquid.origin.z = "5";
        after.features << liquid;
        shell.applyDesignEdit(after, "Add liquid");
    }
    QStringList issues;
    for (const auto &c : designChecks(shell.design))
        issues << c.code + " " + c.message;
    check(issues.isEmpty(), "Checks: 0 issues " + issues.join("; "));
    capture("pinned-port");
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
    QString datafile;
    if (shell.generatedStudy)
        datafile = QString::fromUtf8(emitDatafile(*shell.generatedStudy));
    check(datafile.contains("cos(p1)"), "the pinned rim is a circular boundary in the datafile");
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
        child.start(QCoreApplication::applicationFilePath(), {"--engine", engine.executablePath(), "--model", "fe/cube.fe", "--directory", ".", "--verify-design-booleans", out.filePath("scale-2"), "-qwindowgeometry", "1600x960+-4000+-4000"});
        const bool done = child.waitForStarted(10000) && child.waitForFinished(600000);
        if (!done) {
            child.kill();
            child.waitForFinished(5000);
        }
        check(done && child.exitStatus() == QProcess::NormalExit && child.exitCode() == 0, "design booleans at QT_SCALE_FACTOR 2");
    }
    log << "RESULT " << (passed ? "PASS" : "FAIL") << '\n';
    return passed ? 0 : 1;
}
