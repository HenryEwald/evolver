// 21w gate: element mutations.
//
// Every set_attrib, setattrib, unsetattrib and verb production of
// src/command.yac is a block or a recorded exclusion, and the author's
// measured tables agree with every line the native CLI printed for them
// (planning/gui/validation/21w-elementops/engine-rules.txt).  The sample
// corpus has no source-only block or node for program.element_ops, and the
// programs that use these forms most keep their bytes, read back as the same
// program and read in the CLI exactly like the handwritten files.  A program
// written in the Editor (extra and indexed attributes, the enclosing element
// itself, a named element before the attribute, quantity and method
// instance membership, valued unset, fix of a named parameter, the new
// element operations and element creation) and run with Run script in the
// active engine prints exactly what the handwritten file prints in a separate
// real engine and in the CLI (D-238 Task 34, ide-port-element-ops; formerly
// built with the Program and Expression docks). Invalid forms are explained
// before any engine as the engine refuses them; an Editor edit of imported
// text changes only its bytes; each form has a local manual topic.
#include "authoring/programdocument.h"
#include "commandhistory.h"
#include "verify_historyoutput.h"
#include "authoring/programsource.h"
#include "authoring/expression.h"
#include "actions.h"
#include "engine.h"
#include "verify_sync.h"
#include "verify_ideport.h"
#include "ide/editorworkspace.h"
#include "ide/feeditor.h"
#include "ide/manualindex.h"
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
#include <QSet>
#include <QTableWidget>
#include <QTextStream>
#include <QUrl>
#include <QtTest/QTest>
#include <functional>

using namespace Authoring;
using namespace Authoring::Expressions;

namespace {

// Prompt echo removed and the heap statistic masked (as in the V09/V10 gates).
QStringList outputLines(const QByteArray &bytes)
{
    static const QRegularExpression heap("^Total data memory: \\d+ bytes\\.$");
    QStringList lines;
    for(auto line: QString::fromUtf8(bytes).replace("\r\n","\n").split('\n')) {
        while(line.startsWith("Enter command:")) line=line.mid(14).trimmed();
        if(line.startsWith("more>")) continue;
        if(line.trimmed().isEmpty()) continue;
        if(heap.match(line).hasMatch()) line="Total data memory: <heap> bytes.";
        lines<<line;
    }
    return lines;
}

// The lines a run printed, without the engine's echo of the file it read.
QStringList results(const QByteArray &bytes,const QByteArray &source)
{
    QSet<QString> echoed;
    for(const auto &line: QString::fromUtf8(source).replace("\r\n","\n").split('\n')) echoed.insert(line.trimmed());
    QStringList lines;
    for(const auto &line: outputLines(bytes)) if(!echoed.contains(line.trimmed())) lines<<line;
    return lines;
}

// Reprinted definitions compared up to braces and semicolons: the canonical
// text braces every loop and branch body, the engine reprints what it read.
QString flat(const QStringList &lines)
{
    QString out=lines.join(' ');
    out.remove(QRegularExpression("[{};\\s]"));
    return out;
}

void collect(const QVector<Statement> &list,QVector<const Statement *> &out)
{
    for(const auto &s: list) {
        out.append(&s);
        collect(s.init,out); collect(s.step,out); collect(s.body,out); collect(s.elseBody,out);
    }
}

int creations(const Expr &e)
{
    int n=e.kind==Kind::Special && findCreation(e.text);
    for(const auto &child: e.children) n+=creations(child);
    return n;
}

const QString row="program.element_ops";

// The symbols of planning/gui/validation/21w-elementops/probe.fe, as the
// engine publishes them: its quantity, method instance, optimizing
// parameter and extra attributes (element, dimensions, type).
QVector<EngineSymbol> probeSymbols()
{
    QVector<EngineSymbol> list;
    auto add=[&](const QString &name,const QString &kind,int count=-1,const QStringList &types={}) {
        EngineSymbol s; s.name=name; s.kind=kind; s.argumentCount=count; s.argumentTypes=types; list<<s;
    };
    add("qq","quantity"); add("mm","method_instance"); add("pp","variable");
    add("vx","extra_attribute",0,{"vertex","real"}); add("vn","extra_attribute",1,{"vertex","real"});
    add("ex","extra_attribute",0,{"edge","integer"}); add("fx","extra_attribute",2,{"facet","real"});
    add("bx","extra_attribute",0,{"body","real"});
    return list;
}

}

