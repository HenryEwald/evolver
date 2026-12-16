// D-259 route --verify-cad-convert (Task 9, first half): the Faces panel of
// an imported reference. Selecting the reference lists its recognised faces
// and colours the viewport by surface type; faces are selected from the list
// and from the viewport (the product pick path), the helper buttons select
// the expected sets, unselected faces dim, and face selection never touches
// the Undo stack. Captures at 100% and, in a child process, at
// QT_SCALE_FACTOR 2. Real window off the desktop; no synthesized OS input.
#include "verify_workspacecommon.h"
#include "shell.h"
#include "engine.h"
#include "viewport.h"
#include "verifycapture.h"
#include "cad/cadshell.h"
#include "cad/facespanel.h"
#include "cad/importdialog.h"
#include "cad/refcache.h"
#include "fluid/gizmo.h"
#include "fluid/designchecks.h"
#include "authoring/validation.h"
#include "fluid/generator.h"
#include "authoring/generatedauthorids.h"
#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QLineEdit>
#include <cmath>
#include <QDir>
#include <QDockWidget>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QLabel>
#include <QProcess>
#include <QPushButton>
#include <QTemporaryDir>
#include <QTextStream>
#include <QTreeWidget>
#include <QWindow>
#include <QtTest/QTest>

namespace {
const char *childVariable = "EVOLVER_CAD_CONVERT_CHILD";
}

