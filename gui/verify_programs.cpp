// V09 acceptance gate: program IR and emitter.
//
// An evolve/refine/report program is built through the real Program dock:
// operation blocks from the registry forms in block mode, assignments and
// reports whose expressions come from the V06 builder or checked text,
// variables created, renamed and read, blocks inserted, moved, deleted and
// restored with Program Undo/Redo.  Its deterministic `.cmd` and datafile
// read-section emissions are saved; the document persists as JSON and
// re-emits byte for byte.  Run sends the whole emitted file to the active
// simulation with the registry's `read` action; an independently handwritten
// command file runs in a separate real engine; Check runs the model with the
// program as its read section in a disposable engine.  Output is compared
// line by line after removing the prompt echo, so the results and their
// order are compared, not the spelling of the commands.  Engine errors in a
// run and in a check map to the block that caused them.
#include "authoring/programdocument.h"
#include "authoring/validation.h"
#include "actions.h"
#include "engine.h"
#include "verify_sync.h"
#include "expressions.h"
#include "programs.h"
#include "shell.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDir>
#include <QDockWidget>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QRegularExpression>
#include <QScrollArea>
#include <QTableWidget>
#include <QTextStream>
#include <QtTest/QTest>

using namespace Authoring;
using namespace Authoring::Expressions;

namespace {

// The engine echoes every line it reads from a command file or a read
// section after its prompt ("Enter command: ", "more> ").  Those lines are
// the source being read, not output; everything else is kept in order.
// After a refinement the engine also prints its process heap in use ("Total
// data memory: N bytes."), which depends on everything the process has
// allocated before (measured: 348462 in the active engine, 348518 in a fresh
// one, 341439 in a disposable one for the same surface).  It is an
// allocator statistic, not a result: its number is masked, its line and
// position are still compared.
QStringList programOutput(const QByteArray &bytes)
{
    static const QRegularExpression heap("^Total data memory: \\d+ bytes\\.$");
    QStringList lines;
    for(auto line: QString::fromUtf8(bytes).replace("\r\n","\n").split('\n')) {
        if(line.startsWith("Enter command:") || line.startsWith("more>")) continue;
        if(line.trimmed().isEmpty()) continue;
        if(heap.match(line).hasMatch()) line="Total data memory: <heap> bytes.";
        lines<<line;
    }
    return lines;
}

QString spanText(const ProgramEmission &emission,const AuthorId &id,const QString &role)
{
    for(const auto &span: emission.fields)
        if(span.authorId==id && span.role==role)
            return QString::fromUtf8(emission.source.mid(span.byteBegin,span.byteEnd-span.byteBegin));
    return QString();
}

int spanLine(const ProgramEmission &emission,const AuthorId &id,const QString &role)
{
    for(const auto &span: emission.spans) if(span.authorId==id && span.role==role) return span.line;
    return -1;
}

}

