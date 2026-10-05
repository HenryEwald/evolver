// V08-02 acceptance gate: representation, element order and integration.
//
// Two representatives are built through the real Author, Model settings,
// Constraints-and-boundaries and Quantities-and-methods widgets: (1) the unit
// cube soap film of fe/cube.fe in the quadratic model, with generated chord
// midpoints and integral_order_2d 6, and (2) a closed string in the plane
// with a face, a body and the V08-01 fixed quantity `enclosed` (global
// edge_area) and integral_order_1d 3.  Each is previewed in a disposable
// engine and applied to the active simulation; an independently handwritten
// datafile runs in a separate real engine.  Both publish their model settings
// and counts and run the same command script, and every printed value is
// compared as the engine's own %.17g text.  fe/quad.fe, fe/slidestr.fe, the
// handwritten quadratic file and a Lagrange header import with their settings,
// and combinations the engine rejects are refused before any engine.
#include "authoring/editordocument.h"
#include "authoring/expression.h"
#include "authoring/sourceimport.h"
#include "authoring/validation.h"
#include "declarations.h"
#include "engine.h"
#include "modelsettings.h"
#include "quantities.h"
#include "shell.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDir>
#include <QDockWidget>
#include <QElapsedTimer>
#include <QFile>
#include <QItemSelectionModel>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QRegularExpression>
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

QString settingsText(const ModelSettings &s)
{
    return QString("%1 %2 lagrange=%3 dim=%4 io=%5 io1=%6 io2=%7").arg(s.representation,s.order)
        .arg(s.lagrangeOrder).arg(s.spaceDimension).arg(s.integralOrder,s.integralOrder1D,s.integralOrder2D);
}

