// 21ac2: geometry command calls (roundtrip.opaque, geometry family).  Checks
// that the 17 geometry-call occurrences of the 21ac source-only audit
// (wrap_vertex and edge_merge, with element path arguments) import as typed
// built-in call blocks in their sample programs and keep the programs' bytes;
// that vertex_merge and facet_merge, the same grammar family, are typed too;
// that the checks refuse or warn on the argument forms the engine rejects or
// silently retargets; that Program dock widgets build each call with its
// measured effect and local manual section; and that handwritten and generated
// text give the same topology, orientation, wraps and energies in separate real
// engines and the CLI.
#include "authoring/expression.h"
#include "authoring/programsource.h"
#include "engine.h"
#include "programs.h"
#include "shell.h"

#include <QComboBox>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QLabel>
#include <QPlainTextEdit>
#include <QProcess>
#include <QPushButton>
#include <QRegularExpression>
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

bool geometryCall(const Statement &s)
{
    return s.kind==Statement::Kind::Call && s.verb=="builtin" && ProgramDocument::geometryCommand(s.callee);
}

// The marked report lines and every engine error or warning, in order.
QStringList marked(const QByteArray &bytes)
{
    QStringList out;
    static const QRegularExpression report("((?<![\"\\w])21ac2 [a-z]+(?: -?[0-9][0-9.eE+-]*)*(?=[ \\t]*\\r?$)|"
                                           "(ERROR|WARNING) \\d+)",QRegularExpression::MultilineOption);
    auto it=report.globalMatch(QString::fromUtf8(bytes));
    while(it.hasNext()) out<<it.next().captured(1).trimmed();
    return out;
}

QVector<double> numbers(const QStringList &lines)
{
    QVector<double> out;
    static const QRegularExpression number("-?\\d+(\\.\\d+)?([eE][-+]?\\d+)?");
    for(const auto &line: lines) {
        if(!line.startsWith("21ac2 ")) continue;
        auto it=number.globalMatch(line.mid(6));
        while(it.hasNext()) out<<it.next().captured(0).toDouble();
    }
    return out;
}

// Four triangulated plates whose corners and edges coincide (for the merges).
const QByteArray platesModel=
    "// plates.fe (card 21ac2): four triangulated plates whose corners and edges\n"
    "// coincide, for vertex_merge, edge_merge and facet_merge.\n"
    "vertices\n"
    "1  0 0 0\n2  1 0 0\n3  1 1 0\n4  0 1 0\n"
    "5  1 0 0\n6  2 0 0\n7  2 1 0\n8  1 1 0\n"
    "9  0 0 0\n10 1 0 0\n11 1 1 0\n"
    "12 2 1 0\n13 3 1 0\n14 3 2 0\n\n"
    "edges\n"
    "1  1 2\n2  2 3\n3  3 4\n4  4 1\n5  1 3\n"
    "6  5 6\n7  6 7\n8  7 8\n9  8 5\n10 5 7\n"
    "11 9 10\n12 10 11\n13 9 11\n"
    "14 12 13\n15 13 14\n16 12 14\n\n"
    "faces\n"
    "1  1 2 -5\n2  5 3 4\n3  6 7 -10\n4  10 8 9\n5  11 12 -13\n6  14 15 -16\n";

const QByteArray mergesFixture=
    "printf \"21ac2 start %d %d %d %.15g\\n\", vertex_count, edge_count, facet_count, total_energy\n"
    "vertex_merge(edge[8].vertex[1].id,12)\n"
    "foreach edge ee where ee.id == 2 do edge_merge(ee.oid,-edge[9].oid)\n"
    "facet_merge(1,-5)\n"
    "printf \"21ac2 merged %d %d %d %.15g\\n\", vertex_count, edge_count, facet_count, total_energy\n"
    "foreach edge ee do printf \"21ac2 edge %d %d %d\\n\", ee.id, ee.vertex[1].id, ee.vertex[2].id\n"
    "foreach facet ff do printf \"21ac2 facet %d %d %d %d\\n\", ff.id, ff.edge[1].oid, ff.edge[2].oid, ff.edge[3].oid\n"
    "g 3\n"
    "printf \"21ac2 evolved %.15g\\n\", total_energy\n"
    "printf \"21ac2 done\\n\"\n";

