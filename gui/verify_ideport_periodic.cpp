// V08-03 acceptance gate: periodic (torus) and symmetry-group models.
//
// The symmetry-group catalog is reconciled with src/registry.c
// sym_register[] at run time.  A periodic film - a square tube around the
// cell's z edge that crosses the x, y and z cell faces of a 1 x 1 x 1.2 torus
// and encloses one body - is typed in the Editor (D-238 Task 34,
// ide-port-periodic; the Author and Model settings docks are removed): the
// torus header and every edge wrap typed back into the handwritten tube.  It
// is validated in the preview engine and applied to the active simulation;
// the handwritten datafile runs in a separate real engine, and both run the
// same command script.  fe/twointor.fe is imported, re-emitted with every
// period, wrap and body, and its re-emission and the original are run the
// same way.  Every printed value is compared as the engine's own %.17g text.
// A symmetry group with its parameter is typed in the Editor, fe/symtest.fe
// and fe/100grain.fe import, and the declarations the engine rejects are
// refused by the authoring validator.
#include "authoring/editordocument.h"
#include "authoring/expression.h"
#include "authoring/sourceimport.h"
#include "authoring/symmetrycatalog.h"
#include "authoring/validation.h"
#include "engine.h"
#include "verify_ideport.h"
#include "ide/editorworkspace.h"
#include "ide/feeditor.h"
#include "shell.h"
#include "viewport.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDir>
#include <QDockWidget>
#include <QElapsedTimer>
#include <QFile>
#include <QItemSelectionModel>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QRegularExpression>
#include <QScrollArea>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QTableWidget>
#include <QTextStream>
#include <QtTest/QTest>
#include <cmath>

using namespace Authoring;
using namespace Authoring::Expressions;

namespace {

QString canonical(const QString &text,int dimension)
{
    if(text.isEmpty()) return QString();
    Context context; context.where=Context::DatafileValue; context.allowUnknownSymbols=true;
    context.spaceDimension=dimension;
    const auto parsed=parse(text,context);
    return parsed.expr?emitSource(*parsed.expr):"<unparsed:"+text+">";
}

QString wrapText(const QVector<int> &wrap,int dimension)
{
    QStringList symbols;
    for(int axis=0;axis<dimension;++axis) {
        const int value=wrap.value(axis,0);
        symbols<<(value>0?"+":value<0?"-":"*");
    }
    return symbols.join(' ');
}

// What a source states about a periodic model: settings, periods, element
// values, every edge's wrap and the topology by label.
QStringList periodicSignature(const ModelDocument &model)
{
    QStringList lines;
    const int n=model.settings.spaceDimension;
    const auto &s=model.settings;
    lines<<QString("settings %1 %2 dim=%3 periodic=%4 group=%5").arg(s.representation,s.order).arg(n)
           .arg(s.periodic,s.symmetryGroup);
    auto matrix=[&](const QString &name,const QVector<QVector<QString>> &rows) {
        for(int i=0;i<rows.size();++i) {
            QStringList values;
            for(const auto &value: rows[i]) values<<canonical(value,n);
            lines<<name+" "+QString::number(i+1)+" "+values.join(" ");
        }
    };
    matrix("period",s.periods);
    matrix("display_period",s.displayPeriods);
    for(const auto &p: model.parameters) lines<<"parameter "+p.name.toLower()+" = "+canonical(p.value,n);
    QHash<AuthorId,QString> vertexLabel,edgeLabel,facetLabel;
    for(const auto &v: model.vertices) {
        vertexLabel.insert(v.authorId,v.sourceLabel);
        QStringList values;
        for(const auto &x: v.coordinates) values<<canonical(x,n);
        lines<<"vertex "+v.sourceLabel+" "+values.join(" ")+(v.properties.fixed?" fixed":"");
    }
    for(const auto &e: model.edges) {
        edgeLabel.insert(e.authorId,e.sourceLabel);
        lines<<"edge "+e.sourceLabel+" "+vertexLabel.value(e.tail)+" "+vertexLabel.value(e.head)+" "+
               (e.wrapCode.isEmpty()?wrapText(e.wrap,n):"wrap "+canonical(e.wrapCode,n));
    }
    for(const auto &f: model.facets) {
        facetLabel.insert(f.authorId,f.sourceLabel);
        QStringList loop;
        for(const auto &r: f.boundary) loop<<(r.reversed?"-":"")+edgeLabel.value(r.target);
        lines<<"facet "+f.sourceLabel+" "+loop.join(" ");
    }
    for(const auto &b: model.bodies) {
        QStringList shell;
        for(const auto &r: b.boundary) shell<<(r.reversed?"-":"")+facetLabel.value(r.target);
        lines<<"body "+b.sourceLabel+" "+shell.join(" ")+" volume="+canonical(b.targetVolume.value_or(QString()),n);
    }
    return lines;
}

QStringList differences(const QStringList &a,const QStringList &b)
{
    QStringList result;
    for(int i=0;i<qMax(a.size(),b.size());++i)
        if(a.value(i)!=b.value(i)) result<<a.value(i)+" || "+b.value(i);
    return result;
}

QString linkText(const SourceDocument &source,const AuthorId &id,const QString &role)
{
    for(const auto &link: source.links(id))
        if(link.role==role)
            return QString::fromUtf8(source.sourceBytes().mid(link.byteBegin,link.byteEnd-link.byteBegin));
    return QString();
}

QString spanText(const Emission &emission,const AuthorId &id,const QString &role)
{
    for(const auto &span: emission.fields)
        if(span.authorId==id && span.role==role)
            return QString::fromUtf8(emission.source.mid(span.byteBegin,span.byteEnd-span.byteBegin));
    return QString();
}

// src/registry.c sym_register[]: name and flags of each row, comments removed.
QList<QPair<QString,QStringList>> registryRows(QString text)
{
    text.remove(QRegularExpression("/\\*.*?\\*/",QRegularExpression::DotMatchesEverythingOption));
    text.remove(QRegularExpression("//[^\\n]*"));
    const int start=text.indexOf("sym_register[] =");
    const int end=text.indexOf("};",start);
    QList<QPair<QString,QStringList>> rows;
    if(start<0 || end<0) return rows;
    const QRegularExpression row("\\{\\s*\"([^\"]+)\"\\s*,([^,]*),");
    auto it=row.globalMatch(text.mid(start,end-start));
    while(it.hasNext()) {
        const auto match=it.next();
        QStringList flags;
        for(const auto &flag: match.captured(2).split(QRegularExpression("[|\\s]+"),Qt::SkipEmptyParts))
            if(flag!="0") flags<<flag;
        flags.sort();
        rows.append({match.captured(1),flags});
    }
    return rows;
}

} // namespace

