// V08-04 acceptance gate: higher-dimensional coordinates and simplex
// incidence.
//
// fe/simplex3.fe is imported, re-emitted and run beside the original in two
// real engines.  A 3-dimensional simplex surface in R^4 - a bipyramid over a
// regular tetrahedron with eight tetrahedral facets enclosing one body - is
// typed in the Editor (D-238 Task 34, ide-port-simplex; the Author and Model
// settings docks are removed): its facet vertex lists and body typed back
// into the handwritten fixture.  It is validated in the preview engine and
// applied to the active simulation; the handwritten datafile runs in a
// separate real engine, and both run the same command script.  Every printed
// value is compared as the engine's own %.17g text.  A soap film in R^4 keeps
// four coordinates, and the declarations the engine accepts silently or
// rejects (wrong vertex count, repeated vertex, wrong coordinate count,
// surface dimension, simplex order, periodic simplex) are refused by the
// authoring validator.
#include "authoring/editordocument.h"
#include "authoring/expression.h"
#include "authoring/sourceimport.h"
#include "authoring/validation.h"
#include "engine.h"
#include "verify_ideport.h"
#include "ide/editorworkspace.h"
#include "ide/feeditor.h"
#include "shell.h"
#include "viewport.h"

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

// What a source states about a simplex model: settings, vertices, each
// facet's ordered vertex labels and each body's oriented facets.
QStringList simplexSignature(const ModelDocument &model)
{
    QStringList lines;
    const int n=model.settings.spaceDimension;
    const auto &s=model.settings;
    lines<<QString("settings %1 %2 dim=%3 surface=%4").arg(s.representation,s.order).arg(n).arg(s.surfaceDimension);
    for(const auto &p: model.parameters) lines<<"parameter "+p.name.toLower()+" = "+canonical(p.value,n);
    QHash<AuthorId,QString> facetLabel;
    for(const auto &v: model.vertices) {
        QStringList values;
        for(const auto &x: v.coordinates) values<<canonical(x,n);
        lines<<"vertex "+v.sourceLabel+" "+values.join(" ")+(v.properties.fixed?" fixed":"");
    }
    lines<<QString("edges %1").arg(model.edges.size());
    for(const auto &f: model.facets) {
        facetLabel.insert(f.authorId,f.sourceLabel);
        lines<<"facet "+f.sourceLabel+" "+model.simplexVertexText(f);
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

} // namespace

int verifyIdePortSimplex(Shell &shell,Engine &active,const QString &engineExecutable,const QString &directory)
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
    // 21b: New empty over an unsaved Author document asks first (V13); the
    // route consents explicitly instead of leaving a modal dialog open.
    shell.confirmDiscard=[&](const QString &what) { log<<"consent asked: "<<what<<'\n'; return true; };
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
    check(readFile("planning/gui/validation/V08-03-native/checks.txt").contains("RESULT PASS"),
          "prerequisite V08-03 evidence records RESULT PASS");
    check(wait([&] { return active.ready && active.haveState; }),"active simulation reaches a ready boundary");
    const auto activePid=active.childProcessId();
    const auto activeGeneration=active.stateGeneration,activeRevision=active.stateRevision;

    // D-238 Task 34: the Author and Model settings docks are removed. The
    // bipyramid their widgets built is the handwritten fixture; its eight
    // facet vertex lists and its body are typed back in the Editor as one edit.
    shell.autosaveEnabled=false;
    shell.confirmDiscard=[](const QString &) { return true; };
    auto *ws=IdePort::enter(shell);
    check(ws!=nullptr,"the Editor workspace is shown");

    // ---- 1. fe/simplex3.fe: import, re-emit ------------------------------------
    const QString simplexPath=root.filePath("fe/simplex3.fe");
    const auto s3=SourceDocument::importRoot(readFile("fe/simplex3.fe"),simplexPath);
    const auto &sd=s3.document();
    for(const auto &d: s3.diagnostics()) log<<"simplex3_diagnostic "<<d.message<<'\n';
    for(const auto &o: s3.opaqueRegions()) log<<"simplex3_opaque "<<o.coverageId<<": "<<o.label<<'\n';
    bool fourEach=sd.facets.size()==5;
    for(const auto &facet: sd.facets) fourEach&=facet.vertices.size()==4 && facet.boundary.isEmpty();
    check(s3.currentTextValid() && sd.simplex() && sd.settings.spaceDimension==4 && sd.settings.surfaceDimension==3 &&
          sd.vertices.size()==5 && sd.edges.isEmpty() && fourEach && sd.bodies.size()==1 &&
          sd.bodies[0].boundary.size()==5 && sd.bodies[0].targetVolume==QString(".04") && s3.opaqueRegions().isEmpty() && s3.readSection(),
          "fe/simplex3.fe imports as a simplex model in R^4 with surface_dimension 3: 5 vertices, no edges, 5 facets of "
          "4 vertices and a body of volume .04 whose ridges all cancel; its read section is a program record, not source-only (21e)");
    check(linkText(s3,sd.authorId,"representation")=="SIMPLEX_REPRESENTATION" &&
          linkText(s3,sd.authorId,"surface_dimension")=="3" &&
          linkText(s3,sd.facets.value(1).authorId,"vertex:0")=="3" &&
          linkText(s3,sd.facets.value(1).authorId,"vertex:3")=="1",
          "SIMPLEX_REPRESENTATION, surface_dimension 3 and facet 2's ordered vertices map to their exact bytes");
    const auto s3Content=sd.bodyContent(sd.bodies[0]);
    check(sd.simplexOrientationText(sd.facets[0])=="+ even permutation of (2 3 4 5)" &&
          sd.simplexOrientationText(sd.facets[1])=="- odd permutation of (1 3 4 5)" &&
          s3Content && std::fabs(*s3Content-1.0/24)<1e-15,
          "each facet's orientation is stated as the permutation sign of its vertex list (facet 1 even, facet 2 odd); "
          "the advisory body content is the simplex's 1/24");
    const auto s3Emission=sd.emitCanonical();
    const auto s3Again=SourceDocument::importRoot(s3Emission.source,"simplex3-reemitted.fe");
    check(s3Again.currentTextValid() && simplexSignature(s3Again.document())==simplexSignature(sd) &&
          QString::fromUtf8(s3Emission.source).contains("\nspace_dimension 4\nsimplex_representation\nsurface_dimension 3\n"
                                                         "linear\n") &&
          !QString::fromUtf8(s3Emission.source).contains("\nedges\n"),
          "the re-emitted simplex3 lists space_dimension, simplex_representation and surface_dimension, has no edges "
          "section and imports to the same vertices, facet vertex lists and body");
    check(save("simplex3-reemitted.fe",s3Emission.source),"re-emitted simplex3 saved as evidence");

    // ---- 2. the bipyramid, typed in the Editor ---------------------------------------
    const QString handPath=root.filePath("planning/gui/fixtures/authoring/v08-simplex-handwritten.fe");
    const auto handBytes=readFile("planning/gui/fixtures/authoring/v08-simplex-handwritten.fe");
    const QString handText=QString::fromUtf8(handBytes).replace("\r\n","\n");
    const QString editorPath=QDir(directory).absoluteFilePath("v08-simplex-generated.fe");
    QString why;
    const QString typed=IdePort::typeBack(shell,handText,
        "(?m)^[1-8]   [1-6] [1-6] [1-6] [1-6]\\n|(?m)^1   1 2 3 4 5 6 7 8   volume 5/3\\n",editorPath,&why);
    const int editorDoc=ws?ws->indexOfPath(editorPath):-1;
    Ide::FeEditor *ed=editorDoc>=0?ws->editorAt(editorDoc):nullptr;
    check(!typed.isEmpty() && typed==handText,
          "the eight facet vertex lists and the body typed back in the Editor give the handwritten bipyramid's text "
          "exactly "+why);
    const auto editorBytes=IdePort::bytes(shell,editorDoc);
    {
        bool one=false;
        if(ed) { ed->undo(); one=!IdePort::bytes(shell,editorDoc).contains("8   2 1 3 6"); ed->redo(); }
        check(one && IdePort::bytes(shell,editorDoc)==editorBytes,
              "the typed facets and body are one Editor edit: one Undo removes them and Redo restores them");
    }
    // The authoring report of the Editor's text, and the library's refusals on it.
    EditorDocument document;
    check(document.openSource(editorBytes,editorPath,&why),"the Editor's text opens in an authoring document "+why);
    const auto &film=document.model();
    check(film.simplex() && film.settings.spaceDimension==4 && film.settings.surfaceDimension==3 &&
          film.vertices.size()==6 && film.vertices[4].coordinates==QVector<QString>({"0","0","0","1.5"}) &&
          film.facets.size()==8 && film.simplexVertexText(film.facets[0])=="3 2 4 5" &&
          film.simplexOrientationText(film.facets[0])=="- odd permutation of (2 3 4 5)",
          "the Editor's text is a simplex model in R^4 with surface_dimension 3, six vertices (vertex 5 at x4 = 1.5) "
          "and eight facets; facet 1 is 3 2 4 5, an odd permutation of (2 3 4 5)");
    {
        const auto report=document.report();
        bool allPositive=report.facets.size()==8;
        for(const auto &facet: report.facets) allPositive&=facet.content && *facet.content>0 && facet.valid;
        const auto bodyReport=report.bodies.value(0);
        check(report.valid && allPositive && film.bodies.size()==1 && bodyReport.content &&
              std::fabs(*bodyReport.content-5.0/3)<1e-12,
              "every facet has positive oriented content (outward), every ridge of the body cancels and its advisory "
              "oriented content is 5/3; the model validates with no errors");
    }
    {
        const int cursor=document.historyCursor();
        const auto source=document.source();
        QStringList reasons;
        for(const auto &list: {QString("2 3 4"),QString("2 3 4 4"),QString("2 3 4 9")}) {
            QString reason;
            const auto vertices=document.verticesByLabel(list,&reason);
            if(vertices) document.makeSimplexFacet(*vertices,&reason);
            reasons<<reason;
            log<<"refusal facet "<<list<<": "<<reason<<'\n';
        }
        check(reasons[0].contains("exactly 4") && reasons[0].contains("1153/1155") &&
              reasons[1].contains("repeats vertex 4") && reasons[2].contains("There is no vertex 9") &&
              document.historyCursor()==cursor && document.source()==source,
              "a facet of 3 vertices (engine 1153/1155), a repeated vertex and an unknown vertex are refused; the "
              "source and history are unchanged");
    }
    {
        const int cursor=document.historyCursor();
        const auto source=document.source();
        const auto current=document.model().facets[0].authorId;
        const auto list=document.verticesByLabel("2 3 4 5");
        const bool ridge=list && !document.setSimplexFacetVertices(current,*list,&why) && why.contains("ridge");
        log<<"refusal reversed facet in body: "<<why<<'\n';
        check(ridge && document.historyCursor()==cursor && document.source()==source,
              "setting facet 1 back to 2 3 4 5 is refused: the body's ridges would no longer cancel");
    }
    // Settings refusals.
    {
        const int cursor=document.historyCursor();
        const auto source=document.source();
        auto refused=[&](ModelSettings settings,const QString &needle,const QString &name) {
            why.clear();
            const bool no=!document.setModelSettings(settings,&why);
            log<<"refusal "<<name<<": "<<why<<'\n';
            return no && why.contains(needle);
        };
        const auto base=document.model().settings;
        auto a=base; a.surfaceDimension=5;
        auto b=base; b.surfaceDimension=2;
        auto c=base; c.order="quadratic";
        auto d=base; d.periodic="torus";
        auto e=base; e.representation="soapfilm";
        const bool dims=refused(a,"1064","surface 5");
        const bool body=refused(b,"a 2-simplex has exactly 3","surface 2");
        const bool order=refused(c,"simplex model is authored linear","quadratic simplex");
        const bool torus=refused(d,"Periodic and symmetry-group simplex","torus simplex");
        const bool soap=refused(e,"only a simplex model reads","soapfilm with simplex facets");
        check(dims && body && order && torus && soap && document.historyCursor()==cursor && document.source()==source,
              "surface_dimension 5 in R^4 (1064), surface_dimension 2 with tetrahedral facets, a quadratic simplex, a "
              "periodic simplex and a soapfilm with vertex-list facets are refused");
    }

    const auto filmEmission=film.emitCanonical();
    check(spanText(filmEmission,film.authorId,"representation")=="simplex_representation" &&
          spanText(filmEmission,film.authorId,"surface_dimension")=="3" &&
          spanText(filmEmission,film.facets[0].authorId,"vertex:0")=="3" &&
          spanText(filmEmission,film.facets[7].authorId,"vertex:3")=="6" &&
          spanText(filmEmission,film.vertices[4].authorId,"coordinate:3")=="1.5",
          "generated field spans map simplex_representation, surface_dimension, each facet vertex and each "
          "coordinate to its owner");

    // ---- 3. round trips and the handwritten import -----------------------------------
    const auto generated=SourceDocument::importRoot(filmEmission.source,"v08-simplex-canonical.fe");
    check(generated.currentTextValid() && simplexSignature(generated.document())==simplexSignature(film),
          "importing the canonical source reproduces the settings, vertices, facet vertex lists and body");
    const auto hand=SourceDocument::importRoot(handBytes,handPath);
    const auto handDiff=differences(simplexSignature(hand.document()),simplexSignature(film));
    log<<"handwritten_signature_differences "<<handDiff.join(" ;; ")<<'\n';
    for(const auto &d: hand.diagnostics()) log<<"handwritten_diagnostic "<<d.message<<'\n';
    check(hand.currentTextValid() && handDiff.isEmpty() && hand.opaqueRegions().isEmpty() && hand.readSection(),
          "the handwritten bipyramid imports to the same settings, vertices, facets and body; its read section "
          "is a program record, not source-only (21e)");
    const auto &hd=hand.document();
    check(linkText(hand,hd.authorId,"representation")=="SIMPLEX_REPRESENTATION" &&
          linkText(hand,hd.authorId,"surface_dimension")=="3" &&
          linkText(hand,hd.facets.value(0).authorId,"vertex:1")=="2" &&
          linkText(hand,hd.vertices.value(4).authorId,"coordinate:3")=="1.5",
          "handwritten SIMPLEX_REPRESENTATION, SURFACE_DIMENSION, facet vertices and coordinates map to their bytes");
    QList<Diagnostic> roundTripDiagnostics;
    const auto roundTrip=ModelDocument::deserialize(film.serialize(),&roundTripDiagnostics);
    check(roundTrip && roundTrip->emitCanonical().source==filmEmission.source,
          "author JSON keeps the surface dimension and every facet vertex list exactly");
    check(save("v08-simplex-author.json",film.serialize()),"author JSON saved as evidence");

    // ---- 4. engines ----------------------------------------------------------------
    check(active.childProcessId()==activePid && active.stateGeneration==activeGeneration &&
          active.stateRevision==activeRevision,"authoring and simplex edits left the active simulation untouched");
    QStringList commands;
    for(const auto &line: QString::fromUtf8(readFile("planning/gui/fixtures/authoring/v08-simplex.cmd")).split('\n'))
        if(!line.trimmed().isEmpty() && !line.trimmed().startsWith("//")) commands<<line;
    check(commands.size()==15,"the shared simplex command script is readable (15 commands)");
    auto run=[&](Engine &engine,bool viaShell,const QStringList &lines) {
        int sent=0;
        for(const auto &command: lines) {
            const bool ok=viaShell?shell.dispatch(command,"V08-04 simplex"):engine.submit(command);
            if(!ok) break;
            ++sent;
            QTest::qWait(1);
            if(!wait([&] { return (engine.ready && !engine.busy()) || engine.failed || engine.finished; })) break;
        }
        return sent;
    };
    auto values=[&](const QByteArray &bytes) {
        QMap<QString,QString> result;
        const QRegularExpression line("V08S (\\S+) (\\S+) (\\S+)");
        auto it=line.globalMatch(QString::fromUtf8(bytes));
        while(it.hasNext()) { const auto m=it.next(); result.insert(m.captured(1)+" "+m.captured(2),m.captured(3)); }
        return result;
    };
    QFile table(QDir(directory).filePath("simplex.txt"));
    table.open(QIODevice::WriteOnly|QIODevice::Text);
    QTextStream rows(&table);
    rows<<"model stage value\tfirst\tsecond\tequal\n";
    auto published=[](const Engine &engine) {
        const auto v=engine.stateValues;
        return QJsonObject{{"representation",v.value("representation")},{"model_type",v.value("model_type")},
                           {"space_dimension",v.value("space_dimension")},
                           {"surface_dimension",v.value("surface_dimension")},{"counts",v.value("counts")}};
    };
    // Two engines, one script.  Simplex runs use the engine's default thread
    // setting: with -p1 the native engine crashes in a simplex `g` (measured
    // with the CLI on fe/simplex3.fe), which is a src/ finding, not a GUI one.
    auto compare=[&](const QString &name,Engine &first,bool firstViaShell,const QString &secondPath,int expectedValues) {
        Engine probe(nullptr);
        probe.launch(engineExecutable,secondPath,root.absolutePath());
        check(wait([&] { return (probe.ready && probe.haveState) || probe.failed || probe.finished; }) &&
              probe.ready && !probe.failed,name+": a separate real engine loads "+QFileInfo(secondPath).fileName());
        const auto a=published(first),b=published(probe);
        log<<name<<"_published "<<QJsonDocument(a).toJson(QJsonDocument::Compact)<<'\n';
        check(a==b && a.value("representation").toString()=="simplex" && a.value("space_dimension").toString()=="4" &&
              a.value("surface_dimension").toString()=="3",
              name+": both engines publish the simplex representation, space dimension 4, surface dimension 3, "
              "model type and identical counts");
        const auto firstStart=first.stdoutBytes.size(),probeStart=probe.stdoutBytes.size();
        const int firstSent=run(first,firstViaShell,commands),probeSent=run(probe,false,commands);
        check(firstSent==commands.size() && probeSent==commands.size(),
              QString("%1: all %2 script commands run in both engines").arg(name).arg(commands.size()));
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
        if(g.size()<expectedValues || h.size()<expectedValues)
            log<<name<<"_first_tail "<<QString::fromUtf8(first.stdoutBytes.mid(firstStart).right(600))<<'\n'
               <<name<<"_first_stderr "<<QString::fromUtf8(first.stderrBytes.right(600))<<" failed="<<first.failed
               <<" finished="<<first.finished<<" sent="<<firstSent<<'\n'
               <<name<<"_probe_tail "<<QString::fromUtf8(probe.stdoutBytes.mid(probeStart).right(600))<<'\n'
               <<name<<"_probe_stderr "<<QString::fromUtf8(probe.stderrBytes.right(600))<<" failed="<<probe.failed
               <<" finished="<<probe.finished<<" sent="<<probeSent<<'\n';
        log<<name<<"_values "<<h.size()<<" identical "<<identical<<'\n'
           <<name<<"_energy_load "<<g.value("load energy")<<" energy_final "<<g.value("r1g5 energy")
           <<" volume_final "<<g.value("r1g5 volume")<<'\n';
        check(h.size()==expectedValues && g.size()==expectedValues && identical==expectedValues,
              QString("%1: all %2 energies, counts and volumes print identically (%.17g)").arg(name).arg(expectedValues));
        probe.stop();
        wait([&] { return probe.finished; },10000);
        return g;
    };

    Engine original(nullptr);
    original.launch(engineExecutable,simplexPath,root.absolutePath());
    check(wait([&] { return (original.ready && original.haveState) || original.failed || original.finished; }) &&
          original.ready && !original.failed,"simplex3: a real engine loads the original fe/simplex3.fe");
    const auto s3Values=compare("simplex3",original,false,QDir(directory).absoluteFilePath("simplex3-reemitted.fe"),12);
    original.stop();
    wait([&] { return original.finished; },10000);
    check(s3Values.value("load energy")=="0.99999999999999989" && s3Values.value("load volume")=="0.041666666666666664" &&
          std::fabs(s3Values.value("r1g5 volume").toDouble()-0.04)<1e-8 && s3Values.value("r1g5 facets")=="40",
          "simplex3 starts at area 1 and volume 1/24, and after g 5; r; g 5 holds volume .04 within 1e-8 on 40 facets");

    const auto generation=active.stateGeneration;
    if(ws && editorDoc>=0) {
        ws->validateNow(editorDoc);
        wait([&] { return !ws->previewRunning(editorDoc); },60000);
    }
    check(ws && editorDoc>=0 && ws->previewOutcome(editorDoc).ran && ws->previewOutcome(editorDoc).accepted &&
          active.stateGeneration==generation,
          "bipyramid: Validate accepts the Editor's simplex model in the preview engine; active simulation unchanged");
    check(IdePort::apply(shell,editorPath,60000,&why) && active.stateGeneration>generation && active.ready &&
          active.haveState,"bipyramid: Apply loads the Editor's simplex model into the active simulation "+why);
    const auto bip=compare("bipyramid",active,true,handPath,12);
    check(bip.value("load energy")=="12.757019150440028" && bip.value("load volume")=="1.6666666666666665" &&
          bip.value("load vertices")=="6" && bip.value("load facets")=="8" && bip.value("load edges")=="0" &&
          std::fabs(bip.value("r1g5 volume").toDouble()-5.0/3)<1e-6 &&
          bip.value("r1g5 energy").toDouble()<bip.value("load energy").toDouble()-1 && bip.value("r1g5 facets")=="64",
          "the bipyramid loads as 6 vertices and 8 tetrahedra of 3-volume 12.757 enclosing 5/3; after g 5; r; g 5 it "
          "has 64 facets, lower energy and volume within 1e-6 of 5/3");

    // ---- 5. a soap film in R^4 and coordinate-count refusals ----------------------
    {
        EditorDocument soap;
        soap.newEmpty("soapfilm",4);
        soap.addVertex({"0","0","0","2.5"});
        check(!soap.model().simplex() && soap.model().settings.spaceDimension==4 &&
              soap.model().vertices.value(0).coordinates==QVector<QString>({"0","0","0","2.5"}),
              "a soap film in R^4 keeps four exact coordinates per vertex");
        const auto source=QByteArray("space_dimension 4\nvertices\n1  0 0 0\n2  1 0 0 0\n\nread\n");
        const auto imported=SourceDocument::importRoot(source,"short.fe");
        auto model=soap.model();
        model.vertices[0].coordinates.removeLast();
        bool arity=false;
        for(const auto &d: model.validate()) arity|=d.code=="coordinate_arity" && d.message.contains("expected 4");
        check(!imported.currentTextValid() && arity,
              "a vertex with 3 coordinates in R^4 is an import error and a validation error before any engine");
    }

    // ---- 6. evidence ------------------------------------------------------------------
    QFile map(QDir(directory).filePath("sourcemap.txt"));
    if(map.open(QIODevice::WriteOnly|QIODevice::Text)) {
        QTextStream out(&map);
        out<<"# bipyramid settings and facet vertex fields\n";
        for(const auto &span: filmEmission.fields)
            if(span.authorId==film.authorId || span.role.startsWith("vertex:"))
                out<<"line "<<span.line<<" bytes "<<span.byteBegin<<"-"<<span.byteEnd<<" "<<span.role<<" = "
                   <<QString::fromUtf8(filmEmission.source.mid(span.byteBegin,span.byteEnd-span.byteBegin))<<'\n';
        out<<"\n# handwritten bipyramid import signature\n"<<simplexSignature(hd).join('\n')<<'\n';
        out<<"\n# fe/simplex3.fe import signature\n"<<simplexSignature(sd).join('\n')<<'\n';
    }
    if(ed) ed->setModified(false);
    IdePort::leave(shell);
    log<<"checks "<<count<<'\n'<<"RESULT "<<(passed?"PASS":"FAIL")<<'\n';
    return passed?0:1;
}
