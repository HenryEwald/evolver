// V11 acceptance gate: procedures, functions and data.
//
// A program is built entirely through the real Program dock, its callable
// browser and the Expression builder on fe/cube.fe:
//   - a global variable and a global array;
//   - a procedure fill_vals ( real base, integer nvals ) whose body declares
//     a local, loops over it and assigns array elements;
//   - a function real sum_vals ( integer upto ) whose body declares a local
//     that shadows the global, a local loop counter and a local constant-size
//     array, and returns a value computed from them;
//   - call blocks of the procedure (one prepared from the callable browser)
//     and calls of the function placed into expressions with builder gestures,
//     including inside an element loop and in an expression that calls it
//     twice (side-effect order).
// Its Run in the active engine and an independently handwritten command file
// in a separate real engine print the same output in the same order; the
// read-section Check prints it too.  Scoped renames follow only the
// references that resolve to the renamed entity; Undo restores the same
// declaration AuthorIds.  Invalid bindings made with dock gestures are
// explained before any engine, and a fresh real engine confirms each cited
// error (or the measured behaviour) on the emitted text.  A runtime error
// inside a procedure body maps to the inner block.
#include "authoring/programdocument.h"
#include "authoring/validation.h"
#include "actions.h"
#include "engine.h"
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
#include <QTreeWidget>
#include <QtTest/QTest>

using namespace Authoring;

namespace {

// As in the V09 and V10 gates: prompt echo removed, the heap statistic masked.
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

}