int verifyCadConvert(Shell &shell, Engine &engine, const QString &directory)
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
    // A millimetre design with a zero-gravity liquid plug filling the vessel's
    // shell between z = 40 and 100 mm, so the converted shell wall carries its
    // contact lines when the design is generated and applied.
    auto start = FluidDesign::empty();
    start.units = Units{};
    start.gravity.enabled = false;
    start.study.refinements = 1;
    start.mesh.targetLength = "8";
    {
        Feature drop;
        drop.id = Authoring::newAuthorId();
        drop.name = "Plug";
        drop.kind = FeatureKind::Cylinder;
        drop.role = Role::Liquid;
        drop.fluid = start.fluids[1].id;
        drop.origin.z = "40";
        drop.dims = {{"radius", "60"}, {"height", "60"}};
        start.features = {drop};
    }
    shell.applyDesignEdit(start, "CAD convert route fixture");
    shell.designUndo.clear();

    QTemporaryDir scratch;
    const QDir work(scratch.path());
    QString why;
    check(scratch.isValid() && shell.saveDesign(work.filePath("start.evfd"), &why), "design saved in the scratch folder: " + why);
    auto capture = [&](const QString &name) {
        shell.viewport->fit();
        wait([&] { return !shell.viewport->navigation.animating(); });
        QTest::qWait(150);
        check(Verify::captureWindow(&shell, out, name), "whole-window capture " + name + " at scale " + scale);
    };

    // Import the vessel (lid plane, shell cylinder, knuckle torus, dish sphere).
    const QString path = work.filePath("vessel-binary.stl");
    {
        QFile in(":/cad/vessel-binary.stl"), copy(path);
        check(in.open(QIODevice::ReadOnly) && copy.open(QIODevice::WriteOnly) && copy.write(in.readAll()) > 0, "vessel fixture copied");
    }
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
    check(data && data->faces.size() == 4, "the cache carries four faces");
    if (!data || data->faces.size() != 4)
        return 1;
    auto faceOfType = [&](SurfaceType t) {
        for (const auto &f : data->faces)
            if (f.surface.type == t)
                return f.index;
        return -1;
    };
    const int lid = faceOfType(SurfaceType::Plane), cylinder = faceOfType(SurfaceType::Cylinder),
              knuckle = faceOfType(SurfaceType::Torus), dish = faceOfType(SurfaceType::Sphere);
    const auto designBytes = shell.design.serialize();
    const int undoIndex = shell.designUndo.index();

    // Colours of the reference triangles by face.
    auto colours = [&] {
        QHash<int, QSet<QString>> out;
        for (const auto &t : shell.viewport->designScene().triangles)
            if (t.feature == reference.id && t.face <= Cad::ReferenceFace)
                out[t.face == Cad::ReferenceFace ? -1 : Cad::faceFromCode(t.face)].insert(QColor::fromRgbF(t.rgba[0], t.rgba[1], t.rgba[2]).name());
        return out;
    };
    auto typeColour = [&](int face) { return Cad::faceTypeColour(data->faces[face].surface.type, false).name(); };
    const auto metal = colours();
    check(metal.size() == 4 && metal.value(lid) == QSet<QString>{"#9aa3ad"} && metal.value(dish) == QSet<QString>{"#9aa3ad"},
          "an unselected reference draws in metal with its faces coded");

    // Selecting the reference opens the Faces panel and colours by type.
    shell.designSelection = reference.id;
    shell.renderDesign();
    QTest::qWait(200);
    auto dock = shell.findChild<QDockWidget *>("designFacesDock");
    auto list = shell.findChild<QTreeWidget *>("cadFacesList");
    auto summary = shell.findChild<QLabel *>("cadFacesSummary");
    check(dock && dock->isVisible() && list && summary, "selecting the reference shows the Faces panel");
    if (!dock || !list || !summary)
        return 1;
    QStringList rows;
    for (int i = 0; i < list->topLevelItemCount(); ++i)
        rows << list->topLevelItem(i)->text(0) + " / " + list->topLevelItem(i)->text(1) + " / " + list->topLevelItem(i)->text(2);
    log << "rows: " << rows.join(" | ") << '\n';
    check(rows.size() == 4 && rows.join(' ').contains("Plane 1") && rows.join(' ').contains("Cylinder 1 / R 60 mm")
              && rows.join(' ').contains("Torus 1 / R 48 mm, r 12 mm") && rows.join(' ').contains("Sphere 1 / R 120 mm"),
          "four rows: type, name, fit in mm and residual");
    check(!list->topLevelItem(0)->icon(0).isNull(), "rows carry a type swatch");
    check(summary->text() == "4 faces · 4 fitted · 0 freeform · selection: 0", "summary: " + summary->text());
    auto byType = colours();
    bool typed = true;
    for (int f : {lid, cylinder, knuckle, dish})
        typed &= byType.value(f) == QSet<QString>{typeColour(f)};
    check(typed, "the viewport colours each face by its type (Okabe-Ito)");
    capture("faces-by-type");

    // Select by list.
    auto rowOf = [&](int face) {
        for (int i = 0; i < list->topLevelItemCount(); ++i)
            if (list->topLevelItem(i)->data(0, Qt::UserRole).toInt() == face)
                return list->topLevelItem(i);
        return static_cast<QTreeWidgetItem *>(nullptr);
    };
    list->clearSelection();
    rowOf(cylinder)->setSelected(true);
    QTest::qWait(150);
    check(Cad::selectedFaces(shell) == QSet<int>{cylinder}, "a list click selects the cylinder");
    auto dimmed = colours();
    check(dimmed.value(cylinder) == QSet<QString>{typeColour(cylinder)} && !dimmed.value(lid).contains(typeColour(lid))
              && !dimmed.value(dish).contains(typeColour(dish)) && !dimmed.value(lid).contains("#9aa3ad"),
          "the selected face keeps its colour; the others dim toward the metal");
    check(summary->text().endsWith("selection: 1"), "summary counts the selection");
    capture("faces-selected-list");

    // Select by viewport: the product pick path at the projected centroid of a face triangle.
    auto pickFace = [&](int face, bool toggle) {
        int ofFace = 0, inView = 0;
        QStringList misses;
        const auto clip = shell.viewport->projectionMatrix() * shell.viewport->camera.modelView();
        const QSize size = shell.viewport->size();
        for (const auto &t : shell.viewport->designScene().triangles) {
            if (t.feature != reference.id || t.face != Cad::faceCode(face))
                continue;
            ++ofFace;
            const QVector3D c((t.p[0][0] + t.p[1][0] + t.p[2][0]) / 3, (t.p[0][1] + t.p[1][1] + t.p[2][1]) / 3, (t.p[0][2] + t.p[1][2] + t.p[2][2]) / 3);
            const QVector4D q = clip * QVector4D(c, 1);
            if (q.w() <= 0)
                continue;
            const QPointF pixel((q.x() / q.w() + 1) / 2 * size.width(), (1 - q.y() / q.w()) / 2 * size.height());
            if (!QRectF(QPointF(0, 0), QSizeF(size)).contains(pixel))
                continue;
            const auto pick = pickDesign(shell.viewport->designScene(), clip, size, pixel);
            ++inView;
            if (misses.size() < 3)
                misses << QString("%1 %2 face %3").arg(pick.hit).arg(pick.feature).arg(pick.face);
            if (!pick.hit || pick.feature != reference.id || pick.face != Cad::faceCode(face))
                continue;
            if (toggle)
                Cad::pickReferenceFace(shell, pick, true);
            else
                shell.pickDesignFace(pick);
            return true;
        }
        log << "pick miss face " << Cad::faceCode(face) << " reference " << reference.id << ": " << ofFace << " triangles, " << inView << " in view, size " << size.width() << "x" << size.height() << ", picks " << misses.join("; ") << "\n";
        return false;
    };
    // FIX-069: the vessel stands on its dish, so from the default view every dish triangle sits
    // behind the shell. Pick from below, where the dish and the shell both face the camera.
    const Camera pickedFrom = shell.viewport->camera;
    const double below[3] = {1, 1, -1};
    shell.viewport->standardView(below);
    wait([&] { return !shell.viewport->navigation.animating(); }, 5000);
    QTest::qWait(100);
    check(pickFace(dish, false) && Cad::selectedFaces(shell) == QSet<int>{dish}, "a viewport pick on the dish selects it alone");
    QStringList listed;
    for (auto item : list->selectedItems())
        listed << item->text(0);
    check(listed == QStringList{"Sphere 1"}, "the list follows the viewport: " + listed.join(","));
    check(pickFace(cylinder, true) && Cad::selectedFaces(shell) == QSet<int>{dish, cylinder}, "Ctrl-pick adds the cylinder");
    check(pickFace(cylinder, true) && Cad::selectedFaces(shell) == QSet<int>{dish}, "Ctrl-pick on the cylinder again removes it");
    shell.viewport->navigation.animateTo(pickedFrom.decompose());
    wait([&] { return !shell.viewport->navigation.animating(); }, 5000);
    QTest::qWait(100);

    // Helpers.
    auto press = [&](const char *name) {
        auto b = shell.findChild<QPushButton *>(name);
        if (b)
            b->click();
        QTest::qWait(100);
        return b != nullptr;
    };
    Cad::selectFaces(shell, {cylinder});
    check(press("cadFacesTangent") && Cad::selectedFaces(shell) == QSet<int>{cylinder, knuckle, dish}, "Tangent chain from the cylinder: cylinder, knuckle, dish");
    capture("faces-tangent-chain");
    Cad::selectFaces(shell, {lid});
    check(press("cadFacesCoplanar") && Cad::selectedFaces(shell) == QSet<int>{lid}, "Coplanar of the lid is the lid");
    check(press("cadFacesSameType") && Cad::selectedFaces(shell) == QSet<int>{lid}, "Same type of the only plane is the plane");
    check(press("cadFacesWetted") && Cad::selectedFaces(shell).size() == 4, "Wetted side of a single skin selects every face");
    check(list->selectedItems().size() == 4, "the list shows the helper's selection");

    // Selection is view state.
    check(shell.design.serialize() == designBytes && shell.designUndo.index() == undoIndex, "face selection leaves the design and Undo stack untouched");

    // Fit as... on the shell: the dialog shows the current residual; the refit stays in the cache.
    Cad::selectFaces(shell, {cylinder});
    auto fitButton = shell.findChild<QPushButton *>("cadFacesFit");
    check(fitButton && fitButton->isEnabled(), "Fit as is enabled for one face");
    if (fitButton)
        fitButton->click();
    QTest::qWait(150);
    auto fitDialog = shell.findChild<QDialog *>("cadFitDialog");
    auto fitNote = fitDialog ? fitDialog->findChild<QLabel *>("cadFaceNote") : nullptr;
    check(fitDialog && fitDialog->isVisible() && fitNote && fitNote->text().contains("residual"), "Fit as dialog shows the current residual");
    if (fitDialog) {
        check(fitDialog->grab().save(out.filePath("fit-dialog.png")), "Fit as dialog capture at scale " + scale);
        if (auto surface = fitDialog->findChild<QComboBox *>("cadFaceField_surface"))
            surface->setCurrentText("Cylinder");
        if (auto okFit = fitDialog->findChild<QPushButton *>("cadFaceOk"))
            okFit->click();
        QTest::qWait(200);
    }
    check(!shell.findChild<QDialog *>("cadFitDialog") || !shell.findChild<QDialog *>("cadFitDialog")->isVisible(), "Fit as cylinder succeeds and closes");
    check(Cad::referenceData(shell, reference)->faces[cylinder].surface.type == SurfaceType::Cylinder
              && std::fabs(Cad::referenceData(shell, reference)->faces[cylinder].surface.radius - 0.06) < 1e-6
              && shell.design.serialize() == designBytes && shell.designUndo.index() == undoIndex,
          "the refit is stored on the reference face, not in the design");

    // Convert shell and dish to walls in one Undo step.
    Cad::selectFaces(shell, {cylinder, dish});
    auto convertButton = shell.findChild<QPushButton *>("cadFacesConvert");
    check(convertButton && convertButton->isEnabled(), "Convert is enabled for exact faces");
    if (convertButton)
        convertButton->click();
    QTest::qWait(150);
    auto convertDialog = shell.findChild<QDialog *>("cadConvertDialog");
    check(convertDialog && convertDialog->isVisible(), "Convert dialog opens");
    if (!convertDialog)
        return 1;
    check(convertDialog->grab().save(out.filePath("convert-dialog.png")), "Convert dialog capture at scale " + scale);
    auto target = convertDialog->findChild<QComboBox *>("cadFaceField_target");
    check(target && target->count() == 6 && target->currentText() == "Wall (exact surface)", "six targets, Wall first");
    if (auto name = convertDialog->findChild<QLineEdit *>("cadFaceField_name"))
        name->setText("Vessel");
    if (auto angle = convertDialog->findChild<QLineEdit *>("cadFaceField_contact_angle"))
        angle->setText("60");
    const int beforeConvert = shell.designUndo.index();
    const auto withReference = shell.design.serialize();
    if (auto okConvert = convertDialog->findChild<QPushButton *>("cadFaceOk"))
        okConvert->click();
    QTest::qWait(300);
    QStringList walls;
    for (const auto &f : shell.design.features)
        if (f.kind == FeatureKind::Patch && f.role == Role::Wall && f.link.reference == reference.id)
            walls << f.name + ":" + f.dims.value("surface");
    check(walls == QStringList{"Vessel:cylinder", "Vessel_1:sphere"} && shell.designUndo.index() == beforeConvert + 1
              && shell.designUndo.undoText() == "Convert 2 faces",
          "shell and dish become two linked Patch walls in one Undo step: " + walls.join(","));
    // The fitted radius carries the mesh's round-off (about 1e-6 mm), so the
    // plug takes the converted wall's own radius, as a user would.
    {
        auto after = shell.design;
        QString radius;
        for (const auto &f : after.features)
            if (f.name == "Vessel")
                radius = f.dims.value("radius");
        for (auto &f : after.features)
            if (f.name == "Plug")
                f.dims["radius"] = radius;
        shell.applyDesignEdit(after, "Plug radius from the wall");
        log << "wall radius " << radius << '\n';
        QFile json(out.filePath("converted-design.json"));
        if (json.open(QIODevice::WriteOnly))
            json.write(after.serialize());
    }
    const auto checks = designChecks(shell.design);
    QStringList issues;
    for (const auto &c : checks)
        issues << c.code + " " + c.message;
    check(issues.isEmpty(), "Checks: 0 issues " + issues.join("; "));
    capture("converted-walls");

    // Generate and Apply in the real engine.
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
    {
        QFile fe(out.filePath("converted.fe"));
        if (fe.open(QIODevice::WriteOnly))
            fe.write(datafile.toUtf8());
    }
    check(datafile.contains("\nconstraint ") && datafile.contains("Vessel"), "the datafile carries the converted shell wall's constraint and contact energies");
    check(study("designStudy_preview") && wait([&] { return !shell.studyValidation; }, 120000) && shell.studyStatus.startsWith("Preview accepted"),
          "Preview in a disposable engine: " + shell.studyStatus);
    check(study("designStudy_apply") && wait([&] { return !shell.studyValidation; }, 120000)
              && wait([&] { return engine.ready && !engine.busy(); }, 120000) && shell.loadedDesignHash == shell.design.sha256Hex(),
          "Apply loads the generated model: " + shell.studyStatus);

    // Undo (the plug edit, then the conversion) restores the design with the reference only.
    shell.designUndo.undo();
    shell.designUndo.undo();
    QTest::qWait(200);
    check(shell.design.serialize() == withReference && shell.design.references.size() == 1, "Undo removes the converted walls and keeps the reference");

    // Deselecting the reference hides the panel and returns to metal.
    shell.designSelection.clear();
    shell.renderDesign();
    QTest::qWait(150);
    const auto after = colours();
    check(!dock->isVisible() && after.value(cylinder) == QSet<QString>{"#9aa3ad"} && Cad::activeReference(shell).isEmpty(),
          "clearing the selection hides the Faces panel and draws metal");

    if (!qEnvironmentVariableIsSet(childVariable)) {
        QProcess child;
        auto environment = QProcessEnvironment::systemEnvironment();
        environment.insert("QT_SCALE_FACTOR", "2");
        environment.insert(childVariable, "1");
        child.setProcessEnvironment(environment);
        child.setWorkingDirectory(QDir::currentPath());
        child.start(QCoreApplication::applicationFilePath(), {"--engine", engine.executablePath(), "--model", "fe/cube.fe", "--directory", ".", "--verify-cad-convert", out.filePath("scale-2"), "-qwindowgeometry", "1600x960+-4000+-4000"});
        const bool done = child.waitForStarted(10000) && child.waitForFinished(300000);
        if (!done) {
            child.kill();
            child.waitForFinished(5000);
        }
        check(done && child.exitStatus() == QProcess::NormalExit && child.exitCode() == 0, "CAD convert at QT_SCALE_FACTOR 2");
    }
    log << "RESULT " << (passed ? "PASS" : "FAIL") << '\n';
    return passed ? 0 : 1;
}