// What a source states: settings, declarations, element values and topology
// by label.  `midpointText` adds each quadratic midpoint's exact coordinate
// text; without it only the midpoint labels are compared (a handwritten file
// writes 0.5 where the generator writes (0 + 1)/2; the engine compares values).
QStringList modelSignature(const ModelDocument &model,bool midpointText)
{
    QStringList lines;
    const int n=model.settings.spaceDimension;
    lines<<"settings "+settingsText(model.settings);
    for(const auto &p: model.parameters) lines<<"parameter "+p.name.toUpper()+" = "+canonical(p.value,n);
    for(const auto &q: model.quantities) {
        QStringList methods;
        for(const auto &use: q.methods)
            methods<<use.instance.method.toLower()+(use.instance.global?" global":"");
        lines<<"quantity "+q.name.toLower()+" "+q.role+" target="+canonical(q.target,n)+" : "+methods.join(";");
    }
    QSet<AuthorId> midpointVertices;
    for(const auto &m: model.quadraticMidpoints()) if(!m.generated) midpointVertices.insert(m.vertex);
    QHash<AuthorId,QString> vertexLabel,edgeLabel,facetLabel;
    for(const auto &v: model.vertices) {
        vertexLabel.insert(v.authorId,v.sourceLabel);
        if(midpointVertices.contains(v.authorId)) continue;   // listed with its edge
        QStringList values;
        for(const auto &x: v.coordinates) values<<canonical(x,n);
        lines<<"vertex "+v.sourceLabel+" "+values.join(" ")+(v.properties.fixed?" fixed":"");
    }
    for(const auto &m: model.quadraticMidpoints()) {
        QStringList values;
        for(const auto &x: m.coordinates) values<<canonical(x,n);
        lines<<"midpoint "+m.label+(midpointText?" "+values.join(" "):QString());
    }
    QHash<AuthorId,QString> midpointOf;
    for(const auto &m: model.quadraticMidpoints()) midpointOf.insert(m.edge,m.label);
    for(const auto &e: model.edges) {
        edgeLabel.insert(e.authorId,e.sourceLabel);
        lines<<"edge "+e.sourceLabel+" "+vertexLabel.value(e.tail)+" "+vertexLabel.value(e.head)+
               (midpointOf.contains(e.authorId)?" mid "+midpointOf.value(e.authorId):QString());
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

} // namespace

int verifyModelSettings(Shell &shell,Engine &active,const QString &engineExecutable,const QString &directory)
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
    // 21b: New empty over an unsaved Author document asks first (V13); the
    // route consents explicitly instead of leaving a modal dialog open.
    shell.confirmDiscard=[&](const QString &what) { log<<"consent asked: "<<what<<'\n'; return true; };
    const QDir root(active.workingDirectory().isEmpty()?QDir::currentPath():active.workingDirectory());

    // ---- 0. prerequisite and the active simulation -------------------------
    QFile v0801(root.filePath("planning/gui/validation/V08-native/checks.txt"));
    check(v0801.open(QIODevice::ReadOnly) && v0801.readAll().contains("RESULT PASS"),
          "prerequisite V08-01 evidence records RESULT PASS");
    check(wait([&] { return active.ready && active.haveState; }),"active simulation reaches a ready boundary");
    const auto activePid=active.childProcessId();
    const auto activeGeneration=active.stateGeneration,activeRevision=active.stateRevision;

    shell.setAuthorMode(true);
    auto *panel=shell.settingsPanel;
    auto *declarations=shell.declarationPanel;
    auto *quantities=shell.quantityPanel;
    check(panel && declarations && quantities && shell.settingsDock && shell.settingsDock->isVisible(),
          "Model settings dock is part of the Author workspace");
    auto *lagrangeHelp=shell.findChild<QPushButton *>("settingsLagrangeManual");
    check(lagrangeHelp && lagrangeHelp->isEnabled() &&
          lagrangeHelp->property("manualUrl").toString().contains("model.htm"),
          "the Lagrange order control links to the local model manual");
    shell.settingsDock->raise();
    QTest::qWait(150);
    auto &document=*shell.authorDocument;
    auto *vertices=shell.authorVertexTable,*edgesTable=shell.authorEdgeTable,*facetsTable=shell.authorFacetTable;
    auto clearAll=[&] {
        for(auto t:{vertices,edgesTable,facetsTable,shell.authorBodyTable}) t->clearSelection();
        QTest::qWait(10);
    };
    auto selectRows=[&](QTableWidget *table,const QVector<int> &rows) {
        clearAll();
        for(int row: rows)
            table->selectionModel()->select(table->model()->index(row,0),
                QItemSelectionModel::Select|QItemSelectionModel::Rows);
        QTest::qWait(10);
    };
    auto setForm=[&](const QString &representation,const QString &order,int lagrange,
                     const QString &io,const QString &io1,const QString &io2) {
        panel->representation->setCurrentIndex(panel->representation->findData(representation));
        panel->order->setCurrentIndex(panel->order->findData(order));
        panel->lagrangeOrder->setValue(lagrange);
        panel->integralOrder->setText(io); panel->integralOrder1D->setText(io1); panel->integralOrder2D->setText(io2);
        click(panel->applySettings);
    };

    // ---- 1. quadratic cube through the author widgets ----------------------------
    auto *templates=shell.findChild<QComboBox *>("authorTemplate");
    templates->setCurrentText("Cube wireframe");
    click(shell.findChild<QPushButton *>("authorUseTemplate"));
    check(document.model().vertices.size()==8 && document.model().edges.size()==12 &&
          document.model().settings.order=="linear","the cube wireframe template starts a linear model (8 vertices, 12 edges)");
    const QVector<QVector<int>> loops={{0,1,2,3},{4,5,6,7},{0,9,4,8},{1,10,5,9},{2,11,6,10},{3,8,7,11}};
    const QStringList expected={"1  -4  -3  -2  -1","2  5  6  7  8","3  1  10  -5  -9","4  2  11  -6  -10",
                                "5  3  12  -7  -11","6  4  9  -8  -12"};
    for(int k=0;k<loops.size();++k) {
        {
            QSignalBlocker blocked(edgesTable);
            edgesTable->clearSelection();
            for(int row: loops[k])
                edgesTable->selectionModel()->select(edgesTable->model()->index(row,0),
                    QItemSelectionModel::Select|QItemSelectionModel::Rows);
        }
        click(shell.findChild<QPushButton *>("authorMakeFacet"));
        if(!QString::fromUtf8(document.source()).contains("\n"+expected[k]+"  //")) {
            selectRows(facetsTable,{k});
            click(shell.findChild<QPushButton *>("authorReverseFacet"));
        }
    }
    bool loopsOk=document.model().facets.size()==6;
    for(const auto &line: expected) loopsOk&=QString::fromUtf8(document.source()).contains("\n"+line+"  //");
    check(loopsOk,"six outward facets built from edge selections (loops as in fe/cube.fe)");
    selectRows(facetsTable,{0,1,2,3,4,5});
    shell.findChild<QLineEdit *>("authorBodyVolume")->setText("1");
    click(shell.findChild<QPushButton *>("authorMakeBody"));
    clearAll();
    check(document.model().bodies.size()==1 && document.model().bodies[0].targetVolume==QString("1") &&
          QString::fromUtf8(document.source()).contains("\n1  1  2  3  4  5  6  volume 1  //"),
          "one body of volume 1 assembled from the six facets");
    check(document.model().settingsDomain().contains("linear: 2 points per edge") &&
          panel->midpointTable->rowCount()==0,"the settings form states the linear model and lists no midpoints");

    setForm("soapfilm","quadratic",1,"","","6");
    const auto &cube=document.model();
    check(cube.settings.order=="quadratic" && cube.settings.integralOrder2D=="6" && cube.settings.lagrangeOrder==0 &&
          panel->status->text().startsWith("Model settings applied"),
          "the form sets the quadratic order and integral_order_2d 6 as one Author entry");
    const auto midpoints=cube.quadraticMidpoints();
    bool generatedMidpoints=midpoints.size()==12;
    for(int i=0;i<midpoints.size();++i)
        generatedMidpoints&=midpoints[i].generated && midpoints[i].label==QString::number(9+i);
    check(generatedMidpoints && panel->midpointTable->rowCount()==12 &&
          panel->midpointTable->item(0,3)->text().contains("generated") &&
          panel->midpointTable->item(0,4)->text()=="(0 + 1)/2, (0 + 0)/2, (0 + 0)/2",
          "twelve generated chord midpoints, labels 9-20 in edge order, listed with their exact position");
    check(panel->domain->text().contains("quadratic: 3 points per edge") &&
          panel->domain->text().contains("12 generated") && panel->domain->text().contains("integral_order_2d 6"),
          "the settings form states the points per edge and facet and which midpoints are generated");
    const auto cubeSource=QString::fromUtf8(document.source());
    check(cubeSource.contains("\nsoapfilm\nquadratic\nintegral_order_2d 6\n") &&
          cubeSource.contains("\n9  (0 + 1)/2  (0 + 0)/2  (0 + 0)/2  // midpoint of edge 1") &&
          cubeSource.contains("\n1  1  2  9  //") && cubeSource.contains("\n12  4  8  20  //"),
          "the emitted header states quadratic and integral_order_2d; each edge lists its midpoint vertex");
    const auto cubeEmission=cube.emitCanonical();
    check(spanText(cubeEmission,cube.authorId,"representation")=="soapfilm" &&
          spanText(cubeEmission,cube.authorId,"order")=="quadratic" &&
          spanText(cubeEmission,cube.authorId,"integral_order_2d")=="6" &&
          spanText(cubeEmission,cube.edges[0].authorId,"midpoint_coordinate:0")=="(0 + 1)/2",
          "generated field spans map each setting and each generated midpoint coordinate to its owner");
    bool mapShown=false;
    for(int i=0;i<panel->sourceMap->count();++i) mapShown|=panel->sourceMap->item(i)->text().contains("integral_order_2d = 6");
    check(mapShown,"the dock lists the generated settings source map");
    const auto cubeReport=document.report();
    check(cubeReport.valid,"the quadratic cube validates with no errors");

    // A curved edge: an author vertex as an explicit midpoint, then back.
    const int cubeHistory=document.historySize();
    shell.findChild<QLineEdit *>("authorCoordinates")->setText("0.5, -0.25, 0");
    click(shell.findChild<QPushButton *>("authorPlaceVertex"));
    const auto curved=document.model().vertices.last().authorId;
    selectRows(edgesTable,{0});
    vertices->selectionModel()->select(vertices->model()->index(8,0),QItemSelectionModel::Select|QItemSelectionModel::Rows);
    QTest::qWait(10);
    click(panel->useVertexAsMidpoint);
    const auto curvedModel=document.model();
    const auto curvedSource=QString::fromUtf8(document.source());
    check(curvedModel.edges[0].midpoint==curved && curvedModel.quadraticMidpoints()[0].label=="9" &&
          !curvedModel.quadraticMidpoints()[0].generated && curvedSource.contains("\n1  1  2  9  //") &&
          curvedSource.contains("\n9  0.5  -0.25  0  //") && curvedSource.contains("\n10  (1 + 1)/2") &&
          panel->midpointTable->item(0,3)->text()=="author vertex",
          "a placed vertex becomes edge 1's explicit (curved) midpoint; the others stay generated");
    selectRows(vertices,{0});
    edgesTable->selectionModel()->select(edgesTable->model()->index(0,0),QItemSelectionModel::Select|QItemSelectionModel::Rows);
    QTest::qWait(10);
    const int beforeEndpoint=document.historySize();
    click(panel->useVertexAsMidpoint);
    check(panel->status->text().startsWith("Refused") && panel->status->text().contains("endpoint") &&
          document.historySize()==beforeEndpoint,"an edge endpoint as a midpoint is refused");
    clearAll();
    click(shell.findChild<QPushButton *>("authorUndo"));
    click(shell.findChild<QPushButton *>("authorUndo"));
    check(document.historySize()==cubeHistory+2 && document.historyCursor()==cubeHistory-1 &&
          QString::fromUtf8(document.source())==cubeSource,
          "Author Undo restores the generated midpoints and the exact source");

    // ---- 2. refusals --------------------------------------------------------------
    QString why;
    const int historyBefore=document.historyCursor();
    const auto sourceBefore=document.source();
    auto refused=[&](ModelSettings settings,const QString &needle,const QString &name) {
        why.clear();
        const bool no=!document.setModelSettings(settings,&why);
        log<<"refusal "<<name<<": "<<why<<'\n';
        return no && why.contains(needle);
    };
    auto base=document.model().settings;
    {
        auto s=base; s.order="linear"; s.lagrangeOrder=3;
        check(refused(s,"lagrange_order 3 is set","linear+lagrange_order"),"lagrange_order without lagrange is refused");
    }
    {
        auto s=base; s.order="lagrange"; s.lagrangeOrder=21;
        check(refused(s,"3505","lagrange 21"),"Lagrange order 21 is refused (engine errors 1799/3505)");
    }
    {
        auto s=base; s.order="lagrange"; s.lagrangeOrder=2;
        check(refused(s,"exactly three edges","lagrange quadrilaterals"),
              "a Lagrange film refuses quadrilateral facets before the engine");
    }
    {
        auto s=base; s.integralOrder1D="0";
        auto t=base; t.integralOrder="two";
        check(refused(s,"integral_order_1d","integral_order_1d 0") && refused(t,"integral_order","integral_order two"),
              "a nonpositive or non-integer integration order is refused");
    }
    {
        auto s=base; s.representation="simplex";
        check(refused(s,"simplex model is authored linear","simplex"),
              "turning the quadratic edge film into a simplex model is refused (simplex order, V08-04)");
    }
    {
        auto s=base; s.order="linear";
        why.clear();
        document.setSelection({});
        const bool toLinear=document.setModelSettings(s,&why);
        const bool midpointRefused=!document.setEdgeMidpoint(document.model().edges[0].authorId,
                                                             document.model().vertices[4].authorId,&why) &&
                                   why.contains("only a quadratic model");
        log<<"midpoint in linear: "<<why<<'\n';
        if(toLinear) document.undo();
        check(toLinear && midpointRefused,"an edge midpoint in a linear model is refused");
    }
    {
        ModelDocument wide=document.model(); wide.settings.spaceDimension=4;
        bool found=false;
        for(const auto &d: wide.validate()) found|=d.code=="quadratic_dimension" && d.message.contains("1807");
        check(found,"a quadratic model in R^4 is refused (engine error 1807, convert_to_quantities)");
    }
    {
        ModelDocument film=document.model();
        film.facets.append({newAuthorId(),"7",{{film.edges[0].authorId,false},{film.edges[1].authorId,false}},{}});
        bool found=false;
        for(const auto &d: film.validate()) found|=d.code=="invalid_incidence" && d.message.contains("three");
        check(found,"a two-edge facet in a soap film is still refused");
    }
    check(document.historyCursor()==historyBefore && document.source()==sourceBefore,
          "every refusal leaves the author source and history unchanged");

    // ---- 3. quadratic imports and round trips ----------------------------------
    const auto &model=document.model();
    const auto generated=SourceDocument::importRoot(document.source(),"v08-quadratic-generated.fe");
    check(generated.currentTextValid() && modelSignature(generated.document(),true)==modelSignature(model,true),
          "importing the generated source reproduces settings, topology and every midpoint as exact text");
    check(generated.document().vertices.size()==20 && !generated.document().edges[0].midpoint.isEmpty(),
          "generated midpoints import as explicit author midpoint vertices (never dropped)");
    QFile cubeHand(root.filePath("planning/gui/fixtures/authoring/v08-quadratic-cube-handwritten.fe"));
    check(cubeHand.open(QIODevice::ReadOnly),"the handwritten quadratic cube is readable");
    const auto handCube=SourceDocument::importRoot(cubeHand.readAll(),cubeHand.fileName());
    const auto cubeDiff=differences(modelSignature(handCube.document(),false),modelSignature(model,false));
    log<<"cube_signature_differences "<<cubeDiff.join(" ;; ")<<'\n';
    for(const auto &d: handCube.diagnostics()) log<<"handwritten_cube_diagnostic "<<d.message<<'\n';
    check(handCube.currentTextValid() && cubeDiff.isEmpty() && handCube.opaqueRegions().isEmpty() && handCube.readSection(),
          "the handwritten quadratic cube imports to the same settings, topology and midpoint labels; "
          "its read section is a program record, not source-only (21e)");
    const auto &hc=handCube.document();
    check(linkText(handCube,hc.edges.value(0).authorId,"midpoint")=="9" &&
          linkText(handCube,hc.authorId,"order")=="quadratic" &&
          linkText(handCube,hc.authorId,"integral_order_2d")=="6",
          "handwritten midpoints and settings map to their exact source bytes");
    QList<Diagnostic> roundTripDiagnostics;
    const auto roundTrip=ModelDocument::deserialize(model.serialize(),&roundTripDiagnostics);
    check(roundTrip && roundTrip->emitCanonical().source==cubeEmission.source,
          "author JSON keeps the order, integration orders and midpoints exactly");

    // ---- 4. preview, apply and the engine's published settings ------------------
    check(active.childProcessId()==activePid && active.stateGeneration==activeGeneration &&
          active.stateRevision==activeRevision,"authoring and settings edits left the active simulation untouched");
    auto save=[&](const QString &name,const QByteArray &bytes) {
        QFile file(QDir(directory).filePath(name));
        return file.open(QIODevice::WriteOnly) && file.write(bytes)==bytes.size();
    };
    check(save("v08-quadratic-generated.fe",document.source()) && save("v08-quadratic-author.json",model.serialize()),
          "generated quadratic source and author JSON saved as evidence");

    QFile script(root.filePath("planning/gui/fixtures/authoring/v08-models.cmd"));
    check(script.open(QIODevice::ReadOnly|QIODevice::Text),"the shared model command script is readable");
    QStringList commands;
    for(const auto &line: QString::fromUtf8(script.readAll()).split('\n'))
        if(!line.trimmed().isEmpty() && !line.trimmed().startsWith("//")) commands<<line;
    auto run=[&](Engine &engine,bool viaShell,const QStringList &lines) {
        int sent=0;
        for(const auto &command: lines) {
            const bool ok=viaShell?shell.dispatch(command,"V08-02 models"):engine.submit(command);
            if(!ok) break;
            ++sent;
            QTest::qWait(1);
            if(!wait([&] { return (engine.ready && !engine.busy()) || engine.failed || engine.finished; })) break;
        }
        return sent;
    };
    auto values=[&](const QByteArray &bytes) {
        QMap<QString,QString> result;
        const QRegularExpression line("V08M (\\S+) (\\S+) (\\S+)");
        auto it=line.globalMatch(QString::fromUtf8(bytes));
        while(it.hasNext()) { const auto m=it.next(); result.insert(m.captured(1)+" "+m.captured(2),m.captured(3)); }
        return result;
    };
    QFile table(QDir(directory).filePath("models.txt"));
    table.open(QIODevice::WriteOnly|QIODevice::Text);
    QTextStream rows(&table);
    rows<<"model stage value\tgenerated\thandwritten\tequal\n";

    // One representative: preview, apply, a separate engine for the
    // handwritten file, the settings both publish and the shared script.
    auto compare=[&](const QString &name,const QString &handPath,const QString &extra,
                     const QString &representation,const QString &modelType,int lagrangeOrder) {
        const auto generation=active.stateGeneration;
        click(shell.findChild<QPushButton *>("authorPreview"));
        check(wait([&] { return shell.authorValidation==nullptr; }) &&
              shell.findChild<QLabel *>("authorStatus")->text().contains("accepted") &&
              active.stateGeneration==generation,
              name+": Preview accepts the generated model in a disposable engine; active simulation unchanged");
        click(shell.findChild<QPushButton *>("authorApply"));
        check(wait([&] { return shell.authorValidation==nullptr && active.stateGeneration>generation &&
                                active.ready && active.haveState; }) && document.appliedMatchesDocument(),
              name+": Apply loads the generated model into the active simulation");
        Engine probe(nullptr);
        probe.options={"-p1"};
        probe.launch(engineExecutable,handPath,root.absolutePath());
        check(wait([&] { return (probe.ready && probe.haveState) || probe.failed || probe.finished; }) &&
              probe.ready && !probe.failed,name+": a separate real engine loads the handwritten datafile");
        auto settings=[](const Engine &engine) {
            const auto v=engine.stateValues;
            return QJsonObject{{"representation",v.value("representation")},{"model_type",v.value("model_type")},
                               {"lagrange_order",v.value("lagrange_order")},{"space_dimension",v.value("space_dimension")},
                               {"counts",v.value("counts")},{"quantities",v.value("quantities")}};
        };
        const auto a=settings(active),b=settings(probe);
        log<<name<<"_published "<<QJsonDocument(a).toJson(QJsonDocument::Compact)<<'\n';
        check(a==b,name+": both engines publish identical representation, model type, Lagrange order, "
              "dimension, counts and quantities");
        check(a.value("representation").toString()==representation && a.value("model_type").toString()==modelType &&
              a.value("lagrange_order").toVariant().toInt()==lagrangeOrder,
              name+": the engine reads "+representation+" "+modelType+" (lagrange_order "+
              QString::number(lagrangeOrder)+")");
        const auto lines=commands+QStringList{extra};
        const auto activeStart=active.stdoutBytes.size(),probeStart=probe.stdoutBytes.size();
        const int generatedSent=run(active,true,lines),handSent=run(probe,false,lines);
        check(generatedSent==lines.size() && handSent==lines.size(),
              QString("%1: all %2 script commands run in both engines").arg(name).arg(lines.size()));
        const int expectedValues=13;
        wait([&] { return values(active.stdoutBytes.mid(activeStart)).size()>=expectedValues &&
                          values(probe.stdoutBytes.mid(probeStart)).size()>=expectedValues; },15000);
        const auto g=values(active.stdoutBytes.mid(activeStart)),h=values(probe.stdoutBytes.mid(probeStart));
        int identical=0;
        for(auto it=h.cbegin();it!=h.cend();++it) {
            rows<<name<<' '<<it.key()<<'\t'<<g.value(it.key())<<'\t'<<it.value()<<'\t'
                <<(g.value(it.key())==it.value()?"yes":"NO")<<'\n';
            identical+=g.value(it.key())==it.value();
        }
        rows.flush();
        log<<name<<"_values "<<h.size()<<" identical "<<identical<<'\n'
           <<name<<"_energy_load "<<g.value("load energy")<<" energy_final "<<g.value("r1g10 energy")
           <<" extra "<<g.value("r1g10 extra")<<'\n';
        check(h.size()==expectedValues && identical==expectedValues,
              QString("%1: all %2 energies, counts, settings and values print identically (%.17g) for generated "
                      "and handwritten source").arg(name).arg(expectedValues));
        probe.stop();
        wait([&] { return probe.finished; },10000);
        return g;
    };
    const auto cubeValues=compare("quadratic_cube",cubeHand.fileName(),
        "printf \"V08M r1g10 extra %.17g\\n\", body[1].volume","soapfilm","quadratic",2);
    check(cubeValues.value("load order")=="2" && cubeValues.value("load integral_2d")=="6" &&
          std::fabs(cubeValues.value("r1g10 extra").toDouble()-1.0)<1e-8 &&
          cubeValues.value("r1g10 energy").toDouble()<cubeValues.value("load energy").toDouble() &&
          cubeValues.value("load vertices")=="50",
          "the quadratic cube loads with 50 points (8 corners, 12 midpoints and 6 face centres with their "
          "midpoints), holds volume 1 within 1e-8 and evolves downward");

    // ---- 5. string loop with a V08-01 quantity -----------------------------------
    shell.settingsDock->raise();
    auto *representation=shell.findChild<QComboBox *>("authorRepresentation");
    representation->setCurrentText("string");
    shell.findChild<QSpinBox *>("authorDimension")->setValue(2);
    click(shell.findChild<QPushButton *>("authorNewEmpty"));
    check(document.model().settings.representation=="string" && document.model().settings.spaceDimension==2 &&
          document.model().vertices.isEmpty(),"New empty starts a string document in R^2");
    for(const auto &xy: QStringList{"0, 0","1, 0","1, 1","0, 1"}) {
        shell.findChild<QLineEdit *>("authorCoordinates")->setText(xy);
        click(shell.findChild<QPushButton *>("authorPlaceVertex"));
    }
    for(const auto &pair: QVector<QPair<int,int>>{{0,1},{1,2},{2,3},{3,0}}) {
        selectRows(vertices,{pair.first,pair.second});
        click(shell.findChild<QPushButton *>("authorConnect"));
    }
    clearAll();
    // Connect joins the two selected rows in table order, so the closing edge
    // comes out 1 -> 4; the Reverse edge tool makes it 4 -> 1, which closes
    // the loop counterclockwise (the edge_area sign).
    const bool closedForward=QString::fromUtf8(document.source()).contains("\n4  1  4  //");
    selectRows(edgesTable,{3});
    click(shell.findChild<QPushButton *>("authorReverseEdge"));
    check(closedForward && QString::fromUtf8(document.source()).contains("\n4  4  1  //") &&
          document.historyActions().contains("Reverse edge 4"),
          "the Reverse edge tool turns the closing edge 1 -> 4 into 4 -> 1 as one Author entry");
    clearAll();
    const auto squareSource=QString::fromUtf8(document.source());
    check(document.model().edges.size()==4 && squareSource.contains("\n4  4  1  //"),
          "four vertices placed and four edges connected counterclockwise");
    selectRows(edgesTable,{0,1,2,3});
    click(shell.findChild<QPushButton *>("authorMakeFacet"));
    if(!QString::fromUtf8(document.source()).contains("\n1  1  2  3  4  //")) {
        selectRows(facetsTable,{0});
        click(shell.findChild<QPushButton *>("authorReverseFacet"));
    }
    selectRows(facetsTable,{0});
    shell.findChild<QLineEdit *>("authorBodyVolume")->setText("");
    click(shell.findChild<QPushButton *>("authorMakeBody"));
    clearAll();
    const auto faceSource=QString::fromUtf8(document.source());
    check(document.model().facets.size()==1 && document.model().bodies.size()==1 &&
          faceSource.contains("\nfaces\n1  1  2  3  4  //") && faceSource.contains("\nbodies\n1  1  //"),
          "a string face bounded by the four edges and a body of that face (no target volume)");
    declarations->parameterName->setText("TARGETAREA"); declarations->parameterValue->setText("1");
    click(declarations->setParameter);
    quantities->methodFilter->setText("edge_area"); QTest::qWait(10);
    for(int i=0;i<quantities->methodList->count();++i)
        if(quantities->methodList->item(i)->data(Qt::UserRole).toString()=="edge_area")
            quantities->methodList->setCurrentRow(i);
    QTest::qWait(10);
    quantities->methodSource->setCurrentIndex(0);
    quantities->instanceGlobal->setChecked(true);
    quantities->quantityName->setText("enclosed"); quantities->quantityRole->setCurrentText("fixed");
    quantities->quantityTarget->setText("TARGETAREA");
    click(quantities->declareQuantity);
    check(document.model().quantities.size()==1 && document.model().quantities[0].role=="fixed" &&
          document.model().quantities[0].methods.value(0).instance.method=="edge_area" &&
          document.model().quantities[0].methods.value(0).instance.global,
          "the V08-01 fixed quantity enclosed = TARGETAREA (global edge_area) is declared on the string");
    setForm("string","linear",1,"","3","");
    const auto &loop=document.model();
    const auto loopSource=QString::fromUtf8(document.source());
    check(loop.settings.integralOrder1D=="3" && loopSource.contains("space_dimension 2\nstring\nlinear\nintegral_order_1d 3\n") &&
          panel->domain->text().contains("String: 1-dimensional edges in R^2"),
          "the form sets integral_order_1d 3; the header states space_dimension 2, string and linear");
    check(document.report().valid,"the string model validates with no errors");
    QFile stringHand(root.filePath("planning/gui/fixtures/authoring/v08-string-handwritten.fe"));
    check(stringHand.open(QIODevice::ReadOnly),"the handwritten string is readable");
    const auto handString=SourceDocument::importRoot(stringHand.readAll(),stringHand.fileName());
    const auto stringDiff=differences(modelSignature(handString.document(),true),modelSignature(loop,true));
    log<<"string_signature_differences "<<stringDiff.join(" ;; ")<<'\n';
    for(const auto &d: handString.diagnostics()) log<<"handwritten_string_diagnostic "<<d.message<<'\n';
    check(handString.currentTextValid() && stringDiff.isEmpty() && handString.opaqueRegions().isEmpty() && handString.readSection(),
          "the handwritten string imports to the same settings, quantity, face, body and topology");
    const auto generatedString=SourceDocument::importRoot(document.source(),"v08-string-generated.fe");
    check(generatedString.currentTextValid() &&
          modelSignature(generatedString.document(),true)==modelSignature(loop,true),
          "importing the generated string source reproduces the same IR");
    check(save("v08-string-generated.fe",document.source()) && save("v08-string-author.json",loop.serialize()),
          "generated string source and author JSON saved as evidence");
    const auto stringValues=compare("string",stringHand.fileName(),
        "printf \"V08M r1g10 extra %.17g\\n\", enclosed.value","string","linear",1);
    check(stringValues.value("load integral_1d")=="3" && stringValues.value("load energy")=="4" &&
          std::fabs(stringValues.value("r1g10 extra").toDouble()-1.0)<1e-8 &&
          stringValues.value("r1g10 energy").toDouble()<4.0 && stringValues.value("r1g10 energy").toDouble()>2*std::sqrt(std::acos(-1.0)),
          "the string starts at length 4, keeps its enclosed area 1 within 1e-8 and shortens toward the "
          "circle length 2 sqrt(pi)");

    // ---- 6. sample and Lagrange imports -------------------------------------------
    QFile quadFile(root.filePath("fe/quad.fe")),slideFile(root.filePath("fe/slidestr.fe"));
    quadFile.open(QIODevice::ReadOnly); slideFile.open(QIODevice::ReadOnly);
    const auto quad=SourceDocument::importRoot(quadFile.readAll(),quadFile.fileName());
    const auto &qd=quad.document();
    check(quad.currentTextValid() && qd.settings.representation=="soapfilm" && qd.settings.order=="linear" &&
          qd.vertices.size()==4 && qd.edges.size()==4 && qd.facets.size()==1 && qd.facets[0].boundary.size()==4 &&
          qd.vertices[0].properties.fixed && quad.opaqueRegions().isEmpty() && quad.readSection(),
          "fe/quad.fe imports as a linear soap film: 4 fixed vertices, 4 fixed edges, one skew quadrilateral");
    const auto slide=SourceDocument::importRoot(slideFile.readAll(),slideFile.fileName());
    const auto &sd=slide.document();
    for(const auto &d: slide.diagnostics()) log<<"slidestr_diagnostic "<<d.message<<'\n';
    for(const auto &o: slide.opaqueRegions()) log<<"slidestr_opaque "<<o.coverageId<<": "<<o.label<<'\n';
    check(slide.currentTextValid() && sd.settings.representation=="string" && sd.settings.spaceDimension==2 &&
          sd.parameters.size()==2 && sd.constraints.size()==2 && sd.vertices.size()==7 && sd.edges.size()==5 &&
          sd.facets.size()==1 && sd.facets[0].boundary.size()==3 && sd.bodies.size()==1 &&
          sd.bodies[0].targetVolume==QString("0.7") && sd.bodies[0].density==QString("1.0"),
          "fe/slidestr.fe imports as a string in R^2: 2 parameters, 2 constraints, 7 vertices, 5 edges, an open "
          "3-edge face and a body of volume 0.7 and density 1.0");
    check(linkText(slide,sd.authorId,"representation")=="STRING" && sd.vertices[0].properties.constraints.size()==1,
          "the STRING keyword maps to the representation setting with its exact bytes");
    const QByteArray lagrangeText="// Lagrange header import\nsoapfilm\nlagrange_order 2\nintegral_order 4\n\n"
        "vertices\n1 0 0 0\n2 1 0 0\n3 0 1 0\n4 0.5 0 0\n5 0.5 0.5 0\n6 0 0.5 0\n\n"
        "edges\n1 1 4 2\n2 2 5 3\n3 3 6 1\n\nfaces\n1 1 2 3 vertices 1 4 2 6 5 3\n\nread\n";
    const auto lagrange=SourceDocument::importRoot(lagrangeText,"lagrange.fe");
    const auto &ld=lagrange.document();
    int lagrangeOpaque=0;
    for(const auto &o: lagrange.opaqueRegions()) lagrangeOpaque+=o.coverageId=="data.model_order";
    check(lagrange.currentTextValid() && ld.settings.order=="lagrange" && ld.settings.lagrangeOrder==2 &&
          ld.settings.integralOrder=="4" && ld.vertices.size()==6 && ld.edges.size()==3 &&
          ld.facets.size()==1 && ld.edges[0].lagrangePoints.size()==1 &&
          ld.facets[0].lagrangePoints.size()==6 && lagrangeOpaque==0 &&
          linkText(lagrange,ld.authorId,"lagrange_order")=="2",
          "a Lagrange header imports typed edge and facet point lists without source-only regions");

    // 21s: build triangular films and a string entirely with Author widgets.
    // The handwritten files use literal interpolation coordinates, while the
    // editor emits exact affine expressions. The engine compares the values.
    auto lagrangeGate=[&](const QString &name,int degree,bool stringModel) {
        auto *representation=shell.findChild<QComboBox *>("authorRepresentation");
        representation->setCurrentText(stringModel?"string":"soapfilm");
        shell.findChild<QSpinBox *>("authorDimension")->setValue(stringModel?2:3);
        click(shell.findChild<QPushButton *>("authorNewEmpty"));
        const QStringList coordinates=stringModel?QStringList{"0, 0","1, 0"}:
            QStringList{"0, 0, 0","1, 0, 0","0, 1, 0"};
        for(const auto &point:coordinates) {
            shell.findChild<QLineEdit *>("authorCoordinates")->setText(point);
            click(shell.findChild<QPushButton *>("authorPlaceVertex"));
        }
        const QVector<QPair<int,int>> pairs=stringModel?QVector<QPair<int,int>>{{0,1}}:
            QVector<QPair<int,int>>{{0,1},{1,2},{0,2}};
        for(const auto &pair:pairs) {
            selectRows(vertices,{pair.first,pair.second});
            click(shell.findChild<QPushButton *>("authorConnect"));
        }
        if(!stringModel) {
            selectRows(edgesTable,{2}); click(shell.findChild<QPushButton *>("authorReverseEdge"));
            selectRows(edgesTable,{0,1,2}); click(shell.findChild<QPushButton *>("authorMakeFacet"));
        }
        clearAll();
        setForm(stringModel?"string":"soapfilm","lagrange",degree,"","","");
        const auto generated=document.source();
        check(document.report().valid && generated.contains("lagrange_order "+QByteArray::number(degree)) &&
              (stringModel || generated.contains("  vertices  ")),
              name+": Author widgets produce a valid Lagrange point-list document");
        const auto imported=SourceDocument::importRoot(generated,name+".fe");
        int opaque=0;
        for(const auto &region:imported.opaqueRegions()) opaque+=region.coverageId=="data.model_order";
        check(imported.currentTextValid() && opaque==0 &&
              imported.document().edges.size()==pairs.size(),
              name+": generated source re-imports with typed point lists and no model-order source region");
        QString hand=stringModel?"space_dimension 2\nstring\n":"soapfilm\n";
        hand+="lagrange_order "+QString::number(degree)+"\n\nvertices\n";
        if(stringModel) {
            hand+="1 0 0\n2 1 0\n";
            for(int i=1;i<degree;++i) hand+=QString::number(i+2)+" "+
                QString::number(double(i)/degree,'g',17)+" 0\n";
        } else {
            hand+="1 0 0 0\n2 1 0 0\n3 0 1 0\n";
            if(degree==2)
                hand+="4 0.5 0 0\n5 0.5 0.5 0\n6 0 0.5 0\n";
            else hand+="4 0.33333333333333331 0 0\n5 0.66666666666666663 0 0\n"
                       "6 0.66666666666666663 0.33333333333333331 0\n"
                       "7 0.33333333333333331 0.66666666666666663 0\n"
                       "8 0 0.66666666666666663 0\n9 0 0.33333333333333331 0\n"
                       "10 0.33333333333333331 0.33333333333333331 0\n";
        }
        hand+="\nedges\n";
        if(stringModel) {
            hand+="1 1";
            for(int i=1;i<degree;++i) hand+=" "+QString::number(i+2);
            hand+=" 2\n";
        } else if(degree==2)
            hand+="1 1 4 2\n2 2 5 3\n3 3 6 1\n\nfaces\n1 1 2 3 vertices 1 4 2 6 5 3\n";
        else
            hand+="1 1 4 5 2\n2 2 6 7 3\n3 3 8 9 1\n\nfaces\n"
                  "1 1 2 3 vertices 1 4 5 2 9 10 6 8 7 3\n";
        hand+="\nread\n";
        const auto generatedPath=QDir(directory).filePath(name+"-generated.fe");
        const auto handPath=QDir(directory).filePath(name+"-handwritten.fe");
        check(save(name+"-generated.fe",generated) && save(name+"-handwritten.fe",hand.toUtf8()),
              name+": generated and handwritten sources saved");
        auto measure=[&](const QString &path) {
            Engine probe(nullptr); probe.options={"-p1"};
            probe.launch(engineExecutable,path,root.absolutePath());
            const bool loaded=wait([&] { return (probe.ready && probe.haveState) || probe.failed || probe.finished; });
            QJsonObject state=probe.stateValues;
            QStringList energy;
            if(loaded && probe.ready && !probe.failed) for(const auto &command:QStringList{
                    "printf \"21S %.17g\\n\",total_energy","g 5",
                    "printf \"21S %.17g\\n\",total_energy"}) {
                probe.submit(command);
                wait([&] { return (probe.ready && !probe.busy()) || probe.failed || probe.finished; });
            }
            // Read the complete pipe, rather than assuming socket READY drains stdout.
            probe.stop(); wait([&] { return probe.finished; },10000);
            const QRegularExpression line("21S ([0-9eE+.-]+)");
            auto match=line.globalMatch(QString::fromUtf8(probe.stdoutBytes));
            while(match.hasNext()) energy<<match.next().captured(1);
            return qMakePair(state,energy);
        };
        const auto actual=measure(generatedPath),expected=measure(handPath);
        const auto a=actual.first,b=expected.first;
        log<<name<<" counts generated "<<QJsonDocument(a.value("counts").toObject()).toJson(QJsonDocument::Compact)
           <<" handwritten "<<QJsonDocument(b.value("counts").toObject()).toJson(QJsonDocument::Compact)<<'\n';
        check(a.value("model_type")==b.value("model_type") && a.value("representation")==b.value("representation") &&
              a.value("lagrange_order")==b.value("lagrange_order") && a.value("counts")==b.value("counts") &&
              a.value("model_type")=="lagrange" &&
              a.value("counts").toObject().value("vertices").toString()==QString::number(
                  stringModel?degree+1:(degree+1)*(degree+2)/2),
              name+": real engines agree on model type, order and exact vertex counts");
        bool same=actual.second.size()==2 && expected.second.size()==2;
        for(int i=0;same && i<2;++i) same=std::fabs(actual.second[i].toDouble()-expected.second[i].toDouble())<1e-9;
        log<<name<<" energies generated "<<actual.second.join(",")<<" handwritten "<<expected.second.join(",")<<'\n';
        check(same,name+": load and g 5 energies agree within 1e-9");
    };
    lagrangeGate("lagrange-film-2",2,false);
    lagrangeGate("lagrange-film-3",3,false);
    lagrangeGate("lagrange-string-3",3,true);
    {
        const QByteArray kept="soapfilm\nlinear\n\nvertices\n1 0 0 0\n2 1 0 0\n3 0 1 0\n\n"
            "edges\n1 1 2\n2 2 3\n3 3 1\n\nfaces\n1 1 2 3\n\nread\nmarker := 1\n";
        const auto source=SourceDocument::importRoot(kept,"kept-linear.fe");
        auto next=source.document(); next.settings.order="lagrange"; next.settings.lagrangeOrder=3;
        QString why;
        const auto patched=SourceDocument::patchModel(kept,source.document(),next,&why);
        bool keptValid=false;
        if(patched) {
            const auto reread=SourceDocument::importRoot(*patched,"kept-lagrange.fe",&next);
            keptValid=reread.currentTextValid() && reread.document().settings.order=="lagrange" &&
                reread.document().vertices.size()==10 && patched->contains("marker := 1") &&
                patched->contains("vertices") && patched->contains("lagrange_order 3");
            save("lagrange-kept-patched.fe",*patched);
        }
        log<<"kept Lagrange order change: "<<why<<'\n';
        check(keptValid,"kept linear film converts to Lagrange 3 and retains its read program");
    }
    {
        const QString dumpPath=QDir(directory).absoluteFilePath("engine-cube-lagrange.fe").replace('\\','/');
        QFile::remove(dumpPath);
        Engine probe(nullptr); probe.options={"-p1"};
        probe.launch(engineExecutable,root.filePath("fe/cube.fe"),root.absolutePath());
        bool ready=wait([&] { return (probe.ready && probe.haveState) || probe.failed || probe.finished; });
        if(ready && probe.ready) {
            probe.submit("lagrange 2");
            ready=wait([&] { return (probe.ready && !probe.busy()) || probe.failed || probe.finished; });
        }
        if(ready && probe.ready) {
            probe.submit("dump \""+dumpPath+"\"");
            ready=wait([&] { return QFile::exists(dumpPath) || probe.failed || probe.finished; });
        }
        probe.stop(); wait([&] { return probe.finished; },10000);
        QFile dump(dumpPath);
        bool imported=false;
        if(ready && dump.open(QIODevice::ReadOnly)) {
            const auto source=SourceDocument::importRoot(dump.readAll(),dumpPath);
            int modelOrderRegions=0;
            for(const auto &region:source.opaqueRegions())
                modelOrderRegions+=region.coverageId=="data.model_order";
            imported=source.currentTextValid() && source.document().settings.order=="lagrange" &&
                source.document().edges.size()==36 && source.document().facets.size()==24 &&
                modelOrderRegions==0;
            log<<"engine dump: "<<source.document().edges.size()<<" edges, "
               <<source.document().facets.size()<<" facets, "<<modelOrderRegions
               <<" model-order source regions\n";
        }
        check(imported,"an engine dump after lagrange 2 imports typed edge and facet lists");
    }

    // ---- 7. history and evidence ------------------------------------------------------
    const auto actions=document.historyActions();
    check(actions.contains("Model settings string lagrange_order 3"),
          "the Lagrange settings change is a named Author history entry");
    QFile map(QDir(directory).filePath("sourcemap.txt"));
    if(map.open(QIODevice::WriteOnly|QIODevice::Text)) {
        QTextStream out(&map);
        out<<"# quadratic cube settings and generated midpoints\n";
        for(const auto &span: cubeEmission.fields)
            if(span.authorId==cube.authorId || span.role.startsWith("midpoint_coordinate:"))
                out<<"line "<<span.line<<" bytes "<<span.byteBegin<<"-"<<span.byteEnd<<" "<<span.role<<" = "
                   <<QString::fromUtf8(cubeEmission.source.mid(span.byteBegin,span.byteEnd-span.byteBegin))<<'\n';
        out<<"\n# handwritten quadratic cube import signature\n"<<modelSignature(hc,true).join('\n')<<'\n';
        out<<"\n# fe/slidestr.fe import signature\n"<<modelSignature(sd,true).join('\n')<<'\n';
    }
    shell.settingsDock->raise();
    QTest::qWait(150);
    check(shell.settingsDock->grab().save(QDir(directory).filePath("v08-02-settings.png")),
          "Model settings dock screenshot saved as evidence");
    shell.setAuthorMode(false);
    log<<"checks "<<count<<'\n'<<"RESULT "<<(passed?"PASS":"FAIL")<<'\n';
    return passed?0:1;
}
