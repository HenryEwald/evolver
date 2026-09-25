// 21f gate: internal variables, constants and named colors.
//
// Through the real Expression builder and Program dock, a separate real
// engine and the plain CLI (bin/evolver.exe -p1), on fe/cube.fe:
//   1. the catalogs are the lexer's tables: every src/datafile.lex
//      internal_variables name (104, aliases sharing their canonical token)
//      and every colornames name (22) with the integer src/extern.h gives it;
//   2. each name imports alone as a typed internal variable or color
//      constant, with its spelling kept;
//   3. the mutability of every internal variable is measured in one CLI
//      session (`print name`, then `name := name`): read-only is SYNTAX
//      ERROR 1414, set-only reads as ERROR 2385, the MPI-only name is ERROR
//      1208; the catalog, the builder's read check and the Program dock's
//      assignment check agree with it for all 104;
//   4. a program built with dock widgets assigns a read-write variable, an
//      alias, a color into `background`, a compound assignment and the
//      set-only gap_constant, and prints read-only, alias, color and
//      read-write values: its Run in the active engine, a handwritten
//      command file in a separate real engine and the generated file in the
//      CLI print the same line;
//   5. a read-only assignment made with the dock is refused before any
//      engine with the engine's error, and a real engine confirms 1414 on
//      the emitted text; the set-only read and the MPI-only name likewise;
//   6. the builder inserts a color from the picker (swatch, integer, alias
//      kept) and the picker's Manual button reaches a local doc anchor for
//      every internal variable and color;
//   7. program text with internal assignments imports as assignment blocks
//      (no opaque block) and re-emits its exact bytes; the sample programs
//      are counted.
#include "authoring/programdocument.h"
#include "authoring/programsource.h"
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

using namespace Authoring;
using namespace Authoring::Expressions;

namespace {

// Lexer table rows as (name, token).
QList<QPair<QString,QString>> lexerRows(const QString &lex,const QString &table)
{
    QList<QPair<QString,QString>> rows;
    QRegularExpression block(table+"\\[\\]\\s*=\\s*\\{(.*?)\\n\\s*\\};",QRegularExpression::DotMatchesEverythingOption);
    const auto match=block.match(lex);
    if(!match.hasMatch()) return rows;
    QRegularExpression entry("\\{\\s*\"([^\"]+)\"\\s*,\\s*([A-Za-z0-9_]+)\\s*\\}");
    auto it=entry.globalMatch(match.captured(1));
    while(it.hasNext()) { const auto m=it.next(); rows.append({m.captured(1),m.captured(2)}); }
    return rows;
}

// Lines that start with `21f `, prompts removed.
QStringList markedLines(const QByteArray &bytes)
{
    QStringList lines;
    for(auto line: QString::fromUtf8(bytes).replace("\r\n","\n").split('\n')) {
        line=line.trimmed();
        for(const auto &prompt: {QStringLiteral("Enter command:"),QStringLiteral("more>")})
            while(line.startsWith(prompt)) line=line.mid(prompt.size()).trimmed();
        if(line.startsWith("21f ")) lines<<line;
    }
    return lines;
}

}

