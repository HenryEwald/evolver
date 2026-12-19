// 21v gate: selectors and aggregates.
//
// The measured subelement, facetedge and simplex iterator rules
// (planning/gui/validation/21v-selectors/engine-rules.txt, from the native
// CLI) agree with the author's tables.  The ten sample programs V14 found
// refused at an indexed subelement generator import, keep their bytes, and
// their canonical text reads back as the same program and reads in the CLI
// exactly like the handwritten file; the sample corpus and the V10a fixtures
// have no source-only block or node for program.selectors or
// expr.aggregate.  A program typed in the Editor (D-238 Task 34,
// ide-port-selectors; the Program and Expression docks are removed) (facetedge generators and subelements, paths from an indexed element and
// from an enclosing element, a path attribute assignment and set, a named
// single element, histogram and loghistogram over paths and facetedges,
// aggregates over relative and indexed generators) runs with Run script in the
// active engine exactly like a handwritten file in a separate real engine and
// in the CLI.  Invalid forms are explained before any engine, as the engine
// refuses them; a step edit of imported text in the Editor changes only its
// bytes; each form has a manual topic.
#include "authoring/expression.h"
#include "commandhistory.h"
#include "authoring/programdocument.h"
#include "verify_historyoutput.h"
#include "authoring/programsource.h"
#include "actions.h"
#include "engine.h"
#include "verify_ideport.h"
#include "ide/editorworkspace.h"
#include "ide/feeditor.h"
#include "ide/manualindex.h"
#include "ide/problemsmodel.h"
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

// Aggregates in an expression tree that run through an element (21v).
int originAggregates(const Expr &e)
{
    int n=e.kind==Kind::Aggregate && e.hasOrigin;
    for(const auto &child: e.children) n+=originAggregates(child);
    return n;
}

const QStringList rows={"program.selectors","expr.aggregate"};

}

