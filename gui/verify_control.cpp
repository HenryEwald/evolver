// V10 acceptance gate: control flow and selectors.
//
// A nested program is built through the real Program dock on fe/cube.fe:
// a repeated block, if/else, a while loop with a nested if and break, a
// do-while loop, a for loop with a nested if and continue, a foreach whose
// body edits each selected vertex through its element name, a foreach nested
// in a foreach over the outer element's vertices with a two-level break, and
// set, refine, fix and unfix blocks over element generators with predicates.
// Conditions and predicates come from the V06 builder or checked text.  Its
// Run in the active engine and an independently handwritten command file in a
// separate real engine print the same output in the same order; the
// read-section Check prints it too.  Invalid nesting and bindings made with
// the dock's own gestures (moving a break out of its loop, a relative
// selector out of its foreach, an element name reused or equal to a
// variable, attributes and operations on the wrong element type) are
// explained before any engine, and the engine confirms each cited error on
// the emitted text.  Runtime errors inside nested blocks map to the inner
// block.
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
#include <QSpinBox>
#include <QTableWidget>
#include <QTextStream>
#include <QtTest/QTest>

using namespace Authoring;

namespace {

// As in the V09 gate: prompt echo removed, the heap statistic masked.
QStringList controlOutput(const QByteArray &bytes)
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

}

