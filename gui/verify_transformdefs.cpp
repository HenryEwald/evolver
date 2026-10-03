// 21ac3: transform command definitions (roundtrip.opaque, transform family).
// Checks that the eight definitions without braces of the 21ac source-only
// audit (fe/phelanc.fe's `dodecs:= show facet ff where ...`, `bunch :=
// transform_expr "abc"`, `few := transforms off`, ...) import as typed command
// definitions that keep their names and spelling and the read section's bytes;
// that a dock edit and the canonical emission preserve the other bytes; that
// the measured engine rules are refused or explained; that Program dock
// widgets build each form with its measured effect and local manual section;
// and that handwritten and generated definitions give the same transform and
// display state in separate real engines and the CLI.
#include "authoring/programsource.h"
#include "actions.h"
#include "engine.h"
#include "programs.h"
#include "shell.h"

#include <QComboBox>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QProcess>
#include <QPushButton>
#include <QRegularExpression>
#include <QTableWidget>
#include <QTextStream>
#include <QUrl>
#include <QtTest/QTest>
#include <functional>

using namespace Authoring;

namespace {

void walkAll(const QVector<Statement> &list,const std::function<void(const Statement &)> &visit)
{
    for(const auto &s: list) {
        visit(s);
        walkAll(s.init,visit); walkAll(s.step,visit); walkAll(s.body,visit); walkAll(s.elseBody,visit);
    }
}

// name -> one-line source of every definition without braces.
QMap<QString,QString> bareDefinitions(const ProgramDocument &program)
{
    QMap<QString,QString> out;
    walkAll(program.statements,[&](const Statement &s) {
        if(!s.bareCommand()) return;
        const auto *v=program.variable(s.variable);
        QString error;
        out.insert(v?v->name:QString(),program.statementSource(s,&error));
    });
    return out;
}

int opaqueCount(const ProgramDocument &program)
{
    int n=0;
    walkAll(program.statements,[&](const Statement &s) { n+=s.kind==Statement::Kind::Opaque; });
    return n;
}

// The marked report lines and every engine error or warning, in order.
QStringList marked(const QByteArray &bytes)
{
    QStringList out;
    static const QRegularExpression report("((?<![\"\\w])21ac3 [a-z]+(?: [-\\w.]+)*(?=[ \\t]*\\r?$)|"
                                           "(ERROR|WARNING) \\d+)",QRegularExpression::MultilineOption);
    auto it=report.globalMatch(QString::fromUtf8(bytes));
    while(it.hasNext()) out<<it.next().captured(1).trimmed();
    return out;
}

// The display predicates and the fixture's definitions a dump wrote.
QStringList dumpState(const QString &path)
{
    QFile file(path);
    if(!file.open(QIODevice::ReadOnly|QIODevice::Text)) return {"no dump"};
    QStringList out;
    static const QRegularExpression definition("^(view_|gen_|hide_|show_copies)");
    for(const auto &line: QString::fromUtf8(file.readAll()).split('\n')) {
        const auto l=line.trimmed();
        if(l.startsWith("show_expr") || l.startsWith("show ") || definition.match(l).hasMatch()) out<<l;
    }
    return out;
}

QByteArray fixture(const QString &directory)
{
    const auto dir=QDir(directory).absolutePath().replace('\\','/');
    return ("// 21ac3: definitions without braces on fe/phelanc.fe (autodisplay keeps show from prompting)\n"
            "autodisplay\n"
            "view_dodecs := show facet ff where max(ff.body,id==1 or id==2)\n"
            "view_all := show facet\n"
            "gen_bunch := transform_expr \"abc\"\n"
            "gen_lots := transform_expr \"abcdef\"\n"
            "hide_copies := transforms off\n"
            "show_copies := transforms on\n"
            "printf \"21ac3 start %d %d\\n\", transforms, transform_count\n"
            "gen_bunch\n"
            "printf \"21ac3 bunch %d %d\\n\", transforms, transform_count\n"
            "gen_lots\n"
            "printf \"21ac3 lots %d %d\\n\", transforms, transform_count\n"
            "hide_copies\n"
            "printf \"21ac3 hidden %d %d\\n\", transforms, transform_count\n"
            "show_copies\n"
            "printf \"21ac3 shown %d %d\\n\", transforms, transform_count\n"
            "view_dodecs\n"
            "dump \""+dir+"/state-dodecs.dmp\"\n"
            "view_all\n"
            "dump \""+dir+"/state-all.dmp\"\n"
            "printf \"21ac3 done\\n\"\n").toUtf8();
}

} // namespace

