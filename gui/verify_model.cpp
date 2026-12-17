// Phase 15 acceptance run: parameters, bodies, constraints and boundaries, in
// the real GUI window against the real isolated engine.
//
// What this run has to establish:
//   1. every control sends a typed operation, and the panel route and the
//      typed route reach the same surface digit for digit;
//   2. applied and pending are distinguishable, and a field committed at its
//      published value sends nothing at all - no command, no history row, no
//      rounded REAL;
//   3. runtime edits and source declarations are separate: the declaration is
//      shown as the engine's own printer prints it and is read-only here,
//      while what the panel changes is membership, value, target or pressure;
//   4. the engine's documented rules hold and are stated rather than worked
//      around: a prescribed pressure unfixes the volume, a constraint cannot
//      be set on an element that is on a boundary, and a vertex on a
//      parametric boundary is positioned by its boundary parameters;
//   5. fixed vertices really are fixed, volume constraints really converge on
//      their target, and the residual shown is the published volume minus the
//      published target;
//   6. capability enablement is the engine's own published answer: a model
//      with no constraints disables the constraint controls and names the key.
#include "engine.h"
#include "commandhistory.h"
#include "shell.h"
#include "actions.h"
#include "selection.h"
#include "viewport.h"
#include <QApplication>
#include <QDir>
#include <QDockWidget>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QPointer>
#include <QListWidget>
#include <QOpenGLContext>
#include <QPixmap>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QTextStream>
#include <QWindow>
#include <QtTest/QTest>
#include <cmath>

