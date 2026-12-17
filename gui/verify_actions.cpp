// Phase 11 acceptance run: the shared action registry and its generated forms,
// in the real GUI against the real isolated engine.
//
// Every field kind the gate names is exercised as a real form: a repeat count,
// a numeric/expression value, an enum, a file path and an element selector.
// A disabled capability and an unknown capability are each explained in the
// user's words, and a redefinable single letter is handled truthfully: the
// registry sends the built-in spelling, says so, and offers the bare letter
// only as a deliberate choice that it labels as such.
#include "actions.h"
#include "commandhistory.h"
#include "engine.h"
#include "shell.h"
#include "viewport.h"
#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScreen>
#include <QSpinBox>
#include <QTextStream>
#include <QWindow>
#include <QtTest/QTest>

int verifyActions(Shell &shell, Engine &engine, const QString &directory)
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
        while (!condition() && !engine.failed && timer.elapsed() < 30000) QTest::qWait(20);
        return condition() && !engine.failed;
    };
    auto ready = [&] { return wait([&] { return engine.ready; }); };
    auto type = [&](const QString &text) {
        shell.input->setFocus(); shell.input->setText(text);
        QTest::keyClick(shell.input, Qt::Key_Return);
    };
    auto counts = [&](const char *key) {
        return engine.stateValues.value("counts").toObject()
                     .value(QString::fromLatin1(key)).toString().toULongLong();
    };
    auto value = [&](const char *key) {
        return engine.stateValues.value(QString::fromLatin1(key)).toString();
    };
    auto lastHistory = [&] {
        return shell.historyList && shell.historyList->count()
             ? shell.historyList->item(shell.historyList->count() - 1)->text() : QString();
    };
    auto label = [&](QWidget *parent, const char *name) {
        auto found = parent->findChild<QLabel *>(QString::fromLatin1(name));
        return found ? found->text() : QString();
    };
    auto preview = [&](ActionForm *form) { return label(form, "commandPreview"); };
    auto runButton = [&](ActionForm *form) {
        return form->findChild<QPushButton *>("runButton");
    };

    // ---- 0. a real window, a real GPU context, a real engine ---------------
    check(QGuiApplication::platformName() == "windows" && shell.windowHandle()->isExposed(),
          "real native Windows window exposed");
    check(shell.viewport->isValid() && shell.viewport->context() &&
          shell.viewport->frames > 0 && shell.viewport->failure.isEmpty(),
          "actual OpenGL widget drawing");
    log << "GL renderer " << shell.viewport->renderer
        << " version " << shell.viewport->version << '\n';
    const auto renderer = shell.viewport->renderer.toLower();
    check(!renderer.isEmpty() && !renderer.contains("software") &&
          !renderer.contains("llvmpipe") && !renderer.contains("gdi generic") &&
          !renderer.contains("swiftshader"), "hardware GL context, not a rasterizer");

    // ---- 1. registry integrity and local manual references -----------------
    const auto docRoot = Actions::documentationRoot();
    log << "documentation root: " << QDir::toNativeSeparators(docRoot) << '\n';
    check(!docRoot.isEmpty(), "the local manual directory resolves");
    bool manualsOk = true, idsOk = true, schemaOk = true;
    QStringList coverageIds;
    QFile coverage("gui/commands/coverage.csv");
    if (coverage.open(QIODevice::ReadOnly | QIODevice::Text))
        while (!coverage.atEnd())
            coverageIds << QString::fromUtf8(coverage.readLine()).section(',', 0, 0);
    for (const auto &action : Actions::all()) {
        const auto path = Actions::manualPath(action, docRoot);
        bool anchor = false;
        QFile page(path);
        // The legacy manual marks anchors with name=, gui/user-guide.html with id=.
        if (!path.isEmpty() && page.open(QIODevice::ReadOnly | QIODevice::Text)) {
            const auto text = QString::fromUtf8(page.readAll());
            anchor = text.contains("name=\"" + action.manualAnchor + "\"") ||
                     text.contains("id=\"" + action.manualAnchor + "\"");
        }
        if (path.isEmpty() || !anchor) {
            manualsOk = false;
            log << "  missing manual anchor: " << action.id << ' '
                << action.manualFile << '#' << action.manualAnchor << '\n';
        }
        if (!coverageIds.contains(action.coverageRow.isEmpty()?action.id:action.coverageRow)) {
            idsOk = false;
            log << "  registry id not in coverage.csv: " << action.id << '\n';
        }
        const bool localDesign=action.id.startsWith("design.") || action.id=="automation.preferences" || action.id.startsWith("agent.") || action.id.startsWith("research.") || action.id=="help.connect_agent" || action.id.startsWith("stability.");
        if(action.title.isEmpty()||action.summary.isEmpty()||
           (localDesign?(action.needsModel||!action.capability.isEmpty()||!action.commandTemplate.isEmpty()):action.commandTemplate.isEmpty()))schemaOk=false;
        for (const auto &parameter : action.parameters)
            if (!action.commandTemplate.contains("{" + parameter.id + "}") && parameter.prompt.isEmpty())
                schemaOk = false;
    }
    check(manualsOk, "every registry action links a manual page and anchor that exist");
    check(idsOk, "every registry action id is an inventory row in coverage.csv");
    check(schemaOk, "every registry action has a title, a summary and a used schema");
    log << "registry actions: " << Actions::all().size() << '\n';

    // ---- 2. load the cube --------------------------------------------------
    const auto cube = QFileInfo("fe/cube.fe").absoluteFilePath();
    check(shell.openModel(cube), "Open submits the model through the dispatcher");
    check(ready() && wait([&] { return engine.haveState &&
              engine.stateValues.value("model_present").toBool(); }),
          "the cube loads and the engine publishes it");
    check(counts("facets") == 24 && value("total_energy") == "6",
          "the loaded cube's published counts and energy");

    // ---- 3. repeat-count form ----------------------------------------------
    auto goForm = shell.openActionForm("evolve.go");
    check(goForm != nullptr, "the repeat-count action opens a generated form");
    if (!goForm) { log << "RESULT FAIL\n"; return 1; }
    check(preview(goForm) == "Command to send:  go 10",
          "the count form previews the exact command with its default");
    goForm->setValue("count", "5");
    check(preview(goForm) == "Command to send:  go 5",
          "editing the count updates the preview");
    check(goForm->findChild<QSpinBox *>("field_count") &&
          goForm->findChild<QSpinBox *>("field_count")->maximum() == 100000000,
          "the count control carries the schema's range");
    const auto countSpec = Actions::find("evolve.go")->parameters.first();
    check(!Actions::validate(countSpec, "3.5").isEmpty() &&
          !Actions::validate(countSpec, "abc").isEmpty() &&
          !Actions::validate(countSpec, "0").isEmpty() &&
          Actions::validate(countSpec, "5").isEmpty(),
          "count validation rejects a fraction, a word and an out-of-range value");
    log << "count rejection message: " << Actions::validate(countSpec, "3.5") << '\n';
    const auto energyBefore = value("total_energy").toDouble();
    runButton(goForm)->click();
    check(lastHistory().contains("[Form: Run iterations]  go 5"),
          "the form sends the previewed command through the one dispatcher");
    check(ready(), "the form's iterations complete at a boundary");
    log << "energy " << energyBefore << " -> " << value("total_energy") << '\n';
    check(value("total_energy").toDouble() < energyBefore,
          "the published energy fell, so the form really ran the command");

    // ---- 4. numeric / expression form --------------------------------------
    auto scaleForm = shell.openActionForm("evolve.scale");
    check(scaleForm && preview(scaleForm) == "Command to send:  set scale 0.1",
          "the numeric form previews its default");
    scaleForm->setValue("value", "0.02*2");
    check(preview(scaleForm) == "Command to send:  set scale 0.02*2",
          "an expression is accepted as well as a number");
    scaleForm->setValue("value", "0.05; q");
    check(preview(scaleForm).contains("not valid") &&
          label(scaleForm, "commandProblem").contains("semicolon") &&
          runButton(scaleForm) && !runButton(scaleForm)->isEnabled(),
          "text that would become a second command is refused, with the reason");
    log << "expression rejection: " << label(scaleForm, "commandProblem") << '\n';
    scaleForm->setValue("value", "(1+1");
    check(label(scaleForm, "commandProblem").contains("Unbalanced"),
          "an unbalanced bracket is refused");
    scaleForm->setValue("value", "0.0625");
    check(runButton(scaleForm)->isEnabled(), "a valid value re-enables the command");
    runButton(scaleForm)->click();
    check(ready() && value("scale").toDouble() == 0.0625,
          "the engine published the scale the numeric form set");
    log << "published scale: " << value("scale") << '\n';

    // ---- 5. enum form, with a dependent parameter --------------------------
    auto orderForm = shell.openActionForm("model.order");
    check(orderForm && preview(orderForm) == "Command to send:  linear",
          "the enum form previews the engine word it will send");
    check(orderForm->findChild<QComboBox *>("field_order") &&
          orderForm->findChild<QComboBox *>("field_order")->count() == 3,
          "the enum control offers exactly the schema's choices");
    orderForm->setValue("order", "lagrange");
    check(preview(orderForm) == "Command to send:  lagrange 2" &&
          orderForm->findChild<QSpinBox *>("field_lagrange_order") &&
          orderForm->findChild<QSpinBox *>("field_lagrange_order")->isVisible(),
          "choosing lagrange reveals its order and adds it to the command");
    orderForm->setValue("order", "quadratic");
    check(preview(orderForm) == "Command to send:  quadratic" &&
          !orderForm->findChild<QSpinBox *>("field_lagrange_order")->isVisible(),
          "a parameter that does not apply is hidden and left out of the command");
    const auto orderSpec = Actions::find("model.order")->parameters.first();
    check(!Actions::validate(orderSpec, "cubic").isEmpty() &&
          Actions::validate(orderSpec, "cubic").contains("quadratic"),
          "an enum value outside the choices is refused and the choices are named");
    runButton(orderForm)->click();
    check(ready() && value("model_type") == "quadratic",
          "the engine published the model order the enum form chose");
    auto backForm = shell.openActionForm("model.order");
    backForm->setValue("order", "linear");
    runButton(backForm)->click();
    check(ready() && value("model_type") == "linear", "and back to linear");

    // ---- 6. element-selector form ------------------------------------------
    auto listForm = shell.openActionForm("analysis.element_lists");
    check(listForm && preview(listForm) == "Command to send:  list vertices",
          "the selector form previews a whole-element generator");
    listForm->setValue("selector", "edges where length > 0.1");
    check(preview(listForm) == "Command to send:  list edges where length > 0.1",
          "a where clause is carried into the command unchanged");
    const auto selectorSpec = Actions::find("analysis.element_lists")->parameters.first();
    check(!Actions::validate(selectorSpec, "sprockets").isEmpty() &&
          Actions::validate(selectorSpec, "sprockets").contains("element word"),
          "a generator that does not start with an element word is refused");
    log << "selector rejection: " << Actions::validate(selectorSpec, "sprockets") << '\n';
    check(!Actions::validate(selectorSpec, "edges where (length > 1").isEmpty(),
          "an unbalanced where clause is refused");
    check(Actions::validate(selectorSpec, "facet[3]").isEmpty() &&
          Actions::validate(selectorSpec, "bodies").isEmpty(),
          "an indexed element and a plain element word are both accepted");
    listForm->setValue("selector", "edges where id == 1");
    runButton(listForm)->click();
    check(lastHistory().contains("list edges where id == 1"),
          "the selector command reaches History exactly as previewed");
    check(ready(), "the selector command completes at a boundary");

    // ---- 7. file form ------------------------------------------------------
    const auto dumped = QDir(directory).absoluteFilePath("actions-cube.dmp");
    QFile::remove(dumped);
    auto dumpForm = shell.openActionForm("file.dump");
    check(dumpForm != nullptr, "the file action opens a generated form");
    dumpForm->setValue("path", QDir(directory).absoluteFilePath("no-such-folder/x.dmp"));
    check(label(dumpForm, "commandProblem").contains("does not exist") &&
          !runButton(dumpForm)->isEnabled(),
          "a path in a folder that is not there is refused, with the reason");
    dumpForm->setValue("path", dumped);
    check(preview(dumpForm) == "Command to send:  dump \"" +
              // QFileInfo upper-cases a Windows drive letter; the route
              // directory keeps the launcher's spelling (often "c:").
              QDir::fromNativeSeparators(QFileInfo(dumped).absoluteFilePath()) + "\"",
          "the file form previews the path as an Evolver string literal");
    log << "file preview: " << preview(dumpForm) << '\n';
    runButton(dumpForm)->click();
    check(ready() && wait([&] { return QFileInfo(dumped).size() > 0; }),
          "the engine wrote the file the form named");
    const auto loadSpec = Actions::find("startup.load")->parameters.first();
    check(!Actions::validate(loadSpec, "fe/definitely-not-here.fe").isEmpty() &&
          Actions::validate(loadSpec, "fe/cube.fe").isEmpty(),
          "an Open path that does not exist is refused before anything is sent");

    // ---- 8. capability filtering: disabled, and unknown ---------------------
    const auto published = shell.publishedValues();
    const auto metis = Actions::find("analysis.metis");
    const auto metisStatus = Actions::availability(*metis, published, true);
    check(metisStatus.state == Actions::Availability::Disabled &&
          metisStatus.explanation.contains("metis_partitioning"),
          "a capability the engine published as false is reported disabled, with the key");
    log << "disabled explanation: " << metisStatus.explanation << '\n';
    auto metisAction = shell.findChild<QAction *>("action_analysis.metis");
    check(metisAction && !metisAction->isEnabled() &&
          metisAction->toolTip() == metisStatus.explanation,
          "its menu item is disabled and its tooltip carries the same explanation");
    const auto before = shell.transcript->toPlainText().size();
    check(!shell.runAction("analysis.metis", {{"parts", "2"}}, "Test"),
          "running it anyway is refused");
    check(shell.transcript->toPlainText().mid(before).contains("metis_partitioning"),
          "and the refusal is explained in the console, not silent");

    // Unknown is a third answer, and never reported as disabled: before the
    // engine has published anything, and for a build whose capability map does
    // not carry the key at all.
    const auto blind = Actions::availability(*metis, QJsonObject(), false);
    check(blind.state == Actions::Availability::Unknown &&
          blind.explanation.contains("unknown") &&
          blind.explanation != metisStatus.explanation,
          "with no published state the answer is unknown, not disabled");
    auto trimmed = published;
    auto capabilities = trimmed.value("capabilities").toObject();
    capabilities.remove("metis_partitioning");
    trimmed.insert("capabilities", capabilities);
    const auto silent = Actions::availability(*metis, trimmed, true);
    check(silent.state == Actions::Availability::Unknown &&
          silent.explanation.contains("does not report the capability"),
          "a build that does not report the key is unknown, and says which key");
    log << "unknown explanation: " << silent.explanation << '\n';
    const auto torus = Actions::find("mesh.torus_duplicate");
    check(Actions::availability(*torus, published, true).state ==
              Actions::Availability::Disabled,
          "a model-dependent capability is disabled for a model without it");

    // ---- 9. redefinable single letters, handled truthfully ------------------
    check(Actions::redefinedLetters(published).isEmpty(),
          "the engine publishes no redefined letters for the freshly loaded cube");
    const auto refine = Actions::find("mesh.refine");
    auto disclosure = Actions::letterDisclosure(*refine, shell.publishedValues(), true);
    check(disclosure.contains("not redefined") && disclosure.contains("'r'"),
          "the refine action says r is not redefined and that it sends 'r'");
    log << "disclosure before: " << disclosure << '\n';

    type("r :::= { print 12345 }");
    check(ready(), "the redefinition command completes");
    check(wait([&] { return Actions::redefinedLetters(shell.publishedValues())
                                .contains("r"); }),
          "the engine publishes r as redefined");
    disclosure = Actions::letterDisclosure(*refine, shell.publishedValues(), true);
    check(disclosure.contains("currently redefined"),
          "the action now says the letter is redefined, rather than claiming built-in r");
    log << "disclosure after: " << disclosure << '\n';
    auto refineMenu = shell.findChild<QAction *>("action_mesh.refine");
    check(refineMenu && refineMenu->toolTip().contains("currently redefined"),
          "the menu item's tooltip says so too");

    const auto facetsBefore = counts("facets");
    shell.findChild<QAction *>("refineAction")->trigger();
    check(lastHistory().contains("[Refine]  'r'"),
          "the Refine control sends the quoted built-in form, not the bare letter");
    check(ready() && counts("facets") == 4 * facetsBefore,
          "it really refined, so the redefinition did not capture the control");
    log << "facets " << facetsBefore << " -> " << counts("facets") << '\n';

    auto refineForm = shell.openActionForm("mesh.refine");
    check(refineForm && preview(refineForm) == "Command to send:  'r'",
          "the refine form previews the built-in spelling by default");
    auto deliberate = refineForm->findChild<QCheckBox *>("useCurrentDefinition");
    check(deliberate != nullptr,
          "the user can still choose to run their own definition of the letter");
    deliberate->setChecked(true);
    check(preview(refineForm) == "Command to send:  r" &&
          label(refineForm, "letterDisclosure").contains("whatever r currently means"),
          "that choice previews the bare letter and says what it will run");
    const auto facetsHeld = counts("facets");
    const auto printed = shell.transcript->toPlainText().size();
    runButton(refineForm)->click();
    check(ready() && counts("facets") == facetsHeld,
          "running the redefinition did not refine");
    // stdout is a separate transcript channel (D-009): the ready boundary can
    // arrive before the drained output, so wait for the text itself.
    check(wait([&] { return shell.transcript->toPlainText().mid(printed).contains("12345"); }),
          "the redefinition's own output arrived instead");

    // A reload clears redefinitions (doc/single.htm), and the published list
    // follows the engine rather than a GUI guess.
    check(shell.openModel(cube) && ready(),
          "reopening the model clears the session's redefinition");
    check(Actions::redefinedLetters(shell.publishedValues()).isEmpty(),
          "the engine publishes an empty redefined-letter list again");

    // ---- 10. action search shares the same registry ------------------------
    shell.openActionSearch();
    auto search = shell.findChild<QDialog *>("actionSearch");
    check(search != nullptr, "the action search opens");
    if (search) {
        auto filter = search->findChild<QLineEdit *>("actionSearchFilter");
        auto results = search->findChild<QListWidget *>("actionSearchResults");
        filter->setText("refine");
        check(results->count() >= 1 && results->item(0)->text().contains("Refine whole mesh") &&
              results->item(0)->text().contains("'r'"),
              "searching by name finds the action and shows the command it sends");
        filter->setText("metis");
        bool unavailableMetis=false;
        for(int i=0;i<results->count();++i)
            unavailableMetis |= results->item(i)->text().contains("Unavailable");
        check(results->count() >= 1 && unavailableMetis,
              "an unavailable action is listed and labelled, not hidden");
        log << "search row: " << results->item(0)->text() << '\n';
        filter->setText("go");
        check(results->count() >= 1,
              "searching by the engine's own spelling finds the action");
        QTest::qWait(200);
        shell.screen()->grabWindow(search->winId()).save(directory + "/02-search.png");
        search->close();
    }
    QTest::qWait(200);
    shell.screen()->grabWindow(shell.winId()).save(directory + "/01-window.png");

    const int beforeMenu=shell.historyRecords.size();
    auto recalc=shell.findChild<QAction *>("action_evolve.recalc");
    if(recalc && recalc->isEnabled()) recalc->trigger();
    const bool menuDone=ready();
    int menus=0,displays=0,forms=0;
    for(const auto &row:shell.historyRecords) {
        if(row.outcome!="ok" || row.boundary!="READY_MAIN" || !row.execution) continue;
        if(row.kind==CommandHistory::Kind::Menu && row.id>=beforeMenu && row.command=="recalc") ++menus;
        if(row.kind==CommandHistory::Kind::Form && row.command=="go 5") ++forms;
        if(row.kind==CommandHistory::Kind::Display && row.hidden && row.command=="autodisplay on" &&
           row.replay==CommandHistory::Replay::Audit) ++displays;
    }
    check(menuDone && menus==1 && forms==1 && displays==1,
          QString("one menu, form and display execution with exact text and boundary (%1/%2/%3)")
          .arg(menus).arg(forms).arg(displays));

    QFile history(directory + "/history.txt");
    if (history.open(QIODevice::WriteOnly | QIODevice::Text)) {
        QTextStream out(&history);
        for (int i = 0; shell.historyList && i < shell.historyList->count(); ++i)
            out << shell.historyList->item(i)->text() << '\n';
    }
    QFile registry(directory + "/registry.txt");
    if (registry.open(QIODevice::WriteOnly | QIODevice::Text)) {
        QTextStream out(&registry);
        for (const auto &action : Actions::all()) {
            QString error;
            out << action.id << '\t' << action.title << '\t'
                << action.menu << '\t' << action.capability << '\t'
                << (action.letter.isEmpty() ? QString("-") : action.letter) << '\t'
                << Actions::preview(action, Actions::defaults(action), &error) << '\t'
                << action.manualFile << '#' << action.manualAnchor << '\n';
        }
    }
    for (const auto &pair : {qMakePair("stdout.txt", engine.stdoutBytes),
                             qMakePair("stderr.txt", engine.stderrBytes)}) {
        QFile file(directory + "/" + pair.first);
        if (file.open(QIODevice::WriteOnly)) file.write(pair.second);
    }
    QFile transcript(directory + "/transcript.txt");
    if (transcript.open(QIODevice::WriteOnly | QIODevice::Text))
        transcript.write(shell.transcript->toPlainText().toUtf8());

    shell.close();
    check(wait([&] { return engine.finished; }), "clean shutdown and child exit");
    log << "RESULT " << (passed ? "PASS" : "FAIL") << '\n';
    return passed ? 0 : 1;
}