int verifyControl(Shell &shell,Engine &active,const QString &engineExecutable,const QString &directory)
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
    check(readFile("planning/gui/validation/V09-native/checks.txt").contains("RESULT PASS"),
          "prerequisite V09 gate evidence records RESULT PASS");
    check(wait([&] { return active.ready && active.haveState; }),"active simulation reaches a ready boundary");
    check(shell.loadedModelPath.endsWith("fe/cube.fe"),"the active simulation loaded fe/cube.fe");
    const auto activeGeneration=active.stateGeneration,activeRevision=active.stateRevision;

    shell.setAuthorMode(true);
    auto *panel=shell.programPanel;
    check(panel && shell.programDock && shell.programDock->isVisible() && panel->insertWhere && panel->indentBlock &&
          panel->outdentBlock && panel->condition && panel->selectorElement && panel->elementVerb,
          "the Program dock carries the V10 controls: placement, into/out of block, test, element generator and "
          "element operation fields");
    shell.programDock->raise();
    QTest::qWait(100);
    auto &editor=panel->editor;
    auto *expressions=shell.expressionPanel;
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
    auto text=[&](const AuthorId &id) {
        QString error;
        const auto *s=doc().find(id);
        return s?doc().statementSource(*s,&error):QString();
    };
    auto selector=[&](const QString &element,const QString &source,const QString &binding,const QString &where,
                      const AuthorId &parent={},const QString &index={}) {
        combo(panel->selectorElement,element);
        combo(panel->selectorSource,source);
        panel->refresh();
        if(!parent.isEmpty()) combo(panel->selectorParent,parent);
        panel->selectorIndex->setText(index);
        panel->selectorBinding->setText(binding);
        panel->selectorWhere->setText(where);
    };
    auto printf_=[&](const QString &format,const QString &values) {
        kind("printf"); panel->format->setText(format); panel->values->setPlainText(values);
    };
    auto hasCode=[&](const QString &code,const AuthorId &id,const QString &cited={}) {
        for(const auto &d: doc().validate())
            if(d.code==code && (id.isEmpty() || d.authorId==id) && (cited.isEmpty() || d.message.contains(cited)))
                return d.message;
        return QString();
    };

    click(panel->newProgram);

    // ---- 1. the nested program through the widgets --------------------------------
    // 1: counter := 0
    kind("assignment"); panel->variableName->setCurrentText("counter");
    panel->assignOperator->setCurrentText(":="); panel->expression->setText("0");
    const auto idCounter=add("after");
    // 2: { go 1; counter += 1 } 3
    kind("block"); panel->condition->setText("3");
    const auto idRepeat=add("after");
    kind("action"); panel->actionChoice->setCurrentIndex(panel->actionChoice->findData("evolve.go"));
    auto *form=panel->editActionArguments(); QTest::qWait(30);
    form->setValue("count","1"); click(form->findChild<QPushButton *>("runButton"));
    const auto idGo1=add("body");
    kind("assignment"); panel->variableName->setCurrentText("counter");
    panel->assignOperator->setCurrentText("+="); panel->expression->setText("1");
    const auto idInc=add("after");
    check(doc().label(idGo1)=="2.1" && doc().label(idInc)=="2.2" && text(idRepeat)=="{" &&
          doc().describe(*doc().find(idRepeat)).startsWith("Repeat 3 times"),
          "block 2 is a compound block repeated 3 times holding go 1 (2.1, from the registry form in block mode) and "
          "counter += 1 (2.2), placed with 'inside' and 'after'");

    // 3: if total_energy > 5.5 then printf high else printf low; the test from
    // builder gestures.
    expressions->builder.reset(Expressions::hole());
    expressions->pick("internal:total_energy");
    expressions->operatorChoice->setCurrentIndex(expressions->operatorChoice->findData(">"));
    click(expressions->combine);
    click(expressions->nextHole);
    expressions->literal->setText("5.5"); click(expressions->setLiteral);
    select(idRepeat);
    kind("if"); click(panel->conditionFromBuilder); panel->hasElse->setChecked(true);
    const bool fromBuilder=panel->condition->text()=="total_energy > 5.5";
    const auto idIf=add("after");
    printf_("V10 high %.10f\\n","total_energy");
    const auto idHigh=add("body");
    select(idIf);
    printf_("V10 low %.10f\\n","total_energy");
    const auto idLow=add("else");
    check(fromBuilder && doc().label(idIf)=="3" && doc().label(idHigh)=="3.1" && doc().label(idLow)=="3.else.1" &&
          text(idIf)=="if total_energy > 5.5 then {",
          "block 3 is if total_energy > 5.5 (the test from builder gestures) with then 3.1 and else 3.else.1");

    // 4: while counter < 10 do { counter += 1; if counter == 6 then { break } }
    select(idIf);
    kind("while"); panel->condition->setText("counter < 10");
    const auto idWhile=add("after");
    kind("assignment"); panel->variableName->setCurrentText("counter");
    panel->assignOperator->setCurrentText("+="); panel->expression->setText("1");
    add("body");
    kind("if"); panel->condition->setText("counter == 6"); panel->hasElse->setChecked(false);
    const auto idIf6=add("after");
    kind("break"); panel->levels->setValue(1);
    const auto idBreak=add("body");
    // 5: do { counter -= 1 } while counter > 2
    select(idWhile);
    kind("do_while"); panel->condition->setText("counter > 2");
    const auto idDo=add("after");
    kind("assignment"); panel->variableName->setCurrentText("counter");
    panel->assignOperator->setCurrentText("-="); panel->expression->setText("1");
    add("body");
    check(doc().label(idBreak)=="4.2.1" && text(idBreak)=="break" && doc().label(idDo)=="5" &&
          text(idDo)=="do {",
          "block 4 is a while loop whose nested if 4.2 holds break 4.2.1; block 5 is a do-while loop");

    // 6: for ( kk := 0 ; kk < 4 ; kk += 1 ) { if kk == 1 then { continue }; printf }
    select(idDo);
    kind("for"); panel->forInit->setText("kk := 0"); panel->condition->setText("kk < 4");
    panel->forStep->setText("kk += 1");
    const auto idFor=add("after");
    kind("if"); panel->condition->setText("kk == 1"); panel->hasElse->setChecked(false);
    const auto idIfKk=add("body");
    kind("continue"); panel->levels->setValue(1);
    const auto idContinue=add("body");
    select(idIfKk);
    printf_("V10 kk %g counter %g\\n","kk\ncounter");
    add("after");
    const auto *forBlock=doc().find(idFor);
    check(forBlock && forBlock->init.size()==1 && forBlock->step.size()==1 &&
          doc().label(forBlock->init[0].authorId)=="6.init" && doc().label(idContinue)=="6.1.1" &&
          text(idFor)=="for ( kk := 0 ; kk < 4 ; kk += 1 ) {" && doc().variableNamed("kk"),
          "block 6 is a for loop whose initializer and increment are assignments of kk (6.init, 6.step; kk is "
          "created with the loop), with a nested if holding continue 6.1.1");
    const auto idForInit=forBlock?forBlock->init.value(0).authorId:AuthorId();

    // 7: foreach vertex vv where vv.z > 0.5 do { vv.z := vv.z * 1.05; printf }
    select(idFor);
    kind("foreach"); selector("vertex","all","vv","vv.z > 0.5");
    const auto idEach=add("after");
    kind("element_assign"); selector("vertex","bound",QString(),QString(),idEach);
    combo(panel->elementAttribute,"z"); panel->assignOperator->setCurrentText(":=");
    panel->expression->setText("vv.z * 1.05");
    const auto idEdit=add("body");
    printf_("V10 v %d z %.10f\\n","vv.id\nvv.z");
    const auto idReport=add("after");
    check(text(idEach)=="foreach vertex vv where vv.z > 0.5 do {" && text(idEdit)=="vv.z := vv.z * 1.05" &&
          doc().find(idEdit)->selector.parent==idEach,
          "block 7 loops over vertices named vv where vv.z > 0.5; its body assigns the element's own z (7.1, bound "
          "to block 7 by AuthorId) and reports it (7.2)");

    // 8: foreach facet ff where ff.id <= 2 do { foreach ff.vertex vv2 do { if vv2.id > 9 then { break 2 }; printf } }
    select(idEach);
    kind("foreach"); selector("facet","all","ff","ff.id <= 2");
    const auto idFacets=add("after");
    kind("foreach"); selector("vertex","relative","vv2",QString(),idFacets);
    const auto idInner=add("body");
    kind("if"); panel->condition->setText("vv2.id > 9"); panel->hasElse->setChecked(false);
    const auto idIfV=add("body");
    kind("break"); panel->levels->setValue(2);
    const auto idBreak2=add("body");
    select(idIfV);
    printf_("V10 f %d v %d\\n","ff.id\nvv2.id");
    add("after");
    check(text(idInner)=="foreach ff.vertex vv2 do {" && doc().label(idBreak2)=="8.1.1.1" && text(idBreak2)=="break 2",
          "block 8 loops over facets named ff; 8.1 loops over ff.vertex (the outer element's vertices, bound to "
          "block 8 by AuthorId) and 8.1.1.1 leaves both loops with break 2");

    // 9-16: element blocks over generators and the final reports.
    select(idFacets);
    kind("set_attribute"); combo(panel->setMode,"set"); selector("facet","all",QString(),"id <= 4");
    combo(panel->elementAttribute,"color"); panel->expression->setText("red");
    const auto idColor=add("after");
    kind("set_attribute"); combo(panel->setMode,"set"); selector("edge","all",QString(),"id <= 3");
    combo(panel->elementAttribute,"density"); panel->expression->setText("1.2");
    add("after");
    kind("element_verb"); combo(panel->elementVerb,"refine"); selector("edge","all",QString(),"length > 0.9");
    add("after");
    kind("element_verb"); combo(panel->elementVerb,"fix"); selector("vertex","all",QString(),"z < 0.001");
    add("after");
    kind("action"); panel->actionChoice->setCurrentIndex(panel->actionChoice->findData("evolve.go"));
    form=panel->editActionArguments(); QTest::qWait(30);
    form->setValue("count","5"); click(form->findChild<QPushButton *>("runButton"));
    add("after");
    kind("element_verb"); combo(panel->elementVerb,"unfix"); selector("vertex","all",QString(),"z < 0.001");
    add("after");
    printf_("V10 final %.17g %d %d %d\\n","total_energy\nvertex_count\nedge_count\nfacet_count");
    add("after");
    kind("print"); panel->expression->setText("count(facet where color == red, 1)");
    const auto idLast=add("after");
    check(text(idColor)=="set facet color red where id <= 4" && doc().statements.size()==16 &&
          doc().label(idLast)=="16",
          "blocks 9-16: set facet color red where id <= 4, set edge density 1.2 where id <= 3, refine edge where "
          "length > 0.9, fix and unfix vertex where z < 0.001 around go 5, and the final reports");

    // Rename the element vv: the names inside block 7 follow; the attribute
    // assignment stays bound to block 7 by AuthorId.
    select(idEach);
    panel->renameTo->setText("vt");
    click(panel->renameElement);
    check(text(idEach)=="foreach vertex vt where vt.z > 0.5 do {" && text(idEdit)=="vt.z := vt.z * 1.05" &&
          doc().find(idReport)->values==QVector<QString>({"vt.id","vt.z"}) && text(idInner)=="foreach ff.vertex vv2 do {",
          "Rename element vv to vt rewrites block 7's predicate, its attribute assignment target and its report; "
          "block 8's names are untouched");
    {
        const auto diagnostics=doc().validate();
        for(const auto &d: diagnostics)
            log<<"program_diagnostic "<<(d.severity==Diagnostic::Error?"error ":"warning ")<<d.code<<" block "
               <<doc().label(d.authorId)<<": "<<d.message<<'\n';
        check(!ProgramDocument::hasErrors(diagnostics) && panel->run->isEnabled() && panel->check->isEnabled(),
              "the finished nested program validates with no errors; Check and Run are enabled");
    }

    // ---- 2. emission: structure, source map, persistence ---------------------------
    const auto program=doc();
    const auto emission=program.emitCommandFile();
    const auto source=QString::fromUtf8(emission.source);
    save("v10-control-generated.cmd",emission.source);
    // 21b: a for header's comment also names its initializer and increment.
    auto forIds=[&](const QString &id) {
        const auto *loop=doc().find(id);
        QString ids=id;
        if(loop && !loop->init.isEmpty()) ids+=" init "+loop->init.first().authorId;
        if(loop && !loop->step.isEmpty()) ids+=" step "+loop->step.first().authorId;
        return ids;
    };
    const QStringList expectedLines={
        "{  // @author "+idRepeat,
        "  go 1;  // @author "+idGo1,
        "} 3  // @author "+idRepeat,
        "if total_energy > 5.5 then {  // @author "+idIf,
        "} else {  // @author "+idIf,
        "    break;  // @author "+idBreak,
        "do {  // @author "+idDo,
        "} while counter > 2  // @author "+idDo,
        "for ( kk := 0 ; kk < 4 ; kk += 1 ) {  // @author "+forIds(idFor),
        "    continue;  // @author "+idContinue,
        "foreach vertex vt where vt.z > 0.5 do {  // @author "+idEach,
        "  vt.z := vt.z * 1.05;  // @author "+idEdit,
        "  foreach ff.vertex vv2 do {  // @author "+idInner,
        "      break 2;  // @author "+idBreak2,
        "    };  // @author "+idIfV,
        "set facet color red where id <= 4  // @author "+idColor};
    bool structure=true;
    const auto sourceLines=source.split('\n');
    for(const auto &line: expectedLines) {
        const bool found=sourceLines.contains(line);
        if(!found) log<<"missing emitted line: "<<line<<'\n';
        structure&=found;
    }
    check(structure && program.emitCommandFile().source==emission.source,
          "emission is deterministic and nested: one line per block, two spaces per level, ';' after inner "
          "blocks, '} else {' and '} while test' on one line, a repeat count after '}', no ';' at the top level");
    bool spans=true;
    for(const auto &row: program.rows()) {
        const auto &s=*row.statement;
        QStringList roles;
        for(const auto &span: emission.spans) if(span.authorId==s.authorId) roles<<span.role;
        QStringList wanted;
        if(row.slot=="init" || row.slot=="step") wanted={};
        else if(s.isCompound()) wanted=s.kind==Statement::Kind::If && s.hasElse?
                                  QStringList{"statement","else","close"}:QStringList{"statement","close"};
        else wanted={"statement"};
        if(row.depth==0) wanted<<"separator";
        if(roles!=wanted) { spans=false; log<<"spans of "<<program.label(s.authorId)<<": "<<roles.join(',')<<'\n'; }
    }
    auto fieldText=[&](const AuthorId &id,const QString &role) {
        for(const auto &span: emission.fields)
            if(span.authorId==id && span.role==role)
                return QString::fromUtf8(emission.source.mid(span.byteBegin,span.byteEnd-span.byteBegin));
        return QString();
    };
    check(spans && fieldText(idIf,"condition")=="total_energy > 5.5" && fieldText(idRepeat,"condition")=="3" &&
          fieldText(idDo,"condition")=="counter > 2" && fieldText(idForInit,"init")=="kk := 0" &&
          fieldText(idEach,"binding")=="vt" && fieldText(idEach,"where")=="vt.z > 0.5" &&
          fieldText(idInner,"selector")=="ff.vertex vv2" && fieldText(idEdit,"attribute")==".z" &&
          fieldText(idBreak2,"levels")=="2" && fieldText(idColor,"attribute")=="color" &&
          fieldText(idColor,"expression")=="red" && fieldText(idColor,"where")=="id <= 4",
          "every block owns its lines (statement; else and close for compound blocks; a separator at the top "
          "level) and field spans give tests, repeat count, for parts, selector, element name, predicate, "
          "attribute, value and break levels their exact bytes");
    const auto json=program.serialize();
    ProgramEditor reopened;
    QString why;
    check(reopened.load(json,&why) && reopened.program().serialize()==json &&
          reopened.program().emitCommandFile().source==emission.source && json.contains("\"format_version\": 1"),
          "the nested document persists as JSON (format_version 1, optional nested fields) and reopens with the "
          "same AuthorIds and the same bytes");
    const QString generatedPath=QDir(directory).absoluteFilePath("v10-control-generated.cmd");
    const QString jsonPath=QDir(directory).absoluteFilePath("v10-control.evprogram.json");
    const QString datafilePath=QDir(directory).absoluteFilePath("v10-cube-control.fe");
    panel->checkModel->setCurrentIndex(panel->checkModel->findData("loaded"));
    check(panel->exportCommandFile(generatedPath,&why) && panel->saveProgram(jsonPath,&why) &&
          panel->exportDatafile(datafilePath,&why),
          "the .cmd, the program JSON and fe/cube.fe with the program as its read section are saved");

    // Program history: one entry per gesture; Undo/Redo of a nested insert.
    {
        const auto before=program.serialize();
        {
            int itemRow=-1;
            for(int i=0;i<panel->blocks->count();++i)
                if(panel->blocks->item(i)->data(Qt::UserRole).toString()==idContinue) itemRow=i;
            log<<"delete_test before row "<<panel->blocks->currentRow()<<" count "<<panel->blocks->count()
               <<" rows "<<doc().rows().size()<<" item row of 6.1.1 "<<itemRow<<'\n';
        }
        select(idContinue);
        log<<"delete_test selected row "<<panel->blocks->currentRow()<<" block "<<doc().label(panel->selectedBlock())
           <<" wanted "<<doc().label(idContinue)<<'\n';
        QTest::qWait(200);
        log<<"delete_test after 200 ms row "<<panel->blocks->currentRow()<<" block "
           <<doc().label(panel->selectedBlock())<<'\n';
        click(panel->deleteBlock);
        const bool deleted=!doc().find(idContinue) && doc().find(idIfKk)->body.isEmpty();
        click(panel->undo);
        const bool restored=doc().serialize()==before;
        click(panel->redo); click(panel->undo);
        log<<"delete_test deleted "<<deleted<<" restored "<<restored<<" final "<<(doc().serialize()==before)
           <<" revision "<<active.stateRevision<<" was "<<activeRevision<<" history "<<editor.historyActions().join(" | ")<<'\n';
        check(deleted && restored && doc().serialize()==before && active.stateRevision==activeRevision,
              "Delete of nested block 6.1.1, Program Undo, Redo and Undo restore the exact document; the "
              "simulation is untouched");
    }

    // ---- 3. invalid nesting and bindings, explained ---------------------------------
    // Each gesture below makes the program invalid through the dock; the
    // problem is explained with the engine's error, the emitted text of the
    // invalid document is kept for the engine confirmation in section 5, and
    // Program Undo restores the valid program.
    struct Invalid { QString name,code,cited; QByteArray source; };
    QVector<Invalid> invalid;
    auto keep=[&](const QString &name,const QString &code,const QString &cited,const AuthorId &id,bool refused) {
        const auto message=hasCode(code,id);
        log<<"invalid "<<name<<": "<<(message.isEmpty()?"(no diagnostic)":message)<<'\n';
        const bool marked=!panel->run->isEnabled() && !panel->check->isEnabled();
        check(!message.isEmpty() && (cited.isEmpty() || message.contains(cited)) && marked && refused,
              "invalid "+name+" is explained before any engine ("+code+(cited.isEmpty()?QString():", cites "+cited)+
              ") and blocks Check and Run");
        invalid.append({name,code,cited,doc().emitCommandFile().source});
    };
    const auto valid=doc().serialize();
    auto restore=[&] {
        log<<"restore from cursor "<<editor.historyCursor()<<": "<<editor.historyActions().mid(editor.historyCursor()-3).join(" | ")<<'\n';
        while(doc().serialize()!=valid && editor.canUndo()) click(panel->undo);
        log<<"restore reached cursor "<<editor.historyCursor()<<" equal "<<(doc().serialize()==valid)<<'\n';
        return doc().serialize()==valid;
    };
    // a. break moved out of its loop: 4.2.1 -> 4.3 -> 5.
    select(idBreak); click(panel->outdentBlock); click(panel->outdentBlock);
    keep("break outside a loop (moved out twice with Out of block)","flow_outside_loop","1388",idBreak,
         doc().label(idBreak)=="5");
    check(restore(),"Program Undo restores the valid program");
    // b. break 2 inside one loop.
    select(idBreak); kind("break"); panel->levels->setValue(2); click(panel->updateBlock);
    keep("break 2 inside one loop","flow_too_deep","1389",idBreak,text(idBreak)=="break 2");
    check(restore(),"Program Undo restores the valid program");
    // c. break inside a repeated block at the top level.
    select(idInc); kind("break"); panel->levels->setValue(1);
    add("after");
    const auto repeatBreak=panel->selectedBlock();
    keep("break inside a repeated block { } 3","flow_outside_loop","not a loop",repeatBreak,
         doc().label(repeatBreak)=="2.3");
    check(restore(),"Program Undo restores the valid program");
    // d. the relative selector moved out of its foreach.
    select(idInner); click(panel->outdentBlock);
    keep("ff.vertex moved out of the foreach that names ff","selector_scope","2404",idInner,doc().label(idInner)=="9");
    check(restore(),"Program Undo restores the valid program");
    // e. an element name read outside its block.
    select(idReport); click(panel->outdentBlock);
    keep("vt.id read after block 7 (report moved out of it)","binding_scope","2381",idReport,
         doc().label(idReport)=="8");
    check(restore(),"Program Undo restores the valid program");
    // f. an element name equal to a program variable.
    select(idEach); panel->renameTo->setText("counter"); click(panel->renameElement);
    const bool renameRefused=panel->status->text().contains("1893");
    kind("foreach"); selector("vertex","all","counter","z > 0.5"); click(panel->updateBlock);
    keep("an element named like the variable counter","binding_variable","1893",idEach,
         renameRefused && doc().find(idEach)->selector.binding=="counter");
    check(restore(),"Program Undo restores the valid program");
    // g. an inner element named like the enclosing one.
    select(idInner); kind("foreach"); selector("vertex","relative","ff",QString(),idFacets);
    click(panel->updateBlock);
    keep("inner foreach naming its element ff inside the foreach that names ff","binding_shadow","3988",idInner,
         text(idInner)=="foreach ff.vertex ff do {");
    check(restore(),"Program Undo restores the valid program");
    // h. an attribute and an operation on the wrong element type.
    select(idColor); kind("set_attribute"); combo(panel->setMode,"set"); selector("vertex","all",QString(),"id <= 4");
    combo(panel->elementAttribute,"color"); panel->expression->setText("red"); click(panel->updateBlock);
    keep("set vertex color","attribute_element","1487",idColor,text(idColor)=="set vertex color red where id <= 4");
    check(restore(),"Program Undo restores the valid program");
    select(idColor); kind("element_verb"); combo(panel->elementVerb,"refine"); selector("vertex","all",QString(),"id <= 4");
    click(panel->updateBlock);
    keep("refine vertex","verb_element","1241",idColor,text(idColor)=="refine vertex where id <= 4");
    check(restore(),"Program Undo restores the valid program");
    // Refusals that record nothing.
    {
        const int cursor=editor.historyCursor();
        QStringList reasons;
        select(idWhile); kind("print"); panel->expression->setText("1"); place("else"); click(panel->addBlock);
        reasons<<panel->status->text();
        select(idCounter); place("body"); click(panel->addBlock);
        reasons<<panel->status->text();
        select(idEach); kind("foreach"); selector("vertex","all","total_area",QString()); place("after");
        click(panel->addBlock);
        reasons<<panel->status->text();
        // The rename button follows the selection: disabled on a for loop;
        // the editor gives the reason when asked directly.
        select(idFor);
        const bool renameDisabled=!panel->renameElement->isEnabled();
        QString renameWhy;
        editor.renameBinding(idFor,"zz_elem",&renameWhy);
        reasons<<renameWhy;
        for(const auto &r: reasons) log<<"refusal: "<<r<<'\n';
        check(reasons[0].contains("only an if block has an else branch") &&
              reasons[1].contains("not a compound block") && reasons[2].contains("3988") &&
              renameDisabled && reasons[3].contains("Select a foreach block") && editor.historyCursor()==cursor &&
              doc().serialize()==valid,
              "an else branch on a while, a block inside a simple block, an element named total_area (engine 3988) "
              "and renaming the element of a non-foreach block are refused with a reason and record nothing");
    }

    // ---- 4. the program in real engines ----------------------------------------------
    check(active.stateGeneration==activeGeneration && active.stateRevision==activeRevision,
          "authoring the program left the active simulation untouched");
    const auto runStart=active.stdoutBytes.size();
    click(panel->run);
    check(wait([&] { return active.busy() || (active.stdoutBytes.size()>runStart && active.ready); },10000) &&
          wait([&] { return active.ready && !active.busy(); },180000) && shell.lastDispatched.startsWith("read \""),
          "Run sends the whole emitted file through the registry's read action and the simulation finishes it");
    QTest::qWait(300);
    const auto guiOutput=controlOutput(active.stdoutBytes.mid(runStart));
    save("gui-run-stdout.txt",active.stdoutBytes.mid(runStart));
    bool runErrors=false;
    for(const auto &m: panel->mapped) runErrors|=m.origin=="run";

    Engine probe(nullptr);
    probe.launch(engineExecutable,root.filePath("fe/cube.fe"),root.absolutePath());
    check(wait([&] { return (probe.ready && probe.haveState) || probe.failed || probe.finished; }) &&
          probe.ready && !probe.failed,"a separate real engine loads fe/cube.fe");
    check(verifyOutputBarrier(probe),"independent startup stdout drained before comparison");
    auto probeRead=[&](const QString &path,QByteArray *out) {
        const auto start=probe.stdoutBytes.size();
        const int diagnosticsBefore=probe.diagnostics.size();
        const bool ok=probe.submit("read "+Actions::quoteString(path)) &&
            wait([&] { return probe.busy() || probe.stdoutBytes.size()>start; },10000) &&
            wait([&] { return probe.ready && !probe.busy(); },180000);
        QTest::qWait(300);
        if(out) *out=probe.stdoutBytes.mid(start);
        QStringList codes;
        for(int i=diagnosticsBefore;i<probe.diagnostics.size();++i)
            if(probe.diagnostics[i].severity=="error") codes<<probe.diagnostics[i].code;
        return ok?codes:QStringList{"no-completion"};
    };
    QByteArray handBytes;
    const auto handCodes=probeRead(root.filePath("planning/gui/fixtures/authoring/v10-control-handwritten.cmd"),&handBytes);
    save("handwritten-run-stdout.txt",handBytes);
    const auto handOutput=controlOutput(handBytes);
    QFile table(QDir(directory).filePath("output-compare.txt"));
    table.open(QIODevice::WriteOnly|QIODevice::Text);
    QTextStream rows(&table);
    rows<<"# generated nested program in the active engine || handwritten file in a separate engine\n";
    int same=0;
    for(int i=0;i<qMax(guiOutput.size(),handOutput.size());++i) {
        const bool equal=guiOutput.value(i)==handOutput.value(i);
        same+=equal;
        rows<<(equal?"= ":"! ")<<guiOutput.value(i)<<"  ||  "<<handOutput.value(i)<<'\n';
    }
    rows.flush();
    log<<"output_lines generated "<<guiOutput.size()<<" handwritten "<<handOutput.size()<<" identical "<<same<<'\n';
    for(const auto &l: guiOutput) if(l.startsWith("V10 final")) log<<"report "<<l<<'\n';
    log<<"run_errors "<<runErrors<<" handwritten_codes "<<handCodes.join(',')<<'\n';
    check(!runErrors && handCodes.isEmpty() && guiOutput.size()>=20 && guiOutput==handOutput,
          QString("the generated nested program and the handwritten script print the same %1 output lines in the "
                  "same order, with no engine error in either").arg(guiOutput.size()));
    auto at=[&](const QString &prefix) { for(int i=0;i<guiOutput.size();++i) if(guiOutput[i].startsWith(prefix)) return i; return -1; };
    const QStringList kk=guiOutput.filter(QRegularExpression("^V10 kk "));
    const QStringList facets=guiOutput.filter(QRegularExpression("^V10 f "));
    const QStringList verts=guiOutput.filter(QRegularExpression("^V10 v "));
    bool threeFirst=guiOutput.size()>3 && guiOutput[3].startsWith("V10 low");
    for(int i=0;i<3 && threeFirst;++i) threeFirst&=guiOutput[i].startsWith("  1. area:");
    check(threeFirst &&
          kk==QStringList({"V10 kk 0 counter 2","V10 kk 2 counter 2","V10 kk 3 counter 2"}) &&
          facets==QStringList({"V10 f 1 v 9","V10 f 1 v 5","V10 f 1 v 1"}) && verts.size()==5 &&
          at("Edges refined: 4")>at("V10 f 1 v 1") && at("Fixed: 1")>at("Edges refined: 4") &&
          at("Unfixed: 1")>at("Fixed: 1") && at("V10 final")>at("Unfixed: 1") && guiOutput.last().trimmed()=="8",
          "order, scope and effects: the repeated block ran go 1 three times before the else branch; while/break and "
          "do-while left counter 2; continue skipped kk 1; the foreach edited 5 vertices; break 2 left both loops "
          "after facet 1's vertices 9 5 1; 4 edges refined; fix, go 5 and unfix in order; 8 red facets");

    // Check: the model with the program as its read section, disposable engine.
    click(panel->check);
    check(wait([&] { return panel->checkFinished; },180000) && panel->checkAccepted,
          "Check runs fe/cube.fe with the nested program as its read section in a disposable engine and it is "
          "accepted");
    const auto checkOutput=controlOutput(panel->checkStdout);
    save("check-stdout.txt",panel->checkStdout);
    save("check-datafile.fe",panel->checkDatafile);
    const bool suffix=checkOutput.size()>=guiOutput.size() &&
                      checkOutput.mid(checkOutput.size()-guiOutput.size())==guiOutput;
    check(suffix,"the read-section run prints the same output lines in the same order as the command-file run");

    // ---- 5. the engine confirms each explained problem -------------------------------
    for(int i=0;i<invalid.size();++i) {
        const auto path=QDir(directory).absoluteFilePath(QString("v10-invalid-%1.cmd").arg(i+1));
        save(QFileInfo(path).fileName(),invalid[i].source);
        // A fresh surface each time so earlier programs do not change it.
        const auto codes=probeRead(path,nullptr);
        probe.submit("load "+Actions::quoteString(root.filePath("fe/cube.fe")));
        wait([&] { return probe.ready && !probe.busy(); },30000);
        log<<"engine "<<invalid[i].name<<": "<<codes.join(',')<<'\n';
        check(codes.contains(invalid[i].cited) || (invalid[i].cited=="not a loop" && codes.contains("1388")),
              "the engine confirms: "+invalid[i].name+" -> error "+codes.join(','));
    }

    // ---- 6. runtime errors inside nested blocks map to the inner block ----------------
    click(panel->newProgram);
    kind("foreach"); selector("vertex","all","ve","ve.id < 3");
    const auto errEach=add("after");
    kind("if"); panel->condition->setText("ve.id == 2"); panel->hasElse->setChecked(false);
    const auto errIf=add("body");
    kind("print"); panel->expression->setText("body[9].volume");
    const auto errPrint=add("body");
    kind("print"); panel->expression->setText("7");
    add("after");
    save("v10-nested-error.cmd",doc().emitCommandFile().source);
    const auto errorStart=active.stdoutBytes.size();
    click(panel->run);
    wait([&] { return active.busy() || active.stdoutBytes.size()>errorStart; },10000);
    wait([&] { return active.ready && !active.busy(); },60000);
    QTest::qWait(300);
    bool nestedRun=false;
    for(const auto &m: panel->mapped) {
        log<<"mapped "<<m.origin<<" code "<<m.code<<" line "<<m.line<<" -> block "<<m.location.label
           <<(m.location.exact?" exact":" approximate")<<": "<<m.location.explanation<<'\n';
        nestedRun|=m.origin=="run" && m.code=="1200" && m.location.statement==errPrint && m.location.exact;
    }
    const auto afterError=controlOutput(active.stdoutBytes.mid(errorStart));
    bool sevenPrinted=false; for(const auto &l: afterError) sevenPrinted|=l.trimmed()=="7";
    check(nestedRun && panel->selectedBlock()==errPrint && doc().label(errPrint)=="1.1.1" &&
          doc().label(errIf)=="1.1" && doc().label(errEach)=="1" && !sevenPrinted,
          "a run error in print body[9].volume inside if inside foreach (block 1.1.1) is reported after the whole "
          "command (error 1200); its inner line maps to block 1.1.1, which is selected; block 2 never runs");
    click(panel->check);
    wait([&] { return panel->checkFinished; },60000);
    bool nestedCheck=false;
    for(const auto &m: panel->mapped)
        if(m.origin=="check") {
            log<<"mapped check code "<<m.code<<" line "<<m.line<<" -> block "<<m.location.label<<": "
               <<m.location.explanation<<'\n';
            nestedCheck|=m.code=="1200" && m.location.statement==errPrint;
        }
    check(!panel->checkAccepted && nestedCheck && panel->runStatus->text().startsWith("Check failed at block 1.1.1"),
          "Check maps the same nested error to block 1.1.1 from the datafile's line numbers");

    probe.stop(); wait([&] { return probe.finished; },10000);

    // ---- 7. evidence ------------------------------------------------------------------
    panel->openProgram(jsonPath,&why);
    shell.programDock->raise();
    if(auto *scroll=qobject_cast<QScrollArea *>(shell.programDock->widget())) scroll->ensureWidgetVisible(panel->blocks);
    QTest::qWait(150);
    check(doc().serialize()==json && shell.programDock->grab().save(QDir(directory).filePath("v10-program-dock.png")),
          "the saved nested program reopens in the dock; screenshot saved");
    QFile map(QDir(directory).filePath("sourcemap.txt"));
    if(map.open(QIODevice::WriteOnly|QIODevice::Text)) {
        QTextStream out(&map);
        out<<"# v10-control-generated.cmd line spans\n";
        for(const auto &span: emission.spans)
            out<<"line "<<span.line<<" "<<span.role<<" block "<<program.label(span.authorId)<<'\n';
        out<<"\n# fields\n";
        for(const auto &span: emission.fields)
            out<<"line "<<span.line<<" bytes "<<span.byteBegin<<"-"<<span.byteEnd<<" block "
               <<program.label(span.authorId)<<" "<<span.role<<" = "
               <<QString::fromUtf8(emission.source.mid(span.byteBegin,span.byteEnd-span.byteBegin))<<'\n';
    }
    shell.setAuthorMode(false);
    log<<"checks "<<count<<'\n'<<"RESULT "<<(passed?"PASS":"FAIL")<<'\n';
    return passed?0:1;
}
