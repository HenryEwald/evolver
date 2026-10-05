// V13 acceptance gate: author/run integration.
//
// Through the real docks and a real engine:
//   1. a closed cube is built with the Author dock's widgets, saved as a .fe
//      file and applied; a new document never replaces unsaved author edits;
//   2. a custom evolution program is built with the Program dock's widgets
//      (a procedure with a parameter, calls, an iteration, a refine, reports)
//      and Checked in a disposable engine;
//   3. Run is explicit: it is refused until the simulation holds the Author
//      model as it is now;
//   4. Stop ends a whole program: with the pre-run checkpoint taken, a long
//      iteration is stopped, the rest of the program does not run and the
//      stop maps to its block (engine 2073, D-076); the pre-V13 engine is
//      measured to run the rest;
//   5. the pre-run checkpoint restores the surface; the simulation then holds
//      a snapshot, and nothing reconstructs a generator from it;
//   6. a runtime error in a Run maps to the inner block and its text line;
//   7. after a fresh Apply the program runs, typed console commands are mixed
//      in (one calls the program's procedure and fails inside it: the error
//      selects the procedure's block), history is imported into the program
//      and the edited program runs again;
//   8. unsaved programs are never replaced silently;
//   9. the model and program are saved as .fe/.cmd with a session script, and
//      the plain CLI reproduces the session's output exactly.
#include "authoring/editordocument.h"
#include "authoring/programdocument.h"
#include "actions.h"
#include "engine.h"
#include "programs.h"
#include "shell.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDir>
#include <QDockWidget>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QItemSelectionModel>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPlainTextEdit>
#include <QProcess>
#include <QPushButton>
#include <QRegularExpression>
#include <QTableWidget>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextStream>
#include <QtTest/QTest>
#include <cmath>

using namespace Authoring;

namespace {

// The lines a session prints that the CLI must reproduce: the program's and
// the typed commands' reports, every iteration line and the refine summary.
QStringList sessionLines(const QByteArray &bytes)
{
    static const QRegularExpression iteration("^\\s*\\d+\\.\\s+(area|energy|length):");
    QStringList lines;
    for(auto line: QString::fromUtf8(bytes).replace("\r\n","\n").split('\n')) {
        line=line.trimmed();
        for(const auto &prompt: {QStringLiteral("Enter command:"),QStringLiteral("more>")})
            while(line.startsWith(prompt)) line=line.mid(prompt.size()).trimmed();
        if(line.startsWith("V13 ") || iteration.match(line).hasMatch() || line.startsWith("Vertices:"))
            lines<<line;
    }
    return lines;
}

}

