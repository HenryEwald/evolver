// D-259 route --verify-cad-body (Task 23, gate G-CAD3): Convert body. The
// vessel STL is imported, selected and converted through DESIGN > INSERT >
// Convert body into one Revolve wall in one Undo step; Inspect > Deviation
// colours the reference and reports the deviation (at most the 0.05 mm fit
// tolerance) and the cavity volumes. With the CAD import component the STEP
// vessel (0.005 mm display accuracy) is converted the same way and its cavity
// volume must be within 0.1 % of the source. The converted vessel is then
// half filled with Fill tank (FIX-005, zero gravity); Checks shows 0 issues,
// Generate leaves no wall out of the model, and
// Preview, Apply and a solve run in the real engine. Captures at 100% and,
// in a child process, at QT_SCALE_FACTOR 2. Real window off the desktop;
// no synthesized OS input.
#include "verify_workspacecommon.h"
#include "shell.h"
#include "engine.h"
#include "viewport.h"
#include "verifycapture.h"
#include "cad/bodyconvert.h"
#include "cad/cadshell.h"
#include "cad/facespanel.h"
#include "cad/importdialog.h"
#include "cad/importjob.h"
#include "fluid/designchecks.h"
#include "fluid/generator.h"
#include "authoring/validation.h"
#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QDir>
#include <QDoubleSpinBox>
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
const char *childVariable = "EVOLVER_CAD_BODY_CHILD";
}

