// Phase 16 acceptance: real Qt window, real isolated engine, named quantities,
// Hessian operations, diagnostics, and accurate optional capability states.
#include "engine.h"
#include "shell.h"
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonObject>
#include <QListWidget>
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

    const int transcriptBefore=shell.transcript->toPlainText().size();
    check(shell.runAnalysisAction("analysis.histogram",{{"mode","histogram"},
          {"selector","edges"},{"expression","length"}},"acceptance panel") && ready(),
          "histogram diagnostic completes"); settle();
    check(QRegularExpression("\\d+\\.\\d+\\s+-\\s+\\d+\\.\\d+\\s+\\d+")
              .match(shell.transcript->toPlainText().mid(transcriptBefore)).hasMatch(),
          "the engine's histogram bins remain in the console transcript");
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
