// 21h gate: string expressions.
//
// Through the real Expression builder and Program dock, a separate real
// engine and the plain CLI (bin/evolver.exe -p1), on fe/cube.fe:
//   1. the catalog is the lexer's and the grammar's: each string form is a
//      src/datafile.lex keyword with a src/command.yac stringexpr rule, and
//      the forms sprintf accepts for %s are src/evalmore.c's list;
//   2. every form imports alone, in the spelling written, as a typed node (no
//      opaque region) and is emitted with the same bytes;
//   3. string values are built with picker and gesture widgets only (Set as
//      text, sprintf, joined texts, string variables, Add value) into a
//      program built in the dock; its Run in the active engine, a handwritten
//      file in a separate engine and both files in the CLI print the same
//      lines, the engine formatting every text;
//   4. what the engine refuses is refused before any engine with the
//      engine's error, and a real engine confirms each code; a text assigned
//      to a numeric variable is refused because it ends the CLI;
//   5. program text with string expressions in other spellings imports with
//      no opaque block, re-emits its exact bytes and runs in the CLI;
//   6. the picker's Manual button reaches a local doc anchor for every string
//      form and string variable;
//   7. the sample programs have no lex.strings source-only node or block.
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
#include <functional>

using namespace Authoring;
using namespace Authoring::Expressions;

namespace {

// Lines that start with `21h `, prompts removed.
QStringList markedLines(const QByteArray &bytes)
{
    QStringList lines;
    for(auto line: QString::fromUtf8(bytes).replace("\r\n","\n").split('\n')) {
        line=line.trimmed();
        for(const auto &prompt: {QStringLiteral("Enter command:"),QStringLiteral("more>")})
            while(line.startsWith(prompt)) line=line.mid(prompt.size()).trimmed();
        if(line.startsWith("21h ")) lines<<line;
    }
    return lines;
}

// Every string node of a tree (StringExpr forms, string variables and
// literals), and every opaque row.
void strings(const Expr &e,QStringList &names,QStringList &opaque)
{
    if(e.kind==Kind::StringExpr) names<<e.text;
    if(e.kind==Kind::StringVariable) names<<"variable";
    if(e.kind==Kind::String) names<<"literal";
    if(e.kind==Kind::Opaque) opaque<<e.coverageId;
    for(const auto &c: e.children) strings(c,names,opaque);
}

}