int verifyIdePortSelectors(Shell &shell,Engine &active,const QString &engineExecutable,const QString &directory)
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
    // Program blocks or expression nodes kept as source text for this card's rows.
    auto sourceOnly=[&](const ProgramDocument &program,QStringList *where=nullptr) {
        int n=0;
        QVector<const Statement *> all;
        collect(program.statements,all);
        for(const auto *s: all)
            if(s->kind==Statement::Kind::Opaque && rows.contains(s->coverage)) {
                ++n; if(where) *where<<s->coverage+": "+s->text.left(60);
            }
        const auto strings=program.stringVariables();
        for(const auto &field: program.expressionFields()) {
            if(field.statement->kind==Statement::Kind::Opaque) continue;
            Context context; context.allowUnknownSymbols=true;
            context.elements=field.elements; context.strings=strings;
            const auto parsed=parse(field.text,context);
            if(!parsed.expr) continue;
            for(const auto &row: opaqueCoverage(*parsed.expr))
                if(rows.contains(row)) { ++n; if(where) *where<<row+": "+field.text.left(60); }
        }
        return n;
    };

    // ---- 0. prerequisite and the active simulation ------------------------------------------
    check(readFile("planning/gui/validation/21u-metricview/checks.txt").contains("RESULT PASS"),
          "21u prerequisite gate recorded RESULT PASS");
    check(wait([&] { return active.ready && active.haveState; }),"active simulation reaches a ready boundary");
    check(shell.loadedModelPath.endsWith("fe/cube.fe"),"the active simulation loaded fe/cube.fe");

    // ---- 1. grammar and measured rules --------------------------------------------------------
    const auto yac=QString::fromLatin1(readFile("src/command.yac"));
    check(yac.contains("single: singlep  eltype '[' rexpr ']'") && yac.contains("multiple: singlep eltype") &&
          yac.contains("element_gen: single NEWIDENT_") && yac.contains("eltype: FACETEDGES_") &&
          yac.contains("histotype : HISTOGRAM_") && yac.contains("aggregate : SUM_"),
          "src/command.yac: element_gen is single or multiple with an optional name; single includes the indexed "
          "subelement singlep eltype[rexpr] (any depth), multiple the unindexed singlep eltype; facetedges are an "
          "eltype; histogram, loghistogram and the aggregates take an element_gen");
    const auto rules=QString::fromUtf8(readFile("planning/gui/validation/21v-selectors/engine-rules.txt"));
    int pairs=0,agree=0; QStringList disagree;
    static const QRegularExpression pairLine(
        "^(fe/\\S+): foreach (\\w+)(?: pp where id == 1 do foreach pp|\\[1\\])\\.(\\w+) cc do print cc\\.id => "
        "(ok|ERROR (\\d+))");
    static const QRegularExpression verbLine("^fe/cube\\.fe: (\\w+) facetedge where id == 1 => (ok|ERROR (\\d+))");
    static const QRegularExpression setLine("^fe/cube\\.fe: set facetedge (\\w+)[^=]* where id == 1 => (ok|ERROR (\\d+))");
    static const QRegularExpression testLine(
        "^fe/q?mound\\.fe: print count\\((\\w+) where (\\w+ \\w+), 1\\) => (ok|\\?|ERROR (\\d+))");
    for(const auto &line: rules.split('\n')) {
        const auto l=line.trimmed();
        if(const auto m=pairLine.match(l); m.hasMatch()) {
            ++pairs;
            const auto problem=subelementProblem(m.captured(2),m.captured(3),m.captured(1).contains("simplex"));
            const bool ok=m.captured(4)=="ok"?problem.isEmpty():problem.contains("engine error "+m.captured(5));
            agree+=ok; if(!ok) disagree<<l+" | "+problem;
        } else if(const auto v=verbLine.match(l); v.hasMatch()) {
            ++pairs;
            const auto *info=findElementVerb(v.captured(1));
            const bool ok=info && (v.captured(2)=="ok")==info->elements.contains("facetedge") &&
                          (v.captured(2)=="ok" || info->code==v.captured(3));
            agree+=ok; if(!ok) disagree<<l;
        } else if(const auto t=testLine.match(l); t.hasMatch()) {
            // A membership test in a where predicate: the author's check of
            // the same text (qmound.fe declares quantity vol).
            ++pairs;
            Context context; context.quantities={"vol"};
            const auto parsed=parse("count("+t.captured(1)+" where "+t.captured(2)+", 1)",context);
            QString found;
            if(parsed.expr)
                for(const auto &d: validate(*parsed.expr,context))
                    if(d.severity==Diagnostic::Error) { found=d.message; break; }
            const bool ok=parsed.expr && (t.captured(3)=="ok"?found.isEmpty():
                          t.captured(3)=="?"?found.contains("crashes"):found.contains("engine error "+t.captured(4)));
            agree+=ok; if(!ok) disagree<<l+" | "+found;
        } else if(const auto a=setLine.match(l); a.hasMatch()) {
            ++pairs;
            const auto *info=findElementAttribute(a.captured(1));
            const bool ok=info && (a.captured(2)=="ok")==info->elements.contains("facetedge") &&
                          (a.captured(2)=="ok" || info->code==a.captured(3));
            agree+=ok; if(!ok) disagree<<l;
        }
    }
    for(const auto &d: disagree) log<<"  rule disagrees: "<<d<<'\n';
    check(pairs>=100 && agree==pairs,
          QString("the author's subelement, facetedge operation and facetedge attribute tables agree with every "
                  "measured CLI line (%1/%2): pairs on fe/cube.fe as name.type and type[1].type, the simplex limits "
                  "1402/1404/1405/1407/1408 on fe/simplex3.fe, the 'not yet' pairs 1214-1217 the V10 table "
                  "allowed, and the where-predicate membership tests on_constraint, hit_constraint, on_boundary and "
                  "on_quantity for every element type (1272-1274; a facetedge on_quantity ends the CLI)").arg(agree).arg(pairs));

    // ---- 2. the ten sample programs V14 found refused ---------------------------------------
    const QStringList refused={"fe/dirichlet_to_disk.cmd","fe/fourier.cmd","fe/gaussequi.cmd","fe/order.cmd",
                               "fe/orderdmp.cmd","fe/orderlis.cmd","fe/povrays.cmd","fe/slicer.cmd",
                               "fe/wetfoam2.cmd","fe/sphere.fe#read"};
    int imported=0,kept=0,readBack=0,clean=0,paths=0,origins=0,cliSame=0;
    QStringList notes;
    for(const auto &name: refused) {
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
        QString first;
        for(const auto &d: result.diagnostics) if(d.severity==Diagnostic::Error) { first=d.message; break; }
        imported+=result.valid;
        kept+=result.valid && result.emission.source==bytes;
        QStringList where;
        const int own=result.valid?sourceOnly(result.program,&where):-1;
        clean+=own==0;
        QVector<const Statement *> all;
        collect(result.program.statements,all);
        int p=0,o=0;
        for(const auto *s: all) p+=s->selector.source==ElementSelector::Source::Path;
        for(const auto &field: result.program.expressionFields()) {
            Context context; context.allowUnknownSymbols=true; context.elements=field.elements;
            if(const auto parsed=parse(field.text,context); parsed.expr) o+=originAggregates(*parsed.expr);
        }
        paths+=p; origins+=o;
        // The canonical text: a command file, or the model with the canonical read section.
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
        // The CLI reads the handwritten and the canonical text alike: the
        // engine's own reprint (print <name>) of every command and procedure
        // it defined, after `list procedures` named them.
        auto listing=[&](const QString &tag,const QString &datafile,const QByteArray &read) {
            const auto names=native(tag+"-names",datafile,read+"print \"21v-listing\"\nlist procedures\n");
            QStringList defined;
            static const QRegularExpression procedure("^procedure (\\w+)|^function \\w+ (\\w+)");
            const auto after=names.mid(names.indexOf("21v-listing"));
            for(auto line: after.split('\n')) {
                line=line.trimmed();
                while(line.startsWith("Enter command:")) line=line.mid(14).trimmed();
                const auto m=procedure.match(line);
                if(m.hasMatch()) defined<<(m.captured(1).isEmpty()?m.captured(2):m.captured(1));
            }
            QByteArray prints=read+"print \"21v-listing\"\n";
            for(const auto &name: defined) prints+="print "+name.toUtf8()+"\n";
            const auto out=native(tag,datafile,prints);
            QStringList lines=outputLines(out.mid(out.indexOf("21v-listing")).toUtf8());
            return qMakePair(defined,QPair<QStringList,QStringList>(lines,errors(names)+errors(out)));
        };
        const auto hand=readSection?listing(safe+"-handwritten",root.filePath(file),QByteArray()):
            listing(safe+"-handwritten",root.filePath("fe/cube.fe"),"read \""+root.filePath(file).toUtf8()+"\"\n");
        const auto gen=readSection?listing(safe+"-generated",evidence(safe+"-canonical.fe"),QByteArray()):
            listing(safe+"-generated",root.filePath("fe/cube.fe"),
                    "read \""+evidence(safe+"-canonical.cmd").toUtf8()+"\"\n");
        const auto &h=hand.second.first,&g=gen.second.first;
        const bool cli=hand.second.second.isEmpty() && gen.second.second.isEmpty() && flat(h)==flat(g) &&
                       hand.first==gen.first && !hand.first.isEmpty();
        if(!cli)
            for(int i=0;i<qMax(h.size(),g.size());++i)
                if(h.value(i)!=g.value(i)) { log<<"    first difference: "<<h.value(i)<<" || "<<g.value(i)<<'\n'; break; }
        cliSame+=cli;
        log<<name<<": valid "<<result.valid<<" bytes kept "<<(result.emission.source==bytes)<<" blocks "<<all.size()
           <<" paths "<<p<<" origin aggregates "<<o<<" own source-only "<<own<<" canonical reads back "<<same
           <<(difference.isEmpty()?QString():" ("+difference+")")<<" cli same "<<cli
           <<" ("<<hand.first.size()<<" definitions, "<<h.size()<<" reprinted lines)"
           <<(first.isEmpty()?QString():" first error: "+first)<<'\n';
        for(const auto &w: where) log<<"    source-only "<<w<<'\n';
        if(!cli) notes<<name;
    }
    check(imported==refused.size() && kept==refused.size(),
          QString("the ten sample programs V14 found refused at an indexed subelement generator import as valid "
                  "text and keep their bytes (%1/%2 valid, %3 lossless)").arg(imported).arg(refused.size()).arg(kept));
    check(clean==refused.size() && paths>=25 && origins>=5,
          QString("none of them keeps a program.selectors or expr.aggregate block or node: %1 subelement paths "
                  "and %2 aggregates over an element's subelements are typed (%3/%4 clean)")
              .arg(paths).arg(origins).arg(clean).arg(refused.size()));
    check(readBack==refused.size(),
          QString("each one's canonical text reads back as the same program (%1/%2)").arg(readBack).arg(refused.size()));
    check(cliSame==refused.size(),
          QString("the native CLI defines the same commands and procedures from each canonical text as from the "
                  "handwritten file and reprints each one identically up to the braces the canonical text puts around "
                  "every body (list procedures, then print <name>: the engine's own parse), with no error (%1/%2)%3")
              .arg(cliSame).arg(refused.size()).arg(notes.isEmpty()?QString():": differs for "+notes.join(", ")));
    {
        int still=0;
        for(const auto &name: {"fe/rotate.cmd","fe/slice2.cmd"}) {
            const auto result=importProgramText(readFile(name),{});
            bool code=false;
            for(const auto &d: result.diagnostics) code|=d.code=="2624";
            still+=!result.valid && code;
        }
        check(still==2,"fe/rotate.cmd and fe/slice2.cmd stay refused with the engine's own error 2624");
    }

    // ---- 3. the sample corpus and the V10a fixtures ---------------------------------------------
    {
        QStringList sources;
        for(const auto &name: QDir(root.filePath("fe")).entryList({"*.cmd"},QDir::Files,QDir::Name)) sources<<"fe/"+name;
        for(const auto &name: QDir(root.filePath("fe")).entryList({"*.fe"},QDir::Files,QDir::Name))
            sources<<"fe/"+name+"#read";
        int total=0,valid=0,own=0,facetedges=0,histograms=0,subelements=0;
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
                facetedges+=s->selector.element=="facetedge" && s->kind!=Statement::Kind::Opaque;
                histograms+=(s->kind==Statement::Kind::ElementVerb && s->verb.endsWith("histogram")) ||
                            (s->kind==Statement::Kind::Action && s->actionId=="analysis.histogram");
                subelements+=s->selector.source==ElementSelector::Source::Path ||
                             s->selector.source==ElementSelector::Source::Relative;
            }
        }
        for(const auto &w: where) log<<"  corpus source-only "<<w<<'\n';
        log<<"corpus: "<<total<<" sources, "<<valid<<" valid; not valid: "<<invalid.join(", ")<<'\n';
        check(own==0 && invalid==QStringList({"fe/rotate.cmd","fe/slice2.cmd"}),
              QString("the sample corpus (%1 command files and read sections, %2 valid; only rotate.cmd and slice2.cmd "
                      "refused, as the engine refuses them) has no source-only block or node for program.selectors or "
                      "expr.aggregate; %3 relative or path generators, %4 histograms")
                  .arg(total).arg(valid).arg(subelements).arg(histograms));
        Q_UNUSED(facetedges);
        int fixtureOwn=0,fixtureValid=0;
        const QStringList fixtures={"fe/equi.cmd","fe/rewrap.cmd",
                                    "planning/gui/fixtures/authoring/v10-control-handwritten.cmd"};
        for(const auto &f: fixtures) {
            const auto result=importProgramText(readFile(f),{});
            fixtureValid+=result.valid;
            QStringList here;
            fixtureOwn+=result.valid?sourceOnly(result.program,&here):1;
            for(const auto &w: here) log<<"  fixture source-only "<<f<<" "<<w<<'\n';
        }
        check(fixtureValid==fixtures.size() && fixtureOwn==0,
              "the V10a fixtures of both rows (fe/equi.cmd, fe/rewrap.cmd, v10-control-handwritten.cmd) import with no "
              "source-only block or node for these rows");
    }

    // ---- 4. the program typed in the Editor ------------------------------------------------------
    // D-238 Task 34: the Program and Expression docks are removed. The
    // program their widgets built (facetedge generators and subelements,
    // paths from an indexed and from an enclosing element, a path assignment
    // and set, a named single element, aggregates, histograms) is typed in the
    // Editor and run with Run script.
    shell.autosaveEnabled=false;
    shell.confirmDiscard=[](const QString &) { return true; };
    auto *ws=IdePort::enter(shell);
    check(ws!=nullptr,"the Editor workspace is shown");
    const QByteArray typedProgram=
        "foreach facetedge fe where fe.id <= 3 do {\n"
        "    printf \"21v fe %d %d %d\\n\", fe.id, fe.edge[1].id, fe.facet[1].id\n"
        "}\n"
        "foreach edge[1].vertex[2].edge ee do {\n"
        "    printf \"21v path %d\\n\", ee.id\n"
        "}\n"
        "foreach facet ff where ff.id <= 2 do {\n"
        "    foreach ff.vertex[1].edge fe2 do {\n"
        "        printf \"21v rel %d %d\\n\", ff.id, fe2.id\n"
        "    }\n"
        "}\n"
        "foreach vertex[3] vv do {\n"
        "    printf \"21v single %g %g\\n\", x, vv.x\n"
        "}\n"
        "edge[3].vertex[2].z := 1.02\n"
        "set edge[1].vertex fixed\n"
        "printf \"21v fixed %d %.17g\\n\", count(vertex where fixed, 1), vertex[4].z\n"
        "print sum(edge[1].vertices, x)\n"
        "print max(edge[1].vertex[2].facets, area)\n"
        "foreach facet ff2 where ff2.id == 1 do {\n"
        "    print sum(ff2.vertex[1].edges, length)\n"
        "}\n"
        "histogram(edge[1].vertex[2].edge ee3, ee3.length)\n"
        "loghistogram(facetedge where id < 5,id)\n"
        "list facetedge where id == 2\n"
        "printf \"21v end %.17g\\n\", total_energy\n";
    const QString programPath=evidence("v21v-generated.cmd");
    save("v21v-generated.cmd",QByteArray());
    QString why;
    const int programDoc=ws?IdePort::open(shell,programPath,&why):-1;
    Ide::FeEditor *programEditor=programDoc>=0?ws->editorAt(programDoc):nullptr;
    const bool typed=programEditor && programEditor->applyTextEdits({Ide::TextEdit{0,0,QString::fromUtf8(typedProgram)}}) &&
                     ws->save(programDoc,&why) && readFile(programPath).replace("\r\n","\n")==typedProgram;
    const auto typedImport=importProgramText(typedProgram,{});
    const auto &program=typedImport.program;
    {
        const Statement *path=nullptr,*ff=nullptr,*rel=nullptr,*assign=nullptr,*hist=nullptr,*single=nullptr;
        for(const auto &s: program.statements) {
            if(s.kind==Statement::Kind::Foreach && s.selector.binding=="ee") path=&s;
            if(s.kind==Statement::Kind::Foreach && s.selector.binding=="ff") { ff=&s; if(!s.body.isEmpty()) rel=&s.body.first(); }
            if(s.kind==Statement::Kind::Foreach && s.selector.binding=="vv") single=&s;
            if(s.kind==Statement::Kind::ElementVerb && s.selector.binding=="ee3") hist=&s;
            if(!assign && s.selector.single() && s.kind!=Statement::Kind::Foreach) assign=&s;
        }
        check(typed && typedImport.valid && sourceOnly(program)==0 && path &&
              path->selector.source==ElementSelector::Source::Path && path->selector.parent.isEmpty() &&
              path->selector.steps.size()==3 && ff && rel && rel->selector.parent==ff->authorId &&
              rel->selector.source==ElementSelector::Source::Path && assign && single && hist,
              "the program typed in the Editor imports typed with no source-only block: the path blocks with their "
              "steps and indexes, the relative path bound to its enclosing foreach, the assignment's path naming one "
              "element, the named single vertex and the histogram's element ee3 "+why);
        const auto diagnostics=program.validate({},{},"soapfilm");
        for(const auto &d: diagnostics)
            log<<"program_diagnostic "<<(d.severity==Diagnostic::Error?"error ":"warning ")<<d.code<<" block "
               <<program.label(d.authorId)<<": "<<d.message<<'\n';
        check(!ProgramDocument::hasErrors(diagnostics),"the program validates with no errors");
    }

    // ---- 5. generated and handwritten text run alike ------------------------------------------
    const auto emission=program.emitCommandFile();
    {
        const auto again=importProgramText(emission.source,{});
        QString difference;
        check(again.valid && sameProgram(again.program,program,&difference) && sourceOnly(again.program)==0,
              "the canonical text imports back as the same program with no source-only block or node"+
              (difference.isEmpty()?QString():" ("+difference+")"));
        const auto json=program.serialize();
        QList<Diagnostic> problems;
        const auto loaded=ProgramDocument::deserialize(json,&problems);
        check(loaded && loaded->emitCommandFile().source==emission.source,
              "Author JSON keeps every path step, facetedge generator and histogram value (the reloaded program "
              "emits the same bytes)");
    }
    const QByteArray handwritten=
        "// 21v handwritten reference: the same program written by hand.\n"
        "foreach facetedge fe where fe.id <= 3 do\n"
        "  printf \"21v fe %d %d %d\\n\", fe.id, fe.edge[1].id, fe.facet[1].id;\n"
        "foreach edge[1].vertex[2].edge ee do printf \"21v path %d\\n\", ee.id;\n"
        "foreach facet ff where ff.id <= 2 do\n"
        "{ foreach ff.vertex[1].edge fe2 do printf \"21v rel %d %d\\n\", ff.id, fe2.id; }\n"
        "foreach vertex[3] vv do printf \"21v single %g %g\\n\", x, vv.x;\n"
        "edge[3].vertex[2].z := 1.02\n"
        "set edge[1].vertex fixed\n"
        "printf \"21v fixed %d %.17g\\n\", count(vertex where fixed, 1), vertex[4].z\n"
        "print sum(edge[1].vertex, x)\n"
        "print max(edge[1].vertex[2].facet, area)\n"
        "foreach facet ff2 where ff2.id == 1 do print sum(ff2.vertex[1].edge, length)\n"
        "histogram(edge[1].vertex[2].edge ee3, ee3.length)\n"
        "loghistogram(facetedge where id < 5, id)\n"
        "list facetedge where id == 2\n"
        "printf \"21v end %.17g\\n\", total_energy\n";
    save("v21v-handwritten.cmd",handwritten);
    const auto firstHistory=shell.historyRecords.size();
    const auto runStart=active.stdoutBytes.size();
    check(IdePort::runScript(shell,programPath,180000,nullptr,&why),
          "Run script sends the Editor's program to the active simulation and it finishes "+why);
    QTest::qWait(300);
    const auto guiBytes=active.stdoutBytes.mid(runStart);
    save("gui-run-stdout.txt",guiBytes);
    bool runErrors=false;
    for(const auto &p: programDoc>=0?ws->problemsAt(programDoc):QVector<Ide::Problem>{})
        runErrors|=p.source==Ide::SourceSession && p.severity==Ide::LintError;
    Engine probe(nullptr);
    probe.launch(engineExecutable,root.filePath("fe/cube.fe"),root.absolutePath());
    check(wait([&] { return (probe.ready && probe.haveState) || probe.failed || probe.finished; }) &&
          probe.ready && !probe.failed,"a separate real engine loads fe/cube.fe");
    const auto probeStart=probe.stdoutBytes.size();
    const int diagnosticsBefore=probe.diagnostics.size();
    const bool probeOk=probe.submit("read "+Actions::quoteString(evidence("v21v-handwritten.cmd"))) &&
        wait([&] { return probe.busy() || probe.stdoutBytes.size()>probeStart; },10000) &&
        wait([&] { return probe.ready && !probe.busy(); },180000);
    QTest::qWait(300);
    const auto handBytes=probe.stdoutBytes.mid(probeStart);
    save("handwritten-run-stdout.txt",handBytes);
    QStringList handCodes;
    for(int i=diagnosticsBefore;i<probe.diagnostics.size();++i)
        if(probe.diagnostics[i].severity=="error") handCodes<<probe.diagnostics[i].code;
    const auto guiOutput=results(withoutHistoryDumps(shell,guiBytes,firstHistory),typedProgram),handOutput=results(handBytes,handwritten);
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
    for(const auto &l: guiOutput) if(l.startsWith("21v")) log<<"  "<<l<<'\n';
    check(probeOk && !runErrors && handCodes.isEmpty() && guiOutput.size()>=25 && guiOutput==handOutput,
          QString("the generated program in the active engine and the handwritten file in a separate real engine "
                  "print the same %1 lines in the same order (facetedges, paths, the named single element, the "
                  "path assignment and set, the aggregates, both histograms and the facetedge list), with no engine "
                  "error").arg(guiOutput.size()));
    {
        const auto fe=guiOutput.filter(QRegularExpression("^21v fe "));
        const auto path=guiOutput.filter(QRegularExpression("^21v path "));
        const auto rel=guiOutput.filter(QRegularExpression("^21v rel "));
        const auto single=guiOutput.filter(QRegularExpression("^21v single "));
        const auto fixed=guiOutput.filter(QRegularExpression("^21v fixed "));
        const bool histogramBins=guiBytes.contains("histogram") || guiOutput.filter(QRegularExpression("^\\s*[0-9.e+-]+ *- ")).size()>=10;
        log<<"histogram bins seen: "<<histogramBins<<'\n';
        check(fe.size()==3 && path.size()>=2 && rel.size()>=4 && single.size()==1 &&
              single.first().section(' ',2,2)==single.first().section(' ',3,3) &&
              fixed.size()==1 && fixed.first().startsWith("21v fixed 2 1.02"),
              "effects: three facetedges with their edge and facet, the edges at vertex 2 of edge 1, the edges at "
              "vertex 1 of facets 1 and 2, the single vertex 3's x read bare and by name alike, the two vertices of "
              "edge 1 fixed and vertex 2 of edge 3 moved to z 1.02");
    }
    // The CLI prints the same lines for both files.
    {
        const auto gen=native("cli-generated",root.filePath("fe/cube.fe"),
                              "read \""+evidence("v21v-generated.cmd").toUtf8()+"\"\n");
        const auto hand=native("cli-handwritten",root.filePath("fe/cube.fe"),
                               "read \""+evidence("v21v-handwritten.cmd").toUtf8()+"\"\n");
        const auto g=results(gen.toUtf8(),typedProgram),h=results(hand.toUtf8(),handwritten);
        check(errors(gen).isEmpty() && errors(hand).isEmpty() && g==h && g.filter(QRegularExpression("^21v ")).size()>=12,
              QString("the native CLI prints the same %1 lines for the generated and the handwritten file, with no "
                      "error").arg(g.size()));
    }

    // ---- 6. invalid forms are explained as the engine refuses them ------------------------------
    {
        struct Case { QString name,text,code; bool simplex; };
        const QList<Case> cases={
            {"vertex bodies","foreach vertex vv where id == 1 do foreach vv.body bb do print bb.id","1216",false},
            {"body edges","foreach body[1].edge ee do print ee.id","1215",false},
            {"facetedges of a facet","foreach facet[1].facetedge fx do print fx.id","3755",false},
            {"vertices of a facetedge","foreach facetedge fx where id == 1 do foreach fx.vertex vv do print vv.id",
             "3914",false},
            {"simplex facet edges","foreach facet ff where id == 1 do foreach ff.edge ee do print ee.id","1407",true},
            {"simplex edge facets","foreach edge[1].facet ff do print ff.id","1404",true},
            {"simplex vertex edges","foreach vertex vv where id == 1 do foreach vv.edge ee do print ee.id","1402",true}};
        int explained=0;
        for(const auto &c: cases) {
            const auto result=importProgramText(c.text.toUtf8(),{});
            bool found=false;
            for(const auto &d: result.program.validate({},{},c.simplex?"simplex":"soapfilm"))
                found|=d.severity==Diagnostic::Error && d.message.contains("engine error "+c.code);
            // The same text in the other representation is fine for the simplex-only limits.
            bool otherClean=true;
            if(c.simplex)
                for(const auto &d: result.program.validate({},{},"soapfilm"))
                    otherClean&=!(d.severity==Diagnostic::Error && d.message.contains("engine error "+c.code));
            const auto out=native("invalid-"+QString(c.name).replace(' ','-'),
                                  root.filePath(c.simplex?"fe/simplex3.fe":"fe/cube.fe"),c.text.toUtf8()+"\n");
            const bool engine=errors(out).contains(c.code);
            log<<"invalid "<<c.name<<": author "<<found<<" other model clean "<<otherClean<<" engine "
               <<errors(out).join(',')<<'\n';
            explained+=result.valid && found && otherClean && engine;
        }
        check(explained==cases.size(),
              QString("invalid subelement generators are explained before any engine with the engine's own error, "
                      "and the engine refuses each: vertex bodies 1216, body edges 1215, facetedges of a facet 3755, "
                      "vertices of a facetedge 3914, and in the simplex model only facet edges 1407, edge facets "
                      "1404, vertex edges 1402 (%1/%2)").arg(explained).arg(cases.size()));
        // A path that goes on after an unindexed step, or starts unindexed.
        const auto after=importProgramText("foreach edge[1].vertex.edge ee do print ee.id\n",{});
        const auto start=importProgramText("foreach edge.vertex vv do print vv.id\n",{});
        auto cites=[](const ProgramImport &r,const QString &code) {
            for(const auto &d: r.diagnostics) if(d.code==code) return true;
            return false;
        };
        const auto engineAfter=native("invalid-unindexed-step",root.filePath("fe/cube.fe"),
                                      "foreach edge[1].vertex.edge ee do print ee.id\n");
        const auto engineStart=native("invalid-unindexed-start",root.filePath("fe/cube.fe"),
                                      "foreach edge.vertex vv do print vv.id\n");
        check(!after.valid && cites(after,"3988") && !start.valid && cites(start,"3988") &&
              errors(engineAfter).contains("3988") && errors(engineStart).contains("3988"),
              "a path that goes on after a step without an index, or starts at an element type without one, is "
              "refused on import with the engine's error 3988, and the engine gives 3988 for both");
        const auto hist=importProgramText("histogram(edge ee)\n",{});
        check(!hist.valid,"a histogram without its value is refused on import (engine error 2402)");
    }

    // ---- 7. an Editor edit of imported text changes only its bytes ---------------------------------
    {
        const auto original=readFile("fe/order.cmd");
        save("order.cmd",original);
        const int doc=ws?IdePort::open(shell,evidence("order.cmd"),&why):-1;
        const bool opened=doc>=0 && IdePort::bytes(shell,doc)==original;
        const bool edited=opened && IdePort::patch(shell,doc,"foreach edge[e_id].vertex","foreach edge[e_id+0].vertex");
        auto handEdited=original;
        handEdited.replace("foreach edge[e_id].vertex","foreach edge[e_id+0].vertex");
        const auto editedBytes=IdePort::bytes(shell,doc);
        save("order-edited-generated.cmd",editedBytes);
        save("order-edited-handwritten.cmd",handEdited);
        const auto reread=importProgramText(editedBytes,{});
        check(edited && editedBytes==handEdited && original.count("foreach edge[e_id].vertex")==1 && reread.valid &&
              sourceOnly(reread.program)==0,
              "fe/order.cmd opens in the Editor; editing the first path step's index (edge[e_id].vertex to "
              "edge[e_id+0].vertex) is one edit that changes only that index's bytes: the text equals a hand-edited "
              "copy byte for byte and imports typed");
        if(doc>=0) ws->editorAt(doc)->setModified(false);
        const auto gen=native("order-edited-cli-generated",root.filePath("fe/cube.fe"),
                              "read \""+evidence("order-edited-generated.cmd").toUtf8()+"\"\n");
        const auto hand=native("order-edited-cli-handwritten",root.filePath("fe/cube.fe"),
                               "read \""+evidence("order-edited-handwritten.cmd").toUtf8()+"\"\n");
        check(errors(gen).isEmpty() && outputLines(gen.toUtf8())==outputLines(hand.toUtf8()),
              "the edited text reads in the CLI like the hand-edited copy, with no error");
    }

    // ---- 8. local manual topics ---------------------------------------------------------------------
    {
        check(ws && ws->manualIndex().topic("commands.htm","generators") &&
              ws->manualIndex().topic("commands.htm","histogram") &&
              ws->manualIndex().topic("syntax.htm","aggregate functions"),
              "the Editor's manual index has doc/commands.htm#generators and #histogram and doc/syntax.htm#aggregate "
              "functions");
        const auto coverage=QString::fromUtf8(readFile("gui/authoring/coverage.csv"));
        bool rowsDone=true;
        for(const auto &row: rows) {
            const auto line=coverage.section(QRegularExpression("\\n"+QRegularExpression::escape(row)+","),1,1)
                                .section('\n',0,0);
            rowsDone&=line.contains(",implemented_21v,") || line.contains(",implemented_ide,");
        }
        check(rowsDone,"program.selectors and expr.aggregate are implemented (implemented_21v, or implemented_ide "
                       "after Task 35) in gui/authoring/coverage.csv");
    }
    if(programEditor) programEditor->setModified(false);
    IdePort::leave(shell);

    log<<"checks "<<count<<'\n'<<(passed?"RESULT PASS":"RESULT FAIL")<<'\n';
    return passed?0:1;
}