int verifyInternals(Shell &shell,Engine &active,const QString &engineExecutable,const QString &directory)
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
    // The plain CLI on fe/cube.fe, stdout and stderr merged in order.
    auto cli=[&](const QString &name,const QStringList &commands) {
        QProcess process;
        auto environment=QProcessEnvironment::systemEnvironment();
        environment.insert("EVOLVERPATH",evolverPath);
        process.setProcessEnvironment(environment);
        process.setProcessChannelMode(QProcess::MergedChannels);
        process.setWorkingDirectory(root.absolutePath());
        process.setProgram(root.filePath("bin/evolver.exe"));
        process.setArguments({"-p1","fe/cube.fe"});
        process.start();
        process.write((commands.join('\n')+"\nq\nq\n").toUtf8());
        process.closeWriteChannel();
        if(!process.waitForFinished(180000)) { process.kill(); process.waitForFinished(5000); }
        const auto out=process.readAll();
        writePath(evidence("cli/"+name+".txt"),out);
        return out;
    };
    const auto lex=QString::fromLatin1(readPath("src/datafile.lex"));

    // ---- 0. prerequisite and the active simulation -------------------------------------------
    check(readPath("planning/gui/validation/21e-macros/checks.txt").contains("RESULT PASS"),
          "prerequisite: the 21e gate evidence records RESULT PASS");
    check(wait([&] { return active.ready && active.haveState; }),"active simulation reaches a ready boundary");

    // ---- 1. the catalogs are the lexer's tables ----------------------------------------------
    const auto ivRows=lexerRows(lex,"internal_variables");
    const auto colorRows=lexerRows(lex,"colornames");
    {
        QStringList lexNames,catalog;
        for(const auto &r: ivRows) lexNames<<r.first;
        for(const auto &v: internalVariables()) catalog<<v.name;
        check(ivRows.size()==104 && lexNames==catalog,
              QString("the internal-variable catalog is src/datafile.lex internal_variables in order: %1 lexer rows, "
                      "%2 catalog rows").arg(ivRows.size()).arg(catalog.size()));
        // An alias shares its canonical variable's token; distinct canonical
        // names have distinct tokens.
        QHash<QString,QString> token; for(const auto &r: ivRows) token.insert(r.first,r.second);
        bool aliases=true; int aliasCount=0; QStringList aliasText;
        for(const auto &v: internalVariables()) {
            if(!v.canonical.isEmpty()) {
                ++aliasCount; aliasText<<v.name+"="+v.canonical;
                aliases&=token.value(v.name)==token.value(v.canonical) && findInternalVariable(v.canonical) &&
                         findInternalVariable(v.canonical)->canonical.isEmpty();
            }
            for(const auto &w: internalVariables())
                if(&w!=&v && v.canonical.isEmpty() && w.canonical.isEmpty() && token.value(v.name)==token.value(w.name))
                    aliases=false;
        }
        check(aliases && aliasCount==7,
              "aliases are exactly the rows sharing a lexer token with a canonical variable: "+aliasText.join(", "));
        // src/extern.h: CLEAR is -1, enum COLORS counts BLACK..WHITE from 0.
        const auto externH=QString::fromLatin1(readPath("src/extern.h"));
        QHash<QString,int> value{{"CLEAR",externH.contains("#define CLEAR (-1)")?-1:-99}};
        const auto enumBody=QRegularExpression("enum COLORS \\{(.*?)\\};",QRegularExpression::DotMatchesEverythingOption)
                                .match(externH).captured(1);
        int next=0;
        const auto bare=QString(enumBody).remove(QRegularExpression("/\\*.*?\\*/"));
        for(auto word: bare.split(',')) {
            word=word.trimmed();
            if(!word.isEmpty()) value.insert(word,next++);
        }
        QStringList lexColors,catalog2; bool values=true;
        for(const auto &r: colorRows) {
            lexColors<<r.first;
            const auto *c=findColor(r.first);
            values&=c && value.contains(r.second) && c->value==value.value(r.second) &&
                    findColor(c->canonical) && findColor(c->canonical)->value==c->value;
        }
        for(const auto &c: colors()) catalog2<<c.name;
        check(colorRows.size()==22 && lexColors==catalog2 && values && next==16,
              "the color catalog is src/datafile.lex colornames (22 names) and each integer is src/extern.h's "
              "(clear/transparent -1, black 0 ... white 15; gray and grey are lightgray 7)");
    }

    // ---- 2. each name imports typed ------------------------------------------------------------
    {
        int typed=0,colorTyped=0; QStringList bad;
        for(const auto &r: ivRows) {
            Context context; context.allowUnknownSymbols=true;
            // Upper case too: the lexer compares with stricmp.
            for(const auto &spelled: {r.first,r.first.toUpper()}) {
                const auto parsed=parse(spelled,context);
                const auto *info=findInternalVariable(r.first);
                const bool ok=parsed.expr && parsed.expr->kind==Kind::InternalVariable && info &&
                              parsed.expr->text==(info->canonical.isEmpty()?info->name:info->canonical) &&
                              emitSource(*parsed.expr)==spelled;
                if(ok && spelled==r.first) ++typed;
                if(!ok) bad<<spelled;
            }
        }
        for(const auto &r: colorRows) {
            for(const auto &spelled: {r.first,r.first.toUpper()}) {
                const auto parsed=parse(spelled,{});
                const auto *c=findColor(r.first);
                const bool ok=parsed.expr && parsed.expr->kind==Kind::Constant && c && parsed.expr->text==c->canonical &&
                              emitSource(*parsed.expr)==spelled &&
                              describe(*parsed.expr).contains("[color "+QString::number(c->value)+"]");
                if(ok && spelled==r.first) ++colorTyped;
                if(!ok) bad<<spelled;
            }
        }
        check(typed==104 && colorTyped==22 && bad.isEmpty(),
              QString("each name imports alone, in lower and upper case, as a typed node with its spelling kept: "
                      "%1/104 internal variables, %2/22 colors%3").arg(typed).arg(colorTyped)
                  .arg(bad.isEmpty()?QString():"; not typed: "+bad.join(' ')));
    }

    // ---- 3. mutability measured on the CLI -----------------------------------------------------
    {
        QStringList commands;
        for(const auto &r: ivRows) {
            commands<<QString("printf \"21f R %1\\n\"").arg(r.first)<<"print "+r.first
                    <<QString("printf \"21f W %1\\n\"").arg(r.first)<<r.first+" := "+r.first;
        }
        commands<<"printf \"21f end\\n\"";
        const auto out=QString::fromUtf8(cli("mutability",commands)).replace("\r\n","\n");
        // Segment the transcript at the markers.
        QHash<QString,QString> segment;
        QString current; QString text;
        for(const auto &line: out.split('\n')) {
            auto trimmed=line.trimmed();
            while(trimmed.startsWith("Enter command:")) trimmed=trimmed.mid(14).trimmed();
            if(trimmed.startsWith("21f ")) {
                if(!current.isEmpty()) segment.insert(current,text);
                current=trimmed.mid(4); text.clear();
                continue;
            }
            text+=trimmed+"\n";
        }
        if(!current.isEmpty()) segment.insert(current,text);
        QFile csv(evidence("internal-variables.csv"));
        csv.open(QIODevice::WriteOnly|QIODevice::Text);
        QTextStream table(&csv);
        table<<"name,canonical,catalog,cli,cli_read,cli_assign,builder_read_error,program_assign_error,help\n";
        int agree=0; QStringList differ; QMap<QString,int> classes;
        for(const auto &r: ivRows) {
            const auto read=segment.value("R "+r.first),write=segment.value("W "+r.first);
            QString measured="read_write";
            if(read.contains("ERROR 1208")) measured="guarded";
            else if(read.contains("2385")) measured="set_only";
            else if(write.contains("ERROR 1414")) measured="read_only";
            const auto *info=findInternalVariable(r.first);
            const QString catalog=!info?QString("missing"):!info->guard.isEmpty()?QString("guarded"):info->mutability;
            classes[measured]+=1;
            // The builder's read check.
            Context context; context.allowUnknownSymbols=true;
            const auto parsed=parse(r.first,context);
            bool readError=false;
            if(parsed.expr) for(const auto &d: validate(*parsed.expr,context)) readError|=d.severity==Diagnostic::Error;
            // The Program dock's assignment check on imported text.
            const auto imported=importProgramText((r.first+" := 1\n").toUtf8());
            bool assignError=false; QString assignCode;
            const bool assignment=imported.valid && imported.program.statements.size()==1 &&
                                  imported.program.statements[0].kind==Statement::Kind::Assignment &&
                                  imported.program.statements[0].internal==r.first;
            for(const auto &d: imported.program.validate({},{}))
                if(d.severity==Diagnostic::Error) { assignError=true; assignCode=d.code; }
            const bool expectRead=measured=="guarded" || measured=="set_only";
            const bool expectAssign=measured=="guarded" || measured=="read_only";
            const bool ok=catalog==measured && readError==expectRead && assignError==expectAssign &&
                          (!assignError || assignCode==(measured=="guarded"?"internal_guard":"internal_read_only"));
            // An action-registry assignment (scale_limit := 1 ...) stays that action.
            const bool shape=assignment || (imported.valid && imported.program.statements.size()==1 &&
                                            imported.program.statements[0].kind==Statement::Kind::Action);
            if(ok && shape) ++agree; else differ<<r.first+" ("+catalog+" / cli "+measured+")";
            auto first=[](QString s) { return s.section('\n',0,0).replace('"','\'').left(80); };
            table<<r.first<<','<<(info?info->canonical:QString())<<','<<catalog<<','<<measured<<",\""<<first(read)
                 <<"\",\""<<first(write)<<"\","<<readError<<','<<assignError<<','
                 <<(info?info->helpFile+"#"+info->helpAnchor:QString())<<'\n';
        }
        QStringList classText; for(auto it=classes.begin();it!=classes.end();++it) classText<<it.key()+" "+QString::number(it.value());
        check(segment.contains("end") && agree==104,
              QString("the CLI measures every internal variable (print, then name := name) and the catalog, the "
                      "builder's read check and the Program dock's assignment check agree for %1/104 (%2)%3 "
                      "(internal-variables.csv)").arg(agree).arg(classText.join(", "))
                  .arg(differ.isEmpty()?QString():"; differ: "+differ.join(", ")));
    }

    // ---- 4. a program built with the dock, in three engines --------------------------------------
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
    // The variable is chosen from the dock's list, the value from the builder.
    auto chooseVariable=[&](const QString &name) {
        const int index=panel->variableName->findText(name);
        if(index>=0) panel->variableName->setCurrentIndex(index);
        return index>=0;
    };
    auto builderPick=[&](const QString &key) {
        expressions->builder.reset(hole()); expressions->refresh();
        expressions->filter->clear();
        for(int i=0;i<expressions->picker->count();++i)
            if(expressions->picker->item(i)->data(Qt::UserRole+2).toString()==key) {
                expressions->picker->setCurrentRow(i);
                click(expressions->insert);
                return true;
            }
        return false;
    };
    auto builderLiteral=[&](const QString &lexeme) {
        expressions->builder.reset(hole()); expressions->refresh();
        expressions->literal->setText(lexeme); click(expressions->setLiteral);
        return true;
    };
    click(panel->newProgram);
    QStringList listed;
    bool picked=true;
    kind("assignment");
    panel->refresh();
    for(const auto &name: {"scale","integration_order_1d","background","total_time","gap_constant","vertex_count"})
        if(panel->variableName->findText(name)>=0) listed<<name;
    check(listed.size()==6 && panel->variableName->itemData(panel->variableName->findText("vertex_count"),
                                                           Qt::ToolTipRole).toString().contains("read-only"),
          "the Program dock's variable list offers the internal variables with their mutability ("+listed.join(", ")+")");
    // 1: scale := 0.15   2: integration_order_1d := 5   3: background := grey
    // 4: total_time += 1   5: gap_constant := 0   6: printf
    struct Assign { QString name,op,value; bool color; };
    const QList<Assign> assigns={{"scale",":=","0.15",false},{"integration_order_1d",":=","5",false},
                                 {"background",":=","color:grey",true},{"total_time","+=","1",false},
                                 {"gap_constant",":=","0",false}};
    QVector<AuthorId> ids;
    for(const auto &a: assigns) {
        kind("assignment");
        picked&=chooseVariable(a.name);
        panel->assignOperator->setCurrentText(a.op);
        picked&=a.color?builderPick(a.value):builderLiteral(a.value);
        click(panel->expressionFromBuilder);
        ids<<add("after");
    }
    kind("printf");
    panel->format->setText("21f vals %g %.15g %g %g %g %g %g %g %g\\n");
    panel->values->setPlainText("vertex_count\nscale\nintegral_order_1d\nbackground\neigenpos\nlightred\ntotal_time\n"
                                "transform_count\nclear");
    ids<<add("after");
    QStringList texts;
    for(const auto &id: ids) { QString e; if(const auto *s=doc().find(id)) texts<<doc().statementSource(*s,&e); }
    log<<"program blocks:\n  "<<texts.join("\n  ")<<'\n';
    const auto diagnostics=doc().validate(editor.modelParameters,editor.engineSymbols);
    QStringList problems; for(const auto &d: diagnostics) problems<<QString(d.severity==Diagnostic::Error?"error ":"warning ")+d.code+": "+d.message;
    check(picked && ids.size()==6 && !ids.contains(AuthorId()) && texts.value(0)=="scale := 0.15" &&
          texts.value(1)=="integration_order_1d := 5" && texts.value(2)=="background := grey" &&
          texts.value(3)=="total_time += 1" && texts.value(4)=="gap_constant := 0" &&
          !ProgramDocument::hasErrors(diagnostics) && panel->run->isEnabled(),
          "six blocks from dock widgets and builder picks: a read-write variable, an alias, a color (grey kept) into "
          "background, a compound assignment and the set-only gap_constant, then a printf; no error"+
          (problems.isEmpty()?QString():" ("+problems.join("; ")+")"));
    const auto generated=panel->sourceView->toPlainText().toUtf8();
    writePath(evidence("21f-program.cmd"),generated);
    const QByteArray handwritten=
        "// 21f handwritten reference\n"
        "scale := 0.15\n"
        "integration_order_1d := 5\n"
        "background := grey\n"
        "total_time += 1\n"
        "gap_constant := 0\n"
        "printf \"21f vals %g %.15g %g %g %g %g %g %g %g\\n\", vertex_count, scale, integral_order_1d, background, "
        "eigenpos, lightred, total_time, transform_count, clear\n";
    writePath(evidence("21f-handwritten.cmd"),handwritten);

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
    auto submit=[&](Engine &engine,const QString &text,QByteArray *out) {
        const auto start=engine.stdoutBytes.size();
        const int diagnosticsBefore=engine.diagnostics.size();
        const bool ok=engine.submit(text) &&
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
    const auto probeCodes=submit(probe,"read "+Actions::quoteString(evidence("21f-handwritten.cmd")),&probeOut);
    const auto probeLines=markedLines(probeOut);
    const auto cliOut=cli("generated",{"read "+Actions::quoteString(evidence("21f-program.cmd"))});
    const auto cliLines=markedLines(cliOut);
    const auto cliHand=markedLines(cli("handwritten",{"read "+Actions::quoteString(evidence("21f-handwritten.cmd"))}));
    log<<"gui run:     "<<guiLines.join(" | ")<<"\nprobe (hand): "<<probeLines.join(" | ")<<"\ncli (gen):   "
       <<cliLines.join(" | ")<<"\ncli (hand):  "<<cliHand.join(" | ")<<'\n';
    check(ran && guiLines.size()==1 && guiLines==probeLines && guiLines==cliLines && guiLines==cliHand &&
          probeCodes.isEmpty() && guiLines.value(0)=="21f vals 14 0.15 5 7 0 12 1 1 -1",
          "Run in the active engine, the handwritten file in a separate engine and both files in the CLI print the "
          "same line: vertex_count 14 (read-only), scale 0.15 (read-write), integral_order_1d 5 (set through the "
          "alias integration_order_1d), background 7 (grey), eigenpos 0 (alias), lightred 12, total_time 1 (+=), "
          "transform_count 1, clear -1: "+guiLines.join(" | "));

    // ---- 5. refusals before any engine, confirmed by a real engine ----------------------------
    {
        const int cursor=editor.historyCursor();
        kind("assignment");
        chooseVariable("vertex_count");
        panel->assignOperator->setCurrentText(":=");
        builderLiteral("3"); click(panel->expressionFromBuilder);
        place("after");
        click(panel->addBlock);
        const auto roMessage=panel->status->text();
        const bool unchanged=editor.historyCursor()==cursor;
        // The same text arriving through the program text is kept as a
        // block, which the validator marks and which blocks Run.
        const auto typed=importProgramText("vertex_count := 3\n");
        QString typedMessage;
        for(const auto &d: typed.program.validate({},{})) if(d.code=="internal_read_only") typedMessage=d.message;
        QByteArray out;
        const auto roCodes=submit(probe,"vertex_count := 3",&out);
        log<<"read-only refusal: "<<roMessage<<" | text: "<<typedMessage<<" | engine "<<roCodes.join(',')<<'\n';
        check(unchanged && roMessage.contains("1414") && typedMessage.contains("1414") && roCodes.contains("1414"),
              "vertex_count := 3 made with the dock is refused before any engine and records nothing (\""+roMessage+
              "\"); typed as program text it is a block the validator refuses with the same error; a real engine "
              "gives "+roCodes.join(',')+" on the text");
        while(editor.historyCursor()>cursor) editor.undo();
        panel->refresh();

        // The set-only read and the MPI-only name in the builder.
        QList<Diagnostic> found;
        expressions->builder.reset(hole()); expressions->refresh();
        expressions->builder.importText("spring_constant",expressions->context(),&found);
        expressions->refresh();
        QString setOnly; for(const auto &d: expressions->diagnostics()) if(d.code=="internal_set_only") setOnly=d.message;
        const auto soCodes=submit(probe,"print spring_constant",&out);
        expressions->builder.reset(hole()); expressions->refresh();
        expressions->builder.importText("corona_state",expressions->context(),&found);
        expressions->refresh();
        QString guard; for(const auto &d: expressions->diagnostics()) if(d.code=="internal_guard") guard=d.message;
        const auto guardCodes=submit(probe,"print corona_state",&out);
        log<<"set-only: "<<setOnly<<" | engine "<<soCodes.join(',')<<"\nguard: "<<guard<<" | engine "
           <<guardCodes.join(',')<<'\n';
        check(setOnly.contains("2385") && soCodes.contains("2385") && guard.contains("MPI_EVOLVER") &&
              guardCodes.contains("1208") && !expressions->commit->isEnabled(),
              "reading spring_constant (set-only) and corona_state (MPI build only) is an error in the builder, "
              "Commit is off, and a real engine gives "+soCodes.join(',')+" and "+guardCodes.join(','));
    }

    // ---- 6. colors and help from the picker ---------------------------------------------------
    {
        expressions->builder.reset(hole()); expressions->refresh();
        expressions->filter->setText("grey");
        QTest::qWait(20);
        QListWidgetItem *greyItem=nullptr;
        for(int i=0;i<expressions->picker->count();++i)
            if(expressions->picker->item(i)->data(Qt::UserRole+2).toString()=="color:grey") greyItem=expressions->picker->item(i);
        bool inserted=false;
        if(greyItem) { expressions->picker->setCurrentItem(greyItem); click(expressions->insert); inserted=true; }
        const auto root_=expressions->builder.root();
        const auto manualUrl=expressions->manual->property("manualUrl").toString();
        check(inserted && greyItem && !greyItem->icon().isNull() && greyItem->text().contains("= 7") &&
              greyItem->text().contains("lightgray") && root_.kind==Kind::Constant && root_.text=="lightgray" &&
              expressions->source->text()=="grey" && QUrl(manualUrl).fragment()=="colors",
              "the picker lists grey with its swatch, integer 7 and meaning lightgray; Insert gives a color node "
              "whose source keeps 'grey'; Manual opens "+manualUrl);
        expressions->filter->clear();
        QTest::qWait(20);
        int reachable=0,entries=0; QStringList broken;
        for(int i=0;i<expressions->picker->count();++i) {
            auto *item=expressions->picker->item(i);
            const auto key=item->data(Qt::UserRole+2).toString();
            if(!key.startsWith("internal:") && !key.startsWith("color:")) continue;
            ++entries;
            expressions->picker->setCurrentItem(item);
            const QUrl url(expressions->manual->property("manualUrl").toString());
            const auto page=readPath(url.toLocalFile());
            if(expressions->manual->isEnabled() && !page.isEmpty() &&
               page.contains(("name=\""+url.fragment()+"\"").toUtf8())) ++reachable;
            else broken<<key;
        }
        check(entries==126 && reachable==126,
              QString("the picker's Manual button reaches a local doc anchor for every internal variable and color: "
                      "%1/%2 entries%3").arg(reachable).arg(entries)
                  .arg(broken.isEmpty()?QString():"; broken: "+broken.join(' ')));
        expressions->builder.reset(hole()); expressions->refresh();
    }

    // ---- 7. text import and the sample programs -------------------------------------------------
    {
        const QByteArray text=
            "Scale := 0.2;  // spelled as typed\n"
            "eigenpos_seen := eigenpos + 0\n"
            "if vertex_count > 2 then { integration_order_2d := 6; background := LightRed }\n"
            "for ( total_time := 0 ; total_time < 2 ; total_time += 1 ) print total_time\n"
            "spring_constant := 1\n";
        const auto imported=importProgramText(text);
        int internal=0,opaque=0;
        std::function<void(const QVector<Statement> &)> walk=[&](const QVector<Statement> &list) {
            for(const auto &s: list) {
                internal+=s.kind==Statement::Kind::Assignment && !s.internal.isEmpty();
                opaque+=s.kind==Statement::Kind::Opaque;
                walk(s.init); walk(s.step); walk(s.body); walk(s.elseBody);
            }
        };
        walk(imported.program.statements);
        bool errors=false; for(const auto &d: imported.program.validate({},{})) errors|=d.severity==Diagnostic::Error;
        check(imported.valid && internal==6 && opaque==0 && imported.emission.source==text && !errors,
              QString("program text with internal assignments (a spelling in capitals, an if body, a for loop's "
                      "initializer and increment, the set-only spring_constant) imports as %1 internal assignment "
                      "blocks, %2 opaque, and re-emits its exact bytes").arg(internal).arg(opaque));
        writePath(evidence("import-fixture.cmd"),text);
        const auto cliImport=cli("import-fixture",{"read "+Actions::quoteString(evidence("import-fixture.cmd")),
                                                   "printf \"21f import %g %g %g\\n\", scale, integral_order_2d, background"});
        check(markedLines(cliImport)==QStringList{"21f import 0.2 6 12"} && !cliImport.contains("ERROR"),
              "the fixture runs in the CLI without error: "+markedLines(cliImport).join(" | "));

        // Sample programs: internal assignments that import as blocks, and
        // any opaque block that starts with an internal variable.
        QStringList sources;
        for(const auto &name: QDir(root.filePath("fe")).entryList({"*.cmd"},QDir::Files,QDir::Name)) sources<<"fe/"+name;
        for(const auto &name: QDir(root.filePath("fe")).entryList({"*.fe"},QDir::Files,QDir::Name)) sources<<"fe/"+name+"#read";
        int files=0,blocks=0,opaqueInternal=0,colorUses=0; QStringList opaqueText;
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
            static const QRegularExpression first("^\\s*([A-Za-z_][A-Za-z0-9_]*)\\s*(:=|\\+=|-=|\\*=|/=)");
            std::function<void(const QVector<Statement> &)> count=[&](const QVector<Statement> &list) {
                for(const auto &s: list) {
                    blocks+=s.kind==Statement::Kind::Assignment && !s.internal.isEmpty();
                    if(s.kind==Statement::Kind::Opaque) {
                        const auto m=first.match(s.text);
                        if(m.hasMatch() && findInternalVariable(m.captured(1))) { ++opaqueInternal; opaqueText<<sourceName; }
                    }
                    for(const auto &e: QStringList{s.expression,s.condition,s.selector.where}+QStringList(s.values.begin(),s.values.end())) {
                        if(e.trimmed().isEmpty()) continue;
                        Context context; context.allowUnknownSymbols=true;
                        const auto parsed=parse(e,context);
                        if(!parsed.expr) continue;
                        std::function<void(const Expr &)> visit=[&](const Expr &x) {
                            colorUses+=x.kind==Kind::Constant && findColor(x.text);
                            for(const auto &c: x.children) visit(c);
                        };
                        visit(*parsed.expr);
                    }
                    count(s.init); count(s.step); count(s.body); count(s.elseBody);
                }
            };
            count(program.program.statements);
        }
        check(files>=60 && opaqueInternal==0,
              QString("sample programs: %1 valid imports hold %2 internal-variable assignment blocks and %3 color "
                      "constants; %4 opaque blocks assign an internal variable%5").arg(files).arg(blocks).arg(colorUses)
                  .arg(opaqueInternal).arg(opaqueText.isEmpty()?QString():" ("+opaqueText.join(", ")+")"));
    }

    probe.forceTerminate();
    log<<"checks "<<count<<'\n'<<"RESULT "<<(passed?"PASS":"FAIL")<<'\n';
    return passed?0:1;
}