int verifyStrings(Shell &shell,Engine &active,const QString &engineExecutable,const QString &directory)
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
    check(readPath("planning/gui/validation/21g-special/checks.txt").contains("RESULT PASS"),
          "prerequisite: the 21g gate evidence records RESULT PASS");
    check(wait([&] { return active.ready && active.haveState; }),"active simulation reaches a ready boundary");

    // ---- 1. the catalog is the lexer's, the grammar's and the formatter's --------------------
    {
        const auto lex=QString::fromLatin1(readPath("src/datafile.lex"));
        const auto yac=QString::fromLatin1(readPath("src/command.yac"));
        const auto eval=QString::fromLatin1(readPath("src/evalmore.c"));
        QStringList missing;
        for(const auto &f: stringForms()) {
            if(f.name=="concat") {
                // quotation_concat : quotation_concat QUOTATION_
                if(!yac.contains("quotation_concat : quotation_concat QUOTATION_") ||
                   !yac.contains("stringexpr : quotation_concat")) missing<<"concat grammar";
                continue;
            }
            if(!QRegularExpression("\\{\\s*\""+f.name+"\"\\s*,\\s*"+f.token+"\\s*\\}").match(lex).hasMatch())
                missing<<f.name+" lexer row";
            const QString rule=f.name=="sprintf"?"sprintfhead : SPRINTF_":"stringexpr : "+f.token;
            if(!yac.contains(rule)) missing<<f.name+" grammar rule";
        }
        // src/evalmore.c: the node types sprintf accepts for %s.
        const int at=eval.indexOf("String format does not have string argument");
        const auto block=eval.mid(qMax(0,at-900),900);
        QStringList accepted;
        for(auto it=QRegularExpression("nnode->type == ([A-Z_]+)\\)").globalMatch(block);it.hasNext();)
            accepted<<it.next().captured(1);
        QStringList catalogAccepted;
        for(const auto &f: stringForms()) if(f.formatArgument && f.name!="concat") catalogAccepted<<f.token;
        // STRINGGLOBAL_/PERM_STRINGGLOBAL_ are string variables and
        // SPRINTFHEAD_ an sprintf without values; the rest are forms.
        QStringList expected=catalogAccepted;
        expected<<"STRINGGLOBAL_"<<"PERM_STRINGGLOBAL_"<<"SPRINTFHEAD_";
        std::sort(accepted.begin(),accepted.end()); std::sort(expected.begin(),expected.end());
        check(missing.isEmpty() && stringForms().size()==6,
              "the string forms are src/datafile.lex keyword rows with src/command.yac stringexpr rules: "+
              QStringList([&] { QStringList l; for(const auto &f: stringForms()) l<<f.name+"="+f.token; return l; }()).join(", ")+
              (missing.isEmpty()?QString():"; missing: "+missing.join(", ")));
        check(accepted==expected,
              "the forms accepted for sprintf's %s are src/evalmore.c's list (a literal carries HAS_STRING): "+
              accepted.join(" ")+" (catalog: "+expected.join(" ")+")");
    }

    // ---- 2. each form imports typed with its bytes kept ---------------------------------------
    {
        const QStringList fixtures={
            "\"ab\" \"cd\"","\"a\"  \"b\"   \"c\"","sprintf \"%s-%d-%5.2f|%g\", s1, 42, 3.14159, 1e-3",
            "SPRINTF \"%d\", 2","sprintf \"x%dy\", 7","sprintf s1","sprintf \"[%s]\", \"lit\" \"eral\"",
            "sprintf \"[%s]\", date_and_time","date_and_time","DATE_AND_TIME","datafilename","DataFileName",
            "warning_messages","transform_expr","sizeof(sprintf \"%d\", 12345)","is_defined(sprintf \"s%d\", 1)",
            "sizeof(s1)","sizeof(\"a\" \"bc\")","sprintf \"%5.1f%%\", 12.345","sprintf \"%s %s\", s1, datafilename",
            "sprintf \"%u %X %E %G\", 7, 255, 1.5, 2.5","sprintf \"%s\", sprintf \"no values\"","s1",
            "sprintf \"%0.0sX%.0sY\""};
        int typed=0; QStringList bad,lines;
        for(const auto &text: fixtures) {
            Context context; context.allowUnknownSymbols=true;
            context.strings={"s1"}; context.parameters={"s1"};
            Builder builder;
            QList<Diagnostic> found;
            const bool imported=builder.importText(text,context,&found);
            QStringList names,opaque;
            if(imported) strings(builder.root(),names,opaque);
            const auto diagnostics=imported?validate(builder.root(),context):QList<Diagnostic>{};
            const bool ok=imported && typeOf(builder.root())!=ValueType::Unknown && !names.isEmpty() &&
                          opaque.isEmpty() && builder.preservingSource()==text && !hasErrors(diagnostics);
            if(ok) ++typed; else bad<<text;
            QStringList problems; for(const auto &d: diagnostics) problems<<d.code;
            lines<<text+" -> "+(imported?describe(builder.root()).replace('\n'," / ")+
                                 " | canonical: "+builder.source()+(problems.isEmpty()?QString():" | "+problems.join(","))
                               :QString("parse failed: ")+found.value(0).message);
        }
        writePath(evidence("import-forms.txt"),lines.join('\n').toUtf8()+"\n");
        check(typed==fixtures.size(),
              QString("each form imports as typed string nodes with its spelling and spacing kept, no opaque region, the "
                      "same bytes emitted and no error: %1/%2%3 (import-forms.txt)").arg(typed).arg(fixtures.size())
                  .arg(bad.isEmpty()?QString():"; not typed: "+bad.join(" | ")));
        // The canonical form of adjacent texts is one space apart.
        const auto spaced=parse("\"a\"  \"b\"",{});
        check(spaced.expr && emitSource(*spaced.expr)=="\"a\" \"b\"" && constantString(*spaced.expr)==QString("ab") &&
              decodeString("\"tab\\there\\qq\\q\"")==QString("tab\there\"q\"") && quoteText("say \"hi\"")=="\"say \\qhi\\q\"" &&
              quoteText("ends\\").isEmpty(),
              "adjacent texts are emitted one space apart and stand for the joined text; escapes decode as "
              "src/evalmore.c reduce_string does (\\t, \\q); Set as text writes a quote as \\q and refuses a text "
              "ending in a backslash");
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
    auto addValue=[&] { click(expressions->addOperand); return true; };
    bool picked=true;
    QStringList built;
    bool clean=true;
    auto assign=[&](const QString &name)->AuthorId {
        built<<expressions->source->text();
        if(hasErrors(expressions->diagnostics())) { clean=false; log<<"builder errors for "<<expressions->source->text()<<'\n'; }
        kind("assignment");
        panel->variableName->setCurrentText(name);
        panel->assignOperator->setCurrentText(":=");
        panel->indices->clear();
        click(panel->expressionFromBuilder);
        return add("after");
    };

    click(panel->newProgram);
    QVector<AuthorId> ids;
    // s21 := "hello, \"you\""  (Set as text escapes the quotes)
    fresh(); text("hello, \"you\""); ids<<assign("s21");
    // f21 := "<%g>"
    fresh(); text("<%g>"); ids<<assign("f21");
    // m21 := sprintf "%s-%d-%5.2f|%g", s21, 42, 3.14159, 0.001: the format,
    // then sprintf (one empty value per conversion), then each value.
    fresh(); text("%s-%d-%5.2f|%g"); picked&=pick("string:sprintf") && pick("stringvar:s21");
    nextHole(); literal("42"); nextHole(); literal("3.14159"); nextHole(); literal("0.001");
    ids<<assign("m21");
    // j21 := "ab" "cd": a text, joined with a second text.
    fresh(); text("ab"); picked&=pick("string:concat"); text("cd"); ids<<assign("j21");
    // gs21 := sprintf f21, 2.5: a variable format; its value added with Add
    // value.  (g21 would lex as the command g 21, measured.)
    fresh(); picked&=pick("stringvar:f21") && pick("string:sprintf"); addValue(); literal("2.5"); ids<<assign("gs21");
    // d21 := datafilename; t21 := sprintf "%s|%s", d21, date_and_time
    fresh(); picked&=pick("string:datafilename"); ids<<assign("d21");
    fresh(); text("%d|%d"); picked&=pick("string:sprintf");
    // sizeof(date_and_time) and is_defined(sprintf "s%d", 21), built from the picker.
    picked&=pick("special:sizeof") && pick("string:date_and_time");
    nextHole(); picked&=pick("special:is_defined"); text("s%d"); picked&=pick("string:sprintf"); literal("21");
    ids<<assign("n21");
    // w21 := warning_messages (a string variable, so %s accepts it).
    fresh(); picked&=pick("string:warning_messages"); ids<<assign("w21");
    // The printf: every value a string variable or a number built from one.
    kind("printf");
    panel->format->setText("21h %s|%s|%s|%s|%s|%d|%d\\n");
    panel->values->clear();
    auto value=[&] {
        built<<expressions->source->text();
        if(hasErrors(expressions->diagnostics())) { clean=false; log<<"builder errors for "<<expressions->source->text()<<'\n'; }
        click(panel->valueFromBuilder);
    };
    for(const auto &name: {"s21","m21","j21","gs21","n21"}) { fresh(); picked&=pick(QString("stringvar:")+name); value(); }
    fresh(); picked&=pick("special:sizeof") && pick("stringvar:m21"); value();
    fresh(); picked&=pick("special:sizeof") && pick("stringvar:d21"); expressions->builder.select({});
    expressions->operatorChoice->setCurrentIndex(expressions->operatorChoice->findData(">"));
    click(expressions->combine); literal("0"); value();
    ids<<add("after");
    // print sprintf "21h %s", sizeof(w21) >= 0 ? "ok" : ... is not a value; print a sprintf instead.
    kind("print");
    fresh(); text("21h print %s %d"); picked&=pick("string:sprintf") && pick("stringvar:j21"); nextHole();
    picked&=pick("special:sizeof") && pick("stringvar:w21");
    expressions->builder.select({2});
    expressions->operatorChoice->setCurrentIndex(expressions->operatorChoice->findData(">="));
    click(expressions->combine); literal("0");
    built<<expressions->source->text();
    if(hasErrors(expressions->diagnostics())) { clean=false; log<<"builder errors for "<<expressions->source->text()<<'\n'; }
    click(panel->expressionFromBuilder);
    ids<<add("after");
    log<<"builder sources: "<<built.join(" | ")<<'\n';
    const QStringList expected={"\"hello, \\qyou\\q\"","\"<%g>\"","sprintf \"%s-%d-%5.2f|%g\", s21, 42, 3.14159, 0.001",
        "\"ab\" \"cd\"","sprintf f21, 2.5","datafilename",
        "sprintf \"%d|%d\", sizeof(date_and_time), is_defined(sprintf \"s%d\", 21)","warning_messages",
        "s21","m21","j21","gs21","n21","sizeof(m21)","sizeof(d21) > 0","sprintf \"21h print %s %d\", j21, sizeof(w21) >= 0"};
    check(picked && clean && built==expected,
          "every string value is built with picker and gesture widgets (Set as text, sprintf, joined texts, string "
          "keywords, string variables, Add value, next empty) and has no builder error: "+built.join(" | "));

    QStringList texts;
    for(const auto &id: ids) { QString e; if(const auto *s=doc().find(id)) texts<<doc().statementSource(*s,&e); }
    log<<"program blocks:\n  "<<texts.join("\n  ")<<'\n';
    const auto diagnostics=doc().validate(editor.modelParameters,editor.engineSymbols);
    QStringList problems; for(const auto &d: diagnostics) problems<<QString(d.severity==Diagnostic::Error?"error ":"warning ")+d.code+": "+d.message;
    check(ids.size()==10 && !ids.contains(AuthorId()) && !ProgramDocument::hasErrors(diagnostics) &&
          doc().stringVariables().size()==8 && panel->run->isEnabled(),
          "10 blocks from dock widgets: eight assignments of texts (the program knows the eight string variables: "+
          doc().stringVariables().join(" ")+"), a printf of string variables and a print of an sprintf; no error"+
          (problems.isEmpty()?QString():" ("+problems.join("; ")+")"));
    const auto generated=panel->sourceView->toPlainText().toUtf8();
    writePath(evidence("21h-program.cmd"),generated);
    const QByteArray handwritten=
        "// 21h handwritten reference\n"
        "s21 := \"hello, \\\"you\\\"\"\n"
        "f21 := \"<%g>\"\n"
        "m21 := SPRINTF \"%s-%d-%5.2f|%g\",s21,42,3.14159,1e-3\n"
        "j21 := \"a\" \"b\"   \"cd\"\n"
        "gs21 := sprintf f21, 2.5\n"
        "d21 := DataFileName\n"
        "n21 := sprintf \"%d|%d\", sizeof(DATE_AND_TIME), is_defined(sprintf \"s%d\", 21)\n"
        "w21 := warning_messages\n"
        "printf \"21h %s|%s|%s|%s|%s|%d|%d\\n\", s21, m21, j21, gs21, n21, sizeof(m21), sizeof(d21) > 0\n"
        "print sprintf \"21h print %s %d\", j21, sizeof(w21) >= 0\n";
    writePath(evidence("21h-handwritten.cmd"),handwritten);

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
    const auto probeCodes=submit(probe,"read "+Actions::quoteString(evidence("21h-handwritten.cmd")),&probeOut);
    const auto probeLines=markedLines(probeOut);
    const auto cliLines=markedLines(cli("generated",{"read "+Actions::quoteString(evidence("21h-program.cmd"))}));
    const auto cliHand=markedLines(cli("handwritten",{"read "+Actions::quoteString(evidence("21h-handwritten.cmd"))}));
    log<<"gui run:     "<<guiLines.join(" | ")<<"\nprobe (hand): "<<probeLines.join(" | ")<<"\ncli (gen):   "
       <<cliLines.join(" | ")<<"\ncli (hand):  "<<cliHand.join(" | ")<<'\n';
    const QStringList expectedLines={"21h hello, \"you\"|hello, \"you\"-42- 3.14|0.001|abcd|<2.5>|24|1|27|1",
                                     "21h print abcd 1"};
    check(ran && guiLines==expectedLines && guiLines==probeLines && guiLines==cliLines && guiLines==cliHand &&
          probeCodes.isEmpty(),
          "Run in the active engine, the handwritten file (other spellings and spacing) in a separate engine and both "
          "files in the CLI print the same text, formatted by the engine: "+guiLines.join(" | "));

    // ---- 4. refusals before any engine, confirmed by a real engine ------------------------------
    {
        struct Refusal { QString text,code,engine; bool parse=false; };
        const QList<Refusal> refusals={
            {"sprintf \"%d %d\", 1","sprintf_arity","2044"},
            {"sprintf \"%s\", 3","sprintf_argument","3111"},
            {"sprintf \"[%s]\", warning_messages","sprintf_argument","3111"},
            {"sprintf \"[%s]\", transform_expr","sprintf_argument","3111"},
            {"sprintf \"%s\", sprintf \"%d\", 5","sprintf_argument","3111"},
            {"\"a\" == \"a\"","type_mismatch","2333"},
            {"s21 + 1","type_mismatch","2333"},
            {"1 ? \"a\" : \"b\"","type_mismatch","3824"},
            {"sprintf(\"%d\", 3)","syntax","3894",true},
            {"(sprintf \"%d\", 3)","syntax","2401",true}};
        int agreed=0; QStringList refusalLog;
        QByteArray out;
        submit(probe,"s21 := \"x\"",&out);
        for(const auto &r: refusals) {
            fresh();
            QList<Diagnostic> found;
            const bool imported=expressions->builder.importText(r.text,expressions->context(),&found);
            expressions->refresh();
            QString message;
            if(r.parse) message=imported?QString():found.value(0).message;
            else for(const auto &d: expressions->diagnostics()) if(d.code==r.code && d.severity==Diagnostic::Error) message=d.message;
            const auto codes=submit(probe,"print "+r.text,&out);
            const bool ok=message.contains(r.engine) && codes.contains(r.engine) &&
                          (r.parse || !expressions->commit->isEnabled());
            agreed+=ok;
            refusalLog<<r.text+": builder \""+message+"\", engine "+codes.join(',');
        }
        log<<"refusals:\n  "<<refusalLog.join("\n  ")<<'\n';
        check(agreed==refusals.size(),
              QString("the builder refuses with the engine's error and a real engine gives the same code: %1/%2 (more "
                      "conversions than values 2044; %s of a number, warning_messages, transform_expr or an sprintf "
                      "with values 3111; string comparison and arithmetic 2333; a text conditional 3824; sprintf(...) "
                      "3894; a parenthesized text 2401)").arg(agreed).arg(refusals.size()));

        // Conversions the engine accepts silently but prints wrongly.
        struct Silent { QString text,output; };
        const QList<Silent> silent={{"sprintf \"%d\", \"x\"","0"},{"sprintf \"[%i|%c]\", 5, 6","[0|]"}};
        int silentOk=0; QStringList silentLog;
        for(const auto &s: silent) {
            fresh();
            expressions->builder.importText(s.text,expressions->context(),nullptr);
            expressions->refresh();
            QString message;
            for(const auto &d: expressions->diagnostics()) if(d.code=="sprintf_argument" || d.code=="sprintf_conversion") message=d.message;
            const auto codes=submit(probe,"print "+s.text,&out);
            QString printed;
            for(auto line: QString::fromUtf8(out).replace("\r\n","\n").split('\n')) {
                line=line.trimmed();
                for(const auto &prompt: {QStringLiteral("Enter command:"),QStringLiteral("more>")})
                    while(line.startsWith(prompt)) line=line.mid(prompt.size()).trimmed();
                if(!line.isEmpty()) { printed=line; break; }
            }
            const bool ok=!message.isEmpty() && codes.isEmpty() && printed==s.output && !expressions->commit->isEnabled();
            silentOk+=ok;
            silentLog<<s.text+": builder \""+message+"\", engine printed \""+printed+"\" codes "+codes.join(',');
        }
        log<<"silent:\n  "<<silentLog.join("\n  ")<<'\n';
        check(silentOk==silent.size(),
              "a numeric conversion of a text and an unrecognized conversion are refused by the builder; a real engine "
              "gives no error and prints the wrong text (0 for %d of \"x\"; [0|] for %i and %c): "+silentLog.join(" | "));

        // Assignments: a text into a numeric variable ends the CLI; += of a text is 3988.
        const auto crash=cliOn("string-into-number","fe/cube.fe",{"n21 := 3","n21 := sprintf \"%d\", 4","print n21"});
        const auto typed=importProgramText("k21 := 3\nk21 := \"now text\"\nq21 := \"a\"\nq21 += \"b\"\nq21 := 7\n");
        QStringList codes;
        for(const auto &d: typed.program.validate({},{}))
            if(d.severity==Diagnostic::Error) {
                codes<<d.code;
                log<<"  "<<d.code<<" at block "<<typed.program.label(d.authorId)<<": "<<d.message<<'\n';
            }
        const auto plus=submit(probe,"s21 += \"b\"",&out);
        const auto retype=markedLines(cli("string-to-number",{"q21 := \"a\"","q21 := 7","printf \"21h retyped %g\\n\", q21"}));
        log<<"assignment refusals: "<<codes.join(',')<<" | engine += "<<plus.join(',')<<" | crash exit "<<crash.exitCode
           <<" | retype "<<retype.join(" ")<<'\n';
        check(crash.crashed && codes==QStringList{"string_into_number","string_assign_operator"} &&
              plus.contains("3988") && retype==QStringList{"21h retyped 7"},
              QString("a text assigned to a variable that holds a number ends the CLI (exit code %1), so the program "
                      "check refuses it; += of a text is refused and a real engine gives 3988; a string variable may "
                      "take a number and then a text again (q21 := 7 prints 7): %2")
                  .arg(crash.exitCode).arg(codes.join(", ")));
    }

    // ---- 5. program text with string expressions ---------------------------------------------------
    {
        const QByteArray text=
            "a21 := \"one\" \"two\"\n"
            "b21 := SPRINTF \"%s:%05.1f\", a21, 2.5\n"
            "c21 := Date_And_Time\n"
            "if sizeof(c21) == 24 and is_defined(sprintf \"%s\", \"a21\") then printf \"21h import %s %s\\n\", b21, DATAFILENAME\n"
            "print sprintf \"21h import %d\", sizeof(\"x\"  \"yz\")\n";
        const auto imported=importProgramText(text);
        int opaque=0;
        std::function<void(const QVector<Statement> &)> walk=[&](const QVector<Statement> &list) {
            for(const auto &s: list) {
                opaque+=s.kind==Statement::Kind::Opaque;
                walk(s.init); walk(s.step); walk(s.body); walk(s.elseBody);
            }
        };
        walk(imported.program.statements);
        bool errors=false; QStringList problems;
        for(const auto &d: imported.program.validate({},{})) if(d.severity==Diagnostic::Error) { errors=true; problems<<d.message; }
        writePath(evidence("import-fixture.cmd"),text);
        const auto run=cli("import-fixture",{"read "+Actions::quoteString(evidence("import-fixture.cmd"))});
        check(imported.valid && opaque==0 && imported.emission.source==text && !errors &&
              markedLines(run)==QStringList({"21h import onetwo:002.5 fe/cube.fe","21h import 3"}) && !run.contains("ERROR"),
              QString("program text with string expressions in other spellings imports with %1 opaque block, re-emits "
                      "its exact bytes, and runs in the CLI: %2%3").arg(opaque).arg(markedLines(run).join(" | "))
                  .arg(problems.isEmpty()?QString():" ("+problems.join("; ")+")"));
        // An sprintf value before other printf values is not split wrongly:
        // 21z types it as one value, as the engine reads it, and the check
        // reports the engine's ERROR 3111 for %s of an sprintf with values.
        const auto ambiguous=importProgramText("printf \"%s %d\\n\", sprintf \"%d\", 3, 4\n");
        int ambiguousOpaque=0,values=-1; bool reported=false;
        for(const auto &s: ambiguous.program.statements) {
            if(s.kind==Statement::Kind::Opaque) ++ambiguousOpaque;
            if(s.kind==Statement::Kind::Printf) values=s.values.size();
        }
        for(const auto &d: ambiguous.program.validate({},{})) reported|=d.code=="format_argument";
        check(ambiguous.valid && ambiguousOpaque==0 && values==1 && reported,
              "a printf whose sprintf value is followed by other values is one printf block with one sprintf value "
              "(the engine's sprintf takes the rest of the list), refused as engine ERROR 3111 (21z)");
    }

    // ---- 6. help from the picker ------------------------------------------------------------------
    {
        fresh();
        panel->refresh();
        expressions->refresh();
        int reachable=0,entries=0,variables=0; QStringList broken;
        for(int i=0;i<expressions->picker->count();++i) {
            auto *item=expressions->picker->item(i);
            const auto key=item->data(Qt::UserRole+2).toString();
            if(!key.startsWith("string:") && !key.startsWith("stringvar:")) continue;
            ++entries; variables+=key.startsWith("stringvar:");
            expressions->picker->setCurrentItem(item);
            const QUrl url(expressions->manual->property("manualUrl").toString());
            const auto page=readPath(url.toLocalFile());
            if(expressions->manual->isEnabled() && !page.isEmpty() &&
               page.contains(("name=\""+url.fragment()+"\"").toUtf8())) ++reachable;
            else broken<<key;
        }
        check(entries>=14 && variables>=8 && reachable==entries,
              QString("the picker's Manual button reaches a local doc anchor for every string form and string "
                      "variable: %1/%2 (%3 string variables)%4").arg(reachable).arg(entries).arg(variables)
                  .arg(broken.isEmpty()?QString():"; broken: "+broken.join(' ')));
    }

    // ---- 7. the sample programs ------------------------------------------------------------------------
    {
        QStringList sources;
        for(const auto &name: QDir(root.filePath("fe")).entryList({"*.cmd"},QDir::Files,QDir::Name)) sources<<"fe/"+name;
        for(const auto &name: QDir(root.filePath("fe")).entryList({"*.fe"},QDir::Files,QDir::Name)) sources<<"fe/"+name+"#read";
        int files=0,nodes=0,rowOpaque=0; QStringList where,opaqueWhere,elsewhere;
        QMap<QString,int> forms;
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
            const auto stringNames=program.program.stringVariables();
            std::function<void(const QVector<Statement> &)> count=[&](const QVector<Statement> &list) {
                for(const auto &s: list) {
                    if(s.kind==Statement::Kind::Opaque) {
                        if(s.coverage=="lex.strings") { ++rowOpaque; opaqueWhere<<sourceName+": "+s.text.simplified().left(60); }
                        else if(s.text.contains(QRegularExpression("\\b(sprintf|date_and_time|warning_messages)\\b",
                                                                   QRegularExpression::CaseInsensitiveOption)))
                            elsewhere<<sourceName+" ["+s.coverage+"]: "+s.text.simplified().left(50);
                    }
                    QStringList fields={s.expression,s.condition,s.selector.where,s.selector.index};
                    for(const auto &v: s.values) fields<<v;
                    for(const auto &v: s.indices) fields<<v;
                    for(const auto &e: fields) {
                        if(e.trimmed().isEmpty()) continue;
                        Context context; context.allowUnknownSymbols=true; context.strings=stringNames;
                        const auto parsed=parse(e,context);
                        if(!parsed.expr) continue;
                        QStringList names,opaque;
                        strings(*parsed.expr,names,opaque);
                        names.removeAll("literal");
                        here+=names.size();
                        for(const auto &n: names) ++forms[n];
                        if(opaque.contains("lex.strings")) { ++rowOpaque; opaqueWhere<<sourceName+": "+e.left(60); }
                    }
                    count(s.init); count(s.step); count(s.body); count(s.elseBody);
                }
            };
            count(program.program.statements);
            nodes+=here;
            if(here) where<<QString("%1 (%2)").arg(sourceName).arg(here);
        }
        QStringList formText; for(auto it=forms.begin();it!=forms.end();++it) formText<<it.key()+" "+QString::number(it.value());
        writePath(evidence("corpus-strings.txt"),("typed string nodes by form: "+formText.join(", ")+"\nfiles: "+
                  where.join(", ")+"\nstring text inside blocks another row owns:\n  "+elsewhere.join("\n  ")+"\n").toUtf8());
        check(files>=60 && rowOpaque==0 && nodes>=20,
              QString("sample programs: %1 valid imports hold %2 typed string nodes (%3; %4); %5 source-only node or "
                      "block of lex.strings%6; %7 statements with string text stay whole blocks of other rows "
                      "(corpus-strings.txt)").arg(files).arg(nodes).arg(formText.join(", ")).arg(where.join(", "))
                  .arg(rowOpaque).arg(opaqueWhere.isEmpty()?QString():": "+opaqueWhere.join(" | ")).arg(elsewhere.size()));
    }

    probe.forceTerminate();
    log<<"checks "<<count<<'\n'<<"RESULT "<<(passed?"PASS":"FAIL")<<'\n';
    return passed?0:1;
}