int verifyIdePortPeriodic(Shell &shell,Engine &active,const QString &engineExecutable,const QString &directory)
{
    // Pixel evidence is compared in the phase-17 Legacy picture (viewport design VD-5).
    shell.viewport->setPresentation(ViewPresentation::legacy());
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
        QFile file(root.filePath(path));
        return file.open(QIODevice::ReadOnly)?file.readAll():QByteArray();
    };
    auto save=[&](const QString &name,const QByteArray &bytes) {
        QFile file(QDir(directory).filePath(name));
        return file.open(QIODevice::WriteOnly) && file.write(bytes)==bytes.size();
    };

    // ---- 0. prerequisite and the active simulation -------------------------
    check(readFile("planning/gui/validation/V08-02-native/checks.txt").contains("RESULT PASS"),
          "prerequisite V08-02 evidence records RESULT PASS");
    check(wait([&] { return active.ready && active.haveState; }),"active simulation reaches a ready boundary");
    const auto activePid=active.childProcessId();
    const auto activeGeneration=active.stateGeneration,activeRevision=active.stateRevision;

    // D-238 Task 34: the Author and Model settings docks are removed. The
    // tube their widgets built is the handwritten fixture; its torus header
    // and every wrap are typed back in the Editor as one edit.
    shell.autosaveEnabled=false;
    shell.confirmDiscard=[](const QString &) { return true; };
    auto *ws=IdePort::enter(shell);
    check(ws!=nullptr,"the Editor workspace is shown");

    // ---- 1. the symmetry-group catalog against src/registry.c -----------------
    const auto registry=registryRows(QString::fromLatin1(readFile("src/registry.c")));
    bool rowsEqual=registry.size()==symmetryGroups().size();
    for(int i=0;rowsEqual && i<registry.size();++i) {
        auto flags=symmetryGroups()[i].flags; flags.sort();
        rowsEqual&=registry[i].first==symmetryGroups()[i].name && registry[i].second==flags;
    }
    log<<"registry rows "<<registry.size()<<'\n';
    check(!registry.isEmpty() && rowsEqual,
          QString("the symmetry-group catalog lists all %1 sym_register[] rows of src/registry.c, in order, with "
                  "identical flags").arg(registry.size()));
    const auto quotientSource=QString::fromLatin1(readFile("src/quotient.c"));
    bool namesExist=true;
    for(const auto &group: symmetryGroups())
        for(const auto &parameter: group.parameters)
            namesExist&=quotientSource.contains("\""+parameter.name+"\"");
    check(namesExist,"every group parameter the catalog offers is a global name src/quotient.c looks up");

    // ---- 2. the periodic tube, typed in the Editor ------------------------------------
    const auto handBytes=readFile("planning/gui/fixtures/authoring/v08-periodic-handwritten.fe");
    const QString handPath=root.filePath("planning/gui/fixtures/authoring/v08-periodic-handwritten.fe");
    const QString handText=QString::fromUtf8(handBytes).replace("\r\n","\n");
    const QString editorPath=QDir(directory).absoluteFilePath("v08-periodic-generated.fe");
    QString why;
    const QString typed=IdePort::typeBack(shell,handText,
        "torus\\n\\nperiods\\n(?:[^\\n]*\\n){3}\\n|  [-*+] [-*+] [-*+](?=\\n)",editorPath,&why);
    const int editorDoc=ws?ws->indexOfPath(editorPath):-1;
    Ide::FeEditor *ed=editorDoc>=0?ws->editorAt(editorDoc):nullptr;
    check(!typed.isEmpty() && typed==handText,
          "the torus header, its 3 x 3 periods and the wrap symbols of all 24 edges typed back in the Editor give "
          "the handwritten tube's text exactly "+why);
    const auto editorBytes=IdePort::bytes(shell,editorDoc);
    {
        bool one=false;
        if(ed) { ed->undo(); one=!IdePort::bytes(shell,editorDoc).contains("+ * *") && !IdePort::bytes(shell,editorDoc).contains("0  0  1.2"); ed->redo(); }
        check(one && IdePort::bytes(shell,editorDoc)==editorBytes,
              "the typed header and wraps are one Editor edit: one Undo removes them all and Redo restores them");
    }
    const auto editorImport=SourceDocument::importRoot(editorBytes,editorPath);
    const auto film=editorImport.document();
    int wrappedEdges=0;
    for(const auto &edge: film.edges) for(int w: edge.wrap) if(w) { ++wrappedEdges; break; }
    check(editorImport.currentTextValid() && film.settings.periodic=="torus" && film.settings.periods.size()==3 &&
          film.settings.periods[2][2]=="1.2" && film.vertices.size()==8 && film.edges.size()==24 &&
          wrappedEdges==20 && film.facets.size()==16 && film.bodies.size()==1,
          "the Editor's text imports as torus with periods a1=(1,0,0), a2=(0,1,0), a3=(0,0,1.2), 8 vertices, 24 "
          "edges of which 20 cross the cell, 16 facets and one body");
    // The authoring report of the Editor's text (facet normals across the wraps).
    EditorDocument document;
    check(document.openSource(editorBytes,editorPath,&why),"the Editor's text opens in an authoring document "+why);
    const auto report=document.report();
    check(report.valid,"the periodic tube validates with no errors");
    bool normalsOut=true;
    for(const auto &facet: report.facets) {
        // The tube's axis is the cell's z edge nearest the unwrapped facet.
        const QVector3D radial(facet.centroid.x()-std::round(facet.centroid.x()),
                               facet.centroid.y()-std::round(facet.centroid.y()),0);
        normalsOut&=facet.hasNormal && QVector3D::dotProduct(facet.normal,radial)>0;
    }
    check(normalsOut,"facet normals, computed on the loops unwrapped across their crossings, all point away from the "
                     "tube axis at the nearest cell z edge");
    {
        // Edge 14 without its z crossing duplicates edge 2.
        auto duplicate=film; duplicate.edges[13].wrap={0,0,0};
        bool seen=false;
        for(const auto &d: duplicate.validate()) seen|=d.code=="duplicate_edge";
        check(seen,"a second edge between vertices 1 and 5 is reported as a duplicate crossing until its wrap * * + "
                   "is typed");
    }

    const auto filmEmission=film.emitCanonical();
    check(spanText(filmEmission,film.authorId,"periodic")=="torus" &&
          spanText(filmEmission,film.authorId,"period:2:2")=="1.2" &&
          spanText(filmEmission,film.edges[0].authorId,"wrap:0")=="+" &&
          spanText(filmEmission,film.edges[23].authorId,"wrap:2")=="+",
          "generated field spans map the torus keyword, each period entry and each wrap symbol to its owner");

    // Display periods: typed after the periods, imported with linked values, and undone.
    {
        const auto before=IdePort::bytes(shell,editorDoc);
        const bool typedDisplay=IdePort::patch(shell,editorDoc,"0  0  1.2\n\nvertices",
                                               "0  0  1.2\ndisplay_periods\n2  0  0\n0  1  0\n0  0  1.2\n\nvertices");
        const auto text=IdePort::bytes(shell,editorDoc);
        const auto displayed=SourceDocument::importRoot(text,"display.fe");
        check(typedDisplay && QString::fromUtf8(text).replace("\r\n","\n").contains("\ndisplay_periods\n2  0  0\n0  1  0\n0  0  1.2\n") &&
              displayed.currentTextValid() && displayed.document().settings.displayPeriods.value(0).value(0)=="2" &&
              linkText(displayed,displayed.document().authorId,"display_period:0:0")=="2",
              "display_periods typed after the periods imports with linked values");
        if(ed) ed->undo();
        check(IdePort::bytes(shell,editorDoc)==before,"Editor Undo removes the display periods");
    }

    // ---- 3. refusals (the authoring validator, as the engine refuses) ----------------
    const auto sourceBefore=document.source();
    const int historyBefore=document.historyCursor();
    auto refusedSettings=[&](ModelSettings settings,const QString &needle,const QString &name) {
        why.clear();
        const bool no=!document.setModelSettings(settings,&why);
        log<<"refusal "<<name<<": "<<why<<'\n';
        return no && why.contains(needle);
    };
    const auto base=document.model().settings;
    {
        auto s=base; s.periodic.clear(); s.periods.clear();
        check(refusedSettings(s,"not a torus","torus off with wraps"),
              "turning the torus off while edges cross the cell is refused (a wrap on a non-periodic model)");
    }
    {
        auto s=base; s.periods.removeLast();
        auto t=base; t.periods[1].removeLast();
        check(refusedSettings(s,"3903","two period rows") && refusedSettings(t,"3903","short period row"),
              "a period matrix that is not 3 x 3 is refused (engine error 3903)");
    }
    {
        auto s=base; s.periodic.clear(); s.periods.clear(); s.symmetryGroup="klein_bottle";
        check(refusedSettings(s,"1073","unregistered group"),"an unregistered symmetry group is refused (engine error 1073)");
    }
    {
        auto s=base; s.symmetryGroup="rotate";
        check(refusedSettings(s,"either a torus or a symmetry-group","torus and group"),
              "a torus and a symmetry group together are refused");
    }
    {
        const auto edge=document.model().edges[0].authorId;
        why.clear();
        const bool no=!document.setEdgeWrap(edge,{0,0,0},{},&why);
        log<<"refusal facet wraps: "<<why<<'\n';
        check(no && why.contains("do not cancel"),"removing edge 1's crossing is refused: its facets' wraps would not cancel");
        why.clear();
        const bool duplicate=!document.setEdgeWrap(document.model().edges[13].authorId,{0,0,0},{},&why);
        log<<"refusal duplicate: "<<why<<'\n';
        check(duplicate && why.contains("same crossing"),"edge 14 without its z crossing duplicates edge 2 and is refused");
        why.clear();
        const bool count=!document.setEdgeWrap(edge,{1,0},{},&why);
        log<<"refusal wrap count: "<<why<<'\n';
        check(count && why.contains("one per axis"),"a wrap with two entries in R^3 is refused");
    }
    check(document.historyCursor()==historyBefore && document.source()==sourceBefore,
          "every refusal leaves the source and history unchanged");
    {
        EditorDocument plain;
        plain.newEmpty("soapfilm",3);
        const auto a=plain.addVertex({"0","0","0"}),b=plain.addVertex({"1","0","0"});
        const auto edge=plain.connect(a,b);
        why.clear();
        const bool no=!plain.setEdgeWrap(edge,{1,0,0},{},&why);
        log<<"refusal plain wrap: "<<why<<'\n';
        why.clear();
        const bool code=!plain.setEdgeWrap(edge,{},"1",&why);
        check(no && code && plain.connect(a,b).isEmpty(),"in a non-periodic document a torus wrap and a wrap code are "
              "refused and a second edge between the same vertices is not connected");
    }

    // ---- 4. round trips and the handwritten import -----------------------------------
    const auto generated=SourceDocument::importRoot(filmEmission.source,"v08-periodic-canonical.fe");
    check(generated.currentTextValid() && periodicSignature(generated.document())==periodicSignature(film),
          "importing the canonical source reproduces the periods, every wrap, the facets and the body");
    const auto hand=SourceDocument::importRoot(handBytes,handPath);
    const auto handDiff=differences(periodicSignature(hand.document()),periodicSignature(film));
    log<<"handwritten_signature_differences "<<handDiff.join(" ;; ")<<'\n';
    for(const auto &d: hand.diagnostics()) log<<"handwritten_diagnostic "<<d.message<<'\n';
    check(hand.currentTextValid() && handDiff.isEmpty() && hand.opaqueRegions().isEmpty() && hand.readSection(),
          "the handwritten tube imports to the same periods, vertices, wraps, facets and body; its read "
          "section is a program record, not source-only (21e)");
    const auto &hd=hand.document();
    check(linkText(hand,hd.authorId,"periodic")=="torus" && linkText(hand,hd.authorId,"period:2:2")=="1.2" &&
          linkText(hand,hd.edges.value(23).authorId,"wrap:1")=="-" && linkText(hand,hd.edges.value(23).authorId,"wrap:2")=="+",
          "handwritten torus, period entries and wrap symbols map to their exact source bytes");
    QList<Diagnostic> roundTripDiagnostics;
    const auto roundTrip=ModelDocument::deserialize(film.serialize(),&roundTripDiagnostics);
    check(roundTrip && roundTrip->emitCanonical().source==filmEmission.source,
          "author JSON keeps the periodic settings and every wrap exactly");
    check(save("v08-periodic-author.json",film.serialize()),"author JSON saved as evidence");

    // ---- 5. engines ----------------------------------------------------------------
    check(active.childProcessId()==activePid && active.stateGeneration==activeGeneration &&
          active.stateRevision==activeRevision,"authoring and periodic edits left the active simulation untouched");
    QStringList commands;
    for(const auto &line: QString::fromUtf8(readFile("planning/gui/fixtures/authoring/v08-periodic.cmd")).split('\n'))
        if(!line.trimmed().isEmpty() && !line.trimmed().startsWith("//")) commands<<line;
    check(commands.size()==24,"the shared periodic command script is readable (24 commands)");
    auto run=[&](Engine &engine,bool viaShell,const QStringList &lines) {
        int sent=0;
        for(const auto &command: lines) {
            const bool ok=viaShell?shell.dispatch(command,"V08-03 periodic"):engine.submit(command);
            if(!ok) break;
            ++sent;
            QTest::qWait(1);
            if(!wait([&] { return (engine.ready && !engine.busy()) || engine.failed || engine.finished; })) break;
        }
        return sent;
    };
    auto values=[&](const QByteArray &bytes) {
        QMap<QString,QString> result;
        const QRegularExpression line("V08P (\\S+) (\\S+) (\\S+)");
        auto it=line.globalMatch(QString::fromUtf8(bytes));
        while(it.hasNext()) { const auto m=it.next(); result.insert(m.captured(1)+" "+m.captured(2),m.captured(3)); }
        return result;
    };
    QFile table(QDir(directory).filePath("periodic.txt"));
    table.open(QIODevice::WriteOnly|QIODevice::Text);
    QTextStream rows(&table);
    rows<<"model stage value\tgenerated\thandwritten\tequal\n";
    auto published=[](const Engine &engine) {
        const auto v=engine.stateValues;
        const auto caps=v.value("capabilities").toObject();
        return QJsonObject{{"representation",v.value("representation")},{"model_type",v.value("model_type")},
                           {"space_dimension",v.value("space_dimension")},{"counts",v.value("counts")},
                           {"torus",caps.value("torus")},{"symmetry_group",caps.value("symmetry_group")},
                           {"torus_duplication",caps.value("torus_duplication")}};
    };
    // Two engines, one script: `first` is the active simulation (driven
    // through the shell) or a probe; the second is always a probe.
    auto compare=[&](const QString &name,Engine &first,bool firstViaShell,const QString &secondPath,
                     const QString &extra,int expectedValues,const QString &setup=QString()) {
        Engine probe(nullptr);
        probe.options={"-p1"};
        probe.launch(engineExecutable,secondPath,root.absolutePath());
        check(wait([&] { return (probe.ready && probe.haveState) || probe.failed || probe.finished; }) &&
              probe.ready && !probe.failed,name+": a separate real engine loads "+QFileInfo(secondPath).fileName());
        const auto a=published(first),b=published(probe);
        log<<name<<"_published "<<QJsonDocument(a).toJson(QJsonDocument::Compact)<<'\n';
        check(a==b && a.value("torus").toBool() && a.value("symmetry_group").toBool(),
              name+": both engines publish the torus and symmetry capabilities, representation, model type, "
              "dimension and identical counts");
        if(!setup.isEmpty()) {
            check(run(first,firstViaShell,{setup})==1 && run(probe,false,{setup})==1,
                  name+": both engines apply the same initial target setting");
        }
        const auto lines=commands+QStringList{extra};
        const auto firstStart=first.stdoutBytes.size(),probeStart=probe.stdoutBytes.size();
        const int firstSent=run(first,firstViaShell,lines),probeSent=run(probe,false,lines);
        check(firstSent==lines.size() && probeSent==lines.size(),
              QString("%1: all %2 script commands run in both engines").arg(name).arg(lines.size()));
        wait([&] { return values(first.stdoutBytes.mid(firstStart)).size()>=expectedValues &&
                          values(probe.stdoutBytes.mid(probeStart)).size()>=expectedValues; },15000);
        const auto g=values(first.stdoutBytes.mid(firstStart)),h=values(probe.stdoutBytes.mid(probeStart));
        int identical=0;
        for(auto it=h.cbegin();it!=h.cend();++it) {
            rows<<name<<' '<<it.key()<<'\t'<<g.value(it.key())<<'\t'<<it.value()<<'\t'
                <<(g.value(it.key())==it.value()?"yes":"NO")<<'\n';
            identical+=g.value(it.key())==it.value();
        }
        rows.flush();
        log<<name<<"_values "<<h.size()<<" identical "<<identical<<'\n'
           <<name<<"_energy_load "<<g.value("load energy")<<" energy_final "<<g.value("r1g10 energy")
           <<" volume_final "<<g.value("r1g10 volume")<<'\n';
        check(h.size()==expectedValues && g.size()==expectedValues && identical==expectedValues,
              QString("%1: all %2 energies, counts, periods and volumes print identically (%.17g)")
                  .arg(name).arg(expectedValues));
        probe.stop();
        wait([&] { return probe.finished; },10000);
        return g;
    };

    const auto generation=active.stateGeneration;
    if(ws && editorDoc>=0) {
        ws->validateNow(editorDoc);
        wait([&] { return !ws->previewRunning(editorDoc); },60000);
    }
    check(ws && editorDoc>=0 && ws->previewOutcome(editorDoc).ran && ws->previewOutcome(editorDoc).accepted &&
          active.stateGeneration==generation,
          "tube: Validate accepts the Editor's periodic model in the preview engine; active simulation unchanged");
    check(IdePort::apply(shell,editorPath,60000,&why) && active.stateGeneration>generation && active.ready &&
          active.haveState,"tube: Apply loads the Editor's periodic model into the active simulation "+why);
    const auto tube=compare("tube",active,true,handPath,"printf \"V08P r1g10 area %.17g\\n\", total_area",22);
    check(tube.value("load period33")=="1.2" && tube.value("load period11")=="1" && tube.value("load period12")=="0" &&
          tube.value("load energy").toDouble()>1.9199 &&
          std::fabs(tube.value("r1g10 volume").toDouble()-0.192)<1e-8 &&
          tube.value("r1g10 energy").toDouble()<tube.value("load energy").toDouble()-0.1 &&
          tube.value("r1g10 vertices")=="32",
          "the engine reads periods (1,0,0), (0,1,0), (0,0,1.2); the tube starts at area 1.92, keeps volume 0.192 "
          "within 1e-8 and rounds toward the circular tube after r; g 10");

    // ---- 6. fe/twointor.fe: import, re-emit and run -----------------------------------
    const QString twoPath=root.filePath("fe/twointor.fe");
    const auto two=SourceDocument::importRoot(readFile("fe/twointor.fe"),twoPath);
    const auto &td=two.document();
    for(const auto &d: two.diagnostics()) log<<"twointor_diagnostic "<<d.message<<'\n';
    for(const auto &o: two.opaqueRegions()) log<<"twointor_opaque "<<o.coverageId<<": "<<o.label<<'\n';
    int twoWrapped=0;
    for(const auto &edge: td.edges) twoWrapped+=!edge.wrap.isEmpty();
    check(two.currentTextValid() && td.settings.periodic=="torus_filled" && td.settings.periods.size()==3 &&
          td.settings.periods[0][0]=="1.000000" && td.vertices.size()==12 && td.edges.size()==24 && twoWrapped==9 &&
          td.facets.size()==14 && td.bodies.size()==2 && td.bodies[0].targetVolume==QString("0.500") &&
          td.bodies[1].boundary.size()==14 && two.opaqueRegions().isEmpty() && two.readSection(),
          "fe/twointor.fe imports as torus_filled with its 3 x 3 periods, 12 vertices, 24 edges (9 crossing), 14 facets "
          "and 2 bodies of volume 0.500; its read section is a program record, not source-only (21e)");
    check(linkText(two,td.authorId,"periodic")=="TORUS_FILLED" && linkText(two,td.edges.value(13).authorId,"wrap:0")=="-" &&
          linkText(two,td.edges.value(13).authorId,"wrap:1")=="+",
          "TORUS_FILLED and edge 14's - + * symbols map to their exact bytes");
    const auto reemitted=td.emitCanonical().source;
    const auto again=SourceDocument::importRoot(reemitted,"twointor-reemitted.fe");
    check(again.currentTextValid() && periodicSignature(again.document())==periodicSignature(td),
          "the re-emitted twointor imports to the same periods, wraps, facets and bodies");
    check(save("twointor-reemitted.fe",reemitted),"re-emitted twointor saved as evidence");
    Engine original(nullptr);
    original.options={"-p1"};
    original.launch(engineExecutable,twoPath,root.absolutePath());
    check(wait([&] { return (original.ready && original.haveState) || original.failed || original.finished; }) &&
          original.ready && !original.failed,"twointor: a real engine loads the original fe/twointor.fe");
    const auto twoValues=compare("twointor",original,false,QDir(directory).absoluteFilePath("twointor-reemitted.fe"),
                                 "printf \"V08P r1g10 volume2 %.17g\\n\", body[2].volume",22);
    original.stop();
    wait([&] { return original.finished; },10000);
    // The engine adds a centre vertex to each of the 14 polygonal facets on
    // load (12 + 14 = 26 vertices, 72 triangles).
    check(twoValues.value("load vertices")=="26" && twoValues.value("load facets")=="72" &&
          twoValues.value("load period11")=="1" &&
          std::fabs(twoValues.value("r1g10 volume").toDouble()-0.5)<1e-8 &&
          std::fabs(twoValues.value("r1g10 volume2").toDouble()-0.5)<1e-8,
          "twointor loads as 26 vertices and 72 triangles (each polygon gets a centre) and keeps both bodies at "
          "volume 0.5 within 1e-8");

    // The numeric torus wrap is the same packed group element as * * +
    // (POSWRAP << (2*TWRAPBITS), with TWRAPBITS=6 in src/extern.h).
    QByteArray numericTwo=readFile("fe/twointor.fe");
    check(numericTwo.replace("7     1  8 * * +","7     1  8 wrap 4096")!=readFile("fe/twointor.fe") &&
          save("twointor-numeric-wrap.fe",numericTwo),"edge 7's z wrap has a numeric form");
    const auto numericImport=SourceDocument::importRoot(numericTwo,"twointor-numeric-wrap.fe");
    check(numericImport.currentTextValid() && numericImport.opaqueRegions().isEmpty() &&
          numericImport.document().edges.value(6).wrapCode=="4096",
          "the numeric torus wrap imports as an editable edge wrap code");
    Engine numericEngine(nullptr);
    numericEngine.options={"-p1"};
    numericEngine.launch(engineExecutable,QDir(directory).absoluteFilePath("twointor-numeric-wrap.fe"),
                         root.absolutePath());
    wait([&] { return (numericEngine.ready && numericEngine.haveState) ||
                  numericEngine.failed || numericEngine.finished; });
    log<<"numeric_published "<<QJsonDocument(published(numericEngine)).toJson(QJsonDocument::Compact)<<'\n';
    check(wait([&] { return (numericEngine.ready && numericEngine.haveState) ||
                       numericEngine.failed || numericEngine.finished; }) &&
          numericEngine.ready && !numericEngine.failed &&
          numericEngine.stateValues.value("counts").toObject().value("edges").toString()=="96" &&
          numericEngine.stateValues.value("counts").toObject().value("facets").toString()=="72",
          "numeric and symbol wraps load with identical real-engine counts");
    const auto numericStart=numericEngine.stdoutBytes.size();
    check(numericEngine.submit("printf \"V21T energy %.17g\\n\", total_energy") &&
          wait([&] { return numericEngine.stdoutBytes.mid(numericStart).contains("V21T energy "); }) &&
          QString::fromUtf8(numericEngine.stdoutBytes.mid(numericStart)).contains(
              "V21T energy "+twoValues.value("load energy")),
          "numeric and symbol wraps have identical real-engine load energy");
    numericEngine.stop(); wait([&] { return numericEngine.finished; },10000);
    QByteArray axialEdge=readFile("gui/tests/data/axial-edge.fe");
    axialEdge.replace("1 0 0 0 fixed","1 0 0 0 axial_point fixed");
    const auto axialImport=SourceDocument::importRoot(axialEdge,"axial-edge.fe");
    check(axialImport.currentTextValid() && axialImport.opaqueRegions().isEmpty() &&
          axialImport.document().vertices.value(0).properties.axialPoint &&
          save("axial-edge.fe",axialEdge),
          "axial_point is an editable vertex property with no source-only region");
    Engine axialEngine(nullptr);
    axialEngine.options={"-p1"};
    axialEngine.launch(engineExecutable,QDir(directory).absoluteFilePath("axial-edge.fe"),
                       root.absolutePath());
    check(wait([&] { return (axialEngine.ready && axialEngine.haveState) ||
                       axialEngine.failed || axialEngine.finished; }) &&
          axialEngine.ready && !axialEngine.failed &&
          axialEngine.stateValues.value("model_present").toBool(),
          "a vertex axial_point loads in the real engine");
    axialEngine.stop(); wait([&] { return axialEngine.finished; },10000);

    // 21t: the six homogeneous generator matrices in the Weaire-Phelan
    // sample were V14's remaining symmetry source-only region.
    const QString phelancPath=root.filePath("fe/phelanc.fe");
    const auto phelanc=SourceDocument::importRoot(readFile("fe/phelanc.fe"),phelancPath);
    const auto &pd=phelanc.document();
    check(phelanc.currentTextValid() && phelanc.opaqueRegions().isEmpty() &&
          pd.settings.viewTransformKind=="view_transform_generators" &&
          pd.settings.viewTransforms.size()==6 && pd.settings.viewTransforms[0].size()==4 &&
          pd.settings.viewTransforms[0][0][3]=="2",
          "phelanc imports all six generator matrices as typed values without source-only regions");
    QByteArray phelancText=pd.emitCanonical().source;
    // The read program is a separate coverage row. Keep its exact bytes here:
    // it sets all body targets to 1 before evolution.
    const auto originalPhelanc=readFile("fe/phelanc.fe");
    if(phelanc.readSection())
        phelancText+=originalPhelanc.mid(phelanc.readSection()->source.byteBegin+4);
    const auto phelancAgain=SourceDocument::importRoot(phelancText,"phelanc-reemitted.fe");
    check(phelancAgain.currentTextValid() &&
          phelancAgain.document().settings.viewTransforms==pd.settings.viewTransforms &&
          phelancAgain.document().settings.viewTransformKind==pd.settings.viewTransformKind,
          "the emitted generators re-import with the same kind and 96 values");
    check(save("phelanc-reemitted.fe",phelancText),"re-emitted phelanc saved as evidence");
    Engine phelancOriginal(nullptr);
    phelancOriginal.options={"-p1"};
    phelancOriginal.launch(engineExecutable,phelancPath,root.absolutePath());
    check(wait([&] { return (phelancOriginal.ready && phelancOriginal.haveState) ||
                       phelancOriginal.failed || phelancOriginal.finished; }) &&
          phelancOriginal.ready && !phelancOriginal.failed,
          "phelanc original loads in a real engine");
    compare("phelanc",phelancOriginal,false,QDir(directory).absoluteFilePath("phelanc-reemitted.fe"),
            "printf \"V08P r1g10 volume2 %.17g\\n\", body[2].volume",22);
    phelancOriginal.stop();
    wait([&] { return phelancOriginal.finished; },10000);

    // ---- 7. symmetry groups ------------------------------------------------------------
    {
        // rotate without rotation_order: the engine default is stated.
        const QByteArray bare="symmetry_group \"rotate\"\n\nvertices\n1  1  0  0\n2  0  1  0\n\nedges\n1  1  2  wrap 1\n";
        bool defaultWarned=false;
        for(const auto &d: SourceDocument::importRoot(bare,"rotate.fe").document().validate())
            defaultWarned|=d.message.contains("rotation_order = 4 (engine default)");
        // Typed in the Editor: the group, rotation_order = 6 and an edge with its wrap code.
        const QString groupPath=QDir(directory).absoluteFilePath("rotate.fe");
        { QFile f(groupPath); f.open(QIODevice::WriteOnly|QIODevice::Truncate); }
        const int groupDoc=IdePort::open(shell,groupPath,&why);
        Ide::FeEditor *groupEditor=groupDoc>=0?ws->editorAt(groupDoc):nullptr;
        const QString groupText="symmetry_group \"rotate\"\nparameter rotation_order = 6\n\nvertices\n1  1  0  0\n"
                                "2  0  1  0\n\nedges\n1  1  2  wrap 1\n";
        const bool typedGroup=groupEditor && groupEditor->applyTextEdits({Ide::TextEdit{0,0,groupText}}) &&
                              ws->save(groupDoc,&why);
        const auto groupBytes=IdePort::bytes(shell,groupDoc);
        const auto imported=SourceDocument::importRoot(groupBytes,groupPath);
        check(typedGroup && defaultWarned && imported.currentTextValid() &&
              imported.document().settings.symmetryGroup=="rotate" &&
              imported.document().edges.value(0).wrapCode=="1" &&
              linkText(imported,imported.document().authorId,"symmetry_group")=="rotate",
              "symmetry_group \"rotate\" with rotation_order = 6 and an edge with wrap 1 typed in the Editor import "
              "with the group name and wrap code linked; without the parameter the engine default 4 is stated");
        ws->validateNow(groupDoc);
        wait([&] { return !ws->previewRunning(groupDoc); },60000);
        check(ws->previewOutcome(groupDoc).ran && ws->previewOutcome(groupDoc).accepted,
              "the preview engine accepts the rotate model typed in the Editor");
        if(groupEditor) groupEditor->setModified(false);
    }
    {
        EditorDocument group;
        group.newEmpty("soapfilm",3);
        auto s=group.model().settings; s.symmetryGroup="rotate";
        group.setModelSettings(s,nullptr);
        s.symmetryGroup="flip_rotate";
        why.clear();
        bool odd=false;
        group.setParameter("rotation_order","5");
        const int cursor=group.historyCursor();
        for(const auto &d: group.model().validate()) odd|=d.code=="odd_rotation_order";
        const bool flipRefused=!group.setModelSettings(s,&why) && why.contains("1618");
        log<<"refusal flip_rotate odd: "<<why<<'\n';
        auto q=group.model().settings; q.symmetryGroup="quarter_turn";
        why.clear();
        const bool quarterRefused=!group.setModelSettings(q,&why) && why.contains("quarter_turn_period");
        log<<"refusal quarter_turn: "<<why<<'\n';
        check(!odd && flipRefused && quarterRefused && group.historyCursor()==cursor,
              "flip_rotate with rotation_order 5 (engine error 1618) and quarter_turn without quarter_turn_period are "
              "refused");
    }
    const auto sym=SourceDocument::importRoot(readFile("fe/symtest.fe"),root.filePath("fe/symtest.fe"));
    const auto &sd=sym.document();
    int coded=0;
    for(const auto &edge: sd.edges) coded+=!edge.wrapCode.isEmpty();
    for(const auto &d: sym.diagnostics()) log<<"symtest_diagnostic "<<d.message<<'\n';
    check(sym.currentTextValid() && sd.settings.symmetryGroup=="torus" && !sd.torus() && sd.edges.size()==24 &&
          coded==9 && sd.edges.value(5).wrapCode=="YWRAPNEG" && sd.bodies.size()==2,
          "fe/symtest.fe imports as symmetry_group \"torus\" with 9 wrap codes (YWRAPNEG ...) and 2 bodies; its "
          "#define lines stay opaque");
    const auto grain=SourceDocument::importRoot(readFile("fe/100grain.fe"),root.filePath("fe/100grain.fe"));
    const auto &gd=grain.document();
    int grainWrapped=0;
    for(const auto &edge: gd.edges) grainWrapped+=!edge.wrap.isEmpty();
    for(const auto &d: grain.diagnostics()) log<<"100grain_diagnostic "<<d.message<<'\n';
    log<<"100grain wrapped edges "<<grainWrapped<<'\n';
    check(grain.currentTextValid() && gd.settings.representation=="string" && gd.settings.spaceDimension==2 &&
          gd.settings.periodic=="torus" && gd.settings.periods.size()==2 && gd.bodies.size()==100 && grainWrapped>0,
          "fe/100grain.fe imports as a string torus in R^2 with 2 x 2 periods, wrapped edges and 100 bodies");

    // ---- 8. evidence -------------------------------------------------------------------
    QFile map(QDir(directory).filePath("sourcemap.txt"));
    if(map.open(QIODevice::WriteOnly|QIODevice::Text)) {
        QTextStream out(&map);
        out<<"# periodic tube settings and wrap fields\n";
        for(const auto &span: filmEmission.fields)
            if(span.authorId==film.authorId || span.role.startsWith("wrap"))
                out<<"line "<<span.line<<" bytes "<<span.byteBegin<<"-"<<span.byteEnd<<" "<<span.role<<" = "
                   <<QString::fromUtf8(filmEmission.source.mid(span.byteBegin,span.byteEnd-span.byteBegin))<<'\n';
        out<<"\n# handwritten tube import signature\n"<<periodicSignature(hd).join('\n')<<'\n';
        out<<"\n# fe/twointor.fe import signature\n"<<periodicSignature(td).join('\n')<<'\n';
    }
    if(ed) ed->setModified(false);
    if(ws && editorDoc>=0) ws->setCurrent(editorDoc);
    QTest::qWait(150);
    check(ws && ws->grab().save(QDir(directory).filePath("v08-03-editor.png")),"Editor screenshot saved as evidence");
    IdePort::leave(shell);
    log<<"checks "<<count<<'\n'<<"RESULT "<<(passed?"PASS":"FAIL")<<'\n';
    return passed?0:1;
}
