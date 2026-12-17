// 21k gate: element values and the orientation preview.
//
// D-238 Task 34 (ide-port-element-values): the Author, Constraints and
// Expression dock gestures became text typed in the Editor. Through the
// Editor, the active engine, a separate engine and the plain CLI (-p1):
//   1. what the datafile reader takes, ignores or refuses in an element line
//      (color, frontcolor, backcolor, density/tension, tag, original, opacity,
//      pressure, volconst, body density) is measured live on the CLI, and
//      the author document accepts exactly the forms the reader takes; each
//      accepted probe's canonical emission prints the same values in the CLI;
//   2. the V14 reference cube (parameter-valued coordinates) opened in the
//      Editor with `original 101` typed on vertex 1, applied in the active
//      simulation, prints what the handwritten reference prints in a
//      separate real engine;
//   3. fe/phelanc.fe's colors and fe/catbody.fe's volconst import with no
//      source-only region; typed back in the Editor on copies without them,
//      they print the same values as the handwritten files in the CLI; a
//      value edit changes only its bytes and Undo restores them;
//   4. the manual link, the author JSON and the sample corpus.
#include "authoring/editordocument.h"
#include "authoring/expression.h"
#include "authoring/sourceimport.h"
#include "engine.h"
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
#include <QVector3D>
#include <QtTest/QTest>
#include <cmath>

using namespace Authoring;
using namespace Authoring::Expressions;

namespace {

// A unit cube; probes append words to vertex 1, edge 1, facet 1 and body 1.
const char *cubeBody=
    "vertices\n"
    "1  0.0 0.0 0.0%1\n2  1.0 0.0 0.0\n3  1.0 1.0 0.0\n4  0.0 1.0 0.0\n"
    "5  0.0 0.0 1.0\n6  1.0 0.0 1.0\n7  1.0 1.0 1.0\n8  0.0 1.0 1.0\n"
    "edges\n"
    "1   1 2%2\n2   2 3\n3   3 4\n4   4 1\n5   5 6\n6   6 7\n7   7 8\n8   8 5\n"
    "9   1 5\n10  2 6\n11  3 7\n12  4 8\n"
    "faces\n"
    "1   1 10 -5  -9%3\n2   2 11 -6 -10\n3   3 12 -7 -11\n4   4  9 -8 -12\n5   5  6  7   8\n6  -4 -3 -2  -1\n"
    "bodies\n"
    "1   1 2 3 4 5 6 %4\n";

struct Probe {
    QString name;
    QString header;                    // parameter lines before the cube
    QString vertex,edge,facet,body;    // words appended to element 1's line
    bool accept=false;
    QMap<QString,QString> engine;      // printed value label -> expected value
    QStringList output;                // substrings of the CLI output
    QString refusal;                   // substring of the author refusal
    QString note;
};

// Lines `21k <label> <value>`, prompts removed.
QMap<QString,QString> marked(const QByteArray &bytes)
{
    QMap<QString,QString> values;
    for(auto line: QString::fromUtf8(bytes).replace("\r\n","\n").split('\n')) {
        line=line.trimmed();
        for(const auto &prompt: {QStringLiteral("Enter command:"),QStringLiteral("more>")})
            while(line.startsWith(prompt)) line=line.mid(prompt.size()).trimmed();
        const auto m=QRegularExpression("^21k (\\S+) (\\S+)$").match(line);
        if(m.hasMatch()) values.insert(m.captured(1),m.captured(2));
    }
    return values;
}

}

