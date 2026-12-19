// D-259 route --verify-cad-reimport (Task 28): re-import and links.
// The vessel STL is imported into a millimetre design saved in a scratch
// folder and its cylinder converted to a Patch wall linked to the face.
// The file is then rewritten 2 % wider: the watcher's banner reports the
// change, the Re-import review lists the cylinder's radius (60 to 61.2 mm,
// checked) and its outline, and Apply takes them in one Undo step with the
// new hash and cache; Undo brings the banner back. A hand-edited radius is
// shown as kept and left unchecked. Ignore dismisses a further change.
// Unlink makes the wall plain. A renamed file shows the reference as
// missing; Relink points it at the new name. Captures at 100% and, in a
// child process, at QT_SCALE_FACTOR 2. Real window off the desktop; no
// synthesized OS input.
#include "verify_workspacecommon.h"
#include "shell.h"
#include "engine.h"
#include "viewport.h"
#include "verifycapture.h"
#include "cad/cadshell.h"
#include "cad/faceselect.h"
#include "cad/importdialog.h"
#include "cad/meshreaders.h"
#include "cad/refplacement.h"
#include "fluid/designcommandmodel.h"
#include "fluid/geometry.h"
#include "authoring/validation.h"
#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QFrame>
#include <QGuiApplication>
#include <QLabel>
#include <QProcess>
#include <QPushButton>
#include <QTableWidget>
#include <QTemporaryDir>
#include <QTextStream>
#include <QTreeWidget>
#include <QWindow>
#include <QtTest/QTest>

namespace {
const char *childVariable = "EVOLVER_CAD_REIMPORT_CHILD";
// The vessel fixture in millimetres, x and y scaled, as ASCII STL.
bool writeVessel(const QString &path, double widened)
{
    QString format, error;
    auto m = Cad::readMesh(":/cad/vessel-binary.stl", {}, &format, &error);
    QFile file(path);
    if (!m || !file.open(QIODevice::WriteOnly | QIODevice::Text | QIODevice::Truncate))
        return false;
    QTextStream out(&file);
    out << "solid vessel\n";
    for (const auto &t : m->t) {
        out << "facet normal 0 0 0\nouter loop\n";
        for (int k : t) {
            const auto &p = m->v[k];
            out << "vertex " << QString::number(p.x * widened, 'g', 17) << ' ' << QString::number(p.y * widened, 'g', 17) << ' '
                << QString::number(p.z, 'g', 17) << '\n';
        }
        out << "endloop\nendfacet\n";
    }
    out << "endsolid vessel\n";
    return out.status() == QTextStream::Ok;
}
}

