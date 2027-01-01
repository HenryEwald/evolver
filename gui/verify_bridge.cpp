#include "engine.h"
#include "shell.h"
#include "viewport.h"
#include "modelhistory.h"
#include "ide/programrunner.h"
#include <QTimer>
#include <QApplication>
#include <QLineEdit>
#include <QLabel>
#include <QPlainTextEdit>
#include <QStatusBar>
#include <QFile>
#include <QFileInfo>
#include <QDir>
#include <QTextStream>
#include <QJsonDocument>
#include <QJsonArray>
#include <QElapsedTimer>
#include <QOpenGLContext>
#include <QAction>
#include <QScreen>
#include <QWindow>
#include <QtTest/QTest>
#include <cmath>
#ifdef Q_OS_WIN
#include <windows.h>
#endif
int verifyBridge(Shell &shell,Engine &engine,const QString &directory)
{
    QDir().mkpath(directory); QFile checks(directory+"/checks.txt");
    if(!checks.open(QIODevice::WriteOnly|QIODevice::Text)) return 2;
    QTextStream log(&checks); bool passed=true;
    auto check=[&](bool ok,const QString &name) {
        log<<(ok?"PASS ":"FAIL ")<<name<<'\n'; log.flush(); passed&=ok;
    };
    auto wait=[&](auto condition) {
        QElapsedTimer timer; timer.start();
        while(!condition() && !engine.failed && timer.elapsed()<15000) QTest::qWait(20);
        return condition() && !engine.failed;
    };
    check(QGuiApplication::platformName()=="windows" && shell.windowHandle()->isExposed(),
          "real native Windows console exposed");
    check(shell.viewport->isValid() && shell.viewport->context()->isValid() &&
          shell.viewport->frames>0 && shell.viewport->failure.isEmpty(),"actual OpenGL widget drawing");
    log<<"GL renderer "<<shell.viewport->renderer<<" version "<<shell.viewport->version<<'\n';
    check(!shell.viewport->renderer.toLower().contains("software") &&
          !shell.viewport->renderer.toLower().contains("llvmpipe"),"hardware GL fixture (geometry phase 08)");
    if(!engine.ready && engine.boundary=="NO_MODEL") {
        shell.input->setText(QFileInfo("fe/cube.fe").absoluteFilePath());
        QTest::keyClick(shell.input,Qt::Key_Return);
        check(shell.input->text().isEmpty(),"console answers NO_MODEL filename prompt");
    }
    const bool started=wait([&] { return engine.ready; });
    check(started,"real engine startup at READY_MAIN");
    if(!started) log<<"     "<<shell.transcript->toPlainText().right(400).simplified()<<'\n';
#ifdef Q_OS_WIN
    {
        // FIX-746: a loaded PC gives a new engine no time for many seconds. Here it is stopped for 7 s right after its start.
        using Change=LONG(NTAPI *)(HANDLE);
        const auto nt=GetModuleHandleW(L"ntdll.dll");
        const auto hold=reinterpret_cast<Change>(reinterpret_cast<void *>(GetProcAddress(nt,"NtSuspendProcess")));
        const auto go=reinterpret_cast<Change>(reinterpret_cast<void *>(GetProcAddress(nt,"NtResumeProcess")));
        Engine late(nullptr);
        QString said;
        late.status=[&](const QString &text) {if(text.startsWith("FAILED"))said=text;};
        late.launch(engine.executablePath(),QFileInfo("fe/cube.fe").absoluteFilePath(),QDir::currentPath());
        const HANDLE process=OpenProcess(PROCESS_SUSPEND_RESUME,FALSE,static_cast<DWORD>(late.childProcessId()));
        const bool held=process && hold && go && hold(process)>=0;
        const bool early=late.ready;
        QTest::qWait(7000);
        const bool silent=!late.ready;
        if(held) go(process);
        if(process) CloseHandle(process);
        check(held && !early && silent && wait([&]{return late.ready || late.failed;}) && late.ready,
              "an engine that starts 7 s late is used "+said);
    }
#endif
    // Opt in to long-session traffic before the normal parity and Stop checks.
    const bool stress=qEnvironmentVariableIsSet("EVOLVER_VERIFY_RETENTION");
    const auto child=engine.childProcessId();
    if(stress && engine.ready) {
        // One short control reply at a time avoids saturating the separate
        // writer queue. Blank graphics input simply repeats the real prompt.
        Engine worker(nullptr);
        worker.options={"-p1"};
        worker.launch(engine.executablePath(),QFileInfo("fe/cube.fe").absoluteFilePath(),QDir::currentPath());
        const bool ready=wait([&]{return worker.ready;});
        const auto workerPid=worker.childProcessId();
        worker.releaseEventRecords();
        bool prompts=ready && worker.submit("s");
        QElapsedTimer deadline; deadline.start();
        for(int i=0;i<=10001 && prompts;++i) {
            while(worker.inputContext().isEmpty() && !worker.failed && deadline.elapsed()<60000)
                QCoreApplication::processEvents(QEventLoop::AllEvents,5);
            prompts=worker.inputContext()=="graphics" && worker.submit(i==10001?"q":" ");
        }
        prompts=prompts && wait([&]{return worker.ready;});
        log<<"worker events "<<worker.recordNumber<<" evicted "<<worker.droppedRecords
           <<" peak bytes "<<worker.peakRecordBytes<<" peak count "<<worker.peakRecordCount<<'\n';
        check(prompts && worker.droppedRecords && worker.peakRecordCount==10000 &&
              worker.peakRecordBytes<=4194304,"real command count limit");
        check(worker.submit("g 10") && wait([&]{return worker.ready;}) &&
              worker.stateValues["total_energy"]=="5.1124931277273999" &&
              worker.childProcessId()==workerPid,"headless parity after count eviction");
        const auto flood="for (inx := 1; inx <= 2200; inx += 1) errprintf \"" +
            QString(1024,'x')+"\\n\"";
        check(worker.submit(flood) && wait([&]{return worker.ready && worker.stderrDropped>0;}),
              "raw stderr prefix saturated");
        auto capture=std::make_shared<CommandCapture>();
        worker.capture=capture;
        check(worker.submit("errprintf \"late evidence\\n\"") &&
              wait([&]{return worker.ready && capture->err.tail.contains("late evidence");}) &&
              capture->completed && capture->execution && !worker.stderrBytes.contains("late evidence"),
              "short diagnostic retained after raw stderr fills");
        worker.stop(); check(wait([&]{return worker.finished;}),"headless stress shutdown");
        check(wait([&]{return engine.ready && engine.haveGeometry;}),
              "automatic display settled before state baseline");
        const auto energy=engine.stateValues.value("total_energy").toString();
        const auto revision=engine.stateRevision;
        auto read=[&] {
            const auto before=engine.recordNumber;
            if(!engine.queryState()) return false;
            QElapsedTimer clock; clock.start();
            while(engine.recordNumber==before && !engine.failed && clock.elapsed()<5000)
                QCoreApplication::processEvents(QEventLoop::AllEvents,5);
            return engine.recordNumber>before && !engine.failed;
        };
        engine.releaseEventRecords();
        engine.recordLimit=3;
        bool ok=true;
        for(int i=0;i<12 && ok;++i) ok=read();
        check(ok && engine.records.size()==3 && engine.droppedRecords>=9,
              "multiple wraps with tiny count limit");
        engine.recordLimit=10000;
        engine.releaseEventRecords();
        const auto dropped=engine.droppedRecords;
        const auto start=engine.recordNumber;
        for(int i=0;i<600 && ok;++i) ok=read();
        log<<"events "<<engine.recordNumber-start<<" evicted "<<engine.droppedRecords-dropped
           <<" peak bytes "<<engine.peakRecordBytes<<" peak count "<<engine.peakRecordCount
           <<" pid "<<child<<'\n';
        check(ok && engine.droppedRecords>dropped && engine.peakRecordBytes<=4194304 &&
              engine.peakRecordCount<=10000 && !engine.traceComplete(),"byte eviction bounded");
        const auto after=engine.stateValues.value("total_energy").toString();
        log<<"energy "<<energy<<" -> "<<after<<" revision "<<revision<<" -> "<<engine.stateRevision<<'\n';
        check(energy=="6" && after==energy && engine.stateRevision==revision,
              "long state reads retain exact energy and revision");
        check(engine.childProcessId()==child && engine.haveGeometry &&
              engine.geometryBytes.startsWith("EVGEOMS2"),"same child and valid geometry after reads");
        engine.releaseEventRecords();
        check(!engine.recordBytes && engine.records.isEmpty(),"release resets retained bytes and count");
    }
    const auto lostAtStart=engine.droppedRecords;
    const QString load="load \"cube\"";
    shell.input->setText(load); QTest::keyClick(shell.input,Qt::Key_Return);
    check(wait([&] { return engine.ready; }),"real GUI load via interpreter loadjumpbuf");
    if(!engine.ready) {
        engine.stop(); wait([&] { return engine.finished; });
        log<<"RESULT FAIL\n"; return 1;
    }
    for(const auto &command : {"printf \"BRIDGE load %.17g\\n\",total_energy","g 10",
            "printf \"BRIDGE g10 %.17g\\n\",total_energy","r","g 10",
            "printf \"BRIDGE energy %.17g counts %d %d %d %d\\n\",total_energy,vertex_count,edge_count,facet_count,body_count",
            "v","C"}) {
        const auto before=engine.recordNumber;
        shell.input->setFocus(); shell.input->setText(command);
        QTest::keyClick(shell.input,Qt::Key_Return);
        check(shell.input->text().isEmpty(),QString("console submitted ")+command);
        check(wait([&] { return engine.ready && engine.recordNumber>before; }),
              QString("verified completion ")+command);
        check(shell.input->hasFocus(),"output preserves input focus");
    }
    // Completion is the structured boundary; the transcript is drained
    // independently (D-009), so wait for the bytes rather than pausing.
    check(wait([&] { return engine.stdoutBytes.contains("BRIDGE load 6") &&
          engine.stdoutBytes.contains("BRIDGE g10 5.1124931277273999"); }),
          "real load and first evolution energies");
    check(wait([&] { return engine.stdoutBytes.contains(
              "BRIDGE energy 4.904653762656122 counts 50 144 96 1"); }),
          "real printed refined energy/counts match p1 baseline (energy tolerance 1e-12)");
    check(wait([&] { return engine.stdoutBytes.contains("1.00000000429515") &&
          engine.stdoutBytes.contains("3.27089373813295"); }),
          "body volume and pressure match baseline");
    check(wait([&] { return engine.stdoutBytes.contains("Checks completed."); }),
          "real consistency check");
    shell.input->setText("this_is_not_a_command");
    QTest::keyClick(shell.input,Qt::Key_Return);
    check(wait([&] { return engine.ready; }),"syntax error returns to READY_MAIN");
    shell.input->setText("printf \"Graphics command: more> Enter command: \"");
    QTest::keyClick(shell.input,Qt::Key_Return);
    check(wait([&] { return engine.ready; }),"prompt-looking output leaves engine ready");
    const auto graphicsStart=engine.recordNumber;
    shell.input->setText("s"); QTest::keyClick(shell.input,Qt::Key_Return);
    check(wait([&] { return engine.recordNumber>graphicsStart &&
        engine.records.value(engine.records.size()-1).contains("\"input_context\":\"graphics\""); }),
        "real graphics input context appears in GUI");
    shell.input->setText("q"); QTest::keyClick(shell.input,Qt::Key_Return);
    check(wait([&] { return engine.ready; }),"graphics q returns to surface console");
    const auto subStart=engine.recordNumber;
    shell.input->setText("subcommand"); QTest::keyClick(shell.input,Qt::Key_Return);
    check(wait([&] { return engine.recordNumber>subStart &&
        engine.records.value(engine.records.size()-1).contains("\"input_context\":\"subshell\""); }),
        "real nested subshell context appears in GUI");
    shell.input->setText("q"); QTest::keyClick(shell.input,Qt::Key_Return);
    check(wait([&] { return engine.ready; }),"subshell q returns to surface console");
    const auto stopStart=engine.recordNumber;
    shell.input->setText("g 1000000");
    QTest::keyClick(shell.input,Qt::Key_Return);
    check(wait([&] { return engine.recordNumber>stopStart &&
        engine.records.value(engine.records.size()-1).contains("command_started"); }),"long run starts");
    auto stop=shell.findChild<QAction *>("stopAction");
    check(stop!=nullptr,"Stop action present");
    if(stop) stop->trigger();
    check(wait([&] { return engine.ready; }),"cooperative Stop reaches READY_MAIN");
    check(engine.records.join('\n').contains("\"message_type\":\"cancel_ack\"") &&
          engine.records.join('\n').contains("\"outcome\":\"cancelled\""),
          "Stop acknowledgment and cancelled completion distinct");
    shell.input->setText("print 67890");
    QTest::keyClick(shell.input,Qt::Key_Return);
    check(wait([&] { return engine.ready && engine.stdoutBytes.contains("67890"); }),
          "valid command works after error and Stop");
    check(engine.childProcessId()==child,"same child after Stop and follow-up");
    shell.screen()->grabWindow(shell.winId()).save(directory+"/window.png");
    check(!engine.records.isEmpty(),"structured event evidence retained");
    shell.close(); check(wait([&] { return engine.finished; }),"clean shutdown acknowledgment and child exit");
    check(!shell.isVisible(),"window close waits for engine exit");
    check(wait([&] { return engine.stderrBytes.contains("this_is_not_a_command"); }),
          "syntax diagnostic preserved on stderr");
    for(const auto &pair : {qMakePair("stdout.txt",engine.stdoutBytes),qMakePair("stderr.txt",engine.stderrBytes)}) {
        QFile file(directory+"/"+pair.first); if(file.open(QIODevice::WriteOnly)) file.write(pair.second);
    }
    QFile events(directory+"/events.jsonl");
    check(engine.droppedRecords==lostAtStart,"complete command trace after reads");
    if(events.open(QIODevice::WriteOnly)) events.write((engine.records.join('\n')+"\n").toUtf8());
    log<<"RESULT "<<(passed?"PASS":"FAIL")<<'\n'; return passed?0:1;
}
int verifyState(Shell &shell,Engine &engine,const QString &directory)
{
    QDir().mkpath(directory); QFile checks(directory+"/checks.txt");
    if(!checks.open(QIODevice::WriteOnly|QIODevice::Text)) return 2;
    QTextStream log(&checks); bool passed=true;
    auto check=[&](bool ok,const QString &name) {
        log<<(ok?"PASS ":"FAIL ")<<name<<'\n'; log.flush(); passed&=ok;
    };
    auto wait=[&](auto condition) {
        QElapsedTimer timer; timer.start();
        while(!condition() && !engine.failed && timer.elapsed()<20000) QTest::qWait(20);
        return condition() && !engine.failed;
    };
    auto run=[&](const QString &command) {
        const auto revision=engine.stateRevision;
        shell.input->setFocus(); shell.input->setText(command);
        QTest::keyClick(shell.input,Qt::Key_Return);
        return wait([&] { return engine.ready && engine.stateRevision>revision; });
    };
    auto label=[&](const char *name) {
        auto found=shell.findChild<QLabel *>(name);
        // Critique F2: numeric rows read at the display precision; the
        // published decimal is the label's exactText (tooltip and Copy).
        if(found && found->property("exactText").isValid()) return found->property("exactText").toString();
        return found?found->text():QString("<missing ")+name+">";
    };
    auto counts=[&] { return engine.stateValues.value("counts").toObject(); };
    auto capability=[&](const char *key) {
        return engine.stateValues.value("capabilities").toObject().value(key).toBool();
    };
    check(QGuiApplication::platformName()=="windows" && shell.windowHandle()->isExposed(),
          "real native Windows window exposed");
    check(shell.viewport->isValid() && shell.viewport->context()->isValid() &&
          shell.viewport->frames>0 && shell.viewport->failure.isEmpty(),
          "actual OpenGL widget drawing");
    log<<"GL renderer "<<shell.viewport->renderer<<" version "<<shell.viewport->version<<'\n';
    check(!shell.viewport->renderer.toLower().contains("software") &&
          !shell.viewport->renderer.toLower().contains("llvmpipe"),
          "hardware GL context (model geometry remains phase 08)");
    if(!engine.ready && engine.boundary=="NO_MODEL") {
        shell.input->setText(QFileInfo("fe/cube.fe").absoluteFilePath());
        QTest::keyClick(shell.input,Qt::Key_Return);
    }
    check(wait([&] { return engine.ready && engine.haveState; }),
          "real engine publishes a snapshot at its startup boundary");
    if(!engine.haveState) { log<<"RESULT FAIL\n"; return 1; }
    check(engine.stateName=="READY_MAIN" &&
          engine.stateValues.value("model_present").toBool(),
          "startup snapshot declares the loaded READY_MAIN boundary");
    check(engine.stateFormat.value("kind").toString()=="double" &&
          engine.stateFormat.value("decimal_digits").toString()=="17" &&
          engine.stateFormat.value("radix").toString()=="2",
          "real_format declares this build's round-trip precision");
    check(counts().value("vertices").toString()=="14" &&
          counts().value("edges").toString()=="36" &&
          counts().value("facets").toString()=="24" &&
          counts().value("bodies").toString()=="1",
          "loaded cube counts match the CLI datafile counts");
    check(label("stateVertices")=="14" && label("stateFacets")=="24" &&
          label("stateEnergy")==engine.stateValues.value("total_energy").toString(),
          "inspector shows the published values, not a fixture");
    check(engine.stateValues.value("representation").toString()=="soapfilm" &&
          engine.stateValues.value("model_type").toString()=="linear",
          "representation and model type are published from web");
    check(capability("body_volumes") && capability("gravity") &&
          !capability("torus_duplication") && !capability("metis_partitioning"),
          "capability enablement follows the model and the compiled options");
    // Phase 11 moved these menu items onto the shared action registry, so the
    // object names are the registry ids; the rule they are enabled by is
    // unchanged and still the engine's published capability map.
    check(shell.findChild<QAction *>("action_analysis.volumes") &&
          shell.findChild<QAction *>("action_analysis.volumes")->isEnabled() &&
          shell.findChild<QAction *>("action_mesh.torus_duplicate") &&
          !shell.findChild<QAction *>("action_mesh.torus_duplicate")->isEnabled(),
          "menu actions are enabled exactly by published capabilities");
    check(run("g 10"),"g 10 completes and raises the state revision");
    check(engine.stateValues.value("total_energy").toString()=="5.1124931277273999" &&
          label("stateEnergy")=="5.1124931277273999",
          "published energy after g 10 matches the p1 CLI baseline exactly");
    check(run("r") && run("g 10"),"refine and second evolution complete");
    check(counts().value("vertices").toString()=="50" &&
          counts().value("edges").toString()=="144" &&
          counts().value("facets").toString()=="96" &&
          engine.stateValues.value("total_energy").toString()=="4.904653762656122",
          "refined counts and energy match the p1 CLI baseline exactly");
    const auto bodies=engine.stateValues.value("bodies").toArray();
    // The retained CLI baseline prints 15 significant digits; the published
    // strings carry the full 17, so compare numerically at 1e-12 relative.
    check(bodies.size()==1 &&
          std::fabs(bodies.at(0).toObject().value("volume").toString().toDouble()
              -1.00000000429515)<=1e-12 &&
          std::fabs(bodies.at(0).toObject().value("pressure").toString().toDouble()
              -3.270893738132949)<=1e-12*3.3,
          "published body volume and pressure match the baseline (1e-12 relative)");
    // A stale reply must be ignored rather than guessed at. This exercises the
    // filter the snapshot path uses; the engine's own refusal of a stale-
    // generation query is covered by the real-engine protocol harness.
    check(Engine::staleSnapshot(engine.stateGeneration-1,engine.stateRevision,
              engine.stateGeneration,engine.stateRevision,true) &&
          Engine::staleSnapshot(engine.stateGeneration,engine.stateRevision-1,
              engine.stateGeneration,engine.stateRevision,true) &&
          !Engine::staleSnapshot(engine.stateGeneration,engine.stateRevision,
              engine.stateGeneration,engine.stateRevision,true),
          "stale generation and stale revision snapshots are filtered out");
    const auto energyBefore=engine.stateValues.value("total_energy").toString();
    const auto revisionBefore=engine.stateRevision;
    const auto countsBefore=QJsonDocument(counts()).toJson(QJsonDocument::Compact);
    const auto staleBefore=engine.staleStates;
    const auto queryStart=engine.recordNumber;
    check(engine.queryState(),"state query accepted at the ready boundary");
    check(wait([&] { return engine.recordNumber>queryStart && engine.records.value(engine.records.size()-1).contains("\"message_type\":\"state_snapshot\""); }),
          "query answered with a snapshot");
    check(engine.stateValues.value("total_energy").toString()==energyBefore &&
          QJsonDocument(counts()).toJson(QJsonDocument::Compact)==countsBefore &&
          engine.stateRevision==revisionBefore && engine.staleStates==staleBefore,
          "query changes no energy, no count and no revision");
    check(run("this_is_not_a_command"),"error command still completes at a boundary");
    check(engine.stateValues.value("total_energy").toString()==energyBefore &&
          QJsonDocument(counts()).toJson(QJsonDocument::Compact)==countsBefore,
          "counts and values stay coherent across a recoverable error");
    check(!engine.records.join('\n').contains("\"detail_truncated\":true"),
          "no snapshot needed detail truncation for this model");
    // Numeric no-op: submit the engine's own published decimal string back.
    check(run("ideal_rad := 1/3"),"parameter assignment applied by the engine");
    // D-269 saves the model state with its own dump at the next idle
    // boundary, which rebuilds the panel. Let that settle first so the
    // no-op is measured on its own and the field below is the live one.
    wait([&] {
        const auto revision=engine.stateRevision; QTest::qWait(400);
        return engine.ready && !engine.busy() && engine.stateRevision==revision;
    });
    auto field=shell.findChild<QLineEdit *>("parameter_ideal_rad");
    check(field!=nullptr,"published parameter appears as an editable field");
    if(field) {
        const auto published=field->text();
        log<<"published ideal_rad "<<published<<'\n';
        check(published.size()>=17,"parameter published at full REAL precision");
        const auto transcriptBefore=shell.transcript->toPlainText().size();
        const auto revisionAtNoop=engine.stateRevision;
        field->setFocus(); QTest::keyClick(field,Qt::Key_Return);
        QTest::qWait(200);
        check(shell.transcript->toPlainText().mid(transcriptBefore)
                  .contains("[No change: ideal_rad is already "+published),
              "committing the unedited published value sends no command");
        check(engine.stateRevision==revisionAtNoop &&
              shell.findChild<QLineEdit *>("parameter_ideal_rad") &&
              shell.findChild<QLineEdit *>("parameter_ideal_rad")->text()==published,
              "no-op edit runs no execution and preserves the value exactly (revision "+
              QString::number(revisionAtNoop)+" -> "+QString::number(engine.stateRevision)+", field "+
              (shell.findChild<QLineEdit *>("parameter_ideal_rad")?
               shell.findChild<QLineEdit *>("parameter_ideal_rad")->text():QString("missing"))+")");
        auto pending=shell.findChild<QLineEdit *>("parameter_ideal_rad");
        pending->setText("0.5");
        QTest::keyClick(pending,Qt::Key_Return);
        check(!engine.ready,"a real edit is dispatched as an engine command");
        check(wait([&] { return engine.ready &&
                  shell.findChild<QLineEdit *>("parameter_ideal_rad") &&
                  shell.findChild<QLineEdit *>("parameter_ideal_rad")->text()=="0.5"; }),
              "applied edit replaces the pending value with the engine value");
        auto again=shell.findChild<QLineEdit *>("parameter_ideal_rad");
        const auto appliedValue=again->text();
        again->setFocus(); QTest::keyClick(again,Qt::Key_Return);
        QTest::qWait(200);
        check(shell.findChild<QLineEdit *>("parameter_ideal_rad")->text()==appliedValue,
              "second no-op commit is still exact");
    }
    shell.input->setText("g 1000000"); QTest::keyClick(shell.input,Qt::Key_Return);
    check(wait([&] { return engine.records.value(engine.records.size()-1).contains("command_started"); }),
          "long run starts");
    check(!engine.queryState(),"state query is refused while a command is executing");
    auto stop=shell.findChild<QAction *>("stopAction");
    if(stop) stop->trigger();
    check(wait([&] { return engine.ready; }),"cooperative Stop reaches READY_MAIN");
    check(engine.haveState && engine.stateName=="READY_MAIN",
          "a cancelled command still publishes a coherent boundary snapshot");
    QTest::qWait(400); // let the final boundary repaint before the capture
    shell.screen()->grabWindow(shell.winId()).save(directory+"/window.png");
    for(const auto &pair : {qMakePair("stdout.txt",engine.stdoutBytes),
                            qMakePair("stderr.txt",engine.stderrBytes)}) {
        QFile file(directory+"/"+pair.first);
        if(file.open(QIODevice::WriteOnly)) file.write(pair.second);
    }
    QFile events(directory+"/events.jsonl");
    check(engine.traceComplete(),"complete event trace");
    if(events.open(QIODevice::WriteOnly)) events.write((engine.records.join('\n')+"\n").toUtf8());
    QFile state(directory+"/state.json");
    if(state.open(QIODevice::WriteOnly))
        state.write(QJsonDocument(engine.stateValues).toJson());
    shell.close();
    check(wait([&] { return engine.finished; }),"clean shutdown and child exit");
    log<<"RESULT "<<(passed?"PASS":"FAIL")<<'\n'; return passed?0:1;
}
int verifyGeometry(Shell &shell,Engine &engine,const QString &directory)
{
    // Phase 08: the real GUI receives real captured geometry over the real
    // socket. Receipt and transaction validation only; nothing is rendered or
    // selected here, and the central scene stays its labeled fixture.
    QDir().mkpath(directory); QFile checks(directory+"/checks.txt");
    if(!checks.open(QIODevice::WriteOnly|QIODevice::Text)) return 2;
    QTextStream log(&checks); bool passed=true;
    auto check=[&](bool ok,const QString &name) {
        log<<(ok?"PASS ":"FAIL ")<<name<<'\n'; log.flush(); passed&=ok;
    };
    auto wait=[&](auto condition) {
        QElapsedTimer timer; timer.start();
        while(!condition() && !engine.failed && timer.elapsed()<20000) QTest::qWait(20);
        return condition() && !engine.failed;
    };
    auto run=[&](const QString &command) {
        shell.input->setFocus(); shell.input->setText(command);
        QTest::keyClick(shell.input,Qt::Key_Return);
        return wait([&] { return engine.ready; });
    };
    auto manifest=[&](const char *key) {
        return engine.geometryManifest.value(QLatin1String(key)).toString();
    };
    auto count=[&](const char *key) {
        return manifest(key).toULongLong();
    };
    check(QGuiApplication::platformName()=="windows" && shell.windowHandle()->isExposed(),
          "real native Windows window exposed");
    check(shell.viewport->isValid() && shell.viewport->context()->isValid() &&
          shell.viewport->frames>0,"actual OpenGL widget drawing");
    log<<"GL renderer "<<shell.viewport->renderer<<" version "<<shell.viewport->version<<'\n';
    check(!shell.viewport->renderer.toLower().contains("software") &&
          !shell.viewport->renderer.toLower().contains("llvmpipe"),
          "hardware GL context");
    check(wait([&] { return engine.ready; }),"real engine startup at READY_MAIN");
    check(!engine.haveGeometry,"no geometry is published before a display");
    check(run("autodisplay on"),"autodisplay command completes");
    check(wait([&] { return engine.haveGeometry; }),
          "the real engine publishes a committed geometry snapshot");
    check(engine.geometryEncoding=="evolver-primitives-v2",
          "the snapshot declares the frozen primitive encoding");
    check(manifest("coordinate_space")=="model_display" &&
          manifest("axis_order")=="model" && manifest("coordinate_type")=="float64_be",
          "the manifest declares the coordinate space and element type");
    check(engine.geometryManifest.value("approximate").toBool(),
          "the manifest declares the primitives a rendering approximation");
    check(manifest("representation")=="soapfilm" && manifest("model_type")=="linear",
          "the manifest reports the engine's representation and model type");
    const auto header=count("header_bytes"),edges=count("edge_count");
    const auto facets=count("facet_count");
    const auto expected=header+edges*count("edge_record_bytes")+
        facets*count("facet_record_bytes");
    check(static_cast<quint64>(engine.geometryBytes.size())==expected && expected>0,
          "the joined snapshot size matches the manifest counts exactly");
    check(engine.geometryBytes.startsWith("EVGEOMS2"),
          "the snapshot carries its encoding magic");
    check(count("dropped_nonfinite")==0 &&
          !engine.geometryManifest.value("truncated").toBool(),
          "no primitive was dropped or truncated");
    check(engine.haveState && engine.geometryGeneration==engine.stateGeneration,
          "the snapshot belongs to the published state's generation");
    check(facets==engine.stateValues.value("counts").toObject()
              .value("facets").toString().toULongLong(),
          "the linear soapfilm capture emits one primitive per engine facet");
    const auto firstRevision=engine.geometryRevision;
    const auto firstFacets=facets;
    check(run("r"),"refine completes");
    check(wait([&] { return engine.geometryRevision>firstRevision; }),
          "a mesh change publishes a new snapshot with a higher revision");
    check(count("facet_count")==4*firstFacets,
          "the refined capture has four primitives per original facet");
    check(static_cast<quint64>(engine.geometryBytes.size())==
              header+count("edge_count")*count("edge_record_bytes")+
              count("facet_count")*count("facet_record_bytes"),
          "the multi-chunk transaction joins to exactly its declared bytes");
    const auto beforeFailure=engine.geometryRevision;
    const auto snapshots=engine.geometrySnapshots;
    // A show expression that divides by zero on facet 3 raises a recoverable
    // error inside graphgen with the capture backend installed.
    shell.input->setFocus(); shell.input->setText("show facets where 1/(id-3) > 0");
    QTest::keyClick(shell.input,Qt::Key_Return);
    check(wait([&] { return engine.ready; }),"the induced capture failure recovers");
    check(engine.geometrySnapshots==snapshots && engine.geometryRevision==beforeFailure,
          "a failed capture publishes no snapshot at all");
    // stderr is a separate transcript channel and arrives on its own read
    // notification, so this waits for the bytes rather than sampling them the
    // instant the engine reaches its boundary. The assertion is unchanged:
    // the recoverable error must reach the transcript.
    check(wait([&] { return engine.stderrBytes.contains("Division by zero"); }),
          "the recoverable error reached the transcript");
    check(run("show facets where 1"),"a valid show expression completes");
    check(run("print 31416"),"a later command still works");
    check(wait([&] { return engine.stdoutBytes.contains("31416"); }),
          "its output reached the transcript");
    check(wait([&] { return engine.geometryRevision>beforeFailure; }),
          "capture resumes after the failure");
    QTest::qWait(400);
    shell.screen()->grabWindow(shell.winId()).save(directory+"/window.png");
    for(const auto &pair : {qMakePair("stdout.txt",engine.stdoutBytes),
                            qMakePair("stderr.txt",engine.stderrBytes)}) {
        QFile file(directory+"/"+pair.first);
        if(file.open(QIODevice::WriteOnly)) file.write(pair.second);
    }
    QFile events(directory+"/events.jsonl");
    check(engine.traceComplete(),"complete event trace");
    if(events.open(QIODevice::WriteOnly)) events.write((engine.records.join('\n')+"\n").toUtf8());
    QFile snapshot(directory+"/geometry.bin");
    if(snapshot.open(QIODevice::WriteOnly)) snapshot.write(engine.geometryBytes);
    QFile manifestFile(directory+"/geometry-manifest.json");
    if(manifestFile.open(QIODevice::WriteOnly))
        manifestFile.write(QJsonDocument(engine.geometryManifest).toJson());
    shell.close();
    check(wait([&] { return engine.finished; }),"clean shutdown and child exit");
    log<<"RESULT "<<(passed?"PASS":"FAIL")<<'\n'; return passed?0:1;
}
int verifyStartupFailure(Shell &shell,Engine &engine,const QString &directory)
{
    QDir().mkpath(directory); QFile checks(directory+"/checks.txt");
    if(!checks.open(QIODevice::WriteOnly|QIODevice::Text)) return 2;
    QTextStream log(&checks);
    QElapsedTimer timer; timer.start();
    while(!engine.failed && timer.elapsed()<6000) QTest::qWait(20);
    const bool pass=engine.failed && shell.isVisible() &&
        shell.findChild<QAction *>("restartEngineAction") &&
        shell.findChild<QAction *>("stopAction") && shell.input->isEnabled();
    log<<(pass?"PASS":"FAIL")<<" startup failure leaves visible GUI and recovery controls\n";
    shell.screen()->grabWindow(shell.winId()).save(directory+"/window.png");
    log<<"RESULT "<<(pass?"PASS":"FAIL")<<'\n';
    return pass?0:1;
}
int verifyWorkerCrash(Shell &shell,Engine &engine,const QString &directory)
{
    QDir().mkpath(directory); QFile checks(directory+"/checks.txt");
    if(!checks.open(QIODevice::WriteOnly|QIODevice::Text)) return 2;
    QTextStream log(&checks); bool passed=true;
    auto check=[&](bool ok,const QString &name) {
        log<<(ok?"PASS ":"FAIL ")<<name<<'\n'; log.flush(); passed&=ok;
    };
    auto wait=[&](auto condition) {
        QElapsedTimer timer; timer.start();
        while(!condition() && timer.elapsed()<10000) QTest::qWait(20);
        return condition();
    };
    check(wait([&] { return engine.ready; }),"real worker starts");
    // FIX-079 (I3): a whole-program Run is executing when the worker dies.
    // ModelHistory::idle() is private; the route checks what it exposes.
    auto historySettled=[&] { return shell.modelHistory && !shell.modelHistory->locked() &&
        !shell.modelHistory->settling() && shell.engine->ready && !shell.engine->busy(); };
    auto runText=[&](const QByteArray &text,QString *why) {
        Authoring::ProgramEditor editor;
        return editor.openText(text,why) && shell.programRunner->run(editor.program(),why);
    };
    QString why;
    const bool longRun=runText("while 1 do { g 1 };\n",&why);
    if(!longRun) log<<"NOTE long run: "<<why<<'\n';
    check(longRun && wait([&] { return shell.programRunner->runPending() && engine.busy(); }),
          "a long program Run executes in the worker");
    const int runsBefore=int(shell.programRunner->runs.size());
#ifdef Q_OS_WIN
    HANDLE child=OpenProcess(PROCESS_TERMINATE,FALSE,static_cast<DWORD>(engine.childProcessId()));
    const bool killed=child && TerminateProcess(child,77);
    if(child) CloseHandle(child);
    check(killed,"worker forcibly crashes in native Windows process");
#else
    check(false,"native Windows worker crash required");
#endif
    check(wait([&] { return engine.failed && engine.finished; }) && shell.isVisible(),
          "crash marks old session failed and leaves GUI visible");
    check(!shell.programRunner->running() && !shell.programRunner->runs.isEmpty() &&
          shell.programRunner->runs.last().outcome=="interrupted" &&
          shell.programRunner->status.contains("interrupted"),
          "the crash settles the Run once as interrupted");
    log<<"NOTE runner status: "<<shell.programRunner->status<<'\n';
    auto restart=shell.findChild<QAction *>("restartEngineAction");
    check(restart!=nullptr,"fresh-session restart action present");
    if(restart) restart->trigger();
    check(wait([&] { return shell.engine!=&engine && shell.engine->ready; }),
          "fresh isolated worker reaches READY_MAIN");
    shell.input->setText("print 98760"); QTest::keyClick(shell.input,Qt::Key_Return);
    check(wait([&] { return shell.engine->ready && shell.engine->stdoutBytes.contains("98760"); }),
          "valid command works in new session");
    check(shell.programRunner->runs.size()==runsBefore &&
          shell.programRunner->runs.last().outcome=="interrupted",
          "the new session does not complete the old Run");
    // The new session can run a program, and History becomes ready.
    why.clear();
    const bool next=wait([&] { return historySettled(); }) &&
                    runText("print 98761;\n",&why) &&
                    wait([&] { return !shell.programRunner->running(); });
    log<<"NOTE second run: ok="<<next<<" why="<<why<<" outcome="<<(shell.programRunner->runs.isEmpty()?QString():shell.programRunner->runs.last().outcome)<<" status="<<shell.programRunner->status<<'\n';
    check(next && shell.programRunner->runs.last().outcome=="ok" &&
          wait([&] { return shell.engine->stdoutBytes.contains("98761"); }),"the new session runs a program to completion");
    check(wait([&] { return historySettled(); }),"History becomes ready in the new session");
    // A Run queued behind its pre-run checkpoint is not sent to a replacement engine.
    const int runsQueued=int(shell.programRunner->runs.size());
    shell.programRunner->checkpointFirst=true;
    why.clear();
    const bool queued=runText("print 98762;\n",&why) && shell.programRunner->running() &&
                      !shell.programRunner->runPending();
    if(!queued) log<<"NOTE queued run: "<<why<<'\n';
    check(queued,"a checkpoint-first Run waits for its checkpoint");
    auto *queuedEngine=shell.engine;
    // The Restart action asks first while the engine is live; its relaunch is the same call.
    if(shell.relaunchRequested) shell.relaunchRequested(shell.engine->options,shell.loadedModelPath);
    check(wait([&] { return shell.engine!=queuedEngine && shell.engine->ready; }),
          "restart while the Run waits for its checkpoint");
    check(!shell.programRunner->running() && shell.programRunner->status.startsWith("Not run"),
          "the queued Run is cancelled by the restart");
    log<<"NOTE runner status: "<<shell.programRunner->status<<'\n';
    QTest::qWait(2000);
    check(shell.programRunner->runs.size()==runsQueued && !shell.engine->stdoutBytes.contains("98762"),
          "no queued Run reaches the new session");
    shell.programRunner->checkpointFirst=false;
    // Idle wakeups return to baseline: nothing holds the 100 ms workflow wake.
    check(wait([&] { return historySettled() &&
                            (!shell.workflowWake->isActive() || shell.workflowWake->interval()>100); }),
          "workflow wakeups return to baseline");
    log<<"NOTE wake active="<<shell.workflowWake->isActive()<<" interval="<<shell.workflowWake->interval()<<'\n';
    shell.screen()->grabWindow(shell.winId()).save(directory+"/window.png");
    shell.close(); check(wait([&] { return shell.engine->finished; }),"new worker closes cleanly");
    log<<"RESULT "<<(passed?"PASS":"FAIL")<<'\n'; return passed?0:1;
}
