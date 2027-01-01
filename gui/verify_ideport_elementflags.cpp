// 21l gate: element flags and qualifiers.
//
// D-238 Task 34 (ide-port-element-flags): the Author and Model settings
// dock gestures became the same words typed in the Editor. Through the
// Editor, the active engine and the plain CLI (engine-adjacent evolver.exe -p1):
//   1. which flag each datafile element reader takes (vertex, edge, facet,
//      body lines) and what the header's symmetric_content and area_fixed do
//      is measured live on the CLI, and the author document accepts exactly
//      the flags the reader takes; each accepted probe's canonical emission
//      keeps efixed (its own token) and prints the same values, and the
//      alias nodisplay reads as no_display (kept as spelled in kept text);
//   2. every flag is typed on its element line (and symmetric_content in
//      the header) of a plain cube in the Editor; the saved text and its
//      canonical emission load in a real engine and print the same flags,
//      energies and refined element counts as the handwritten file; text
//      edits remove exactly a flag's bytes; Apply loads it in the session;
//   3. fe/mound.fe, fe/quadm.fe, fe/sphere.fe and fe/tankex.fe import with no
//      source-only region of the row; fe/sphere.fe's SYMMETRIC_CONTENT and
//      fe/mound.fe's facet flags typed back in the Editor on copies without
//      them print the same values as the handwritten files in the CLI;
//   4. the manual links, the author JSON and the sample corpus.
#include "authoring/editordocument.h"
#include "authoring/sourceimport.h"
#include "engine.h"
#include "shell.h"
#include "verify_ideport.h"
#include "ide/editorworkspace.h"
#include "ide/feeditor.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDir>
#include <QDockWidget>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QItemSelectionModel>
#include <QLabel>
#include <QProcess>
#include <QPushButton>
#include <QRegularExpression>
#include <QTableWidget>
#include <QTextStream>
#include <QUrl>
#include <QtTest/QTest>
#include <cmath>

using namespace Authoring;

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
    QString header;                    // header lines before the cube
    QString vertex,edge,facet,body;    // words appended to element 1's line
    bool accept=false;
    QMap<QString,QString> engine;      // printed value label -> expected value
    QStringList output;                // substrings of the CLI output
    QString refusal;                   // substring of the author refusal
    QString spelling;                  // a word the canonical emission keeps
    QString note;
};

// Lines `21l <label> <value>`, prompts removed.
QMap<QString,QString> marked(const QByteArray &bytes)
{
    QMap<QString,QString> values;
    for(auto line: QString::fromUtf8(bytes).replace("\r\n","\n").split('\n')) {
        line=line.trimmed();
        for(const auto &prompt: {QStringLiteral("Enter command:"),QStringLiteral("more>")})
            while(line.startsWith(prompt)) line=line.mid(prompt.size()).trimmed();
        const auto m=QRegularExpression("^21l (\\S+) (\\S+)$").match(line);
        if(m.hasMatch()) values.insert(m.captured(1),m.captured(2));
    }
    return values;
}

}