const QByteArray wrapsFixture=
    "printf \"21ac2 start %.15g\\n\", total_energy\n"
    "wrap_vertex(1,1)\n"
    "foreach vertex vv where vv.id == 2 do wrap_vertex(vv.id,31)\n"
    "foreach edge ee where ee.id == 3 do wrap_vertex(ee.vertex[2].id,wrap_inverse(ee.wrap))\n"
    "foreach vertex vv where vv.id == 5 do wrap_vertex(vv.id,(2 imod 32)*64)\n"
    "foreach vertex vv where vv.id <= 5 do printf \"21ac2 vertex %d %.15g %.15g %.15g\\n\", vv.id, vv.x, vv.y, vv.z\n"
    "foreach edge ee where ee.id <= 12 do printf \"21ac2 edge %d %d %d %d\\n\", ee.id, ee.vertex[1].id, "
    "ee.vertex[2].id, ee.wrap\n"
    "foreach body bb do printf \"21ac2 body %d %.15g\\n\", bb.id, bb.volume\n"
    "printf \"21ac2 wrapped %.15g\\n\", total_energy\n"
    "g 3\n"
    "printf \"21ac2 evolved %.15g\\n\", total_energy\n"
    "printf \"21ac2 done\\n\"\n";

QStringList calls(const ProgramDocument &program)
{
    QStringList out;
    walkAll(program.statements,[&](const Statement &s) {
        if(geometryCall(s)) { QString error; out<<program.statementSource(s,&error); }
    });
    return out;
}

} // namespace

