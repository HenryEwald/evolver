// 21l gate: element flags and qualifiers.
//
// Through the real Author dock and Model settings dock, the active engine and
// the plain CLI (bin/evolver.exe -p1):
//   1. which flag each datafile element reader takes (vertex, edge, facet,
//      body lines) and what the header's symmetric_content and area_fixed do
//      is measured live on the CLI, and the author document accepts exactly
//      the flags the reader takes; each accepted probe's canonical emission
//      keeps efixed (its own token) and prints the same values, and the
//      alias nodisplay reads as no_display (kept as spelled in kept text);
//   2. every flag is set with the flag row on its element type (and
//      symmetric_content with the Model settings check box) on a plain cube;
//      the kept text and the canonical emission load in a real engine and
//      print the same flags, energies and refined element counts as the
//      handwritten file; a wrong element type is refused with the reader's
//      warning; Clear removes exactly the flag's bytes; Apply loads it;
//   3. fe/mound.fe, fe/quadm.fe, fe/sphere.fe and fe/tankex.fe import with no
//      source-only region of the row; fe/sphere.fe's SYMMETRIC_CONTENT and
//      fe/mound.fe's facet flags set again with the widgets on copies without
//      them print the same values as the handwritten files in the CLI;
//   4. the manual links, the author JSON and the sample corpus.
#include "authoring/editordocument.h"
#include "authoring/sourceimport.h"
#include "engine.h"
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

