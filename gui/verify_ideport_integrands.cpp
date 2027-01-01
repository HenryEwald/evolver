// 21j gate: constraint and boundary energy and content integrands.
//
// D-238 Task 34 (ide-port-integrands): the Constraints, Author and Expression
// docks became text typed in the Editor. Through the Editor, the active
// engine, a separate real engine and the plain CLI (engine-adjacent evolver.exe -p1):
//   1. what the engine reads, refuses or silently ignores in an integrand is
//      measured live on the CLI (component counts, order, spellings,
//      content_rank, partner_hitting, a boundary parameter, an equation) and
//      the author document accepts exactly the forms the engine integrates;
//   2. fe/mound.fe opened in the Editor with e1 typed without the WALLT
//      macro, applied in the active engine, and fe/mound.fe in a separate
//      engine with the same commands: energies, volumes and constraint
//      residuals agree;
//   3. fe/mound.fe, qmound, tankex and column import with no source-only
//      region of the rows; each integrand re-spelled in the Editor as the
//      canonical tree changes only integrand bytes, and the patched file
//      runs in the CLI like the handwritten one;
//   4. whole energy/content blocks and content_rank are Editor edits, and
//      Undo restores the bytes;
//   5. the body rule: rims on a constraint or boundary with content are
//      closed by it; only rims without content are named open;
//   6. the Editor's manual index has the datafile manual's declaration
//      sections; the sample datafiles hold no source-only region of the rows.
#include "authoring/editordocument.h"
#include "authoring/expression.h"
#include "authoring/sourceimport.h"
#include "engine.h"
#include "verify_ideport.h"
#include "ide/editorworkspace.h"
#include "ide/feeditor.h"
#include "ide/manualindex.h"
#include "shell.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDir>
#include <QDockWidget>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QItemSelectionModel>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QProcess>
#include <QPushButton>
#include <QRegularExpression>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QTableWidget>
#include <QTextStream>
#include <QTreeWidget>
#include <QUrl>
#include <QtTest/QTest>
#include <cmath>

using namespace Authoring;
using namespace Authoring::Expressions;

namespace {

// The body of the probe datafiles: fe/mound.fe's drop without its table.
const char *probeBody=
    "vertices\n"
    "1   0.0  0.0 0.0  constraint 1\n2   1.0  0.0 0.0  constraint 1\n"
    "3   1.0  1.0 0.0  constraint 1\n4   0.0  1.0 0.0  constraint 1\n"
    "5   0.0  0.0 1.0\n6   1.0  0.0 1.0\n7   1.0  1.0 1.0\n8   0.0  1.0 1.0\n"
    "edges\n"
    "1   1 2    constraint 1\n2   2 3    constraint 1\n3   3 4    constraint 1\n4   4 1    constraint 1\n"
    "5   5 6\n6   6 7\n7   7 8\n8   8 5\n9   1 5\n10  2 6\n11  3 7\n12  4 8\n"
    "faces\n"
    "1   1 10 -5  -9\n2   2 11 -6 -10\n3   3 12 -7 -11\n4   4  9 -8 -12\n5   5  6  7   8\n"
    "bodies\n"
    "1   1 2 3 4 5   volume 1\n";

// One probe: a declaration block, whether the author document should accept
// it, what the CLI prints for it, and what the refusal names.
struct Probe {
    QString name;
    QString base;        // "drop" (probeBody), "column" or "slide"
    QString block;       // declaration text replacing the base's
    bool accept=false;
    QStringList engine;  // substrings the CLI output contains
    QString refusal;     // substring of the author document's refusal
    QString note;
};

// Lines that start with `21j `, prompts removed, as label -> value.
QMap<QString,QString> marked(const QByteArray &bytes)
{
    QMap<QString,QString> values;
    for(auto line: QString::fromUtf8(bytes).replace("\r\n","\n").split('\n')) {
        line=line.trimmed();
        for(const auto &prompt: {QStringLiteral("Enter command:"),QStringLiteral("more>")})
            while(line.startsWith(prompt)) line=line.mid(prompt.size()).trimmed();
        const auto m=QRegularExpression("^21j (\\S+ \\S+) (\\S+)$").match(line);
        if(m.hasMatch()) values.insert(m.captured(1),m.captured(2));
    }
    return values;
}

bool hasOpaqueNode(const Expr &e)
{
    if(e.kind==Kind::Opaque) return true;
    for(const auto &c: e.children) if(hasOpaqueNode(c)) return true;
    return false;
}

}

