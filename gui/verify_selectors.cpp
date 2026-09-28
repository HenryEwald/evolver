// 21v gate: selectors and aggregates.
//
// The measured subelement, facetedge and simplex iterator rules
// (planning/gui/validation/21v-selectors/engine-rules.txt, from the native
// CLI) agree with the author's tables.  The ten sample programs V14 found
// refused at an indexed subelement generator import, keep their bytes, and
// their canonical text reads back as the same program and reads in the CLI
// exactly like the handwritten file; the sample corpus and the V10a fixtures
// have no source-only block or node for program.selectors or
// expr.aggregate.  A program built with the Program and Expression docks
// (facetedge generators and subelements, paths from an indexed element and
// from an enclosing element, a path attribute assignment and set, a named
// single element, histogram and loghistogram over paths and facetedges,
// aggregates over relative and indexed generators) runs in the active engine
// exactly like a handwritten file in a separate real engine and in the CLI.
// Invalid forms are explained before any engine, as the engine refuses them;
// a step edit of imported text changes only its bytes; each form has a local
// manual link.
#include "authoring/programdocument.h"
#include "authoring/programsource.h"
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

int verifySelectors(Shell &shell,Engine &active,const QString &engineExecutable,const QString &directory)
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
    // The native CLI on a datafile with commands; its whole output.
    auto native=[&](const QString &name,const QString &datafile,const QByteArray &commands) {
        QProcess process;
        auto env=QProcessEnvironment::systemEnvironment();
        env.insert("EVOLVERPATH",QDir::toNativeSeparators(root.filePath("fe"))+";"+
                                  QDir::toNativeSeparators(root.filePath("doc")));
        process.setProcessEnvironment(env);
        process.setProcessChannelMode(QProcess::MergedChannels);
        process.setWorkingDirectory(root.absolutePath());
        process.start(root.filePath("bin/evolver.exe"),{"-p1",datafile});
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

    // ---- 4. visual entry: the Program and Expression docks -------------------------------------
    shell.setAuthorMode(true);
    auto *panel=shell.programPanel;
    auto *expressions=shell.expressionPanel;
    check(panel && expressions && panel->selectorSteps && panel->addStep && panel->removeStep &&
          panel->selectorManual && expressions->aggregateManual &&
          panel->selectorSource->findData("path")>=0 && panel->selectorElement->findData("facetedge")>=0 &&
          panel->elementVerb->findData("histogram")>=0 && panel->elementVerb->findData("loghistogram")>=0,
          "the Program dock offers facetedge generators, a subelement path (a steps table of element and index), "
          "histogram and loghistogram operations and a manual link; the Expression dock an aggregate manual link");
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
    // A generator: element and source, then the path steps, parent, name and where.
    auto selector=[&](const QString &element,const QString &source,const QString &binding,const QString &where,
                      const AuthorId &parent={},const QString &index={},
                      const QVector<QPair<QString,QString>> &steps={}) {
        combo(panel->selectorElement,element);
        combo(panel->selectorSource,source);
        panel->refresh();
        combo(panel->selectorParent,parent.isEmpty()?QString("-"):parent);
        panel->selectorSteps->setRowCount(0);
        for(const auto &step: steps) {
            click(panel->addStep);
            const int row=panel->selectorSteps->rowCount()-1;
            if(auto *type=qobject_cast<QComboBox *>(panel->selectorSteps->cellWidget(row,0)))
                type->setCurrentIndex(type->findData(step.first));
            panel->selectorSteps->item(row,1)->setText(step.second);
        }
        panel->selectorIndex->setText(index);
        panel->selectorBinding->setText(binding);
        panel->selectorWhere->setText(where);
    };
    auto fresh=[&] {
        expressions->contextChoice->setCurrentIndex(0);
        expressions->builder.reset(hole()); expressions->refresh();
        expressions->filter->clear();
    };
    bool picked=true;
    auto pick=[&](const QString &key) {
        expressions->refresh();
        for(int i=0;i<expressions->picker->count();++i)
            if(expressions->picker->item(i)->data(Qt::UserRole+2).toString()==key) {
                expressions->picker->setCurrentRow(i);
                click(expressions->insert);
                return true;
            }
        log<<"picker has no "<<key<<'\n';
        picked=false;
        return false;
    };
    auto literal=[&](const QString &lexeme) { expressions->literal->setText(lexeme); click(expressions->setLiteral); };
    auto aggregate=[&](const QString &function,const QString &generator) {
        expressions->aggregateChoice->setCurrentText(function);
        expressions->generatorChoice->setCurrentText(generator);
        expressions->binding->clear(); expressions->withPredicate->setChecked(false);
        click(expressions->aggregate);
    };
    auto ofIndexed=[&](const QString &type,const QString &index) {
        expressions->elementChoice->setCurrentText(type); expressions->elementIndex->setText(index);
        click(expressions->ofIndexed);
    };
    auto ofNamed=[&](const QString &name) {
        expressions->refresh();
        const int at=expressions->elementName->findData(name);
        if(at<0) { log<<"no element name "<<name<<" in scope\n"; picked=false; return; }
        expressions->elementName->setCurrentIndex(at);
        click(expressions->ofNamed);
    };
    auto through=[&](const QString &type) {
        expressions->elementChoice->setCurrentText(type);
        click(expressions->throughSubelement);
    };
    auto hasErrors=[](const QList<Diagnostic> &diagnostics) {
        for(const auto &d: diagnostics) if(d.severity==Diagnostic::Error) return true;
        return false;
    };
    QStringList built; bool builderClean=true;
    auto take=[&] {
        built<<expressions->source->text();
        if(hasErrors(expressions->diagnostics())) {
            builderClean=false;
            log<<"builder errors for "<<expressions->source->text()<<": "<<expressions->diagnostics().first().message<<'\n';
        }
    };
    auto printf_=[&](const QString &format,const QString &values) {
        kind("printf"); panel->format->setText(format); panel->values->setPlainText(values);
    };

    click(panel->newProgram);
    // 1: foreach facetedge fe where fe.id <= 3 do printf ... fe.edge[1].id, fe.facet[1].id
    kind("foreach"); selector("facetedge","all","fe","fe.id <= 3");
    const auto idFe=add("after");
    printf_("21v fe %d %d %d\\n","fe.id\nfe.edge[1].id\nfe.facet[1].id");
    add("body");
    // 2: foreach edge[1].vertex[2].edge ee do printf ...
    select(idFe);
    kind("foreach"); selector("edge","path","ee",QString(),{},{},{{"edge","1"},{"vertex","2"},{"edge",""}});
    const auto idPath=add("after");
    printf_("21v path %d\\n","ee.id");
    add("body");
    // 3: foreach facet ff where ff.id <= 2 do foreach ff.vertex[1].edge fe2 do printf ...
    select(idPath);
    kind("foreach"); selector("facet","all","ff","ff.id <= 2");
    const auto idFf=add("after");
    kind("foreach"); selector("edge","path","fe2",QString(),idFf,{},{{"vertex","1"},{"edge",""}});
    const auto idRel=add("body");
    printf_("21v rel %d %d\\n","ff.id\nfe2.id");
    add("body");
    // 4: foreach vertex[3] vv do printf ... x, vv.x (a named single element; x is its default name's)
    select(idFf);
    kind("foreach"); selector("vertex","index","vv",QString(),{},"3");
    const auto idSingle=add("after");
    printf_("21v single %g %g\\n","x\nvv.x");
    add("body");
    // 5: edge[3].vertex[2].z := 1.02 (a path attribute assignment)
    select(idSingle);
    kind("element_assign"); selector("edge","path",QString(),QString(),{},{},{{"edge","3"},{"vertex","2"}});
    combo(panel->elementAttribute,"z"); panel->assignOperator->setCurrentText(":="); panel->expression->setText("1.02");
    const auto idAssign=add("after");
    // 6: set edge[1].vertex fixed
    kind("set_attribute"); combo(panel->setMode,"set");
    selector("edge","path",QString(),QString(),{},{},{{"edge","1"},{"vertex",""}});
    combo(panel->elementAttribute,"fixed");
    const auto idSet=add("after");
    printf_("21v fixed %d %.17g\\n","count(vertex where fixed, 1)\nvertex[4].z");
    add("after");
    // 7-9: aggregates over indexed and relative generators, built in the Expression dock.
    kind("print"); fresh(); pick("attribute:x"); aggregate("sum","vertices"); ofIndexed("edge","1");
    take(); click(panel->expressionFromBuilder);
    const auto idSum=add("after");
    kind("print"); fresh(); pick("attribute:area"); aggregate("max","facets"); ofIndexed("edge","1"); through("vertex");
    literal("2"); take(); click(panel->expressionFromBuilder);
    const auto idMax=add("after");
    kind("foreach"); selector("facet","all","ff2","ff2.id == 1");
    const auto idFf2=add("after");
    kind("print"); place("body"); fresh(); pick("attribute:length"); aggregate("sum","edges"); ofNamed("ff2");
    through("vertex"); literal("1"); take(); click(panel->expressionFromBuilder);
    const auto idRelSum=add("body");
    // 10-12: histogram over a path, loghistogram over facetedges, list of a facetedge
    select(idFf2);
    kind("element_verb"); combo(panel->elementVerb,"histogram");
    selector("edge","path","ee3",QString(),{},{},{{"edge","1"},{"vertex","2"},{"edge",""}});
    panel->expression->setText("ee3.length");
    const auto idHist=add("after");
    kind("element_verb"); combo(panel->elementVerb,"loghistogram"); selector("facetedge","all",QString(),"id < 5");
    panel->expression->setText("id");
    const auto idLog=add("after");
    kind("element_verb"); combo(panel->elementVerb,"list"); selector("facetedge","all",QString(),"id == 2");
    panel->expression->clear();
    const auto idList=add("after");
    printf_("21v end %.17g\\n","total_energy");
    add("after");
    log<<"built expressions: "<<built.join(" | ")<<'\n';
    const QStringList expected={
        "foreach facetedge fe where fe.id <= 3 do {","foreach edge[1].vertex[2].edge ee do {",
        "foreach ff.vertex[1].edge fe2 do {","foreach vertex[3] vv do {","edge[3].vertex[2].z := 1.02",
        "set edge[1].vertex fixed","print sum(edge[1].vertices, x)","print max(edge[1].vertex[2].facets, area)",
        "print sum(ff2.vertex[1].edges, length)","histogram(edge[1].vertex[2].edge ee3, ee3.length)",
        "loghistogram(facetedge where id < 5,id)","list facetedge where id == 2"};
    const QStringList got={text(idFe),text(idPath),text(idRel),text(idSingle),text(idAssign),text(idSet),text(idSum),
                           text(idMax),text(idRelSum),text(idHist),text(idLog),text(idList)};
    for(int i=0;i<expected.size();++i)
        if(expected[i]!=got.value(i)) log<<"  block text: expected '"<<expected[i]<<"' got '"<<got.value(i)<<"'\n";
    check(picked && builderClean && got==expected,
          "built with dock widgets only (steps table, element and operation choices, Expression-dock gestures Of "
          "element[index], Of named element and Through subelement): "+expected.join(" / "));
    {
        const auto *path=doc().find(idPath);
        const auto *rel=doc().find(idRel);
        const auto *assign=doc().find(idAssign);
        const auto *hist=doc().find(idHist);
        check(path && path->selector.source==ElementSelector::Source::Path && path->selector.parent.isEmpty() &&
              path->selector.steps.size()==3 && rel && rel->selector.parent==idFf &&
              rel->selector.source==ElementSelector::Source::Path && assign && assign->selector.single() &&
              hist && hist->kind==Statement::Kind::ElementVerb && hist->selector.binding=="ee3",
              "the path blocks are typed: steps with their indexes, the relative one bound to block 3 by AuthorId, "
              "the assignment's path names one element, the histogram names its element ee3");
    }
    {
        const auto diagnostics=doc().validate(editor.modelParameters,editor.engineSymbols,"soapfilm");
        for(const auto &d: diagnostics)
            log<<"program_diagnostic "<<(d.severity==Diagnostic::Error?"error ":"warning ")<<d.code<<" block "
               <<doc().label(d.authorId)<<": "<<d.message<<'\n';
        check(!ProgramDocument::hasErrors(diagnostics) && panel->run->isEnabled(),
              "the program validates with no errors and Run is enabled");
    }
    // Rename ff: the relative path follows by AuthorId.
    select(idFf);
    panel->renameTo->setText("fa");
    click(panel->renameElement);
    check(text(idRel)=="foreach fa.vertex[1].edge fe2 do {","renaming block 3's element to fa renames the path of "
                                                              "block 3.1, which is bound to it by AuthorId");
    select(idFf);
    panel->renameTo->setText("ff");
    click(panel->renameElement);

    // ---- 5. generated and handwritten text run alike ------------------------------------------
    const auto program=doc();
    const auto emission=program.emitCommandFile();
    save("v21v-generated.cmd",emission.source);
    {
        const auto again=importProgramText(emission.source,{});
        QString difference;
        check(again.valid && sameProgram(again.program,program,&difference) && sourceOnly(again.program)==0,
              "the generated text imports back as the same program with no source-only block or node"+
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
    const auto runStart=active.stdoutBytes.size();
    click(panel->run);
    check(wait([&] { return active.busy() || (active.stdoutBytes.size()>runStart && active.ready); },10000) &&
          wait([&] { return active.ready && !active.busy(); },180000),
          "Run sends the generated program to the active simulation and it finishes");
    QTest::qWait(300);
    const auto guiBytes=active.stdoutBytes.mid(runStart);
    save("gui-run-stdout.txt",guiBytes);
    bool runErrors=false;
    for(const auto &m: panel->mapped) runErrors|=m.origin=="run";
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
    const auto guiOutput=results(guiBytes,emission.source),handOutput=results(handBytes,handwritten);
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
        const auto g=results(gen.toUtf8(),emission.source),h=results(hand.toUtf8(),handwritten);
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

    // ---- 7. a dock edit of imported text changes only its bytes ----------------------------------
    {
        const auto original=readFile("fe/order.cmd");
        QString why;
        const bool opened=editor.openText(original,&why);
        panel->refresh();
        AuthorId target;
        for(const auto &row: doc().rows())
            if(target.isEmpty() && row.statement->selector.source==ElementSelector::Source::Path)
                target=row.statement->authorId;
        const auto before=text(target);
        select(target);
        const int cursor=editor.historyCursor();
        const bool loaded=panel->selectorSteps->rowCount()==2 && panel->selectorSteps->item(0,1) &&
                          panel->selectorSteps->item(0,1)->text()=="e_id";
        if(loaded) panel->selectorSteps->item(0,1)->setText("e_id+0");
        click(panel->updateBlock);
        auto handEdited=original;
        handEdited.replace("foreach edge[e_id].vertex","foreach edge[e_id+0].vertex");
        save("order-edited-generated.cmd",editor.source());
        save("order-edited-handwritten.cmd",handEdited);
        log<<"order.cmd path edit: "<<before<<" -> "<<text(target)<<" | "<<editor.lastPatch<<'\n';
        check(opened && loaded && editor.historyCursor()==cursor+1 && editor.source()==handEdited &&
              original.count("foreach edge[e_id].vertex")==1,
              "fe/order.cmd opens in the Program dock with its path's steps in the table; editing the first step's "
              "index (edge[e_id].vertex to edge[e_id+0].vertex) is one Author entry that changes only that "
              "index's bytes: the text equals a hand-edited copy byte for byte");
        const auto gen=native("order-edited-cli-generated",root.filePath("fe/cube.fe"),
                              "read \""+evidence("order-edited-generated.cmd").toUtf8()+"\"\n");
        const auto hand=native("order-edited-cli-handwritten",root.filePath("fe/cube.fe"),
                               "read \""+evidence("order-edited-handwritten.cmd").toUtf8()+"\"\n");
        check(errors(gen).isEmpty() && outputLines(gen.toUtf8())==outputLines(hand.toUtf8()),
              "the edited text reads in the CLI like the hand-edited copy, with no error");
    }

    // ---- 8. local manual links ---------------------------------------------------------------------
    {
        kind("foreach");
        const auto generators=panel->selectorManualUrl();
        kind("element_verb"); combo(panel->elementVerb,"histogram");
        const auto histogram=panel->selectorManualUrl();
        const auto aggregates=expressions->aggregateManual->property("manualUrl").toString();
        auto reachable=[&](const QString &url,const QString &anchor) {
            const QUrl u(url);
            const auto page=QString::fromUtf8(readFile(u.toLocalFile()));
            return u.isLocalFile() && u.fragment()==anchor && page.contains("name=\""+anchor+"\"");
        };
        log<<"manual links "<<generators<<" | "<<histogram<<" | "<<aggregates<<'\n';
        check(reachable(generators,"generators") && reachable(histogram,"histogram") &&
              reachable(aggregates,"aggregate functions"),
              "the Program dock's selector Manual opens doc/commands.htm#generators (#histogram for a histogram "
              "block) and the Expression dock's aggregate Manual doc/syntax.htm#aggregate functions; each anchor "
              "exists in the local manual");
        const auto coverage=QString::fromUtf8(readFile("gui/authoring/coverage.csv"));
        bool rowsDone=true;
        for(const auto &row: rows) {
            const auto line=coverage.section(QRegularExpression("\\n"+QRegularExpression::escape(row)+","),1,1)
                                .section('\n',0,0);
            rowsDone&=line.contains(",implemented_21v,");
        }
        check(rowsDone,"program.selectors and expr.aggregate are implemented_21v in gui/authoring/coverage.csv");
    }

    log<<"checks "<<count<<'\n'<<(passed?"RESULT PASS":"RESULT FAIL")<<'\n';
    return passed?0:1;
}
