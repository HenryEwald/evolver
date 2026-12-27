// 21ac1: runtime command forms (roundtrip.opaque, runtime family).  Checks that
// the 40 runtime-command occurrences of the 21ac source-only audit (g, U,
// r N, recalc, quiet on/off, bare autodisplay, bare conj_grad, bare
// hessian_seek, reorder_storage, clipped), and the later u N, V N and
// g <expression> forms, import as typed Runtime blocks in
// their sample programs, keep the programs' bytes and execution order, are
// typed in the Editor (D-238 Task 34, ide-port-runtime-commands; the Program
// dock is removed) with each form's local manual section, and that handwritten
// and generated text
// print the same output and numerical state in a separate real engine, the
// active engine and the CLI.
#include "authoring/programsource.h"
#include "engine.h"
#include "verify_ideport.h"
#include "verify_sync.h"
#include "ide/editorworkspace.h"
#include "ide/feeditor.h"
#include "ide/manualindex.h"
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

// The marked report lines and every engine error or warning, in order.
QStringList marked(const QByteArray &bytes)
{
    QStringList out;
    // A printed report is the marker, a word and numbers to the end of its
    // line; the echoed source lines (format strings, gogo_21ac1) are not.
    static const QRegularExpression report("((?<![\"\\w])21ac1 [a-z]+(?: -?[0-9][0-9.eE+-]*)*(?=[ \\t]*\\r?$)|"
                                           "(ERROR|WARNING) \\d+)",QRegularExpression::MultilineOption);
    auto it=report.globalMatch(QString::fromUtf8(bytes));
    while(it.hasNext()) out<<it.next().captured(1).trimmed();
    return out;
}

// The numbers of the marked lines, for the tolerance comparison.
QVector<double> numbers(const QStringList &lines)
{
    QVector<double> out;
    static const QRegularExpression number("-?\\d+(\\.\\d+)?([eE][-+]?\\d+)?");
    for(const auto &line: lines) {
        if(!line.startsWith("21ac1 ")) continue;
        auto it=number.globalMatch(line.mid(6));
        while(it.hasNext()) out<<it.next().captured(0).toDouble();
    }
    return out;
}

} // namespace