int verifyModel(Shell &shell, Engine &engine, const QString &directory)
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
        QTest::qWait(150);
        wait([&] { return engine.ready && !engine.busy() &&
                          shell.elementQueue.isEmpty() &&
                          !shell.elementQueryInFlight; });
        QTest::qWait(60);
    };
    auto type = [&](const QString &text) {
        shell.input->setFocus(); shell.input->setText(text);
        QTest::keyClick(shell.input, Qt::Key_Return);
    };
    auto label = [&](const char *name) {
        auto found = shell.findChild<QLabel *>(QString::fromLatin1(name));
        return found ? (found->property("keepWhole").toBool()?found->toolTip():found->text()) : QString();
    };
    auto field = [&](const QString &name) {
        return shell.findChild<QLineEdit *>(name);
    };
    auto button = [&](const QString &name) {
        return shell.findChild<QPushButton *>(name);
    };
    // Saved-state checkpoint rows are hidden drawer rows (workflow.cpp
    // appendHistory); the History checks read only the rows a user sees.
    auto historyCount = [&] {
        int count = 0;
        for (int i = 0; shell.historyList && i < shell.historyList->count(); ++i)
            count += !shell.historyList->item(i)->isHidden();
        return count;
    };
    auto lastHistory = [&] {
        for (int i = shell.historyList ? shell.historyList->count() - 1 : -1; i >= 0; --i)
            if (!shell.historyList->item(i)->isHidden()) return shell.historyList->item(i)->text();
        return QString();
    };
    auto lastUserRecord = [&] {
        for (int i = shell.historyRecords.size() - 1; i >= 0; --i)
            if (!shell.historyRecords.at(i).hidden) return shell.historyRecords.at(i);
        return decltype(shell.historyRecords.value(0)){};
    };
    auto transcriptText = [&] { return shell.transcript->toPlainText(); };
    auto value = [&](const char *key) {
        return engine.stateValues.value(QString::fromLatin1(key)).toString();
    };
    auto capability = [&](const char *key) {
        return engine.stateValues.value("capabilities").toObject()
                     .value(QString::fromLatin1(key));
    };
    auto body = [&](int index) {
        const auto bodies = engine.stateValues.value("bodies").toArray();
        return index < bodies.size() ? bodies.at(index).toObject() : QJsonObject();
    };
    auto parameter = [&](const QString &name) {
        for (const auto &item : engine.stateValues.value("parameters").toArray())
            if (item.toObject().value("name").toString() == name) return item.toObject();
        return QJsonObject();
    };
    auto openModel = [&](const QString &relative) {
        const auto path = QFileInfo(relative).absoluteFilePath();
        const bool sent = shell.openModel(path);
        const bool done = sent && ready() && wait([&] { return engine.haveState &&
            engine.stateValues.value("model_present").toBool(); });
        settle();
        return done;
    };
    auto selectNth = [&](int elementType, int index) {
        shell.requestElementPage(elementType, 0);
        if (!wait([&] { return shell.browsePage.value("type").toString() ==
                               elementTypeWord(elementType); })) return QJsonObject();
        settle();
        const auto elements = shell.browsePage.value("elements").toArray();
        if (index >= elements.size()) return QJsonObject();
        const auto entry = elements.at(index).toObject();
        shell.selectElement(elementType, entry.value("id").toString().toULongLong(),
                            -1, "acceptance run");
        wait([&] { return shell.selection.isSet() && !shell.selectionStale &&
                          !shell.selectionEntry.isEmpty(); });
        settle();
        return entry;
    };
    // Refresh the selected element's published properties without assuming a
    // command moved the revision.
    auto refreshSelection = [&] {
        shell.revalidateSelection();
        settle();
        return shell.selectionEntry;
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
    check(shell.modelPanelDock != nullptr, "the Model dock exists in the real window");
    check(wait([&] { return engine.ready || !engine.inputContext().isEmpty(); }),
          "engine reached a boundary or its file-name prompt");

    // ---- 1. the registry contract ------------------------------------------
    // Every phase-15 control is a registry entry that sends one runtime
    // command. None of them writes a declaration: a `constraint ... formula`
    // or `boundary ... parameters` block is datafile source, and no template
    // here contains one.
    const QStringList phase15 = {
        "model.parameter", "model.parameter_text", "model.body_target",
        "model.body_unfix", "model.body_pressure", "model.body_unpressure",
        "model.body_volconst", "model.constraint_set", "model.constraint_unset",
        "model.constraint_global", "model.constraint_unglobal",
        "model.boundary_set", "model.boundary_unset", "model.boundary_parameter",
        "model.fix", "model.unfix"};
    bool registryOk = true, manualsOk = true, coverageOk = true, runtimeOnly = true;
    QStringList coverageIds;
    QFile coverage("gui/commands/coverage.csv");
    if (coverage.open(QIODevice::ReadOnly | QIODevice::Text))
        while (!coverage.atEnd())
            coverageIds << QString::fromUtf8(coverage.readLine()).section(',', 0, 0);
    for (const auto &id : phase15) {
        const auto spec = Actions::find(id);
        if (!spec) { registryOk = false; log << "  missing action " << id << '\n'; continue; }
        if (!coverageIds.contains(id)) {
            coverageOk = false;
            log << "  no inventory row: " << id << '\n';
        }
        const auto templateText = spec->commandTemplate;
        if (templateText.contains("formula") || templateText.contains("parameters ") ||
            templateText.startsWith("constraint ") || templateText.startsWith("boundary ")) {
            runtimeOnly = false;
            log << "  template looks like a declaration: " << id << ' '
                << templateText << '\n';
        }
        const auto path = Actions::manualPath(*spec, Actions::documentationRoot());
        QFile page(path);
        bool anchor = false;
        if (!path.isEmpty() && page.open(QIODevice::ReadOnly | QIODevice::Text))
            anchor = QString::fromUtf8(page.readAll())
                     .contains("name=\"" + spec->manualAnchor + "\"");
        if (!anchor) {
            manualsOk = false;
            log << "  missing manual anchor: " << id << ' ' << spec->manualFile
                << '#' << spec->manualAnchor << '\n';
        }
    }
    check(registryOk, "every phase-15 control is a registry entry");
    check(coverageOk, "every phase-15 action id is an inventory row in coverage.csv");
    check(manualsOk, "every phase-15 action links a manual page and anchor that exist");
    check(runtimeOnly, "no phase-15 template writes a declaration: all are runtime commands");
    QString problem;
    check(Actions::preview(*Actions::find("model.constraint_set"),
            {{"selector", "vertex[3]"}, {"constraint", "1"}}, &problem) ==
          "set vertex[3] constraint 1", "constraint assignment previews the typed command");
    check(Actions::preview(*Actions::find("model.constraint_set"),
            {{"constraint", "1"}}, &problem).isEmpty(),
          "an assignment with no element generator previews nothing and says why");
    log << "scoped refusal reason: " << problem << '\n';
    check(Actions::preview(*Actions::find("model.body_pressure"),
            {{"body", "body[1]"}, {"value", "2"}}, &problem) == "set body[1] pressure 2" &&
          Actions::preview(*Actions::find("model.body_unfix"),
            {{"body", "body[1]"}}, &problem) == "unset body[1] target",
          "body target and pressure are the engine's own set/unset commands");

    // ---- 2. a constrained model with a parameter, a body and a constraint ---
    check(openModel("fe/mound.fe"), "mound.fe loads and publishes a model");
    check(capability("constraints").toBool() && capability("body_volumes").toBool() &&
          capability("parameters").toBool() && !capability("boundaries").toBool(),
          "mound.fe publishes constraints, bodies and parameters, and no boundary");
    log << "mound counts: " << QJsonDocument(engine.stateValues.value("counts").toObject())
                                 .toJson(QJsonDocument::Compact).constData() << '\n';
    const auto constraints = engine.stateValues.value("constraints").toArray();
    check(constraints.size() == 1 &&
          constraints.at(0).toObject().value("number").toString() == "1",
          "the model's one declared constraint is published with its number");
    const auto declaredFormula = constraints.at(0).toObject().value("formula").toString();
    log << "declared constraint formula: " << declaredFormula << '\n';
    check(!declaredFormula.isEmpty(), "the declaration carries its formula as source text");
    check(label("modelConstraintDetail").contains(declaredFormula) &&
          label("modelConstraintDetail").contains("Declared in the datafile"),
          "the panel shows the declaration as a declaration, not as an editable value");
    // The declaration shown is the engine's own printer: `list constraint`
    // prints the same text.
    const int beforeList = transcriptText().size();
    type("list constraint 1");
    check(ready(), "`list constraint 1` runs");
    settle();
    check(transcriptText().mid(beforeList).contains(declaredFormula),
          "the published declaration is exactly what `list constraint` prints");

    // ---- 3. a parameter: applied, pending, and a no-op that sends nothing ---
    check(parameter("angle").value("value").toString() == "90",
          "the parameter list publishes angle at its declared value");
    auto angleField = field("modelParameter_angle");
    check(angleField && angleField->text() == parameter("angle").value("value").toString(),
          "the panel field holds the published value exactly");
    check(label("modelParameterState_angle") == "applied",
          "an unedited field is shown as applied, not as pending");
    const int historyBeforeNoop = historyCount();
    const int transcriptBeforeNoop = transcriptText().size();
    angleField->setFocus();
    QTest::keyClick(angleField, Qt::Key_Return);
    settle();
    check(historyCount() == historyBeforeNoop,
          "committing the published value sends no command at all");
    check(transcriptText().mid(transcriptBeforeNoop).contains("No change"),
          "and says so rather than silently doing nothing");
    // A real edit. The panel marks it pending until the engine publishes it.
    angleField = field("modelParameter_angle");
    angleField->setText("60");
    button("modelParameterApply_angle")->click();
    check(ready(), "the parameter edit reaches the engine");
    settle();
    check(lastHistory().contains("angle := 60"),
          "History records the typed command the panel sent");
    check(parameter("angle").value("value").toString() == "60",
          "the engine publishes the new parameter value");
    check(label("modelParameterState_angle") == "applied",
          "once published, the edit is applied rather than still pending");
    {
        // A value being typed survives the rebuild a published snapshot makes.
        QPointer<QLineEdit> typing = field("modelParameter_angle");
        if (typing) { typing->setFocus(); typing->selectAll(); QTest::keyClicks(typing, "45"); }
        const int records = historyCount();
        check(typing && typing->isModified() && shell.dispatch("print 2+2", "Review") && ready(),
              "an unrelated command runs while a parameter value is being typed");
        settle();
        auto rebuilt = field("modelParameter_angle");
        check(rebuilt && !typing && rebuilt->text() == "45" && rebuilt->hasFocus() &&
              historyCount() == records + 1 && parameter("angle").value("value").toString() == "60",
              "the rebuilt parameter field keeps the typed 45 and focus, and sends nothing");
        if (rebuilt) { rebuilt->setText("60"); rebuilt->setModified(false); }
    }
    // The same edit typed by hand reaches the same published value.
    type("angle := 90");
    check(ready(), "the typed spelling of the same edit runs");
    settle();
    check(parameter("angle").value("value").toString() == "90",
          "panel route and typed route move the same parameter");

    // ---- 4. body target volume, residual, and convergence ------------------
    check(body(0).value("fixed_volume").toBool(),
          "mound.fe declares a fixed volume for its body");
    const auto publishedTarget = body(0).value("target_volume").toString();
    auto targetField = field("modelBodyTarget_1");
    check(targetField && targetField->text() == publishedTarget,
          "the target field holds the published target exactly");
    const int historyBeforeTargetNoop = historyCount();
    targetField->setFocus();
    QTest::keyClick(targetField, Qt::Key_Return);
    settle();
    check(historyCount() == historyBeforeTargetNoop,
          "committing the published target sends nothing");
    field("modelBodyTarget_1")->setText("2");
    button("modelBodyTarget_1Apply")->click();
    check(ready(), "the target volume edit reaches the engine");
    settle();
    check(lastHistory().contains("set body[1] target 2"),
          "the panel sent the engine's own set command");
    check(body(0).value("target_volume").toString() == "2",
          "the engine publishes the new target");
    const double volumeBefore = body(0).value("volume").toString().toDouble();
    check(label("modelBodyResidual_1").startsWith(
              QString::number(volumeBefore - 2.0, 'g', 17)),
          "the residual shown is the published volume minus the published target");
    log << "residual before iterating: " << label("modelBodyResidual_1") << '\n';
    type("g 40");
    check(ready(), "the solver runs with the new volume constraint");
    settle();
    const double volumeAfter = body(0).value("volume").toString().toDouble();
    log << "volume before " << volumeBefore << " after " << volumeAfter << '\n';
    check(std::fabs(volumeAfter - 2.0) < std::fabs(volumeBefore - 2.0) &&
          std::fabs(volumeAfter - 2.0) < 1e-6,
          "the body's volume converges on the new target (|v - 2| < 1e-6)");
    const auto energyPanelRoute = value("total_energy");
    log << "energy by the panel route: " << energyPanelRoute << '\n';
    // The same journey typed by hand must land on the same surface.
    check(openModel("fe/mound.fe"), "mound.fe loads again for the typed route");
    type("set body[1] target 2");
    check(ready(), "the typed target command runs");
    settle();
    type("g 40");
    check(ready(), "the typed route iterates the same number of times");
    settle();
    const auto energyTypedRoute = value("total_energy");
    log << "energy by the typed route: " << energyTypedRoute << '\n';
    check(energyPanelRoute == energyTypedRoute && !energyPanelRoute.isEmpty(),
          "panel route and typed route reach the same surface, digit for digit");

    // ---- 5. the engine's pressure rule, stated not worked around -----------
    check(openModel("fe/mound.fe"), "mound.fe loads again for the pressure rule");
    check(body(0).value("fixed_volume").toBool() &&
          !body(0).value("prescribed_pressure").toBool(),
          "the body starts with a fixed volume and no prescribed pressure");
    check(label("modelBodyRule").contains("unfixes its volume"),
          "the panel states the engine's rule before it is exercised");
    field("modelBodyPressure_1")->setText("1");
    button("modelBodyPressure_1Apply")->click();
    check(ready(), "the pressure edit reaches the engine");
    settle();
    check(body(0).value("prescribed_pressure").toBool() &&
          !body(0).value("fixed_volume").toBool(),
          "setting a pressure unfixed the volume, exactly as the manual says");
    check(label("modelBodyMode_1").contains("free") &&
          label("modelBodyMode_1").contains("pressure prescribed"),
          "the panel reports the new mode from the engine's own published flags");
    check(!field("modelBodyTarget_1")->isEnabled() &&
          label("modelBodyTarget_1State").contains("no fixed volume"),
          "the target field is disabled and names the reason");

    // ---- 6. fixed vertices really are fixed --------------------------------
    check(openModel("fe/mound.fe"), "mound.fe loads again for the fixed-vertex work");
    auto vertex = selectNth(ElementKey::Vertex, 4);   // one of the free top vertices
    check(!vertex.isEmpty() && !vertex.value("fixed").toBool(),
          "a free vertex is selected");
    const auto reference = shell.selection.reference();
    button("modelFix")->click();
    check(ready(), "the fix command reaches the engine");
    settle();
    check(lastHistory().contains("set " + reference + " fixed"),
          "the panel sent `set <element> fixed`");
    auto fixedEntry = refreshSelection();
    check(fixedEntry.value("fixed").toBool(), "the engine publishes the vertex as fixed");
    QStringList before;
    for (const auto &c : fixedEntry.value("coordinates").toArray()) before << c.toString();
    type("g 20");
    check(ready(), "the solver runs with the vertex fixed");
    settle();
    auto movedEntry = refreshSelection();
    QStringList after;
    for (const auto &c : movedEntry.value("coordinates").toArray()) after << c.toString();
    log << "fixed vertex before " << before.join(',') << " after " << after.join(',') << '\n';
    check(!before.isEmpty() && before == after,
          "a fixed vertex did not move at all - the published strings are identical");
    button("modelUnfix")->click();
    check(ready(), "the unfix command reaches the engine");
    settle();
    check(!refreshSelection().value("fixed").toBool(),
          "the engine publishes the vertex as free again");
    type("g 20");
    check(ready(), "the solver runs with the vertex free");
    settle();
    QStringList freed;
    for (const auto &c : refreshSelection().value("coordinates").toArray())
        freed << c.toString();
    check(freed != after, "and now it moves, so the fix was what held it");

    // ---- 7. constraint membership ------------------------------------------
    check(openModel("fe/mound.fe"), "mound.fe loads again for constraint membership");
    auto free = selectNth(ElementKey::Vertex, 4);
    check(!free.isEmpty() && !free.contains("constraints"),
          "the selected vertex is on no constraint");
    auto list = shell.findChild<QListWidget *>("modelConstraintList");
    check(list && list->count() == 1, "the panel lists the one declared constraint");
    list->setCurrentRow(0);
    settle();
    const auto selectedReference = shell.selection.reference();
    check(label("modelConstraintPreview").contains(
              "set " + selectedReference + " constraint 1"),
          "the panel previews the exact command before it is sent");
    button("modelConstraintSet")->click();
    check(ready(), "the constraint assignment reaches the engine");
    settle();
    auto constrained = refreshSelection();
    bool onConstraint = false;
    for (const auto &item : constrained.value("constraints").toArray())
        if (item.toObject().value("number").toString() == "1") onConstraint = true;
    check(onConstraint, "the engine publishes the vertex as on constraint 1");
    // The engine projects a vertex onto a level-set constraint as it is set:
    // mound's constraint 1 is the plane z = 0.
    const auto z = constrained.value("coordinates").toArray().at(2).toString();
    log << "vertex z after the assignment: " << z << '\n';
    check(std::fabs(z.toDouble()) < 1e-12,
          "and projected it onto the constraint (|z| < 1e-12)");
    button("modelConstraintUnset")->click();
    check(ready(), "the constraint removal reaches the engine");
    settle();
    check(!refreshSelection().contains("constraints"),
          "the engine publishes the vertex as on no constraint again");

    // ---- 8. parametric boundaries ------------------------------------------
    check(openModel("fe/cat.fe"), "cat.fe loads and publishes a boundary model");
    check(capability("boundaries").toBool() && !capability("constraints").toBool() &&
          !capability("body_volumes").toBool(),
          "cat.fe publishes boundaries, and no constraint and no body");
    const auto boundaries = engine.stateValues.value("boundaries").toArray();
    check(boundaries.size() == 2, "both declared boundaries are published");
    const auto firstBoundary = boundaries.at(0).toObject();
    check(firstBoundary.value("parameters").toString() == "1",
          "the declaration carries its parameter count");
    QStringList coordinateFormulas;
    for (const auto &item : firstBoundary.value("coordinates").toArray())
        coordinateFormulas << item.toObject().value("formula").toString();
    log << "boundary 1 coordinate functions: " << coordinateFormulas.join(" | ") << '\n';
    check(coordinateFormulas.size() == 3 && coordinateFormulas.at(0).contains("cos") &&
          coordinateFormulas.at(1).contains("sin"),
          "the coordinate functions are published as source text");
    check(label("modelBoundaryDetail").contains(coordinateFormulas.at(0)),
          "the panel shows the boundary declaration as a declaration");
    // The body group has nothing to offer here, and says so instead of
    // showing an empty editor.
    check(label("modelBodiesLabel").contains("no bodies"),
          "a model with no bodies says so where its volume controls would be");
    check(!button("modelConstraintSet")->isEnabled() &&
          button("modelConstraintSet")->toolTip().contains("constraints"),
          "the constraint controls are disabled and name the capability key");

    auto onBoundary = selectNth(ElementKey::Vertex, 0);
    check(!onBoundary.isEmpty() && onBoundary.contains("boundary_parameters"),
          "a vertex on a parametric boundary publishes its boundary parameters");
    const auto parameters = onBoundary.value("boundary_parameters").toArray();
    check(parameters.size() == 1, "one parameter, as the boundary declares");
    auto p1 = field("modelBoundaryParameter_p1");
    check(p1 && p1->text() == parameters.at(0).toString(),
          "the panel field holds the published parameter exactly");
    const int historyBeforeParameterNoop = historyCount();
    p1->setFocus();
    QTest::keyClick(p1, Qt::Key_Return);
    settle();
    check(historyCount() == historyBeforeParameterNoop,
          "committing the published boundary parameter sends nothing");
    const auto vertexReference = shell.selection.reference();
    field("modelBoundaryParameter_p1")->setText("0.5");
    button("modelBoundaryParameterApply_p1")->click();
    check(ready(), "the boundary parameter edit reaches the engine");
    settle();
    check(lastHistory().contains(vertexReference + ".p1 := 0.5"),
          "the panel sent the engine's own parameter assignment");
    auto moved = refreshSelection();
    check(moved.value("boundary_parameters").toArray().at(0).toString().toDouble() == 0.5,
          "the engine publishes the new boundary parameter");
    // The vertex is positioned by the boundary's own coordinate functions:
    // x1 = RMAX*cos(p1), x2 = RMAX*sin(p1), x3 = ZMAX.
    const double rmax = parameter("RMAX").value("value").toString().toDouble();
    const double zmax = parameter("ZMAX").value("value").toString().toDouble();
    const auto coordinates = moved.value("coordinates").toArray();
    const double x1 = coordinates.at(0).toString().toDouble();
    const double x2 = coordinates.at(1).toString().toDouble();
    const double x3 = coordinates.at(2).toString().toDouble();
    log << "boundary vertex at p1 = 0.5: " << x1 << ' ' << x2 << ' ' << x3 << '\n';
    check(std::fabs(x1 - rmax * std::cos(0.5)) <= 1e-12 * std::fabs(rmax) &&
          std::fabs(x2 - rmax * std::sin(0.5)) <= 1e-12 * std::fabs(rmax) &&
          std::fabs(x3 - zmax) <= 1e-12,
          "the coordinates are the boundary's coordinate functions of the parameter "
          "(tolerance 1e-12 relative)");

    // Two different refusals, and the run keeps them apart.
    //
    // The first is the GUI's own: cat.fe declares no constraint, so the engine
    // publishes the `constraints` capability as false and the panel refuses to
    // send at all. Nothing reaches the engine and nothing is recorded.
    const int beforeRefusal = transcriptText().size();
    const int historyBeforeRefused = historyCount();
    check(!shell.runModelAction("model.constraint_set",
              {{"selector", vertexReference}, {"constraint", "1"}}, "acceptance run"),
          "the panel refuses a constraint assignment the model has no constraint for");
    settle();
    log << "panel refusal: "
        << transcriptText().mid(beforeRefusal).simplified().left(200) << '\n';
    check(transcriptText().mid(beforeRefusal).contains("capability \"constraints\""),
          "and names the published capability key as the reason");
    check(historyCount() == historyBeforeRefused,
          "no command was sent, so History did not grow");
    // The second is the engine's own, on the same command typed by hand: the
    // engine refuses it and the refusal is reported as an error rather than
    // absorbed. (The neighbouring rule - a constraint cannot be set on an
    // element already on a boundary - needs a datafile that declares both, and
    // no shipped sample does; it is recorded as not exercised, not asserted.)
    const int beforeEngineRefusal = transcriptText().size();
    type("set " + vertexReference + " constraint 1");
    ready();
    settle();
    log << "engine refusal: "
        << transcriptText().mid(beforeEngineRefusal).simplified().left(200) << '\n';
    check(transcriptText().mid(beforeEngineRefusal).contains("Illegal constraint number"),
          "the engine's own refusal of an undeclared constraint number is reported");
    check(lastHistory().contains("Failed") && lastUserRecord().outcome=="error",
          "and History records that command as an error, not as a success");
    check(!refreshSelection().contains("constraints"),
          "neither refusal left the element on a constraint");

    // ---- 9. reading published state is not an operation --------------------
    const auto revisionBefore = engine.stateRevision;
    const auto boundariesBefore = engine.stateValues.value("boundaries");
    check(engine.queryState() && ready() &&
          wait([&] { return engine.stateRevision == revisionBefore; }),
          "a safe-boundary query_state is answered without moving the revision");
    settle();
    check(engine.stateValues.value("boundaries") == boundariesBefore &&
          engine.stateRevision == revisionBefore,
          "the declarations repeat exactly: reading them is not an operation");

    // ---- 10. a scoped assignment with nothing selected ---------------------
    shell.clearSelection("the acceptance run cleared it");
    settle();
    const int historyBeforeRefusal = historyCount();
    check(!button("modelBoundarySet")->isEnabled(),
          "a scoped assignment is disabled while nothing is selected");
    check(!shell.runModelAction("model.boundary_set",
              {{"boundary", "1"}}, "acceptance run") ||
          historyCount() == historyBeforeRefusal,
          "and cannot be sent: no command, no history row");
    check(label("modelSelectionLabel").contains("nothing is selected"),
          "the panel says why, rather than widening the command");

    // ---- 11. the session is still usable -----------------------------------
    check(openModel("fe/cube.fe"), "cube.fe loads after all the model work");
    type("g 5");
    check(ready(), "the solver still runs");
    settle();
    check(engine.stateValues.value("constraints").toArray().isEmpty() &&
          !capability("constraints").toBool(),
          "a model with no constraints publishes none and disables the controls");

    log << (passed ? "ALL PASS\n" : "FAILURES\n");
    QFile done(directory + "/done.txt");
    if (done.open(QIODevice::WriteOnly | QIODevice::Text))
        QTextStream(&done) << (passed ? "pass\n" : "fail\n");
    QFile history(directory + "/history.txt");
    if (history.open(QIODevice::WriteOnly | QIODevice::Text)) {
        QTextStream out(&history);
        for (int i = 0; shell.historyList && i < shell.historyList->count(); ++i)
            out << (shell.historyList->item(i)->isHidden() ? "(hidden) " : "")
                << shell.historyList->item(i)->text() << '\n';
    }
    QFile transcriptFile(directory + "/transcript.txt");
    if (transcriptFile.open(QIODevice::WriteOnly | QIODevice::Text))
        QTextStream(&transcriptFile) << transcriptText();
    shell.grab().save(directory + "/01-model.png");
    return passed ? 0 : 1;
}
