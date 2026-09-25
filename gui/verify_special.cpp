// 21g gate: matrix and special expression functions.
//
// Through the real Expression builder and Program dock, a separate real
// engine and the plain CLI (bin/evolver.exe -p1), on fe/cube.fe:
//   1. the catalog is the lexer's and the grammar's: each of the nine
//      keywords of expr.matrix and expr.misc is a src/datafile.lex keyword
//      with the token src/command.yac declares, and the user functions are
//      exactly this build's src/userfunc.c userfunc[] table;
//   2. every form imports alone, in the spelling written, as a typed node
//      (no opaque region) and is emitted with the same text;
//   3. each value is built with picker and gesture widgets only (whole
//      arrays, quoted text, an element type and index, usr1 in an
//      integrand) and a program built in the dock defines arrays, multiplies
//      them with a matrix_multiply block and prints every function: its Run
//      in the active engine, a handwritten file in a separate engine and
//      both files in the CLI print the same lines;
//   4. what the engine refuses is refused before any engine with the
//      engine's error, and a real engine confirms each code; usr1 in a
//      command is refused because it crashes the CLI;
//   5. a datafile with usr1 in a constraint formula and usr2 in integrands
//      imports typed; its generated datafile loads in the CLI and agrees
//      with the handwritten file and with the explicit formulas;
//   6. the picker's Manual button reaches a local doc anchor for every
//      special and user function;
//   7. the sample programs have no expr.matrix or expr.misc source-only
//      node or block.
#include "authoring/programdocument.h"
#include "authoring/programsource.h"
#include "authoring/sourceimport.h"
#include "actions.h"
#include "engine.h"
#include "expressions.h"
#include "programs.h"
#include "shell.h"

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
#include <QProcess>
#include <QPushButton>
#include <QRegularExpression>
#include <QTextStream>
#include <QTreeWidget>
#include <QUrl>
#include <QtTest/QTest>
#include <cmath>
#include <functional>

using namespace Authoring;
using namespace Authoring::Expressions;

namespace {

// Lines that start with `21g `, prompts removed.
QStringList markedLines(const QByteArray &bytes)
{
    QStringList lines;
    for(auto line: QString::fromUtf8(bytes).replace("\r\n","\n").split('\n')) {
        line=line.trimmed();
        for(const auto &prompt: {QStringLiteral("Enter command:"),QStringLiteral("more>")})
            while(line.startsWith(prompt)) line=line.mid(prompt.size()).trimmed();
        if(line.startsWith("21g ")) lines<<line;
    }
    return lines;
}

// Every Special node of a tree, and every opaque row.
void specials(const Expr &e,QStringList &names,QStringList &opaque)
{
    if(e.kind==Kind::Special) names<<e.text;
    if(e.kind==Kind::Opaque) opaque<<e.coverageId;
    for(const auto &c: e.children) specials(c,names,opaque);
}

}

