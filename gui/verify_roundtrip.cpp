// V12 acceptance gate: program text round trip.
//
// Through the real Program dock on fe/cube.fe:
//   1. the V09, V10, V11 and V12 handwritten command files open as blocks
//      with their exact text kept; each is formatted to canonical text, and
//      the original and canonical texts print the same output in separate
//      real engines (text -> visual -> text preserves semantics);
//   2. a generated command file reads back with its AuthorIds;
//   3. block edits on handwritten text (a field, a rename, an insertion, a
//      move, a deletion, an edit inside a compound block) rewrite only the
//      bytes of the blocks they change, keep every comment, and Undo
//      restores the exact text; the edited program runs in the active engine
//      and matches its canonical form in a separate engine;
//   4. typed text edits are applied as one history entry and keep the
//      AuthorIds of the blocks they did not change;
//   5. invalid typed text is never lost: Apply refuses it, the text stays as
//      typed, it saves byte for byte, the blocks keep the last valid program
//      read-only, and a fresh real engine rejects the same text;
//   6. procedure and function redefinitions, command definitions and a
//      single-letter redefinition are created with dock gestures and match
//      the engine;
//   7. valid built-in syntax without a visual editor is kept as written,
//      labelled with its coverage row and continuation card, runs unchanged,
//      and stays outstanding coverage;
//   8. fe/cube.fe's read section imports as command blocks;
//   9. a runtime error in imported text maps to its inner block.
#include "authoring/programdocument.h"
#include "authoring/programsource.h"
#include "actions.h"
#include "engine.h"
#include "verify_sync.h"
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
#include <QPushButton>
#include <QRegularExpression>
#include <QScrollArea>
#include <QTableWidget>
#include <QTextCursor>
#include <QTextStream>
#include <QTreeWidget>
#include <QtTest/QTest>

using namespace Authoring;

namespace {

// As in the V09-V11 gates: prompt echo removed, the heap statistic masked.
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

QStringList ids(const ProgramDocument &doc)
{
    QStringList list;
    for(const auto &row: doc.rows()) list<<row.statement->authorId;
    return list;
}

int opaqueCount(const ProgramDocument &doc)
{
    int n=0;
    for(const auto &row: doc.rows()) n+=row.statement->kind==Statement::Kind::Opaque;
    return n;
}

// The pane displays LF, but imports, edits and exports keep the file's
// newline convention. Compare exact bytes in that convention on Windows too.
QByteArray fileText(QString text,const QByteArray &reference)
{
    text.replace("\r\n","\n");
    if(reference.contains("\r\n")) text.replace("\n","\r\n");
    return text.toUtf8();
}

}