int verifyElementFlags(Shell &shell,Engine &active,const QString &engineExecutable,const QString &directory)
{
    Q_UNUSED(engineExecutable);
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
        process.setProgram(root.filePath("bin/evolver.exe"));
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
        {"v_efixed","","efixed","","",v,false,none,{"2105"},"warning 2105",{},"edges only"},
        {"v_no_refine","","no_refine","","",v,false,none,{"2105"},"warning 2105",{},""},
        {"v_noncontent","","noncontent","","",v,false,none,{"2105"},"warning 2105",{},""},
        {"v_nodisplay","","nodisplay","","",v,false,none,{"2105"},"warning 2105",{},""},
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
        {"g_symmetric","symmetric_content\n","","","",v,true,with({{"symc","1"},{"volume","0.99999999999999989"}}),
         {},{},"symmetric_content","read back from the engine's dump; the (x,y,z)/3 form sums to 1 - 1.1e-16"},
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

    // ---- 2. every flag set with the widgets on a plain cube ----------------------------------
    shell.setAuthorMode(true);
    auto &document=*shell.authorDocument;
    auto *status=shell.findChild<QLabel *>("authorStatus");
    auto *flagKeyword=shell.findChild<QComboBox *>("authorFlagKeyword");
    auto *setFlag=shell.findChild<QPushButton *>("authorSetFlag");
    auto *clearFlag=shell.findChild<QPushButton *>("authorClearFlag");
    auto *flagManual=shell.findChild<QPushButton *>("authorFlagManual");
    auto *symmetric=shell.findChild<QCheckBox *>("settingsSymmetricContent");
    auto *symmetricManual=shell.findChild<QPushButton *>("settingsSymmetricContentManual");
    auto *applySettings=shell.findChild<QPushButton *>("settingsApply");
    check(status && flagKeyword && setFlag && clearFlag && flagManual && symmetric && symmetricManual && applySettings &&
          flagKeyword->count()==8 && flagKeyword->accessibleName()=="Element flag",
          "the Author dock has the element flag row (8 flags, Set, Clear, Manual; accessible name) and Model "
          "settings the symmetric_content check box with its manual button");
    shell.authorDock->raise();
    QTest::qWait(50);
    const auto plain=QString::fromLatin1(cubeBody).arg("","","","volume 1").toUtf8();
    const auto plainPath=evidence("cube-plain.fe");
    writePath(plainPath,plain);
    QString why;
    const bool opened=document.openSource(plain,plainPath,&why);
    shell.renderAuthor();
    auto tables={shell.authorVertexTable,shell.authorEdgeTable,shell.authorFacetTable,shell.authorBodyTable};
    auto selectRows=[&](QTableWidget *table,const QList<int> &rows) {
        for(auto *t: tables) t->clearSelection();
        for(int row: rows)
            table->selectionModel()->select(table->model()->index(row,0),QItemSelectionModel::Select|QItemSelectionModel::Rows);
        QTest::qWait(10);
    };
    int entries=0;
    auto setOn=[&](QTableWidget *table,int row,const QString &flag,bool on=true) {
        selectRows(table,{row});
        flagKeyword->setCurrentText(flag);
        const int size=document.historySize(),cursor=document.historyCursor();
        click(on?setFlag:clearFlag);
        const bool added=document.historyCursor()!=cursor || document.historySize()!=size;
        entries+=added;
        return added;
    };
    bool gestures=opened;
    for(const auto &flag: {"fixed","bare","hit_partner"}) gestures&=setOn(shell.authorVertexTable,0,flag);
    for(const auto &flag: {"efixed","no_refine","bare","noncontent"}) gestures&=setOn(shell.authorEdgeTable,0,flag);
    for(const auto &flag: {"fixed","no_refine","noncontent","no_display"}) gestures&=setOn(shell.authorFacetTable,0,flag);
    // Wrong element types: refused with the reader's warning, no Author entry.
    QStringList refusals;
    bool refusedAll=true;
    for(const auto &[table,flag,code]: std::initializer_list<std::tuple<QTableWidget *,const char *,const char *>>{
            {shell.authorVertexTable,"noncontent","2105"},{shell.authorVertexTable,"efixed","2105"},
            {shell.authorEdgeTable,"hit_partner","2110"},{shell.authorEdgeTable,"nodisplay","2110"},
            {shell.authorFacetTable,"bare","2115"},{shell.authorBodyTable,"fixed","2119"}}) {
        const bool added=setOn(table,table==shell.authorVertexTable?1:0,flag);
        const auto text=status->text();
        refusals<<QString(flag)+": "+text;
        refusedAll&=!added && text.contains(QString("warning ")+code);
    }
    for(auto &line: refusals) log<<"refusal "<<line<<'\n';
    shell.settingsDock->raise();
    QTest::qWait(20);
    symmetric->setChecked(true);
    click(applySettings);
    ++entries;
    shell.authorDock->raise();
    const auto &model=document.model();
    const auto &vp=model.vertices.value(0).properties,&ep=model.edges.value(0).properties,
               &fp=model.facets.value(0).properties;
    const bool typed=vp.fixed && vp.bare && vp.hitPartner && ep.fixed && ep.efixed && ep.noRefine && ep.bare &&
                     ep.noncontent && fp.fixed && fp.noRefine && fp.noncontent && fp.noDisplay &&
                     model.settings.symmetricContent;
    const auto built=document.source();
    const auto builtPath=evidence("cube-widgets.fe");
    writePath(builtPath,built);
    const auto builtText=QString::fromUtf8(built);
    const bool spelled=builtText.contains("1  0.0 0.0 0.0 fixed bare hit_partner\n") &&
                       builtText.contains("1   1 2 efixed no_refine bare noncontent\n") &&
                       builtText.contains("1   1 10 -5  -9 fixed no_refine noncontent no_display\n") &&
                       builtText.contains("symmetric_content");
    log<<"widgets: opened "<<opened<<" ("<<why<<"), gestures "<<gestures<<", typed "<<typed<<", entries "<<entries
       <<"; text:\n"<<builtText<<'\n';
    check(gestures && typed && spelled && entries==12,
          QString("11 flags set with the flag row on the element types that take them (vertex 1: fixed, bare, "
                  "hit_partner; edge 1: efixed, no_refine, bare, noncontent; facet 1: fixed, no_refine, noncontent, "
                  "no_display) and symmetric_content with the Model settings check box: %1 Author entries, each flag "
                  "typed in the model and written with its spelling (cube-widgets.fe)").arg(entries));
    check(refusedAll,"a flag on an element type whose reader ignores it is refused with that reader's warning and "
                     "adds no Author entry: "+refusals.join("; "));
    // The widget-built text, its canonical emission and the handwritten file.
    const auto handPath=evidence("probes/all.fe");
    const auto canonicalPath=evidence("cube-widgets-canonical.fe");
    writePath(canonicalPath,model.emitCanonical().source);
    const auto hand=cliValues("cube-handwritten",handPath,evolveScript).first;
    const auto widgets=cliValues("cube-widgets",builtPath,evolveScript).first;
    const auto canonical=cliValues("cube-widgets-canonical",canonicalPath,evolveScript).first;
    QStringList rows{"value\twidgets\tcanonical\thandwritten"};
    int identical=0;
    for(auto it=hand.cbegin();it!=hand.cend();++it) {
        rows<<it.key()+"\t"+widgets.value(it.key())+"\t"+canonical.value(it.key())+"\t"+it.value();
        identical+=widgets.value(it.key())==it.value() && canonical.value(it.key())==it.value();
    }
    writePath(evidence("cube-values.txt"),(rows.join('\n')+"\n").toUtf8());
    check(hand.size()==18 && identical==hand.size() && hand.value("redges")=="129" && hand.value("symc")=="1",
          QString("the widget-built cube, its canonical emission and the handwritten file print the same 11 flags, "
                  "symmetric_content (engine dump), energy and volume at load, element counts after r (129 edges: "
                  "edge 1 and facet 1 are not refined) and energy after g 5: %1/%2 identical (cube-values.txt)")
              .arg(identical).arg(hand.size()));
    // Kept text: Clear removes exactly the flag's bytes; clearing fixed drops efixed.
    {
        const auto before=document.source();
        const bool cleared=setOn(shell.authorEdgeTable,0,"bare",false);
        auto expected=before; expected.replace("1   1 2 efixed no_refine bare noncontent\n","1   1 2 efixed no_refine noncontent\n");
        const bool exact=cleared && document.source()==expected;
        setOn(shell.authorEdgeTable,0,"fixed",false);
        const bool unfixed=!document.model().edges.value(0).properties.fixed &&
                           !document.model().edges.value(0).properties.efixed &&
                           QString::fromUtf8(document.source()).contains("1   1 2 no_refine noncontent\n");
        click(shell.findChild<QPushButton *>("authorUndo"));
        click(shell.findChild<QPushButton *>("authorUndo"));
        check(exact && unfixed && document.source()==before,
              "kept text: Clear bare removes exactly ' bare' from edge 1, clearing fixed also drops the efixed "
              "spelling, and two Undos restore the text byte for byte");
        // The handwritten file spells nodisplay: a flag edit keeps it.
        const auto hand=readPath(evidence("probes/all.fe"));
        const bool handOpened=document.openSource(hand,evidence("probes/all.fe"),&why);
        shell.renderAuthor();
        setOn(shell.authorFacetTable,0,"no_refine",false);
        auto handExpected=hand;
        handExpected.replace("-9 fixed no_refine noncontent nodisplay\n","-9 fixed noncontent nodisplay\n");
        const bool kept=document.source()==handExpected && document.model().facets.value(0).properties.noDisplay;
        click(shell.findChild<QPushButton *>("authorUndo"));
        check(handOpened && kept && document.source()==hand,
              "kept text: in the handwritten file (facet 1 spelled nodisplay) clearing no_refine removes only its "
              "bytes and the alias spelling nodisplay stays; Undo restores the file");
        document.openSource(built,builtPath,&why);
        shell.renderAuthor();
    }

    // Apply: the active engine prints the handwritten file's flags.
    const auto generation=active.stateGeneration;
    click(shell.findChild<QPushButton *>("authorApply"));
    const bool applied=wait([&] { return shell.authorValidation==nullptr && active.stateGeneration>generation &&
                                         active.ready && active.haveState; },120000) && document.appliedMatchesDocument();
    const auto start=active.stdoutBytes.size();
    int sent=0;
    for(const auto &command: flagScript) {
        if(!shell.dispatch(command,"21l element flags")) break;
        ++sent;
        QTest::qWait(1);
        if(!wait([&] { return (active.ready && !active.busy()) || active.failed || active.finished; })) break;
    }
    wait([&] { return marked(active.stdoutBytes.mid(start)).size()>=flagScript.size(); },20000);
    const auto activeValues=marked(active.stdoutBytes.mid(start));
    int activeSame=0;
    for(auto it=activeValues.cbegin();it!=activeValues.cend();++it) activeSame+=hand.value(it.key())==it.value();
    check(applied && sent==flagScript.size() && activeValues.size()==flagScript.size() && activeSame==activeValues.size(),
          QString("Apply loads the widget-built cube into the active simulation, and the active engine prints the "
                  "handwritten file's flags, energy and volume: %1/%2 identical").arg(activeSame).arg(flagScript.size()));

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
        const auto sphere=readPath("fe/sphere.fe");
        auto without=QString::fromUtf8(sphere);
        without.replace(QRegularExpression("(?m)^SYMMETRIC_CONTENT[^\\n]*\\n"),QString());
        const auto withoutPath=evidence("sphere-nosymmetric.fe");
        writePath(withoutPath,without.toUtf8());
        const bool openedSphere=document.openSource(without.toUtf8(),withoutPath,&why);
        shell.renderAuthor();
        shell.settingsDock->raise();
        QTest::qWait(20);
        const bool uncheckedFirst=!symmetric->isChecked();
        symmetric->setChecked(true);
        click(applySettings);
        shell.authorDock->raise();
        const auto builtSphere=evidence("sphere-widgets.fe");
        writePath(builtSphere,document.source());
        const auto handValues=marked(cliOn("sphere-handwritten","fe/sphere.fe",sphereScript));
        const auto widgetValues=marked(cliOn("sphere-widgets",builtSphere,sphereScript));
        const auto plainValues=marked(cliOn("sphere-nosymmetric",withoutPath,sphereScript));
        QStringList sphereRows{"value\twidgets\tfe/sphere.fe\twithout symmetric_content"};
        int same=0;
        for(auto it=handValues.cbegin();it!=handValues.cend();++it) {
            sphereRows<<it.key()+"\t"+widgetValues.value(it.key())+"\t"+it.value()+"\t"+plainValues.value(it.key());
            same+=widgetValues.value(it.key())==it.value();
        }
        writePath(evidence("sphere-values.txt"),(sphereRows.join('\n')+"\n").toUtf8());
        const bool matters=plainValues.value("g5")!=handValues.value("g5");
        check(openedSphere && uncheckedFirst && document.model().settings.symmetricContent && handValues.size()==5 &&
              same==5 && matters,
              QString("fe/sphere.fe without SYMMETRIC_CONTENT, opened in the Author dock: the Model settings check box "
                      "sets symmetric_content (one Author entry); the CLI prints the same energy and volume as "
                      "fe/sphere.fe at load, after g 5 and after r, g 5 (%1/%2 identical), and the copy without it "
                      "evolves differently (g 5: %3 against %4; sphere-values.txt)")
                  .arg(same).arg(handValues.size()).arg(plainValues.value("g5"),handValues.value("g5")));
    }
    {
        const auto mound=readPath("fe/mound.fe");
        auto without=QString::fromUtf8(mound);
        without.replace("no_refine density 0 fixed","density 0");
        const auto withoutPath=evidence("mound-noflags.fe");
        writePath(withoutPath,without.toUtf8());
        const bool openedMound=document.openSource(without.toUtf8(),withoutPath,&why);
        shell.renderAuthor();
        int row=-1;
        for(int k=0;k<document.model().facets.size();++k) if(document.model().facets[k].sourceLabel=="7") row=k;
        const bool set=row>=0 && setOn(shell.authorFacetTable,row,"no_refine") && setOn(shell.authorFacetTable,row,"fixed");
        const auto builtMound=evidence("mound-widgets.fe");
        writePath(builtMound,document.source());
        const QStringList moundScript={"printf \"21l load %.17g\\n\", total_energy","r",
            "printf \"21l rfacets %d\\n\", sum(facet,1)","g 10","printf \"21l g10 %.17g\\n\", total_energy",
            "printf \"21l fixedfacets %d\\n\", sum(facet where fixed,1)"};
        const auto handValues=marked(cliOn("mound-handwritten","fe/mound.fe",moundScript));
        const auto widgetValues=marked(cliOn("mound-widgets",builtMound,moundScript));
        QStringList moundRows{"value\twidgets\tfe/mound.fe"};
        int same=0;
        for(auto it=handValues.cbegin();it!=handValues.cend();++it) {
            moundRows<<it.key()+"\t"+widgetValues.value(it.key())+"\t"+it.value();
            same+=widgetValues.value(it.key())==it.value();
        }
        writePath(evidence("mound-values.txt"),(moundRows.join('\n')+"\n").toUtf8());
        check(openedMound && set && handValues.size()==4 && same==4,
              QString("fe/mound.fe without facet 7's no_refine and fixed: both set again with the flag row; the CLI "
                      "prints the same energy, refined facet count, fixed facet count and energy after r, g 10 as "
                      "fe/mound.fe (%1/%2 identical; mound-values.txt)").arg(same).arg(handValues.size()));
    }

    // ---- 4. the manual, JSON, the other spellings of the row and the corpus ------------------
    {
        const auto elements=QString::fromLatin1(readPath("doc/elements.htm"));
        QStringList reached,missing;
        for(int i=0;i<flagKeyword->count();++i) {
            flagKeyword->setCurrentIndex(i);
            const QUrl url(flagManual->property("manualUrl").toString());
            const bool ok=url.isLocalFile() && QFileInfo(url.toLocalFile()).fileName()=="elements.htm" &&
                          QFileInfo::exists(url.toLocalFile()) &&
                          elements.contains("<a name=\""+url.fragment()+"\">");
            (ok?reached:missing)<<flagKeyword->currentText()+"#"+url.fragment();
        }
        const QUrl symmetricUrl(symmetricManual->property("manualUrl").toString());
        const bool symmetricOk=symmetricUrl.isLocalFile() && symmetricUrl.fragment()=="symmetric_content" &&
            QString::fromLatin1(readPath("doc/datafile.htm")).contains("<a name=\"symmetric_content\">");
        check(missing.isEmpty() && symmetricOk,
              "the Element flag manual button reaches doc/elements.htm at each flag's section ("+reached.join(", ")+
              ") and the Symmetric content manual button doc/datafile.htm#symmetric_content"+
              (missing.isEmpty()?QString():"; missing: "+missing.join(", ")));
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

    shell.authorDock->raise();
    QTest::qWait(100);
    check(shell.authorDock->grab().save(evidence("21l-element-flags.png")),"Author dock screenshot saved as evidence");
    shell.setAuthorMode(false);
    log<<"checks "<<count<<'\n'<<"RESULT "<<(passed?"PASS":"FAIL")<<'\n';
    return passed?0:1;
}