int verifyIdePortIntegrands(Shell &shell,Engine &active,const QString &engineExecutable,const QString &directory)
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
    QDir().mkpath(evidence("probes"));
    const auto evolverPath=QDir::toNativeSeparators(root.filePath("fe"))+";"+QDir::toNativeSeparators(root.filePath("doc"));
    auto cliOn=[&](const QString &name,const QString &datafile,const QStringList &commands) {
        QProcess process;
        auto environment=QProcessEnvironment::systemEnvironment();
        environment.insert("EVOLVERPATH",evolverPath);
        process.setProcessEnvironment(environment);
        process.setProcessChannelMode(QProcess::MergedChannels);
        process.setWorkingDirectory(root.absolutePath());
        process.setProgram(QFileInfo(engineExecutable).dir().filePath("evolver.exe"));
        process.setArguments({"-p1",datafile});
        process.start();
        process.write((commands.join('\n')+"\nq\nq\n").toUtf8());
        process.closeWriteChannel();
        if(!process.waitForFinished(180000)) { process.kill(); process.waitForFinished(5000); }
        const auto out=process.readAll();
        writePath(evidence("cli/"+name+".txt"),out+"\n[exit code "+QByteArray::number(process.exitCode())+"]\n");
        return out;
    };
    // The engine's %.17g text, compared exactly and within a relative 1e-12.
    struct Compare { int values=0,identical=0,within=0; double worst=0; QStringList rows; };
    auto compare=[&](const QMap<QString,QString> &generated,const QMap<QString,QString> &handwritten) {
        Compare c;
        for(auto it=handwritten.cbegin();it!=handwritten.cend();++it) {
            const auto g=generated.value(it.key());
            ++c.values;
            const double a=g.toDouble(),b=it.value().toDouble();
            const bool residual=it.key().endsWith("residual");
            const double difference=residual?std::fabs(a):std::fabs(a-b)/qMax(1e-300,std::fabs(b));
            const bool ok=residual?(std::fabs(a)<1e-12 && std::fabs(b)<1e-12):difference<1e-12;
            c.identical+=g==it.value(); c.within+=ok && !g.isEmpty();
            if(!g.isEmpty()) c.worst=qMax(c.worst,residual?qMax(std::fabs(a),std::fabs(b)):difference);
            c.rows<<it.key()+"\t"+g+"\t"+it.value()+"\t"+(g==it.value()?"identical":ok?"within 1e-12":"DIFFERENT");
        }
        return c;
    };

    // ---- 0. prerequisite and the active simulation ------------------------------------------
    check(readPath("planning/gui/validation/21i-references/checks.txt").contains("RESULT PASS"),
          "prerequisite: the 21i gate evidence records RESULT PASS");
    check(wait([&] { return active.ready && active.haveState; }),"active simulation reaches a ready boundary");

    // ---- 1. the engine's integrand rules, measured live, against the author document ---------
    const auto columnBytes=readPath("fe/column.fe");
    const auto column=QString::fromUtf8(columnBytes.left(columnBytes.indexOf("\nread"))).replace("\r\n","\n")+"\n";
    const auto slideBytes=readPath("fe/slidestr.fe");
    const auto slide=QString::fromUtf8(slideBytes.left(slideBytes.indexOf("\nread"))).replace("\r\n","\n")+"\n";
    const QString moundEnergy="energy:\ne1: -(-cos(angle*pi/180)*y)\ne2: 0\ne3: 0";
    const QString columnHead="BOUNDARY 1  PARAMETERS 1";
    const QString slideContent="content:\nc1: log(x)*SHARP - STEEP*x    // note this is indefinite integral of y";
    const QVector<Probe> probes={
        {"none","drop","constraint 1\nformula: x3 = 0",true,{},{},"no integrand: the reference energy"},
        {"base","drop","constraint 1\nformula: x3 = 0\n"+moundEnergy,true,{"E1: -(-cos(angle*pi/180)*y)"},{},""},
        {"nocolon","drop","constraint 1\nformula: x3 = 0\nENERGY\nE1 -(-cos(angle*pi/180)*y)\nE2 0\nE3: 0",true,
         {"E1: -(-cos(angle*pi/180)*y)"},{},"keyword and components in capitals, no colon"},
        {"sameline","drop","constraint 1\nformula: x3 = 0\nenergy: e1: -(-cos(angle*pi/180)*y)\ne2: 0\ne3: 0",true,
         {"E1: -(-cos(angle*pi/180)*y)"},{},"e1 on the keyword line"},
        {"cfirst","drop","constraint 1\nformula: x3 = 0\ncontent:\nc1: 0\nc2: 0\nc3: 0\nenergy:\ne1: y\ne2: 0\ne3: 0",true,
         {"CONTENT","E1: y"},{},"content before energy"},
        {"rank","drop","constraint 1 content_rank 2\nformula: x3 = 0\ncontent:\nc1: 0\nc2: 0\nc3: 0",true,
         {"content_rank 2"},{},""},
        {"rankline","drop","constraint 1\ncontent_rank 2\nformula: x3 = 0",true,{"content_rank 2"},{},
         "content_rank on the line after the header"},
        {"rank15","drop","constraint 1 content_rank 1.5\nformula: x3 = 0",false,{"1911"},"1911",
         "a fraction is refused"},
        {"rankx","drop","constraint 1 content_rank x\nformula: x3 = 0",false,{"syntax error"},"content_rank",""},
        {"c2","drop","constraint 1\nformula: x3 = 0\ncontent:\nc1: 0\nc2: 0",false,{"1696"},"1696",""},
        {"e0","drop","constraint 1\nformula: x3 = 0\nenergy:",false,{"3228"},"3228",""},
        {"c4","drop","constraint 1\nformula: x3 = 0\ncontent:\nc1: 0\nc2: 0\nc3: 0\nc4: 0",false,{"1106"},"1106",""},
        {"e7","drop","constraint 1\nformula: x3 = 0\nenergy:\ne1: y\ne2: 0\ne3: 0\ne4: 0\ne5: 0\ne6: 0\ne7: 0",false,
         {"E7: 0","WARNING 1139"},"1139","ignored"},
        {"e1only","drop","constraint 1\nformula: x3 = 0\nenergy:\ne1: y",false,{"1139"},"1139","ignored"},
        {"e4","drop","constraint 1\nformula: x3 = 0\nenergy:\ne1: y\ne2: 0\ne3: 0\ne4: 0",false,{"1139"},"1139","ignored"},
        {"e3c1","drop","constraint 1\nformula: x3 = 0\nenergy:\ne1: y\ne2: 0\ne3: 0\ncontent:\nc1: 0",false,
         {"1695","1253"},"1695","null expressions"},
        {"e2c3","drop","constraint 1\nformula: x3 = 0\nenergy:\ne1: y\ne2: 0\ncontent:\nc1: 0\nc2: 0\nc3: 0",false,
         {"1695","1139"},"1695",""},
        {"order","drop","constraint 1\nformula: x3 = 0\nenergy:\ne2: 0\ne1: y\ne3: 0",false,{"1325"},"out of order",""},
        {"twice","drop","constraint 1\nformula: x3 = 0\nenergy:\ne1: y\ne2: 0\ne3: 0\nenergy:\ne1: 2*y\ne2: 0\ne3: 0",false,
         {"E1: 2*y"},"second energy","the engine keeps the last block"},
        {"ep","drop","constraint 1\nformula: x3 = 0\nenergy:\ne1: p1\ne2: 0\ne3: 0",false,{"E1: p1"},
         "boundary parameter","vertex parameter, not x"},
        {"eeq","drop","constraint 1\nformula: x3 = 0\nenergy:\ne1: y = 0\ne2: 0\ne3: 0",false,{"E1: y\n"},"equation",
         "read silently as y"},
        {"ex4","drop","constraint 1\nformula: x3 = 0\nenergy:\ne1: x4\ne2: 0\ne3: 0",false,{"1447"},"only 3 coordinates",""},
        {"column","column",columnHead,true,{"E2: 980*(ZH)^2/2*x","C2: ZH*x"},{},"fe/column.fe without its read section"},
        {"bph","column","BOUNDARY 1  PARAMETERS 1 convex partner_hitting content_rank 3",true,
         {"PARTNER_HITTING","content_rank 3"},{},""},
        {"bflag","column","BOUNDARY 1  PARAMETERS 1\ncontent_rank 3",true,{"content_rank 3"},{},"on the next line"},
        {"bflag2","column","BOUNDARY 1  partner_hitting PARAMETERS 1",false,{"1672"},"",
         "flags before PARAMETERS: not read as a boundary"},
        {"bc2","column",columnHead+"__drop c3",false,{"1449"},"1381",""},
        {"bep","column",columnHead+"__e1 p1",false,{"E1: p1"},"boundary parameter","read silently"},
        {"be6","column",columnHead+"__e6",false,{"E6: 0"},"vector field","six slots, only three coordinates"},
        {"be7","column",columnHead+"__e7",false,{"ERROR 1106"},"1106","boundary limit"},
        {"bcontent1","column",columnHead+"__content1",false,{"1253"},"1381","null expressions"},
        {"brx","column","BOUNDARY 1  PARAMETERS 1 content_rank p1",false,{"1325"},"content_rank",""},
        {"slide","slide",slideContent,true,{"CONTENT"},{},"fe/slidestr.fe, a string"},
        {"slidec2","slide","content:\nc1: log(x)*SHARP - STEEP*x\nc2: 0",false,{},"string model",
         "the content is not integrated, so the area differs from slide"},
    };
    QMap<QString,QString> probeEnergy;
    int probeAgree=0;
    QStringList probeTable,probeDiffer;
    for(const auto &p: probes) {
        QString text;
        if(p.base=="drop") text="parameter angle = 45\n"+p.block+"\n\n"+QString::fromLatin1(probeBody);
        else if(p.base=="slide") text=QString(slide).replace(slideContent,p.block);
        else {
            text=column;
            const auto marker=p.block.indexOf("__");
            const auto head=marker<0?p.block:p.block.left(marker),edit=marker<0?QString():p.block.mid(marker+2);
            text.replace(columnHead,head);
            if(edit=="drop c3") text.replace("c3: 0\nENERGY","ENERGY");
            if(edit=="e1 p1") text.replace("e1: 0","e1: p1");
            if(edit=="e6" || edit=="e7")
                text.replace("e3: 0","e3: 0\ne4: 0\ne5: 0\ne6: 0"+QString(edit=="e7"?"\ne7: 0":""));
            if(edit=="content1") text.replace("c2: ZH*x\nc3: 0\n","");
        }
        const auto path=evidence("probes/"+p.name+".fe");
        writePath(path,text.toUtf8());
        const auto out=QString::fromUtf8(cliOn("probe-"+p.name,path,{p.base=="column"?"list boundary 1":"list constraint 1","g 5",
            "printf \"21j probe energy %.17g\\n\", total_energy"})).replace("\r\n","\n");
        const auto energy=marked(out.toUtf8()).value("probe energy");
        probeEnergy.insert(p.name,energy);
        bool engineOk=true;
        for(const auto &s: p.engine) {
            // 2.70a pads unary minus. Match the entire component, including both signs and grouping.
            if(s=="E1: -(-cos(angle*pi/180)*y)")
                engineOk&=out.contains(QRegularExpression(
                    R"((?m)^E1: *-\( *-cos\(angle\*pi/180\)\*y\) *$)"));
            else engineOk&=out.contains(s);
        }
        const auto imported=SourceDocument::importRoot(text.toUtf8(),path);
        QStringList errors;
        for(const auto &d: imported.diagnostics()) errors<<d.message;
        for(const auto &d: imported.document().validate()) if(d.severity==Diagnostic::Error) errors<<d.message;
        bool opaque=false;
        for(const auto &r: imported.opaqueRegions())
            opaque|=r.coverageId=="data.constraints" || r.coverageId=="data.boundaries";
        const bool accepted=imported.currentTextValid() && !ModelDocument::hasErrors(imported.document().validate()) && !opaque;
        const bool refusalOk=p.accept || p.refusal.isEmpty() || errors.join(" | ").contains(p.refusal);
        const bool ok=engineOk && accepted==p.accept && refusalOk;
        probeAgree+=ok;
        probeTable<<p.name+"\tauthor "+(accepted?"accepts":"refuses")+"\tengine "+(engineOk?"as measured":"DIFFERENT")+
                    "\tenergy "+energy+"\t"+p.note+"\t"+(errors.isEmpty()?(opaque?QString("source-only region"):QString()):
                                                           errors.first().left(160));
        if(!ok) probeDiffer<<p.name;
    }
    writePath(evidence("probes.txt"),("probe\tauthor\tengine\tenergy after g 5\tnote\tfirst refusal\n"+
                                      probeTable.join('\n')+"\n").toUtf8());
    check(probeAgree==probes.size(),
          QString("the author document accepts exactly the integrand forms the engine integrates: %1/%2 probes, measured "
                  "live on the CLI (probes.txt, cli/probe-*.txt)%3").arg(probeAgree).arg(probes.size())
              .arg(probeDiffer.isEmpty()?QString():"; differ: "+probeDiffer.join(" ")));
    check(!probeEnergy.value("base").isEmpty() && probeEnergy.value("base")!=probeEnergy.value("none") &&
          probeEnergy.value("nocolon")==probeEnergy.value("base") && probeEnergy.value("sameline")==probeEnergy.value("base"),
          "the capitalized, colon-less and same-line spellings integrate the same energy as e1: on its own line ("+
          probeEnergy.value("base")+"; without the integrand "+probeEnergy.value("none")+")");
    check(!probeEnergy.value("none").isEmpty() && probeEnergy.value("e1only")==probeEnergy.value("none") &&
          probeEnergy.value("e4")==probeEnergy.value("none") && probeEnergy.value("e7")==probeEnergy.value("none"),
          "an energy of 1, 4 or 7 components in R^3 is ignored with warning 1139 by the engine (energy equals the no-integrand "
          "energy), which is why the author document refuses it");

    // This energy has no lower bound, so ep records the path of the step search. The search tries the scale limit
    // itself (FIX-262): the first step has scale 0.789648 and energy 0.5869 (0.730622 and 0.6090 before the one residual
    // scale of FIX-518). Steps of fixed scale show the minimum near 0.9.
    check(probeEnergy.value("ep")=="-6.7778363462978426" && probeEnergy.value("bep")=="12.069554830506648" &&
          probeEnergy.value("column")=="11.755395565147678" && probeEnergy.value("be6")==probeEnergy.value("column"),
          "p1 reads a vertex parameter in an edge integrand and changes both energies (column control e1 = 0)");

    // ---- 2. fe/mound.fe typed in the Editor ---------------------------------------------------
    // D-238 Task 34: the Constraints dock, the Author tables and the
    // Expression builder are removed. The Editor document is fe/mound.fe with
    // e1 typed as the builder wrote it, -((-cos(angle*pi/180))*y), without the
    // WALLT macro.
    auto *ws=IdePort::enter(shell);
    check(ws!=nullptr,"the Editor workspace is shown");
    QString why;
    const auto moundBytes=readPath("fe/mound.fe");
    const auto generatedPath=evidence("mound-editor.fe");
    writePath(generatedPath,moundBytes);
    const int moundDoc=IdePort::open(shell,generatedPath,&why);
    const QString e1Text="-((-cos(angle*pi/180))*y)";
    const bool e1Typed=moundDoc>=0 && IdePort::patch(shell,moundDoc,"e1: -(WALLT*y)","e1: "+e1Text) && ws->save(moundDoc,&why);
    const auto reimported=SourceDocument::importRoot(readPath(generatedPath),generatedPath);
    check(e1Typed && reimported.currentTextValid() && reimported.opaqueRegions().isEmpty() &&
          reimported.document().constraints.value(0).integrands.energy.value(0)==e1Text,
          "e1 typed in the Editor re-imports as the constraint's typed integrand with no source-only region "+why);
    const QStringList moundScript={
        "printf \"21j load energy %.17g\\n\", total_energy",
        "printf \"21j load volume %.17g\\n\", body[1].volume",
        "g 10", "r", "g 10",
        "printf \"21j g10 energy %.17g\\n\", total_energy",
        "printf \"21j g10 volume %.17g\\n\", body[1].volume",
        "printf \"21j g10 residual %.17g\\n\", max(vertex where on_constraint 1, abs(z))",
        "angle := 45", "recalc", "g 20",
        "printf \"21j a45 energy %.17g\\n\", total_energy",
        "printf \"21j a45 volume %.17g\\n\", body[1].volume",
        "printf \"21j a45 residual %.17g\\n\", max(vertex where on_constraint 1, abs(z))",
        "angle := 30", "recalc", "g 20",
        "printf \"21j a30 energy %.17g\\n\", total_energy",
        "printf \"21j a30 volume %.17g\\n\", body[1].volume",
        "printf \"21j a30 residual %.17g\\n\", max(vertex where on_constraint 1, abs(z))"};
    const auto generation=active.stateGeneration;
    check(IdePort::apply(shell,generatedPath,120000,&why) && active.stateGeneration>generation,
          "Apply loads the Editor's mound into the active simulation "+why);
    Engine probe(nullptr);
    probe.options={"-p1"};
    probe.launch(engineExecutable,root.filePath("fe/mound.fe"),root.absolutePath());
    check(wait([&] { return (probe.ready && probe.haveState) || probe.failed || probe.finished; }) &&
          probe.ready && !probe.failed,"a separate real engine loads fe/mound.fe");
    QString printed;
    const bool ranEditor=IdePort::runText(shell,moundScript.join('\n')+"\n",180000,&printed,&why);
    int sentHand=0;
    for(const auto &command: moundScript) {
        if(!probe.submit(command)) break;
        ++sentHand;
        QTest::qWait(1);
        if(!wait([&] { return (probe.ready && !probe.busy()) || probe.failed || probe.finished; })) break;
    }
    wait([&] { return marked(probe.stdoutBytes).size()>=11; },20000);
    const auto engineCompare=compare(marked(printed.toUtf8()),marked(probe.stdoutBytes));
    writePath(evidence("mound-engines.txt"),("value\tEditor (active engine)\tfe/mound.fe (separate engine)\tresult\n"+
                                             engineCompare.rows.join('\n')+"\n").toUtf8());
    check(ranEditor && sentHand==moundScript.size() && engineCompare.values==11 && engineCompare.within==11,
          QString("the Editor's mound and fe/mound.fe print the same energy, volume and constraint residual at "
                  "angle 90, 45 and 30 in two real engines: %1/%2 within 1e-12 (%3 identical, worst relative difference or "
                  "residual %4; mound-engines.txt)").arg(engineCompare.within).arg(engineCompare.values)
              .arg(engineCompare.identical).arg(engineCompare.worst,0,'g',3));
    log<<"mound energies: angle 90 "<<marked(probe.stdoutBytes).value("g10 energy")<<", 45 "
       <<marked(probe.stdoutBytes).value("a45 energy")<<", 30 "<<marked(probe.stdoutBytes).value("a30 energy")<<'\n';
    probe.stop();
    wait([&] { return probe.finished; },10000);

    // ---- 3. the four datafiles: import, re-spell in the Editor, run ----------------------------
    struct Fixture { QString file; QStringList script; };
    const QStringList common={"g 10","r","g 10","printf \"21j g10 energy %.17g\\n\", total_energy"};
    const QVector<Fixture> fixtures={
        {"mound.fe",common+QStringList{"printf \"21j g10 volume %.17g\\n\", body[1].volume",
            "printf \"21j g10 residual %.17g\\n\", max(vertex where on_constraint 1, abs(z))",
            "angle := 45","recalc","g 20","printf \"21j a45 energy %.17g\\n\", total_energy"}},
        {"qmound.fe",common+QStringList{"printf \"21j g10 vol %.17g\\n\", vol.value",
            "printf \"21j g10 residual %.17g\\n\", max(vertex where on_constraint 1, abs(z))"}},
        {"tankex.fe",common+QStringList{"printf \"21j g10 volume %.17g\\n\", body[1].volume",
            "printf \"21j g10 residual %.17g\\n\", max(vertex where on_constraint 1, abs(y))",
            "printf \"21j g10 wall %.17g\\n\", max(vertex where on_constraint 2, abs(x^2+z^2-1))"}},
        {"column.fe",common+QStringList{"printf \"21j g10 volume %.17g\\n\", body[1].volume"}}};
    int fixturesOk=0;
    QStringList fixtureRows;
    for(const auto &fixture: fixtures) {
        const auto path=root.filePath("fe/"+fixture.file);
        const auto original=readPath(path);
        const auto imported=SourceDocument::importRoot(original,path);
        const bool opened=imported.currentTextValid();
        int opaqueRows=0,components=0,typed=0;
        for(const auto &r: imported.opaqueRegions())
            opaqueRows+=r.coverageId=="data.constraints" || r.coverageId=="data.boundaries";
        // Each integrand component re-spelled as the canonical tree, typed in
        // the Editor in file order over its own text.
        const auto patchedPath=evidence(QString(fixture.file).replace(".fe","-respelled.fe"));
        writePath(patchedPath,original);
        const int doc=IdePort::open(shell,patchedPath,&why);
        Ide::FeEditor *ed=ws->editorAt(doc);
        Context integrand; integrand.where=Context::MethodIntegrand; integrand.allowUnknownSymbols=true;
        integrand.spaceDimension=imported.document().settings.spaceDimension;
        QVector<Ide::TextEdit> edits;
        const QString text=ed?ed->text():QString();
        qsizetype from=0;
        auto respell=[&](const QVector<QString> &list) {
            for(const auto &component: list) {
                ++components;
                const auto parsed=parse(component,integrand);
                if(!parsed.expr || hasOpaqueNode(*parsed.expr)) continue;
                ++typed;
                const auto canonical=emitSource(*parsed.expr);
                const qsizetype at=text.indexOf(component,from);
                if(at<0) continue;
                from=at+component.size();
                if(canonical!=component) edits.append({at,at+component.size(),canonical});
            }
        };
        for(const auto &c: imported.document().constraints) { respell(c.integrands.energy); respell(c.integrands.content); }
        for(const auto &b: imported.document().boundaries) { respell(b.integrands.energy); respell(b.integrands.content); }
        const bool editorOk=ed && (edits.isEmpty() || ed->applyTextEdits(edits)) && ws->save(doc,&why);
        const auto patched=readPath(patchedPath);
        // Only integrand component lines may differ.
        const auto a=QString::fromUtf8(original).split('\n'),b=QString::fromUtf8(patched).split('\n');
        bool onlyIntegrands=a.size()==b.size();
        int changedLines=0;
        for(int i=0;onlyIntegrands && i<a.size();++i) if(a[i]!=b[i]) {
            ++changedLines;
            onlyIntegrands&=QRegularExpression("^\\s*(energy:?\\s+)?[eEcC][1-9]",QRegularExpression::CaseInsensitiveOption)
                                .match(a[i]).hasMatch();
        }
        const auto handOut=cliOn(fixture.file+"-handwritten",path,fixture.script);
        const auto patchedOut=cliOn(fixture.file+"-respelled",patchedPath,fixture.script);
        const auto c=compare(marked(patchedOut),marked(handOut));
        const bool ok=opened && opaqueRows==0 && components>0 && typed==components && editorOk && onlyIntegrands &&
                      c.values>=2 && c.within==c.values;
        fixturesOk+=ok;
        fixtureRows<<QString("%1: imported %2, source-only regions of the rows %3, components %4 typed %5, Editor %6, "
                             "changed lines %7 (integrand lines only: %8), values %9 within 1e-12 %10 identical %11 "
                             "worst %12").arg(fixture.file).arg(opened).arg(opaqueRows).arg(components).arg(typed)
                         .arg(editorOk).arg(changedLines).arg(onlyIntegrands).arg(c.values).arg(c.within).arg(c.identical)
                         .arg(c.worst,0,'g',3);
        writePath(evidence(QString(fixture.file).replace(".fe","-values.txt")),
                  ("value\trespelled\thandwritten\tresult\n"+c.rows.join('\n')+"\n").toUtf8());
    }
    for(const auto &row: fixtureRows) log<<"fixture "<<row<<'\n';
    check(fixturesOk==fixtures.size(),
          QString("fe/mound.fe, qmound, tankex and column import with no source-only region of the rows, every integrand "
                  "component is a typed tree, re-spelling them in the Editor changes only integrand lines, and the "
                  "patched files print the same energies, volumes and residuals in the CLI: %1/%2")
              .arg(fixturesOk).arg(fixtures.size()));

    // ---- 4. whole blocks and content_rank as Editor edits -------------------------------------
    {
        const auto original=readPath("fe/mound.fe");
        const auto copy=evidence("mound-blocks.fe");
        writePath(copy,original);
        const int doc=IdePort::open(shell,copy,&why);
        Ide::FeEditor *ed=ws->editorAt(doc);
        auto bytes=[&] { return IdePort::bytes(shell,doc); };
        // Add a content block after e3.
        bool added=false;
        if(ed) {
            const QString text=ed->text();
            const qsizetype at=text.indexOf('\n',text.indexOf("e3: 0"))+1;
            added=at>0 && ed->applyTextEdits({Ide::TextEdit{at,at,"  content:\n    c1: 0\n    c2: 0\n    c3: 0\n"}});
        }
        const QByteArray newline=original.contains("\r\n")?"\r\n":"\n";
        auto expected=original;
        const auto e3=expected.indexOf("e3: 0");
        const auto e3End=expected.indexOf('\n',e3)+1;
        expected.insert(e3End,"  content:"+newline+"    c1: 0"+newline+"    c2: 0"+newline+"    c3: 0"+newline);
        const auto addedBytes=bytes();
        const bool addedOk=added && QString::fromUtf8(addedBytes).replace("\r\n","\n")==QString::fromUtf8(expected).replace("\r\n","\n") &&
            SourceDocument::importRoot(addedBytes,copy).document().constraints.value(0).integrands.content.size()==3;
        check(addedOk,"a content block typed after the last integrand line of constraint 1 is read as its content; "
                      "every other line of fe/mound.fe is kept");
        if(ed) ed->undo();
        const bool undone=bytes()==original;
        // Remove the energy block.
        const QString text=ed?ed->text():QString();
        const qsizetype blockFrom=text.indexOf("energy:  // for contact angle");
        const qsizetype blockTo=text.indexOf('\n',text.indexOf("e3: 0",blockFrom))+1;
        const bool removed=blockFrom>=0 && blockTo>blockFrom && ed->applyTextEdits({Ide::TextEdit{blockFrom,blockTo,QString()}});
        auto without=original;
        const auto from=without.indexOf("energy:  // for contact angle");
        const auto to=without.indexOf('\n',without.indexOf("e3: 0",from))+1;
        without.remove(from,to-from);
        check(undone && removed && bytes()==without &&
              SourceDocument::importRoot(bytes(),copy).document().constraints.value(0).integrands.energy.isEmpty(),
              "Undo restores the bytes; deleting the energy block removes exactly its four lines (the keyword line "
              "with its comment and e1..e3)");
        if(ed) ed->undo();
        // content_rank on the header line.
        auto rankExpected=original;
        rankExpected.replace("constraint 1   /* the table top */","constraint 1 content_rank 2   /* the table top */");
        const bool ranked=IdePort::patch(shell,doc,"constraint 1   /* the table top */","constraint 1 content_rank 2   /* the table top */") &&
                          bytes()==rankExpected &&
                          SourceDocument::importRoot(bytes(),copy).document().constraints.value(0).integrands.contentRank=="2";
        check(ranked,"content_rank 2 typed into the header line after the label is read; the comment stays");
        if(ed) ed->undo();
        check(bytes()==original,"Undo restores fe/mound.fe byte for byte");
        auto fieldExpected=original;
        fieldExpected.replace("e1: -(WALLT*y)","e1: -(WALLT*y*1)");
        check(IdePort::patch(shell,doc,"e1: -(WALLT*y)","e1: -(WALLT*y*1)") && bytes()==fieldExpected,
              "an e1 edit changes only its bytes (-(WALLT*y) to -(WALLT*y*1))");
        if(ed) { ed->undo(); ed->setModified(false); }
    }

    // ---- 5. the body rule -------------------------------------------------------------------------
    {
        const auto tank=SourceDocument::importRoot(readPath("fe/tankex.fe"),root.filePath("fe/tankex.fe"));
        QString openWarning;
        for(const auto &d: tank.document().validate()) if(d.code=="open_body") openWarning=d.message;
        check(tank.currentTextValid() && openWarning.contains("edge(s) 1, 2, 3, 4 bound") &&
              openWarning.contains("closed by the content integral of constraint 2"),
              "fe/tankex.fe: rims 5-8 lie on constraint 2 and are closed by its content integral; only rims 1-4 on the "
              "flat base (no content) are named open: "+openWarning.left(160));
        auto closed=tank.document();
        closed.constraints[0].integrands.content={"0","0","0"};
        bool open=false, anyError=false;
        for(const auto &d: closed.validate()) { open|=d.code=="open_body"; anyError|=d.severity==Diagnostic::Error; }
        check(!open && !anyError,"with a content integrand on constraint 1 too, every rim is closed by content and "
              "the body has no open_body warning");
        const auto col=SourceDocument::importRoot(readPath("fe/column.fe"),root.filePath("fe/column.fe"));
        QString columnWarning;
        for(const auto &d: col.document().validate()) if(d.code=="open_body") columnWarning=d.message;
        check(col.currentTextValid() && columnWarning.contains("edge(s) 7, 8, 9, 10, 11, 12") &&
              columnWarning.contains("closed by the content integral of boundary 1"),
              "fe/column.fe: the top ring on boundary 1 is closed by its content integral (fixed edges included, "
              "src/calcforc.c); the bottom ring on boundary 2 at z = 0 is named open: "+columnWarning.left(160));
    }

    // ---- 6. manual, JSON and the corpus -------------------------------------------------------------
    {
        const auto column=SourceDocument::importRoot(readPath("fe/column.fe"),root.filePath("fe/column.fe")).document();
        check(column.boundaries.value(0).integrands.content.value(1)=="ZH*x",
              "fe/column.fe's boundary 1 reads c2 = ZH*x");
        const auto manual=QString::fromLatin1(readPath("doc/datafile.htm"));
        check(manual.contains("<a name=\"constraint decl\">") && manual.contains("<a name=\"boundary decl\">") &&
              ws->manualIndex().topic("datafile.htm","constraint decl") && ws->manualIndex().topic("datafile.htm","boundary decl"),
              "the Editor's manual index has doc/datafile.htm#constraint decl and #boundary decl (anchors present)");
        auto json=SourceDocument::importRoot(readPath("fe/mound.fe"),root.filePath("fe/mound.fe")).document();
        json.boundaries.append(Boundary{newAuthorId(),"9",1,{"p1","0","0"},false,false,
                                        DeclarationIntegrands{{"0","y","0"},{"x","0","0"},"2"},true});
        QList<Diagnostic> ignored;
        const auto back=ModelDocument::deserialize(json.serialize(),&ignored);
        check(back && back->toJson()==json.toJson() && back->boundaries.last().partnerHitting &&
              back->boundaries.last().integrands.contentRank=="2" &&
              back->emitCanonical().source==json.emitCanonical().source,
              "the author JSON keeps energy, content, content_rank and partner_hitting (additive fields)");

        QStringList rows{"file,valid,constraints_with_integrands,boundaries_with_integrands,components,typed,"
                         "source_only_regions_of_rows"};
        int regions=0,componentsAll=0,typedAll=0,files=0,componentsV14=0;
        // Sample datafiles added after V14 (capillary channels); they must be
        // typed too, but are not part of V14's count.
        const QStringList afterV14{"channel-ellipse.fe","channel-stadium-sector.fe","channel-stadium.fe","ellipse-tube.fe"};
        for(const auto &name: QDir(root.filePath("fe")).entryList({"*.fe"},QDir::Files,QDir::Name)) {
            const auto imported=SourceDocument::importRoot(readPath("fe/"+name),root.filePath("fe/"+name));
            const auto &d=imported.document();
            int fileRegions=0,withC=0,withB=0,fileComponents=0,fileTyped=0;
            for(const auto &r: imported.opaqueRegions())
                fileRegions+=r.coverageId=="data.constraints" || r.coverageId=="data.boundaries";
            Context integrand; integrand.where=Context::MethodIntegrand; integrand.allowUnknownSymbols=true;
            integrand.spaceDimension=d.settings.spaceDimension;
            auto count=[&](const DeclarationIntegrands &in) {
                for(const auto &list: {in.energy,in.content}) for(const auto &text: list) {
                    ++fileComponents;
                    const auto parsed=parse(text,integrand);
                    fileTyped+=parsed.expr && !hasOpaqueNode(*parsed.expr);
                }
            };
            for(const auto &c: d.constraints) if(!c.integrands.energy.isEmpty() || !c.integrands.content.isEmpty()) { ++withC; count(c.integrands); }
            for(const auto &b: d.boundaries) if(!b.integrands.energy.isEmpty() || !b.integrands.content.isEmpty()) { ++withB; count(b.integrands); }
            regions+=fileRegions; componentsAll+=fileComponents; typedAll+=fileTyped; ++files;
            if(!afterV14.contains(name)) componentsV14+=fileComponents;
            rows<<QString("%1,%2,%3,%4,%5,%6,%7").arg(name).arg(imported.currentTextValid()).arg(withC).arg(withB)
                      .arg(fileComponents).arg(fileTyped).arg(fileRegions);
        }
        writePath(evidence("corpus-integrands.csv"),(rows.join('\n')+"\n").toUtf8());
        // V14 counted 46 source-only lines: 31 components and 15 energy/content
        // keyword lines (34 constraint lines in 6 files, 12 in fe/column.fe).
        // The capillary-channel samples added since (channel-*.fe,
        // ellipse-tube.fe, ...) bring more components; every one is typed.
        check(regions==0 && componentsAll>=31 && typedAll==componentsAll,
              QString("the %1 sample datafiles hold no source-only region of data.constraints or data.boundaries; all "
                      "%2 integrand components (V14's 31 and the later samples') are typed trees "
                      "(corpus-integrands.csv)").arg(files).arg(componentsAll));
        // The data.boundaries fixture (gui/authoring/fixtures.csv): fe/cat.fe.
        const auto cat=SourceDocument::importRoot(readPath("fe/cat.fe"),root.filePath("fe/cat.fe"));
        int catRegions=0,catParameterized=0;
        for(const auto &r: cat.opaqueRegions()) catRegions+=r.coverageId=="data.boundaries";
        for(const auto &v: cat.document().vertices) catParameterized+=!v.properties.boundary.isEmpty();
        const auto catOut=QString::fromUtf8(cliOn("cat-load","fe/cat.fe",{"list boundary 1","list boundary 2"}));
        check(cat.currentTextValid() && catRegions==0 && cat.document().boundaries.size()==2 && catParameterized==12 &&
              catOut.contains("BOUNDARY 1") && catOut.contains("BOUNDARY 2") && !catOut.contains("ERROR"),
              "fixture fe/cat.fe (data.boundaries): 2 boundaries and 12 parameterized vertices import with no "
              "source-only region, and the CLI loads and lists both boundaries");
    }

    ws->setCurrent(moundDoc);
    QTest::qWait(100);
    check(shell.grab().save(evidence("21j-integrands.png")),"Editor screenshot saved as evidence");
    IdePort::leave(shell);
    log<<"checks "<<count<<'\n'<<"RESULT "<<(passed?"PASS":"FAIL")<<'\n';
    return passed?0:1;
}