int verifyIdePortElementValues(Shell &shell,Engine &active,const QString &engineExecutable,const QString &directory)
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
    QDir(evidence("cli")).removeRecursively();
    QDir(evidence("probes")).removeRecursively();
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
    // Values compared exactly and within a relative 1e-12.
    struct Compare { int values=0,identical=0,within=0; double worst=0; QStringList rows; };
    auto compare=[&](const QMap<QString,QString> &generated,const QMap<QString,QString> &handwritten) {
        Compare c;
        for(auto it=handwritten.cbegin();it!=handwritten.cend();++it) {
            const auto g=generated.value(it.key());
            ++c.values;
            const double a=g.toDouble(),b=it.value().toDouble();
            const double difference=std::fabs(a-b)/qMax(1.0,std::fabs(b));
            const bool ok=!g.isEmpty() && difference<1e-12;
            c.identical+=g==it.value(); c.within+=ok;
            if(!g.isEmpty()) c.worst=qMax(c.worst,difference);
            c.rows<<it.key()+"\t"+g+"\t"+it.value()+"\t"+(g==it.value()?"identical":ok?"within 1e-12":"DIFFERENT");
        }
        return c;
    };
    auto valueRows=[&](const SourceDocument &imported) {
        int regions=0;
        for(const auto &r: imported.opaqueRegions())
            regions+=r.coverageId=="data.vertices" || r.coverageId=="data.edges" || r.coverageId=="data.facets" ||
                     r.coverageId=="data.bodies";
        return regions;
    };
    // A source-only region still holding a 21k value keyword.
    static const QRegularExpression valueWord("(?i)(^|\\s)(color|frontcolor|backcolor|density|tension|tag|original|"
                                              "pressure|volconst|opacity)(\\s|$)");
    auto valueRegions=[&](const SourceDocument &imported,const QByteArray &bytes) {
        QStringList found;
        for(const auto &r: imported.opaqueRegions()) {
            if(r.coverageId!="data.element_qualifiers") continue;
            const auto text=QString::fromUtf8(bytes.mid(r.source.byteBegin,r.source.byteEnd-r.source.byteBegin));
            if(valueWord.match(text).hasMatch()) found<<text.simplified();
        }
        return found;
    };

    // ---- 0. prerequisite and the active simulation ------------------------------------------
    check(readPath("planning/gui/validation/21j-integrands/checks.txt").contains("RESULT PASS"),
          "prerequisite: the 21j gate evidence records RESULT PASS");
    check(wait([&] { return active.ready && active.haveState; }),"active simulation reaches a ready boundary");

    // ---- 1. the reader's value rules, measured live, against the author document -------------
    const QStringList probeScript={
        "printf \"21k opacity %.17g\\n\", facet[1].opacity","printf \"21k other %.17g\\n\", facet[2].opacity",
        "printf \"21k fcolor %d\\n\", facet[1].frontcolor","printf \"21k bcolor %d\\n\", facet[1].backcolor",
        "printf \"21k ecolor %d\\n\", edge[1].color","printf \"21k edensity %.17g\\n\", edge[1].density",
        "printf \"21k fdensity %.17g\\n\", facet[1].density","printf \"21k vorig %d\\n\", vertex[1].original",
        "printf \"21k eorig %d\\n\", edge[1].original","printf \"21k forig %d\\n\", facet[1].original",
        "printf \"21k borig %d\\n\", body[1].original","printf \"21k pressure %.17g\\n\", body[1].pressure",
        "printf \"21k volconst %.17g\\n\", body[1].volconst","printf \"21k bdensity %.17g\\n\", body[1].density",
        "printf \"21k volume %.17g\\n\", body[1].volume","printf \"21k energy %.17g\\n\", total_energy",
        "g 5","printf \"21k g5 %.17g\\n\", total_energy",
        "r","printf \"21k colored %d\\n\", sum(facet where frontcolor == 3,1)",
        "printf \"21k translucent %d\\n\", sum(facet where opacity == 0.5,1)"};
    const QString tt="parameter TT = 1.5\n";
    const QVector<Probe> probes={
        {"base","","","","","volume 1",true,{{"opacity","1"},{"other","1"},{"fcolor","15"},{"fdensity","1"},{"energy","6"}},{},{},"the reference"},
        {"fcolor","","","","color 3","volume 1",true,{{"fcolor","3"},{"bcolor","3"}},{},{},"color sets both sides"},
        {"fnames","","","","color red backcolor blue","volume 1",true,{{"fcolor","4"},{"bcolor","1"}},{},{},
         "names read as their numbers"},
        {"foverride","","","","frontcolor 7 backcolor 2 color 3","volume 1",true,{{"fcolor","3"},{"bcolor","3"}},{},{},
         "a later color overrides both sides"},
        {"fsides","","","","backcolor 2 frontcolor 5","volume 1",true,{{"fcolor","5"},{"bcolor","2"}},{},{},""},
        {"fclear","","","","color clear","volume 1",true,{{"fcolor","-1"},{"bcolor","-1"}},{},{},""},
        {"f99","","","","color 99","volume 1",true,{{"fcolor","99"}},{},{},"stored as given; the author warns"},
        {"fcexpr","","","","color 1+2","volume 1",true,{{"fcolor","3"},{"bcolor","3"},{"colored","16"},{"energy","6"}},{},{},"constant expression"},
        {"fcreal","","","","color 2.5","volume 1",true,{{"fcolor","2"},{"bcolor","2"},{"energy","6"}},{},{},"short conversion"},
        {"ecolor","","","color green","","volume 1",true,{{"ecolor","2"}},{},{},""},
        {"efront","","","frontcolor 2","","volume 1",false,{{"ecolor","0"}},{"2110"},"does not take frontcolor",
         "ignored on an edge"},
        {"ecolour","","","colour 3","","volume 1",false,{{"ecolor","0"}},{"2110"},"colour","not a datafile keyword"},
        {"vcolor","","color 2","","","volume 1",false,{},{"DATAFILE ERROR 2105","ERROR 1325"},"does not take color","invalid datafile"},
        {"vdensity","","density 2","","","volume 1",false,{},{"DATAFILE ERROR 2105","ERROR 1325"},"error 2105 followed by 1325","invalid datafile"},
        {"edensity","","","density 2","","volume 1",true,{{"edensity","2"},{"energy","8"}},{},{},"edge tension adds length"},
        {"etension",tt,"","tension 2*TT","","volume 1",true,{{"edensity","3"},{"energy","9"}},{},{},"alias, an expression"},
        {"fdensity",tt,"","","density TT + 1","volume 1",true,{{"fdensity","2.5"},{"energy","7.5"}},{},{},
         "an expression across words"},
        {"fdensity0","","","","density 0","volume 1",true,{{"fdensity","0"},{"energy","5"}},{},{},""},
        {"ftag","","","","tag 3","volume 1",false,{{"energy","6"}},{"WARNING 2115"},"warning 2115","discarded"},
        {"ftagreal","","","","tag 1.5","volume 1",false,{{"energy","6"}},{"WARNING 2115"},"warning 2115","discarded"},
        {"etag","","","tag 3","","volume 1",false,{},{"2110"},"does not take tag",""},
        {"fdeclared","define facet attribute tag integer\n","","","tag 3","volume 1",true,{{"tag","3"},{"energy","6"}},{},{},"declared attribute"},
        {"fsplit","","","","frontcolor 1 + 2 backcolor 2.5 opacity 1 / 2","volume 1",true,
         {{"fcolor","3"},{"bcolor","2"},{"opacity","0.5"},{"energy","6"}},{},{},"expressions across words"},
        {"fbadcolor","","","","color bogus","volume 1",false,{},{"1169","1325"},"bogus","invalid color"},
        {"fbadopacity","","","","opacity bogus","volume 1",false,{},{"2502","1325"},"bogus","invalid opacity"},
        {"eopacity","","","opacity 0.5","","volume 1",false,{{"opacity","1"}},{"WARNING 2110"},"warning 2110","ignored on edge"},
        {"bopacity","","","","","volume 1 opacity 0.5",false,{{"opacity","1"}},{"WARNING 2119"},"warning 2119","ignored on body"},
        {"vopacity","","opacity 0.5","","","volume 1",false,{},{"DATAFILE ERROR 2105","ERROR 1325"},"error 2105 followed by 1325","invalid datafile"},
        {"ecalc","","","color 1 + 2","","volume 1",true,{{"ecolor","3"},{"energy","6"}},{},{},"edge expression"},
        {"fopacity","","","","opacity 0.5","volume 1",true,{{"opacity","0.5"},{"other","1"},{"energy","6"},{"translucent","16"}},{},{},"facet attribute"},
        {"original","","original 5","original 6","original 7","volume 1 original 8",true,
         {{"vorig","5"},{"eorig","6"},{"forig","7"},{"borig","8"}},{},{},""},
        {"orignegative","","","","original -2","volume 1",false,{},{},"positive","a meaningless id is stored"},
        {"pressure","","","","","pressure 2",true,{{"pressure","2"},{"energy","4"}},{},{},"prescribed pressure"},
        {"pressurevolume","","","","","volume 1 pressure 2",false,{},{"1203"},"1203",""},
        {"volconst","","","","","volume 1 volconst 0.5",true,{{"volconst","0.5"},{"volume","1.5"}},{},{},""},
        {"volconstfirst","parameter TT = 0.25\n","","","","volconst 2*TT volume 1",true,
         {{"volconst","0.5"},{"volume","1.5"}},{},{},"before the volume, an expression"},
        {"bdensity","","","","","volume 1 density 3",true,{{"bdensity","3"},{"energy","7.5"}},{},{},"gravity"},
        {"bcolor","","","","","volume 1 color 2",false,{},{"2119"},"color","ignored on a body"},
    };
    int probeAgree=0,emitted=0,emittedSame=0;
    QStringList probeTable,probeDiffer,emitDiffer;
    for(const auto &p: probes) {
        auto word=[](const QString &w) { return w.isEmpty()?QString():" "+w; };
        const auto text=p.header+QString::fromLatin1(cubeBody).arg(word(p.vertex),word(p.edge),word(p.facet),p.body);
        const auto path=evidence("probes/"+p.name+".fe");
        writePath(path,text.toUtf8());
        auto script=probeScript;
        if(p.name=="fdeclared") script.prepend("printf \"21k tag %d\\n\", facet[1].tag");
        const auto out=QString::fromUtf8(cliOn("probe-"+p.name,path,script)).replace("\r\n","\n");
        const auto values=marked(out.toUtf8());
        bool engineOk=true;
        for(auto it=p.engine.cbegin();it!=p.engine.cend();++it) engineOk&=values.value(it.key())==it.value();
        for(const auto &s: p.output) engineOk&=out.contains(s);
        if(p.name=="vdensity" || p.name=="vopacity" || p.name=="vcolor" || p.name.startsWith("fbad")) engineOk&=values.isEmpty();
        if(p.name.startsWith("ftag")) {
            const auto tag=QString::fromUtf8(cliOn("probe-"+p.name+"-tag",path,{"printf \"21k tag %d\\n\", facet[1].tag"}));
            engineOk&=tag.contains("ERROR 3458") && !marked(tag.toUtf8()).contains("tag");
        }
        const auto imported=SourceDocument::importRoot(text.toUtf8(),path);
        QStringList errors,warnings;
        for(const auto &d: imported.diagnostics()) errors<<d.message;
        for(const auto &d: imported.document().validate())
            (d.severity==Diagnostic::Error?errors:warnings)<<d.message;
        const bool opaque=!imported.opaqueRegions().isEmpty();
        const bool accepted=imported.currentTextValid() && !ModelDocument::hasErrors(imported.document().validate()) &&
                            errors.isEmpty() && !opaque;
        const bool refusalOk=p.accept || p.refusal.isEmpty() || errors.join(" | ").contains(p.refusal);
        bool ok=engineOk && accepted==p.accept && refusalOk;
        if(p.name=="f99") ok&=warnings.join(" | ").contains("not one of the 16 colors");
        if(p.name=="foverride") ok&=imported.document().facets.value(0).properties.color=="3" &&
                                    imported.document().facets.value(0).properties.frontColor.isEmpty();
        probeAgree+=ok;
        // An accepted probe's canonical emission prints the same values.
        QString emitNote;
        if(accepted) {
            ++emitted;
            const auto canonical=imported.document().emitCanonical().source;
            const auto emittedPath=evidence("probes/"+p.name+"-canonical.fe");
            writePath(emittedPath,canonical);
            const auto again=marked(cliOn("probe-"+p.name+"-canonical",emittedPath,script));
            const bool same=again==values && !values.isEmpty();
            emittedSame+=same;
            if(!same) emitDiffer<<p.name;
            emitNote=same?"canonical emission prints the same values":"canonical emission DIFFERS";
        }
        probeTable<<p.name+"\tauthor "+(accepted?"accepts":"refuses")+"\tengine "+(engineOk?"as measured":"DIFFERENT")+
                    "\tenergy "+values.value("energy")+"\t"+p.note+"\t"+emitNote+"\t"+
                    (errors.isEmpty()?(opaque?QString("source-only region"):QString()):errors.first().left(170));
        if(!ok) probeDiffer<<p.name;
    }
    writePath(evidence("probes.txt"),("probe\tauthor\tengine\tenergy at load\tnote\temission\tfirst refusal\n"+
                                      probeTable.join('\n')+"\n").toUtf8());
    check(probeAgree==probes.size(),
          QString("the author document accepts exactly the element values the datafile reader takes: %1/%2 probes, "
                  "measured live on the CLI (probes.txt, cli/probe-*.txt)%3").arg(probeAgree).arg(probes.size())
              .arg(probeDiffer.isEmpty()?QString():"; differ: "+probeDiffer.join(" ")));
    check(emitted>0 && emittedSame==emitted,
          QString("every accepted probe's canonical emission prints the same values in the CLI: %1/%2%3")
              .arg(emittedSame).arg(emitted).arg(emitDiffer.isEmpty()?QString():"; differ: "+emitDiffer.join(" ")));

    // ---- 2. the V14 cube typed in the Editor, applied against the reference ------------------
    // D-238 Task 34: the Author dock built this cube with its tables; the
    // Editor document is the handwritten V14 reference with an explicit
    // `original 101` typed on vertex 1, which must not change the physics.
    auto *ws=IdePort::enter(shell);
    check(ws!=nullptr,"the Editor workspace is shown");
    QString why;
    const auto reference=readPath("planning/gui/fixtures/authoring/v14-blank-cube.fe");
    const auto modelPath=evidence("v14-cube-outward.fe");
    writePath(modelPath,reference);
    const int cubeDoc=IdePort::open(shell,modelPath,&why);
    Ide::FeEditor *ed=ws?ws->editorAt(cubeDoc):nullptr;
    check(ed && IdePort::bytes(shell,cubeDoc)==reference,"the Editor opens a copy of the V14 reference cube "+why);
    if(!ed) { log<<"checks "<<count<<'\n'<<"RESULT FAIL\n"; return 1; }
    bool originTyped=false;
    {
        const QString text=ed->text();
        const qsizetype vertices=text.indexOf(QRegularExpression("(?m)^vertices"));
        const qsizetype rowEnd=vertices<0?-1:text.indexOf('\n',text.indexOf('\n',vertices)+1);
        originTyped=rowEnd>0 && ed->applyTextEdits({Ide::TextEdit{rowEnd,rowEnd,"  original 101"}}) && ws->save(cubeDoc,&why);
    }
    const auto typed=SourceDocument::importRoot(readPath(modelPath),modelPath).document();
    check(originTyped && typed.vertices.value(0).properties.original=="101",
          "vertex 1 takes original 101 typed at the end of its line, saved "+why);
    const auto generation=active.stateGeneration;
    check(IdePort::apply(shell,modelPath,120000,&why) && active.stateGeneration>generation,
          "Apply loads the typed cube into the active simulation "+why);
    const QStringList cubeScript={
        "printf \"21k load %.17g\\n\", total_energy","printf \"21k loadvolume %.17g\\n\", body[1].volume",
        "g 10","printf \"21k g10 %.17g\\n\", total_energy","printf \"21k g10volume %.17g\\n\", body[1].volume",
        "r","g 10","printf \"21k rg10 %.17g\\n\", total_energy","printf \"21k rg10volume %.17g\\n\", body[1].volume",
        "printf \"21k bottom %.17g\\n\", max(vertex where on_constraint 1, abs(z))"};
    Engine probe(nullptr);
    probe.options={"-p1"};
    probe.launch(engineExecutable,root.filePath("planning/gui/fixtures/authoring/v14-blank-cube.fe"),root.absolutePath());
    check(wait([&] { return (probe.ready && probe.haveState) || probe.failed || probe.finished; }) &&
          probe.ready && !probe.failed,"a separate real engine loads the handwritten V14 reference");
    QString printed;
    const bool ranEditor=IdePort::runText(shell,cubeScript.join('\n')+"\n",180000,&printed,&why);
    int sentHand=0;
    for(const auto &command: cubeScript) {
        if(!probe.submit(command)) break;
        ++sentHand;
        QTest::qWait(1);
        if(!wait([&] { return (probe.ready && !probe.busy()) || probe.failed || probe.finished; })) break;
    }
    wait([&] { return marked(probe.stdoutBytes).size()>=7; },20000);
    const auto editorValues=marked(printed.toUtf8());
    const auto cubeCompare=compare(editorValues,marked(probe.stdoutBytes));
    writePath(evidence("v14-cube-engines.txt"),("value\tEditor document (active engine)\thandwritten (separate engine)\tresult\n"+
                                                cubeCompare.rows.join('\n')+"\n").toUtf8());
    check(ranEditor && sentHand==cubeScript.size() && cubeCompare.values==7 &&
          cubeCompare.within==7 && editorValues.value("loadvolume")=="1",
          QString("the applied cube and the handwritten reference print the same energy, volume and bottom residual at "
                  "load, after g 10 and after r, g 10: %1/%2 within 1e-12 (%3 identical; v14-cube-engines.txt)")
              .arg(cubeCompare.within).arg(cubeCompare.values).arg(cubeCompare.identical));
    probe.stop();
    wait([&] { return probe.finished; },10000);

    // ---- 3. fe/phelanc.fe colors and fe/catbody.fe volconst ---------------------------------
    const auto phelanc=readPath("fe/phelanc.fe");
    const auto catbody=readPath("fe/catbody.fe");
    {
        const auto p=SourceDocument::importRoot(phelanc,root.filePath("fe/phelanc.fe"));
        const auto c=SourceDocument::importRoot(catbody,root.filePath("fe/catbody.fe"));
        int colored=0;
        for(const auto &f: p.document().facets) colored+=!f.properties.color.isEmpty() && !f.properties.backColor.isEmpty();
        QStringList remaining;
        for(const auto &r: p.opaqueRegions()) remaining<<r.coverageId;
        for(const auto &r: c.opaqueRegions()) remaining<<r.coverageId;
        check(p.currentTextValid() && c.currentTextValid() && valueRows(p)==0 && valueRows(c)==0 &&
              valueRegions(p,phelanc).isEmpty() && valueRegions(c,catbody).isEmpty() && colored==54 &&
              c.document().bodies.value(0).volconst=="2*pi*rmax^2*zmax" &&
              c.document().bodies.value(0).targetVolume==QString("1.1"),
              QString("fe/phelanc.fe (54 facets with color and backcolor) and fe/catbody.fe (volconst 2*pi*rmax^2*zmax "
                      "volume 1.1) import with no source-only region of the element rows or their values; what "
                      "remains source-only is another row's: %1").arg(remaining.join(", ")));
    }
    // phelanc: the colors typed back in the Editor on a copy without them.
    const auto phelancText=QString::fromUtf8(phelanc).replace("\r\n","\n");
    const auto colorless=QString(phelancText).replace(QRegularExpression(" color \\d+ backcolor \\d+"),QString());
    const auto phelancBuiltPath=evidence("phelanc-editor.fe");
    const auto phelancTyped=IdePort::typeBack(shell,phelancText," color \\d+ backcolor \\d+",phelancBuiltPath,&why);
    const QStringList colorScript={
        "printf \"21k front %.17g\\n\", sum(facet, frontcolor*id)","printf \"21k back %.17g\\n\", sum(facet, backcolor*id*id)",
        "printf \"21k load %.17g\\n\", total_energy","g 5","printf \"21k g5 %.17g\\n\", total_energy",
        "printf \"21k volume %.17g\\n\", body[3].volume"};
    const auto phelancHand=marked(cliOn("phelanc-handwritten","fe/phelanc.fe",colorScript));
    const auto phelancEditor=marked(cliOn("phelanc-editor",phelancBuiltPath,colorScript));
    const auto phelancCompare=compare(phelancEditor,phelancHand);
    writePath(evidence("phelanc-values.txt"),("value\tEditor\tfe/phelanc.fe\tresult\n"+phelancCompare.rows.join('\n')+"\n").toUtf8());
    check(colorless!=phelancText && phelancTyped==phelancText && phelancCompare.values==5 &&
          phelancCompare.within==5 && phelancCompare.identical==5,
          QString("fe/phelanc.fe without its colors, opened in the Editor: the 54 facets' color and backcolor typed "
                  "back give fe/phelanc.fe again; the CLI prints the same color sums, energy and volume as "
                  "fe/phelanc.fe (%1/%2 identical; phelanc-values.txt) %3")
              .arg(phelancCompare.identical).arg(phelancCompare.values).arg(why));

    // catbody: volconst typed back in the Editor on a copy without it.
    const auto catText=QString::fromUtf8(catbody).replace("\r\n","\n");
    const auto catBuiltPath=evidence("catbody-editor.fe");
    const auto catTyped=IdePort::typeBack(shell,catText,"volconst 2\\*pi\\*rmax\\^2\\*zmax   ",catBuiltPath,&why);
    check(catTyped==catText && SourceDocument::importRoot(catTyped.toUtf8(),catBuiltPath).document().bodies.value(0).volconst==
                               "2*pi*rmax^2*zmax",
          "fe/catbody.fe without its volconst: volconst 2*pi*rmax^2*zmax typed back on body 1 in the Editor gives "
          "fe/catbody.fe again "+why);
    const QStringList catScript={"printf \"21k load %.17g\\n\", total_energy","printf \"21k loadvolume %.17g\\n\", body[1].volume",
        "printf \"21k volconst %.17g\\n\", body[1].volconst","u","r","g 5","r","g 5",
        "printf \"21k g5 %.17g\\n\", total_energy","printf \"21k g5volume %.17g\\n\", body[1].volume",
        "printf \"21k g5pressure %.17g\\n\", body[1].pressure"};
    const auto catHand=marked(cliOn("catbody-handwritten","fe/catbody.fe",catScript));
    const auto catEditor=marked(cliOn("catbody-editor",catBuiltPath,catScript));
    const auto catCompare=compare(catEditor,catHand);
    writePath(evidence("catbody-values.txt"),("value\tEditor\tfe/catbody.fe\tresult\n"+catCompare.rows.join('\n')+"\n").toUtf8());
    check(catCompare.values==6 && catCompare.within==6,
          QString("the Editor's catbody and fe/catbody.fe print the same volconst, energy, volume and pressure at load "
                  "and after u, r, g 5, r, g 5 in the CLI: %1/%2 within 1e-12 (%3 identical, worst %4; catbody-values.txt)")
              .arg(catCompare.within).arg(catCompare.values).arg(catCompare.identical).arg(catCompare.worst,0,'g',3));

    // ---- 4. text edits, the manual, JSON and the corpus ----------------------------------------
    {
        const auto copy=evidence("catbody-edit.fe");
        writePath(copy,catbody);
        const int doc=IdePort::open(shell,copy,&why);
        auto expected=catbody; expected.replace("volconst 2*pi*rmax^2*zmax ","volconst 2*pi*rmax^2*zmax*1 ");
        const bool edited=IdePort::patch(shell,doc,"volconst 2*pi*rmax^2*zmax ","volconst 2*pi*rmax^2*zmax*1 ") &&
                          IdePort::bytes(shell,doc)==expected;
        if(auto *e=ws->editorAt(doc)) { e->undo(); e->setModified(false); }
        check(edited && IdePort::bytes(shell,doc)==catbody,
              "text edit: a volconst edit changes only its bytes, and Undo restores fe/catbody.fe byte for byte");
        const auto phelancCopy=evidence("phelanc-edit.fe");
        writePath(phelancCopy,phelanc);
        const int pdoc=IdePort::open(shell,phelancCopy,&why);
        const auto before=IdePort::bytes(shell,pdoc);
        const bool tagged=IdePort::patch(shell,pdoc,"\n1 1 2 5 11 25 color 1 backcolor 4","\n1 1 2 5 11 25 color 1 backcolor 4 tag 7") &&
                          QString::fromUtf8(IdePort::bytes(shell,pdoc)).contains("1 1 2 5 11 25 color 1 backcolor 4 tag 7");
        if(auto *e=ws->editorAt(pdoc)) { e->undo(); e->setModified(false); }
        check(tagged && IdePort::bytes(shell,pdoc)==before,
              "text edit: tag 7 typed on facet 1 after its colors, and Undo removes exactly those bytes");
    }
    {
        const auto manual=QString::fromLatin1(readPath("doc/datafile.htm"));
        check(manual.contains("<a name=\"faces section\">") && manual.contains("<a name=\"bodies section\">") &&
              manual.contains("<a name=\"edges section\">") && manual.contains("<a name=\"vertices section\">") &&
              ws->manualIndex().topic("datafile.htm","faces section"),
              "the Editor's manual index has doc/datafile.htm#faces section (the vertices, edges, faces and bodies "
              "section anchors are present)");
    }
    {
        auto json=SourceDocument::importRoot(readPath("fe/cube.fe"),root.filePath("fe/cube.fe")).document();
        if(!json.facets.isEmpty()) {
            json.facets[0].properties.color="red"; json.facets[0].properties.backColor="3";
            json.facets[0].properties.density="TT + 1"; json.facets[0].properties.opacity="0.5";
        }
        if(!json.edges.isEmpty()) json.edges[0].properties.original="9";
        if(!json.bodies.isEmpty()) { json.bodies[0].volconst="0.5"; json.bodies[0].original="3"; }
        QList<Diagnostic> ignored;
        const auto back=ModelDocument::deserialize(json.serialize(),&ignored);
        check(back && back->toJson()==json.toJson() && back->emitCanonical().source==json.emitCanonical().source &&
              QString::fromUtf8(json.emitCanonical().source).contains("color red  backcolor 3  density TT + 1  opacity 0.5"),
              "the author JSON keeps the element values (additive fields) and the emission writes them after the flags");
    }
    {
        QStringList rows{"file,valid,values,value_regions,element_row_regions,element_qualifier_regions"};
        int regions=0,rowRegions=0,values=0,files=0;
        QStringList remainder;
        for(const auto &name: QDir(root.filePath("fe")).entryList({"*.fe"},QDir::Files,QDir::Name)) {
            const auto bytes=readPath("fe/"+name);
            const auto imported=SourceDocument::importRoot(bytes,root.filePath("fe/"+name));
            const auto &d=imported.document();
            int fileValues=0,qualifiers=0;
            auto countProperties=[&](const ElementProperties &p) {
                for(const auto *v: {&p.color,&p.frontColor,&p.backColor,&p.density,&p.tag,&p.opacity,&p.original}) fileValues+=!v->isEmpty();
            };
            for(const auto &v: d.vertices) countProperties(v.properties);
            for(const auto &e: d.edges) countProperties(e.properties);
            for(const auto &f: d.facets) countProperties(f.properties);
            for(const auto &b: d.bodies)
                fileValues+=!b.pressure.isEmpty()+!b.volconst.isEmpty()+!b.original.isEmpty()+bool(b.density);
            for(const auto &r: imported.opaqueRegions()) if(r.coverageId=="data.element_qualifiers") {
                ++qualifiers;
                remainder<<name+": "+QString::fromUtf8(bytes.mid(r.source.byteBegin,r.source.byteEnd-r.source.byteBegin)).simplified();
            }
            const int fileRegions=valueRegions(imported,bytes).size(),fileRowRegions=valueRows(imported);
            regions+=fileRegions; rowRegions+=fileRowRegions; values+=fileValues; ++files;
            rows<<QString("%1,%2,%3,%4,%5,%6").arg(name).arg(imported.currentTextValid()).arg(fileValues)
                      .arg(fileRegions).arg(fileRowRegions).arg(qualifiers);
        }
        writePath(evidence("corpus-values.csv"),(rows.join('\n')+"\n").toUtf8());
        writePath(evidence("element-qualifiers-remainder.txt"),(remainder.join('\n')+"\n").toUtf8());
        check(regions==0 && rowRegions==0 && values>0,
              QString("the %1 sample datafiles hold no source-only region of data.vertices, data.edges, data.facets or "
                      "data.bodies and no source-only element value (%2 typed values; corpus-values.csv); the %3 "
                      "data.element_qualifiers regions left are flags (element-qualifiers-remainder.txt, card 21l)")
                  .arg(files).arg(values).arg(remainder.size()));
    }

    ws->setCurrent(cubeDoc);
    QTest::qWait(100);
    check(shell.grab().save(evidence("21k-element-values.png")),"Editor screenshot saved as evidence");
    IdePort::leave(shell);
    log<<"checks "<<count<<'\n'<<"RESULT "<<(passed?"PASS":"FAIL")<<'\n';
    return passed?0:1;
}