int verifyIdePortElementFlags(Shell &shell,Engine &active,const QString &engineExecutable,const QString &directory)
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
    for(const auto &sub: {"cli","probes","dumps"}) {
        QDir(evidence(sub)).removeRecursively();
        QDir().mkpath(evidence(sub));
    }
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
    // The flags, energies and element counts one datafile prints, with
    // `symc` read from the engine's own dump (SYMMETRIC_CONTENT line).
    const QStringList flagScript={
        "printf \"21l vfixed %d\\n\", vertex[1].fixed","printf \"21l vbare %d\\n\", vertex[1].bare",
        "printf \"21l vhit %d\\n\", vertex[1].hit_partner","printf \"21l efixed %d\\n\", edge[1].fixed",
        "printf \"21l ebare %d\\n\", edge[1].bare","printf \"21l enoncontent %d\\n\", edge[1].noncontent",
        "printf \"21l enorefine %d\\n\", edge[1].no_refine","printf \"21l ffixed %d\\n\", facet[1].fixed",
        "printf \"21l fnorefine %d\\n\", facet[1].no_refine","printf \"21l fnoncontent %d\\n\", facet[1].noncontent",
        "printf \"21l fnodisplay %d\\n\", facet[1].nodisplay","printf \"21l volume %.17g\\n\", body[1].volume",
        "printf \"21l energy %.17g\\n\", total_energy"};
    const QStringList evolveScript={"r","printf \"21l redges %d\\n\", sum(edge,1)",
        "printf \"21l rfacets %d\\n\", sum(facet,1)","g 5","printf \"21l g5 %.17g\\n\", total_energy",
        "printf \"21l g5volume %.17g\\n\", body[1].volume"};
    auto cliValues=[&](const QString &name,const QString &datafile,const QStringList &extra={}) {
        const auto dump=evidence("dumps/"+name+".dmp");
        QFile::remove(dump);
        auto commands=flagScript;
        commands<<"dump \""+QDir::fromNativeSeparators(dump)+"\"";
        commands<<extra;
        const auto out=cliOn(name,datafile,commands);
        auto values=marked(out);
        const auto dumped=readPath(dump);
        if(!dumped.isEmpty())
            values.insert("symc",QRegularExpression("(?im)^\\s*symmetric_content\\s*$").match(QString::fromUtf8(dumped))
                                     .hasMatch()?"1":"0");
        return std::make_pair(values,QString::fromUtf8(out).replace("\r\n","\n"));
    };
    auto qualifierRegions=[&](const SourceDocument &imported,const QByteArray &bytes) {
        QStringList found;
        for(const auto &r: imported.opaqueRegions()) if(r.coverageId=="data.element_qualifiers")
            found<<QString::fromUtf8(bytes.mid(r.source.byteBegin,r.source.byteEnd-r.source.byteBegin)).simplified();
        return found;
    };

    // ---- 0. prerequisite and the active simulation ------------------------------------------
    check(readPath("planning/gui/validation/21k-element-values/checks.txt").contains("RESULT PASS"),
          "prerequisite: the 21k gate evidence records RESULT PASS");
    check(wait([&] { return active.ready && active.haveState; }),"active simulation reaches a ready boundary");

    // ---- 1. the readers' flag rules, measured live, against the author document --------------
    const QMap<QString,QString> none={{"vfixed","0"},{"vbare","0"},{"vhit","0"},{"efixed","0"},{"ebare","0"},
        {"enoncontent","0"},{"enorefine","0"},{"ffixed","0"},{"fnorefine","0"},{"fnoncontent","0"},{"fnodisplay","0"},
        {"symc","0"},{"energy","6"},{"volume","1"}};
    auto with=[&](const QMap<QString,QString> &set) {
        auto result=none;
        for(auto it=set.cbegin();it!=set.cend();++it) result.insert(it.key(),it.value());
        return result;
    };
    const QString v="volume 1";
    const QVector<Probe> probes={
        {"base","","","","",v,true,none,{},{},{},"the reference"},
        {"v_fixed","","fixed","","",v,true,with({{"vfixed","1"}}),{},{},"fixed",""},
        {"v_bare","","bare","","",v,true,with({{"vbare","1"}}),{},{},"bare",""},
        {"v_hit_partner","","hit_partner","","",v,true,with({{"vhit","1"}}),{},{},"hit_partner",""},
        {"v_efixed","","efixed","","",v,false,{},{"DATAFILE ERROR 2105","ERROR 1325"},"error 2105 followed by 1325",{},"edges only"},
        {"v_no_refine","","no_refine","","",v,false,{},{"DATAFILE ERROR 2105","ERROR 1325"},"error 2105 followed by 1325",{},""},
        {"v_noncontent","","noncontent","","",v,false,{},{"DATAFILE ERROR 2105","ERROR 1325"},"error 2105 followed by 1325",{},""},
        {"v_nodisplay","","nodisplay","","",v,false,{},{"DATAFILE ERROR 2105","ERROR 1325"},"error 2105 followed by 1325",{},""},
        {"e_fixed","","","fixed","",v,true,with({{"efixed","1"}}),{},{},"fixed",""},
        {"e_efixed","","","efixed","",v,true,with({{"efixed","1"}}),{},{},"efixed","the edge spelling of fixed"},
        {"e_no_refine","","","no_refine","",v,true,with({{"enorefine","1"}}),{},{},"no_refine",""},
        {"e_bare","","","bare","",v,true,with({{"ebare","1"}}),{},{},"bare",""},
        {"e_noncontent","","","noncontent","",v,true,with({{"enoncontent","1"}}),{},{},"noncontent",""},
        {"e_hit_partner","","","hit_partner","",v,false,none,{"2110"},"warning 2110",{},"vertices only"},
        {"e_no_display","","","no_display","",v,false,none,{"2110"},"warning 2110",{},"facets only"},
        {"f_fixed","","","","fixed",v,true,with({{"ffixed","1"}}),{},{},"fixed",""},
        {"f_no_refine","","","","no_refine",v,true,with({{"fnorefine","1"}}),{},{},"no_refine",""},
        {"f_noncontent","","","","noncontent",v,true,with({{"fnoncontent","1"}}),{},{},"noncontent",""},
        {"f_no_display","","","","no_display",v,true,with({{"fnodisplay","1"}}),{},{},"no_display",""},
        {"f_nodisplay","","","","nodisplay",v,true,with({{"fnodisplay","1"}}),{},{},"no_display",
         "alias: reads as no_display"},
        {"f_bare","","","","bare",v,false,none,{"2115"},"warning 2115",{},"vertices and edges only"},
        {"f_efixed","","","","efixed",v,false,none,{"2115"},"warning 2115",{},""},
        {"f_hit_partner","","","","hit_partner",v,false,none,{"2115"},"warning 2115",{},""},
        {"b_fixed","","","","","volume 1 fixed",false,none,{"2119"},"warning 2119",{},"a body takes no flag"},
        {"b_noncontent","","","","","volume 1 noncontent",false,none,{"2119"},"warning 2119",{},""},
        {"g_symmetric","symmetric_content\n","","","",v,true,with({{"symc","1"},{"volume","1"}}),
         {},{},"symmetric_content","read back from the engine's dump; the (x,y,z)/3 terms are summed in runs of "
         "elements (src/runs.c), which gives 1 exactly; the order of 2.30c (EVOLVER_LEGACY_ORDER=1) gives 1 - 1.1e-16"},
        {"g_area_fixed","area_fixed 1\n","","","",v,false,{},{"2101","1325"},"2101",{},"obsolete: invalid datafile"},
        {"g_fixed_area","fixed_area 1\n","","","",v,false,{},{"2101","1325"},"2101",{},"alias of area_fixed"},
        {"all","symmetric_content\n","fixed bare hit_partner","efixed no_refine bare noncontent",
         "fixed no_refine noncontent nodisplay",v,true,
         {{"vfixed","1"},{"vbare","1"},{"vhit","1"},{"efixed","1"},{"ebare","1"},{"enoncontent","1"},{"enorefine","1"},
          {"ffixed","1"},{"fnorefine","1"},{"fnoncontent","1"},{"fnodisplay","1"},{"symc","1"}},{},{},"efixed",
         "every flag on its element type"},
    };
    int probeAgree=0,emitted=0,emittedSame=0;
    QStringList probeTable,probeDiffer,emitDiffer;
    for(const auto &p: probes) {
        auto word=[](const QString &w) { return w.isEmpty()?QString():" "+w; };
        const auto text=p.header+QString::fromLatin1(cubeBody).arg(word(p.vertex),word(p.edge),word(p.facet),p.body);
        const auto path=evidence("probes/"+p.name+".fe");
        writePath(path,text.toUtf8());
        const auto [values,out]=cliValues("probe-"+p.name,path);
        bool engineOk=true;
        for(auto it=p.engine.cbegin();it!=p.engine.cend();++it) engineOk&=values.value(it.key())==it.value();
        for(const auto &s: p.output) engineOk&=out.contains(s);
        if(p.engine.isEmpty()) engineOk&=values.value("energy").isEmpty();   // not loaded
        const auto imported=SourceDocument::importRoot(text.toUtf8(),path);
        QStringList errors;
        for(const auto &d: imported.diagnostics()) errors<<d.message;
        for(const auto &d: imported.document().validate()) if(d.severity==Diagnostic::Error) errors<<d.message;
        const bool opaque=!imported.opaqueRegions().isEmpty();
        const bool accepted=imported.currentTextValid() && errors.isEmpty() && !opaque;
        const bool refusalOk=p.accept || errors.join(" | ").contains(p.refusal);
        bool ok=engineOk && accepted==p.accept && refusalOk;
        QString emitNote;
        if(accepted) {
            ++emitted;
            const auto canonical=imported.document().emitCanonical().source;
            const auto emittedPath=evidence("probes/"+p.name+"-canonical.fe");
            writePath(emittedPath,canonical);
            const auto again=cliValues("probe-"+p.name+"-canonical",emittedPath).first;
            const bool spelled=p.spelling.isEmpty() ||
                QRegularExpression("(^|\\s)"+p.spelling+"(\\s|$)",QRegularExpression::MultilineOption)
                    .match(QString::fromUtf8(canonical)).hasMatch();
            const bool same=again==values && !values.isEmpty() && spelled;
            emittedSame+=same;
            if(!same) emitDiffer<<p.name;
            emitNote=same?"canonical emission keeps the spelling and prints the same values":"canonical emission DIFFERS";
        }
        probeAgree+=ok;
        probeTable<<p.name+"\tauthor "+(accepted?"accepts":"refuses")+"\tengine "+(engineOk?"as measured":"DIFFERENT")+
                    "\tenergy "+values.value("energy")+"\t"+p.note+"\t"+emitNote+"\t"+
                    (errors.isEmpty()?(opaque?QString("source-only region"):QString()):errors.first().left(170));
        if(!ok) probeDiffer<<p.name;
    }
    writePath(evidence("probes.txt"),("probe\tauthor\tengine\tenergy at load\tnote\temission\tfirst refusal\n"+
                                      probeTable.join('\n')+"\n").toUtf8());
    check(probeAgree==probes.size(),
          QString("the author document accepts exactly the flags the datafile readers take, on the element types that "
                  "take them: %1/%2 probes, measured live on the CLI (probes.txt, cli/probe-*.txt)%3")
              .arg(probeAgree).arg(probes.size()).arg(probeDiffer.isEmpty()?QString():"; differ: "+probeDiffer.join(" ")));
    check(emitted>0 && emittedSame==emitted,
          QString("every accepted probe's canonical emission keeps efixed, writes the alias nodisplay as no_display, "
                  "and prints the same flags in the CLI: %1/%2%3").arg(emittedSame).arg(emitted)
              .arg(emitDiffer.isEmpty()?QString():"; differ: "+emitDiffer.join(" ")));

    // ---- 2. every flag typed in the Editor on a plain cube ------------------------------------
    // D-238 Task 34: the flag row and the Model settings check box became the
    // same words typed in the Editor.
    auto *ws=IdePort::enter(shell);
    check(ws!=nullptr,"the Editor workspace is shown");
    const auto plain=QString::fromLatin1(cubeBody).arg("","","","volume 1").toUtf8();
    writePath(evidence("cube-plain.fe"),plain);
    const auto builtPath=evidence("cube-editor.fe");
    writePath(builtPath,plain);
    QString why;
    const int doc=IdePort::open(shell,builtPath,&why);
    Ide::FeEditor *ed=ws?ws->editorAt(doc):nullptr;
    check(ed && IdePort::bytes(shell,doc)==plain,"the Editor opens the plain cube with its exact bytes "+why);
    if(!ed) { log<<"checks "<<count<<'\n'<<"RESULT FAIL\n"; return 1; }
    auto patch=[&](int index,const QString &from,const QString &to) { return IdePort::patch(shell,index,from,to); };
    bool typed=patch(doc,"vertices\n","symmetric_content\nvertices\n");
    typed&=patch(doc,"1  0.0 0.0 0.0\n","1  0.0 0.0 0.0 fixed bare hit_partner\n");
    typed&=patch(doc,"1   1 2\n","1   1 2 efixed no_refine bare noncontent\n");
    typed&=patch(doc,"1   1 10 -5  -9\n","1   1 10 -5  -9 fixed no_refine noncontent no_display\n");
    check(typed && ws->save(doc,&why),"11 flags typed on the element lines that take them (vertex 1: fixed, bare, "
          "hit_partner; edge 1: efixed, no_refine, bare, noncontent; facet 1: fixed, no_refine, noncontent, "
          "no_display) and symmetric_content in the header, saved (cube-editor.fe) "+why);
    const auto built=readPath(builtPath);
    const auto model=SourceDocument::importRoot(built,builtPath).document();
    const auto &vp=model.vertices.value(0).properties,&ep=model.edges.value(0).properties,
               &fp=model.facets.value(0).properties;
    check(vp.fixed && vp.bare && vp.hitPartner && ep.fixed && ep.efixed && ep.noRefine && ep.bare && ep.noncontent &&
          fp.fixed && fp.noRefine && fp.noncontent && fp.noDisplay && model.settings.symmetricContent,
          "the importer reads every typed flag and symmetric_content");
    // The Editor's text, its canonical emission and the handwritten file.
    const auto handPath=evidence("probes/all.fe");
    const auto canonicalPath=evidence("cube-editor-canonical.fe");
    writePath(canonicalPath,model.emitCanonical().source);
    const auto hand=cliValues("cube-handwritten",handPath,evolveScript).first;
    const auto edited=cliValues("cube-editor",builtPath,evolveScript).first;
    const auto canonical=cliValues("cube-editor-canonical",canonicalPath,evolveScript).first;
    QStringList rows{"value\teditor\tcanonical\thandwritten"};
    int identical=0;
    for(auto it=hand.cbegin();it!=hand.cend();++it) {
        rows<<it.key()+"\t"+edited.value(it.key())+"\t"+canonical.value(it.key())+"\t"+it.value();
        identical+=edited.value(it.key())==it.value() && canonical.value(it.key())==it.value();
    }
    writePath(evidence("cube-values.txt"),(rows.join('\n')+"\n").toUtf8());
    check(hand.size()==18 && identical==hand.size() && hand.value("redges")=="129" && hand.value("symc")=="1",
          QString("the Editor's cube, its canonical emission and the handwritten file print the same 11 flags, "
                  "symmetric_content (engine dump), energy and volume at load, element counts after r (129 edges: "
                  "edge 1 and facet 1 are not refined) and energy after g 5: %1/%2 identical (cube-values.txt)")
              .arg(identical).arg(hand.size()));
    // Text edits remove exactly a flag's bytes; Undo restores them.
    {
        const auto before=IdePort::bytes(shell,doc);
        auto expected=before; expected.replace("1   1 2 efixed no_refine bare noncontent\n","1   1 2 efixed no_refine noncontent\n");
        const bool exact=patch(doc,"1   1 2 efixed no_refine bare noncontent\n","1   1 2 efixed no_refine noncontent\n") &&
                         IdePort::bytes(shell,doc)==expected;
        const bool unfixed=patch(doc,"1   1 2 efixed no_refine noncontent\n","1   1 2 no_refine noncontent\n") &&
                           !SourceDocument::importRoot(IdePort::bytes(shell,doc),builtPath).document().edges.value(0).properties.fixed;
        ed->undo(); ed->undo();
        check(exact && unfixed && IdePort::bytes(shell,doc)==before,
              "text edits: removing ' bare' from edge 1 takes exactly its bytes, removing efixed unfixes the edge, "
              "and two Undos restore the text byte for byte");
        ed->setModified(false);
        // The handwritten file spells nodisplay: a flag edit keeps it.
        const auto handBytes=readPath(handPath);
        const auto handCopy=evidence("probes/all-editor.fe");
        writePath(handCopy,handBytes);
        const int handDoc=IdePort::open(shell,handCopy,&why);
        auto handExpected=handBytes;
        handExpected.replace("-9 fixed no_refine noncontent nodisplay\n","-9 fixed noncontent nodisplay\n");
        const bool kept=patch(handDoc,"-9 fixed no_refine noncontent nodisplay\n","-9 fixed noncontent nodisplay\n") &&
                        IdePort::bytes(shell,handDoc)==handExpected &&
                        SourceDocument::importRoot(handExpected,handCopy).document().facets.value(0).properties.noDisplay;
        if(ws->editorAt(handDoc)) { ws->editorAt(handDoc)->undo(); }
        check(handDoc>=0 && kept && IdePort::bytes(shell,handDoc)==handBytes,
              "text edits: in the handwritten file (facet 1 spelled nodisplay) removing no_refine takes only its "
              "bytes and the alias spelling nodisplay stays; Undo restores the file");
        if(ws->editorAt(handDoc)) ws->editorAt(handDoc)->setModified(false);
    }

    // Apply: the active engine prints the handwritten file's flags.
    {
        QString printed;
        const bool applied=IdePort::apply(shell,builtPath,120000,&why);
        const bool ran=applied && IdePort::runText(shell,flagScript.join('\n')+"\n",120000,&printed,&why);
        const auto activeValues=marked(printed.toUtf8());
        int activeSame=0;
        for(auto it=activeValues.cbegin();it!=activeValues.cend();++it) activeSame+=hand.value(it.key())==it.value();
        check(ran && activeValues.size()==flagScript.size() && activeSame==activeValues.size(),
              QString("Apply loads the Editor's cube into the active simulation, and the active engine prints the "
                      "handwritten file's flags, energy and volume: %1/%2 identical %3").arg(activeSame)
                  .arg(flagScript.size()).arg(why));
    }

    // ---- 3. the sample datafiles -------------------------------------------------------------
    {
        QStringList remaining,details;
        bool typedOk=true;
        for(const auto &name: {"mound.fe","quadm.fe","sphere.fe","tankex.fe"}) {
            const auto bytes=readPath(QString("fe/")+name);
            const auto imported=SourceDocument::importRoot(bytes,root.filePath(QString("fe/")+name));
            const auto regions=qualifierRegions(imported,bytes);
            remaining<<regions;
            const auto &d=imported.document();
            int fixedCount=0,noRefine=0;
            for(const auto &f: d.facets) { fixedCount+=f.properties.fixed; noRefine+=f.properties.noRefine; }
            for(const auto &e: d.edges) { fixedCount+=e.properties.fixed; noRefine+=e.properties.noRefine; }
            for(const auto &x: d.vertices) fixedCount+=x.properties.fixed;
            details<<QString("%1: valid %2, %3 fixed, %4 no_refine, symmetric_content %5, %6 row regions")
                         .arg(name).arg(imported.currentTextValid()).arg(fixedCount).arg(noRefine)
                         .arg(d.settings.symmetricContent).arg(regions.size());
            typedOk&=imported.currentTextValid();
            if(QString(name)=="sphere.fe" || QString(name)=="tankex.fe") typedOk&=d.settings.symmetricContent;
            if(QString(name)=="mound.fe") {
                bool top=false;
                for(const auto &f: d.facets)
                    top|=f.sourceLabel=="7" && f.properties.fixed && f.properties.noRefine;
                typedOk&=top;
            }
        }
        check(remaining.isEmpty() && typedOk,
              "fe/mound.fe, fe/quadm.fe, fe/sphere.fe and fe/tankex.fe import with no data.element_qualifiers "
              "source-only region; the flags and SYMMETRIC_CONTENT are typed: "+details.join("; ")+
              (remaining.isEmpty()?QString():" - remaining: "+remaining.join(" | ")));
    }
    const QStringList sphereScript={"printf \"21l load %.17g\\n\", total_energy",
        "printf \"21l volume %.17g\\n\", body[1].volume","g 5","printf \"21l g5 %.17g\\n\", total_energy",
        "printf \"21l g5volume %.17g\\n\", body[1].volume","r","g 5","printf \"21l rg5 %.17g\\n\", total_energy"};
    {
        // fe/sphere.fe without SYMMETRIC_CONTENT: typed back in the Editor.
        const auto sphere=QString::fromUtf8(readPath("fe/sphere.fe")).replace("\r\n","\n");
        auto without=sphere; without.replace(QRegularExpression("(?m)^SYMMETRIC_CONTENT[^\\n]*\\n"),QString());
        const auto withoutPath=evidence("sphere-nosymmetric.fe");
        writePath(withoutPath,without.toUtf8());
        const auto builtSphere=evidence("sphere-editor.fe");
        const auto typedBack=IdePort::typeBack(shell,sphere,"(?m)^SYMMETRIC_CONTENT[^\\n]*\\n",builtSphere,&why);
        const auto handValues=marked(cliOn("sphere-handwritten","fe/sphere.fe",sphereScript));
        const auto editorValues=marked(cliOn("sphere-editor",builtSphere,sphereScript));
        const auto plainValues=marked(cliOn("sphere-nosymmetric",withoutPath,sphereScript));
        QStringList sphereRows{"value\teditor\tfe/sphere.fe\twithout symmetric_content"};
        int same=0;
        for(auto it=handValues.cbegin();it!=handValues.cend();++it) {
            sphereRows<<it.key()+"\t"+editorValues.value(it.key())+"\t"+it.value()+"\t"+plainValues.value(it.key());
            same+=editorValues.value(it.key())==it.value();
        }
        writePath(evidence("sphere-values.txt"),(sphereRows.join('\n')+"\n").toUtf8());
        const bool matters=plainValues.value("g5")!=handValues.value("g5");
        check(typedBack==sphere && without!=sphere && handValues.size()==5 && same==5 && matters,
              QString("fe/sphere.fe without SYMMETRIC_CONTENT, opened in the Editor: typed back, the text is "
                      "fe/sphere.fe again; the CLI prints the same energy and volume as fe/sphere.fe at load, after "
                      "g 5 and after r, g 5 (%1/%2 identical), and the copy without it evolves differently (g 5: %3 "
                      "against %4; sphere-values.txt) %5")
                  .arg(same).arg(handValues.size()).arg(plainValues.value("g5"),handValues.value("g5"),why));
    }
    {
        // fe/mound.fe without facet 7's no_refine and fixed: typed back in the Editor.
        const auto mound=QString::fromUtf8(readPath("fe/mound.fe")).replace("\r\n","\n");
        auto without=mound; without.replace("no_refine density 0 fixed","density 0");
        const auto builtMound=evidence("mound-editor.fe");
        writePath(builtMound,without.toUtf8());
        const int moundDoc=IdePort::open(shell,builtMound,&why);
        const bool set=moundDoc>=0 && IdePort::patch(shell,moundDoc," density 0 "," no_refine density 0 fixed ") &&
                       ws->save(moundDoc,&why) &&
                       QString::fromUtf8(readPath(builtMound)).replace("\r\n","\n")==mound;
        const QStringList moundScript={"printf \"21l load %.17g\\n\", total_energy","r",
            "printf \"21l rfacets %d\\n\", sum(facet,1)","g 10","printf \"21l g10 %.17g\\n\", total_energy",
            "printf \"21l fixedfacets %d\\n\", sum(facet where fixed,1)"};
        const auto handValues=marked(cliOn("mound-handwritten","fe/mound.fe",moundScript));
        const auto editorValues=marked(cliOn("mound-editor",builtMound,moundScript));
        QStringList moundRows{"value\teditor\tfe/mound.fe"};
        int same=0;
        for(auto it=handValues.cbegin();it!=handValues.cend();++it) {
            moundRows<<it.key()+"\t"+editorValues.value(it.key())+"\t"+it.value();
            same+=editorValues.value(it.key())==it.value();
        }
        writePath(evidence("mound-values.txt"),(moundRows.join('\n')+"\n").toUtf8());
        check(set && handValues.size()==4 && same==4,
              QString("fe/mound.fe without facet 7's no_refine and fixed: both typed back in the Editor give "
                      "fe/mound.fe again; the CLI prints the same energy, refined facet count, fixed facet count and "
                      "energy after r, g 10 as fe/mound.fe (%1/%2 identical; mound-values.txt) %3")
                  .arg(same).arg(handValues.size()).arg(why));
    }

    // ---- 4. the manual, JSON, the other spellings of the row and the corpus ------------------
    {
        // The Editor's hover and F1 read the manual index (plan 5.5).
        const auto &manual=ws->manualIndex();
        QStringList reached,missing;
        for(const auto &flag: {"fixed","bare","hit_partner","efixed","no_refine","noncontent","no_display",
                               "symmetric_content"}) {
            const auto *topic=manual.find(flag);
            (topic?reached:missing)<<QString(flag)+(topic?"="+topic->file+"#"+topic->anchor:QString());
        }
        check(missing.isEmpty(),"the Editor's manual index has a topic for each flag and symmetric_content ("+
              reached.join(", ")+")"+(missing.isEmpty()?QString():"; missing: "+missing.join(", ")));
    }
    {
        auto json=SourceDocument::importRoot(readPath(handPath),handPath).document();
        QList<Diagnostic> ignored;
        const auto back=ModelDocument::deserialize(json.serialize(),&ignored);
        check(back && back->toJson()==json.toJson() && back->emitCanonical().source==json.emitCanonical().source &&
              back->edges.value(0).properties.efixed && back->facets.value(0).properties.noDisplay &&
              back->settings.symmetricContent,
              "the author JSON keeps the flags, their spellings and symmetric_content (additive fields)");
    }
    {
        // The row's other spellings are typed by earlier cards; `self` is not
        // an element-line word (the element in an attribute function, 21m).
        const QByteArray text=
            "boundary 1 parameters 1 partner_hitting\nx1: p1\nx2: 0\nx3: 0\n"
            "method_instance mi method edge_length ignore_fixed ignore_constraints\n";
        const auto imported=SourceDocument::importRoot(text,evidence("probes/others.fe"));
        const auto &d=imported.document();
        const bool partner=!d.boundaries.isEmpty() && d.boundaries[0].partnerHitting;
        const bool ignore=!d.methodInstances.isEmpty() && d.methodInstances[0].ignoreFixed &&
                          d.methodInstances[0].ignoreConstraints;
        QStringList rows;
        for(const auto &r: imported.opaqueRegions()) rows<<r.coverageId;
        check(partner && ignore && !rows.contains("data.element_qualifiers"),
              "the row's other spellings stay typed where earlier cards put them: partner_hitting on a boundary "
              "(21j) and ignore_fixed / ignore_constraints on a method instance (V08-01)");
    }
    {
        QStringList rows{"file,valid,flags,symmetric_content,element_qualifier_regions"};
        int files=0,flags=0,regions=0;
        QStringList remainder;
        for(const auto &name: QDir(root.filePath("fe")).entryList({"*.fe"},QDir::Files,QDir::Name)) {
            const auto bytes=readPath("fe/"+name);
            const auto imported=SourceDocument::importRoot(bytes,root.filePath("fe/"+name));
            const auto &d=imported.document();
            int fileFlags=0;
            auto countFlags=[&](const ElementProperties &p) {
                fileFlags+=p.fixed+p.noRefine+p.bare+p.hitPartner+p.noncontent+p.noDisplay;
            };
            for(const auto &x: d.vertices) countFlags(x.properties);
            for(const auto &e: d.edges) countFlags(e.properties);
            for(const auto &f: d.facets) countFlags(f.properties);
            fileFlags+=d.settings.symmetricContent;
            const auto found=qualifierRegions(imported,bytes);
            for(const auto &r: found) remainder<<name+": "+r;
            flags+=fileFlags; regions+=found.size(); ++files;
            rows<<QString("%1,%2,%3,%4,%5").arg(name).arg(imported.currentTextValid()).arg(fileFlags)
                      .arg(d.settings.symmetricContent).arg(found.size());
        }
        writePath(evidence("corpus-flags.csv"),(rows.join('\n')+"\n").toUtf8());
        writePath(evidence("element-qualifiers-remainder.txt"),(remainder.join('\n')+"\n").toUtf8());
        check(regions==0 && flags>0,
              QString("the %1 sample datafiles hold no data.element_qualifiers source-only region (%2 typed flags and "
                      "settings; corpus-flags.csv)%3").arg(files).arg(flags)
                  .arg(remainder.isEmpty()?QString():": "+remainder.join(" | ")));
    }

    ws->setCurrent(doc);
    QTest::qWait(100);
    check(shell.grab().save(evidence("21l-element-flags.png")),"Editor screenshot saved as evidence");
    IdePort::leave(shell);
    log<<"checks "<<count<<'\n'<<"RESULT "<<(passed?"PASS":"FAIL")<<'\n';
    return passed?0:1;
}