int verifyGeometryCalls(Shell &shell,Engine &active,const QString &engineExecutable,const QString &directory)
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

    // ---- 1. the audit's geometry family in the sample corpus -----------------------------
    struct Row { QString source,line; };
    QVector<Row> audit;
    {
        QFile file(root.filePath("planning/gui/validation/21ac-parallel/source-only-audit.csv"));
        if(file.open(QIODevice::ReadOnly|QIODevice::Text))
            while(!file.atEnd()) {
                const auto line=QString::fromUtf8(file.readLine()).trimmed();
                const auto cells=line.split("\",\"");
                if(cells.size()==4 && cells[1]=="geometry_calls") audit.append({cells[0].mid(1),cells[3].chopped(1)});
            }
    }
    check(audit.size()==17,QString("the 21ac audit lists %1 geometry-call occurrences (17 expected)").arg(audit.size()));
    QStringList sources;
    for(const auto &r: audit) if(!sources.contains(r.source)) sources<<r.source;
    QFile corpusFile(QDir(directory).filePath("corpus-geometry.csv"));
    corpusFile.open(QIODevice::WriteOnly|QIODevice::Text);
    QTextStream corpus(&corpusFile);
    corpus<<"source,valid,lossless,audit_occurrences,geometry_blocks,geometry_opaque_left,calls\n";
    int listed=0,typed=0,left=0,lossless=0,validSources=0,errors=0;
    for(const auto &source: sources) {
        QFile in(root.filePath(source));
        const auto bytes=in.open(QIODevice::ReadOnly)?in.readAll():QByteArray();
        ProgramImportOptions options;
        options.path=root.filePath(source);
        const auto imported=importProgramText(bytes,options);
        int expected=0,opaque=0;
        for(const auto &r: audit) if(r.source==source) ++expected;
        const auto forms=calls(imported.program);
        walkAll(imported.program.statements,[&](const Statement &s) {
            if(s.kind!=Statement::Kind::Opaque) return;
            if(s.text.contains("wrap_vertex",Qt::CaseInsensitive) || s.text.contains("_merge",Qt::CaseInsensitive))
                ++opaque;
        });
        // No checker error on a geometry call of the sample programs.
        for(const auto &d: imported.valid?imported.program.validate():QList<Diagnostic>())
            if(d.severity==Diagnostic::Error && (d.code.startsWith("geometry") || d.code=="call_arity")) {
                ++errors; log<<"  "<<source<<": "<<d.code<<' '<<d.message<<'\n';
            }
        const bool same=imported.valid && imported.emission.source==bytes;
        listed+=expected; typed+=forms.size(); left+=opaque; lossless+=same; validSources+=imported.valid;
        corpus<<source<<','<<imported.valid<<','<<same<<','<<expected<<','<<forms.size()<<','<<opaque<<",\""
              <<forms.join(" | ")<<"\"\n";
        log<<source<<": valid "<<imported.valid<<" lossless "<<same<<" audit "<<expected<<" geometry blocks "
           <<forms.size()<<" left "<<opaque<<" calls "<<forms.join(" | ")<<'\n';
    }
    corpusFile.close();
    check(validSources==sources.size() && lossless==sources.size(),
          QString("all %1 audited sources import valid and keep their exact bytes").arg(sources.size()));
    check(left==0 && typed==listed,
          QString("none of the %1 geometry-call occurrences stays source-only; %2 typed call blocks").arg(listed).arg(typed));
    check(errors==0,"the checks report no error on the sample programs' geometry calls");

    // ---- 2. handwritten fixtures and their canonical text --------------------------------------
    check(save("plates.fe",platesModel) && save("merges.cmd",mergesFixture) && save("wraps.cmd",wrapsFixture),
          "fixture model and handwritten programs saved");
    const QStringList mergeCalls={"vertex_merge(edge[8].vertex[1].id, 12)","edge_merge(ee.oid, -edge[9].oid)",
                                  "facet_merge(1, -5)"};
    const QStringList wrapCalls={"wrap_vertex(1, 1)","wrap_vertex(vv.id, 31)",
                                 "wrap_vertex(ee.vertex[2].id, wrap_inverse(ee.wrap))",
                                 "wrap_vertex(vv.id, (2 imod 32)*64)"};
    QByteArray generatedMerges,generatedWraps;
    for(const auto &[name,bytes,expected]: {std::tuple<QString,QByteArray,QStringList>{"merges",mergesFixture,mergeCalls},
                                             {"wraps",wrapsFixture,wrapCalls}}) {
        const auto imported=importProgramText(bytes);
        int opaque=0;
        walkAll(imported.program.statements,[&](const Statement &s) { opaque+=s.kind==Statement::Kind::Opaque; });
        const auto got=calls(imported.program);
        log<<name<<" calls: "<<got.join(" | ")<<'\n';
        check(imported.valid && opaque==0 && got==expected && imported.emission.source==bytes,
              name+": the fixture imports with no source-only block, its calls typed in order with their element "
                   "path arguments, and the text keeps its bytes");
        QStringList described;
        walkAll(imported.program.statements,[&](const Statement &s) {
            if(geometryCall(s)) described<<imported.program.describe(s);
        });
        log<<name<<" described: "<<described.join(" | ")<<'\n';
        const auto diagnostics=imported.valid?imported.program.validate():QList<Diagnostic>();
        QStringList shown;
        for(const auto &d: diagnostics) shown<<d.code+": "+d.message;
        check(imported.valid && !ProgramDocument::hasErrors(diagnostics),
              name+": the fixture validates without errors "+shown.join("; "));
        const auto generated=imported.valid?imported.program.emitCommandFile().source:QByteArray();
        check(!generated.isEmpty() && save(name+"-generated.cmd",generated),name+": canonical source generated");
        const auto again=importProgramText(generated);
        check(again.valid && calls(again.program)==expected && again.program.emitCommandFile().source==generated,
              name+": the generated text reimports as the same calls in the same order");
        (name=="merges"?generatedMerges:generatedWraps)=generated;
    }

    // Byte-preserving block edit of an imported argument.
    {
        const auto imported=importProgramText(wrapsFixture);
        auto after=imported.program;
        for(auto &s: after.statements)
            if(geometryCall(s) && s.values.value(1)=="1") { s.values[1]="64"; break; }
        QString why;
        const auto patch=patchProgramText(wrapsFixture,imported.program,after,&why);
        QByteArray expected=wrapsFixture;
        expected.replace("wrap_vertex(1,1)\n","wrap_vertex(1,64)\n");
        check(patch && patch->text==expected,"a dock edit of an imported wrap code changes only those bytes "+why);
    }

    // Measured refusals and warnings.
    {
        auto codes=[&](const QByteArray &text) {
            QStringList out;
            const auto imported=importProgramText(text);
            if(!imported.valid) {
                for(const auto &d: imported.diagnostics) out<<"invalid:"+d.code;
                return out;
            }
            for(const auto &d: imported.program.validate())
                out<<QString(d.severity==Diagnostic::Error?"error:":"warning:")+d.code;
            return out;
        };
        const auto arity=codes("edge_merge(2)\n"),arityWrap=codes("wrap_vertex(1)\n");
        check(arity.contains("invalid:3637") && arityWrap.contains("invalid:3808"),
              "a call without two arguments is the engine's syntax error (3637, 3808): "+arity.join(' ')+" "+
              arityWrap.join(' '));
        const auto zero=codes("wrap_vertex(0,1)\n"),negative=codes("vertex_merge(-1,2)\n"),
                   second=codes("vertex_merge(1,0)\n"),edge=codes("edge_merge(0,2)\n");
        check(zero.contains("error:geometry_vertex") && negative.contains("error:geometry_vertex") &&
              second.contains("error:geometry_vertex") && edge.contains("error:geometry_element"),
              "vertex numbers below 1 (silently retargeted or 3916) and edge 0 (3878) are refused: "+
              (zero+negative+second+edge).join(' '));
        const auto same=codes("edge_merge(1,1)\n"),reverse=codes("edge_merge(1,-1)\n"),
                   identity=codes("wrap_vertex(1,0)\n"),fraction=codes("edge_merge(2.9,-9)\n"),
                   type=codes("foreach vertex vv do edge_merge(vv.id,2)\n");
        check(same.contains("warning:geometry_same") && reverse.contains("warning:geometry_same") &&
              identity.contains("warning:wrap_identity") && fraction.contains("warning:geometry_fraction") &&
              type.contains("warning:geometry_element_type") && !type.join(' ').contains("error:"),
              "the measured silent forms warn: the same edge (3887), its own reverse, wrap 0, a truncated number "
              "and a vertex number given as an edge: "+(same+reverse+identity+fraction+type).join(' '));
        // As matrix_multiply (21g): the expression parser refuses it with the
        // engine's error, so a print of it is no typed Print block.
        const auto value=Expressions::parse("edge_merge(2,-9)",{});
        const auto printed=importProgramText("print edge_merge(2,-9)\n");
        bool typedPrint=false;
        walkAll(printed.program.statements,[&](const Statement &s) { typedPrint|=s.kind==Statement::Kind::Print; });
        check(!value.expr && value.diagnostics.value(0).message.contains("2385") && !typedPrint,
              "a geometry call used as a value is refused with the engine's ERROR 2385 and no Print block is "
              "typed: "+value.diagnostics.value(0).message);
    }

    // ---- 3. Program dock gestures ------------------------------------------------------------
    shell.setAuthorMode(true);
    auto *panel=shell.programPanel;
    int offered=0;
    if(panel) for(const auto &c: ProgramDocument::geometryCommands()) offered+=panel->callTarget->findData("builtin:"+c.verb)>=0;
    check(panel && panel->blockKind->findData("call")>=0 && offered==4,
          "the Program dock offers the four geometry commands as built-in call targets");
    if(panel) {
        auto click=[&](QPushButton *b) { QTest::mouseClick(b,Qt::LeftButton); QTest::qWait(30); };
        click(panel->newProgram);
        bool manuals=true,effects=true,previews=true,refused=true;
        QStringList built;
        auto manual=[&] {
            const QUrl url(panel->fileManualUrl());
            QFile file(url.toLocalFile());
            return file.open(QIODevice::ReadOnly) && file.readAll().contains(("name=\""+url.fragment()+"\"").toUtf8());
        };
        const QMap<QString,QString> arguments={{"wrap_vertex","1\n31"},{"vertex_merge","7\n12"},
                                               {"edge_merge","2\n-9"},{"facet_merge","1\n-5"}};
        for(const auto &c: ProgramDocument::geometryCommands()) {
            panel->blockKind->setCurrentIndex(panel->blockKind->findData("call"));
            panel->callTarget->setCurrentIndex(panel->callTarget->findData("builtin:"+c.verb));
            panel->callArguments->setPlainText("1");
            QTest::qWait(20);
            QString why;
            refused&=!panel->formStatement(&why) && why.contains("engine error "+c.syntaxError);
            if(!manual()) { manuals=false; log<<"  manual missing for "<<c.verb<<' '<<panel->fileManualUrl()<<'\n'; }
            panel->callArguments->setPlainText(arguments.value(c.verb));
            QTest::qWait(20);
            const auto s=panel->formStatement(&why);
            Statement shown; shown.kind=Statement::Kind::Call; shown.verb="builtin"; shown.callee=c.verb;
            effects&=!panel->fileRule->isHidden() && panel->fileRule->text()==ProgramDocument::fileEffect(shown) &&
                     panel->callArguments->placeholderText().startsWith(c.first);
            if(!manual()) { manuals=false; log<<"  manual missing for "<<c.verb<<' '<<panel->fileManualUrl()<<'\n'; }
            previews&=s.has_value() && geometryCall(*s) && s->callee==c.verb && s->values.size()==2;
            if(s) built<<panel->editor.program().statementSource(*s);
            click(panel->addBlock);
        }
        log<<"dock calls: "<<built.join(" | ")<<'\n';
        check(refused,"the dock refuses a geometry call without two arguments with the engine's syntax error");
        check(manuals,"every geometry command opens an existing local manual anchor");
        check(effects && previews,"the dock shows each command's argument roles and measured effect");
        const auto visual=panel->editor.program().emitCommandFile().source;
        save("visual.cmd",visual);
        const auto visualImport=importProgramText(visual);
        check(built==QStringList({"wrap_vertex(1, 31)","vertex_merge(7, 12)","edge_merge(2, -9)","facet_merge(1, -5)"}) &&
              visualImport.valid && calls(visualImport.program)==built,
              "widget gestures emit the four calls, which import back typed");
        const auto first=panel->editor.program().statements.isEmpty()?AuthorId():
                         panel->editor.program().statements.first().authorId;
        click(panel->undo); click(panel->redo);
        check(!first.isEmpty() && panel->editor.program().find(first),"undo and redo keep the blocks' AuthorIds");
    }

    // ---- 4. real engines and the CLI -----------------------------------------------------------
    save("merges-generated.cmd",generatedMerges); save("wraps-generated.cmd",generatedWraps);
    const auto platesPath=QDir(directory).absoluteFilePath("plates.fe");
    const auto twointor=root.filePath("fe/twointor.fe");
    auto runEngine=[&](const QString &model,const QString &name) {
        Engine probe(nullptr);
        probe.launch(engineExecutable,model,root.absolutePath());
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
        return lines;
    };
    const auto cli=QFileInfo(engineExecutable).dir().filePath("evolver.exe");
    auto runCli=[&](const QString &model,const QString &name) {
        QProcess process;
        process.setWorkingDirectory(root.absolutePath());
        process.start(cli,{"-x","-p1","-f",QDir(directory).filePath(name),model});
        if(!process.waitForStarted(10000)) return QStringList({"no CLI"});
        process.write("q\nq\n"); process.closeWriteChannel();
        if(!process.waitForFinished(120000)) { process.kill(); return QStringList({"CLI timeout"}); }
        const auto output=process.readAllStandardOutput()+process.readAllStandardError();
        save(name+"-cli.txt",output);
        return marked(output);
    };
    auto agree=[&](const QStringList &a,const QStringList &b,double *largest) {
        const auto x=numbers(a),y=numbers(b);
        if(x.size()!=y.size() || a.size()!=b.size()) return false;
        for(int i=0;i<a.size();++i) if(a[i].section(' ',0,1)!=b[i].section(' ',0,1)) return false;
        for(int i=0;i<x.size();++i) {
            const double d=qAbs(x[i]-y[i])/qMax(1.0,qAbs(x[i]));
            *largest=qMax(*largest,d);
            if(d>1e-9) return false;
        }
        return true;
    };
    for(const auto &[name,model]: {std::pair<QString,QString>{"merges",platesPath},{"wraps",twointor}}) {
        const auto engineHand=runEngine(model,name+".cmd"),engineGen=runEngine(model,name+"-generated.cmd");
        const auto cliHand=runCli(model,name+".cmd"),cliGen=runCli(model,name+"-generated.cmd");
        save(name+"-engine-handwritten.txt",engineHand.join('\n').toUtf8());
        save(name+"-engine-generated.txt",engineGen.join('\n').toUtf8());
        log<<name<<" engine handwritten: "<<engineHand.join(" | ")<<'\n'<<name<<" engine generated:   "
           <<engineGen.join(" | ")<<'\n'<<name<<" CLI handwritten:    "<<cliHand.join(" | ")<<'\n'<<name
           <<" CLI generated:      "<<cliGen.join(" | ")<<'\n';
        const auto joined=engineHand.join(' ');
        const bool shape=name=="merges"?
            engineHand.contains("21ac2 start 14 16 6 3") && engineHand.contains("21ac2 merged 8 12 5 2.5") &&
            engineHand.contains("21ac2 facet 4 10 8 -2") && engineHand.contains("21ac2 edge 8 7 3") &&
            engineHand.size()==21 && engineHand.last()=="21ac2 done" && !joined.contains("ERROR") &&
            !joined.contains("WARNING"):
            engineHand.contains("21ac2 vertex 1 1.5 0 0.75") && engineHand.contains("21ac2 vertex 5 0 2.5 0.75") &&
            engineHand.contains("21ac2 edge 9 5 9 4224") && engineHand.size()==23 &&
            engineHand.last()=="21ac2 done" && !joined.contains("ERROR") && !joined.contains("WARNING");
        check(shape,name=="merges"?
              "merges: the plates go from 14 vertices, 16 edges and 6 facets to 8, 12 and 5 with the measured edge "
              "and facet orientation, with no engine diagnostic":
              "wraps: the wrapped vertices move by the measured periods and edge wraps (4224: +2 in the second period, +1 in the third) "
              "with the surface unchanged and no engine diagnostic");
        double largest=0;
        check(agree(engineHand,engineGen,&largest) && agree(engineHand,cliHand,&largest) &&
              agree(engineHand,cliGen,&largest),
              QString("%1: handwritten and generated text give the same topology, orientation and energies in "
                      "separate real engines and the CLI (largest relative difference %2, 1e-9 allowed)")
                  .arg(name).arg(largest));
    }

    log<<"checks "<<count<<'\n'<<"RESULT "<<(passed?"PASS":"FAIL")<<'\n'; log.flush();
    return passed?0:1;
}