int verifyRoundtrip(Shell &shell,Engine &active,const QString &engineExecutable,const QString &directory)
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
    auto evidence=[&](const QString &name) { return QDir(directory).absoluteFilePath(name); };

    // ---- 0. prerequisite and the active simulation ------------------------------------
    check(readFile("planning/gui/validation/V11-native/checks.txt").contains("RESULT PASS"),
          "prerequisite V11 gate evidence records RESULT PASS");
    check(wait([&] { return active.ready && active.haveState; }),"active simulation reaches a ready boundary");
    check(shell.loadedModelPath.endsWith("fe/cube.fe"),"the active simulation loaded fe/cube.fe");
    const auto activeGeneration=active.stateGeneration,activeRevision=active.stateRevision;

    shell.setAuthorMode(true);
    auto *panel=shell.programPanel;
    check(panel && shell.programDock && shell.programDock->isVisible() && panel->sourceView &&
          !panel->sourceView->isReadOnly() && panel->applyTextButton && panel->discardTextButton &&
          panel->formatButton && panel->openText && panel->readSectionButton && panel->textState &&
          panel->blockKind->findData("command")>=0,
          "the Program dock carries the V12 controls: an editable program text pane, Apply text, Discard text "
          "edits, Format, Open .cmd text, Import read section, the text state line and the command block kind");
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
    auto errors=[&]() {
        QStringList list;
        for(const auto &d: doc().validate(editor.modelParameters,editor.engineSymbols))
            if(d.severity==Diagnostic::Error) list<<doc().label(d.authorId)+": "+d.message;
        return list;
    };
    // Typing into the text pane: an edit at the text cursor, as the keyboard makes it.
    auto typeReplace=[&](const QString &from,const QString &to) {
        auto *view=panel->sourceView;
        const auto current=view->toPlainText();
        const int at=int(current.indexOf(from));
        if(at<0) return false;
        QTextCursor cursor(view->document());
        cursor.setPosition(at);
        cursor.setPosition(at+int(from.size()),QTextCursor::KeepAnchor);
        view->setTextCursor(cursor);
        view->setFocus();
        cursor.insertText(to);
        QTest::qWait(400);   // the pane re-reads typed text after a pause
        return true;
    };
    auto typeAll=[&](const QString &content) {
        panel->sourceView->selectAll();
        panel->sourceView->textCursor().insertText(content);
        QTest::qWait(400);
    };
    auto apply=[&]() { click(panel->applyTextButton); return panel->status->text(); };

    // Real engines.
    auto launch=[&](Engine &engine) {
        engine.launch(engineExecutable,root.filePath("fe/cube.fe"),root.absolutePath());
        return wait([&] { return (engine.ready && engine.haveState) || engine.failed || engine.finished; }) &&
               engine.ready && !engine.failed && verifyOutputBarrier(engine);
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
    // One command file in a fresh real engine: its error codes and output.
    auto runFresh=[&](const QString &path,QStringList *lines) {
        Engine fresh(nullptr);
        QByteArray out;
        const bool started=launch(fresh);
        const auto codes=started?readIn(fresh,path,&out):QStringList{"no-start"};
        fresh.stop(); wait([&] { return fresh.finished; },10000);
        if(lines) *lines=programOutput(out);
        return codes;
    };
    QFile compareFile(QDir(directory).filePath("output-compare.txt"));
    compareFile.open(QIODevice::WriteOnly|QIODevice::Text);
    QTextStream compare(&compareFile);
    auto compareOutputs=[&](const QString &title,const QStringList &left,const QStringList &right) {
        compare<<"# "<<title<<"\n";
        int same=0;
        for(int i=0;i<qMax(left.size(),right.size());++i) {
            const bool equal=left.value(i)==right.value(i);
            same+=equal;
            compare<<(equal?"= ":"! ")<<left.value(i)<<"  ||  "<<right.value(i)<<'\n';
        }
        compare<<"\n";
        compare.flush();
        return same;
    };

    // ---- 1. handwritten programs: text -> blocks -> text --------------------------------
    struct Fixture { QString name,path; int topLevel; int minimumLines; };
    const QList<Fixture> fixtures={
        {"V09","planning/gui/fixtures/authoring/v09-program-handwritten.cmd",10,6},
        {"V10","planning/gui/fixtures/authoring/v10-control-handwritten.cmd",16,20},
        {"V11","planning/gui/fixtures/authoring/v11-procedures-handwritten.cmd",13,16},
        {"V12","planning/gui/fixtures/authoring/v12-roundtrip-handwritten.cmd",19,18}};
    QHash<QString,QStringList> originalOutputs;
    for(const auto &f: fixtures) {
        const auto bytes=readFile(f.path);
        QString why;
        const bool opened=panel->openCommandFile(root.filePath(f.path),&why);
        QStringList kinds;
        for(const auto &s: doc().statements) kinds<<doc().describe(s).section(':',0,0);
        log<<f.name<<" source-equal "<<(editor.source()==bytes)<<" canonical "<<editor.canonical()<<" pane-equal "
           <<(panel->sourceView->toPlainText()==QString::fromUtf8(bytes).replace("\r\n","\n"))<<" cursor "<<editor.historyCursor()<<'\n';
        log<<f.name<<" blocks "<<doc().statements.size()<<" rows "<<doc().rows().size()<<" opaque "<<opaqueCount(doc())
           <<" errors "<<errors().join(" | ")<<" why "<<why<<'\n'<<f.name<<" kinds "<<kinds.join(", ")<<'\n';
        check(opened && editor.source()==bytes && !editor.canonical() && doc().statements.size()==f.topLevel &&
              opaqueCount(doc())==0 && errors().isEmpty() &&
              panel->sourceView->toPlainText()==QString::fromUtf8(bytes).replace("\r\n","\n") && !panel->textPending() &&
              editor.historyCursor()==0,
              QString("%1: Open .cmd text reads %2 into %3 top-level blocks (%4 in all), none kept as opaque text, "
                      "no errors; the program keeps the file's exact bytes (CRLF newlines too) and the pane shows "
                      "them; history starts there")
                  .arg(f.name,QFileInfo(f.path).fileName()).arg(f.topLevel).arg(doc().rows().size()));
        const auto imported=doc();
        // Format: the canonical text of the same blocks.
        click(panel->formatButton);
        const auto canonicalText=editor.source();
        save(QString("%1-canonical.cmd").arg(f.name.toLower()),canonicalText);
        ProgramImportOptions options;
        const auto reread=importProgramText(canonicalText,options);
        QString difference;
        const bool same=reread.valid && sameProgram(reread.program,imported,&difference);
        log<<f.name<<" format canonical "<<editor.canonical()<<" emit-equal "<<(canonicalText==imported.emitCommandFile().source)
           <<" same "<<same<<" "<<difference<<" cursor "<<editor.historyCursor()<<" ids "<<(ids(doc())==ids(imported))<<'\n';
        check(editor.canonical() && canonicalText==imported.emitCommandFile().source && same &&
              editor.historyCursor()==1 && ids(doc())==ids(imported),
              f.name+": Format replaces the text with the canonical form as one history entry, keeping every block's "
                     "AuthorId; the canonical text reads back as the same program"+(same?QString():" ("+difference+")"));
        QStringList originalLines,canonicalLines;
        const auto originalCodes=runFresh(root.filePath(f.path),&originalLines);
        const auto canonicalCodes=runFresh(evidence(QString("%1-canonical.cmd").arg(f.name.toLower())),&canonicalLines);
        const int identical=compareOutputs(f.name+": original handwritten text || canonical text from its blocks",
                                           originalLines,canonicalLines);
        originalOutputs.insert(f.name,originalLines);
        log<<f.name<<" output lines "<<originalLines.size()<<" / "<<canonicalLines.size()<<" identical "<<identical
           <<" codes "<<originalCodes.join(',')<<" / "<<canonicalCodes.join(',')<<'\n';
        check(originalCodes.isEmpty() && canonicalCodes.isEmpty() && originalLines.size()>=f.minimumLines &&
              originalLines==canonicalLines,
              QString("%1: in separate real engines the handwritten text and the canonical text of its blocks print "
                      "the same %2 output lines in the same order, with no engine error").arg(f.name)
                  .arg(originalLines.size()));
    }

    // V11 bindings survive import.
    {
        QString why;
        panel->openCommandFile(root.filePath("planning/gui/fixtures/authoring/v11-procedures-handwritten.cmd"),&why);
        const Statement *sum=nullptr,*fill=nullptr;
        for(const auto &s: doc().statements) {
            if(s.kind==Statement::Kind::Function) sum=&s;
            if(s.kind==Statement::Kind::Procedure) fill=&s;
        }
        const auto *globalAcc=doc().variableNamed("acc");
        const ProgramVariable *localAcc=nullptr;
        for(const auto &v: doc().variables) if(v.role=="local" && v.name=="acc") localAcc=&v;
        const auto *zero=sum?[&]() -> const Statement * {
            for(const auto &s: sum->body) if(s.kind==Statement::Kind::Assignment && s.expression=="0") return &s;
            return nullptr; }():nullptr;
        const Statement *loopAdd=nullptr;
        if(sum) for(const auto &s: sum->body) if(s.kind==Statement::Kind::For && !s.body.isEmpty()) loopAdd=&s.body.first();
        check(sum && fill && globalAcc && localAcc && zero && zero->variable==localAcc->authorId && loopAdd &&
              loopAdd->variable==localAcc->authorId && loopAdd->expression=="vals[jj]" &&
              doc().resolveAt("acc",fill->body.last().authorId)==globalAcc &&
              fill->parameters.size()==2 && doc().variable(fill->parameters[1])->type=="integer",
              "V11 text imports with the engine's bindings: inside sum_vals 'acc := 0' and 'acc += vals[jj]' bind to "
              "its local acc, fill_vals reads the global acc, and fill_vals's second parameter is an integer");
    }

    // ---- 2. generated text reads back with its identity ---------------------------------
    {
        const auto jsonPath=root.filePath("planning/gui/validation/V11-native/v11-procedures.evprogram.json");
        const auto generated=readFile("planning/gui/validation/V11-native/v11-procedures-generated.cmd");
        QString why;
        const bool loaded=panel->openProgram(jsonPath,&why);
        const auto json=doc().serialize();
        QList<SourceDiagnostic> diagnostics;
        const bool read=editor.importText(generated,"Read generated text",&why,&diagnostics);
        // The archived V11 text predates 21b's init/step AuthorIds on for
        // headers.  Apart from those metadata tokens it is still canonical.
        auto current=QString::fromUtf8(doc().emitCommandFile().source);
        current.replace(QRegularExpression(" init [0-9a-f-]{36} step [0-9a-f-]{36}"),QString());
        check(loaded && read && doc().serialize()==json && editor.source()==generated &&
              fileText(current,generated)==generated,
              "the archived V11 generated text reads as the same document (byte-identical JSON and source); "
              "its only canonical change is 21b's init/step AuthorIds on for headers");
        const auto original=doc();
        const auto fresh=importProgramText(generated,{});
        int restored=0,lines=0;
        QHash<AuthorId,const Statement *> byId;
        for(const auto &row: fresh.program.rows()) byId.insert(row.statement->authorId,row.statement);
        for(const auto &row: original.rows()) {
            const bool ownLine=row.slot!="init" && row.slot!="step";
            lines+=ownLine;
            restored+=ownLine && byId.contains(row.statement->authorId);
        }
        log<<"generated restored "<<restored<<" of "<<lines<<" own-line blocks; fresh restoredIds "<<fresh.restoredIds<<'\n';
        check(fresh.valid && fresh.program.authorId==original.authorId && restored==lines && lines>0 &&
              sameProgram(fresh.program,original),
              QString("without the document, the generated text alone restores the program's AuthorId from its "
                      "@program comment and all %1 blocks that own a line from their @author comments").arg(lines));
    }

    // ---- 3. block edits rewrite only their own bytes ------------------------------------
    const auto v12Path=root.filePath("planning/gui/fixtures/authoring/v12-roundtrip-handwritten.cmd");
    const auto v12Bytes=readFile("planning/gui/fixtures/authoring/v12-roundtrip-handwritten.cmd");
    QString why;
    panel->openCommandFile(v12Path,&why);
    const auto v12Doc=doc();
    auto top=[&](int index) { return doc().statements.value(index).authorId; };
    const QString newline=v12Bytes.contains("\r\n")?"\r\n":"\n";
    auto lines=[&](const QByteArray &b) { return QString::fromUtf8(b).split(newline); };
    QStringList patchNotes;
    {
        // E1: a field of block 1.
        const auto before=editor.source();
        select(top(0));
        panel->expression->setText("3");
        click(panel->updateBlock);
        const auto after=editor.source();
        patchNotes<<"E1 "+editor.lastPatch;
        auto expected=before;
        expected.replace("base := 2        // the starting value","base := 3        // the starting value");
        check(after==expected && editor.lastPatch.startsWith("rewrote only") && text(top(0))=="base := 3",
              "E1: Update selected on block 1 changes one number; every other byte, including the block's own "
              "comment '// the starting value' and its spacing, is kept");
        // E2: rename total_v.
        const auto beforeRename=editor.source();
        int row=-1;
        for(int r=0;r<panel->variables->rowCount();++r) if(panel->variables->item(r,0)->text()=="total_v") row=r;
        panel->variables->setCurrentCell(row,0);
        panel->renameTo->setText("running");
        click(panel->renameVariable);
        auto renamed=beforeRename;
        renamed.replace("total_v","running");
        patchNotes<<"E2 "+editor.lastPatch;
        check(row>=0 && editor.source()==renamed && editor.lastPatch.startsWith("rewrote only"),
              "E2: renaming total_v to running rewrites exactly its seven uses; the surrounding spellings "
              "(val*2, 2*xx, total_v += base) keep their spacing");
        // E3: a new block after the last.
        const auto beforeAdd=editor.source();
        select(top(int(doc().statements.size())-1));
        kind("printf"); panel->format->setText("V12 added %g\\n"); panel->values->setPlainText("running");
        const auto added=add("after");
        patchNotes<<"E3 "+editor.lastPatch;
        check(!added.isEmpty() && editor.source()==beforeAdd+fileText("printf \"V12 added %g\\n\", running\n",beforeAdd),
              "E3: a printf block added after the last block appends exactly its one line");
        // E4: move g 2 above the foreach.
        const auto beforeMove=editor.source();
        const auto gId=top(int(doc().statements.size())-3);
        select(gId);
        click(panel->moveUp);
        auto moved=lines(beforeMove);
        const int gLine=int(moved.indexOf("g 2"));
        if(gLine>0) moved.swapItemsAt(gLine,gLine-1);
        patchNotes<<"E4 "+editor.lastPatch;
        check(gLine>0 && editor.source()==moved.join(newline).toUtf8() && doc().label(gId)=="17",
              "E4: Move up swaps the 'g 2' line with the foreach line above it; nothing else moves");
        // E5: delete the foreach.
        const auto beforeDelete=editor.source();
        select(top(17));
        const auto foreachText=text(top(17));
        click(panel->deleteBlock);
        auto deleted=lines(beforeDelete);
        deleted.removeAll("foreach vertex vv where vv.id <= 2 do printf \"V12 v %d %.6f\\n\", vv.id, vv.x");
        patchNotes<<"E5 "+editor.lastPatch;
        check(foreachText.startsWith("foreach vertex vv") && editor.source()==deleted.join(newline).toUtf8(),
              "E5: Delete block removes the foreach's line only");
        // E6: a block added inside the for loop's one-line braces.
        const auto beforeInner=editor.source();
        const AuthorId forId=top(15);
        select(forId);
        kind("printf"); panel->format->setText("V12 inner %g\\n"); panel->values->setPlainText("ii");
        const auto inner=add("body");
        patchNotes<<"E6 "+editor.lastPatch;
        auto innerExpected=beforeInner;
        innerExpected.replace("{ bump; show_it(ii) }",fileText("{ bump; show_it(ii);\nprintf \"V12 inner %g\\n\", ii; }",beforeInner));
        check(!inner.isEmpty() && doc().label(inner)=="16.3" && editor.source()==innerExpected,
              "E6: a block added inside the for loop's braces is written after its last inner command, which "
              "gains the ';' it now needs; the rest of the line and file is kept");
        // E7: a field of a block inside a procedure body.
        const auto beforeFormat=editor.source();
        const auto secondShow=top(6);
        const auto bodyPrintf=doc().find(secondShow)->body.value(0).authorId;
        select(bodyPrintf);
        panel->format->setText("V12 second body %g\\n");
        click(panel->updateBlock);
        auto formatExpected=beforeFormat;
        formatExpected.replace("printf \"V12 second %g\\n\", val*2;","printf \"V12 second body %g\\n\", val*2;");
        patchNotes<<"E7 "+editor.lastPatch;
        check(editor.source()==formatExpected && doc().label(bodyPrintf)=="7.1",
              "E7: editing the format of block 7.1 inside the redefinition's braces changes only the text between "
              "its quotes");
        save("v12-edited.cmd",editor.source());
        for(const auto &n: patchNotes) log<<"patch "<<n<<'\n';
        check(errors().isEmpty(),"the edited program has no errors");
        // The edited program in the active engine and its canonical form in another.
        const auto edited=editor.source();
        const auto canonicalEdited=doc().emitCommandFile().source;
        save("v12-edited-canonical.cmd",canonicalEdited);
        check(active.stateGeneration==activeGeneration && active.stateRevision==activeRevision,
              "authoring and text import left the active simulation untouched");
        const auto runStart=active.stdoutBytes.size();
        click(panel->run);
        check(wait([&] { return active.busy() || (active.stdoutBytes.size()>runStart && active.ready); },10000) &&
              wait([&] { return active.ready && !active.busy(); },180000) && shell.lastDispatched.startsWith("read \""),
              "Run sends the kept text through the registry's read action and the simulation finishes it");
        QTest::qWait(300);
        QFile runFile(panel->runPath);
        const bool ranText=runFile.open(QIODevice::ReadOnly) && runFile.readAll()==edited;
        const auto guiLines=programOutput(active.stdoutBytes.mid(runStart));
        save("gui-run-stdout.txt",active.stdoutBytes.mid(runStart));
        bool runErrors=false;
        for(const auto &m: panel->mapped) runErrors|=m.origin=="run";
        QStringList canonicalLines;
        const auto canonicalCodes=runFresh(evidence("v12-edited-canonical.cmd"),&canonicalLines);
        const int identical=compareOutputs("edited V12 text in the active engine || its canonical form in a separate "
                                           "engine",guiLines,canonicalLines);
        log<<"edited run lines "<<guiLines.size()<<" identical "<<identical<<" codes "<<canonicalCodes.join(',')<<'\n';
        check(ranText && !runErrors && canonicalCodes.isEmpty() && guiLines.size()>=18 && guiLines==canonicalLines &&
              guiLines.contains("V12 bump 3") && guiLines.contains("V12 second body 18") &&
              guiLines.contains("V12 inner 2") && guiLines.filter("V12 v ").isEmpty(),
              QString("the edited text Run in the active engine and its canonical form in a separate engine print the "
                      "same %1 lines; they show each edit: base 3, the new format, the inner printf, no foreach")
                  .arg(guiLines.size()));
        // Undo every edit: the exact original text and document.
        for(int i=0;i<7;++i) click(panel->undo);
        check(editor.source()==v12Bytes && doc().serialize()==v12Doc.serialize() && editor.historyCursor()==0,
              "Program Undo of the seven edits restores the original bytes and the same document with the same "
              "AuthorIds");
    }

    // ---- 4. typed text edits are applied to the blocks ----------------------------------
    {
        const auto before=doc();
        const auto cursor=editor.historyCursor();
        typeReplace("bump 3\n","bump 4\n");
        check(panel->textPending() && panel->typedValid && !panel->run->isEnabled() && !panel->formBox->isEnabled() &&
              panel->applyTextButton->isEnabled() && panel->textState->text().contains("Apply"),
              "typing in the pane marks the text edited and valid; Run, Check and the block form wait for Apply");
        const auto status=apply();
        const auto *call=doc().find(before.statements.value(3).authorId);
        QStringList unchanged=ids(before);
        check(status.startsWith("Applied") && editor.historyCursor()==cursor+1 && call && call->condition=="4" &&
              ids(doc())==unchanged && !panel->textPending() && editor.source().contains(fileText("bump 4\n",v12Bytes)),
              "Apply reads the typed text as one history entry; the edited call keeps its AuthorId with repeat "
              "count 4 and every other block keeps its AuthorId");
        typeReplace("total_v := 0\n","total_v := 0\nprintf \"V12 typed %g\\n\", base\n");
        apply();
        const auto after=ids(doc());
        QStringList expected=unchanged;
        expected.insert(2,doc().statements.value(2).authorId);
        check(doc().statements.size()==20 && doc().statements[2].kind==Statement::Kind::Printf && after==expected &&
              !unchanged.contains(doc().statements[2].authorId),
              "a typed new line becomes a new block 3 with a new AuthorId; all 19 existing top-level blocks and "
              "their inner blocks keep theirs");
        click(panel->undo); click(panel->undo);
        check(editor.source()==v12Bytes && ids(doc())==unchanged,
              "Program Undo restores the text and the blocks before the typed edits");
    }

    // ---- 5. invalid text is never lost -------------------------------------------------------
    struct Broken { QString name,from,to,cited; bool engine=true; };
    const QList<Broken> broken={
        {"an unclosed procedure body","   printf \"V12 second %g\\n\", val*2;\n}\n","   printf \"V12 second %g\\n\", val*2;\n","2333"},
        {"a string never closed","printf \"V12 energy %.10f\\n\", total_energy\n",
         "printf \"V12 energy %.10f\\n\", total_energy\nprintf \"V12 unfinished\n","",false},
        {"an if without then","if total_v > 5 then printf","if total_v > 5 printf",""},
        {"else on a new line at the top level","total_v else printf","total_v\nelse printf","2335"},
        {"a missing ';' inside braces","{ total_v += base; printf","{ total_v += base\n printf","2333"},
        {"a for loop body on the next line","ii += 1 ) { bump","ii += 1 )\n{ bump","3988"}};
    {
        // The V01 invalid fixture: an unclosed procedure body.
        const auto invalid=importProgramText(readFile("planning/gui/fixtures/authoring/invalid.cmd"),{});
        log<<"V01 invalid.cmd: "<<invalid.diagnostics.value(0).message<<" line "<<invalid.diagnostics.value(0).line<<'\n';
        check(!invalid.valid && invalid.program.statements.isEmpty() && !invalid.diagnostics.isEmpty() &&
              invalid.diagnostics.value(0).severity==Diagnostic::Error,
              "the V01 invalid.cmd fixture (an unclosed procedure body) is invalid text with a located diagnostic "
              "and produces no document");
    }
    const auto lastValid=doc().serialize();
    const auto lastCursor=editor.historyCursor();
    int typedIndex=0;
    for(const auto &b: broken) {
        ++typedIndex;
        typeReplace(b.from,b.to);
        const auto typed=panel->sourceView->toPlainText();
        const auto status=apply();
        QStringList problems;
        for(int i=0;i<panel->problems->count();++i)
            if(panel->problems->item(i)->text().startsWith("Text line")) problems<<panel->problems->item(i)->text();
        const auto path=evidence(QString("v12-invalid-%1.cmd").arg(typedIndex));
        const bool saved=panel->exportCommandFile(path,&why);
        QFile file(path);
        const bool exact=file.open(QIODevice::ReadOnly) && file.readAll()==fileText(typed,v12Bytes);
        log<<"invalid "<<b.name<<": "<<problems.value(0)<<" | "<<panel->textState->text()<<'\n';
        check(!status.startsWith("Applied") && status.contains("not valid") && panel->sourceView->toPlainText()==typed &&
              doc().serialize()==lastValid && editor.historyCursor()==lastCursor && !panel->typedValid &&
              !problems.isEmpty() && (b.cited.isEmpty() || problems.join(' ').contains(b.cited.section('|',0,0))) &&
              !panel->run->isEnabled() && !panel->check->isEnabled() && !panel->formBox->isEnabled() &&
              !panel->undo->isEnabled() && panel->textState->text().contains("last valid program") && saved && exact,
              "invalid text ("+b.name+") is refused by Apply and kept exactly as typed; its problem is listed"+
                  (b.cited.isEmpty()?QString():" citing "+b.cited)+"; the blocks keep the last valid program read-only, "
                  "Run, Check and Undo wait, and Export .cmd saves the typed bytes exactly");
        if(b.engine) {
            QStringList lines;
            const auto codes=runFresh(path,&lines);
            log<<"engine "<<b.name<<": "<<codes.join(',')<<'\n';
            bool cited=b.cited.isEmpty();
            for(const auto &alternative: b.cited.split('|',Qt::SkipEmptyParts)) cited|=codes.contains(alternative);
            check(!codes.isEmpty() && cited,
                  "a fresh real engine rejects the same text ("+b.name+"): error "+codes.join(','));
        } else {
            log<<"engine "<<b.name<<": not sent; measured in engine-rules.txt (string-open-at-end): the engine "
                 "reads the following input into the string and waits for more\n";
        }
        click(panel->discardTextButton);
        check(!panel->textPending() && editor.source()==v12Bytes && panel->run->isEnabled() &&
              panel->formBox->isEnabled(),"Discard text edits restores the program's text and the block controls");
    }
    // A correction typed on top of invalid text is accepted.
    typeReplace("   printf \"V12 second %g\\n\", val*2;\n}\n","   printf \"V12 second %g\\n\", val*2;\n");
    const bool invalidAgain=!panel->typedValid;
    typeReplace("   printf \"V12 second %g\\n\", val*2;\n","   printf \"V12 second %g\\n\", val*2;\n}\n");
    check(invalidAgain && panel->typedValid && !panel->textPending(),
          "typing the missing brace back makes the text valid again (and identical to the program's text)");
    if(auto *scroll=qobject_cast<QScrollArea *>(shell.programDock->widget())) scroll->ensureWidgetVisible(panel->sourceView);
    typeReplace("if total_v > 5 then printf","if total_v > 5 printf");
    QTest::qWait(150);
    shell.programDock->grab().save(evidence("v12-invalid-text.png"));
    click(panel->discardTextButton);

    // ---- 6. redefinitions and commands with dock gestures ----------------------------------
    {
        click(panel->newProgram);
        auto clearParameters=[&] {
            for(int guard=0;panel->parameterList->count()>0 && guard<20;++guard) {
                panel->parameterList->setCurrentRow(0);
                click(panel->removeParameter);
            }
        };
        auto printf_=[&](const QString &format,const QString &values) {
            kind("printf"); panel->format->setText(format); panel->values->setPlainText(values);
        };
        kind("procedure"); panel->callableName->setText("pr"); clearParameters();
        combo(panel->parameterType,"real"); panel->parameterName->setText("aa"); click(panel->addParameter);
        const auto first=add("after");
        printf_("V12 pr1 %g\\n","aa");
        add("body");
        select(first);
        kind("call"); panel->refresh(); combo(panel->callTarget,doc().find(first)->variable);
        panel->callArguments->setPlainText("1");
        add("after");
        kind("procedure"); panel->callableName->setText("pr"); clearParameters();
        combo(panel->parameterType,"real"); panel->parameterName->setText("aa"); click(panel->addParameter);
        const auto second=add("after");
        printf_("V12 pr2 %g\\n","aa * 10");
        add("body");
        select(second);
        kind("call"); panel->refresh(); combo(panel->callTarget,doc().find(first)->variable);
        panel->callArguments->setPlainText("2");
        add("after");
        kind("command"); panel->callableName->setText("cm");
        const auto command=add("after");
        printf_("V12 cm\\n",QString());
        add("body");
        select(command);
        kind("call"); panel->refresh(); combo(panel->callTarget,doc().find(command)->variable);
        panel->callArguments->setPlainText(QString());
        panel->condition->setText("2");
        const auto commandCall=add("after");
        kind("command"); panel->callableName->setText("y");
        const auto letter=add("after");
        printf_("V12 letter\\n",QString());
        add("body");
        select(letter);
        kind("call"); panel->refresh(); combo(panel->callTarget,doc().find(letter)->variable);
        panel->condition->setText(QString());
        add("after");
        const auto emitted=QString::fromUtf8(editor.source());
        int procedures=0;
        for(const auto &v: doc().variables) procedures+=v.role=="procedure" && v.name=="pr";
        log<<"redefinition errors "<<errors().join(" | ")<<'\n';
        check(!first.isEmpty() && !second.isEmpty() && doc().find(second)->variable==doc().find(first)->variable &&
              procedures==1 && emitted.count("procedure pr ( real aa ) {")==2 && emitted.contains("cm := {") &&
              emitted.contains("y :::= {") && text(commandCall)=="cm 2" && errors().isEmpty() &&
              doc().definitionsOf(doc().find(first)->variable).size()==2,
              "a second procedure named pr made with the dock binds the same entity (one variable row, two "
              "definitions); command cm := { ... }, its call 'cm 2' with a repeat count, and the letter "
              "redefinition y :::= { ... } and its call are blocks; no errors");
        const auto runStart=active.stdoutBytes.size();
        click(panel->run);
        wait([&] { return active.busy() || active.stdoutBytes.size()>runStart; },10000);
        wait([&] { return active.ready && !active.busy(); },60000);
        QTest::qWait(300);
        const auto out=programOutput(active.stdoutBytes.mid(runStart));
        save("redefinition-run-stdout.txt",active.stdoutBytes.mid(runStart));
        save("redefinition-generated.cmd",editor.source());
        const QStringList expected={"V12 pr1 1","V12 pr2 20","V12 cm","V12 cm","V12 letter"};
        log<<"redefinition output "<<out.join(" | ")<<'\n';
        check(out==expected,"Run in the active engine: the first body runs before the redefinition and the second "
                            "after it (V12 pr1 1, V12 pr2 20), 'cm 2' runs the command twice and y runs the letter's "
                            "new definition");
        const auto cursor=editor.historyCursor();
        const auto valid=doc().serialize();
        kind("function"); panel->callableName->setText("pr"); combo(panel->dataType,"real"); clearParameters();
        place("after");
        click(panel->addBlock);
        const auto refusal=panel->status->text();
        check(refusal.contains("3704") && editor.historyCursor()==cursor && doc().serialize()==valid,
              "a function named like the procedure pr is refused with the engine's reason (3704) and records nothing");
        // Measured through text: the kind conflict and an arity change.
        QStringList lines;
        const QByteArray kindText="procedure pk ( real aa ) {\n  print aa;\n}\nfunction real pk ( real xx ) {\n"
                                  "  return xx;\n}\n";
        save("v12-redefine-kind.cmd",kindText);
        const auto kindImport=importProgramText(kindText,{});
        QString kindMessage;
        for(const auto &d: kindImport.program.validate()) if(d.code=="redefinition_kind") kindMessage=d.message;
        const auto kindCodes=runFresh(evidence("v12-redefine-kind.cmd"),&lines);
        const QByteArray arityText="procedure pa ( real aa ) {\n  print aa;\n}\nprocedure pa ( real aa, real bb ) {\n"
                                   "  print aa + bb;\n}\npa(4)\n";
        save("v12-redefine-arity.cmd",arityText);
        const auto arityImport=importProgramText(arityText,{});
        QString arityWarning,arityError;
        for(const auto &d: arityImport.program.validate()) {
            if(d.code=="redefinition_signature") arityWarning=d.message;
            if(d.code=="call_arity") arityError=d.message;
        }
        const auto arityCodes=runFresh(evidence("v12-redefine-arity.cmd"),&lines);
        log<<"redefine kind: "<<kindMessage<<" engine "<<kindCodes.join(',')<<'\n'
           <<"redefine arity: "<<arityWarning<<" / "<<arityError<<" engine "<<arityCodes.join(',')<<'\n';
        check(kindMessage.contains("3704") && kindCodes.contains("3704") && arityWarning.contains("2623") &&
              arityError.contains("2623") && arityCodes.contains("2623"),
              "imported redefinitions are checked as the engine reads them: a function redefining a procedure "
              "cites 3704 and a call with the earlier argument count after a redefinition cites 2623; fresh "
              "real engines give 3704 and 2623");
    }

    // ---- 7. built-in syntax without a visual editor is kept as written ----------------------
    {
        QFile auditFile(QDir(directory).filePath("opaque-audit.txt"));
        auditFile.open(QIODevice::WriteOnly|QIODevice::Text);
        QTextStream audit(&auditFile);
        audit<<"# text | coverage row | continuation card | coverage.csv implementation_status\n";
        QHash<QString,QString> status;
        for(const auto &line: QString::fromUtf8(readFile("gui/authoring/coverage.csv")).split('\n')) {
            const auto cells=line.split(',');
            if(cells.size()>8) status.insert(cells[0],cells[8]);
        }
        auto outstanding=[&](const QString &coverage) {
            return status.contains(coverage) && !status.value(coverage).startsWith("implemented") &&
                   QFileInfo::exists(root.filePath("planning/gui/sessions/"+continuationCard(coverage)+".md"));
        };
        const auto opaquePath=root.filePath("planning/gui/fixtures/authoring/v12-opaque-handwritten.cmd");
        const auto opaqueBytes=readFile("planning/gui/fixtures/authoring/v12-opaque-handwritten.cmd");
        panel->openCommandFile(opaquePath,&why);
        QStringList kept;
        bool allOutstanding=true;
        bool permanent=false,scalar=false,localList=false,prototype=false;
        for(const auto &row: doc().rows()) {
            const auto &s=*row.statement;
            permanent|=s.kind==Statement::Kind::Assignment && s.assignOperator=="::=";
            scalar|=s.kind==Statement::Kind::DefineArray && s.values.isEmpty();
            localList|=s.kind==Statement::Kind::Local && s.parameters.size()==1;
            prototype|=s.kind==Statement::Kind::Procedure && s.prototype;
            if(s.kind!=Statement::Kind::Opaque) continue;
            kept<<s.text+" -> "+s.coverage;
            audit<<s.text<<" | "<<s.coverage<<" | "<<continuationCard(s.coverage)<<" | "<<status.value(s.coverage)<<'\n';
            allOutstanding&=outstanding(s.coverage);
        }
        log<<"opaque kept: "<<kept.join(" ; ")<<'\n';
        // 21z: errprintf is a typed printf variant; 21aa: exec is a typed block.
        bool errprintf=false,exec=false;
        for(const auto &row: doc().rows()) {
            errprintf|=row.statement->kind==Statement::Kind::Printf && row.statement->verb=="errprintf";
            exec|=row.statement->kind==Statement::Kind::Exec;
        }
        check(kept.isEmpty() && permanent && scalar && localList && prototype && errprintf && exec &&
              doc().statements.size()==10 && editor.source()==opaqueBytes,
              "the fixture keeps no text: exec (21aa), its prototype, permanent assignment, scalar define, local list "
              "and errprintf (21z) are typed blocks");
        check(allOutstanding,"every kept command's coverage row is still outstanding in coverage.csv and its "
                             "continuation card exists");
        // Static forms, not run (they would write files or stop the program).
        const QByteArray statics="parallel_exec \"print this_task\";\ndump \"out.dmp\"\nprint 3 >> \"out.txt\"\n"
                                 "abort\nhistogram(edge, length)\nshow facet where id < 3\n"
                                 "foreach facetedge fe do list fe\nx :::= { print 1 }\n";
        const auto staticImport=importProgramText(statics,{});
        QStringList staticKept;
        bool staticOutstanding=true;
        for(const auto &row: staticImport.program.rows())
            if(row.statement->kind==Statement::Kind::Opaque) {
                staticKept<<row.statement->coverage;
                audit<<row.statement->text<<" | "<<row.statement->coverage<<" | "
                     <<continuationCard(row.statement->coverage)<<" | "<<status.value(row.statement->coverage)<<'\n';
                staticOutstanding&=outstanding(row.statement->coverage);
            }
        audit.flush();
        log<<"static opaque: "<<staticKept.join(", ")<<'\n';
        const QByteArray v01=readFile("planning/gui/fixtures/authoring/opaque.cmd");
        const auto v01Import=importProgramText(v01,{});
        // V13a: the histogram's expression has the generated element in scope, so
        // `histogram(edge, length)` is now an analysis.histogram action block.
        bool histogramBlock=false;
        for(const auto &st: staticImport.program.statements)
            histogramBlock|=st.kind==Statement::Kind::Action && st.actionId=="analysis.histogram";
        log<<"histogram imports as an action block: "<<(histogramBlock?"yes":"no")<<'\n';
        check(histogramBlock,"a histogram over edges of length imports as the registry's histogram block (V13a)");
        // 21v: the facetedge generator is a foreach block; 21w: so is `list
        // fe` of the bare element name inside it, and show (the graphics
        // prompt) is kept on program.action_blocks.
        bool facetedgeBlock=false;
        for(const auto &st: staticImport.program.statements)
            facetedgeBlock|=st.kind==Statement::Kind::Foreach && st.selector.element=="facetedge" &&
                            st.body.size()==1 && st.body.first().kind==Statement::Kind::ElementVerb;
        // 21z: a redirected print and abort are typed blocks.
        bool redirected=false,aborts=false;
        for(const auto &st: staticImport.program.statements) {
            redirected|=st.kind==Statement::Kind::Print && st.redirect==">>";
            aborts|=st.kind==Statement::Kind::Abort;
        }
        // 21aa: dump is a file block and show (the graphics prompt) the
        // element operation the validator refuses with its measured effect.
        bool dump=false,show=false,parallel=false;
        for(const auto &st: staticImport.program.statements) {
            dump|=st.kind==Statement::Kind::File && st.verb=="dump";
            show|=st.kind==Statement::Kind::ElementVerb && st.verb=="show";
            parallel|=st.kind==Statement::Kind::Exec && st.verb=="parallel_exec";
        }
        bool showRefused=false;
        for(const auto &d: staticImport.program.validate())
            showRefused|=d.severity==Diagnostic::Error && d.message.contains("graphics command prompt");
        check(staticImport.valid && staticKept.isEmpty() && staticOutstanding &&
              facetedgeBlock && redirected && aborts && dump && show && showRefused && parallel &&
              staticImport.program.statements.size()==8 && v01Import.valid && opaqueCount(v01Import.program)==0 &&
              v01Import.program.statements.value(0).kind==Statement::Kind::Exec &&
              v01Import.program.statements.value(0).verb=="parallel_exec",
              "static forms: parallel_exec (also the V01 opaque.cmd fixture) is typed; a letter redefinition, "
              "the facetedge foreach (21v), the list of its bare element "
              "name (21w), the redirected print and abort (21z), dump and show, refused with its measured effect "
              "(21aa), are blocks");

        // 21ac: both commands execute on task 0 of this non-MPI engine.
        const QByteArray parallelHand="parallel_exec \"print 21010\"\n"
                                      "task_exec 0, \"print 21011\"\n";
        const auto parallelImport=importProgramText(parallelHand);
        const auto parallelGenerated=parallelImport.program.emitCommandFile().source;
        const auto parallelReload=importProgramText(parallelGenerated);
        check(parallelImport.valid && parallelImport.program.statements.size()==2 &&
              parallelImport.program.statements[0].kind==Statement::Kind::Exec &&
              parallelImport.program.statements[0].verb=="parallel_exec" &&
              parallelImport.program.statements[1].kind==Statement::Kind::Exec &&
              parallelImport.program.statements[1].verb=="task_exec" &&
              parallelImport.program.statements[1].condition=="0" &&
              parallelReload.valid && opaqueCount(parallelReload.program)==0 &&
              sameProgram(parallelReload.program,parallelImport.program),
              "parallel_exec and task_exec import, emit and reload as typed task commands");
        save("v12-parallel-hand.cmd",parallelHand);
        save("v12-parallel-generated.cmd",parallelGenerated);
        QStringList parallelHandOut,parallelGeneratedOut;
        const auto parallelHandCodes=runFresh(evidence("v12-parallel-hand.cmd"),&parallelHandOut);
        const auto parallelGeneratedCodes=runFresh(evidence("v12-parallel-generated.cmd"),&parallelGeneratedOut);
        log<<"parallel handwritten: "<<parallelHandOut.join(" | ")<<" codes "<<parallelHandCodes.join(',')<<'\n'
           <<"parallel generated: "<<parallelGeneratedOut.join(" | ")<<" codes "<<parallelGeneratedCodes.join(',')<<'\n';
        check(parallelHandCodes.isEmpty() && parallelGeneratedCodes.isEmpty() &&
              parallelHandOut==parallelGeneratedOut && parallelHandOut.size()==2 &&
              parallelHandOut[0].trimmed()=="21010" && parallelHandOut[1].trimmed()=="21011",
              "handwritten and generated parallel commands print the same values in separate real engines");
        const int formerKind=panel->blockKind->currentIndex();
        panel->blockKind->setCurrentIndex(panel->blockKind->findData("task_exec"));
        panel->condition->setText("0");
        panel->fileArgument->setText("print 21012");
        panel->fileArgumentKind->setCurrentIndex(panel->fileArgumentKind->findData("text"));
        const auto dockTask=panel->formStatement(&why);
        const bool dockTaskOk=dockTask && dockTask->kind==Statement::Kind::Exec &&
                              dockTask->verb=="task_exec" && dockTask->condition=="0" &&
                              panel->fileManualUrl().contains("commands.htm#task_exec");
        panel->blockKind->setCurrentIndex(formerKind);
        check(dockTaskOk,"Program dock fields create a task_exec block and open its local manual section");

        // Blocks around kept text: an edit keeps the kept bytes.
        const Statement *report=&doc().statements.last();
        select(report->authorId);
        panel->format->setText("V12 opaque end %g %g\\n");
        click(panel->updateBlock);
        auto expectedEdit=opaqueBytes;
        expectedEdit.replace("V12 opaque done","V12 opaque end");
        check(editor.source()==expectedEdit,"editing the printf block beside the kept commands leaves every kept "
                                           "byte in place");
        click(panel->undo);
        click(panel->formatButton);
        save("v12-opaque-canonical.cmd",editor.source());
        QStringList original,canonicalLines;
        const auto codes=runFresh(opaquePath,&original);
        const auto canonicalCodes=runFresh(evidence("v12-opaque-canonical.cmd"),&canonicalLines);
        compareOutputs("opaque fixture || its canonical text",original,canonicalLines);
        check(codes.isEmpty() && canonicalCodes.isEmpty() && original.size()>=3 && original==canonicalLines &&
              original.contains("V12 exec 7") && original.contains("V12 proto 4"),
              "the kept commands run unchanged: the opaque fixture and its canonical text print the same lines in "
              "separate real engines (V12 exec 7, V12 proto 4, ...)");
    }

    // ---- 8. fe/cube.fe's read section -------------------------------------------------------------
    {
        const bool imported=panel->importReadSection(&why);
        const auto datafile=readFile("fe/cube.fe");
        const auto start=readSectionStart(datafile);
        QStringList names;
        for(const auto &s: doc().statements)
            if(s.kind==Statement::Kind::Command) names<<doc().variable(s.variable)->name;
        int actions=0,opaque=0;
        for(const auto &row: doc().rows()) {
            actions+=row.statement->kind==Statement::Kind::Action;
            opaque+=row.statement->kind==Statement::Kind::Opaque;
        }
        log<<"read section: blocks "<<doc().rows().size()<<" actions "<<actions<<" opaque "<<opaque<<" why "<<why<<'\n';
        check(imported && start>0 && editor.source()==datafile.mid(start) && names==QStringList({"gogo","gogo2"}) &&
              actions>=20 && opaque==0 && errors().isEmpty(),
              QString("Import read section reads fe/cube.fe's read section, comments kept, as the command blocks gogo "
                      "and gogo2 whose bodies hold %1 registry operation blocks (g 5, r, hessian, lagrange 2, ...) "
                      "and ordinary blocks; nothing is kept as opaque text").arg(actions));
        click(panel->check);
        check(wait([&] { return panel->checkFinished; },180000) && panel->checkAccepted,
              "Check runs fe/cube.fe with the imported read section appended in a disposable engine and it is "
              "accepted");
    }

    // ---- 9. a runtime error in imported text maps to its inner block ---------------------------------
    {
        click(panel->newProgram);
        typeAll("// V12: an error inside a procedure body\ndefine errarr real[2]\nprocedure put_one(integer ii)\n{\n"
                "   print ii;\n   errarr[ii] := 1;     // index 3 is out of bounds\n}\nput_one(3)\nprint 77\n");
        apply();
        const auto inner=doc().statements.value(1).body.value(1).authorId;
        save("v12-procedure-error.cmd",editor.source());
        const auto errorStart=active.stdoutBytes.size();
        click(panel->run);
        wait([&] { return active.busy() || active.stdoutBytes.size()>errorStart; },10000);
        wait([&] { return active.ready && !active.busy(); },60000);
        QTest::qWait(300);
        bool mappedRun=false;
        for(const auto &m: panel->mapped) {
            log<<"mapped "<<m.origin<<" code "<<m.code<<" line "<<m.line<<" -> block "<<m.location.label
               <<(m.location.exact?" exact":" approximate")<<": "<<m.location.explanation<<'\n';
            mappedRun|=m.origin=="run" && m.code=="2046" && m.location.statement==inner && m.location.exact;
        }
        check(!inner.isEmpty() && doc().label(inner)=="2.2" && mappedRun && panel->selectedBlock()==inner,
              "a run error in handwritten, applied text (errarr[ii] := 1 inside put_one, raised by put_one(3)) maps "
              "through the kept text's line map to block 2.2, which is selected");
    }

    // ---- 10. evidence -------------------------------------------------------------------------
    {
        const auto result=importProgramText(v12Bytes,{});
        QFile map(QDir(directory).filePath("sourcemap.txt"));
        if(map.open(QIODevice::WriteOnly|QIODevice::Text)) {
            QTextStream out(&map);
            out<<"# v12-roundtrip-handwritten.cmd imported: line spans\n";
            for(const auto &span: result.emission.spans)
                out<<"line "<<span.line<<" "<<span.role<<" block "<<result.program.label(span.authorId)<<'\n';
            out<<"\n# fields\n";
            for(const auto &span: result.emission.fields)
                out<<"line "<<span.line<<" bytes "<<span.byteBegin<<"-"<<span.byteEnd<<" block "
                   <<result.program.label(span.authorId)<<" "<<span.role<<" = "
                   <<QString::fromUtf8(v12Bytes.mid(span.byteBegin,span.byteEnd-span.byteBegin))<<'\n';
        }
        // JSON persistence of the new kinds.
        panel->openCommandFile(v12Path,&why);
        const auto json=doc().serialize();
        save("v12-roundtrip.evprogram.json",json);
        QString problem;
        const bool reopened=panel->openProgram(evidence("v12-roundtrip.evprogram.json"),&problem);
        check(reopened && doc().serialize()==json && json.contains("\"kind\": \"command\"") &&
              json.contains("\"spelling\": \"letter\"") && json.contains("\"repeat\": \"3\""),
              "the imported program persists as JSON (command blocks, the letter spelling of g 2, the repeat count "
              "of bump 3; format_version 1 with optional fields) and reopens byte-identical");
        panel->openCommandFile(v12Path,&why);
        shell.programDock->raise();
        if(auto *scroll=qobject_cast<QScrollArea *>(shell.programDock->widget())) scroll->ensureWidgetVisible(panel->blocks);
        QTest::qWait(150);
        check(shell.programDock->grab().save(evidence("v12-program-dock.png")),"screenshot saved");
    }
    shell.setAuthorMode(false);
    log<<"checks "<<count<<'\n'<<"RESULT "<<(passed?"PASS":"FAIL")<<'\n';
    return passed?0:1;
}