int verifyIntegration(Shell &shell,Engine &active,const QString &engineExecutable,const QString &directory)
{
    QDir().mkpath(directory);
    QFile checks(QDir(directory).filePath("checks.txt"));
    if(!checks.open(QIODevice::WriteOnly|QIODevice::Text)) return 2;
    QTextStream log(&checks);
    bool passed=true; int count=0;
    auto check=[&](bool ok,const QString &name) {
        ++count; log<<(ok?"PASS ":"FAIL ")<<name<<'\n'; log.flush(); passed&=ok;
    };
    auto wait=[&](auto condition,int timeout=60000) {
        QElapsedTimer elapsed; elapsed.start();
        while(!condition() && elapsed.elapsed()<timeout) QTest::qWait(20);
        return condition();
    };
    auto click=[&](QPushButton *button) { QTest::mouseClick(button,Qt::LeftButton); QTest::qWait(10); };
    const QDir root(active.workingDirectory().isEmpty()?QDir::currentPath():active.workingDirectory());
    auto readPath=[&](const QString &path) {
        QFile file(QDir::isAbsolutePath(path)?path:root.filePath(path));
        return file.open(QIODevice::ReadOnly)?file.readAll():QByteArray();
    };
    auto save=[&](const QString &name,const QByteArray &bytes) {
        QFile file(QDir(directory).filePath(name));
        return file.open(QIODevice::WriteOnly) && file.write(bytes)==bytes.size();
    };
    auto evidence=[&](const QString &name) { return QDir(directory).absoluteFilePath(name); };
    // The history record a dispatch made has an outcome once the engine
    // finished it; the engine is then ready again.
    auto finished=[&](int record,int timeout=180000) {
        return wait([&] {
            return record>=0 && record<shell.historyRecords.size() &&
                   shell.historyRecords[record].outcome!="sent" && active.ready && !active.busy();
        },timeout);
    };
    ProgramPanel *panel=nullptr;
    auto lastRun=[&]() { return !panel || panel->runs.isEmpty()?ProgramPanel::ProgramRun():panel->runs.last(); };
    auto type=[&](const QString &command) {
        shell.input->setFocus();
        shell.input->setText(command);
        const int before=int(shell.historyRecords.size());
        QTest::keyClick(shell.input,Qt::Key_Return);
        return int(shell.historyRecords.size())>before?before:-1;
    };

    // ---- 0. prerequisite and set-up ----------------------------------------------------
    check(readPath("planning/gui/validation/V12-native/checks.txt").contains("RESULT PASS"),
          "prerequisite V12 gate evidence records RESULT PASS");
    check(wait([&] { return active.ready && active.haveState; }),"active simulation reaches a ready boundary");
    shell.autosaveEnabled=false;
    shell.checkpointRoot=evidence("checkpoints");
    QDir(evidence("checkpoints")).removeRecursively();
    QDir(evidence("cli")).removeRecursively();
    QDir().mkpath(evidence("cli"));
    QStringList asked;
    bool discard=false;
    shell.confirmDiscard=[&](const QString &what) { asked<<what; return discard; };

    shell.setAuthorMode(true);
    panel=shell.programPanel;
    auto *author=shell.authorDocument;
    check(panel && author && panel->transitions && panel->applyModel && panel->stop && panel->checkpointFirst &&
          panel->restoreCheckpoint && panel->importHistoryButton && panel->importSelectedHistory && panel->saveCli &&
          shell.findChild<QPushButton *>("authorSaveModel"),
          "the Program dock carries the V13 controls (transitions line, Apply Author model, Stop program, Checkpoint "
          "before Run, Restore pre-run checkpoint, the two history imports, Save .fe + .cmd for CLI) and the Author "
          "dock a Save model .fe button");

    // ---- 1. a closed cube with the Author dock's widgets ------------------------------------
    shell.authorDock->raise();
    QTest::qWait(50);
    auto *templates=shell.findChild<QComboBox *>("authorTemplate");
    templates->setCurrentText("Cube wireframe");
    click(shell.findChild<QPushButton *>("authorUseTemplate"));
    check(author->model().vertices.size()==8 && author->model().edges.size()==12 && !author->isDirty(),
          "Use template gives the cube wireframe: 8 vertices, 12 edges, nothing unsaved");
    auto selectRows=[&](QTableWidget *table,const QList<int> &rows) {
        table->clearSelection();
        for(int row: rows)
            table->selectionModel()->select(table->model()->index(row,0),
                                            QItemSelectionModel::Select|QItemSelectionModel::Rows);
        QTest::qWait(10);
    };
    const QList<QList<int>> faces={{0,1,2,3},{4,5,6,7},{0,9,4,8},{1,10,5,9},{2,11,6,10},{3,8,7,11}};
    for(const auto &face: faces) {
        selectRows(shell.authorEdgeTable,face);
        click(shell.findChild<QPushButton *>("authorMakeFacet"));
    }
    selectRows(shell.authorFacetTable,{0});
    click(shell.findChild<QPushButton *>("authorReverseFacet"));
    selectRows(shell.authorFacetTable,{0,1,2,3,4,5});
    shell.findChild<QLineEdit *>("authorBodyVolume")->setText("1");
    click(shell.findChild<QPushButton *>("authorMakeBody"));
    check(author->model().facets.size()==6 && author->model().bodies.size()==1 && author->report().valid &&
          author->model().bodies[0].targetVolume==std::optional<QString>("1") && author->isDirty(),
          "six facets from edge-row selections, one reversed, and a body with target volume 1 from the facet rows: "
          "a valid closed cube, modified and not saved");

    const auto beforeGuard=author->source();
    click(shell.findChild<QPushButton *>("authorUseTemplate"));
    check(asked.size()==1 && asked[0].contains("Author model document") && author->source()==beforeGuard,
          "Use template on the unsaved cube asks first; answered No, the document is unchanged");

    // Run before Apply: the program is checked against the Author model.
    const auto modelPath=evidence("v13-model.fe");
    QFile::remove(modelPath);
    QString why;
    check(shell.saveAuthorModel(modelPath,&why) && !author->isDirty() && author->savedModelPath()==modelPath &&
          readPath(modelPath)==author->source(),
          "Save model .fe writes the document's exact source and makes it the saved baseline");

    // ---- 2. the custom program with the Program dock's widgets ----------------------------------
    shell.programDock->raise();
    QTest::qWait(50);
    auto &editor=panel->editor;
    const auto &doc=[&]() -> const ProgramDocument & { return editor.program(); };
    auto kind=[&](const QString &which) { panel->blockKind->setCurrentIndex(panel->blockKind->findData(which)); };
    auto place=[&](const QString &where) { panel->insertWhere->setCurrentIndex(panel->insertWhere->findData(where)); };
    auto select=[&](const AuthorId &id) { panel->selectBlock(id); QTest::qWait(10); };
    auto combo=[&](QComboBox *box,const QString &data) { box->setCurrentIndex(box->findData(data)); };
    auto add=[&](const QString &where)->AuthorId {
        place(where);
        const int before=editor.historyCursor();
        click(panel->addBlock);
        if(editor.historyCursor()!=before+1 || !panel->status->text().startsWith("Added")) {
            log<<"add refused: "<<panel->status->text()<<'\n';
            return AuthorId();
        }
        return panel->selectedBlock();
    };
    auto goBlock=[&](const QString &count) {
        kind("action");
        panel->actionChoice->setCurrentIndex(panel->actionChoice->findData("evolve.go"));
        auto *form=panel->editActionArguments();
        QTest::qWait(30);
        if(!form) return;
        form->setValue("count",count);
        click(form->findChild<QPushButton *>("runButton"));
    };
    click(panel->newProgram);
    kind("define_array"); panel->variableName->setCurrentText("errarr"); combo(panel->dataType,"real");
    panel->dimensions->setPlainText("2");
    const auto idArray=add("after");
    kind("procedure"); panel->callableName->setText("relax");
    for(int guard=0;panel->parameterList->count()>0 && guard<20;++guard) {
        panel->parameterList->setCurrentRow(0); click(panel->removeParameter);
    }
    combo(panel->parameterType,"integer"); panel->parameterName->setText("nn"); click(panel->addParameter);
    log<<"parameter: "<<panel->status->text()<<'\n';
    const auto idRelax=add("after");
    kind("assignment"); panel->variableName->setCurrentText("errarr"); panel->assignOperator->setCurrentText(":=");
    panel->expression->setText("nn"); panel->indices->setPlainText("nn");
    const auto idGuardElement=add("body");
    goBlock("5");
    const auto idRelaxGo=add("after");
    kind("printf"); panel->format->setText("V13 relax %d %.15g\\n"); panel->values->setPlainText("nn\ntotal_energy");
    const auto idRelaxReport=add("after");
    const auto relaxEntity=doc().find(idRelax)?doc().find(idRelax)->variable:AuthorId();
    select(idRelax);
    kind("call"); combo(panel->callTarget,relaxEntity); panel->callArguments->setPlainText("1");
    const auto idCall1=add("after");
    kind("action"); panel->actionChoice->setCurrentIndex(panel->actionChoice->findData("mesh.refine"));
    const auto idRefine=add("after");
    kind("call"); combo(panel->callTarget,relaxEntity); panel->callArguments->setPlainText("2");
    const auto idCall2=add("after");
    kind("printf"); panel->format->setText("V13 final %.15g %.15g\\n"); panel->values->setPlainText("total_energy\ntotal_area");
    const auto idFinal=add("after");
    QString error;
    const auto p1=editor.source();
    log<<"P1 text:\n"<<QString::fromUtf8(p1)<<"\n";
    check(!idArray.isEmpty() && !idRelax.isEmpty() && !idGuardElement.isEmpty() && !idRelaxGo.isEmpty() &&
          !idRelaxReport.isEmpty() && !idCall1.isEmpty() && !idRefine.isEmpty() && !idCall2.isEmpty() &&
          !idFinal.isEmpty() && doc().label(idGuardElement)=="2.1" && doc().label(idRelaxGo)=="2.2" &&
          doc().label(idCall2)=="5" &&
          doc().statementSource(*doc().find(idRelax),&error)=="procedure relax ( integer nn ) {" &&
          doc().statementSource(*doc().find(idGuardElement),&error)=="errarr[nn] := nn" &&
          doc().statementSource(*doc().find(idCall1),&error)=="relax(1)" &&
          !ProgramDocument::hasErrors(doc().validate(editor.modelParameters,editor.engineSymbols)),
          "the custom program is built with dock gestures: define errarr real[2]; procedure relax ( integer nn ) "
          "{ errarr[nn] := nn; go 5; printf } (2.1-2.3); relax(1); refine; relax(2); a final report - no errors");
    save("v13-program-P1.cmd",p1);

    combo(panel->checkModel,"author");
    click(panel->check);
    check(wait([&] { return panel->checkFinished && !panel->validation; },120000) && panel->checkAccepted,
          "Check runs the Author model with this program as its read section in a disposable engine: accepted");
    QString runWhy;
    const bool refusedBeforeApply=!panel->runProgram(&runWhy);
    check(refusedBeforeApply && runWhy.contains("Apply the Author model first") && panel->runs.isEmpty(),
          "Run before Apply is refused: "+runWhy);

    // ---- 3. Apply ------------------------------------------------------------------------------
    const auto generationBefore=active.stateGeneration;
    click(panel->applyModel);
    wait([&] { return !shell.authorValidation && active.stateGeneration>generationBefore && active.ready; },120000);
    QTest::qWait(200);
    log<<"apply: origin "<<int(shell.modelOrigin)<<" loaded "<<shell.loadedModelPath<<" matches "
       <<author->appliedMatchesDocument()<<" bytes "<<(shell.modelLoadBytes==author->source())
       <<" transitions "<<panel->transitions->text()<<'\n';
    check(wait([&] { return !shell.authorValidation && active.stateGeneration>generationBefore && active.ready &&
                            shell.modelOrigin==Shell::ModelOrigin::Author; },120000) &&
          QFileInfo(shell.loadedModelPath).absoluteFilePath()==QFileInfo(modelPath).absoluteFilePath() &&
          author->appliedMatchesDocument() && shell.modelLoadBytes==author->source() &&
          panel->transitions->text().contains("holds it as it is now"),
          "Apply Author model validates, then loads the saved .fe itself (History names that file); the "
          "transitions line says the simulation holds the document as it is now");
    check(std::fabs(active.stateValues.value("total_energy").toString().toDouble()-6.0)<1e-12,
          "the applied cube starts at energy 6 within 1e-12");

    // ---- 4. Stop ends the whole program ------------------------------------------------------------
    // The same program with a long quiet iteration first, typed into the text pane.
    {
        QTextCursor cursor(panel->sourceView->document());
        cursor.movePosition(QTextCursor::Start);
        cursor.insertText("quietgo on\ng 1000000\n");
        QTest::qWait(400);
    }
    click(panel->applyTextButton);
    check(!panel->textPending() && doc().statements.size()==8,
          "two lines typed at the top of the text pane and applied: quietgo on and g 1000000 are blocks 1 and 2");
    panel->checkpointFirst->setChecked(true);
    const auto stdoutBeforeStop=active.stdoutBytes.size();
    click(panel->run);
    check(panel->awaitingCheckpoint || panel->runPending(),
          "Run with Checkpoint before Run writes a checkpoint first");
    check(wait([&] { return panel->runPending() && active.busy(); },60000) &&
          Shell::readCheckpoint(lastRun().checkpoint).valid,
          "the checkpoint validates and then the whole program is sent");
    QTest::qWait(1500);
    const bool stillRunning=panel->runPending() && active.busy();
    click(panel->stop);
    const int stopRecord=lastRun().record;
    check(stillRunning && finished(stopRecord,60000) && lastRun().outcome=="cancelled",
          "Stop program during the long iteration: the engine finishes the Run as cancelled");
    const auto afterStop=active.stdoutBytes.mid(stdoutBeforeStop);
    const auto stopMap=panel->mapped.isEmpty()?ProgramPanel::MappedDiagnostic():panel->mapped.last();
    log<<"stop: code "<<stopMap.code<<" label "<<stopMap.location.label<<" line "<<stopMap.line<<" text line "
       <<stopMap.textLine<<" selected "<<doc().label(panel->selectedBlock())<<" cursor block "
       <<panel->sourceView->textCursor().blockNumber()<<" status "<<panel->runStatus->text()<<" relax printed "
       <<afterStop.contains("V13 relax")<<'\n';
    check(!afterStop.contains("V13 relax") && !afterStop.contains("V13 final") && stopMap.code=="2073" &&
          stopMap.location.label=="2" && panel->selectedBlock()==doc().statements.value(1).authorId &&
          stopMap.textLine==2 && panel->sourceView->textCursor().blockNumber()==1 &&
          panel->sourceView->textCursor().selectedText()=="g 1000000" &&
          panel->runStatus->text().startsWith("Stopped: the engine ended the program in block 2 (line 2)"),
          QString("the rest of the program does not run (no V13 report printed); the stop is engine 2073, which "
                  "names line %1 (the parser had read ahead); it maps to block 2, which is selected with its line "
                  "'g 1000000' in the text pane").arg(stopMap.line));
    // The engine rule, measured: the pre-V13 engine (BREAKREPEAT only) runs the rest of the file.
    {
        QFile probe(evidence("v13-stop-probe.cmd"));
        probe.open(QIODevice::WriteOnly);
        probe.write("quietgo on\ng 1000000\nprintf \"V13 after stop\\n\"\nquietgo off\n");
        probe.close();
        auto measure=[&](const QString &executable,QByteArray *out,QStringList *codes) {
            Engine engine(nullptr);
            engine.launch(executable,root.filePath("fe/cube.fe"),root.absolutePath());
            if(!wait([&] { return (engine.ready && engine.haveState) || engine.failed; }) || engine.failed) return false;
            const auto start=engine.stdoutBytes.size();
            const int diagnostics=engine.diagnostics.size();
            engine.submit("read "+Actions::quoteString(evidence("v13-stop-probe.cmd")));
            wait([&] { return engine.busy(); },10000);
            QTest::qWait(1000);
            engine.cancel();
            const bool done=wait([&] { return engine.ready && !engine.busy(); },60000);
            QTest::qWait(300);
            *out=engine.stdoutBytes.mid(start);
            for(int i=diagnostics;i<engine.diagnostics.size();++i) *codes<<engine.diagnostics[i].code;
            engine.stop(); wait([&] { return engine.finished; },10000);
            return done;
        };
        QByteArray out; QStringList codes;
        const bool done=measure(engineExecutable,&out,&codes);
        log<<"V13 engine stop probe codes "<<codes.join(',')<<" after-stop printed "<<out.contains("V13 after stop")<<'\n';
        check(done && !out.contains("V13 after stop") && codes.contains("2073"),
              "measured, V13 engine: Stop during a read command file ends the file (2073); the next line does not run");
        const auto previous=qEnvironmentVariable("EVOLVER_PRE_V13_ENGINE");
        if(QFileInfo(previous).isFile()) {
            QByteArray before; QStringList beforeCodes;
            const bool ran=measure(previous,&before,&beforeCodes);
            log<<"pre-V13 engine stop probe codes "<<beforeCodes.join(',')<<" after-stop printed "
               <<before.contains("V13 after stop")<<'\n';
            check(ran && before.contains("V13 after stop") && !beforeCodes.contains("2073"),
                  "measured, pre-V13 engine: the same Stop broke only the iteration and the file ran on");
        } else log<<"pre-V13 engine not given (EVOLVER_PRE_V13_ENGINE); not measured\n";
    }

    // ---- 5. restore the pre-run checkpoint ------------------------------------------------------------
    const auto checkpoint=Shell::readCheckpoint(panel->lastRunCheckpoint);
    check(checkpoint.valid && std::fabs(checkpoint.energy.toDouble()-6.0)<1e-12,
          "the pre-run checkpoint is valid and recorded energy 6 (the applied cube before the Run)");
    click(panel->restoreCheckpoint);
    check(wait([&] { return !shell.restorePending && active.ready; },120000) && shell.restoreReport.loaded &&
          shell.restoreReport.withinFidelity && shell.modelOrigin==Shell::ModelOrigin::Snapshot &&
          std::fabs(active.stateValues.value("total_energy").toString().toDouble()-6.0)<1e-12,
          "Restore pre-run checkpoint reloads the surface: energy 6 within 1e-12 and within the checkpoint fidelity; "
          "the simulation now holds a snapshot");
    check(panel->transitions->text().contains("snapshot of an evolved surface"),
          "the transitions line says the simulation holds a snapshot, not a generator");
    QStringList written;
    const bool savedOnSnapshot=panel->saveForCli(evidence("cli"),"v13",false,&why,&written);
    check(!savedOnSnapshot && why.contains("not reconstructed") &&
          written.isEmpty() && QDir(evidence("cli")).entryList(QDir::Files).isEmpty(),
          "Save for CLI is refused while the simulation holds a snapshot; nothing is written: "+why);
    QString readWhy;
    const auto beforeReadSection=editor.source();
    check(!panel->importReadSection(&readWhy) && readWhy.contains("snapshot") && editor.source()==beforeReadSection,
          "Import read section is refused for a snapshot; the program is unchanged");
    const bool refusedOnSnapshot=!panel->runProgram(&runWhy);
    check(refusedOnSnapshot && runWhy.contains("snapshot"),
          "a Run checked against the Author model is refused on the snapshot: "+runWhy);

    // ---- 6. a runtime error in a Run maps to its inner block ----------------------------------------------
    click(panel->undo);
    check(editor.source()==p1,"Program Undo removes the two typed lines: the exact P1 text again");
    panel->checkpointFirst->setChecked(false);
    // D-162: replay the validated checkpoint-to-dispatch boundary, then use
    // the production Stop control before the queued callback can run.
    const int queuedRuns=panel->runs.size();
    panel->pendingRunCheckpoint=panel->lastRunCheckpoint;panel->awaitingCheckpoint=true;
    panel->pump();panel->refresh();
    check(panel->awaitingCheckpoint&&panel->checkpointRunQueued,"validated checkpoint stays waiting until queued Program dispatch");
    panel->stop->click();QTest::qWait(100);
    check(!panel->awaitingCheckpoint&&!panel->checkpointRunQueued&&panel->runs.size()==queuedRuns&&!active.busy(),"Stop cancels queued Program dispatch without starting a run");
    combo(panel->checkModel,"loaded");
    select(doc().statements.last().authorId);
    kind("call"); combo(panel->callTarget,relaxEntity); panel->callArguments->setPlainText("3");
    const auto idBadCall=add("after");
    const int errorRun=int(panel->runs.size());
    log<<"bad call block "<<doc().label(idBadCall)<<" ready "<<active.ready<<" busy "<<active.busy()<<'\n';
    runWhy.clear();
    check(panel->runProgram(&runWhy) && wait([&] { return panel->runs.size()>errorRun && !panel->runPending(); },
                                             180000) && lastRun().outcome=="error",
          "a Run that calls relax(3) ends in an engine error");
    const auto runMap=panel->mapped.isEmpty()?ProgramPanel::MappedDiagnostic():panel->mapped.last();
    int guardLine=0;
    for(const auto &span: editor.emission().spans) if(span.authorId==idGuardElement) guardLine=span.line;
    check(runMap.origin=="run" && runMap.code=="2046" && runMap.location.statement==idGuardElement &&
          panel->selectedBlock()==idGuardElement && guardLine>0 && runMap.textLine==guardLine &&
          panel->sourceView->textCursor().blockNumber()==guardLine-1 &&
          panel->sourceView->textCursor().selectedText().trimmed().startsWith("errarr[nn] := nn"),
          QString("the error (2046) maps to block %1, errarr[nn] := nn inside relax, which is selected with its text "
                  "line %2").arg(runMap.location.label).arg(guardLine));
    // Choosing it again from the problem list navigates the same way.
    select(idCall1);
    for(int i=0;i<panel->problems->count();++i)
        if(panel->problems->item(i)->text().contains("engine error 2046")) {
            QTest::mouseClick(panel->problems->viewport(),Qt::LeftButton,{},
                              panel->problems->visualItemRect(panel->problems->item(i)).center());
            break;
        }
    QTest::qWait(50);
    check(panel->selectedBlock()==idGuardElement && panel->sourceView->textCursor().blockNumber()==guardLine-1,
          "a click on the engine error in the problem list selects the block and its text line again");
    // Undo the call: the visual program returns with its AuthorIds.
    click(panel->undo);
    check(editor.source()==p1 && doc().find(idGuardElement) && doc().find(idCall1),
          "Program Undo returns the exact P1 text with its AuthorIds");

    // ---- 7. a fresh Apply, the Run, typed commands, history import -------------------------------------------
    log<<"error run: "<<runWhy<<" runs "<<panel->runs.size()<<" outcome "<<lastRun().outcome<<" mapped "
       <<panel->mapped.size()<<'\n';
    const int quiet=type("quietgo off");
    log<<"quiet record "<<quiet<<" outcome "<<(quiet>=0?shell.historyRecords[quiet].outcome:QString())<<'\n';
    check(quiet>=0 && finished(quiet),"quietgo off is typed before the session (it follows the long quiet Run)");
    combo(panel->checkModel,"author");
    const auto generationScratch=active.stateGeneration;
    click(panel->applyModel);
    check(wait([&] { return !shell.authorValidation && active.stateGeneration>generationScratch && active.ready &&
                            shell.modelOrigin==Shell::ModelOrigin::Author; },120000),
          "Apply Author model again: the simulation holds the Author document's saved .fe");
    const auto sessionStdout=active.stdoutBytes.size();
    const int sessionRecord=shell.modelLoadRecord;
    runWhy.clear();
    const bool ranP1=panel->runProgram(&runWhy);
    check(ranP1 && finished(lastRun().record) && lastRun().outcome=="ok" &&
          panel->runStatus->text().startsWith("Run finished"),
          "Run P1: the simulation runs the whole program"+(runWhy.isEmpty()?QString():" - refused: "+runWhy));
    // stdout is its own channel (D-009): wait for the report, not the state.
    wait([&] { return active.stdoutBytes.mid(sessionStdout).contains("V13 final"); },10000);
    const auto run1=sessionLines(active.stdoutBytes.mid(sessionStdout));
    check(run1.filter(QRegularExpression("^V13 relax ")).size()==2 && run1.filter("V13 final").size()==1,
          "the program prints V13 relax 1, V13 relax 2 and V13 final");

    const int typed1=type("g 3");
    check(typed1>=0 && finished(typed1) && shell.historyRecords[typed1].outcome=="ok" &&
          shell.historyRecords[typed1].origin=="Console",
          "typed g 3 in the console runs in the same simulation");
    panel->mapped.clear();
    const int typed2=type("relax(3)");
    check(typed2>=0 && finished(typed2) && shell.historyRecords[typed2].outcome=="error",
          "typed relax(3) calls the program's procedure and fails in it");
    const auto callMap=panel->mapped.isEmpty()?ProgramPanel::MappedDiagnostic():panel->mapped.last();
    check(callMap.origin=="call" && callMap.code=="2046" && callMap.location.statement==idGuardElement &&
          panel->selectedBlock()==idGuardElement && panel->sourceView->textCursor().blockNumber()==guardLine-1,
          "the typed command's error maps into the program: block "+callMap.location.label+
          " (errarr[nn] := nn) is selected with its text line");
    const int typed3=type("printf \"V13 typed %.15g %.15g\\n\", total_energy, total_area");
    check(typed3>=0 && finished(typed3) && shell.historyRecords[typed3].outcome=="ok",
          "typed printf reports the energy after the typed commands");

    // History to program: the three typed rows are selected in History.
    shell.historyList->clearSelection();
    for(int i=0;i<shell.historyList->count();++i) {
        const auto record=shell.historyList->item(i)->data(Shell::historyRecordRole);
        if(record.isValid() && (record.toInt()==typed1 || record.toInt()==typed2 || record.toInt()==typed3))
            shell.historyList->item(i)->setSelected(true);
    }
    const auto idsBefore=[&] { QStringList ids; for(const auto &row: doc().rows()) ids<<row.statement->authorId; return ids; }();
    const int cursorBefore=editor.historyCursor();
    click(panel->importSelectedHistory);
    const auto idsAfter=[&] { QStringList ids; for(const auto &row: doc().rows()) ids<<row.statement->authorId; return ids; }();
    const auto p2=editor.source();
    log<<"import: cursor "<<editor.historyCursor()-cursorBefore<<" statements "<<doc().statements.size()
       <<" prefix "<<p2.startsWith(p1)<<" kept ids "<<(idsAfter.mid(0,idsBefore.size())==idsBefore)
       <<" status "<<panel->status->text()<<"\ntail: "<<QString::fromUtf8(p2.right(160))<<'\n';
    check(editor.historyCursor()==cursorBefore+1 && idsAfter.mid(0,idsBefore.size())==idsBefore &&
          doc().statements.size()==8 && p2.startsWith(p1) &&
          p2.endsWith("g 3\nprintf \"V13 typed %.15g %.15g\\n\", total_energy, total_area\n") &&
          panel->status->text().contains("skipped 1") && panel->status->text().contains("relax(3)"),
          "Import selected history appends g 3 and the typed printf as two blocks in one Program history entry; the "
          "earlier blocks keep their bytes and AuthorIds; relax(3) is skipped because the engine reported an error");
    save("v13-program-P2.cmd",p2);
    check(panel->runProgram(&runWhy) && finished(lastRun().record) && lastRun().outcome=="ok",
          "Run the program with its imported blocks");
    wait([&] { return active.stdoutBytes.mid(sessionStdout).count("V13 final")==2 &&
                      active.stdoutBytes.mid(sessionStdout).count("V13 typed")==2; },10000);
    const auto guiLines=sessionLines(active.stdoutBytes.mid(sessionStdout));
    save("gui-session-lines.txt",(guiLines.join('\n')+'\n').toUtf8());

    // ---- 8. unsaved programs are never replaced silently -----------------------------------------------------
    asked.clear();
    check(editor.modified(),"the program has unsaved changes");
    click(panel->newProgram);
    check(asked.size()==1 && asked[0].contains("not saved") && editor.source()==p2,
          "New program asks before replacing the unsaved program; answered No, nothing changes");
    check(panel->keepUnsavedProgram("another program document") && asked.size()==2,
          "Open, Open .cmd text and Import read section use the same question");

    // ---- 9. save .fe/.cmd for the CLI and reproduce ---------------------------------------------------------------
    written.clear();
    const bool saved=panel->saveForCli(evidence("cli"),"v13",false,&why,&written);
    const auto session=readPath(evidence("cli/v13-session.cmd"));
    log<<"session script:\n"<<QString::fromUtf8(session)<<"\n";
    check(saved && written.size()==4 && readPath(evidence("cli/v13.fe"))==author->source() &&
          readPath(evidence("cli/v13.cmd"))==p2 && readPath(evidence("cli/v13-run-1.cmd"))==p1 &&
          !editor.modified(),
          "Save .fe + .cmd for CLI writes v13.fe (the applied model, byte for byte), v13.cmd (the program), "
          "v13-run-1.cmd (what the first Run read) and v13-session.cmd; the program is saved");
    const auto body=QString::fromUtf8(session).split('\n').filter(QRegularExpression("^[^/]"));
    check(body==QStringList({"read \"v13-run-1.cmd\"","g 3",
                             "printf \"V13 typed %.15g %.15g\\n\", total_energy, total_area","read \"v13.cmd\""}) &&
          session.contains("// [not replayed: the engine reported an error] relax(3)") &&
          !session.contains(QDir::tempPath().toUtf8()) && !session.contains("quietgo") &&
          !session.contains("dump"),
          "the session script starts after the Apply: the first Run reads v13-run-1.cmd, the typed commands follow, "
          "the failed relax(3) is a comment, the last Run reads v13.cmd; no private path, nothing from before the "
          "Apply, no checkpoint dump");
    const bool savedAgain=panel->saveForCli(evidence("cli"),"v13",false,&why);
    check(!savedAgain && why.contains("already exists"),"saving again without consent is refused: "+why);
    Q_UNUSED(sessionRecord);

    auto cli=[&](const QStringList &options,QStringList *lines) {
        QProcess replay;
        auto environment=QProcessEnvironment::systemEnvironment();
        environment.insert("EVOLVERPATH",QDir::toNativeSeparators(root.filePath("fe"))+";"+
                                         QDir::toNativeSeparators(root.filePath("doc")));
        replay.setProcessEnvironment(environment);
        replay.setWorkingDirectory(evidence("cli"));
        replay.setProgram(root.filePath("bin/evolver.exe"));
        replay.setArguments(options+QStringList{"-f","v13-session.cmd","v13.fe"});
        replay.start();
        replay.closeWriteChannel();
        const bool done=replay.waitForFinished(180000);
        const auto out=replay.readAllStandardOutput();
        *lines=sessionLines(out);
        return done?out:QByteArray();
    };
    QStringList cliP1,cliPlain;
    const auto outP1=cli({"-p1"},&cliP1);
    const auto outPlain=cli({},&cliPlain);
    save("cli-native-p1.txt",outP1);
    save("cli-native.txt",outPlain);
    save("cli-native-p1-lines.txt",(cliP1.join('\n')+'\n').toUtf8());
    save("cli-native-lines.txt",(cliPlain.join('\n')+'\n').toUtf8());
    log<<"GUI session lines "<<guiLines.size()<<", CLI -p1 "<<cliP1.size()<<", CLI unthreaded "<<cliPlain.size()<<'\n';
    check(!outP1.isEmpty() && guiLines.size()>=20 && cliP1==guiLines,
          QString("the plain CLI (-p1, as the GUI's engine) reproduces the session from v13.fe and v13-session.cmd: "
                  "%1 lines identical (reports, iterations, refine)").arg(guiLines.size()));
    // Unthreaded, the engine's line search takes other steps near convergence
    // (measured in V12 too): the lines are compared field by field and the
    // largest relative difference of their numbers is recorded.
    static const QRegularExpression number("-?\\d+\\.\\d+(e[-+]?\\d+)?");
    double worst=0; bool sameShape=cliPlain.size()==guiLines.size();
    for(int i=0;sameShape && i<guiLines.size();++i) {
        auto a=guiLines[i],b=cliPlain[i];
        QString shapeA=a,shapeB=b;
        shapeA.replace(number,"#"); shapeB.replace(number,"#");
        sameShape&=shapeA==shapeB;
        auto ma=number.globalMatch(a),mb=number.globalMatch(b);
        QList<double> va,vb;
        while(ma.hasNext()) va<<ma.next().captured(0).toDouble();
        while(mb.hasNext()) vb<<mb.next().captured(0).toDouble();
        // The scale column is a step length, not a model value.
        const int values=a.contains("scale:")?int(va.size())-1:int(va.size());
        for(int k=0;k<values && k<vb.size();++k)
            if(std::fabs(va[k])>0) worst=qMax(worst,std::fabs(va[k]-vb[k])/std::fabs(va[k]));
    }
    log<<"unthreaded CLI vs GUI: identical "<<(cliPlain==guiLines)<<", largest relative difference of energies "
       <<QString::number(worst,'g',3)<<'\n';
    check(!outPlain.isEmpty() && sameShape && worst<1e-3,
          QString("unthreaded CLI: the same %1 lines in the same order; its energies differ from the threaded GUI "
                  "engine by at most %2 relative (engine threading, as measured in V12)")
              .arg(cliPlain.size()).arg(QString::number(worst,'g',3)));
    check(!outP1.contains("ERROR"),"the CLI replay reports no engine error");

    shell.programDock->raise();
    panel->refresh();
    QTest::qWait(200);
    check(shell.grab().save(evidence("v13-program-dock.png")),
          "the real window with the Program dock's session controls is captured as evidence");
    check(active.ready && !active.failed,"the active simulation is ready and live at the end");
    log<<"checks "<<count<<'\n'<<(passed?"RESULT PASS":"RESULT FAIL")<<'\n';
    log.flush();
    return passed?0:1;
}