int verifySpecial(Shell &shell,Engine &active,const QString &engineExecutable,const QString &directory)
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
    auto writePath=[&](const QString &path,const QByteArray &bytes) {
        QFile file(path);
        return file.open(QIODevice::WriteOnly|QIODevice::Truncate) && file.write(bytes)==bytes.size();
    };
    auto evidence=[&](const QString &name) { return QDir(directory).absoluteFilePath(name); };
    QDir().mkpath(evidence("cli"));
    const auto evolverPath=QDir::toNativeSeparators(root.filePath("fe"))+";"+QDir::toNativeSeparators(root.filePath("doc"));
    // The plain CLI on a datafile, stdout and stderr merged in order; the
    // exit code and whether the process crashed are returned too.
    struct CliRun { QByteArray out; int exitCode=0; bool crashed=false; };
    auto cliOn=[&](const QString &name,const QString &datafile,const QStringList &commands) {
        QProcess process;
        auto environment=QProcessEnvironment::systemEnvironment();
        environment.insert("EVOLVERPATH",evolverPath);
        process.setProcessEnvironment(environment);
        process.setProcessChannelMode(QProcess::MergedChannels);
        process.setWorkingDirectory(root.absolutePath());
        process.setProgram(root.filePath("bin/evolver.exe"));
        process.setArguments({"-p1",datafile});
        process.start();
        process.write((commands.join('\n')+"\nq\nq\n").toUtf8());
        process.closeWriteChannel();
        if(!process.waitForFinished(180000)) { process.kill(); process.waitForFinished(5000); }
        CliRun run;
        run.out=process.readAll();
        run.exitCode=process.exitCode();
        run.crashed=process.exitStatus()==QProcess::CrashExit || process.exitCode()!=0;
        writePath(evidence("cli/"+name+".txt"),run.out+"\n[exit code "+QByteArray::number(run.exitCode)+
                  (process.exitStatus()==QProcess::CrashExit?", crash exit":"")+"]\n");
        return run;
    };
    auto cli=[&](const QString &name,const QStringList &commands) { return cliOn(name,"fe/cube.fe",commands).out; };

    // ---- 0. prerequisite and the active simulation -------------------------------------------
    check(readPath("planning/gui/validation/21f-internals/checks.txt").contains("RESULT PASS"),
          "prerequisite: the 21f gate evidence records RESULT PASS");
    check(wait([&] { return active.ready && active.haveState; }),"active simulation reaches a ready boundary");

    // ---- 1. the catalog is the lexer's, the grammar's and src/userfunc.c's ---------------------
    {
        const auto lex=QString::fromLatin1(readPath("src/datafile.lex"));
        const auto yac=QString::fromLatin1(readPath("src/command.yac"));
        const auto userfunc=QString::fromLatin1(readPath("src/userfunc.c"));
        // The lexer's rows for these tokens, in any keyword table.
        static const QRegularExpression row("\\{\\s*\"([a-z_]+)\"\\s*,\\s*((MATRIX_[A-Z]+|DOT|SIZEOF|IS_DEFINED|"
                                            "VALID_[A-Z]+)_)\\s*\\}");
        QMap<QString,QString> lexer;
        for(auto it=row.globalMatch(lex);it.hasNext();) { const auto m=it.next(); lexer.insert(m.captured(1),m.captured(2)); }
        QMap<QString,QString> catalog;
        bool declared=true; QStringList undeclared;
        for(const auto &f: specialFunctions()) {
            catalog.insert(f.name,f.token);
            if(!QRegularExpression("%(token|left|right|nonassoc)[^\\n]*\\b"+f.token+"\\b").match(yac).hasMatch()) { declared=false; undeclared<<f.token; }
        }
        QStringList lexText; for(auto it=lexer.begin();it!=lexer.end();++it) lexText<<it.key()+"="+it.value();
        check(lexer==catalog && catalog.size()==9 && declared,
              "the special-function catalog is the lexer's rows for these tokens, each declared by src/command.yac (%token, or %left for DOT_): "+
              lexText.join(", ")+(undeclared.isEmpty()?QString():"; undeclared: "+undeclared.join(' ')));
        // src/userfunc.c: REAL (*userfunc[])(REAL*) = {usr1,usr_poly};
        const auto table=QRegularExpression("REAL \\(\\*userfunc\\[\\]\\)\\(REAL\\*\\) = \\{([^}]*)\\}").match(userfunc);
        const auto entries=table.captured(1).split(',',Qt::SkipEmptyParts);
        check(table.hasMatch() && entries.size()==userFunctions().size() && userFunctions().size()==2 &&
              userFunctionNumber("usr1")==1 && userFunctionNumber("usr2")==2 && userFunctionNumber("USR1")<0 &&
              userFunctionNumber("usr")==0,
              QString("the user functions are this build's src/userfunc.c userfunc[] table: {%1} = usr1..usr%2; the "
                      "lexeme is case-sensitive lower-case 'usr' and digits (USR1 is a new identifier)")
                  .arg(table.captured(1).trimmed()).arg(userFunctions().size()));
    }

    // ---- 2. each form imports typed with its text kept --------------------------------------------
    {
        struct Fixture { QString text; Context::Where where; };
        const QList<Fixture> fixtures={
            {"matrix_determinant(aa)",Context::Command},{"MATRIX_DETERMINANT(aa)",Context::Command},
            {"matrix_inverse(aa, cc)",Context::Command},{"Matrix_Inverse(aa, cc) + 1",Context::Command},
            {"vv dot_product ww",Context::Command},{"vv DOT_PRODUCT ww + 1",Context::Command},
            {"2 * (vv dot_product ww)",Context::Command},{"-(vv dot_product ww)",Context::Command},
            {"sizeof(vv)",Context::Command},{"SIZEOF(\"hello\")",Context::Command},
            {"sizeof(datafilename)",Context::Command},{"is_defined(\"aa\")",Context::Command},
            {"IS_DEFINED(\"vv\") ? 1 : 0",Context::Command},{"valid_element(vertex[1])",Context::Command},
            {"valid_element(VERTICES[vertex_count])",Context::Command},{"valid_element(facetedge[2])",Context::Command},
            {"valid_constraint(1)",Context::Command},{"valid_boundary(connum + 1)",Context::Command},
            {"usr1",Context::MethodIntegrand},{"z - 0.1 * usr1",Context::ConstraintFormula},
            {"usr2 * 0.5",Context::MethodIntegrand}};
        int typed=0; QStringList bad,lines;
        for(const auto &f: fixtures) {
            Context context; context.where=f.where; context.allowUnknownSymbols=true;
            context.arrays={{"aa",2},{"cc",2},{"vv",1},{"ww",1}};
            context.parameters={"connum"};
            const auto parsed=parse(f.text,context);
            QStringList names,opaque;
            if(parsed.expr) specials(*parsed.expr,names,opaque);
            const bool ok=parsed.expr && !names.isEmpty() && opaque.isEmpty() && emitSource(*parsed.expr)==f.text &&
                          !hasErrors(validate(*parsed.expr,context));
            if(ok) ++typed; else bad<<f.text;
            lines<<f.text+" -> "+(parsed.expr?describe(*parsed.expr).replace('\n'," / "):QString("parse failed"));
        }
        writePath(evidence("import-forms.txt"),lines.join('\n').toUtf8()+"\n");
        check(typed==fixtures.size(),
              QString("each form imports as a typed Special node with its spelling kept, no opaque region, the same "
                      "text emitted and no error in its context: %1/%2%3 (import-forms.txt)").arg(typed)
                  .arg(fixtures.size()).arg(bad.isEmpty()?QString():"; not typed: "+bad.join(" | ")));
        // matrix_multiply is a command, not a value.
        const auto command=parse("matrix_multiply(aa, bb, cc)",{});
        check(!command.expr && command.diagnostics.value(0).message.contains("2385"),
              "matrix_multiply in an expression is refused with the engine's ERROR 2385 (it is a Program block): "+
              command.diagnostics.value(0).message);
    }

    // ---- 3. values built with widgets, a program built in the dock, three engines ---------------
    shell.setAuthorMode(true);
    auto *panel=shell.programPanel;
    auto *expressions=shell.expressionPanel;
    shell.confirmDiscard=[&](const QString &what) { log<<"consent asked: "<<what<<'\n'; return true; };
    shell.programDock->raise();
    QTest::qWait(100);
    auto &editor=panel->editor;
    const auto &doc=[&]() -> const ProgramDocument & { return editor.program(); };
    auto kind=[&](const QString &which) { panel->blockKind->setCurrentIndex(panel->blockKind->findData(which)); };
    auto place=[&](const QString &where) { panel->insertWhere->setCurrentIndex(panel->insertWhere->findData(where)); };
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
    auto fresh=[&] {
        expressions->contextChoice->setCurrentIndex(0);
        expressions->builder.reset(hole()); expressions->refresh();
        expressions->filter->clear();
    };
    auto pick=[&](const QString &key) {
        expressions->refresh();
        for(int i=0;i<expressions->picker->count();++i)
            if(expressions->picker->item(i)->data(Qt::UserRole+2).toString()==key) {
                expressions->picker->setCurrentRow(i);
                click(expressions->insert);
                return true;
            }
        log<<"picker has no "<<key<<'\n';
        return false;
    };
    auto literal=[&](const QString &lexeme) { expressions->literal->setText(lexeme); click(expressions->setLiteral); return true; };
    auto text=[&](const QString &value) { expressions->literal->setText(value); click(expressions->setString); return true; };
    auto nextHole=[&] { click(expressions->nextHole); return true; };
    bool picked=true;

    click(panel->newProgram);
    // Arrays: aa, bb, cc 2x2 and vv, ww of 3, each a Define array block.
    QVector<AuthorId> ids;
    struct Array { QString name; QString dims; };
    for(const auto &a: QList<Array>{{"aa","2\n2"},{"bb","2\n2"},{"cc","2\n2"},{"vv","3"},{"ww","3"}}) {
        kind("define_array");
        panel->variableName->setCurrentText(a.name);
        panel->dataType->setCurrentIndex(panel->dataType->findData("real"));
        panel->dimensions->setPlainText(a.dims);
        ids<<add("after");
    }
    // Entries, each an array-element assignment whose value is a builder literal.
    struct Entry { QString name,indices,value; };
    const QList<Entry> entries={{"aa","1\n1","2"},{"aa","1\n2","1"},{"aa","2\n1","1"},{"aa","2\n2","3"},
                                {"bb","1\n1","1"},{"bb","1\n2","4"},{"bb","2\n2","1"},
                                {"vv","1","1"},{"vv","2","2"},{"vv","3","3"},{"ww","1","4"},{"ww","2","5"},{"ww","3","6"}};
    for(const auto &e: entries) {
        kind("assignment");
        panel->variableName->setCurrentText(e.name);
        panel->assignOperator->setCurrentText(":=");
        panel->indices->setPlainText(e.indices);
        fresh(); literal(e.value);
        click(panel->expressionFromBuilder);
        ids<<add("after");
    }
    // matrix_multiply(aa, bb, cc): the built-in target and three whole arrays from the builder.
    panel->refresh();
    kind("call");
    const int builtin=panel->callTarget->findData("builtin:matrix_multiply");
    panel->callTarget->setCurrentIndex(builtin);
    panel->callArguments->clear();
    for(const auto &name: {"aa","bb","cc"}) { fresh(); picked&=pick(QString("arrayname:")+name); click(panel->argumentFromBuilder); }
    const auto multiply=add("after");
    ids<<multiply;
    // The printf values, each built in the builder and appended with the dock's button.
    kind("printf");
    panel->format->setText("21g vals %g %g %g %g %g %g %g %g %g %g %g %g %g\\n");
    panel->values->clear();
    QStringList built;
    auto take=[&] {
        built<<expressions->source->text();
        const bool clean=!hasErrors(expressions->diagnostics());
        if(!clean) log<<"builder errors for "<<expressions->source->text()<<'\n';
        click(panel->valueFromBuilder);
        return clean;
    };
    bool clean=true;
    fresh(); picked&=pick("special:matrix_determinant") && pick("arrayname:aa"); clean&=take();
    fresh(); picked&=pick("special:dot_product") && pick("arrayname:vv") && nextHole() && pick("arrayname:ww"); clean&=take();
    // 2 * (vv dot_product ww): the product, then combined with '*' and 2.
    fresh(); picked&=pick("special:dot_product") && pick("arrayname:vv") && nextHole() && pick("arrayname:ww");
    expressions->builder.select({});
    expressions->operatorChoice->setCurrentIndex(expressions->operatorChoice->findData("*"));
    click(expressions->combine); literal("2"); clean&=take();
    fresh(); picked&=pick("special:sizeof") && pick("arrayname:vv"); clean&=take();
    fresh(); picked&=pick("special:sizeof") && pick("arrayname:aa"); clean&=take();
    fresh(); picked&=pick("special:sizeof") && text("hello"); clean&=take();
    fresh(); picked&=pick("special:is_defined") && text("aa"); clean&=take();
    fresh(); picked&=pick("special:is_defined") && text("nosuch_21g"); clean&=take();
    expressions->elementChoice->setCurrentText("vertex");
    fresh(); picked&=pick("special:valid_element") && literal("1"); clean&=take();
    fresh(); picked&=pick("special:valid_element") && literal("100"); clean&=take();
    fresh(); picked&=pick("special:valid_constraint") && literal("1"); clean&=take();
    fresh(); picked&=pick("special:valid_boundary") && literal("1"); clean&=take();
    // cc[1][2]: the array element with its two indexes.
    fresh(); picked&=pick("array:cc:2"); literal("2"); nextHole(); literal("1"); clean&=take();
    ids<<add("after");
    // inv := matrix_inverse(aa, cc), then its printf.
    kind("assignment");
    panel->variableName->setCurrentText("inv");
    panel->indices->clear();
    fresh(); picked&=pick("special:matrix_inverse") && pick("arrayname:aa") && nextHole() && pick("arrayname:cc");
    built<<expressions->source->text();
    click(panel->expressionFromBuilder);
    ids<<add("after");
    kind("printf");
    panel->format->setText("21g inv %g %g\\n");
    panel->values->clear();
    fresh(); picked&=pick("symbol:inv"); clean&=take();
    fresh(); picked&=pick("array:cc:2"); literal("1"); nextHole(); literal("1"); clean&=take();
    ids<<add("after");
    // usr1 in an integrand context, visually.
    fresh();
    expressions->contextChoice->setCurrentIndex(4);
    picked&=pick("usr:usr1");
    const bool usrIntegrand=expressions->source->text()=="usr1" && !hasErrors(expressions->diagnostics()) &&
                            expressions->commit->isEnabled();
    expressions->contextChoice->setCurrentIndex(0);
    expressions->refresh();
    QString usrCommand; for(const auto &d: expressions->diagnostics()) if(d.code=="user_function_context") usrCommand=d.message;
    const bool usrRefused=!usrCommand.isEmpty() && !expressions->commit->isEnabled();
    log<<"builder sources: "<<built.join(" | ")<<'\n';
    const QStringList expected={"matrix_determinant(aa)","vv dot_product ww","vv dot_product ww * 2","sizeof(vv)",
        "sizeof(aa)","sizeof(\"hello\")","is_defined(\"aa\")","is_defined(\"nosuch_21g\")","valid_element(vertex[1])",
        "valid_element(vertex[100])","valid_constraint(1)","valid_boundary(1)","cc[1][2]","matrix_inverse(aa, cc)",
        "inv","cc[1][1]"};
    check(picked && clean && built==expected,
          "every value is built with picker and gesture widgets (special function, whole array, Set as text, "
          "element type and Set literal, next empty) and has no builder error: "+built.join(" | "));
    check(usrIntegrand && usrRefused,
          "usr1 from the picker is accepted in the method-integrand context (Commit on) and is an error in a command "
          "(Commit off): "+usrCommand);

    QStringList texts;
    for(const auto &id: ids) { QString e; if(const auto *s=doc().find(id)) texts<<doc().statementSource(*s,&e); }
    log<<"program blocks:\n  "<<texts.join("\n  ")<<'\n';
    const auto diagnostics=doc().validate(editor.modelParameters,editor.engineSymbols);
    QStringList problems; for(const auto &d: diagnostics) problems<<QString(d.severity==Diagnostic::Error?"error ":"warning ")+d.code+": "+d.message;
    const auto *mm=doc().find(multiply);
    check(ids.size()==22 && !ids.contains(AuthorId()) && mm && mm->kind==Statement::Kind::Call && mm->verb=="builtin" &&
          texts.value(18)=="matrix_multiply(aa, bb, cc)" && !ProgramDocument::hasErrors(diagnostics) &&
          panel->run->isEnabled() && panel->blocks->count()>=22,
          "22 blocks from dock widgets: five Define array blocks, thirteen entries, a matrix_multiply block (built-in "
          "target, three whole arrays from the builder), two printf blocks and an assignment of matrix_inverse; no "
          "error"+(problems.isEmpty()?QString():" ("+problems.join("; ")+")"));
    const auto generated=panel->sourceView->toPlainText().toUtf8();
    writePath(evidence("21g-program.cmd"),generated);
    const QByteArray handwritten=
        "// 21g handwritten reference\n"
        "define aa real[2][2]\ndefine bb real[2][2]\ndefine cc real[2][2]\ndefine vv real[3]\ndefine ww real[3]\n"
        "aa[1][1] := 2; aa[1][2] := 1; aa[2][1] := 1; aa[2][2] := 3\n"
        "bb[1][1] := 1; bb[1][2] := 4; bb[2][2] := 1\n"
        "vv[1] := 1; vv[2] := 2; vv[3] := 3; ww[1] := 4; ww[2] := 5; ww[3] := 6\n"
        "matrix_multiply(aa, bb, cc)\n"
        "printf \"21g vals %g %g %g %g %g %g %g %g %g %g %g %g %g\\n\", matrix_determinant(aa), vv dot_product ww, "
        "2 * (vv dot_product ww), sizeof(vv), sizeof(aa), sizeof(\"hello\"), is_defined(\"aa\"), "
        "is_defined(\"nosuch_21g\"), valid_element(vertex[1]), valid_element(vertex[100]), valid_constraint(1), "
        "valid_boundary(1), cc[1][2]\n"
        "inv := matrix_inverse(aa, cc)\n"
        "printf \"21g inv %g %g\\n\", inv, cc[1][1]\n";
    writePath(evidence("21g-handwritten.cmd"),handwritten);

    const auto runStart=active.stdoutBytes.size();
    click(panel->run);
    const bool ran=wait([&] { return active.busy() || (active.stdoutBytes.size()>runStart && active.ready); },10000) &&
                   wait([&] { return active.ready && !active.busy(); },180000);
    QTest::qWait(300);
    const auto guiLines=markedLines(active.stdoutBytes.mid(runStart));
    writePath(evidence("gui-run-stdout.txt"),active.stdoutBytes.mid(runStart));

    auto launch=[&](Engine &engine) {
        engine.launch(engineExecutable,root.filePath("fe/cube.fe"),root.absolutePath());
        return wait([&] { return (engine.ready && engine.haveState) || engine.failed || engine.finished; }) &&
               engine.ready && !engine.failed;
    };
    auto submit=[&](Engine &engine,const QString &command,QByteArray *out) {
        const auto start=engine.stdoutBytes.size();
        const int diagnosticsBefore=engine.diagnostics.size();
        const bool ok=engine.submit(command) &&
            wait([&] { return engine.busy() || engine.stdoutBytes.size()>start || engine.diagnostics.size()>diagnosticsBefore; },
                 10000) &&
            wait([&] { return engine.ready && !engine.busy(); },180000);
        QTest::qWait(300);
        if(out) *out=engine.stdoutBytes.mid(start);
        QStringList codes;
        for(int i=diagnosticsBefore;i<engine.diagnostics.size();++i) codes<<engine.diagnostics[i].code;
        return ok?codes:QStringList{"no-completion"};
    };
    Engine probe(nullptr);
    check(launch(probe),"a separate real engine loads fe/cube.fe");
    QByteArray probeOut;
    const auto probeCodes=submit(probe,"read "+Actions::quoteString(evidence("21g-handwritten.cmd")),&probeOut);
    const auto probeLines=markedLines(probeOut);
    const auto cliLines=markedLines(cli("generated",{"read "+Actions::quoteString(evidence("21g-program.cmd"))}));
    const auto cliHand=markedLines(cli("handwritten",{"read "+Actions::quoteString(evidence("21g-handwritten.cmd"))}));
    log<<"gui run:     "<<guiLines.join(" | ")<<"\nprobe (hand): "<<probeLines.join(" | ")<<"\ncli (gen):   "
       <<cliLines.join(" | ")<<"\ncli (hand):  "<<cliHand.join(" | ")<<'\n';
    const QStringList expectedLines={"21g vals 5 32 64 3 4 5 1 0 1 0 0 0 9","21g inv 1 0.6"};
    check(ran && guiLines==expectedLines && guiLines==probeLines && guiLines==cliLines && guiLines==cliHand &&
          probeCodes.isEmpty(),
          "Run in the active engine, the handwritten file in a separate engine and both files in the CLI print the "
          "same lines: determinant 5, dot product 32 and 64, sizes 3, 4 and 5, is_defined 1 and 0, valid_element 1 "
          "and 0, valid_constraint 0, valid_boundary 0, product entry 9, then matrix_inverse 1 and inverse entry "
          "0.6: "+guiLines.join(" | "));

    // ---- 4. refusals before any engine, confirmed by a real engine ------------------------------
    {
        // The dock refuses matrix_multiply(aa, bb, aa).
        const int cursor=editor.historyCursor();
        kind("call");
        panel->callTarget->setCurrentIndex(panel->callTarget->findData("builtin:matrix_multiply"));
        panel->callArguments->clear();
        for(const auto &name: {"aa","bb","aa"}) { fresh(); pick(QString("arrayname:")+name); click(panel->argumentFromBuilder); }
        place("after");
        click(panel->addBlock);
        const auto sameMessage=panel->status->text();
        const bool unchanged=editor.historyCursor()==cursor;
        QByteArray out;
        const auto sameCodes=submit(probe,"matrix_multiply(aa, bb, aa)",&out);
        // Typed as program text it is a block the validator refuses.
        const auto typed=importProgramText("define aa real[2][2]\ndefine bb real[2][2]\nmatrix_multiply(aa, bb, aa)\n");
        QString typedMessage;
        for(const auto &d: typed.program.validate({},{})) if(d.code=="matrix_same") typedMessage=d.message;
        log<<"same-array refusal: "<<sameMessage<<" | text: "<<typedMessage<<" | engine "<<sameCodes.join(',')<<'\n';
        check(unchanged && sameMessage.contains("3866") && typedMessage.contains("3866") && sameCodes.contains("3866"),
              "matrix_multiply(aa, bb, aa) made with the dock is refused before any engine and records nothing (\""+
              sameMessage+"\"); as program text the validator refuses it; a real engine gives "+sameCodes.join(','));

        // The builder's errors against the engine's, in the program's scope.
        struct Refusal { QString text,code,engine; };
        const QList<Refusal> refusals={{"matrix_determinant(vv)","array_dimensions","3219"},
                                       {"vv dot_product aa","array_dimensions","3329"},
                                       {"sizeof(3)","string_operand","3816"},
                                       {"is_defined(3)","string_operand","3814"},
                                       {"usr0","user_function_number","1448"}};
        int agreed=0; QStringList refusalLog;
        for(const auto &r: refusals) {
            fresh();
            QList<Diagnostic> found;
            expressions->builder.importText(r.text,expressions->context(),&found);
            expressions->refresh();
            QString message;
            for(const auto &d: expressions->diagnostics()) if(d.code==r.code) message=d.message;
            const auto codes=submit(probe,"print "+r.text,&out);
            const bool ok=message.contains(r.engine) && codes.contains(r.engine) && !expressions->commit->isEnabled();
            agreed+=ok;
            refusalLog<<r.text+": builder \""+message+"\", engine "+codes.join(',');
        }
        log<<"refusals:\n  "<<refusalLog.join("\n  ")<<'\n';
        check(agreed==refusals.size(),
              QString("the builder refuses with the engine's error and a real engine gives the same code: %1/%2 ("
                      "matrix_determinant of a 1-D array 3219, dot_product of a 2-D array 3329, sizeof(3) 3816, "
                      "is_defined(3) 3814, usr0 1448)").arg(agreed).arg(refusals.size()));

        // usr1 in a command crashes the CLI; usr3 is past this build's table.
        const auto crash=cliOn("usr1-command","fe/cube.fe",{"print usr1"});
        fresh();
        expressions->builder.importText("usr3",expressions->context(),nullptr);
        expressions->contextChoice->setCurrentIndex(4);
        expressions->refresh();
        QString past; for(const auto &d: expressions->diagnostics()) if(d.code=="user_function_build") past=d.message;
        const auto accepted=cli("usr3-parse",{"procedure pp21g() { print usr3 }","printf \"21g parsed\\n\""});
        expressions->contextChoice->setCurrentIndex(0);
        check(crash.crashed && usrRefused && past.contains("usr1..usr2") &&
              markedLines(accepted)==QStringList{"21g parsed"},
              QString("print usr1 ends the CLI (exit code %1), so the builder refuses usr1 outside constraint formulas "
                      "and integrands; usr3 is refused as past src/userfunc.c's table (the engine's parser accepts it "
                      "in a procedure without error)").arg(crash.exitCode));
    }

    // ---- 5. user functions in a datafile: generated source against handwritten ------------------
    {
        const auto cube=readPath("fe/cube.fe");
        const int from=cube.indexOf("vertices"),to=cube.indexOf("\nread");
        auto elements=cube.mid(from,to-from+1);
        elements.replace("1  0.0 0.0 0.0 ","1  0.0 0.0 0.0 constraint 1 ");
        auto datafile=[&](const QByteArray &one,const QByteArray &two) {
            return "// 21g user functions\n"
                   "constraint 1 formula: z = 0.1*"+one+"\n"
                   "quantity uq info_only method facet_scalar_integral global scalar_integrand: "+one+"\n"
                   "quantity pq info_only method vertex_scalar_integral global scalar_integrand: "+two+"\n\n"+elements;
        };
        const auto usrFile=datafile("usr1","usr2");
        const auto explicitFile=datafile("16/(4+x^2+y^2+z^2)^2","(x^2+y*z+z^3)");
        writePath(evidence("21g-usr-handwritten.fe"),usrFile);
        writePath(evidence("21g-usr-explicit.fe"),explicitFile);
        const auto source=SourceDocument::importRoot(usrFile,evidence("21g-usr-handwritten.fe"));
        const auto &model=source.document();
        QStringList found;
        bool typedModel=source.hasValidDocument() && source.opaqueRegions().isEmpty() && model.constraints.size()==1 &&
                        model.quantities.size()==2;
        auto typedField=[&](const QString &text,Context::Where where) {
            Context context; context.where=where; context.spaceDimension=3;
            const auto parsed=parse(text,context);
            QStringList names,opaque;
            if(parsed.expr) specials(*parsed.expr,names,opaque);
            found<<text+" ("+names.join(",")+")";
            return parsed.expr && !names.isEmpty() && opaque.isEmpty() && !hasErrors(validate(*parsed.expr,context));
        };
        if(typedModel) {
            typedModel&=typedField(model.constraints[0].formula,Context::ConstraintFormula);
            for(const auto &q: model.quantities)
                for(const auto &m: q.methods) typedModel&=typedField(m.instance.scalarIntegrand,Context::MethodIntegrand);
        }
        const auto generatedModel=model.emitCanonical().source;
        writePath(evidence("21g-usr-generated.fe"),generatedModel);
        const QStringList commands={"printf \"21g usr %.15g %.15g\\n\", uq.value, pq.value","g 3",
                                    "printf \"21g after %.15g %.15g %.15g\\n\", vertex[1].z, uq.value, total_energy"};
        const auto gen=markedLines(cliOn("usr-generated",evidence("21g-usr-generated.fe"),commands).out);
        const auto hand=markedLines(cliOn("usr-handwritten",evidence("21g-usr-handwritten.fe"),commands).out);
        const auto expl=markedLines(cliOn("usr-explicit",evidence("21g-usr-explicit.fe"),commands).out);
        log<<"usr model fields: "<<found.join(" | ")<<"\ngenerated: "<<gen.join(" | ")<<"\nhandwritten: "
           <<hand.join(" | ")<<"\nexplicit: "<<expl.join(" | ")<<'\n';
        // Within 1e-12 relative: the explicit formulas are a different
        // evaluation of the same functions.
        bool close=gen.size()==2 && expl.size()==2;
        for(int i=0;close && i<2;++i) {
            const auto a=gen[i].split(' '),b=expl[i].split(' ');
            close&=a.size()==b.size();
            for(int k=2;close && k<a.size();++k) {
                const double x=a[k].toDouble(),y=b[k].toDouble();
                close&=std::fabs(x-y)<=1e-12*qMax(1.0,std::fabs(y));
            }
        }
        check(typedModel && generatedModel.contains("usr1") && generatedModel.contains("usr2"),
              "a datafile with usr1 in a constraint formula and in an integrand and usr2 in an integrand imports with "
              "no opaque region and each field typed: "+found.join(" | "));
        check(gen.size()==2 && gen==hand && close,
              "the generated datafile loads in the CLI and prints the same values as the handwritten one, and agrees "
              "with the explicit formulas within 1e-12 relative, at load and after g 3: "+gen.join(" | "));
    }

    // ---- 6. help from the picker ------------------------------------------------------------------
    {
        fresh();
        panel->refresh();
        expressions->refresh();
        int reachable=0,entries=0; QStringList broken;
        for(int i=0;i<expressions->picker->count();++i) {
            auto *item=expressions->picker->item(i);
            const auto key=item->data(Qt::UserRole+2).toString();
            if(!key.startsWith("special:") && !key.startsWith("usr:") && !key.startsWith("arrayname:")) continue;
            ++entries;
            expressions->picker->setCurrentItem(item);
            const QUrl url(expressions->manual->property("manualUrl").toString());
            const auto page=readPath(url.toLocalFile());
            if(expressions->manual->isEnabled() && !page.isEmpty() &&
               page.contains(("name=\""+url.fragment()+"\"").toUtf8())) ++reachable;
            else broken<<key;
        }
        // 8 functions + 2 user functions + at least the program's 5 arrays
        // (the engine publishes them too after the Run).
        check(entries>=15 && reachable==entries,
              QString("the picker's Manual button reaches a local doc anchor for every special function, user "
                      "function and whole-array entry: %1/%2%3").arg(reachable).arg(entries)
                  .arg(broken.isEmpty()?QString():"; broken: "+broken.join(' ')));
    }

    // ---- 7. program text and the sample programs ----------------------------------------------------
    {
        const QByteArray text=
            "define m1 real[2][2]; define m2 real[2][2]; define m3 real[2][2]\n"
            "Matrix_Multiply(m1, m2, m3)\n"
            "if IS_DEFINED(\"m1\") and valid_element(Vertex[1]) then print sizeof(m3)\n"
            "d21 := matrix_determinant(m3) + matrix_inverse(m1, m2)\n";
        const auto imported=importProgramText(text);
        int opaque=0,builtins=0;
        std::function<void(const QVector<Statement> &)> walk=[&](const QVector<Statement> &list) {
            for(const auto &s: list) {
                opaque+=s.kind==Statement::Kind::Opaque;
                builtins+=s.kind==Statement::Kind::Call && s.verb=="builtin";
                walk(s.init); walk(s.step); walk(s.body); walk(s.elseBody);
            }
        };
        walk(imported.program.statements);
        bool errors=false; for(const auto &d: imported.program.validate({},{})) errors|=d.severity==Diagnostic::Error;
        writePath(evidence("import-fixture.cmd"),text);
        const auto run=cli("import-fixture",{"read "+Actions::quoteString(evidence("import-fixture.cmd")),
                                             "printf \"21g import %g\\n\", d21"});
        check(imported.valid && opaque==0 && builtins==1 && imported.emission.source==text && !errors &&
              markedLines(run)==QStringList{"21g import 0"} && !run.contains("ERROR"),
              QString("program text with the functions in other spellings imports with %1 opaque block and %2 "
                      "matrix_multiply block, re-emits its exact bytes, and runs in the CLI: %3")
                  .arg(opaque).arg(builtins).arg(markedLines(run).join(" | ")));

        QStringList sources;
        for(const auto &name: QDir(root.filePath("fe")).entryList({"*.cmd"},QDir::Files,QDir::Name)) sources<<"fe/"+name;
        for(const auto &name: QDir(root.filePath("fe")).entryList({"*.fe"},QDir::Files,QDir::Name)) sources<<"fe/"+name+"#read";
        int files=0,nodes=0,rowOpaque=0; QStringList where,opaqueWhere;
        for(const auto &sourceName: sources) {
            const bool read=sourceName.endsWith("#read");
            auto bytes=readPath(read?sourceName.chopped(5):sourceName);
            ProgramImportOptions options;
            if(read) {
                int line=1; const auto start=readSectionStart(bytes,&line);
                if(start<0) continue;
                bytes=bytes.mid(start); options.firstLine=line;
            }
            const auto program=importProgramText(bytes,options);
            if(!program.valid) continue;
            ++files;
            int here=0;
            std::function<void(const QVector<Statement> &)> count=[&](const QVector<Statement> &list) {
                for(const auto &s: list) {
                    if(s.kind==Statement::Kind::Opaque && (s.coverage=="expr.matrix" || s.coverage=="expr.misc" ||
                       s.text.contains(QRegularExpression("\\b(matrix_[a-z]+|dot_product|sizeof|is_defined|valid_"
                                                          "(element|constraint|boundary)|usr[0-9]+)\\b",
                                                          QRegularExpression::CaseInsensitiveOption)))) {
                        ++rowOpaque; opaqueWhere<<sourceName+": "+s.text.simplified().left(60);
                    }
                    QStringList fields={s.expression,s.condition,s.selector.where,s.selector.index};
                    for(const auto &v: s.values) fields<<v;
                    for(const auto &v: s.indices) fields<<v;
                    for(const auto &e: fields) {
                        if(e.trimmed().isEmpty()) continue;
                        Context context; context.allowUnknownSymbols=true;
                        const auto parsed=parse(e,context);
                        if(!parsed.expr) continue;
                        QStringList names,opaque;
                        specials(*parsed.expr,names,opaque);
                        here+=names.size();
                        if(opaque.contains("expr.matrix") || opaque.contains("expr.misc")) {
                            ++rowOpaque; opaqueWhere<<sourceName+": "+e.left(60);
                        }
                    }
                    count(s.init); count(s.step); count(s.body); count(s.elseBody);
                }
            };
            count(program.program.statements);
            nodes+=here;
            if(here) where<<QString("%1 (%2)").arg(sourceName).arg(here);
        }
        check(files>=60 && rowOpaque==0 && nodes>=20,
              QString("sample programs: %1 valid imports hold %2 typed special-function nodes (%3); %4 source-only "
                      "node or block of expr.matrix or expr.misc%5").arg(files).arg(nodes).arg(where.join(", "))
                  .arg(rowOpaque).arg(opaqueWhere.isEmpty()?QString():": "+opaqueWhere.join(" | ")));
    }

    probe.forceTerminate();
    log<<"checks "<<count<<'\n'<<"RESULT "<<(passed?"PASS":"FAIL")<<'\n';
    return passed?0:1;
}