int verifyCadBody(Shell &shell, Engine &engine, const QString &directory)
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
    auto start = FluidDesign::empty();
    start.units = Units{};
    start.gravity.enabled = false;
    start.mesh.targetLength = "8";   // a 120 mm vessel
    start.features.clear();
    shell.applyDesignEdit(start, "CAD body route fixture");
    shell.designUndo.clear();
    // Apply writes its datafile beside the design: keep both in a scratch folder.
    QTemporaryDir scratch;
    const QDir work(scratch.path());
    QString why;
    check(scratch.isValid() && shell.saveDesign(work.filePath("body.evfd"), &why), "design saved in a scratch folder: " + why);
    auto capture = [&](const QString &name) {
        const double isometric[3] = {1, -1, 1};
        shell.viewport->standardView(isometric);
        QTest::qWait(400);
        shell.viewport->fit();
        wait([&] { return !shell.viewport->navigation.animating(); });
        QTest::qWait(150);
        check(Verify::captureWindow(&shell, out, name), "whole-window capture " + name + " at scale " + scale);
    };
    // Imports one fixture; accuracy (mm) applies to STEP.
    auto import = [&](const QString &fixture, double accuracy) -> Id {
        const QString path = work.filePath(fixture);
        QFile::remove(path);
        QFile::copy(":/cad/" + fixture, path);
        bool settled = false;
        auto dialog = Cad::openImportDialog(shell, path);
        if (!check(dialog != nullptr, fixture + ": Import dialog opens"))
            return {};
        dialog->settled = [&] { settled = true; };
        wait([&] { return (settled && dialog->ready()) || !dialog->failure().isEmpty(); }, 120000);
        if (accuracy > 0) {
            auto box = dialog->findChild<QDoubleSpinBox *>("cadImportAccuracy");
            if (box) {
                box->setValue(accuracy);
                emit box->editingFinished();
                QTest::qWait(200);
                wait([&] { return dialog->ready() || !dialog->failure().isEmpty(); }, 120000);
            }
        }
        QTest::qWait(100);
        auto ok = dialog->findChild<QPushButton *>("cadImportOk");
        if (!check(ok && ok->isEnabled(), fixture + " reads: " + dialog->failure()))
            return {};
        const int before = shell.design.references.size();
        QTest::mouseClick(ok, Qt::LeftButton);
        wait([&] { return shell.design.references.size() == before + 1; });
        return shell.design.references.isEmpty() ? Id() : shell.design.references.last().id;
    };
    // Converts the reference through the dialog; checks one wall in one Undo step.
    auto convert = [&](const Id &reference, const QString &label) {
        shell.designSelection = reference;
        shell.renderDesign();
        QTest::qWait(200);
        const int undo = shell.designUndo.index();
        const int features = shell.design.features.size();
        check(shell.runDesignAction("design.convert"), label + ": DESIGN > INSERT > Convert body opens");
        auto dialog = shell.findChild<QDialog *>("cadConvertBodyDialog");
        auto proposal = dialog ? dialog->findChild<QLabel *>("cadConvertBodyProposal") : nullptr;
        auto ok = dialog ? dialog->findChild<QPushButton *>("cadConvertBodyOk") : nullptr;
        log << label << " proposal: " << (proposal ? proposal->text().replace('\n', " | ") : QString()) << '\n';
        check(proposal && proposal->text().startsWith("Axisymmetric") && ok && ok->isEnabled(), label + ": the proposal is one axisymmetric wall");
        if (label.endsWith(".stl"))
            capture("convert-body-dialog");
        if (ok)
            ok->click();
        QTest::qWait(300);
        const auto *wall = shell.design.features.isEmpty() ? nullptr : &shell.design.features.last();
        check(shell.design.features.size() == features + 1 && wall && wall->kind == FeatureKind::Revolve && wall->role == Role::Wall
                  && wall->link.reference == reference && shell.designUndo.index() == undo + 1 && shell.designUndo.undoText() == "Convert body",
              label + ": one Revolve wall linked to the reference in one Undo step");
    };
    // Deviation through Inspect > Deviation, and the numbers of Cad::deviation.
    auto deviationOf = [&](const Id &reference, const QString &label, double volumeLimit) {
        shell.designSelection = reference;
        shell.renderDesign();
        QTest::qWait(200);
        check(shell.runDesignAction("design.deviation"), label + ": INSPECT > Deviation opens");
        auto dialog = shell.findChild<QDialog *>("cadDeviationDialog");
        auto result = dialog ? dialog->findChild<QLabel *>("cadDeviationResult") : nullptr;
        log << label << " deviation: " << (result ? result->text().replace('\n', " | ") : QString()) << '\n';
        const auto *r = shell.design.reference(reference);
        const auto *data = r ? Cad::referenceData(shell, *r) : nullptr;
        const auto dev = data ? Cad::deviation(shell.design, *r, *data) : Cad::Deviation{};
        const double rel = dev.sourceVolume > 0 ? (dev.convertedVolume - dev.sourceVolume) / dev.sourceVolume : 1;
        check(dev.ok && dev.max <= 5e-5, QString("%1: deviation %2 mm max (limit 0.05)").arg(label).arg(dev.max * 1e3, 0, 'g', 3));
        check(std::fabs(rel) <= volumeLimit, QString("%1: cavity volume relative %2 (limit %3)").arg(label).arg(rel, 0, 'g', 3).arg(volumeLimit));
        int coloured = 0;
        for (const auto &t : shell.viewport->designScene().triangles)
            coloured += t.feature == reference && t.rgba[2] > t.rgba[0];
        check(coloured > 0, label + ": the reference is coloured by deviation");
        return dialog;
    };

    // The STL vessel (72 segments: its own polygon volume is 0.14 % under the part).
    const Id stl = import("vessel-binary.stl", 0);
    check(!stl.isEmpty(), "vessel STL imported");
    if (stl.isEmpty())
        return 1;
    convert(stl, "vessel-binary.stl");
    auto stlDialog = deviationOf(stl, "vessel-binary.stl", 2e-3);
    capture("deviation-stl");
    if (auto clear = stlDialog ? stlDialog->findChild<QPushButton *>("cadDeviationClear") : nullptr)
        clear->click();
    if (stlDialog)
        stlDialog->close();
    Id vesselWall = shell.design.features.isEmpty() ? Id() : shell.design.features.last().id;

    // The STEP vessel replaces it when the CAD import component is present.
    if (!Cad::cadHelperPath().isEmpty()) {
        shell.designUndo.undo();   // the STL wall
        QTest::qWait(200);
        auto hidden = shell.design;
        for (auto &r : hidden.references)
            r.hidden = true;
        shell.applyDesignEdit(hidden, "Hide the STL");
        const Id step = import("vessel.step", 0.005);
        check(!step.isEmpty(), "vessel STEP imported at 0.005 mm");
        if (!step.isEmpty()) {
            convert(step, "vessel.step");
            if (auto d = deviationOf(step, "vessel.step", 1e-3))
                d->close();
            vesselWall = shell.design.features.isEmpty() ? Id() : shell.design.features.last().id;
        }
    } else {
        log << "SKIP vessel.step: evolver-cadimport is not beside evolver-gui\n";
    }

    // FIX-005: the converted vessel filled to half its height through the
    // Fluid setup panel's Fill tank form, zero gravity; the liquid follows
    // the wall's profile and wets the dish, the knuckle and the shell.
    // Checks, Generate (no wall left out), Preview, Apply, solve.
    {
        shell.showDesignPanel("Fluid setup");
        shell.renderDesignPanels();
        auto tanks = shell.findChild<QComboBox *>("designFillTank");
        auto height = shell.findChild<QLineEdit *>("designFillHeight");
        auto fraction = shell.findChild<QCheckBox *>("designFillFraction");
        auto fill = shell.findChild<QPushButton *>("designFillTankButton");
        const int at = tanks ? tanks->findData(vesselWall) : -1;
        check(tanks && height && fraction && fill && at >= 0 && fill->isEnabled(), "Fill tank offers the converted Revolve wall");
        if (at >= 0 && height && fraction && fill) {
            tanks->setCurrentIndex(at);
            height->setText("0.5");
            fraction->setChecked(true);
            const int undo = shell.designUndo.index();
            fill->click();
            QTest::qWait(200);
            const auto &made = shell.design.features.last();
            check(shell.designUndo.index() == undo + 1 && made.kind == FeatureKind::Revolve && made.role == Role::Liquid
                      && made.dims.value("fill_of") == vesselWall,
                  "Fill tank adds one liquid that follows the Revolve wall, in one Undo step");
        }
    }
    QStringList issues;
    for (const auto &c : designChecks(shell.design))
        issues << c.code + " " + c.message;
    check(issues.isEmpty(), "Checks: 0 issues " + issues.join("; "));
    capture("converted-vessel");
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
    {
        QStringList untouched;
        if (shell.generatedStudy)
            for (const auto &w : shell.generatedStudy->warnings)
                if (w.contains("does not touch"))
                    untouched << w;
        check(shell.generatedStudy && untouched.isEmpty() && !shell.generatedStudy->reportWalls.isEmpty(),
              "the fill wets the converted wall (no wall left out of the model) " + untouched.join("; "));
    }
    check(study("designStudy_preview") && wait([&] { return !shell.studyValidation; }, 120000) && shell.studyStatus.startsWith("Preview accepted"),
          "Preview in a disposable engine: " + shell.studyStatus);
    check(study("designStudy_apply") && wait([&] { return !shell.studyValidation; }, 120000)
              && wait([&] { return engine.ready && !engine.busy(); }, 120000) && shell.loadedDesignHash == shell.design.sha256Hex(),
          "Apply loads the generated model: " + shell.studyStatus);
    check(shell.dispatch("g 20", "CAD body route") && wait([&] { return engine.ready && !engine.busy(); }, 120000), "the applied model evolves (g 20)");


    if (!qEnvironmentVariableIsSet(childVariable)) {
        QProcess child;
        auto environment = QProcessEnvironment::systemEnvironment();
        environment.insert("QT_SCALE_FACTOR", "2");
        environment.insert(childVariable, "1");
        child.setProcessEnvironment(environment);
        child.setWorkingDirectory(QDir::currentPath());
        child.start(QCoreApplication::applicationFilePath(), {"--engine", engine.executablePath(), "--model", "fe/cube.fe", "--directory", ".", "--verify-cad-body", out.filePath("scale-2"), "-qwindowgeometry", "1600x960+-4000+-4000"});
        const bool done = child.waitForStarted(10000) && child.waitForFinished(900000);
        if (!done) {
            child.kill();
            child.waitForFinished(5000);
        }
        check(done && child.exitStatus() == QProcess::NormalExit && child.exitCode() == 0, "CAD body at QT_SCALE_FACTOR 2");
    }
    log << "RESULT " << (passed ? "PASS" : "FAIL") << '\n';
    return passed ? 0 : 1;
}