int verifyCadReimport(Shell &shell, Engine &engine, const QString &directory)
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
        shell.viewport->fit();
        wait([&] { return !shell.viewport->navigation.animating(); });
        QTest::qWait(150);
        check(Verify::captureWindow(&shell, out, name), "whole-window capture " + name + " at scale " + scale);
    };

    auto start = FluidDesign::empty();
    start.units = Units{};
    start.gravity.enabled = false;
    shell.applyDesignEdit(start, "CAD re-import route fixture");
    shell.designUndo.clear();
    QTemporaryDir scratch;
    const QDir work(scratch.path());
    QString why;
    check(scratch.isValid() && shell.saveDesign(work.filePath("reimport.evfd"), &why), "design saved in a scratch folder: " + why);

    const QString path = work.filePath("vessel.stl");
    check(writeVessel(path, 1), "vessel fixture written");
    bool settled = false;
    auto dialog = Cad::openImportDialog(shell, path);
    if (dialog) {
        dialog->settled = [&] { settled = true; };
        wait([&] { return (settled && dialog->ready()) || !dialog->failure().isEmpty(); });
        QTest::qWait(100);
    }
    auto ok = dialog ? dialog->findChild<QPushButton *>("cadImportOk") : nullptr;
    check(ok && ok->isEnabled(), "vessel reads with its faces");
    if (!ok)
        return 1;
    QTest::mouseClick(ok, Qt::LeftButton);
    check(wait([&] { return shell.design.references.size() == 1; }), "vessel imported");
    if (shell.design.references.size() != 1)
        return 1;
    const auto reference = shell.design.references[0];
    const Cad::RefData *data = Cad::referenceData(shell, reference);
    int cylinder = -1;
    for (const auto &f : data ? data->faces : QVector<Cad::RefFace>{})
        if (f.surface.type == SurfaceType::Cylinder)
            cylinder = f.index;
    check(cylinder >= 0 && reference.source.path == "vessel.stl", "the cylinder is recognised; the source is beside the design: " + reference.source.path);
    if (cylinder < 0)
        return 1;
    // Convert the cylinder into a linked Patch wall.
    {
        CommandContext c;
        c.feature = reference.id;
        c.sourceFaces = Cad::sourceFaces(*data, *Cad::placement(shell.design, reference, nullptr), {cylinder});
        const auto after = applyCommand(shell.design, CommandKind::ConvertFace, {{"target", "Wall (exact surface)"}, {"name", "Shell"}, {"contact_angle", ""}}, c, &why);
        check(after.has_value(), "Convert face: " + why);
        if (!after)
            return 1;
        shell.applyDesignEdit(*after, "Convert face");
    }
    const Id wall = shell.design.features.last().id;
    check(shell.design.features.last().link.reference == reference.id && shell.design.features.last().dims.value("radius").toDouble() > 59.99,
          "the Patch wall links to the face (R 60 mm)");
    check(shell.saveDesign(work.filePath("reimport.evfd"), &why), "design saved");
    QTest::qWait(500);
    auto banner = [&] { return shell.viewport->findChild<QFrame *>("referenceBanner"); };
    check(!banner() || !banner()->isVisible(), "no banner while the file matches");

    // The file changes on disk: 2 % wider.
    check(writeVessel(path, 1.02), "vessel rewritten 2 % wider");
    check(wait([&] { return banner() && banner()->isVisible(); }, 10000), "the watcher shows the banner");
    auto text = banner() ? banner()->findChild<QLabel *>("referenceBannerText") : nullptr;
    check(text && text->text().contains("vessel.stl changed on disk") && text->text().contains("1 linked feature"),
          "banner: " + (text ? text->text() : QString()));
    capture("banner");
    auto openReview = [&] {
        if (auto review = banner() ? banner()->findChild<QPushButton *>("referenceBannerReview") : nullptr)
            review->click();
        QDialog *d = nullptr;
        wait([&] {
            d = shell.findChild<QDialog *>("reimportReview");
            auto table = d ? d->findChild<QTableWidget *>("reimportTable") : nullptr;
            return table && table->rowCount() > 0;
        }, 60000);
        return d;
    };
    auto rowOf = [&](QDialog *d, const QString &key) {
        auto table = d ? d->findChild<QTableWidget *>("reimportTable") : nullptr;
        for (int i = 0; table && i < table->rowCount(); ++i)
            if (table->item(i, 1) && table->item(i, 1)->text().endsWith(" " + key))
                return i;
        return -1;
    };
    auto review = openReview();
    check(review != nullptr, "Review opens the Re-import review with its rows");
    if (!review)
        return 1;
    auto table = review->findChild<QTableWidget *>("reimportTable");
    const int radius = rowOf(review, "radius");
    auto accept = radius >= 0 ? review->findChild<QCheckBox *>(QString("reimportAccept_%1").arg(radius)) : nullptr;
    check(radius >= 0 && accept && accept->isChecked() && table->item(radius, 3)->text().startsWith("61.2"),
          "radius 60 -> " + (radius >= 0 ? table->item(radius, 3)->text() : QString("?")) + " is checked");
    check(rowOf(review, "outline") >= 0, "the outline is listed");
    auto status = review->findChild<QLabel *>("reimportStatus");
    log << "status: " << (status ? status->text() : QString()) << '\n';
    capture("review");
    QTest::qWait(150);
    check(Verify::captureWindow(review, out, "review-dialog"), "Re-import review capture at scale " + scale);
    const int undo = shell.designUndo.index();
    const QString oldSha = shell.design.references[0].source.sha256;
    if (auto apply = review->findChild<QPushButton *>("reimportApply"))
        apply->click();
    QTest::qWait(300);
    const Feature *patch = shell.design.feature(wall);
    check(shell.designUndo.index() == undo + 1 && patch && std::fabs(patch->dims.value("radius").toDouble() - 61.2) < 1e-3
              && shell.design.references[0].source.sha256 != oldSha && shell.design.references[0].cache.contains("-"),
          "Apply takes the radius, the new hash and a new cache in one Undo step");
    check(wait([&] { return !banner()->isVisible(); }, 2000), "the banner closes");
    capture("applied");
    shell.designUndo.undo();
    check(wait([&] { return banner()->isVisible(); }, 5000), "Undo restores the old hash and the banner returns");
    shell.designUndo.redo();
    check(wait([&] { return !banner()->isVisible(); }, 5000), "Redo clears it");

    // A radius edited by hand is kept, also when the edit lands while the review is open (U3 step 3).
    check(writeVessel(path, 1.04), "vessel rewritten 4 % wider");
    check(wait([&] { return banner()->isVisible(); }, 10000), "the banner returns for the next change");
    review = openReview();
    {
        const int row = rowOf(review, "radius");
        auto box = row >= 0 ? review->findChild<QCheckBox *>(QString("reimportAccept_%1").arg(row)) : nullptr;
        check(box && box->isChecked(), "the next review offers the radius checked");
        auto edited = shell.design;
        for (auto &f : edited.features)
            if (f.id == wall)
                f.dims["radius"] = "62";
        shell.applyDesignEdit(edited, "Edit radius");
        const int handEdit = shell.designUndo.index();
        if (auto apply = review->findChild<QPushButton *>("reimportApply"))
            apply->click();
        QTest::qWait(300);
        auto reviewStatus = review->findChild<QLabel *>("reimportStatus");
        log << "stale apply: undo " << shell.designUndo.index() << " vs " << handEdit << ", radius "
            << shell.design.feature(wall)->dims.value("radius") << ", status " << (reviewStatus ? reviewStatus->text() : QString()) << '\n';
        check(shell.designUndo.index() == handEdit && shell.design.feature(wall)->dims.value("radius") == "62"
                  && shell.findChild<QDialog *>("reimportReview") == review,
              "Apply after a design edit changes nothing and keeps the review open (radius "
                  + shell.design.feature(wall)->dims.value("radius") + ")");
        check(reviewStatus && reviewStatus->text().contains("design changed"), "the review says the design changed: "
                  + (reviewStatus ? reviewStatus->text() : QString()));
    }
    const int edited = rowOf(review, "radius");
    accept = edited >= 0 ? review->findChild<QCheckBox *>(QString("reimportAccept_%1").arg(edited)) : nullptr;
    check(accept && !accept->isChecked() && review->findChild<QTableWidget *>("reimportTable")->item(edited, 2)->text().contains("kept"),
          "a hand-edited radius is shown kept and unchecked");
    if (auto cancel = review ? review->findChild<QPushButton *>("reimportCancel") : nullptr)
        cancel->click();
    QTest::qWait(200);
    if (auto ignore = banner()->findChild<QPushButton *>("referenceBannerIgnore"))
        ignore->click();
    check(!banner()->isVisible() && Cad::changedReferences(shell).isEmpty(), "Ignore dismisses this change");
    shell.designUndo.undo();   // the hand-edited radius
    check(std::fabs(shell.design.feature(wall)->dims.value("radius").toDouble() - 61.2) < 1e-3, "Undo returns the radius to the file's 61.2 mm");

    // Unlink, then undo.
    const auto linked = shell.design.serialize();
    check(Cad::unlinkReferenceFeatures(shell, reference.id) && shell.design.feature(wall)->link.isEmpty(), "Unlink makes the wall plain");
    shell.designUndo.undo();
    check(shell.design.serialize() == linked, "Undo restores the link");

    // A missing file, then Relink.
    const QString moved = work.filePath("vessel-moved.stl");
    check(QFile::rename(path, moved), "source renamed");
    shell.renderDesign();
    QTest::qWait(200);
    auto referenceRow = [&]() -> QTreeWidgetItem * {
        auto tree = shell.findChild<QTreeWidget *>("designTree");
        for (auto item : tree ? tree->findItems("vessel", Qt::MatchStartsWith | Qt::MatchRecursive) : QList<QTreeWidgetItem *>())
            if (item->data(0, Qt::UserRole + 1).toString() == "reference")
                return item;
        return nullptr;
    };
    check(referenceRow() && referenceRow()->text(0).endsWith("(missing)"), "the Browser marks the reference missing");
    QStringList errors;
    evaluate(shell.design, &errors);
    check(errors.isEmpty(), "the linked wall evaluates: " + errors.join("; "));
    capture("missing");
    check(Cad::relinkReference(shell, reference.id, moved, &why) && shell.design.references[0].source.path == "vessel-moved.stl",
          "Relink points at the moved file: " + shell.design.references[0].source.path);
    QTest::qWait(200);
    check(referenceRow() && !referenceRow()->text(0).endsWith("(missing)"), "the reference is found again");

    if (!qEnvironmentVariableIsSet(childVariable)) {
        QProcess child;
        auto environment = QProcessEnvironment::systemEnvironment();
        environment.insert("QT_SCALE_FACTOR", "2");
        environment.insert(childVariable, "1");
        child.setProcessEnvironment(environment);
        child.setWorkingDirectory(QDir::currentPath());
        child.start(QCoreApplication::applicationFilePath(), {"--engine", engine.executablePath(), "--model", "fe/cube.fe", "--directory", ".", "--verify-cad-reimport", out.filePath("scale-2"), "-qwindowgeometry", "1600x960+-4000+-4000"});
        const bool done = child.waitForStarted(10000) && child.waitForFinished(600000);
        if (!done) {
            child.kill();
            child.waitForFinished(5000);
        }
        check(done && child.exitStatus() == QProcess::NormalExit && child.exitCode() == 0, "re-import at QT_SCALE_FACTOR 2");
    }
    log << "RESULT " << (passed ? "PASS" : "FAIL") << '\n';
    return passed ? 0 : 1;
}
