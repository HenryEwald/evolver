#include "shell.h"
#include "engine.h"
#include "ribbon.h"
#include "viewport.h"
#include "verifycapture.h"
#include "authoring/validation.h"
#include "fluid/datafilepanel.h"
#include "fluid/gizmo.h"
#include "fluid/vecmath.h"
#include <QApplication>
#include <QCheckBox>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QProcess>
#include <QPushButton>
#include <QRegularExpression>
#include <QScrollArea>
#include <QTextBlock>
#include <QTextStream>
#include <QTimer>
#include <QToolButton>
#include <QTreeWidget>
#include <QWindow>
#include <QtTest/QTest>
#include <cmath>

int verifyDesignDatafile(Shell &shell, Engine &engine, const QString &directory)
{
    QDir().mkpath(directory);
    QDir out(QFileInfo(directory).absoluteFilePath());
    QFile file(out.filePath("checks.txt"));
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text))
        return 2;
    QTextStream log(&file);
    log.setRealNumberPrecision(17);
    bool passed = true;
    auto check = [&](bool ok, const QString &description) {
        log << (ok ? "PASS " : "FAIL ") << description << '\n';
        log.flush();
        passed &= ok;
    };
    auto read = [](const QString &path) {
        QFile f(path);
        return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
    };
    auto save = [&](const QString &name, const QByteArray &bytes) {
        QFile f(out.filePath(name));
        return f.open(QIODevice::WriteOnly) && f.write(bytes) == bytes.size();
    };
    auto wait = [&](auto predicate, int limit = 30000) {
        QElapsedTimer clock;
        clock.start();
        while (!predicate() && clock.elapsed() < limit)
            QTest::qWait(20);
        return predicate();
    };
    auto settle = [&](Engine &e) {
        const bool ready = wait([&] { return e.ready && !e.busy() && e.inputContext().isEmpty(); });
        QTest::qWait(150);
        return ready && e.ready && !e.busy();
    };
    auto number = [](QJsonValue value) {
        return value.isString() ? value.toString().toDouble() : value.toDouble(NAN);
    };
    check(settle(engine), "real engine ready");
    check(QGuiApplication::platformName() == "windows" && shell.isVisible() && shell.windowHandle()->isExposed() && shell.frameGeometry().right() < 0 && shell.frameGeometry().bottom() < 0, "real window exposed off desktop");
    check(shell.viewport->isValid(), "real graphics context");
    shell.autosaveEnabled = false;
    if (auto autosave = shell.findChild<QCheckBox *>("checkpointAutosaveEnabled"))
        autosave->setChecked(false);
    shell.setDesignMode(true);
    check(shell.showDatafileDock(), "show production Datafile dock");
    auto editor = shell.findChild<QPlainTextEdit *>("designDatafileEditor");
    auto diagnostics = shell.findChild<QListWidget *>("datafileDiagnostics");
    auto status = shell.findChild<QLabel *>("datafileStatus");
    check(editor && diagnostics && status && shell.ribbon, "production editor, diagnostics, status and ribbon exist");
    if (!editor || !diagnostics || !status || !shell.ribbon)
        return 1;
    QString why;
    const auto cube = read("fe/cube.fe");
    for (const QString &name : {QString("cube"), QString("mound"), QString("tankex")}) {
        const QString path = "fe/" + name + ".fe";
        const auto bytes = read(path);
        check(!bytes.isEmpty() && shell.openDesign(path, &why), "open " + name + " in Design: " + why);
        shell.regenerateDatafile(true);
        check(shell.datafilePanel->text() == bytes, "open " + name + " editor equals file bytes");
        const auto imported = Authoring::SourceDocument::importRoot(bytes, path);
        QSet<QString> facets;
        for (const auto &owner : shell.datafileDrawn.triangleOwner)
            facets.insert(owner);
        check(imported.hasValidDocument() && facets.size() == imported.document().facets.size() && shell.viewport->designScene().triangles.size() == shell.datafileDrawn.scene.triangles.size(), "open " + name + " viewport has imported facet count");
        check(shell.saveDesign(out.filePath(name + ".fe"), &why) && read(out.filePath(name + ".fe")) == bytes, "save " + name + " identical bytes: " + why);
        check(Verify::captureWindow(&shell, out, "open-" + name), "capture open-" + name);
    }
    check(shell.openDesign("fe/cube.fe", &why), "reopen cube for editing");
    shell.regenerateDatafile(true);
    const int undoBefore = shell.designUndo.count();
    const auto beforeTriangles = shell.datafileDrawn.scene.triangles;
    auto caret = [&](int position) {
        shell.datafilePanel->finishFilling();
        QTextCursor cursor(editor->document());
        cursor.setPosition(position);
        editor->setTextCursor(cursor);
        editor->ensureCursorVisible();
        QTest::mouseClick(editor->viewport(), Qt::LeftButton, Qt::NoModifier, editor->cursorRect(cursor).center());
        editor->setFocus();
    };
    const int coordinate = editor->toPlainText().indexOf("1  0.0 0.0 0.0") + 3;
    check(coordinate >= 3, "vertex 1 coordinate found");
    caret(coordinate);
    QTest::keyClick(editor, Qt::Key_Delete);
    QTest::keyClicks(editor, "2");
    QTest::qWait(600);
    check(shell.designUndo.count() == undoBefore + 1 && shell.designUndo.index() == undoBefore + 1, "600 ms coordinate burst adds one Undo entry");
    bool moved = false;
    const auto validTriangles = shell.datafileDrawn.scene.triangles;
    for (int i = 0; i < qMin(beforeTriangles.size(), validTriangles.size()); ++i)
        for (int j = 0; j < 3; ++j)
            for (int k = 0; k < 3; ++k)
                moved |= beforeTriangles[i].p[j][k] != validTriangles[i].p[j][k];
    check(moved && diagnostics->count() == 0, "scene vertex moved without diagnostics");
    caret(coordinate);
    QTest::keyClick(editor, Qt::Key_Delete);
    QTest::keyClicks(editor, "@invalid");
    QTest::qWait(600);
    check(diagnostics->count() > 0, "invalid token produces a diagnostic");
    bool retained = validTriangles.size() == shell.datafileDrawn.scene.triangles.size();
    for (int i = 0; retained && i < validTriangles.size(); ++i)
        for (int j = 0; j < 3; ++j)
            for (int k = 0; k < 3; ++k)
                retained &= validTriangles[i].p[j][k] == shell.datafileDrawn.scene.triangles[i].p[j][k];
    check(retained, "invalid token retains last valid geometry");
    QTest::keyClick(editor, Qt::Key_Z, Qt::ControlModifier);
    QTest::qWait(600);
    check(shell.datafilePanel->text() == cube && shell.design.userText == cube, "Undo restores original cube bytes");
    bool restored = beforeTriangles.size() == shell.datafileDrawn.scene.triangles.size();
    for (int i = 0; restored && i < beforeTriangles.size(); ++i)
        for (int j = 0; j < 3; ++j)
            for (int k = 0; k < 3; ++k)
                restored &= beforeTriangles[i].p[j][k] == shell.datafileDrawn.scene.triangles[i].p[j][k];
    log << "Undo geometry restored " << restored << " diagnostic count " << diagnostics->count() << '\n';
    check(restored && diagnostics->count() == 0, "valid Undo replaces retained geometry and clears diagnostics");
    shell.ribbon->setCurrentTab("DESIGN");
    for (const QString &id : {QString("design.create_4"), QString("design.create_0")}) {
        auto button = shell.ribbon->button(id);
        check(button && button->isVisible() && button->isEnabled(), "ribbon control available: " + id);
        if (button)
            QTest::mouseClick(button, Qt::LeftButton);
        if (shell.commandDialog)
            shell.commandDialog->accept();
        check(!shell.commandDialog, "OK clears the active command dialog, so the next pick selects normally: " + id);
    }
    // Gravity requires contact support: use the production Place on face operation.
    QStringList placementProblems;
    const auto solids = Fluid::evaluate(shell.design, &placementProblems);
    Fluid::DesignPick bottom;
    Fluid::DesignPick top;
    for (const auto &solid : solids)
        for (const auto &face : solid.faces) {
            Fluid::DesignPick pick;
            pick.hit = true;
            pick.feature = face.feature;
            pick.face = face.index;
            pick.normal = face.outward;
            if (shell.design.feature(face.feature)->kind == Fluid::FeatureKind::Box && face.outward.z < -0.9)
                bottom = pick;
            if (shell.design.feature(face.feature)->kind == Fluid::FeatureKind::Plate && face.outward.z > 0.9)
                top = pick;
        }
    if (top.hit && bottom.hit) {
        shell.pickDesignFace(top);
        const auto boxDims = shell.design.feature(bottom.feature)->dims;
        for (const QString &key : {QString("width"), QString("depth")}) {
            auto input = shell.findChild<QLineEdit *>("designProperty_dim_" + key);
            if (input && shell.propertiesScroll)
                shell.propertiesScroll->ensureWidgetVisible(input);
            QTest::qWait(20);
            check(input && input->isVisible(), "Plate support property available: " + key);
            if (input) {
                input->setFocus();
                QTest::keyClick(input, Qt::Key_A, Qt::ControlModifier);
                QTest::keyClicks(input, "2*(" + boxDims.value(key) + ")");
                QTest::keyClick(input, Qt::Key_Return);
                QTest::qWait(20);
            }
        }
        const auto plate = shell.design.feature(top.feature);
        check(plate && plate->dims.value("width") == "2*(" + boxDims.value("width") + ")" && plate->dims.value("depth") == "2*(" + boxDims.value("depth") + ")", "Plate support footprint doubles Box dimensions through real property keys");
        shell.pickDesignFace(bottom);
        auto mesh = shell.findChild<QLineEdit *>("designProperty_mesh");
        if (mesh && shell.propertiesScroll)
            shell.propertiesScroll->ensureWidgetVisible(mesh);
        QTest::qWait(20);
        check(mesh && mesh->isVisible(), "Box mesh override property available");
        if (mesh) {
            mesh->setFocus();
            QTest::keyClick(mesh, Qt::Key_A, Qt::ControlModifier);
            QTest::keyClicks(mesh, "(" + boxDims.value("width") + ")/4");
            QTest::keyClick(mesh, Qt::Key_Return);
            QTest::qWait(20);
        }
        check(shell.design.feature(bottom.feature)->meshLength == "(" + boxDims.value("width") + ")/4", "Box mesh override equals width/4 through real property keys");
    }
    auto place = shell.ribbon->button("design.place");
    check(placementProblems.isEmpty() && bottom.hit && top.hit && place && place->isVisible() && place->isEnabled(), "production Place on face control and Box bottom/Plate top exist");
    if (bottom.hit && top.hit && place) {
        QTest::mouseClick(place, Qt::LeftButton);
        shell.pickDesignFace(bottom);
        shell.pickDesignFace(top);
        const bool placing = shell.commandDialog && shell.commandDialog->session().context().faces.size() == 2;
        if (shell.commandDialog)
            shell.commandDialog->accept();
        QTest::qWait(10);
        check(placing && !shell.commandDialog, "production Place on face supports Box on Plate");
    }
    shell.regenerateDatafile(true);
    const auto composed = shell.datafilePanel->text();
    const auto ranges = Fluid::generatedRanges(composed);
    check(shell.design.features.size() == 2 && shell.design.features[0].kind == Fluid::FeatureKind::Plate && shell.design.features[1].kind == Fluid::FeatureKind::Box && shell.design.features[1].role == Fluid::Role::Liquid && !ranges.isEmpty(), "ribbon Plate and Box liquid generate locked blocks");
    if (!ranges.isEmpty()) {
        QString plain = QString::fromUtf8(composed.left(ranges.first().begin));
        plain.replace("\r\n", "\n");
        caret(plain.size() + 2);
        QTest::keyClicks(editor, "x");
        QTest::qWait(600);
        check(shell.datafilePanel->text() == composed && status->text() == "Generated by the design: edit the design, or Unlink design", "key inside generated block is refused with lock message (" + status->text() + (shell.datafilePanel->text() == composed ? "; text kept)" : "; text changed)"));
    }
    check(Fluid::readDesignFile(composed).userText == cube, "generated file keeps original cube user bytes");
    const QString designPath = out.filePath("cube-design.fe");
    check(shell.saveDesign(designPath, &why), "save cube-design.fe: " + why);
    const auto generated = shell.generatedCache.find(shell.design.sha256Hex());
    auto engineFacets = [&](const QString &path, const QString &stem) {
        Engine probe(nullptr);
        probe.options = {"-p1", "-x"};
        probe.launch(engine.executablePath(), path, engine.workingDirectory());
        const bool loaded = settle(probe);
        check(loaded && probe.stateValues.value("model_present").toBool(), "independent engine loads " + stem);
        const int facets = loaded ? int(number(probe.stateValues.value("counts").toObject().value("facets"))) : -1;
        save(stem + "-state.json", QJsonDocument(probe.stateValues).toJson());
        save(stem + "-stdout.txt", probe.stdoutBytes);
        save(stem + "-stderr.txt", probe.stderrBytes);
        probe.stop();
        check(wait([&] { return probe.finished; }), "independent engine stops " + stem);
        return facets;
    };
    const int cubeFacets = engineFacets(QFileInfo("fe/cube.fe").absoluteFilePath(), "cube-baseline");
    int generatedFacets = -1;
    if (generated && generated->errors.isEmpty() && save("generated-only.fe", generated->text))
        generatedFacets = engineFacets(out.filePath("generated-only.fe"), "generated-baseline");
    check(generatedFacets > 0, "generated facets counted independently");
    check(shell.runDesignAction("design.study_apply"), "production Apply action");
    const bool applied = wait([&] { return !shell.studyValidation; }) && settle(engine) && shell.loadedDesignHash == shell.design.sha256Hex();
    check(applied, "Apply validates and loads saved design: " + shell.studyStatus);
    check(engine.stateValues.value("model_present").toBool() && number(engine.stateValues.value("counts").toObject().value("facets")) == cubeFacets + generatedFacets, "engine model_present and cube plus generated facet count");
    check(shell.dispatch("g 5", "Datafile verification") && settle(engine), "GUI engine evolves g 5 through dispatcher");
    const double energy = number(engine.stateValues.value("total_energy"));
    save("gui-state.json", QJsonDocument(engine.stateValues).toJson());
    check(save("cube-design.cmd", "g 5\nprintf \"DATAFILE_ENERGY %.17g\\n\",total_energy\nq\nq\n"), "write fresh CLI replay commands");
    QProcess cli;
    cli.setWorkingDirectory(engine.workingDirectory());
    cli.start(QFileInfo(engine.executablePath()).dir().filePath("evolver.exe"), {"-p1", "-x", "-f", out.filePath("cube-design.cmd"), designPath});
    check(wait([&] { return cli.state() == QProcess::NotRunning; }, 60000) && cli.exitStatus() == QProcess::NormalExit && cli.exitCode() == 0, "fresh CLI replay completes");
    const auto stdoutBytes = cli.readAllStandardOutput();
    save("cli-stdout.txt", stdoutBytes);
    save("cli-stderr.txt", cli.readAllStandardError());
    const auto match = QRegularExpression("DATAFILE_ENERGY ([-+0-9.eE]+)").match(QString::fromUtf8(stdoutBytes));
    const double cliEnergy = match.hasMatch() ? match.captured(1).toDouble() : NAN;
    const double relative = std::fabs(cliEnergy - energy) / qMax(std::fabs(energy), 1e-30);
    log << "GUI energy " << energy << " CLI energy " << cliEnergy << " relative " << relative << " tolerance 1e-12\n";
    check(applied && std::isfinite(relative) && relative <= 1e-12, "CLI and GUI g 5 energies agree to 1e-12 after successful Apply");
    // Reopen the source to make cube facets unobscured by generated features.
    check(shell.openDesign("fe/cube.fe", &why), "open cube for viewport selection");
    shell.regenerateDatafile(true);
    shell.viewport->fit();
    QTest::qWait(150);
    QString pickedOwner;
    QPoint pickedPixel;
    const auto clip = shell.viewport->projectionMatrix() * shell.viewport->camera.modelView();
    const auto scene = shell.viewport->designScene();
    for (const auto &triangle : scene.triangles) {
        double point[3] = {0, 0, 0};
        for (int j = 0; j < 3; ++j)
            for (int k = 0; k < 3; ++k)
                point[k] += triangle.p[j][k] / 3.0;
        QPointF pixel;
        if (!shell.viewport->projectPoint(point, &pixel))
            continue;
        const auto pick = Fluid::pickDesign(scene, clip, shell.viewport->size(), pixel.toPoint());
        const auto owner = shell.datafilePickOwners.value(pick.face);
        if (pick.hit && pick.feature == "datafile" && owner.startsWith("facet ")) {
            pickedOwner = owner;
            pickedPixel = pixel.toPoint();
            break;
        }
    }
    check(!pickedOwner.isEmpty(), "visible cube facet found for real viewport pick");
    if (!pickedOwner.isEmpty()) {
        QTest::mouseClick(shell.viewport, Qt::LeftButton, Qt::NoModifier, pickedPixel);
        QTest::qWait(100);
        const auto lines = shell.datafileDrawn.ownerLines.value(pickedOwner);
        bool highlighted = false;
        for (const auto &selection : editor->extraSelections())
            highlighted |= selection.cursor.blockNumber() == lines.first && selection.format.background().color().alpha() == 45;
        check(shell.datafileOwnerShown == pickedOwner && highlighted, "viewport facet pick highlights its editor line");
    }
    const auto edgeLines = shell.datafileDrawn.ownerLines.value("edge 1", qMakePair(-1, -1));
    check(edgeLines.first >= 0, "edge 1 source line exists");
    if (edgeLines.first >= 0) {
        caret(editor->document()->findBlockByNumber(edgeLines.first).position());
        QTest::qWait(100);
        check(shell.datafileOwnerShown == "edge 1" && shell.viewport->designScene().pinnedLines.size() > shell.datafileBase.pinned, "editor edge caret selects viewport edge");
    }
    check(shell.runDesignAction("design.new"), "design.new action");
    check(shell.saveDesign(out.filePath("untitled.fe"), &why) && QFileInfo(out.filePath("untitled.fe")).size() == 0, "Untitled Save As writes zero-byte file");
    // Unlink the saved composed design, preserving its generated ordinary text.
    check(shell.openDesign(designPath, &why), "reopen composed design for Unlink");
    shell.regenerateDatafile(true);
    // Two texts are compared. The engine-facing bytes are what Save and Apply
    // write. The Datafile editor shows the same lines, but when the user file
    // uses CRLF (a Windows checkout of fe/cube.fe) it shows every line with
    // CRLF, including the generated LF lines, so its bytes differ from the
    // engine-facing bytes only in line endings.
    const auto linked = shell.datafilePanel->text();
    const auto linkedEngine = shell.designFileBytes(nullptr);
    log << "linked engine-facing bytes " << linkedEngine.size() << " editor bytes " << linked.size() << '\n';
    // Independent byte oracle: discard only the known metadata spans.
    struct UnlinkOracle {
        QByteArray expected;
        int delimiterLines = 0;
        int metadataBlocks = 0;
        bool inMetadata = false;
    };
    auto unlinkOracle = [](const QByteArray &text) {
        UnlinkOracle result;
        int offset = 0;
        while (offset < text.size()) {
            const int newline = text.indexOf('\n', offset);
            const int end = newline < 0 ? int(text.size()) : newline + 1;
            const auto bytes = text.mid(offset, end - offset);
            auto line = bytes;
            if (line.endsWith('\n'))
                line.chop(1);
            if (line.endsWith('\r'))
                line.chop(1);
            offset = end;
            if (result.inMetadata) {
                if (line == "*/") {
                    result.inMetadata = false;
                    ++result.metadataBlocks;
                }
                continue;
            }
            if (line == "/* evolver-design 1") {
                result.inMetadata = true;
                continue;
            }
            bool delimiter = false;
            for (const auto &section : {QByteArray("header"), QByteArray("vertices"), QByteArray("edges"), QByteArray("faces"), QByteArray("bodies"), QByteArray("read")})
                delimiter |= line == "// >>> design " + section || line == "// <<< design " + section;
            if (delimiter) {
                ++result.delimiterLines;
                continue;
            }
            result.expected += bytes;
        }
        return result;
    };
    const UnlinkOracle engineOracle = unlinkOracle(linkedEngine);
    const UnlinkOracle editorOracle = unlinkOracle(linked);
    const bool engineCounts = engineOracle.delimiterLines == 12 && engineOracle.metadataBlocks == 1 && !engineOracle.inMetadata;
    const bool editorCounts = editorOracle.delimiterLines == 12 && editorOracle.metadataBlocks == 1 && !editorOracle.inMetadata;
    check(engineCounts && editorCounts, "independent Unlink oracle removes only twelve delimiter lines and one closed metadata block");
    QByteArray engineLf = engineOracle.expected;
    engineLf.replace("\r\n", "\n");
    QByteArray editorLf = editorOracle.expected;
    editorLf.replace("\r\n", "\n");
    check(engineLf == editorLf, "editor and engine-facing Unlink oracles hold the same lines");
    const QByteArray expectedUnlinked = engineOracle.expected;
    check(save("unlinked-expected.fe", expectedUnlinked) && save("unlinked-editor-expected.fe", editorOracle.expected), "save independently preserved Unlink bytes");
    auto unlinkButton = shell.findChild<QPushButton *>("datafileUnlink");
    check(unlinkButton && unlinkButton->isVisible(), "production Unlink button available");
    bool confirmed = false;
    QTimer confirm;
    QObject::connect(&confirm, &QTimer::timeout, &shell, [&] {
        auto box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
        if (box && box->windowTitle() == "Unlink design") {
            confirmed = true;
            QTest::mouseClick(box->button(QMessageBox::Yes), Qt::LeftButton);
        }
    });
    confirm.start(20);
    if (unlinkButton)
        QTest::mouseClick(unlinkButton, Qt::LeftButton);
    confirm.stop();
    shell.regenerateDatafile(true);
    const auto unlinked = shell.datafilePanel->text();
    const auto decoded = Fluid::readDesignFile(unlinked);
    check(confirmed && !decoded.design && Fluid::generatedRanges(unlinked).isEmpty() && shell.design.features.isEmpty() && shell.design.sketches.isEmpty(), "Unlink removes marker and blocks and empties design");
    const auto unlinkedEngine = shell.designFileBytes(nullptr);
    check(unlinkedEngine == expectedUnlinked && shell.design.userText == expectedUnlinked, "engine-facing Unlink text changes only by removing marker and block lines");
    check(unlinked == editorOracle.expected && decoded.userText == editorOracle.expected, "Datafile editor Unlink text changes only by removing marker and block lines");
    save("unlinked.fe", unlinked);
    save("unlinked-engine.fe", unlinkedEngine);
    // FIX-510: a design whose own text is only a read section, opened after a datafile with geometry.
    for (const QString &name : {QString("corner/corner"), QString("inclined/tilted")}) {
        shell.designUndo.setClean();   // no question about the unlinked design
        check(shell.openDesign("fe/cube.fe", &why) && shell.datafileDrawn.summary.contains("8 vertices"), "cube drawn before " + name);
        QFile practice("gui/tutorials/" + name + ".fe");
        const QString path = out.filePath(QFileInfo(name).fileName() + ".fe");
        check(practice.open(QIODevice::ReadOnly) && save(QFileInfo(path).fileName(), practice.readAll()) && shell.openDesign(path, &why), "open " + name + ": " + why);
        auto cubeShown = [&] {
            const auto tree = shell.findChild<QTreeWidget *>("designTree")->findItems("8 vertices", Qt::MatchExactly | Qt::MatchRecursive);
            return shell.datafileDrawn.summary.contains("8 vertices") || !tree.isEmpty();
        };
        check(!cubeShown(), name + " does not show the cube when it opens");
        QTest::qWait(3000);
        check(!cubeShown(), name + " does not show the cube after its text is generated");
        log << name << " datafile rows: " << shell.datafileDrawn.summary.join(", ") << '\n';
        check(Verify::captureWindow(&shell, out, "practice-" + QFileInfo(path).baseName()), "capture " + name);
    }
    save("engine-stdout.txt", engine.stdoutBytes);
    save("engine-stderr.txt", engine.stderrBytes);
    return passed ? 0 : 1;
}