int verifyIdePortRuntimeCommands(Shell &shell,Engine &active,const QString &engineExecutable,const QString &directory)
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

    // ---- 1. the audit's runtime family in the sample corpus ------------------------------
    struct Row { QString source,line; };
    QVector<Row> audit;
    {
        QFile file(root.filePath("planning/gui/validation/21ac-parallel/source-only-audit.csv"));
        if(file.open(QIODevice::ReadOnly|QIODevice::Text))
            while(!file.atEnd()) {
                const auto line=QString::fromUtf8(file.readLine()).trimmed();
                const auto cells=line.split("\",\"");
                if(cells.size()==4 && cells[1]=="runtime_commands")
                    audit.append({cells[0].mid(1),cells[3].chopped(1)});
            }
    }
    check(audit.size()==40,QString("the 21ac audit lists %1 runtime-command occurrences (40 expected)").arg(audit.size()));
    QStringList sources;
    for(const auto &r: audit) if(!sources.contains(r.source)) sources<<r.source;
    QFile corpusFile(QDir(directory).filePath("corpus-runtime.csv"));
    corpusFile.open(QIODevice::WriteOnly|QIODevice::Text);
    QTextStream corpus(&corpusFile);
    corpus<<"source,valid,lossless,audit_occurrences,runtime_blocks,runtime_opaque_left,runtime_forms\n";
    int listed=0,typed=0,left=0,lossless=0,validSources=0;
    for(const auto &source: sources) {
        const bool readSection=source.endsWith("#read");
        const auto file=readSection?source.chopped(5):source;
        QFile in(root.filePath(file));
        auto bytes=in.open(QIODevice::ReadOnly)?in.readAll():QByteArray();
        ProgramImportOptions options;
        options.path=root.filePath(file);
        if(readSection) {
            int line=1;
            const auto start=readSectionStart(bytes,&line);
            bytes=start<0?QByteArray():bytes.mid(start);
            options.firstLine=line;
        }
        const auto imported=importProgramText(bytes,options);
        int expected=0,blocks=0,opaque=0;
        QStringList forms;
        for(const auto &r: audit) if(r.source==source) ++expected;
        walkAll(imported.program.statements,[&](const Statement &s) {
            if(s.kind==Statement::Kind::Runtime) {
                ++blocks;
                QString error;
                forms<<imported.program.statementSource(s,&error);
            }
            if(s.kind==Statement::Kind::Opaque)
                for(const auto &r: audit)
                    if(r.source==source && s.text.section('\n',0,0).trimmed()==r.line) { ++opaque; break; }
        });
        const bool same=imported.valid && imported.emission.source==bytes;
        listed+=expected; typed+=blocks; left+=opaque; lossless+=same; validSources+=imported.valid;
        corpus<<source<<','<<imported.valid<<','<<same<<','<<expected<<','<<blocks<<','<<opaque<<",\""
              <<forms.join(" | ")<<"\"\n";
        log<<source<<": valid "<<imported.valid<<" lossless "<<same<<" audit "<<expected<<" runtime blocks "
           <<blocks<<" left "<<opaque<<" forms "<<forms.join(" | ")<<'\n';
    }
    corpusFile.close();
    check(validSources==sources.size() && lossless==sources.size(),
          QString("all %1 audited sources import valid and keep their exact bytes").arg(sources.size()));
    check(left==0 && typed>=listed,
          QString("none of the %1 runtime-command occurrences stays source-only; %2 Runtime blocks").arg(listed).arg(typed));

    // ---- 2. a handwritten fixture and its canonical text --------------------------------------
    const QByteArray handwritten=
        "define vertex attribute vertex_order_key real\n"
        "define edge attribute edge_order_key real\n"
        "define facet attribute facet_order_key real\n"
        "define body attribute body_order_key real\n"
        "define facetedge attribute facetedge_order_key real\n"
        "gogo_21ac1 := { g; recalc; U; }\n"
        "printf \"21ac1 start %.15g\\n\", total_energy\n"
        "g\n"
        "printf \"21ac1 g %.15g\\n\", total_energy\n"
        "U\n"
        "printf \"21ac1 cg %d\\n\", (conj_grad)\n"
        "U 2\n"
        "printf \"21ac1 cg %d\\n\", (conj_grad)\n"
        "conj_grad off\n"
        "conj_grad\n"
        "printf \"21ac1 cg %d\\n\", (conj_grad)\n"
        "autodisplay\n"
        "printf \"21ac1 autodisplay %d\\n\", (autodisplay)\n"
        "autodisplay off\n"
        "r 2\n"
        "printf \"21ac1 vertices %d\\n\", vertex_count\n"
        "u 2\n"
        "V 2\n"
        "steps_21ac1 := 2\n"
        "g steps_21ac1\n"
        "printf \"21ac1 smoothed %.15g\\n\", total_energy\n"
        "quiet on\n"
        "g 2\n"
        "quiet off\n"
        "recalc\n"
        "printf \"21ac1 quiet %.15g\\n\", total_energy\n"
        "hessian_seek\n"
        "printf \"21ac1 seek %.15g\\n\", total_energy\n"
        "gogo_21ac1\n"
        "printf \"21ac1 command %.15g %d\\n\", total_energy, (conj_grad)\n"
        "set vertex vertex_order_key -x-y-z\n"
        "set edge edge_order_key id\n"
        "set facet facet_order_key id\n"
        "set body body_order_key id\n"
        "set facetedge facetedge_order_key id\n"
        "reorder_storage\n"
        "recalc\n"
        "printf \"21ac1 reordered %.15g %d\\n\", total_energy, vertex_count\n"
        "clipped\n"
        "printf \"21ac1 done\\n\"\n";
    check(save("handwritten.cmd",handwritten),"handwritten fixture saved");
    const auto imported=importProgramText(handwritten);
    QStringList verbs;
    int opaque=0;
    walkAll(imported.program.statements,[&](const Statement &s) {
        if(s.kind==Statement::Kind::Runtime) verbs<<s.verb+(s.condition.isEmpty()?QString():" "+s.condition)+
                                                    (s.spelling.isEmpty()?QString():" "+s.spelling);
        opaque+=s.kind==Statement::Kind::Opaque;
    });
    log<<"handwritten runtime blocks: "<<verbs.join(" | ")<<'\n';
    const QStringList expectedVerbs={"g","recalc","U","g","U","U 2","conj_grad","autodisplay","r 2","u 2","V 2",
                                     "g steps_21ac1","quiet on","quiet off","recalc","hessian_seek","reorder_storage",
                                     "recalc","clipped"};
    check(imported.valid && opaque==0 && verbs==expectedVerbs && imported.emission.source==handwritten,
          "the fixture imports with no source-only block; its 19 runtime forms are typed in execution order "
          "(three inside a command) and the text keeps its bytes");
    bool registry=false;
    for(const auto &s: imported.program.statements)
        registry|=s.kind==Statement::Kind::Action && s.actionId=="evolve.conjugate_gradient" &&
                  s.arguments.value("state")=="off";
    check(registry,"the registry forms beside them (conj_grad off, autodisplay off, g 2) stay operation blocks");
    const auto diagnostics=imported.valid?imported.program.validate():QList<Diagnostic>();
    check(imported.valid && !ProgramDocument::hasErrors(diagnostics),"the fixture validates without errors");
    const auto generated=imported.valid?imported.program.emitCommandFile().source:QByteArray();
    check(!generated.isEmpty() && save("generated.cmd",generated),"canonical source generated");
    const auto again=importProgramText(generated);
    QStringList againVerbs;
    walkAll(again.program.statements,[&](const Statement &s) {
        if(s.kind==Statement::Kind::Runtime) againVerbs<<s.verb+(s.condition.isEmpty()?QString():" "+s.condition)+
                                                         (s.spelling.isEmpty()?QString():" "+s.spelling);
    });
    check(again.valid && againVerbs==expectedVerbs && again.program.emitCommandFile().source==generated,
          "the generated text reimports as the same runtime blocks in the same order");

    // Byte-preserving block edit.
    if(imported.valid) {
        auto after=imported.program;
        for(auto &s: after.statements)
            if(s.kind==Statement::Kind::Runtime && s.verb=="U" && s.condition=="2") { s.condition="4"; break; }
        QString why;
        const auto patch=patchProgramText(handwritten,imported.program,after,&why);
        QByteArray expected=handwritten;
        expected.replace("U 2\n","U 4\n");
        check(patch && patch->text==expected,"a dock edit of an imported repeat count changes only those bytes "+why);
    }

    // Measured refusals and warnings.
    {
        Statement bare; bare.kind=Statement::Kind::Runtime; bare.verb="r";
        ProgramDocument doc; doc.statements.append(bare);
        bool countError=false;
        for(const auto &d: doc.validate()) countError|=d.code=="runtime_count" && d.severity==Diagnostic::Error;
        QString error;
        check(countError && doc.statementSource(bare,&error).isEmpty(),
              "an r block without its count is refused (a bare r is Refine whole mesh)");
        const auto redefined=importProgramText("g :::= { print 1 }\ng\n");
        bool call=false;
        for(const auto &s: redefined.program.statements) call|=s.kind==Statement::Kind::Call;
        check(redefined.valid && call,"a letter the program redefines stays a call of its definition");
        const auto argumentForms=importProgramText("recalc 2\nreorder_storage 1\n");
        bool runtime=false;
        walkAll(argumentForms.program.statements,[&](const Statement &s) { runtime|=s.kind==Statement::Kind::Runtime; });
        check(!runtime,"recalc and reorder_storage with an argument are not typed (the engine reads no argument)");
    }

    // ---- 3. the Editor -------------------------------------------------------------------------
    // D-238 Task 34: the Program dock is removed. The twelve forms its
    // gestures built are typed in the Editor; each form's manual section is a
    // topic of the Editor's manual index.
    shell.autosaveEnabled=false;
    shell.confirmDiscard=[](const QString &) { return true; };
    auto *ws=IdePort::enter(shell);
    check(ws!=nullptr,"the Editor workspace is shown");
    {
        QStringList missing;
        for(const auto &c: ProgramDocument::runtimeCommands()) {
            const auto file=c.manual.section('#',0,0),anchor=c.manual.section('#',1);
            if(!ws || !ws->manualIndex().topic(file,anchor)) missing<<c.verb+" ("+c.manual+")";
        }
        check(ws && missing.isEmpty() && ProgramDocument::runtimeCommands().size()==13,
              "every one of the thirteen runtime forms has its local manual section in the Editor's manual index"+
              (missing.isEmpty()?QString():" (missing: "+missing.join(", ")+")"));
    }
    if(ws) {
        const QString visualText="g 1+1\nU 2\nr 1\nu 1\nV 1\nrecalc\nquiet off\nautodisplay\nconj_grad\nhessian_seek\n"
                                 "solve 20\nreorder_storage\nclipped\n";
        const QString path=QDir(directory).absoluteFilePath("visual.cmd");
        save("visual.cmd",QByteArray());
        QString why;
        const int doc=IdePort::open(shell,path,&why);
        Ide::FeEditor *ed=doc>=0?ws->editorAt(doc):nullptr;
        const bool typed=ed && ed->applyTextEdits({Ide::TextEdit{0,0,visualText}}) && ws->save(doc,&why);
        const auto visual=IdePort::bytes(shell,doc);
        const auto visualImport=importProgramText(visual);
        QStringList visualVerbs;
        walkAll(visualImport.program.statements,[&](const Statement &s) {
            if(s.kind==Statement::Kind::Runtime) visualVerbs<<s.verb;
        });
        QStringList allVerbs;
        for(const auto &c: ProgramDocument::runtimeCommands()) allVerbs<<c.verb;
        check(typed && visualImport.valid && visualImport.opaque.isEmpty() && visualVerbs==allVerbs,
              "g 1+1, U 2, r 1, u 1, V 1, recalc, quiet off and the bare forms typed in the Editor import as thirteen "
              "typed runtime blocks "+why);
        if(ed) ed->setModified(false);
    }

    // ---- 4. real engines: separate engine, active engine and CLI ------------------------------
    const auto handPath=QDir(directory).absoluteFilePath("handwritten.cmd");
    Engine probe(nullptr);
    probe.launch(engineExecutable,root.filePath("fe/cube.fe"),root.absolutePath());
    check(wait([&] { return (probe.ready && probe.haveState) || probe.failed || probe.finished; }) && probe.ready,
          "a separate real engine loads fe/cube.fe");
    check(verifyOutputBarrier(probe),"the text of the load has arrived before the output is measured");
    const auto probeOut=probe.stdoutBytes.size(),probeErr=probe.stderrBytes.size();
    check(probe.submit("read \""+QString(handPath).replace('\\','/')+"\"") &&
          wait([&] { return probe.busy() || (probe.ready && probe.stdoutBytes.size()>probeOut); },10000) &&
          wait([&] { return probe.ready && !probe.busy(); },120000),"the separate engine reads the handwritten file");
    QTest::qWait(800);
    const auto engineHand=marked(probe.stdoutBytes.mid(probeOut)+probe.stderrBytes.mid(probeErr));
    probe.stop(); wait([&] { return probe.finished; },10000);

    QStringList activeGen;
    if(ws) {
        QString why;
        const auto outStart=active.stdoutBytes.size(),errStart=active.stderrBytes.size();
        check(IdePort::runScript(shell,QDir(directory).absoluteFilePath("generated.cmd"),120000,nullptr,&why),
              "Run script in the Editor runs the generated program in the active engine "+why);
        QTest::qWait(800);
        activeGen=marked(active.stdoutBytes.mid(outStart)+active.stderrBytes.mid(errStart));
    }

    const auto cli=QFileInfo(engineExecutable).dir().filePath("evolver.exe");
    auto runCli=[&](const QString &name) {
        QProcess process;
        process.setWorkingDirectory(root.absolutePath());
        process.start(cli,{"-x","-p1","-f",QDir(directory).filePath(name),root.filePath("fe/cube.fe")});
        if(!process.waitForStarted(10000)) return QByteArray();
        process.write("q\nq\n"); process.closeWriteChannel();
        if(!process.waitForFinished(120000)) { process.kill(); return QByteArray(); }
        const auto output=process.readAllStandardOutput()+process.readAllStandardError();
        save(name+"-cli.txt",output);
        return output;
    };
    const auto cliHand=marked(runCli("handwritten.cmd")),cliGen=marked(runCli("generated.cmd"));
    save("engine-handwritten.txt",engineHand.join('\n').toUtf8());
    save("active-generated.txt",activeGen.join('\n').toUtf8());
    log<<"engine handwritten: "<<engineHand.join(" | ")<<'\n'<<"active generated:   "<<activeGen.join(" | ")<<'\n'
       <<"CLI handwritten:    "<<cliHand.join(" | ")<<'\n'<<"CLI generated:      "<<cliGen.join(" | ")<<'\n';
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
    double largest=0;
    const bool shape=engineHand.size()==14 && engineHand.contains("21ac1 cg 1") && engineHand.contains("21ac1 done") &&
                     engineHand.contains("21ac1 vertices 194") && engineHand.contains("21ac1 autodisplay 1") &&
                     engineHand.contains("WARNING 1254") && !engineHand.join(' ').contains("ERROR");
    check(shape,"the handwritten program prints its 13 report lines and only the measured WARNING 1254 "
                "(clipped on a non-torus model)");
    check(agree(engineHand,activeGen,&largest) && agree(engineHand,cliHand,&largest) &&
          agree(engineHand,cliGen,&largest),
          QString("handwritten and generated text agree in a separate real engine, the active engine and the CLI "
                  "(largest relative difference %1, 1e-9 allowed)").arg(largest));

    log<<"checks "<<count<<'\n'<<"RESULT "<<(passed?"PASS":"FAIL")<<'\n'; log.flush();
    return passed?0:1;
}