int verifyProcedures(Shell &shell,Engine &active,const QString &engineExecutable,const QString &directory)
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
    check(readFile("planning/gui/validation/V10-native/checks.txt").contains("RESULT PASS"),
          "prerequisite V10 gate evidence records RESULT PASS");
    check(wait([&] { return active.ready && active.haveState; }),"active simulation reaches a ready boundary");
    check(shell.loadedModelPath.endsWith("fe/cube.fe"),"the active simulation loaded fe/cube.fe");
    const auto activeGeneration=active.stateGeneration,activeRevision=active.stateRevision;

    shell.setAuthorMode(true);
    auto *panel=shell.programPanel;
    auto *expressions=shell.expressionPanel;
    check(panel && expressions && shell.programDock && shell.programDock->isVisible() && panel->callableName &&
          panel->parameterList && panel->addParameter && panel->dataType && panel->dimensions && panel->indices &&
          panel->callTarget && panel->callArguments && panel->callables && panel->callSelected && panel->useInBuilder &&
          panel->blockKind->findData("procedure")>=0 && panel->blockKind->findData("function")>=0 &&
          panel->blockKind->findData("local")>=0 && panel->blockKind->findData("define_array")>=0 &&
          panel->blockKind->findData("return")>=0 && panel->blockKind->findData("call")>=0,
          "the Program dock carries the V11 controls: procedure, function, local, define array, return and call "
          "blocks, parameter list, types, dimensions, indexes, call target and arguments, and the callable browser");
    shell.programDock->raise();
    QTest::qWait(100);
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
    auto text=[&](const AuthorId &id) {
        QString error;
        const auto *s=doc().find(id);
        return s?doc().statementSource(*s,&error):QString();
    };
    auto assignment=[&](const QString &name,const QString &op,const QString &value,const QString &indices={}) {
        kind("assignment"); panel->variableName->setCurrentText(name);
        panel->assignOperator->setCurrentText(op); panel->expression->setText(value);
        panel->indices->setPlainText(indices);
    };
    auto local=[&](const QString &name) { kind("local"); panel->variableName->setCurrentText(name); };
    auto printf_=[&](const QString &format,const QString &values) {
        kind("printf"); panel->format->setText(format); panel->values->setPlainText(values);
    };
    auto clearParameters=[&] {
        for(int guard=0;panel->parameterList->count()>0 && guard<20;++guard) {
            panel->parameterList->setCurrentRow(0);
            click(panel->removeParameter);
        }
    };
    auto parameter=[&](const QString &type,const QString &name) {
        combo(panel->parameterType,type); panel->parameterName->setText(name); click(panel->addParameter);
    };
    // Builder gestures.
    auto builderReset=[&] { expressions->builder.reset(Expressions::hole()); expressions->refresh(); };
    auto literal=[&](const QString &lexeme) { expressions->literal->setText(lexeme); click(expressions->setLiteral); };
    auto combine=[&](const QString &op) {
        expressions->operatorChoice->setCurrentIndex(expressions->operatorChoice->findData(op));
        click(expressions->combine);
    };
    auto selectRoot=[&] {
        // A click on the root row of the builder's tree.
        auto *top=expressions->tree->topLevelItem(0);
        expressions->tree->setCurrentItem(top);
        QTest::qWait(10);
        return expressions->builder.selection().isEmpty();
    };
    auto useCallable=[&](const QString &key) {
        panel->refresh();
        const bool found=panel->selectCallable(key);
        click(panel->useInBuilder);
        return found;
    };
    auto hasCode=[&](const QString &code,const AuthorId &id,const QString &cited={}) {
        for(const auto &d: doc().validate(editor.modelParameters,editor.engineSymbols))
            if(d.code==code && (id.isEmpty() || d.authorId==id) && (cited.isEmpty() || d.message.contains(cited)))
                return d.message;
        return QString();
    };

    click(panel->newProgram);

    // ---- 1. the program through the widgets ----------------------------------------
    // 1: acc := 100 (a global the function's local shadows)
    assignment("acc",":=","100");
    const auto idAcc=add("after");
    // 2: define vals real[4]
    kind("define_array"); panel->variableName->setCurrentText("vals"); combo(panel->dataType,"real");
    panel->dimensions->setPlainText("4");
    const auto idVals=add("after");
    // 3: procedure fill_vals ( real base, integer nvals )
    kind("procedure"); panel->callableName->setText("fill_vals"); clearParameters();
    parameter("real","base"); parameter("integer","nvals");
    const auto idFill=add("after");
    //   3.1 local kk
    local("kk");
    const auto idKk=add("body");
    //   3.2 for ( kk := 1 ; kk <= nvals ; kk += 1 ) { 3.2.1 vals[kk] := base * kk + acc / 100 }
    kind("for"); panel->forInit->setText("kk := 1"); panel->condition->setText("kk <= nvals");
    panel->forStep->setText("kk += 1");
    const auto idFillFor=add("after");
    assignment("vals",":=","base * kk + acc / 100","kk");
    const auto idFillElement=add("body");
    //   3.3 printf
    select(idFillFor);
    printf_("V11 fill %g %g %g\\n","base\nnvals\nkk");
    const auto idFillReport=add("after");
    const auto *fillBlock=doc().find(idFill);
    const auto fillId=fillBlock?fillBlock->variable:AuthorId();
    check(text(idFill)=="procedure fill_vals ( real base, integer nvals ) {" && doc().label(idKk)=="3.1" &&
          text(idKk)=="local kk" && text(idFillElement)=="vals[kk] := base * kk + acc / 100" &&
          doc().label(idFillElement)=="3.2.1" && doc().label(idFillReport)=="3.3" && text(idVals)=="define vals real[4]",
          "block 2 defines the global array vals; block 3 defines procedure fill_vals ( real base, integer nvals ) "
          "with the parameter list gestures; its body declares local kk (3.1), loops over it (3.2) assigning the "
          "array element vals[kk] (3.2.1) and reports (3.3)");
    {
        const auto *loop=doc().find(idFillFor);
        const auto *kkLocal=doc().variable(doc().find(idKk)->variable);
        const auto *elementTarget=doc().variable(doc().find(idFillElement)->variable);
        const auto *accRead=doc().resolveAt("acc",idFillElement);
        const auto *baseRead=doc().resolveAt("base",idFillElement);
        check(loop && loop->init.size()==1 && kkLocal && kkLocal->role=="local" && kkLocal->owner==idKk &&
              loop->init[0].variable==kkLocal->authorId && elementTarget && elementTarget->role=="global" &&
              elementTarget->authorId==doc().find(idVals)->variable && accRead &&
              accRead->authorId==doc().find(idAcc)->variable && baseRead && baseRead->role=="parameter" &&
              baseRead->owner==idFill,
              "bindings are explicit: the for loop's kk := 1 is bound to local kk of block 3.1, the element "
              "assignment to the global array of block 2, and inside the body 'acc' resolves to the global of "
              "block 1 and 'base' to fill_vals's parameter");
    }

    // 4: function real sum_vals ( integer upto )
    select(idFill);
    kind("function"); panel->callableName->setText("sum_vals"); combo(panel->dataType,"real"); clearParameters();
    parameter("integer","upto");
    const auto idSum=add("after");
    const auto sumId=doc().find(idSum)?doc().find(idSum)->variable:AuthorId();
    local("acc");
    const auto idLocalAcc=add("body");
    local("jj");
    const auto idJj=add("after");
    local("pair");
    const auto idPairLocal=add("after");
    kind("define_array"); panel->variableName->setCurrentText("pair"); combo(panel->dataType,"real");
    panel->dimensions->setPlainText("2");
    const auto idPair=add("after");
    assignment("acc",":=","0");
    const auto idAccZero=add("after");
    kind("for"); panel->forInit->setText("jj := 1"); panel->condition->setText("jj <= upto");
    panel->forStep->setText("jj += 1");
    const auto idSumFor=add("after");
    // 4.6.1 acc += vals[jj]: the element from the callable browser.
    builderReset();
    const bool pickedJj=expressions->pick("symbol:jj");
    const bool indexed=useCallable("array:vals:1");
    const auto elementSource=expressions->builder.source();
    assignment("acc","+=",QString());
    click(panel->expressionFromBuilder);
    const auto idAccPlus=add("body");
    select(idSumFor);
    assignment("pair",":=","acc","1");
    const auto idPair1=add("after");
    assignment("pair",":=","acc * upto","2");
    const auto idPair2=add("after");
    printf_("V11 sum_vals %g -> %g %g\\n","upto\npair[1]\npair[2]");
    const auto idSumReport=add("after");
    kind("return"); panel->expression->setText("pair[1] + pair[2] / 10");
    const auto idReturn=add("after");
    check(pickedJj && indexed && elementSource=="vals[jj]" && text(idAccPlus)=="acc += vals[jj]" &&
          text(idSum)=="function real sum_vals ( integer upto ) {" && text(idPair)=="define pair real[2]" &&
          text(idReturn)=="return pair[1] + pair[2] / 10" && doc().label(idReturn)=="4.10" &&
          doc().label(idAccPlus)=="4.6.1",
          "block 4 defines function real sum_vals ( integer upto ): locals acc, jj and pair (4.1-4.3), the local "
          "constant-size array pair (4.4), a loop adding vals[jj] (4.6.1, the element placed with the callable "
          "browser's 'Use in expression builder'), element assignments pair[1] and pair[2] and return (4.10)");
    {
        const auto *localAcc=doc().variable(doc().find(idLocalAcc)->variable);
        const auto *zeroTarget=doc().variable(doc().find(idAccZero)->variable);
        const auto *plusTarget=doc().variable(doc().find(idAccPlus)->variable);
        const auto *pairTarget=doc().variable(doc().find(idPair1)->variable);
        const auto *pairLocal=doc().variable(doc().find(idPairLocal)->variable);
        const auto *jjInit=doc().find(idSumFor);
        const auto *jjLocal=doc().variable(doc().find(idJj)->variable);
        check(localAcc && localAcc->role=="local" && zeroTarget==localAcc && plusTarget==localAcc &&
              localAcc->authorId!=doc().find(idAcc)->variable && pairTarget==pairLocal &&
              doc().find(idPair)->variable==pairLocal->authorId && jjInit && jjInit->init.value(0).variable==jjLocal->authorId &&
              doc().resolveAt("acc",idSumReport)==localAcc && doc().resolveAt("acc",idFillElement)->role=="global",
              "the function's 'acc' blocks bind to its local acc (a different AuthorId from the global of block 1), "
              "pair's define and element assignments to the local pair, and jj := 1 to the local jj; the "
              "procedure still reads the global acc");
    }

    // 5: fill_vals(1.5, 4): a call prepared from the callable browser.
    select(idSum);
    panel->refresh();
    const bool listed=panel->selectCallable("program:"+fillId) && panel->selectCallable("program:"+sumId) &&
                      panel->selectCallable("array:vals:1");
    panel->selectCallable("program:"+fillId);
    click(panel->callSelected);
    const bool prepared=panel->blockKind->currentData().toString()=="call" &&
                        panel->callTarget->currentData().toString()==fillId;
    panel->callArguments->setPlainText("1.5\n4");
    const auto idCall1=add("after");
    // 6: print vals
    kind("print"); panel->expression->setText("vals");
    add("after");
    // 7: printf "V11 result ...", sum_vals(3), acc: the call from builder gestures.
    builderReset();
    literal("3");
    useCallable("program:"+sumId);
    const auto callSource=expressions->builder.source();
    printf_("V11 result %.17g %g\\n",QString());
    click(panel->valueFromBuilder);
    panel->values->setPlainText(panel->values->toPlainText()+"\nacc");
    const auto idResult=add("after");
    // 8: grand := sum_vals(2) * 2 + sum_vals(4), built with gestures.
    builderReset();
    literal("2");
    useCallable("program:"+sumId);
    combine("*");
    literal("2");
    const bool rooted=selectRoot();
    combine("+");
    literal("4");
    useCallable("program:"+sumId);
    const auto grandSource=expressions->builder.source();
    assignment("grand",":=",QString());
    click(panel->expressionFromBuilder);
    const auto idGrand=add("after");
    printf_("V11 total %.17g\\n","grand");
    add("after");
    check(listed && prepared && text(idCall1)=="fill_vals(1.5, 4)" && callSource=="sum_vals(3)" &&
          doc().find(idResult)->values==QVector<QString>({"sum_vals(3)","acc"}) && rooted &&
          grandSource=="sum_vals(2) * 2 + sum_vals(4)" && text(idGrand)=="grand := sum_vals(2) * 2 + sum_vals(4)",
          "the callable browser lists fill_vals, sum_vals and vals; 'Call in a new block' prepares the call block "
          "fill_vals(1.5, 4) (block 5, bound to the procedure by AuthorId); 'Use in expression builder' makes "
          "sum_vals(3) and sum_vals(2) * 2 + sum_vals(4) with builder gestures");
    // 10: foreach vertex vt where vt.id <= 3 do { printf ..., vt.id, sum_vals(vt.id) }
    kind("foreach");
    combo(panel->selectorElement,"vertex"); combo(panel->selectorSource,"all"); panel->refresh();
    panel->selectorBinding->setText("vt"); panel->selectorWhere->setText("vt.id <= 3");
    const auto idEach=add("after");
    printf_("V11 v %d %.10f\\n","vt.id\nsum_vals(vt.id)");
    add("body");
    // 11: fill_vals(total_energy, 2) with the call target chosen directly.
    select(idEach);
    kind("call"); combo(panel->callTarget,fillId); panel->callArguments->setPlainText("total_energy\n2");
    const auto idCall2=add("after");
    kind("print"); panel->expression->setText("vals");
    add("after");
    printf_("V11 final %.17g %g %.17g\\n","vals[1] + vals[2] + vals[3] + vals[4]\nacc\ntotal_energy");
    const auto idLast=add("after");
    check(text(idCall2)=="fill_vals(total_energy, 2)" && doc().statements.size()==13 && doc().label(idLast)=="13",
          "blocks 10-13: a foreach over vertices calling sum_vals(vt.id), the call fill_vals(total_energy, 2), "
          "print vals and the final report");
    {
        const auto diagnostics=doc().validate(editor.modelParameters,editor.engineSymbols);
        for(const auto &d: diagnostics)
            log<<"program_diagnostic "<<(d.severity==Diagnostic::Error?"error ":"warning ")<<d.code<<" block "
               <<doc().label(d.authorId)<<": "<<d.message<<'\n';
        check(!ProgramDocument::hasErrors(diagnostics) && panel->run->isEnabled() && panel->check->isEnabled(),
              "the finished program validates with no errors; Check and Run are enabled");
    }
    // Variables table and callable browser.
    {
        QStringList rows;
        for(int r=0;r<panel->variables->rowCount();++r)
            rows<<panel->variables->item(r,0)->text()+" | "+panel->variables->item(r,3)->text();
        log<<"variables "<<rows.join(" ; ")<<'\n';
        bool localRow=false,parameterRow=false,arrayRow=false,functionRow=false;
        for(const auto &r: rows) {
            localRow|=r.startsWith("acc | local of block 4.1");
            parameterRow|=r.startsWith("base | real parameter of fill_vals");
            arrayRow|=r.startsWith("vals | global array, 1 dimension");
            functionRow|=r.startsWith("sum_vals | function defined by block 4");
        }
        QStringList browser;
        for(int g=0;g<panel->callables->topLevelItemCount();++g)
            for(int i=0;i<panel->callables->topLevelItem(g)->childCount();++i)
                browser<<panel->callables->topLevelItem(g)->child(i)->text(0);
        log<<"browser "<<browser.mid(0,6).join(" ; ")<<'\n';
        check(localRow && parameterRow && arrayRow && functionRow &&
              browser.contains("procedure fill_vals ( real base, integer nvals )") &&
              browser.contains("function real sum_vals ( integer upto )") && browser.contains("array vals[ ]") &&
              browser.contains("sqrt(x)"),
              "the variables table states each entity's kind and scope (local of block 4.1, parameter of "
              "fill_vals, global array, function of block 4); the browser lists the program's signatures, its "
              "array and the math functions");
    }

    // ---- 2. emission, source map, persistence --------------------------------------
    const auto program=doc();
    const auto emission=program.emitCommandFile();
    const auto source=QString::fromUtf8(emission.source);
    save("v11-procedures-generated.cmd",emission.source);
    // 21b: a for header's comment also names its initializer and increment.
    auto forIds=[&](const QString &id) {
        const auto *loop=doc().find(id);
        QString ids=id;
        if(loop && !loop->init.isEmpty()) ids+=" init "+loop->init.first().authorId;
        if(loop && !loop->step.isEmpty()) ids+=" step "+loop->step.first().authorId;
        return ids;
    };
    const QStringList expectedLines={
        "acc := 100  // @author "+idAcc,
        "define vals real[4]  // @author "+idVals,
        "procedure fill_vals ( real base, integer nvals ) {  // @author "+idFill,
        "  local kk;  // @author "+idKk,
        "  for ( kk := 1 ; kk <= nvals ; kk += 1 ) {  // @author "+forIds(idFillFor),
        "    vals[kk] := base * kk + acc / 100;  // @author "+idFillElement,
        "}  // @author "+idFill,
        "function real sum_vals ( integer upto ) {  // @author "+idSum,
        "  define pair real[2];  // @author "+idPair,
        "    acc += vals[jj];  // @author "+idAccPlus,
        "  return pair[1] + pair[2] / 10;  // @author "+idReturn,
        "fill_vals(1.5, 4)  // @author "+idCall1,
        "grand := sum_vals(2) * 2 + sum_vals(4)  // @author "+idGrand};
    bool structure=true;
    const auto sourceLines=source.split('\n');
    for(const auto &line: expectedLines) {
        const bool found=sourceLines.contains(line);
        if(!found) log<<"missing emitted line: "<<line<<'\n';
        structure&=found;
    }
    check(structure && program.emitCommandFile().source==emission.source,
          "emission is deterministic: definition headers with typed parameter lists and '{', one line per "
          "inner block with ';', local, define, indexed assignment, return and call lines");
    auto fieldText=[&](const AuthorId &id,const QString &role) {
        for(const auto &span: emission.fields)
            if(span.authorId==id && span.role==role)
                return QString::fromUtf8(emission.source.mid(span.byteBegin,span.byteEnd-span.byteBegin));
        return QString();
    };
    bool spans=true;
    for(const auto &row: program.rows()) {
        const auto &s=*row.statement;
        QStringList roles;
        for(const auto &span: emission.spans) if(span.authorId==s.authorId) roles<<span.role;
        QStringList wanted;
        if(row.slot=="init" || row.slot=="step") wanted={};
        else if(s.isCompound()) wanted={"statement","close"};
        else wanted={"statement"};
        if(row.depth==0) wanted<<"separator";
        if(roles!=wanted) { spans=false; log<<"spans of "<<program.label(s.authorId)<<": "<<roles.join(',')<<'\n'; }
    }
    check(spans && fieldText(idFill,"name")=="fill_vals" && fieldText(idFill,"parameter:0")=="base" &&
          fieldText(idFill,"parameter:1")=="nvals" && fieldText(idSum,"return_type")=="real" &&
          fieldText(idSum,"name")=="sum_vals" && fieldText(idSum,"parameter:0")=="upto" &&
          fieldText(idKk,"variable")=="kk" && fieldText(idVals,"variable")=="vals" && fieldText(idVals,"type")=="real" &&
          fieldText(idVals,"value:0")=="4" && fieldText(idFillElement,"index:0")=="kk" &&
          fieldText(idFillElement,"expression")=="base * kk + acc / 100" && fieldText(idReturn,"expression")==
          "pair[1] + pair[2] / 10" && fieldText(idCall1,"callee")=="fill_vals" && fieldText(idCall1,"value:0")=="1.5" &&
          fieldText(idCall1,"value:1")=="4",
          "every block owns its lines (a definition its header, close and separator) and field spans give the "
          "callable name, return type, each parameter, local and array names, type, dimension, index, return "
          "value, callee and each argument their exact bytes");
    const auto json=program.serialize();
    ProgramEditor reopened;
    QString why;
    check(reopened.load(json,&why) && reopened.program().serialize()==json &&
          reopened.program().emitCommandFile().source==emission.source && json.contains("\"format_version\": 1") &&
          json.contains("\"role\": \"parameter\"") && json.contains("\"kind\": \"call\""),
          "the document persists as JSON (format_version 1, entity roles, types and owners as optional fields) and "
          "reopens with the same AuthorIds and the same bytes");
    const QString generatedPath=QDir(directory).absoluteFilePath("v11-procedures-generated.cmd");
    const QString jsonPath=QDir(directory).absoluteFilePath("v11-procedures.evprogram.json");
    const QString datafilePath=QDir(directory).absoluteFilePath("v11-cube-procedures.fe");
    panel->checkModel->setCurrentIndex(panel->checkModel->findData("loaded"));
    check(panel->exportCommandFile(generatedPath,&why) && panel->saveProgram(jsonPath,&why) &&
          panel->exportDatafile(datafilePath,&why),
          "the .cmd, the program JSON and fe/cube.fe with the program as its read section are saved");

    // ---- 3. scoped renames and Undo ------------------------------------------------
    const auto valid=doc().serialize();
    auto restore=[&] {
        while(doc().serialize()!=valid && editor.canUndo()) click(panel->undo);
        return doc().serialize()==valid;
    };
    auto renameEntity=[&](const QString &name,const QString &role,const QString &to) {
        int row=-1;
        for(int r=0;r<panel->variables->rowCount();++r)
            if(panel->variables->item(r,0)->text()==name &&
               panel->variables->item(r,3)->text().startsWith(role)) row=r;
        panel->variables->setCurrentCell(row,0);
        panel->renameTo->setText(to);
        click(panel->renameVariable);
        return row>=0 && panel->status->text().startsWith("Renamed");
    };
    {
        // The function's local acc -> run_sum: only the function body follows.
        const bool renamed=renameEntity("acc","local of block 4.1","run_sum");
        check(renamed && text(idAccZero)=="run_sum := 0" && text(idAccPlus)=="run_sum += vals[jj]" &&
              text(idPair1)=="pair[1] := run_sum" && text(idPair2)=="pair[2] := run_sum * upto" &&
              text(idLocalAcc)=="local run_sum" && text(idAcc)=="acc := 100" &&
              text(idFillElement)=="vals[kk] := base * kk + acc / 100" &&
              doc().find(idResult)->values.value(1)=="acc",
              "renaming the function's local acc to run_sum rewrites only the references inside sum_vals; the "
              "global acc of block 1, its read in fill_vals and the report of block 7 keep 'acc'");
        check(restore(),"Program Undo restores the valid program");
        // The global acc -> offset: the function's local keeps its name.
        const bool renamedGlobal=renameEntity("acc","global","offset");
        check(renamedGlobal && text(idAcc)=="offset := 100" &&
              text(idFillElement)=="vals[kk] := base * kk + offset / 100" &&
              doc().find(idResult)->values.value(1)=="offset" && text(idAccZero)=="acc := 0" &&
              text(idAccPlus)=="acc += vals[jj]" && text(idLocalAcc)=="local acc",
              "renaming the global acc to offset rewrites block 1, fill_vals's read and the reports; the local acc "
              "that shadows it inside sum_vals is untouched");
        check(restore(),"Program Undo restores the valid program");
        // A parameter and the function.
        const bool renamedParameter=renameEntity("base","real parameter","start");
        const bool parameterFollows=text(idFill)=="procedure fill_vals ( real start, integer nvals ) {" &&
            text(idFillElement)=="vals[kk] := start * kk + acc / 100" &&
            doc().find(idFillReport)->values.value(0)=="start";
        check(restore(),"Program Undo restores the valid program");
        const bool renamedFunction=renameEntity("sum_vals","function","total_of");
        const bool functionFollows=text(idSum)=="function real total_of ( integer upto ) {" &&
            doc().find(idResult)->values.value(0)=="total_of(3)" &&
            text(idGrand)=="grand := total_of(2) * 2 + total_of(4)";
        check(renamedParameter && parameterFollows && renamedFunction && functionFollows,
              "renaming parameter base rewrites fill_vals's header and body; renaming the function rewrites every "
              "call in expressions");
        check(restore() && doc().find(idFill)->parameters==program.find(idFill)->parameters &&
              doc().find(idLocalAcc)->variable==program.find(idLocalAcc)->variable,
              "Program Undo restores the exact document with the same declaration AuthorIds");
        // Delete a declaration and Undo.
        select(idPairLocal);
        click(panel->deleteBlock);
        const bool marked=!hasCode("binding_scope",idPair).isEmpty() || !hasCode("binding_shadowed",idPair).isEmpty() ||
                          !hasCode("array_before_define",idPair1).isEmpty();
        click(panel->undo);
        check(marked && doc().serialize()==valid && active.stateRevision==activeRevision,
              "deleting 'local pair' leaves its define and element blocks bound to an entity no longer in scope, "
              "which is explained; Program Undo restores it; the simulation is untouched");
    }

    // ---- 4. invalid bindings, explained ---------------------------------------------
    struct Invalid { QString name,code,cited,expectOutput; QByteArray source; };
    QVector<Invalid> invalid;
    auto keep=[&](const QString &name,const QString &code,const QString &cited,const AuthorId &id,bool made,
                  const QString &expectOutput={}) {
        auto message=hasCode(code,id);
        for(const auto &alternative: cited.split('|'))
            if(!message.contains(alternative)) message.clear();
        log<<"invalid "<<name<<": "<<(message.isEmpty()?"(no diagnostic)":message)<<'\n';
        const bool marked=!panel->run->isEnabled() && !panel->check->isEnabled();
        check(!message.isEmpty() && marked && made,
              "invalid "+name+" is explained before any engine ("+code+(cited.isEmpty()?QString():", cites "+cited)+
              ") and blocks Check and Run");
        invalid.append({name,code,cited,expectOutput,doc().emitCommandFile().source});
    };
    // a. the call moved above the procedure's definition.
    select(idCall1); click(panel->moveUp); click(panel->moveUp);
    keep("call of fill_vals moved above its definition","call_before_definition","2380",idCall1,
         doc().label(idCall1)=="3");
    check(restore(),"Program Undo restores the valid program");
    // b. one argument removed.
    select(idCall1); kind("call"); panel->callArguments->setPlainText("1.5"); click(panel->updateBlock);
    keep("fill_vals called with one argument","call_arity","2623",idCall1,text(idCall1)=="fill_vals(1.5)");
    check(restore(),"Program Undo restores the valid program");
    // c. a function call with two arguments.
    select(idResult); printf_("V11 result %.17g %g\\n","sum_vals(3, 1)\nacc"); click(panel->updateBlock);
    keep("sum_vals called with two arguments","arity","2620",idResult,doc().find(idResult)->values.value(0)=="sum_vals(3, 1)");
    check(restore(),"Program Undo restores the valid program");
    // d. the report reading local kk and parameter base moved out of the procedure.
    select(idFillReport); click(panel->outdentBlock);
    keep("fill_vals's report (reads kk, base) moved out of the procedure","local_scope","2381",idFillReport,
         doc().label(idFillReport)=="4");
    check(restore(),"Program Undo restores the valid program");
    // e. two indexes on a one-dimensional array.
    select(idFillElement); assignment("vals",":=","base * kk + acc / 100","kk\n1"); click(panel->updateBlock);
    keep("vals[kk][1] assigned on a one-dimensional array","array_indexes","3267",idFillElement,
         text(idFillElement)=="vals[kk][1] := base * kk + acc / 100");
    check(restore(),"Program Undo restores the valid program");
    // f. the local array sized by the parameter.
    select(idPair); kind("define_array"); panel->variableName->setCurrentText("pair"); combo(panel->dataType,"real");
    panel->dimensions->setPlainText("upto"); click(panel->updateBlock);
    keep("local array pair sized by parameter upto","array_local_dynamic","3209|2046",idPair,
         text(idPair)=="define pair real[upto]");
    check(restore(),"Program Undo restores the valid program");
    // g. the local's assignment moved above the local declaration.
    select(idAccZero);
    for(int i=0;i<4;++i) click(panel->moveUp);
    keep("acc := 0 (bound to the local) moved above 'local acc'","binding_scope","global",idAccZero,
         doc().label(idAccZero)=="4.1","V11 result 15.6 0");
    check(restore(),"Program Undo restores the valid program");
    // h. a procedure in an expression.
    select(idResult); printf_("V11 result %.17g %g\\n","fill_vals(1, 2)\nacc"); click(panel->updateBlock);
    keep("procedure fill_vals used in an expression","procedure_in_expression","2333|3893",idResult,
         doc().find(idResult)->values.value(0)=="fill_vals(1, 2)");
    check(restore(),"Program Undo restores the valid program");
    // i. a function's return without a value.
    select(idReturn); kind("return"); panel->expression->setText(QString()); click(panel->updateBlock);
    keep("sum_vals's return without a value","return_value",QString(),idReturn,text(idReturn)=="return");
    check(restore(),"Program Undo restores the valid program");
    // Refusals that record nothing.
    {
        const int cursor=editor.historyCursor();
        QStringList reasons;
        select(idFill);
        kind("procedure"); panel->callableName->setText("fill_vals");
        parameter("integer","nvals");
        reasons<<panel->status->text();
        parameter("real","count");
        reasons<<panel->status->text();
        select(idLast);
        kind("procedure"); panel->callableName->setText("acc"); clearParameters(); place("after");
        click(panel->addBlock);
        reasons<<panel->status->text();
        kind("function"); panel->callableName->setText("sqrt"); click(panel->addBlock);
        reasons<<panel->status->text();
        kind("local"); panel->variableName->setCurrentText("length"); click(panel->addBlock);
        reasons<<panel->status->text();
        for(const auto &r: reasons) log<<"refusal: "<<r<<'\n';
        check(reasons[0].contains("2613") && reasons[1].contains("count") && reasons[2].contains("acc") &&
              reasons[3].contains("3704") && reasons[4].contains("length") && editor.historyCursor()==cursor &&
              doc().serialize()==valid,
              "a duplicate parameter (2613), a keyword parameter name, a procedure named like the variable acc, a "
              "function named sqrt (3704) and a local named like an attribute are refused with a reason and "
              "record nothing");
    }

    // ---- 5. the program in real engines ----------------------------------------------
    check(active.stateGeneration==activeGeneration && active.stateRevision==activeRevision,
          "authoring the program left the active simulation untouched");
    const auto runStart=active.stdoutBytes.size();
    click(panel->run);
    check(wait([&] { return active.busy() || (active.stdoutBytes.size()>runStart && active.ready); },10000) &&
          wait([&] { return active.ready && !active.busy(); },180000) && shell.lastDispatched.startsWith("read \""),
          "Run sends the whole emitted file through the registry's read action and the simulation finishes it");
    QTest::qWait(300);
    const auto guiOutput=programOutput(active.stdoutBytes.mid(runStart));
    save("gui-run-stdout.txt",active.stdoutBytes.mid(runStart));
    bool runErrors=false;
    for(const auto &m: panel->mapped) runErrors|=m.origin=="run";

    auto launch=[&](Engine &engine) {
        engine.launch(engineExecutable,root.filePath("fe/cube.fe"),root.absolutePath());
        return wait([&] { return (engine.ready && engine.haveState) || engine.failed || engine.finished; }) &&
               engine.ready && !engine.failed;
    };
    auto readIn=[&](Engine &engine,const QString &path,QByteArray *out) {
        const auto start=engine.stdoutBytes.size();
        const int diagnosticsBefore=engine.diagnostics.size();
        const bool ok=engine.submit("read "+Actions::quoteString(path)) &&
            wait([&] { return engine.busy() || engine.stdoutBytes.size()>start; },10000) &&
            wait([&] { return engine.ready && !engine.busy(); },180000);
        QTest::qWait(300);
        if(out) *out=engine.stdoutBytes.mid(start);
        QStringList codes;
        for(int i=diagnosticsBefore;i<engine.diagnostics.size();++i)
            if(engine.diagnostics[i].severity=="error") codes<<engine.diagnostics[i].code;
        return ok?codes:QStringList{"no-completion"};
    };
    Engine probe(nullptr);
    check(launch(probe),"a separate real engine loads fe/cube.fe");
    QByteArray handBytes;
    const auto handCodes=readIn(probe,root.filePath("planning/gui/fixtures/authoring/v11-procedures-handwritten.cmd"),
                                &handBytes);
    save("handwritten-run-stdout.txt",handBytes);
    const auto handOutput=programOutput(handBytes);
    probe.stop(); wait([&] { return probe.finished; },10000);
    QFile table(QDir(directory).filePath("output-compare.txt"));
    table.open(QIODevice::WriteOnly|QIODevice::Text);
    QTextStream rows(&table);
    rows<<"# generated program in the active engine || handwritten file in a separate engine\n";
    int same=0;
    for(int i=0;i<qMax(guiOutput.size(),handOutput.size());++i) {
        const bool equal=guiOutput.value(i)==handOutput.value(i);
        same+=equal;
        rows<<(equal?"= ":"! ")<<guiOutput.value(i)<<"  ||  "<<handOutput.value(i)<<'\n';
    }
    rows.flush();
    log<<"output_lines generated "<<guiOutput.size()<<" handwritten "<<handOutput.size()<<" identical "<<same<<'\n';
    for(const auto &l: guiOutput) if(l.startsWith("V11 final") || l.startsWith("V11 total")) log<<"report "<<l<<'\n';
    log<<"run_errors "<<runErrors<<" handwritten_codes "<<handCodes.join(',')<<'\n';
    check(!runErrors && handCodes.isEmpty() && guiOutput.size()>=16 && guiOutput==handOutput,
          QString("the generated program and the handwritten script print the same %1 output lines in the same "
                  "order, with no engine error in either").arg(guiOutput.size()));
    const auto sums=guiOutput.filter(QRegularExpression("^V11 sum_vals "));
    check(guiOutput.value(0)=="V11 fill 1.5 4 5" && guiOutput.value(1)=="{2.5, 4,5.5, 7}" &&
          guiOutput.value(3)=="V11 result 15.6 100" &&
          sums.mid(1,2)==QStringList({"V11 sum_vals 2 -> 6.5 13","V11 sum_vals 4 -> 19 76"}) &&
          guiOutput.contains("V11 total 42.200000000000003") && guiOutput.contains("V11 fill 6 2 3") &&
          guiOutput.contains("{ 7,13,5.5, 7}") && guiOutput.last()=="V11 final 32.5 100 6",
          "scoping, arrays and return values: the procedure filled vals with 1.5*k+acc/100 (local kk ends at 5); "
          "sum_vals(3) returned 15.6 from its local array while the global acc stayed 100; in "
          "sum_vals(2) * 2 + sum_vals(4) the calls ran left to right (their reports in that order); the second "
          "call overwrote vals[1..2]");

    // Check: the model with the program as its read section, disposable engine.
    click(panel->check);
    check(wait([&] { return panel->checkFinished; },180000) && panel->checkAccepted,
          "Check runs fe/cube.fe with the program as its read section in a disposable engine and it is accepted");
    const auto checkOutput=programOutput(panel->checkStdout);
    save("check-stdout.txt",panel->checkStdout);
    save("check-datafile.fe",panel->checkDatafile);
    check(checkOutput.size()>=guiOutput.size() && checkOutput.mid(checkOutput.size()-guiOutput.size())==guiOutput,
          "the read-section run prints the same output lines in the same order as the command-file run");

    // After Run the engine publishes the program's callables; the browser
    // shows them once, as the program's.
    {
        wait([&] { panel->refresh(); for(const auto &symbol: editor.engineSymbols) if(symbol.name=="sum_vals") return true;
                   return false; },10000);
        for(const auto &symbol: editor.engineSymbols)
            if(symbol.kind=="procedure" || symbol.kind=="function" || symbol.kind=="array")
                log<<"engine_symbol "<<symbol.kind<<" "<<symbol.name<<" "<<symbol.argumentCount<<" "
                   <<symbol.argumentNames.join(',')<<'\n';
        QStringList engineRows;
        for(int g=0;g<panel->callables->topLevelItemCount();++g)
            if(panel->callables->topLevelItem(g)->text(0).startsWith("Engine"))
                for(int i=0;i<panel->callables->topLevelItem(g)->childCount();++i)
                    engineRows<<panel->callables->topLevelItem(g)->child(i)->text(0);
        bool published=false;
        for(const auto &symbol: editor.engineSymbols)
            published|=symbol.name=="sum_vals" && symbol.kind=="function" && symbol.argumentCount==1 &&
                       symbol.argumentNames==QStringList{"upto"};
        log<<"engine_browser "<<engineRows.join(" ; ")<<'\n';
        check(published && !engineRows.join(' ').contains("sum_vals") &&
              !ProgramDocument::hasErrors(doc().validate(editor.modelParameters,editor.engineSymbols)),
              "after Run the engine publishes sum_vals ( integer upto ) in its symbols; the browser lists it once, "
              "as the program's, and the program still validates");
    }

    // ---- 6. a fresh real engine confirms each explained problem -----------------------
    for(int i=0;i<invalid.size();++i) {
        const auto path=QDir(directory).absoluteFilePath(QString("v11-invalid-%1.cmd").arg(i+1));
        save(QFileInfo(path).fileName(),invalid[i].source);
        Engine fresh(nullptr);
        QByteArray out;
        const bool started=launch(fresh);
        const auto codes=started?readIn(fresh,path,&out):QStringList{"no-start"};
        fresh.stop(); wait([&] { return fresh.finished; },10000);
        const auto lines=programOutput(out);
        log<<"engine "<<invalid[i].name<<": "<<codes.join(',')<<'\n';
        if(!invalid[i].expectOutput.isEmpty()) {
            check(codes.isEmpty() && lines.contains(invalid[i].expectOutput),
                  "the engine confirms: "+invalid[i].name+" -> no error, but the global changes: '"+
                  invalid[i].expectOutput+"'");
        } else if(!invalid[i].cited.isEmpty()) {
            bool confirmed=false;
            for(const auto &alternative: invalid[i].cited.split('|')) confirmed|=codes.contains(alternative);
            check(confirmed,"the engine confirms: "+invalid[i].name+" -> error "+codes.join(','));
        } else {
            log<<"engine output "<<lines.filter("V11 result").join(" | ")<<'\n';
            check(codes.isEmpty() && !lines.contains("V11 result 15.6 100"),
                  "the engine confirms: "+invalid[i].name+" -> no error, but the result is not the returned value ("+
                  lines.filter("V11 result").value(0)+")");
        }
    }

    // ---- 7. a runtime error inside a procedure body maps to the inner block ------------
    click(panel->newProgram);
    kind("define_array"); panel->variableName->setCurrentText("errarr"); combo(panel->dataType,"real");
    panel->dimensions->setPlainText("2");
    add("after");
    kind("procedure"); panel->callableName->setText("put_one"); clearParameters(); parameter("integer","ii");
    const auto errProc=add("after");
    kind("print"); panel->expression->setText("ii");
    add("body");
    assignment("errarr",":=","1","ii");
    const auto errAssign=add("after");
    select(errProc);
    kind("call"); combo(panel->callTarget,doc().find(errProc)->variable); panel->callArguments->setPlainText("3");
    add("after");
    kind("print"); panel->expression->setText("77");
    add("after");
    save("v11-procedure-error.cmd",doc().emitCommandFile().source);
    const auto errorStart=active.stdoutBytes.size();
    click(panel->run);
    wait([&] { return active.busy() || active.stdoutBytes.size()>errorStart; },10000);
    wait([&] { return active.ready && !active.busy(); },60000);
    QTest::qWait(300);
    bool mappedRun=false;
    for(const auto &m: panel->mapped) {
        log<<"mapped "<<m.origin<<" code "<<m.code<<" line "<<m.line<<" -> block "<<m.location.label
           <<(m.location.exact?" exact":" approximate")<<": "<<m.location.explanation<<'\n';
        mappedRun|=m.origin=="run" && m.code=="2046" && m.location.statement==errAssign && m.location.exact;
    }
    bool sevenSeven=false;
    for(const auto &l: programOutput(active.stdoutBytes.mid(errorStart))) sevenSeven|=l.trimmed()=="77";
    check(mappedRun && panel->selectedBlock()==errAssign && doc().label(errAssign)=="2.2",
          "a run error in errarr[ii] := 1 inside procedure put_one (block 2.2), raised by the call put_one(3), "
          "maps through the message's inner line to block 2.2, which is selected");
    log<<"after_error_77 "<<sevenSeven<<'\n';
    click(panel->check);
    wait([&] { return panel->checkFinished; },60000);
    bool mappedCheck=false;
    for(const auto &m: panel->mapped)
        if(m.origin=="check") {
            log<<"mapped check code "<<m.code<<" line "<<m.line<<" -> block "<<m.location.label<<": "
               <<m.location.explanation<<'\n';
            mappedCheck|=m.code=="2046" && m.location.statement==errAssign;
        }
    check(!panel->checkAccepted && mappedCheck,"Check maps the same error to block 2.2 from the datafile's lines");

    // ---- 8. evidence ---------------------------------------------------------------------
    panel->openProgram(jsonPath,&why);
    shell.programDock->raise();
    if(auto *scroll=qobject_cast<QScrollArea *>(shell.programDock->widget())) scroll->ensureWidgetVisible(panel->blocks);
    QTest::qWait(150);
    check(doc().serialize()==json && shell.programDock->grab().save(QDir(directory).filePath("v11-program-dock.png")),
          "the saved program reopens in the dock; screenshot saved");
    QFile map(QDir(directory).filePath("sourcemap.txt"));
    if(map.open(QIODevice::WriteOnly|QIODevice::Text)) {
        QTextStream out(&map);
        out<<"# v11-procedures-generated.cmd line spans\n";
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