int verifyPrograms(Shell &shell,Engine &active,const QString &engineExecutable,const QString &directory)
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
    auto readFile=[&](const QString &path) {
        QFile file(root.filePath(path));
        return file.open(QIODevice::ReadOnly)?file.readAll():QByteArray();
    };
    auto save=[&](const QString &name,const QByteArray &bytes) {
        QFile file(QDir(directory).filePath(name));
        return file.open(QIODevice::WriteOnly) && file.write(bytes)==bytes.size();
    };

    // ---- 0. prerequisite and the active simulation -------------------------
    check(readFile("planning/gui/validation/V08-04-native/checks.txt").contains("RESULT PASS"),
          "prerequisite V08 phase gate (V08-04 evidence) records RESULT PASS");
    check(wait([&] { return active.ready && active.haveState; }),"active simulation reaches a ready boundary");
    check(shell.loadedModelPath.endsWith("fe/cube.fe"),"the active simulation loaded fe/cube.fe");
    const auto activePid=active.childProcessId();
    const auto activeGeneration=active.stateGeneration,activeRevision=active.stateRevision;

    shell.setAuthorMode(true);
    auto *panel=shell.programPanel;
    check(panel && shell.programDock && shell.programDock->isVisible() && panel->blocks && panel->addBlock &&
          panel->run && panel->check,
          "the Author workspace carries the Program dock: blocks, block form, variables, source, Check and Run");
    shell.programDock->raise();
    QTest::qWait(100);
    auto &editor=panel->editor;
    auto *expressions=shell.expressionPanel;
    auto kind=[&](const QString &which) { panel->blockKind->setCurrentIndex(panel->blockKind->findData(which)); };
    auto chooseAction=[&](const QString &id) { panel->actionChoice->setCurrentIndex(panel->actionChoice->findData(id)); };
    auto selectRow=[&](int row) { panel->blocks->setCurrentRow(row); QTest::qWait(10); };
    auto order=[&] {
        QStringList texts;
        QString error;
        for(const auto &s: editor.program().statements) texts<<editor.program().statementSource(s,&error);
        return texts;
    };

    click(panel->newProgram);
    check(editor.program().statements.isEmpty() && isAuthorId(editor.program().authorId) && !editor.canUndo(),
          "New program starts an empty document with a fresh AuthorId and no history");

    // ---- 1. the program through the widgets --------------------------------------
    // Block 1: go 5, from the registry form in block mode.
    kind("action"); chooseAction("evolve.go");
    auto *form=panel->editActionArguments();
    QTest::qWait(50);
    auto *useButton=form?form->findChild<QPushButton *>("runButton"):nullptr;
    auto *letter=form?form->findChild<QCheckBox *>("useCurrentDefinition"):nullptr;
    const bool formMode=form && form->blockMode() && useButton && useButton->text()=="Use in block" &&
                        letter && !letter->isVisible();
    form->setValue("count","5");
    const bool formPreview=form->findChild<QLabel *>("commandPreview")->text()=="Block emits:  go 5";
    click(useButton);
    check(formMode && formPreview && panel->actionArguments.value("count")=="5" &&
          panel->actionPreview->text()=="Block emits: go 5" && editor.program().statements.isEmpty(),
          "the Run iterations registry form opens in block mode (Use in block, 'Block emits: go 5'); it fills the "
          "block and sends nothing");
    click(panel->addBlock);
    check(order()==QStringList{"go 5"} && editor.historyActions().last()=="Add block",
          "block 1 go 5 is added as one Program history entry");

    // Block 2: e_first := total_energy, from the builder.
    expressions->builder.reset(hole());
    expressions->pick("internal:total_energy");
    kind("assignment");
    panel->variableName->setCurrentText("e_first");
    panel->assignOperator->setCurrentText(":=");
    click(panel->expressionFromBuilder);
    check(panel->expression->text()=="total_energy","From builder takes the builder's expression total_energy");
    click(panel->addBlock);

    // Block 3: refine, a parameterless registry operation.
    kind("action"); chooseAction("mesh.refine");
    click(panel->addBlock);
    // Block 4: go 10 through the form.
    kind("action"); chooseAction("evolve.go");
    form=panel->editActionArguments(); QTest::qWait(30);
    form->setValue("count","10");
    click(form->findChild<QPushButton *>("runButton"));
    click(panel->addBlock);
    check(order()==QStringList({"go 5","e_first := total_energy","'r'","go 10"}) &&
          editor.program().variables.size()==1 && editor.program().variables[0].name=="e_first",
          "blocks 2-4: e_first := total_energy (variable created with its block), 'r' (the registry's quoted refine) "
          "and go 10");

    // Block 5: drop := e_first - total_energy, built visually; renamed later.
    expressions->builder.reset(hole());
    expressions->pick("symbol:e_first");
    expressions->operatorChoice->setCurrentIndex(expressions->operatorChoice->findData("-"));
    click(expressions->combine);
    click(expressions->nextHole);
    expressions->pick("internal:total_energy");
    kind("assignment");
    panel->variableName->setCurrentText("drop");
    click(panel->expressionFromBuilder);
    click(panel->addBlock);
    check(order().value(4)=="drop := e_first - total_energy" && expressions->builder.source()=="e_first - total_energy",
          "block 5 drop := e_first - total_energy comes from builder gestures (symbol, combine with -, next hole, "
          "internal variable)");

    // Block 6 and 7: formatted reports.
    kind("printf");
    panel->format->setText("V09 energy %.17g drop %.17g\\n");
    panel->values->setPlainText("total_energy\ndrop");
    click(panel->addBlock);
    kind("printf");
    panel->format->setText("V09 counts %d %d %d\\n");
    panel->values->setPlainText("vertex_count\nedge_count");
    click(panel->addBlock);
    bool arity=false;
    for(const auto &d: editor.program().validate())
        arity|=d.code=="format_arity" && d.authorId==editor.program().statements.last().authorId;
    check(arity && !panel->run->isEnabled() && !panel->check->isEnabled() &&
          panel->blocks->item(6)->text().endsWith("[error]"),
          "a printf with 3 conversions and 2 values is marked in the block list and blocks Check and Run");
    selectRow(6);
    panel->values->setPlainText("vertex_count\nedge_count\nfacet_count");
    click(panel->updateBlock);
    check(order().value(6)=="printf \"V09 counts %d %d %d\\n\", vertex_count, edge_count, facet_count" &&
          editor.historyActions().last()=="Edit block 7",
          "Update selected fixes block 7 in place as one entry");

    // Block 8: show volumes.  Block 9: drop *= 2.  Block 10 (inserted early,
    // then moved): print drop / e_first.
    selectRow(6);
    kind("action"); chooseAction("analysis.volumes");
    click(panel->addBlock);
    selectRow(1);
    kind("print");
    panel->expression->setText("drop / e_first");
    click(panel->addBlock);
    bool beforeAssign=false;
    for(const auto &d: editor.program().validate())
        beforeAssign|=d.code=="used_before_assignment" && d.message.contains("2381");
    check(order().value(2)=="print drop / e_first" && beforeAssign && !panel->run->isEnabled(),
          "a print of drop inserted after block 2 reads drop before any block assigns it: refused before any engine "
          "(engine error 2381)");
    for(int i=0;i<6;++i) click(panel->moveDown);
    check(order().value(8)=="print drop / e_first" && panel->blocks->currentRow()==8,
          "Move down six times puts the print after the show_vol block; block order is execution order");
    selectRow(7);
    kind("assignment");
    panel->variableName->setCurrentText("drop");
    panel->assignOperator->setCurrentText("*=");
    panel->expression->setText("2");
    click(panel->addBlock);
    check(order()==QStringList({"go 5","e_first := total_energy","'r'","go 10","drop := e_first - total_energy",
                                "printf \"V09 energy %.17g drop %.17g\\n\", total_energy, drop",
                                "printf \"V09 counts %d %d %d\\n\", vertex_count, edge_count, facet_count",
                                "show_vol","drop *= 2","print drop / e_first"}),
          "the ten blocks are in execution order; drop *= 2 binds the existing variable");

    // Rename drop -> e_drop: the binding follows the variable's AuthorId.
    const auto dropId=editor.program().variableNamed("drop")->authorId;
    panel->variables->setCurrentCell(1,0);
    panel->renameTo->setText("e_drop");
    click(panel->renameVariable);
    check(editor.program().variables.size()==2 && editor.program().variable(dropId)->name=="e_drop" &&
          order().value(4)=="e_drop := e_first - total_energy" &&
          order().value(5).endsWith(", total_energy, e_drop") && order().value(8)=="e_drop *= 2" &&
          order().value(9)=="print e_drop / e_first" &&
          panel->variables->item(1,1)->text()=="5, 9" && panel->variables->item(1,2)->text()=="6, 10",
          "Rename drop to e_drop keeps the AuthorId and rewrites every assignment and every read; the variables "
          "table lists assigned-by 5, 9 and read-by 6, 10");

    // Refusals: names the lexer reads as something else.
    {
        const int cursor=editor.historyCursor();
        QStringList reasons;
        for(const auto &name: {QString("a"),QString("energy"),QString("total_energy"),QString("sqrt"),QString("2x")}) {
            kind("assignment"); panel->variableName->setCurrentText(name); panel->expression->setText("1");
            click(panel->addBlock);
            reasons<<panel->status->text();
            log<<"refusal variable "<<name<<": "<<panel->status->text()<<'\n';
        }
        QString why;
        Statement menu; menu.kind=Statement::Kind::Action; menu.actionId="export.graphics_menu";
        const bool noMenu=!editor.insertStatement(menu,-1,"Add block",&why);
        log<<"refusal graphics menu: "<<why<<'\n';
        check(reasons[0].contains("3672") && reasons[1].contains("command keyword") &&
              reasons[2].contains("internal variable") && reasons[3].contains("math function") &&
              reasons[4].contains("not an Evolver identifier") && noMenu && why.contains("interactive") &&
              editor.historyCursor()==cursor && panel->actionChoice->findData("export.graphics_menu")<0,
              "variable names a, energy, total_energy, sqrt and 2x and a graphics-menu block are refused with the "
              "lexer's reason; history is unchanged");
        expressions->builder.reset(hole());
        expressions->pick("symbol:e_first");
        click(expressions->combine);
        const auto before=panel->expression->text();
        click(panel->expressionFromBuilder);
        check(panel->expression->text()==before && panel->status->text().startsWith("Not taken:"),
              "a builder expression with an unfilled operand is not taken into a block");
    }

    // Delete, Program Undo and Redo: the simulation is not involved.
    {
        const auto before=editor.program().serialize();
        const auto revision=active.stateRevision;
        selectRow(7);
        click(panel->deleteBlock);
        const bool deleted=order().size()==9 && !order().contains("show_vol");
        click(panel->undo);
        const bool restored=editor.program().serialize()==before;
        click(panel->redo);
        const bool again=order().size()==9;
        click(panel->undo);
        check(deleted && restored && again && editor.program().serialize()==before &&
              active.stateRevision==revision && active.ready,
              "Delete block, Program Undo, Program Redo and Undo again restore the exact document and AuthorIds; "
              "the simulation's revision is unchanged");
    }
    const auto diagnostics=editor.program().validate();
    check(!ProgramDocument::hasErrors(diagnostics) && panel->run->isEnabled() && panel->check->isEnabled(),
          "the finished program validates with no errors; Check and Run are enabled");
    for(const auto &d: diagnostics) log<<"program_diagnostic "<<d.code<<": "<<d.message<<'\n';

    // ---- 2. emission, source map and persistence --------------------------------
    // A copy: later gestures (New program, Open) replace the editor's history.
    const auto program=editor.program();
    const auto emission=program.emitCommandFile();
    const auto text=QString::fromUtf8(emission.source);
    check(program.emitCommandFile().source==emission.source && editor.source()==emission.source &&
          text.startsWith("// Generated by Surface Evolver GUI program document v1\n// @program "+program.authorId+"\n\n") &&
          text.contains("\ngo 5  // @author "+program.statements[0].authorId+"\n\n"),
          "emission is deterministic: a header with the program's AuthorId, then one statement line with its "
          "@author comment and a blank line per block");
    bool lines=true;
    for(int i=0;i<program.statements.size();++i)
        lines&=spanLine(emission,program.statements[i].authorId,"statement")==4+2*i &&
               spanLine(emission,program.statements[i].authorId,"separator")==5+2*i;
    check(lines,"block k owns line 4+2(k-1) (statement) and the blank line after it (separator)");
    check(spanText(emission,program.statements[0].authorId,"argument:count")=="5" &&
          spanText(emission,program.statements[3].authorId,"argument:count")=="10" &&
          spanText(emission,program.statements[4].authorId,"variable")=="e_drop" &&
          spanText(emission,program.statements[4].authorId,"operator")==":=" &&
          spanText(emission,program.statements[4].authorId,"expression")=="e_first - total_energy" &&
          spanText(emission,program.statements[5].authorId,"format")=="V09 energy %.17g drop %.17g\\n" &&
          spanText(emission,program.statements[6].authorId,"value:2")=="facet_count" &&
          spanText(emission,program.statements[8].authorId,"operator")=="*=",
          "field spans map each action argument, variable, operator, expression, format and printf value to its "
          "exact bytes");
    bool mapShown=false;
    for(int i=0;i<panel->sourceMap->count();++i) mapShown|=panel->sourceMap->item(i)->text()=="line 4 statement -> block 1";
    check(mapShown && panel->sourceView->toPlainText()==text,"the dock shows the emitted source and its source map");

    const auto json=program.serialize();
    ProgramEditor reopened;
    QString why;
    const bool loaded=reopened.load(json,&why);
    check(loaded && reopened.program().emitCommandFile().source==emission.source &&
          reopened.program().serialize()==json && !reopened.canUndo(),
          "the program document persists as JSON (format_version 1) and reopens with the same AuthorIds, emitting "
          "the same bytes; opening starts a new history");
    QList<Authoring::Diagnostic> bad;
    auto broken=json; broken.replace("\"format_version\": 1","\"format_version\": 7");
    check(!ProgramDocument::deserialize(broken,&bad) && bad.value(0).code=="unsupported_format",
          "an unknown format_version is refused, not guessed");

    const QString generatedPath=QDir(directory).absoluteFilePath("v09-program-generated.cmd");
    const QString jsonPath=QDir(directory).absoluteFilePath("v09-program.evprogram.json");
    const QString datafilePath=QDir(directory).absoluteFilePath("v09-cube-program.fe");
    panel->checkModel->setCurrentIndex(panel->checkModel->findData("loaded"));
    check(panel->exportCommandFile(generatedPath,&why) && panel->saveProgram(jsonPath,&why) &&
          panel->exportDatafile(datafilePath,&why),
          "the .cmd, the program JSON and fe/cube.fe with the program appended to its read section are saved");
    ProgramEmission readSection;
    const auto cubeBytes=readFile("fe/cube.fe");
    const auto datafile=program.emitDatafile(cubeBytes,&readSection);
    const int cubeLines=int(cubeBytes.count('\n'))+(cubeBytes.endsWith('\n')?0:1);
    check(datafile.startsWith(cubeBytes) && readSection.firstLine==cubeLines+1 &&
          spanLine(readSection,program.statements[0].authorId,"statement")==cubeLines+1 &&
          !datafile.mid(cubeBytes.size()).contains("\nread\n"),
          "the read-section emission follows fe/cube.fe's own read commands (no second read line) and numbers its "
          "spans with datafile lines");

    // ---- 3. the program in real engines -------------------------------------------
    check(active.childProcessId()==activePid && active.stateGeneration==activeGeneration &&
          active.stateRevision==activeRevision,"authoring the program left the active simulation untouched");
    const auto runStart=active.stdoutBytes.size();
    click(panel->run);
    check(wait([&] { return active.busy() || (active.stdoutBytes.size()>runStart && active.ready); },10000) &&
          wait([&] { return active.ready && !active.busy(); },120000) && panel->runStdoutStart==runStart &&
          shell.lastDispatched.startsWith("read \""),
          "Run sends the whole emitted file through the registry's read action and the simulation finishes it");
    QTest::qWait(300);
    const auto guiOutput=programOutput(active.stdoutBytes.mid(runStart));
    save("gui-run-stdout.txt",active.stdoutBytes.mid(runStart));

    Engine probe(nullptr);
    probe.launch(engineExecutable,root.filePath("fe/cube.fe"),root.absolutePath());
    check(wait([&] { return (probe.ready && probe.haveState) || probe.failed || probe.finished; }) &&
          probe.ready && !probe.failed,"a separate real engine loads fe/cube.fe");
    check(verifyOutputBarrier(probe),"independent startup stdout drained before comparison");
    const auto probeStart=probe.stdoutBytes.size();
    const QString handPath=root.filePath("planning/gui/fixtures/authoring/v09-program-handwritten.cmd");
    check(probe.submit("read "+Actions::quoteString(handPath)) &&
          wait([&] { return probe.busy() || probe.stdoutBytes.size()>probeStart; },10000) &&
          wait([&] { return probe.ready && !probe.busy(); },120000),
          "the separate engine reads the handwritten command file");
    QTest::qWait(300);
    const auto handOutput=programOutput(probe.stdoutBytes.mid(probeStart));
    save("handwritten-run-stdout.txt",probe.stdoutBytes.mid(probeStart));
    probe.stop(); wait([&] { return probe.finished; },10000);
    QFile table(QDir(directory).filePath("output-compare.txt"));
    table.open(QIODevice::WriteOnly|QIODevice::Text);
    QTextStream rows(&table);
    rows<<"# generated program run in the active engine || handwritten file in a separate engine\n";
    int same=0;
    for(int i=0;i<qMax(guiOutput.size(),handOutput.size());++i) {
        const bool equal=guiOutput.value(i)==handOutput.value(i);
        same+=equal;
        rows<<(equal?"= ":"! ")<<guiOutput.value(i)<<"  ||  "<<handOutput.value(i)<<'\n';
    }
    rows.flush();
    log<<"output_lines generated "<<guiOutput.size()<<" handwritten "<<handOutput.size()<<" identical "<<same<<'\n';
    QString energy,counts;
    for(const auto &l: guiOutput) {
        if(l.startsWith("V09 energy")) energy=l;
        if(l.startsWith("V09 counts")) counts=l;
    }
    log<<"report "<<energy<<" | "<<counts<<'\n';
    check(guiOutput.size()>=20 && guiOutput==handOutput,
          QString("the generated program and the handwritten file print the same %1 output lines in the same order "
                  "(iteration lines, refine counts, printf reports, show_vol table, print)").arg(guiOutput.size()));
    const int firstIteration=guiOutput.indexOf(QRegularExpression("^\\s+5\\. area:.*"));
    const int refineLine=guiOutput.indexOf(QRegularExpression("^Vertices: 50 .*"));
    const int energyLine=guiOutput.indexOf(energy),volumeLine=guiOutput.indexOf(QRegularExpression("^Body .*target volume.*"));
    check(firstIteration>=0 && refineLine>firstIteration && energyLine>refineLine && volumeLine>energyLine+1 &&
          energy.startsWith("V09 energy 4.90461619") && counts=="V09 counts 50 144 96" &&
          guiOutput.last().trimmed().toDouble()>0,
          "the output order is go 5, refine (50 vertices), go 10, the energy and count reports, show_vol, then the "
          "final print; energy 4.90461619... on 50/144/96 elements");

    // Check: the model with the program as its read section, disposable engine.
    const auto generation=active.stateGeneration;
    click(panel->check);
    check(wait([&] { return panel->checkFinished; },120000) && panel->checkAccepted &&
          active.stateGeneration==generation,
          "Check runs fe/cube.fe with the program as its read section in a disposable engine and it is accepted; "
          "the simulation is untouched");
    const auto checkOutput=programOutput(panel->checkStdout);
    save("check-stdout.txt",panel->checkStdout);
    save("check-datafile.fe",panel->checkDatafile);
    const bool suffix=checkOutput.size()>=guiOutput.size() &&
                      checkOutput.mid(checkOutput.size()-guiOutput.size())==guiOutput;
    log<<"check_output_lines "<<checkOutput.size()<<" program_suffix "<<(suffix?"identical":"different")<<'\n';
    check(suffix && panel->checkDatafile==datafile,
          "the read-section run prints the same output lines in the same order as the command-file run");

    // ---- 4. diagnostics map to blocks ---------------------------------------------
    click(panel->newProgram);
    kind("action"); chooseAction("evolve.go");
    form=panel->editActionArguments(); QTest::qWait(30);
    form->setValue("count","2"); click(form->findChild<QPushButton *>("runButton"));
    click(panel->addBlock);
    kind("print"); panel->expression->setText("body[9].volume"); click(panel->addBlock);
    kind("print"); panel->expression->setText("7"); click(panel->addBlock);
    const auto faulty=editor.program();
    save("v09-program-error.cmd",faulty.emitCommandFile().source);
    const auto errorStart=active.stdoutBytes.size();
    click(panel->run);
    wait([&] { return active.busy() || active.stdoutBytes.size()>errorStart; },10000);
    wait([&] { return active.ready && !active.busy(); },60000);
    QTest::qWait(300);
    bool runOk=false;
    for(const auto &m: panel->mapped) {
        log<<"mapped "<<m.origin<<" code "<<m.code<<" line "<<m.line<<" -> block "<<m.location.index+1
           <<(m.location.exact?" exact":" approximate")<<": "<<m.location.explanation<<'\n';
        runOk|=m.origin=="run" && m.code=="1200" && m.location.index==1 && m.location.exact;
    }
    const auto afterError=programOutput(active.stdoutBytes.mid(errorStart));
    bool sevenPrinted=false; for(const auto &l: afterError) sevenPrinted|=l.trimmed()=="7";
    check(runOk && panel->blocks->currentRow()==1 && !sevenPrinted,
          "a run whose block 2 reads body[9].volume stops with engine error 1200, which maps to block 2 and selects "
          "it; block 3 never runs");
    click(panel->check);
    wait([&] { return panel->checkFinished; },60000);
    bool checkOk=false;
    for(const auto &m: panel->mapped)
        if(m.origin=="check") {
            log<<"mapped check code "<<m.code<<" line "<<m.line<<" -> block "<<m.location.index+1<<'\n';
            checkOk|=m.code=="1200" && m.location.index==1 && m.location.exact;
        }
    check(!panel->checkAccepted && checkOk && panel->runStatus->text().startsWith("Check failed at block 2"),
          "Check reports the same error at block 2 from the datafile read section's line numbers");
    // An unknown name is only a warning in the editor; the engine decides.
    selectRow(1);
    kind("print"); panel->expression->setText("undeclared_name_q"); click(panel->updateBlock);
    bool warned=false;
    for(const auto &d: editor.program().validate()) warned|=d.code=="unknown_symbol" && d.severity==Diagnostic::Warning;
    const auto syntaxStart=active.stdoutBytes.size();
    click(panel->run);
    wait([&] { return active.busy() || active.stdoutBytes.size()>syntaxStart; },10000);
    wait([&] { return active.ready && !active.busy(); },60000);
    QTest::qWait(300);
    for(const auto &d: active.diagnostics)
        if(d.execution==active.diagnostics.last().execution)
            log<<"engine_diagnostic "<<d.severity<<" "<<d.code<<" "<<d.sourceKind<<" "<<QFileInfo(d.sourceFile).fileName()
               <<" line "<<d.line<<": "<<d.text.trimmed()<<'\n';
    bool syntaxOk=false,allInBlock=true; int runCount=0;
    for(const auto &m: panel->mapped) {
        if(m.origin!="run") continue;
        ++runCount;
        log<<"mapped run code "<<m.code<<" line "<<m.line<<" -> block "<<m.location.index+1<<": "<<m.text.trimmed()<<'\n';
        syntaxOk|=m.code=="2381" && m.text.contains("undeclared_name_q") && m.location.explanation.contains("2408");
        allInBlock&=m.location.index==1 && m.location.exact;
    }
    check(warned && syntaxOk && allInBlock && runCount>0,
          "an undeclared name is a warning in the editor; the engine's syntax error 2408 (program line) and its "
          "explanation 2381 (published after the file closed) both map to block 2");

    click(panel->check);
    wait([&] { return panel->checkFinished; },60000);
    bool checkSyntax=false,checkAll=true; int checkCount=0;
    for(const auto &m: panel->mapped) {
        if(m.origin!="check") continue;
        ++checkCount;
        log<<"mapped check code "<<m.code<<" "<<QFileInfo(m.file).fileName()<<" line "<<m.line<<" -> block "
           <<m.location.index+1<<": "<<m.text.trimmed()<<" ("<<m.location.explanation<<")\n";
        checkSyntax|=m.code=="2408" && m.location.exact;
        checkAll&=m.location.index==1;
    }
    check(!panel->checkAccepted && checkSyntax && checkAll && checkCount>0,
          "Check of the same program maps the syntax error 2408 to block 2 as well (the disposable engine runs "
          "with -x and exits at that first error, so no explanation follows)");

    // ---- 5. evidence ----------------------------------------------------------------
    shell.programDock->raise();
    if(auto *scroll=qobject_cast<QScrollArea *>(shell.programDock->widget())) scroll->ensureWidgetVisible(panel->blocks);
    ProgramEditor restore;
    restore.load(json,&why);
    panel->openProgram(jsonPath,&why);
    QTest::qWait(150);
    check(editor.program().serialize()==json && shell.programDock->grab().save(QDir(directory).filePath("v09-program-dock.png")),
          "the saved program reopens in the dock; screenshot saved");
    QFile map(QDir(directory).filePath("sourcemap.txt"));
    if(map.open(QIODevice::WriteOnly|QIODevice::Text)) {
        QTextStream out(&map);
        out<<"# v09-program-generated.cmd spans\n";
        for(const auto &span: emission.spans)
            out<<"line "<<span.line<<" bytes "<<span.byteBegin<<"-"<<span.byteEnd<<" "<<span.role<<" block "
               <<program.statementIndex(span.authorId)+1<<'\n';
        out<<"\n# fields\n";
        for(const auto &span: emission.fields)
            out<<"line "<<span.line<<" bytes "<<span.byteBegin<<"-"<<span.byteEnd<<" block "
               <<program.statementIndex(span.authorId)+1<<" "<<span.role<<" = "
               <<QString::fromUtf8(emission.source.mid(span.byteBegin,span.byteEnd-span.byteBegin))<<'\n';
        out<<"\n# read section in v09-cube-program.fe\n";
        for(const auto &span: readSection.spans)
            out<<"line "<<span.line<<" "<<span.role<<" block "<<program.statementIndex(span.authorId)+1<<'\n';
    }
    shell.setAuthorMode(false);
    log<<"checks "<<count<<'\n'<<"RESULT "<<(passed?"PASS":"FAIL")<<'\n';
    return passed?0:1;
}