int verifyTransformDefinitions(Shell &shell,Engine &active,const QString &engineExecutable,const QString &directory)
{
    QDir().mkpath(directory);
    QFile checks(QDir(directory).filePath("checks.txt"));
    if(!checks.open(QIODevice::WriteOnly|QIODevice::Text)) return 2;
    QTextStream log(&checks);
    bool passed=true; int count=0;
    auto check=[&](bool ok,const QString &name) {
        ++count; log<<(ok?"PASS ":"FAIL ")<<name<<'\n'; log.flush(); passed&=ok;
    };
    auto save=[&](const QString &name,const QByteArray &bytes) {
        QFile file(QDir(directory).filePath(name));
        return file.open(QIODevice::WriteOnly) && file.write(bytes)==bytes.size();
    };
    auto wait=[&](const std::function<bool()> &done,int ms=60000) {
        QElapsedTimer t; t.start();
        while(!done() && t.elapsed()<ms) QTest::qWait(20);
        return done();
    };
    const QDir root(active.workingDirectory().isEmpty()?QDir::currentPath():active.workingDirectory());
    check(wait([&] { return active.ready && active.haveState; }),"active real engine reaches a ready boundary");
    const auto cli=QFileInfo(engineExecutable).dir().filePath("evolver.exe");
    const auto phelancPath=root.filePath("fe/phelanc.fe");

    // ---- 1. measured engine rules (CLI, fe/phelanc.fe) ---------------------------------------
    {
        struct Probe { QString text,expect,rule; };
        const QList<Probe> probes={
            {"tt := transforms off\nprint transforms\ntt\nprint transforms","Transform showing OFF",
             "a new name := transforms off defines a command; running it turns transforms off"},
            {"tt := transforms\ntt","Transform showing ON","bare transforms in a definition means on"},
            {"tt := transforms off; print 77\ntt\nprint transforms","77",
             "';' ends the definition: the next command runs at once"},
            {"zz ::= transforms off","ERROR 3988","::= without braces is ERROR 3988"},
            {"xx := 1\nxx := transforms off","ERROR 2376","a name that is already a variable is ERROR 2376"},
            {"t := transforms off","ERROR 3660","a single letter is ERROR 3660 (use :::= and braces)"},
            {"tt := transform_depth 2","ERROR 2382","transform_depth is not a vcommand: ERROR 2382 without braces"},
            {"tt := transform_expr abc","ERROR 2349","transform_expr needs a quoted word: ERROR 2349"},
            {"few\nbunch\nprint transforms\nprint transform_count","8",
             "transform_expr \"abc\" gives transform_count 8 and leaves transforms off"},
            {"uu := transform_expr \"zz\"\nuu\nprint transform_count","ERROR 2602",
             "a letter past the view_transform_generators is ERROR 2602 and keeps the list"},
            {"connected\ndodecs\nq\nprint 5","Graphics command:",
             "without autodisplay a show command opens the graphics command prompt, which reads the next line"},
            {"autodisplay\ndodecs\nprint 5","",
             "with autodisplay on a show command sets the predicate and redraws with no prompt"}};
        QFile rulesFile(QDir(directory).filePath("engine-rules.txt"));
        rulesFile.open(QIODevice::WriteOnly|QIODevice::Text);
        QTextStream rules(&rulesFile);
        rules<<"Card 21ac3: definitions without braces, measured with bin/evolver.exe -p1 fe/phelanc.fe\n"
               "(its read section defines dodecs, column1-3, bunch, lots, few and all).\n\n";
        int agreed=0;
        for(const auto &probe: probes) {
            QProcess process;
            process.setWorkingDirectory(root.absolutePath());
            process.start(cli,{"-p1",phelancPath});
            QByteArray output;
            if(process.waitForStarted(10000)) {
                process.write((probe.text+"\nq\nq\n").toUtf8()); process.closeWriteChannel();
                if(!process.waitForFinished(60000)) process.kill();
                output=process.readAllStandardOutput()+process.readAllStandardError();
            }
            auto text=QString::fromUtf8(output);
            text=text.mid(text.indexOf("gogo :="));
            text=text.mid(text.indexOf('\n')+1);
            bool ok=probe.expect.isEmpty()?!text.contains("Graphics command:") && !text.contains("ERROR") &&
                                           text.contains(" 5"):text.contains(probe.expect);
            if(probe.text.startsWith("tt := transforms off; print 77"))
                ok&=text.indexOf("77")<text.indexOf("Transform showing OFF");
            if(probe.text.startsWith("few"))
                ok&=QRegularExpression("OFF\\D*\\b0\\b\\D*\\b8\\b").match(text).hasMatch();
            agreed+=ok;
            QStringList shown;
            for(const auto &line: text.split('\n')) {
                const auto l=line.trimmed().replace("Enter command:","").trimmed();
                if(!l.isEmpty() && !l.startsWith("Enter new datafile")) shown<<l;
            }
            rules<<(ok?"agree  ":"DIFFER ")<<QString(probe.text).replace('\n'," / ")<<"\n  rule: "<<probe.rule
                 <<"\n  engine: "<<shown.join(" | ").left(400)<<"\n";
        }
        rulesFile.close();
        check(agreed==probes.size(),QString("the CLI confirms the %1 measured rules of definitions without braces "
                                            "(%2 agree; engine-rules.txt)").arg(probes.size()).arg(agreed));
    }

    // ---- 2. the audit's transform family in fe/phelanc.fe --------------------------------------
    int audited=0;
    {
        QFile file(root.filePath("planning/gui/validation/21ac-parallel/source-only-audit.csv"));
        if(file.open(QIODevice::ReadOnly|QIODevice::Text))
            while(!file.atEnd()) {
                const auto cells=QString::fromUtf8(file.readLine()).trimmed().split("\",\"");
                audited+=cells.size()==4 && cells[1]=="transform_assignments" && cells[0]=="\"fe/phelanc.fe#read";
            }
    }
    check(audited==8,QString("the 21ac audit lists %1 transform definitions in fe/phelanc.fe (8 expected)").arg(audited));
    QFile phelancFile(phelancPath);
    auto datafile=phelancFile.open(QIODevice::ReadOnly)?phelancFile.readAll():QByteArray();
    int firstLine=1;
    const auto start=readSectionStart(datafile,&firstLine);
    const auto readBytes=start<0?QByteArray():datafile.mid(start);
    ProgramImportOptions options;
    options.path=phelancPath; options.firstLine=firstLine;
    const auto imported=importProgramText(readBytes,options);
    const auto defs=bareDefinitions(imported.program);
    const QMap<QString,QString> expectedDefs={
        {"dodecs","dodecs := show facet ff where max(ff.body,id==1 or id==2)"},
        {"column1","column1 := show facet ff where max(ff.body,id==3 or id==4)"},
        {"column2","column2 := show facet ff where max(ff.body,id==5 or id==6)"},
        {"column3","column3 := show facet ff where max(ff.body,id==7 or id==8)"},
        {"bunch","bunch := transform_expr \"abc\""},{"lots","lots := transform_expr \"abcdef\""},
        {"few","few := transforms off"},{"all","all := show facet"}};
    {
        QStringList shown;
        for(auto it=defs.begin();it!=defs.end();++it) shown<<it.value();
        log<<"phelanc definitions: "<<shown.join(" | ")<<'\n';
        QFile corpus(QDir(directory).filePath("corpus-transforms.csv"));
        corpus.open(QIODevice::WriteOnly|QIODevice::Text);
        QTextStream c(&corpus);
        c<<"name,typed,source_line,block\n";
        for(auto it=expectedDefs.begin();it!=expectedDefs.end();++it) {
            const auto line=QString::fromUtf8(readBytes).split('\n').filter(QRegularExpression("^"+it.key()+"\\s*:=")).value(0).trimmed();
            c<<it.key()<<','<<defs.contains(it.key())<<",\""<<QString(line).replace('"',"'")<<"\",\""
             <<QString(defs.value(it.key())).replace('"',"'")<<"\"\n";
        }
    }
    int kept=0;
    walkAll(imported.program.statements,[&](const Statement &s) {
        if(s.kind==Statement::Kind::Opaque &&
           (s.text.contains("transform") || s.text.contains("show",Qt::CaseInsensitive))) ++kept;
    });
    check(imported.valid && imported.emission.source==readBytes && opaqueCount(imported.program)==0 && kept==0,
          "fe/phelanc.fe's read section imports valid with no source-only block and keeps its exact bytes");
    check(defs==expectedDefs,"the eight definitions are typed command definitions without braces, with their "
                             "names, forms and arguments (dodecs, column1-3, bunch, lots, few, all)");
    {
        int bodies=0,shows=0,words=0,toggles=0;
        walkAll(imported.program.statements,[&](const Statement &s) {
            if(!s.bareCommand() || s.body.size()!=1) return;
            ++bodies;
            const auto &b=s.body.first();
            shows+=b.kind==Statement::Kind::ElementVerb && b.verb=="show" && b.selector.element=="facet";
            words+=b.kind==Statement::Kind::Action && b.actionId=="display.transform_expr";
            toggles+=b.kind==Statement::Kind::Action && b.actionId=="display.transforms" &&
                     b.arguments.value("state")=="off";
        });
        check(bodies==8 && shows==5 && words==2 && toggles==1,
              QString("each holds one typed command: %1 show facet blocks, %2 transform_expr operations, %3 "
                      "transforms off operation").arg(shows).arg(words).arg(toggles));
        int errors=0,prompts=0;
        for(const auto &d: imported.valid?imported.program.validate():QList<Diagnostic>()) {
            if(d.severity==Diagnostic::Error) { ++errors; log<<"  error "<<d.code<<' '<<d.message<<'\n'; }
            prompts+=d.code=="show_prompt";
        }
        check(errors==0 && prompts==5,QString("the checks report no error on the read section; the five show "
                                              "definitions warn of the measured graphics prompt (%1 warnings)")
                                          .arg(prompts));
    }
    // Byte-preserving dock edits of an imported argument and a where condition.
    {
        auto after=imported.program;
        walkAll(after.statements,[&](const Statement &) {});
        std::function<void(QVector<Statement> &)> edit=[&](QVector<Statement> &list) {
            for(auto &s: list) {
                if(s.bareCommand() && s.body.size()==1) {
                    const auto *v=after.variable(s.variable);
                    if(v && v->name=="bunch") s.body[0].arguments["expression"]="abd";
                    if(v && v->name=="column2") s.body[0].selector.where="max(ff.body,id==5)";
                }
                edit(s.body);
            }
        };
        edit(after.statements);
        QString why;
        const auto patch=patchProgramText(readBytes,imported.program,after,&why);
        QByteArray expected=readBytes;
        expected.replace("bunch := transform_expr \"abc\"","bunch := transform_expr \"abd\"");
        expected.replace("column2:= show facet ff where max(ff.body,id==5 or id==6)",
                         "column2:= show facet ff where max(ff.body,id==5)");
        check(patch && patch->text==expected && expected!=readBytes,
              "dock edits of bunch's word and column2's where condition change only those bytes "+why);
    }
    // Canonical emission (Format) and its reimport.
    {
        const auto generated=imported.program.emitReadSection(firstLine).source;
        save("phelanc-read-generated.cmd",generated);
        ProgramImportOptions again;
        again.firstLine=firstLine; again.hint=&imported.program;
        const auto reread=importProgramText(generated,again);
        QString difference;
        bool sameIds=true;
        walkAll(imported.program.statements,[&](const Statement &s) {
            if(s.bareCommand()) sameIds&=reread.program.find(s.authorId) && reread.program.find(s.body.first().authorId);
        });
        bool comment=generated.contains("bunch := transform_expr \"abc\"  // @author ");
        check(reread.valid && sameProgram(imported.program,reread.program,&difference) &&
              bareDefinitions(reread.program)==expectedDefs && sameIds && comment &&
              reread.program.emitReadSection(firstLine).source==generated,
              "the canonical emission writes each definition on its own line without braces and reads back as the "
              "same program with the same AuthorIds for the definitions and their commands "+difference);
    }

    // ---- 3. refusals -------------------------------------------------------------------------------
    {
        auto codes=[&](const QByteArray &text) {
            QStringList out;
            const auto result=importProgramText(text);
            if(!result.valid) {
                for(const auto &d: result.diagnostics) out<<"invalid:"+d.code;
                return out;
            }
            for(const auto &d: result.program.validate())
                out<<QString(d.severity==Diagnostic::Error?"error:":"warning:")+d.code;
            return out;
        };
        const auto permanent=codes("zz ::= transforms off\n"),variable=codes("xx := 1\nxx := transforms off\n");
        check(permanent.contains("invalid:3988") && variable.contains("invalid:2376"),
              "::= without braces (3988) and a variable's name (2376) are refused with the engine's errors: "+
              (permanent+variable).join(' '));
        const auto top=codes("show facet where id == 1\n"),inside=codes("tt := show facet where id == 1\n"),
                   braced=codes("tt := { show facet where id == 1 }\n"),
                   expr=codes("tt := show_expr facet where id == 1\n");
        check(top.contains("error:element_verb") && inside.contains("warning:show_prompt") &&
              !inside.join(' ').contains("error:") && braced.contains("warning:show_prompt") &&
              !braced.join(' ').contains("error:") && !expr.join(' ').contains("show_prompt") &&
              !expr.join(' ').contains("error:"),
              "show at the top level stays refused (its prompt eats the next line); in a definition it warns of "
              "the measured prompt; show_expr needs no warning: "+(top+inside+braced+expr).join(' '));
        const auto semicolon=importProgramText("tt := transforms off; print 77\n");
        check(semicolon.valid && semicolon.program.statements.size()==2 &&
              semicolon.program.statements.first().bareCommand() &&
              semicolon.program.statements.value(1).kind==Statement::Kind::Print &&
              semicolon.emission.source=="tt := transforms off; print 77\n",
              "';' ends the definition as in the engine: the print is a block of its own");
    }

    // ---- 4. Program dock gestures -------------------------------------------------------------------
    shell.setAuthorMode(true);
    auto *panel=shell.programPanel;
    check(panel && panel->blockKind->findData("bare_command")>=0 && panel->elementVerb->findData("show")>=0,
          "the Program dock offers a definition without braces and the show element operation");
    QByteArray visual;
    if(panel) {
        auto &editor=panel->editor;
        auto click=[&](QPushButton *b) { QTest::mouseClick(b,Qt::LeftButton); QTest::qWait(30); };
        auto kind=[&](const QString &which) { panel->blockKind->setCurrentIndex(panel->blockKind->findData(which)); };
        auto place=[&](const QString &where) { panel->insertWhere->setCurrentIndex(panel->insertWhere->findData(where)); };
        auto combo=[&](QComboBox *box,const QString &data) { box->setCurrentIndex(box->findData(data)); };
        auto select=[&](const AuthorId &id) { panel->selectBlock(id); QTest::qWait(10); };
        auto add=[&](const QString &where)->AuthorId {
            place(where);
            const int before=editor.historyCursor();
            click(panel->addBlock);
            if(editor.historyCursor()!=before+1 || !panel->status->text().startsWith("Added")) {
                log<<"  add refused: "<<panel->status->text()<<'\n';
                return AuthorId();
            }
            return panel->selectedBlock();
        };
        auto reachable=[&](const QString &url) {
            const QUrl u(url);
            QFile file(u.toLocalFile());
            return file.open(QIODevice::ReadOnly) && file.readAll().contains(("name=\""+u.fragment()+"\"").toUtf8());
        };
        auto selector=[&](const QString &binding,const QString &where) {
            combo(panel->selectorElement,"facet");
            combo(panel->selectorSource,"all");
            panel->refresh();
            panel->selectorSteps->setRowCount(0);
            panel->selectorIndex->setText(QString());
            panel->selectorBinding->setText(binding);
            panel->selectorWhere->setText(where);
        };
        click(panel->newProgram);
        bool manuals=true,effects=true;
        QStringList urls;
        auto definition=[&](const QString &name)->AuthorId {
            kind("bare_command");
            panel->callableName->setText(name);
            QTest::qWait(20);
            urls<<panel->variableManualUrl()<<panel->fileManualUrl();
            manuals&=reachable(panel->variableManualUrl()) && QUrl(panel->variableManualUrl()).fragment()=="command definition" &&
                     reachable(panel->fileManualUrl());
            effects&=!panel->fileRule->isHidden() && panel->fileRule->text().contains("name := command");
            return add("after");
        };
        const auto dodecs=definition("view_dodecs");
        select(dodecs);
        kind("element_verb"); combo(panel->elementVerb,"show");
        selector("ff","max(ff.body,id==1 or id==2)");
        QTest::qWait(20);
        {
            effects&=!panel->fileRule->isHidden() && panel->fileRule->text().contains("graphics command prompt");
            urls<<panel->selectorManualUrl()<<panel->fileManualUrl();
            manuals&=reachable(panel->selectorManualUrl()) && panel->selectorManualUrl().endsWith("#show") &&
                     reachable(panel->fileManualUrl());
        }
        const auto dodecsBody=add("body");
        // A second command, or a command the form does not take, is refused.
        select(dodecs);
        kind("action"); combo(panel->actionChoice,"evolve.go");
        panel->actionArguments=Actions::defaults(*Actions::find("evolve.go"));
        place("body");
        const int beforeRefusal=editor.historyCursor();
        click(panel->addBlock);
        const bool refusedSecond=editor.historyCursor()==beforeRefusal &&
                                 panel->status->text().contains("holds one command");
        log<<"  second command: "<<panel->status->text()<<'\n';
        select(dodecs);
        const auto bunch=definition("gen_bunch");
        select(bunch);
        kind("action"); combo(panel->actionChoice,"display.transform_expr");
        panel->actionArguments=Actions::defaults(*Actions::find("display.transform_expr"));
        panel->actionArguments.insert("expression","abc");
        panel->refresh();
        QTest::qWait(20);
        effects&=!panel->fileRule->isHidden() && panel->fileRule->text().contains("transform_count");
        urls<<panel->fileManualUrl();
        manuals&=reachable(panel->fileManualUrl()) && panel->fileManualUrl().endsWith("#transform_expr");
        const auto bunchBody=add("body");
        select(bunch);
        const auto few=definition("hide_copies");
        select(few);
        kind("action"); combo(panel->actionChoice,"display.transforms");
        panel->actionArguments=Actions::defaults(*Actions::find("display.transforms"));
        panel->actionArguments.insert("state","off");
        panel->refresh();
        QTest::qWait(20);
        effects&=!panel->fileRule->isHidden() && panel->fileRule->text().contains("Transform showing");
        urls<<panel->fileManualUrl();
        manuals&=reachable(panel->fileManualUrl()) && panel->fileManualUrl().endsWith("toggle.htm#transforms");
        // A command the form does not take inside an empty definition.
        kind("action"); combo(panel->actionChoice,"evolve.go");
        panel->actionArguments=Actions::defaults(*Actions::find("evolve.go"));
        place("body");
        const int beforeOther=editor.historyCursor();
        click(panel->addBlock);
        const bool refusedOther=editor.historyCursor()==beforeOther && panel->status->text().contains("in braces");
        log<<"  other command: "<<panel->status->text()<<'\n';
        kind("action"); combo(panel->actionChoice,"display.transforms");
        panel->actionArguments=Actions::defaults(*Actions::find("display.transforms"));
        panel->actionArguments.insert("state","off");
        const auto fewBody=add("body");
        select(few);
        const auto all=definition("view_all");
        select(all);
        kind("element_verb"); combo(panel->elementVerb,"show");
        selector(QString(),QString());
        const auto allBody=add("body");
        kind("bare_command"); panel->callableName->setText("t");
        QString why;
        const bool letter=!panel->formStatement(&why) && why.contains("3660");
        log<<"dock manual links: "<<urls.join(" | ")<<'\n';
        check(!dodecs.isEmpty() && !dodecsBody.isEmpty() && !bunch.isEmpty() && !bunchBody.isEmpty() &&
              !few.isEmpty() && !fewBody.isEmpty() && !all.isEmpty() && !allBody.isEmpty(),
              "widget gestures build four definitions without braces, each with its one command inside");
        check(refusedSecond && refusedOther && letter,
              "the dock refuses a second command, a command other than the view commands, and a single-letter "
              "name (engine error 3660)");
        check(manuals,"each form opens an existing local manual anchor (command definition, show, transform_expr, "
                      "toggle.htm#transforms)");
        check(effects,"the dock shows each form's measured effect");
        visual=editor.program().emitCommandFile().source;
        save("visual.cmd",visual);
        const auto visualImport=importProgramText(visual);
        const QMap<QString,QString> builtDefs={
            {"view_dodecs","view_dodecs := show facet ff where max(ff.body,id==1 or id==2)"},
            {"gen_bunch","gen_bunch := transform_expr \"abc\""},{"hide_copies","hide_copies := transforms off"},
            {"view_all","view_all := show facet"}};
        log<<"dock definitions: "<<QStringList(bareDefinitions(editor.program()).values()).join(" | ")<<'\n';
        bool noErrors=visualImport.valid;
        for(const auto &d: visualImport.valid?visualImport.program.validate():QList<Diagnostic>())
            noErrors&=d.severity!=Diagnostic::Error;
        check(bareDefinitions(editor.program())==builtDefs && visualImport.valid &&
              bareDefinitions(visualImport.program)==builtDefs && visualImport.program.find(dodecsBody) &&
              noErrors,
              "the dock's program emits the four definitions on one line each, which import back typed with the "
              "same AuthorIds and no error");
        click(panel->undo); click(panel->redo);
        check(editor.program().find(dodecs) && editor.program().find(allBody),"undo and redo keep the blocks' AuthorIds");
    }

    // ---- 5. real engines and the CLI ----------------------------------------------------------------
    const auto handwritten=fixture(directory);
    const auto handImport=importProgramText(handwritten);
    const auto generated=handImport.valid?handImport.program.emitCommandFile().source:QByteArray();
    check(handImport.valid && handImport.emission.source==handwritten && opaqueCount(handImport.program)==0 &&
          bareDefinitions(handImport.program).size()==6 && save("transforms.cmd",handwritten) &&
          save("transforms-generated.cmd",generated),
          "the handwritten fixture imports with six typed definitions and no source-only block; canonical text "
          "generated");
    auto runEngine=[&](const QString &name,QStringList *state) {
        for(const auto &f: {"state-dodecs.dmp","state-all.dmp"}) QFile::remove(QDir(directory).filePath(f));
        Engine probe(nullptr);
        probe.launch(engineExecutable,phelancPath,root.absolutePath());
        if(!wait([&] { return (probe.ready && probe.haveState) || probe.failed || probe.finished; }) || !probe.ready)
            return QStringList({"no engine"});
        const auto out=probe.stdoutBytes.size(),err=probe.stderrBytes.size();
        const auto path=QDir(directory).absoluteFilePath(name);
        const bool ran=probe.submit("read \""+QString(path).replace('\\','/')+"\"") &&
                       wait([&] { return probe.busy() || (probe.ready && probe.stdoutBytes.size()>out); },10000) &&
                       wait([&] { return probe.ready && !probe.busy(); },120000);
        QTest::qWait(800);
        auto lines=marked(probe.stdoutBytes.mid(out)+probe.stderrBytes.mid(err));
        if(!ran) lines<<"not run";
        probe.stop(); wait([&] { return probe.finished; },10000);
        *state=dumpState(QDir(directory).filePath("state-dodecs.dmp"))+QStringList("--")+
               dumpState(QDir(directory).filePath("state-all.dmp"));
        return lines;
    };
    auto runCli=[&](const QString &name,QStringList *state) {
        for(const auto &f: {"state-dodecs.dmp","state-all.dmp"}) QFile::remove(QDir(directory).filePath(f));
        QProcess process;
        process.setWorkingDirectory(root.absolutePath());
        process.start(cli,{"-x","-p1","-f",QDir(directory).filePath(name),phelancPath});
        if(!process.waitForStarted(10000)) return QStringList({"no CLI"});
        process.write("q\nq\n"); process.closeWriteChannel();
        if(!process.waitForFinished(120000)) { process.kill(); return QStringList({"CLI timeout"}); }
        const auto output=process.readAllStandardOutput()+process.readAllStandardError();
        save(name+"-cli.txt",output);
        *state=dumpState(QDir(directory).filePath("state-dodecs.dmp"))+QStringList("--")+
               dumpState(QDir(directory).filePath("state-all.dmp"));
        return marked(output);
    };
    QStringList stateEngineHand,stateEngineGen,stateCliHand,stateCliGen;
    const auto engineHand=runEngine("transforms.cmd",&stateEngineHand);
    const auto engineGen=runEngine("transforms-generated.cmd",&stateEngineGen);
    const auto cliHand=runCli("transforms.cmd",&stateCliHand);
    const auto cliGen=runCli("transforms-generated.cmd",&stateCliGen);
    save("engine-handwritten.txt",(engineHand+QStringList("== dump")+stateEngineHand).join('\n').toUtf8());
    save("engine-generated.txt",(engineGen+QStringList("== dump")+stateEngineGen).join('\n').toUtf8());
    log<<"engine handwritten: "<<engineHand.join(" | ")<<'\n'<<"engine generated:   "<<engineGen.join(" | ")<<'\n'
       <<"CLI handwritten:    "<<cliHand.join(" | ")<<'\n'<<"CLI generated:      "<<cliGen.join(" | ")<<'\n'
       <<"dump engine handwritten: "<<stateEngineHand.join(" | ")<<'\n'
       <<"dump engine generated:   "<<stateEngineGen.join(" | ")<<'\n'
       <<"dump CLI handwritten:    "<<stateCliHand.join(" | ")<<'\n'
       <<"dump CLI generated:      "<<stateCliGen.join(" | ")<<'\n';
    const QStringList expected={"21ac3 start 1 1","21ac3 bunch 1 8","21ac3 lots 1 27","21ac3 hidden 0 27",
                                "21ac3 shown 1 27","21ac3 done"};
    check(engineHand==expected,
          "the handwritten definitions run in a real engine: transform_expr \"abc\" gives 8 transforms and "
          "\"abcdef\" 27, transforms off and on toggle the drawing and keep the list, with no engine diagnostic");
    const QString predicate="show_expr facets ff  where max(ff.bodies ,id == 1 || id == 2)";
    check(stateEngineHand.contains(predicate) && stateEngineHand.indexOf(predicate)<stateEngineHand.indexOf("--") &&
          stateEngineHand.lastIndexOf(predicate)<stateEngineHand.indexOf("--") &&
          stateEngineHand.contains("gen_bunch := {transform_expr \"abc\"}") &&
          stateEngineHand.contains("hide_copies := {transforms OFF }"),
          "the show definitions set the facet display predicate (dumped as show_expr) and the plain show clears "
          "it; the engine dumps each definition as the braced command it stores");
    check(engineGen==engineHand && cliHand==engineHand && cliGen==engineHand,
          "handwritten and generated definitions print the same transform state in separate real engines and "
          "the CLI");
    check(stateEngineGen==stateEngineHand && stateCliHand==stateEngineHand && stateCliGen==stateEngineHand,
          "handwritten and generated definitions leave the same display predicate and stored definitions in "
          "separate real engines and the CLI");

    log<<"checks "<<count<<'\n'<<"RESULT "<<(passed?"PASS":"FAIL")<<'\n'; log.flush();
    return passed?0:1;
}