int verifyIdePortElementOps(Shell &shell,Engine &active,const QString &engineExecutable,const QString &directory)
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
        QFile file(QDir::isAbsolutePath(path)?path:root.filePath(path));
        return file.open(QIODevice::ReadOnly)?file.readAll():QByteArray();
    };
    auto evidence=[&](const QString &name) { return QDir(directory).absoluteFilePath(name); };
    auto save=[&](const QString &name,const QByteArray &bytes) {
        QFile file(evidence(name));
        return file.open(QIODevice::WriteOnly|QIODevice::Truncate) && file.write(bytes)==bytes.size();
    };
    const QString probeModel="planning/gui/validation/21w-elementops/probe.fe";
    // The native CLI on a datafile with commands; its whole output.
    auto native=[&](const QString &name,const QString &datafile,const QByteArray &commands) {
        QProcess process;
        auto env=QProcessEnvironment::systemEnvironment();
        env.insert("EVOLVERPATH",QDir::toNativeSeparators(root.filePath("fe"))+";"+
                                  QDir::toNativeSeparators(root.filePath("doc")));
        process.setProcessEnvironment(env);
        process.setProcessChannelMode(QProcess::MergedChannels);
        process.setWorkingDirectory(root.absolutePath());
        process.start(QFileInfo(engineExecutable).dir().filePath("evolver.exe"),{"-p1",datafile});
        process.write(commands+"q\nq\n");
        process.closeWriteChannel();
        if(!process.waitForFinished(120000)) { process.kill(); process.waitForFinished(5000); }
        const auto output=process.readAll();
        save(name+"-stdout.txt",output);
        return QString::fromUtf8(output);
    };
    auto errors=[](const QString &output) {
        QStringList codes;
        static const QRegularExpression error("ERROR (\\d+)");
        for(auto it=error.globalMatch(output);it.hasNext();) codes<<it.next().captured(1);
        return codes;
    };
    // Program blocks or expression nodes kept as source text for this card's row.
    auto sourceOnly=[&](const ProgramDocument &program,QStringList *where=nullptr) {
        int n=0;
        QVector<const Statement *> all;
        collect(program.statements,all);
        for(const auto *s: all)
            if(s->kind==Statement::Kind::Opaque && s->coverage==row) {
                ++n; if(where) *where<<s->coverage+": "+s->text.left(60);
            }
        const auto strings=program.stringVariables();
        for(const auto &field: program.expressionFields()) {
            if(field.statement->kind==Statement::Kind::Opaque) continue;
            Context context; context.allowUnknownSymbols=true;
            context.elements=field.elements; context.strings=strings;
            const auto parsed=parse(field.text,context);
            if(!parsed.expr) continue;
            for(const auto &r: opaqueCoverage(*parsed.expr))
                if(r==row) { ++n; if(where) *where<<r+": "+field.text.left(60); }
        }
        return n;
    };
    // The author's verdict on one command text: accepted (a typed block with
    // no error), or refused with the reason (kept text, an import error, an
    // error, or a warning that cites an engine error or an engine crash).
    auto verdict=[&](const QString &text,const QVector<EngineSymbol> &symbols,const QString &representation,
                     QString *reason) {
        const auto imported=importProgramText(text.toUtf8()+"\n",{});
        if(!imported.valid) {
            *reason="import: "+imported.diagnostics.value(0).message;
            return false;
        }
        QVector<const Statement *> all;
        collect(imported.program.statements,all);
        for(const auto *s: all)
            if(s->kind==Statement::Kind::Opaque) { *reason="kept as text ("+s->coverage+")"; return false; }
        // Every refusing diagnostic, joined: the author may give several.
        QStringList refusals;
        for(const auto &d: imported.program.validate({},symbols,representation))
            if(d.severity==Diagnostic::Error ||
               (d.severity==Diagnostic::Warning && (d.message.contains("engine error") || d.message.contains("ends"))))
                refusals<<d.message;
        *reason=refusals.join(" | ");
        return refusals.isEmpty();

    };

    // ---- 0. prerequisite and the active simulation ------------------------------------------
    check(readFile("planning/gui/validation/21v-selectors/checks.txt").contains("RESULT PASS"),
          "21v prerequisite gate recorded RESULT PASS");
    check(wait([&] { return active.ready && active.haveState; }),"active simulation reaches a ready boundary");
    check(shell.loadedModelPath.endsWith("fe/cube.fe"),"the active simulation loaded fe/cube.fe");

    // ---- 1. grammar and measured rules --------------------------------------------------------
    {
        const auto yac=QString::fromLatin1(readFile("src/command.yac"));
        static const QRegularExpression production("^(set_attrib|setattrib|unsetattrib)\\s*:\\s*(\\w+)",
                                                   QRegularExpression::MultilineOption);
        static const QRegularExpression verbRule("^verb\\s*:\\s*(\\w+)_",QRegularExpression::MultilineOption);
        auto keyword=[](QString token) {
            token=token.toLower();
            if(token.endsWith("_tok")) token.chop(4);
            if(token=="coord") return QString("x");
            if(token=="param") return QString("p1");
            return token;
        };
        int productions=0,modeled=0; QStringList missing;
        for(auto it=production.globalMatch(yac);it.hasNext();) {
            const auto m=it.next();
            ++productions;
            const auto name=keyword(m.captured(2));
            bool ok=false;
            if(name=="extra_attribute") ok=extraAttributeName("newx");
            else if(const auto *info=findElementAttribute(name))
                ok=m.captured(1)=="unsetattrib"?!info->unsetElements.isEmpty():
                   (!info->elements.isEmpty() || !info->setRefused.isEmpty());
            modeled+=ok; if(!ok) missing<<m.captured(1)+" "+m.captured(2);
        }
        int verbs=0,verbsModeled=0;
        for(auto it=verbRule.globalMatch(yac);it.hasNext();) {
            const auto name=it.next().captured(1).toLower();
            ++verbs;
            const bool ok=findElementVerb(name)!=nullptr;
            verbsModeled+=ok; if(!ok) missing<<"verb "+name;
        }
        const bool forms=yac.contains("vcommand : set element_gen QUANTITY_TOK QUANTITY_NAME_TOK") &&
                         yac.contains("vcommand : unset element_gen METHOD_INSTANCE_TOK METHOD_NAME_TOK") &&
                         yac.contains("vcommand : set element_gen QUANTITY_NAME_TOK") &&
                         yac.contains("vcommand : unset element_gen CONSTRAINT_TOK rexpr") &&
                         yac.contains("vcommand : FIX_TOK QUANTITY_NAME_TOK") && yac.contains("vcommand : FIX_TOK IDENT_TOK") &&
                         yac.contains("vcommand : SHOW_EXPR_TOK") && yac.contains("rexpr : NEWVERTEX_TOK") &&
                         yac.contains("setattribb : '.' setattrib") && yac.contains("command : single '.' setattrib");
        for(const auto &m: missing) log<<"  production without a block: "<<m<<'\n';
        check(productions>=45 && modeled==productions && verbs>=15 && verbsModeled==verbs && forms,
              QString("src/command.yac: every set_attrib, setattrib and unsetattrib keyword (%1/%2) and every "
                      "element operation verb (%3/%4) is a block choice or a recorded refusal; the quantity/method "
                      "instance membership (with keyword or bare name), unset constraint/boundary N, fix/unfix of a "
                      "quantity or parameter, show_expr, the creation functions, the dotted set attribute and the "
                      "single-element assignment forms are modeled; show is refused (it opens the graphics prompt)")
                  .arg(modeled).arg(productions).arg(verbsModeled).arg(verbs));
    }
    {
        const auto rules=QString::fromUtf8(readFile("planning/gui/validation/21w-elementops/engine-rules.txt"));
        static const QRegularExpression line("^(\\S+\\.fe): (.*) => (ok|(?:SYNTAX )?ERROR (\\d+).*|\\?.*)$");
        // Engine errors that depend on the model state, not on the text: the
        // author leaves them to the engine (measured on the probe model).
        static const QStringList stateful={"2030","2543","2484","2595","2217"};
        int lines=0,agree=0,cited=0,engineErrors=0,leftToEngine=0,skipped=0;
        QStringList disagree;
        for(const auto &raw: rules.split('\n')) {
            const auto m=line.match(raw.trimmed());
            if(!m.hasMatch()) continue;
            const auto file=m.captured(1),text=m.captured(2),result=m.captured(3),code=m.captured(4);
            // The whole-model reports belong to the action registry (cards 21ap, 21aq).
            if(text.startsWith("list ") && !text.contains(" where ")) { ++skipped; continue; }
            ++lines;
            const bool probe=file=="probe.fe";
            const QString representation=file=="popstr.fe"?"string":"soapfilm";
            QString reason;
            const bool accepted=verdict(text,probe?probeSymbols():QVector<EngineSymbol>(),representation,&reason);
            bool ok=false;
            if(result=="ok") ok=accepted;
            else if(!code.isEmpty() && stateful.contains(code)) { ok=true; leftToEngine+=accepted; }
            else {
                ok=!accepted;
                ++engineErrors;
                if(ok && (code.isEmpty() || reason.contains(code) || reason.contains("import:") ||
                          reason.contains("kept as text"))) ++cited;
                else if(ok) log<<"  refused without the engine's code: "<<file<<": "<<text<<" => "<<result.left(60)
                               <<" | author: "<<reason<<'\n';
            }
            agree+=ok;
            if(!ok) disagree<<file+": "+text+" => "+result.left(60)+" | author: "+(accepted?"accepted":reason);
        }
        for(const auto &d: disagree) log<<"  rule disagrees: "<<d<<'\n';
        log<<"rules: "<<lines<<" lines, "<<engineErrors<<" engine refusals ("<<cited<<" with the engine's error "
           "or an import refusal), "<<leftToEngine<<" state-dependent errors left to the engine, "<<skipped
           <<" registry reports skipped\n";
        check(lines>=450 && agree==lines && cited==engineErrors,
              QString("the author accepts exactly what the native CLI accepts on every measured line (%1/%2): set "
                      "and unset of every keyword on every element type, element attribute assignment, extra and "
                      "indexed extra attributes, quantity and method instance membership, the new element "
                      "operations, fix/unfix by name and element creation; each refusal cites the engine's error "
                      "(or an import refusal); the CLI crashes on set of an indexed extra attribute with where and "
                      "the graphics prompt of show are refused; %3 model-state errors (body pressure with a target, "
                      "w above the dimension, noncontent in everything_quantities mode, new_vertex's coordinate "
                      "count) are left to the engine").arg(agree).arg(lines).arg(leftToEngine));
    }

    // ---- 2. the sample corpus and the programs that use these forms most -------------------------
    {
        QStringList sources;
        for(const auto &name: QDir(root.filePath("fe")).entryList({"*.cmd"},QDir::Files,QDir::Name)) sources<<"fe/"+name;
        for(const auto &name: QDir(root.filePath("fe")).entryList({"*.fe"},QDir::Files,QDir::Name))
            sources<<"fe/"+name+"#read";
        int total=0,valid=0,own=0,extra=0,indexed=0,bound=0,members=0,fixes=0,creation=0,assigns=0;
        QStringList where,invalid;
        for(const auto &name: sources) {
            const bool readSection=name.endsWith("#read");
            const auto file=readSection?name.chopped(5):name;
            auto bytes=readFile(file);
            ProgramImportOptions options;
            if(readSection) {
                int line=1;
                const auto start=readSectionStart(bytes,&line);
                if(start<0) continue;
                bytes=bytes.mid(start);
                options.firstLine=line;
            }
            ++total;
            const auto result=importProgramText(bytes,options);
            if(!result.valid) { invalid<<name; continue; }
            ++valid;
            QStringList here;
            own+=sourceOnly(result.program,&here);
            for(const auto &w: here) where<<name+" "+w;
            QVector<const Statement *> all;
            collect(result.program.statements,all);
            for(const auto *s: all) {
                const bool mutation=s->kind==Statement::Kind::SetAttribute || s->kind==Statement::Kind::ElementAssign;
                extra+=mutation && !findElementAttribute(s->attribute) && s->attribute!="quantity" &&
                       s->attribute!="method_instance";
                indexed+=mutation && !s->attributeIndices.isEmpty();
                bound+=(mutation || s->kind==Statement::Kind::ElementVerb) &&
                       s->selector.source==ElementSelector::Source::Bound && s->kind!=Statement::Kind::ElementAssign;
                members+=s->kind==Statement::Kind::SetAttribute &&
                         (s->attribute=="quantity" || s->attribute=="method_instance");
                fixes+=s->kind==Statement::Kind::FixNamed;
                assigns+=s->kind==Statement::Kind::ElementAssign;
            }
            for(const auto &field: result.program.expressionFields()) {
                Context context; context.allowUnknownSymbols=true; context.elements=field.elements;
                if(const auto parsed=parse(field.text,context); parsed.expr) creation+=creations(*parsed.expr);
            }
        }
        for(const auto &w: where) log<<"  corpus source-only "<<w<<'\n';
        log<<"corpus: "<<total<<" sources, "<<valid<<" valid; not valid: "<<invalid.join(", ")<<'\n';
        check(own==0 && invalid==QStringList({"fe/rotate.cmd","fe/slice2.cmd"}) && extra>=100 && indexed>=60 &&
              bound>=15 && fixes>=3 && creation>=19,
              QString("the sample corpus (%1 command files and read sections, %2 valid; only rotate.cmd and slice2.cmd "
                      "refused, as the engine refuses them) has no source-only block or node for program.element_ops: "
                      "%3 extra-attribute sets and assignments (%4 indexed), %5 blocks on the enclosing element "
                      "itself, %6 element attribute assignments, %7 quantity memberships, %8 fix/unfix by name and "
                      "%9 creation calls are typed").arg(total).arg(valid).arg(extra).arg(indexed).arg(bound)
                  .arg(assigns).arg(members).arg(fixes).arg(creation));
        int fixtureOwn=0,fixtureValid=0;
        const QStringList fixtures={"fe/equi.cmd","planning/gui/fixtures/authoring/v10-control-handwritten.cmd"};
        for(const auto &f: fixtures) {
            const auto result=importProgramText(readFile(f),{});
            fixtureValid+=result.valid;
            QStringList here;
            fixtureOwn+=result.valid?sourceOnly(result.program,&here):1;
            for(const auto &w: here) log<<"  fixture source-only "<<f<<" "<<w<<'\n';
        }
        check(fixtureValid==fixtures.size() && fixtureOwn==0,
              "the row's fixtures (fe/equi.cmd and v10-control-handwritten.cmd) import with no source-only block or "
              "node for program.element_ops");
    }
    {
        const QStringList programs={"fe/cmccousin.cmd","fe/band.cmd","fe/bonnet_movie.cmd","fe/quadbbox.cmd",
                                    "fe/reorder.cmd","fe/tuber.cmd","fe/gaussmap.cmd","fe/vrml.cmd","fe/order.cmd",
                                    "fe/rewrap.cmd","fe/slicer.cmd","fe/ansurf.cmd","fe/iges.cmd","fe/jvx.cmd",
                                    "fe/multiplicate.cmd","fe/equi.cmd","fe/mylarcube.fe#read","fe/knotty.fe#read",
                                    "fe/relaxed.fe#read"};
        int imported=0,kept=0,readBack=0,clean=0,cliSame=0;
        QStringList notes;
        for(const auto &name: programs) {
            const bool readSection=name.endsWith("#read");
            const auto file=readSection?name.chopped(5):name;
            auto bytes=readFile(file);
            ProgramImportOptions options;
            options.path=root.filePath(file);
            QByteArray model;
            if(readSection) {
                int line=1;
                const auto start=readSectionStart(bytes,&line);
                model=bytes.left(start);
                bytes=bytes.mid(start);
                options.firstLine=line;
            }
            const auto result=importProgramText(bytes,options);
            imported+=result.valid;
            kept+=result.valid && result.emission.source==bytes;
            const int own=result.valid?sourceOnly(result.program):-1;
            clean+=own==0;
            const auto canonical=readSection?result.program.emitDatafile(model,nullptr):
                                             result.program.emitCommandFile().source;
            const auto safe=QString(file).replace('/','_');
            save(safe+(readSection?"-canonical.fe":"-canonical.cmd"),canonical);
            ProgramImportOptions again;
            QByteArray canonicalProgram=canonical;
            if(readSection) {
                int line=1;
                const auto start=readSectionStart(canonical,&line);
                canonicalProgram=canonical.mid(start);
                again.firstLine=line;
            }
            const auto reread=importProgramText(canonicalProgram,again);
            QString difference;
            const bool same=result.valid && reread.valid && sameProgram(result.program,reread.program,&difference);
            readBack+=same;
            // The engine's own reprint of every command and procedure each text defines.
            auto listing=[&](const QString &tag,const QString &datafile,const QByteArray &read) {
                const auto names=native(tag+"-names",datafile,read+"print \"21w-listing\"\nlist procedures\n");
                QStringList defined;
                static const QRegularExpression procedure("^procedure (\\w+)|^function \\w+ (\\w+)");
                const auto after=names.mid(names.indexOf("21w-listing"));
                for(auto line: after.split('\n')) {
                    line=line.trimmed();
                    while(line.startsWith("Enter command:")) line=line.mid(14).trimmed();
                    const auto m=procedure.match(line);
                    if(m.hasMatch()) defined<<(m.captured(1).isEmpty()?m.captured(2):m.captured(1));
                }
                QByteArray prints=read+"print \"21w-listing\"\n";
                for(const auto &name: defined) prints+="print "+name.toUtf8()+"\n";
                const auto out=native(tag,datafile,prints);
                QStringList lines=outputLines(out.mid(out.indexOf("21w-listing")).toUtf8());
                // A datafile error names its file; the canonical copy has another path.
                const auto path=QDir::fromNativeSeparators(datafile);
                for(auto &l: lines) l.replace(path,"<datafile>");
                return qMakePair(defined,QPair<QStringList,QStringList>(lines,errors(names)+errors(out)));
            };
            const auto hand=readSection?listing(safe+"-handwritten",root.filePath(file),QByteArray()):
                listing(safe+"-handwritten",root.filePath("fe/cube.fe"),"read \""+root.filePath(file).toUtf8()+"\"\n");
            const auto gen=readSection?listing(safe+"-generated",evidence(safe+"-canonical.fe"),QByteArray()):
                listing(safe+"-generated",root.filePath("fe/cube.fe"),
                        "read \""+evidence(safe+"-canonical.cmd").toUtf8()+"\"\n");
            auto h=hand.second.first,g=gen.second.first;
            // Both texts give the same engine errors (a program written for
            // another model may stop on fe/cube.fe; the canonical text must
            // stop the same way).
            const bool cli=hand.second.second==gen.second.second && flat(h)==flat(g) && hand.first==gen.first;
            if(!cli)
                for(int i=0;i<qMax(h.size(),g.size());++i)
                    if(h.value(i)!=g.value(i)) { log<<"    first difference: "<<h.value(i)<<" || "<<g.value(i)<<'\n'; break; }
            cliSame+=cli;
            log<<name<<": valid "<<result.valid<<" bytes kept "<<(result.emission.source==bytes)
               <<" own source-only "<<own<<" canonical reads back "<<same
               <<(difference.isEmpty()?QString():" ("+difference+")")<<" cli same "<<cli
               <<" ("<<hand.first.size()<<" definitions, "<<h.size()<<" reprinted lines, engine errors "
               <<(hand.second.second.isEmpty()?QString("none"):hand.second.second.join(','))<<")\n";
            if(!cli) notes<<name;
        }
        check(imported==programs.size() && kept==programs.size() && clean==programs.size(),
              QString("the %1 sample programs that use these forms most import as valid text, keep their bytes and "
                      "have no source-only block or node for program.element_ops (%2 valid, %3 lossless, %4 clean)")
                  .arg(programs.size()).arg(imported).arg(kept).arg(clean));
        check(readBack==programs.size(),
              QString("each one's canonical text reads back as the same program (%1/%2)").arg(readBack).arg(programs.size()));
        check(cliSame==programs.size(),
              QString("the native CLI defines the same commands and procedures from each canonical text as from the "
                      "handwritten file, reprints each one identically up to the braces the canonical text puts around "
                      "every body, and gives the same errors (%1/%2)%3")
                  .arg(cliSame).arg(programs.size()).arg(notes.isEmpty()?QString():": differs for "+notes.join(", ")));
    }

    // ---- 3. the probe model in the active simulation ------------------------------------------------
    {
        const auto generation=active.stateGeneration;
        const bool opened=shell.openModel(root.absoluteFilePath(probeModel)) &&
            wait([&] { return active.ready && !active.busy() && active.haveState && active.stateGeneration>generation &&
                              active.stateValues.value("model_present").toBool(); });
        check(opened,"the active simulation opens the probe model (fe/cube.fe with a constraint, extra attributes, "
                     "a named quantity, a method instance and an optimizing parameter)");
    }

    // ---- 4. generated and handwritten text run alike ------------------------------------------
    // D-238 Task 34: the program the Program and Expression docks built is
    // the handwritten reference program; its typed form's emission is the
    // generated text, which the Editor runs in the active simulation.
    const QByteArray handwritten=
        "// 21w handwritten reference: the same program written by hand.\n"
        "set vertex vx 2 where id <= 4\n"
        "set vertex vn[2] 3\n"
        "foreach vertex vv where vv.id <= 2 do { vv.vn[3] := vv.id*10; set vv vn[1] vv.x+1 }\n"
        "facet[1].fx[1][2] := 7\n"
        "foreach facet ff where ff.id == 2 do { set ff color red; ff.vertex[1].vx := 5; fix ff }\n"
        "set facet tension 2 where id == 3\n"
        "set edge ee ex ee.id*2 where ee.id < 4\n"
        "set edge quantity qq where id <= 3\n"
        "unset edge quantity qq where id == 1\n"
        "set facet method_instance mm where id == 1\n"
        "set vertex constraint 1 where id <= 2\n"
        "unset vertex constraint 1 where id == 2\n"
        "set facet frontcolor blue where id == 4\n"
        "fix pp\n"
        "printf \"21w pfixed %d\\n\", pp.fixed\n"
        "unfix pp\n"
        "raw_vertex_average vertex where id == 8\n"
        "show_expr facet where id > 0\n"
        "nv := new_vertex(0.5, 0.5, 2)\n"
        "ne := new_edge(5, nv)\n"
        "printf \"21w new %d %d %.6g\\n\", nv, ne, edge[ne].length\n"
        "printf \"21w values %g %g %g %g %g %g %g %g %g\\n\", vertex[1].vx, vertex[1].vn[2], vertex[2].vn[3],\n"
        "  vertex[1].vn[1], facet[1].fx[1][2], facet[2].color, facet[2].vertex[1].vx, facet[3].density, edge[2].ex\n"
        "printf \"21w quantities %.17g %d %d %.17g\\n\", qq.value, count(vertex where on_constraint 1, 1),\n"
        "  count(facet where fixed, 1), total_energy\n"
        "g 3\n"
        "printf \"21w evolved %.17g %.17g\\n\", total_energy, vertex[8].z\n";
    save("v21w-handwritten.cmd",handwritten);
    const auto typedImport=importProgramText(handwritten,{});
    check(typedImport.valid && sourceOnly(typedImport.program)==0,
          "the handwritten program imports as typed blocks with no source-only block or node");
    const auto program=typedImport.program;
    const auto emission=program.emitCommandFile();
    save("v21w-generated.cmd",emission.source);
    {
        const auto again=importProgramText(emission.source,{});
        QString difference;
        check(again.valid && sameProgram(again.program,program,&difference) && sourceOnly(again.program)==0,
              "the generated text imports back as the same program with no source-only block or node"+
              (difference.isEmpty()?QString():" ("+difference+")"));
        QList<Diagnostic> problems;
        const auto loaded=ProgramDocument::deserialize(program.serialize(),&problems);
        check(loaded && loaded->emitCommandFile().source==emission.source,
              "Author JSON keeps every attribute index, quantity name and fix block (the reloaded program emits the "
              "same bytes)");
    }
    const auto firstHistory=shell.historyRecords.size();
    const auto runStart=active.stdoutBytes.size();
    const int activeDiagnostics=active.diagnostics.size();
    {
        QString why;
        check(IdePort::runScript(shell,evidence("v21w-generated.cmd"),180000,nullptr,&why),
              "the Editor's Run script sends the generated program to the active simulation and it finishes "+why);
    }
    QTest::qWait(300);
    const auto guiBytes=active.stdoutBytes.mid(runStart);
    save("gui-run-stdout.txt",guiBytes);
    bool runErrors=false;
    for(int i=activeDiagnostics;i<active.diagnostics.size();++i) runErrors|=active.diagnostics[i].severity=="error";
    Engine probe(nullptr);
    probe.launch(engineExecutable,root.absoluteFilePath(probeModel),root.absolutePath());
    check(wait([&] { return (probe.ready && probe.haveState) || probe.failed || probe.finished; }) &&
          probe.ready && !probe.failed,"a separate real engine loads the probe model");
    check(verifyOutputBarrier(probe),"independent startup stdout drained before comparison");
    const auto probeStart=probe.stdoutBytes.size();
    const int diagnosticsBefore=probe.diagnostics.size();
    const bool probeOk=probe.submit("read "+Actions::quoteString(evidence("v21w-handwritten.cmd"))) &&
        wait([&] { return probe.busy() || probe.stdoutBytes.size()>probeStart; },10000) &&
        wait([&] { return probe.ready && !probe.busy(); },180000);
    QTest::qWait(300);
    const auto handBytes=probe.stdoutBytes.mid(probeStart);
    save("handwritten-run-stdout.txt",handBytes);
    QStringList handCodes;
    for(int i=diagnosticsBefore;i<probe.diagnostics.size();++i)
        if(probe.diagnostics[i].severity=="error") handCodes<<probe.diagnostics[i].code;
    const auto guiOutput=results(withoutHistoryDumps(shell,guiBytes,firstHistory),emission.source),handOutput=results(handBytes,handwritten);
    {
        QFile table(evidence("output-compare.txt"));
        table.open(QIODevice::WriteOnly|QIODevice::Text);
        QTextStream compare(&table);
        compare<<"# generated program in the active engine || handwritten file in a separate engine\n";
        for(int i=0;i<qMax(guiOutput.size(),handOutput.size());++i)
            compare<<(guiOutput.value(i)==handOutput.value(i)?"= ":"! ")<<guiOutput.value(i)<<"  ||  "
                   <<handOutput.value(i)<<'\n';
    }
    log<<"output lines generated "<<guiOutput.size()<<" handwritten "<<handOutput.size()<<'\n';
    for(const auto &l: guiOutput) if(l.startsWith("21w")) log<<"  "<<l<<'\n';
    check(probeOk && !runErrors && handCodes.isEmpty() && guiOutput.size()>=6 && guiOutput==handOutput,
          QString("the generated program in the active engine and the handwritten file in a separate real engine "
                  "print the same %1 lines in the same order, energies to 17 digits, with no engine error")
              .arg(guiOutput.size()));
    {
        const auto values=guiOutput.filter(QRegularExpression("^21w values ")).value(0).split(' ');
        const auto quantities=guiOutput.filter(QRegularExpression("^21w quantities ")).value(0).split(' ');
        const auto made=guiOutput.filter(QRegularExpression("^21w new ")).value(0).split(' ');
        const auto pfixed=guiOutput.filter(QRegularExpression("^21w pfixed ")).value(0);
        log<<"values "<<values.join(' ')<<" | quantities "<<quantities.join(' ')<<" | new "<<made.join(' ')<<'\n';
        // vx 2, vn[2] 3, vn[3] 20 (vertex 2), vn[1] x+1 = 1, fx 7, color red (4), vertex 1 of facet 2 vx 5,
        // density 2, edge 2's ex 4; qq over edges 2 and 3 (length 2), one vertex on the constraint, one fixed facet.
        // The datafile's six quadrilaterals are triangulated on reading (14
        // vertices, 36 edges), so the new vertex and edge are 15 and 37.
        check(values==QStringList({"21w","values","2","3","20","1","7","4","5","2","4"}) &&
              quantities.value(2)=="2" && quantities.value(3)=="1" && quantities.value(4)=="1" &&
              made.value(2)=="15" && made.value(3)=="37" && pfixed=="21w pfixed 1",
              "effects: the extra attributes hold the set and assigned values (vx 2, vn[2] 3, vn[3] 20, vn[1] "
              "x+1, fx[1][2] 7, vertex 1 of facet 2 vx 5, edge 2 ex 4), facet 2 is red and fixed, facet 3's "
              "tension is 2; qq (info_only edge_length) sums edges 2 and 3 (2); one vertex stays on constraint 1; pp "
              "is fixed; new_vertex and new_edge return vertex 15 and edge 37");
    }
    {
        const auto gen=native("cli-generated",root.absoluteFilePath(probeModel),
                              "read \""+evidence("v21w-generated.cmd").toUtf8()+"\"\n");
        const auto hand=native("cli-handwritten",root.absoluteFilePath(probeModel),
                               "read \""+evidence("v21w-handwritten.cmd").toUtf8()+"\"\n");
        const auto g=results(gen.toUtf8(),emission.source),h=results(hand.toUtf8(),handwritten);
        check(errors(gen).isEmpty() && errors(hand).isEmpty() && g==h && g.filter(QRegularExpression("^21w ")).size()==5,

              QString("the native CLI prints the same %1 lines for the generated and the handwritten file, with no "
                      "error").arg(g.size()));
    }

    // ---- 5. invalid forms are explained as the engine refuses them ------------------------------
    {
        int verified=0;
        for(const QString flag: {"axial_point","tetra_point","triple_point","no_transform",
                                 "no_hessian_normal","centerofmass"})
            for(const QString owner: {"vertex","edge","facet","body","facetedge"}) {
                const QString set="set "+owner+" "+flag+" where id == 1";
                QString reason;
                if(flag=="centerofmass" && owner!="body") {
                    check(!verdict(set,probeSymbols(),"soapfilm",&reason) && reason.contains("storage") &&
                          !verdict("un"+set,probeSymbols(),"soapfilm",&reason) && reason.contains("5881"),
                          "protect body storage for "+owner);
                    continue;
                }
                if(flag=="no_transform" && owner!="edge" && owner!="facet") {
                    const auto out=native(owner+"-"+flag,root.filePath("fe/cube.fe"),set.toUtf8()+"\n");
                    check(!verdict(set,probeSymbols(),"soapfilm",&reason) && reason.contains("3033") &&
                          errors(out)==QStringList({"3033"}),"reject no_transform on "+owner);
                    continue;
                }
                const QString read="\nprintf \"point %d %d %d %d %d %d\\n\", "+owner+"[1]."+flag+
                    ", vertex_count, edge_count, facet_count, body_count, facetedge_count\n";
                const auto out=native(owner+"-"+flag,root.filePath("fe/cube.fe"),
                                      (set+read+"un"+set+read).toUtf8());
                const auto values=outputLines(out.toUtf8()).filter(QRegularExpression("^point "));
                verified+=verdict(set,probeSymbols(),"soapfilm",&reason) && errors(out).isEmpty() &&
                          values==QStringList({"point 1 14 36 24 1 72","point 0 14 36 24 1 72"});
            }
        check(verified==23,QString("flags set and clear with unchanged element counts (%1/23)").arg(verified));

        struct Case { QString name,text,code; QString model; };
        const QList<Case> cases={
            {"color of a vertex","set vertex color red where id == 1","1487","probe"},
            {"unset of a value","unset facet color","3988","probe"},
            {"a flag assigned","vertex[1].fixed := 1","3574","probe"},
            {"boundary assigned","vertex[1].boundary := 1","2033","probe"},
            {"assign triple_point","vertex[1].triple_point := 1","3574","probe"},
            {"extra attribute of another type","set edge vx 2","1479","probe"},
            {"indexed extra of another type","edge[1].vn[2] := 1","3678","probe"},
            {"t1_edgeswap outside the string model","t1_edgeswap edge where id == 1","3910","probe"},
            {"pop_tri_to_edge of an edge","pop_tri_to_edge edge where id == 1","2804","probe"},
            {"fix a method instance","fix mm","2398","probe"}};
        int explained=0;
        for(const auto &c: cases) {
            QString reason;
            const bool accepted=verdict(c.text,probeSymbols(),"soapfilm",&reason);
            const auto out=native("invalid-"+QString(c.name).replace(' ','-'),root.absoluteFilePath(probeModel),
                                  c.text.toUtf8()+"\n");
            const bool engine=errors(out).contains(c.code);
            log<<"invalid "<<c.name<<": author "<<(accepted?QString("accepted"):reason)<<" | engine "
               <<errors(out).join(',')<<'\n';
            explained+=!accepted && (reason.contains(c.code) || reason.contains("kept as text")) && engine;
        }
        check(explained==cases.size(),
              QString("invalid mutations are explained before any engine with the engine's own error, and the engine "
                      "refuses each: color of a vertex 1487, unset of a valued attribute 3988, a flag assigned 3574, "
                      "boundary assigned 2033, assign triple_point 3574, an extra attribute of another type 1479 / 3678, "
                      "t1_edgeswap outside the string model 3910, pop_tri_to_edge of an edge 2804, fix of a method "
                      "instance 2398 (%1/%2)").arg(explained).arg(cases.size()));
        // Two forms end the CLI (measured): the author refuses both.
        QString crash,graphics;
        const bool crashAccepted=verdict("set vertex vn[2] 2 where id == 1",probeSymbols(),"soapfilm",&crash);
        const bool showAccepted=verdict("show edges where id == 1",probeSymbols(),"soapfilm",&graphics);
        log<<"refused crashes: "<<crash<<" | "<<graphics<<'\n';
        check(!crashAccepted && crash.contains("ends") && !showAccepted,
              "set of an indexed extra attribute with a where clause (the CLI exits, measured) and show element_gen "
              "(the graphics prompt reads the next line) are refused with the reason");
    }

    // ---- 6. an Editor edit of imported text changes only its bytes --------------------------------
    {
        const auto original=readFile("fe/quadbbox.cmd");
        const auto copy=evidence("quadbbox-edited-editor.cmd");
        save("quadbbox-edited-editor.cmd",original);
        QString why;
        const int doc=IdePort::open(shell,copy,&why);
        auto *ws=shell.editorWorkspace;
        Ide::FeEditor *ed=ws?ws->editorAt(doc):nullptr;
        const bool opened=ed && IdePort::bytes(shell,doc)==original;
        auto handEdited=original;
        const int at=handEdited.indexOf("ebox[2*ii-1]  v1");
        if(at>=0) handEdited.replace(at,QByteArray("ebox[2*ii-1]  v1").size(),"ebox[2*ii-1+0]  v1");
        bool edited=false;
        if(ed) {
            const qsizetype where=ed->text().indexOf("ebox[2*ii-1]  v1");
            edited=where>=0 && ed->applyTextEdits({Ide::TextEdit{where+11,where+11,"+0"}}) && ws->save(doc,&why);
        }
        save("quadbbox-edited-handwritten.cmd",handEdited);
        check(opened && edited && readFile(copy)==handEdited && at>=0,
              "fe/quadbbox.cmd opens in the Editor with its exact bytes; typing +0 after the first ebox index "
              "(2*ii-1 to 2*ii-1+0) changes only those bytes: the saved text equals a hand-edited copy byte for byte "+why);
        const auto gen=native("quadbbox-edited-cli-editor",root.filePath("fe/cube.fe"),
                              "read \""+copy.toUtf8()+"\"\nprint eboxes\n");
        const auto hand=native("quadbbox-edited-cli-handwritten",root.filePath("fe/cube.fe"),
                               "read \""+evidence("quadbbox-edited-handwritten.cmd").toUtf8()+"\"\nprint eboxes\n");
        check(errors(gen).isEmpty() && outputLines(gen.toUtf8())==outputLines(hand.toUtf8()),
              "the edited text reads in the CLI like the hand-edited copy (the engine reprints eboxes the same), "
              "with no error");
    }

    // ---- 7. local manual topics ---------------------------------------------------------------------
    {
        // The Editor's hover and F1 read these topics (plan 5.5).
        const auto &manual=shell.editorWorkspace->manualIndex();
        QStringList found,missing;
        for(const auto &[file,anchor]: std::initializer_list<std::pair<const char *,const char *>>{
                {"commands.htm","set"},{"commands.htm","unset"},{"commands.htm","fix"},
                {"elements.htm","extra attributes"},{"commands.htm","generators"},{"commands.htm","new_vertex"}}) {
            const Ide::Topic *topic=manual.topic(file,anchor);
            if(!topic) topic=manual.find(anchor);        // an anchor of that name in another page
            (topic?found:missing)<<(topic?topic->file+"#"+topic->anchor:QString(file)+"#"+anchor);
        }
        check(missing.isEmpty(),"the manual index the Editor's hover and F1 use has "+found.join(", ")+
              (missing.isEmpty()?QString():"; missing: "+missing.join(", ")));
        const auto coverage=QString::fromUtf8(readFile("gui/authoring/coverage.csv"));
        const auto line=coverage.section(QRegularExpression("\\n"+QRegularExpression::escape(row)+","),1,1)
                            .section('\n',0,0);
        check(line.contains(",implemented_21w,") || line.contains(",implemented_ide,"),
              "program.element_ops is implemented in gui/authoring/coverage.csv");
    }
    IdePort::leave(shell);

    log<<"checks "<<count<<'\n'<<(passed?"RESULT PASS":"RESULT FAIL")<<'\n';
    return passed?0:1;
}
