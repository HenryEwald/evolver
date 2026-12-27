// Phase 16 acceptance: real Qt window, real isolated engine, named quantities,
// Hessian operations, diagnostics, and accurate optional capability states.
#include "actions.h"
#include "engine.h"
#include "shell.h"
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonObject>
#include <QListWidget>
#include <QLabel>
#include <QLineEdit>
#include <QOpenGLContext>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QRegularExpression>
#include <QTextStream>
#include <QWindow>
#include <QtTest/QTest>

int verifyAnalysis(Shell &shell,Engine &engine,const QString &directory)
{
    QDir().mkpath(directory);
    QFile checks(directory+"/checks.txt");
    if(!checks.open(QIODevice::WriteOnly|QIODevice::Text)) return 2;
    QTextStream log(&checks); bool passed=true;
    auto check=[&](bool ok,const QString &name) {
        log << (ok?"PASS ":"FAIL ") << name << '\n'; log.flush(); passed &= ok;
    };
    auto wait=[&](auto condition) {
        QElapsedTimer timer; timer.start();
        while(!condition() && !engine.failed && timer.elapsed()<120000) QTest::qWait(20);
        return condition() && !engine.failed;
    };
    auto ready=[&] { return wait([&] { return engine.ready && !engine.busy(); }); };
    auto settle=[&] { QTest::qWait(150); ready(); QTest::qWait(50); };
    auto open=[&](const QString &path) {
        const auto generation=engine.stateGeneration;
        return shell.openModel(QFileInfo(path).absoluteFilePath()) && ready() &&
            wait([&] { return engine.haveState && engine.stateGeneration>generation &&
                engine.stateValues.value("model_present").toBool(); });
    };
    auto typed=[&](const QString &command) {
        shell.input->setText(command); QTest::keyClick(shell.input,Qt::Key_Return); return ready();
    };
    auto quantity=[&](const QString &name) {
        for(const auto &item : engine.stateValues.value("quantities").toArray())
            if(item.toObject().value("name").toString()==name) return item.toObject();
        return QJsonObject();
    };

    check(shell.isVisible() && shell.windowHandle()->isExposed(),"real window is exposed");
    check(shell.viewport->isValid() && shell.viewport->context() &&
          shell.viewport->context()->isValid(),"real OpenGL context is active");
    check(open("fe/knotty.fe"),"named-quantity fixture loads"); settle();
    const auto caps=engine.stateValues.value("capabilities").toObject();
    check(caps.value("named_quantities").toBool() && caps.value("method_instances").toBool(),
          "quantity and method-instance capabilities come from the loaded registry");
    check(!quantity("conduct_energy").isEmpty(),"conduct_energy is published by name");
    check(!quantity("conduct_energy").value("methods").toArray().isEmpty(),
          "its attached method instance and registered base method are published");
    const auto firstMethod=quantity("conduct_energy").value("methods").toArray().first().toObject();
    log << "method " << firstMethod.value("name").toString() << " -> "
        << firstMethod.value("method").toString() << '\n';
    check(!firstMethod.value("method").toString().isEmpty() &&
          !firstMethod.value("element_type").toString().isEmpty(),
          "method inspection identifies implementation and element type");
    const auto methodName=firstMethod.value("name").toString();
    check(shell.runAnalysisAction("quantity.method_modulus",
          {{"name",methodName},{"value","2"}},"acceptance panel") && ready(),
          "method-instance modulus form runs through the registry"); settle();
    const auto changedMethod=quantity("conduct_energy").value("methods").toArray().first().toObject();
    check(changedMethod.value("modulus").toString()=="2",
          "the method-instance setting is published from the engine");
    check(typed("set "+methodName+" modulus 1"),
          "the same method-instance setting works through typed input"); settle();
    check(shell.runAnalysisAction("quantity.modulus",
          {{"name","conduct_energy"},{"value","2"}},"acceptance panel") && ready(),
          "quantity modulus form runs through the registry"); settle();
    check(quantity("conduct_energy").value("modulus").toString()=="2",
          "the engine publishes the applied quantity modulus exactly");
    check(typed("set conduct_energy modulus 1"),"the same setting works through typed input");
    settle();
    check(quantity("conduct_energy").value("modulus").toString()=="1",
          "panel and typed quantity settings reconcile on the same state");
    // The lists are rebuilt from each snapshot; the highlighted row stays.
    if(auto qlist=shell.findChild<QListWidget *>("analysisQuantityList")) {
        int row=-1;
        for(int i=0;i<qlist->count();++i)
            if(qlist->item(i)->text().startsWith("conduct_energy ")) row=i;
        qlist->setCurrentRow(row);
        const auto revision=engine.stateRevision;
        check(row>=0 && typed("g 1") && engine.stateRevision>revision,
              "a published snapshot rebuilds the quantity list"); settle();
        check(qlist->currentItem() && qlist->currentItem()->text().startsWith("conduct_energy "),
              "the highlighted quantity row stays highlighted after the rebuild");
    } else check(false,"the quantity list exists");

    check(open("fe/cube.fe"),"cube fixture loads for second-order work"); settle();
    check(caps.contains("metis_partitioning") ||
          engine.stateValues.value("capabilities").toObject().contains("metis_partitioning"),
          "the build reports METIS availability explicitly");
    const auto currentCaps=engine.stateValues.value("capabilities").toObject();
    auto metis=shell.findChild<QPushButton *>("analysisMetisFactor");
    check(metis && metis->isEnabled()==currentCaps.value("metis_partitioning").toBool(),
          "the METIS factorization control exactly follows the build capability");
    if(!currentCaps.value("metis_partitioning").toBool())
        check(metis->toolTip().contains("metis_partitioning"),
              "an unavailable METIS build is disabled with the capability named");
    const auto beforeSetting=engine.stateRevision;
    check(shell.runAnalysisAction("hessian.normal",{{"state","off"}},"acceptance panel") && ready(),
          "a supported Hessian setting runs through the registry"); settle();
    check(!engine.stateValues.value("second_order").toObject().value("normal").toBool() &&
          engine.stateRevision>beforeSetting,"the applied second-order setting is published");
    check(typed("hessian_normal on"),"typed input restores the same Hessian setting"); settle();
    check(engine.stateValues.value("second_order").toObject().value("normal").toBool(),
          "typed and form settings reconcile");

    check(typed("g 5; r; g 5"),"the Hessian fixture is prepared"); settle();
    const auto energyBefore=engine.stateValues.value("total_energy").toString();
    check(shell.runAnalysisAction("analysis.hessian",{},"acceptance panel") && ready(),
          "the registry Hessian form completes"); settle();
    const auto panelEnergy=engine.stateValues.value("total_energy").toString();
    log << "Hessian energy " << energyBefore << " -> " << panelEnergy << '\n';
    check(!panelEnergy.isEmpty() && panelEnergy!=energyBefore,
          "the real Hessian operation publishes a changed energy");
    check(open("fe/cube.fe") && typed("g 5; r; g 5; hessian"),
          "the identical typed Hessian workflow completes"); settle();
    const auto typedEnergy=engine.stateValues.value("total_energy").toString();
    log << "panel " << panelEnergy << " typed " << typedEnergy << '\n';
    check(panelEnergy==typedEnergy,"form and typed Hessian workflows match digit for digit");

    // D-285: solve from a fresh load, its published result and its refusals.
    check(open("fe/cube.fe") && typed("r; r"),"a refined cube is prepared for solve"); settle();
    auto solveButton=shell.findChild<QPushButton *>("analysisSolve");
    auto solveStatus=shell.findChild<QLabel *>("analysisSolveStatus");
    auto solveSteps=shell.findChild<QLineEdit *>("analysisSolveSteps");
    auto solved=[&] { return engine.stateValues.value("second_order").toObject(); };
    check(solveButton && solveStatus && solveSteps,"the panel has the solve controls");
    check(solveButton->isEnabled() && !solved().value("pressures_valid").toBool(),
          "solve is offered before the pressures are set");
    check(!solved().contains("solve_status") && solveStatus->text().contains("none on this model"),
          "no result is shown before a solve");
    solveSteps->setText("1"); solveButton->click(); check(ready(),"solve with a step limit completes"); settle();
    log << "limited: " << solveStatus->text() << '\n';
    check(solved().value("solve_status").toString()=="2" && solved().value("solve_steps").toString()=="1" &&
          solveStatus->text().contains("step limit"),"the step limit is sent and the panel shows it");
    solveSteps->clear(); solveButton->click(); check(ready(),"solve without a limit completes"); settle();
    log << "solved: " << solveStatus->text() << '\n';
    check(solved().value("solve_status").toString()=="0" && solveStatus->text().contains("stable"),
          "the panel shows a converged solve");
    const auto solvedEnergy=engine.stateValues.value("total_energy").toString();
    check(open("fe/cube.fe") && typed("r; r; solve 1; solve"),"the identical typed solve completes"); settle();
    check(engine.stateValues.value("total_energy").toString()==solvedEnergy,
          "form and typed solve match digit for digit");
    check(open("fe/cube.fe"),"cube loads again"); settle();
    check(!solved().contains("solve_status") && solveStatus->text().contains("none on this model"),
          "a load clears the result");
    check(typed("solve := { g 1 }"),"a procedure named solve is defined"); settle();
    check(solved().value("solve_name_taken").toBool() && !solveButton->isEnabled() &&
          solveButton->toolTip().contains("named solve"),"a user name solve disables the action with the reason");
    check(open("fe/cube.fe"),"cube loads after solve"); settle();
    check(typed("g 5; r; g 5"),"the fixture is prepared again"); settle();

    const int transcriptBefore=shell.transcript->toPlainText().size();
    check(shell.runAnalysisAction("analysis.histogram",{{"mode","histogram"},
          {"selector","edges"},{"expression","length"}},"acceptance panel") && ready(),
          "histogram diagnostic completes"); settle();
    check(QRegularExpression("\\d+\\.\\d+\\s+-\\s+\\d+\\.\\d+\\s+\\d+")
              .match(shell.transcript->toPlainText().mid(transcriptBefore)).hasMatch(),
          "the engine's histogram bins remain in the console transcript");
    // V13a: the histogram's expression is evaluated on each generated element.
    const auto *histogram=Actions::find("analysis.histogram");
    QString histogramError;
    const auto histogramText=histogram?Actions::preview(*histogram,
        {{"mode","histogram"},{"selector","edges"},{"expression","length"}},&histogramError):QString();
    log << "histogram form sends: " << histogramText << '\n';
    check(histogramText=="histogram(edges,length)",
          "the histogram form with edges/length sends histogram(edges,length)");
    check(shell.transcript->toPlainText().mid(transcriptBefore).contains("histogram(edges,length)"),
          "the transcript shows the command the histogram form sent");
    const auto wrongText=histogram?Actions::preview(*histogram,
        {{"mode","histogram"},{"selector","edges"},{"expression","area"}},&histogramError):QString();
    log << "area over edges: " << histogramError << '\n';
    check(wrongText.isEmpty() && histogramError.contains("area"),
          "a bare attribute of the wrong element type (area over edges) is explained before sending");
    const auto facetText=histogram?Actions::preview(*histogram,
        {{"mode","loghistogram"},{"selector","facets where area > 0"},{"expression","area"}},
        &histogramError):QString();
    check(facetText=="loghistogram(facets where area > 0,area)",
          "the scope follows the generator: area over facets is valid");
    // The same audit: every other registry number the engine evaluates on each
    // generated element takes the generator's scope (measured in the CLI).
    bool scopedOk=true;
    const QList<QPair<QString,QMap<QString,QString>>> scoped={
        {"model.body_target",{{"body","body[1]"},{"value","volume*2"}}},
        {"model.body_pressure",{{"body","body[1]"},{"value","volume"}}},
        {"model.body_volconst",{{"body","body[1]"},{"value","volume+1"}}},
        {"model.constraint_set",{{"selector","vertex[1]"},{"constraint","id"}}},
        {"model.constraint_unset",{{"selector","vertex[1]"},{"constraint","id"}}},
        {"model.boundary_set",{{"selector","vertex[1]"},{"boundary","id"}}},
        {"model.boundary_unset",{{"selector","vertex[1]"},{"boundary","id"}}}};
    for(const auto &item: scoped) {
        const auto *spec=Actions::find(item.first); QString error;
        const auto text=spec?Actions::preview(*spec,item.second,&error):QString();
        log << "  " << item.first << ": " << (text.isEmpty()?"refused "+error:text) << '\n';
        scopedOk &= !text.isEmpty();
    }
    check(scopedOk,"per-element registry numbers accept their generated element's attributes");
    const auto *boundaryParameter=Actions::find("model.boundary_parameter");
    QString parameterError;
    check(boundaryParameter && Actions::preview(*boundaryParameter,
          {{"vertex","vertex[1]"},{"parameter","p1"},{"value","length"}},&parameterError).isEmpty(),
          "a vertex attribute assignment's value keeps no element scope (engine error 1896)");
    check(shell.runAnalysisAction("analysis.consistency",{},"acceptance panel") && ready(),
          "consistency diagnostic completes"); settle();
    const int checkBefore=shell.transcript->toPlainText().size();
    check(typed("printf \"CHECK_COUNT=%g\\n\",check_count"),
          "the consistency counter remains available after the form"); settle();
    check(shell.transcript->toPlainText().mid(checkBefore).contains("CHECK_COUNT=0"),
          "the engine reports zero consistency errors in the transcript");
    const auto revision=engine.stateRevision;
    const auto second=engine.stateValues.value("second_order");
    check(engine.queryState() && ready() && engine.stateRevision==revision,
          "querying analysis state is inert"); settle();
    check(engine.stateValues.value("second_order")==second,
          "the second-order block repeats exactly without executing analysis");

    log << (passed?"ALL PASS\n":"FAILURES\n");
    QFile transcript(directory+"/transcript.txt");
    if(transcript.open(QIODevice::WriteOnly|QIODevice::Text))
        QTextStream(&transcript) << shell.transcript->toPlainText();
    shell.grab().save(directory+"/01-analysis.png");
    QFile done(directory+"/done.txt");
    if(done.open(QIODevice::WriteOnly|QIODevice::Text)) QTextStream(&done) << (passed?"pass\n":"fail\n");
    return passed?0:1;
}
