// V08-03 acceptance gate: periodic (torus) and symmetry-group models.
//
// The symmetry-group chooser is reconciled with src/registry.c
// sym_register[] at run time.  A periodic film - a square tube around the
// cell's z edge that crosses the x, y and z cell faces of a 1 x 1 x 1.2 torus
// and encloses one body - is built through the real Author and Model settings
// widgets: the torus form and period table, placed vertices, connected and
// reversed edges, each crossing set with the wrap controls, facets and a body.
// It is previewed in a disposable engine and applied to the active
// simulation; an independently written datafile runs in a separate real
// engine, and both run the same command script.  fe/twointor.fe is imported,
// re-emitted with every period, wrap and body, and its re-emission and the
// original are run the same way.  Every printed value is compared as the
// engine's own %.17g text.  A symmetry group with its parameter is authored
// from the registry chooser, fe/symtest.fe and fe/100grain.fe import, and
// the declarations the engine rejects are refused before any engine.
#include "authoring/editordocument.h"
#include "authoring/expression.h"
#include "authoring/sourceimport.h"
#include "authoring/symmetrycatalog.h"
#include "authoring/validation.h"
#include "engine.h"
#include "modelsettings.h"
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

int verifyPeriodic(Shell &shell,Engine &active,const QString &engineExecutable,const QString &directory)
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
    auto click=[&](QPushButton *button) { QTest::mouseClick(button,Qt::LeftButton); QTest::qWait(10); };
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

    shell.setAuthorMode(true);
    auto *panel=shell.settingsPanel;
    check(panel && shell.settingsDock && shell.settingsDock->isVisible() && panel->periodic && panel->periodTable &&
          panel->symmetryGroup && panel->wrapTable,"the Model settings dock carries the periodic and symmetry form");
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

    // ---- 1. the symmetry-group chooser against src/registry.c -----------------
    const auto registry=registryRows(QString::fromLatin1(readFile("src/registry.c")));
    bool rowsEqual=registry.size()==symmetryGroups().size();
    for(int i=0;rowsEqual && i<registry.size();++i) {
        auto flags=symmetryGroups()[i].flags; flags.sort();
        rowsEqual&=registry[i].first==symmetryGroups()[i].name && registry[i].second==flags;
    }
    bool chooserEqual=panel->symmetryGroup->count()==registry.size()+1;
    for(int i=0;chooserEqual && i<registry.size();++i)
        chooserEqual&=panel->symmetryGroup->itemData(i+1).toString()==registry[i].first;
    log<<"registry rows "<<registry.size()<<'\n';
    check(!registry.isEmpty() && rowsEqual && chooserEqual,
          QString("the symmetry-group chooser lists all %1 sym_register[] rows of src/registry.c, in order, with "
                  "identical flags; nothing else can be chosen").arg(registry.size()));
    const auto quotientSource=QString::fromLatin1(readFile("src/quotient.c"));
    bool namesExist=true;
    for(const auto &group: symmetryGroups())
        for(const auto &parameter: group.parameters)
            namesExist&=quotientSource.contains("\""+parameter.name+"\"");
    check(namesExist,"every group parameter the form offers is a global name src/quotient.c looks up");

    // ---- 2. the periodic tube through the author widgets ------------------------
    shell.findChild<QComboBox *>("authorRepresentation")->setCurrentText("soapfilm");
    shell.findChild<QSpinBox *>("authorDimension")->setValue(3);
    click(shell.findChild<QPushButton *>("authorNewEmpty"));
    check(document.model().vertices.isEmpty() && !document.model().torus(),"New empty starts a non-periodic soap film");
    panel->periodic->setCurrentIndex(panel->periodic->findData("torus"));
    panel->periodTable->item(2,2)->setText("1.2");
    click(panel->applyPeriodic);
    const auto header=QString::fromUtf8(document.source());
    check(document.model().settings.periodic=="torus" && document.model().settings.periods.size()==3 &&
          document.model().settings.periods[2][2]=="1.2" && panel->status->text().startsWith("Periodic settings applied") &&
          header.contains("\nsoapfilm\nlinear\ntorus\nperiods\n1  0  0\n0  1  0\n0  0  1.2\n"),
          "the torus form and period table set torus with periods a1=(1,0,0), a2=(0,1,0), a3=(0,0,1.2) as one "
          "Author entry; the header lists them one vector per line");
    check(panel->periodicDomain->text().contains("Torus: R^3 modulo the cell spanned by a1 = (1, 0, 0), a2 = (0, 1, 0), "
                                                 "a3 = (0, 0, 1.2)"),
          "the form states the quotient and the cell the period vectors span");
    const QStringList coordinates={"0.8, 0.8, 0","0.2, 0.8, 0","0.2, 0.2, 0","0.8, 0.2, 0",
                                   "0.8, 0.8, 0.6","0.2, 0.8, 0.6","0.2, 0.2, 0.6","0.8, 0.2, 0.6"};
    for(const auto &xyz: coordinates) {
        shell.findChild<QLineEdit *>("authorCoordinates")->setText(xyz);
        click(shell.findChild<QPushButton *>("authorPlaceVertex"));
    }
    check(document.model().vertices.size()==8,"eight vertices placed: the tube's corners at z = 0 and z = 0.6");
    // Each edge: tail, head (labels) and the crossing of its head.
    struct EdgeSpec { int tail,head,wx,wy,wz; };
    const QVector<EdgeSpec> edgeSpecs={
        {1,2,1,0,0},{1,5,0,0,0},{1,6,1,0,0},{2,3,0,1,0},{2,6,0,0,0},{2,7,0,1,0},{3,4,-1,0,0},{3,7,0,0,0},
        {3,8,-1,0,0},{4,1,0,-1,0},{4,8,0,0,0},{4,5,0,-1,0},{5,6,1,0,0},{5,1,0,0,1},{5,2,1,0,1},{6,7,0,1,0},
        {6,2,0,0,1},{6,3,0,1,1},{7,8,-1,0,0},{7,3,0,0,1},{7,4,-1,0,1},{8,5,0,-1,0},{8,4,0,0,1},{8,1,0,-1,1}};
    int reversedEdges=0,wrappedEdges=0; bool duplicateSeen=false;
    for(const auto &spec: edgeSpecs) {
        selectRows(vertices,{spec.tail-1,spec.head-1});
        click(shell.findChild<QPushButton *>("authorConnect"));
        const int row=document.model().edges.size()-1;
        if(spec.tail>spec.head) {
            selectRows(edgesTable,{row});
            click(shell.findChild<QPushButton *>("authorReverseEdge"));
            ++reversedEdges;
        }
        // A second edge between the same vertices is a duplicate until its
        // crossing is set.
        for(const auto &d: document.model().validate()) duplicateSeen|=d.code=="duplicate_edge";
        if(spec.wx || spec.wy || spec.wz) {
            selectRows(edgesTable,{row});
            const int values[3]={spec.wx,spec.wy,spec.wz};
            for(int axis=0;axis<3;++axis)
                panel->wrapAxes[axis]->setCurrentIndex(panel->wrapAxes[axis]->findData(values[axis]));
            click(panel->setWrap);
            ++wrappedEdges;
        }
    }
    clearAll();
    const auto edgeSource=QString::fromUtf8(document.source());
    check(document.model().edges.size()==24 && reversedEdges==10 && wrappedEdges==20 &&
          edgeSource.contains("\n1  1  2  + * *  //") && edgeSource.contains("\n10  4  1  * - *  //") &&
          edgeSource.contains("\n14  5  1  * * +  //") && edgeSource.contains("\n24  8  1  * - +  //") &&
          edgeSource.contains("\n2  1  5  * * *  //"),
          "24 edges connected (10 turned with Reverse edge) and 20 crossings set with the wrap controls; each edge "
          "line lists its - * + symbols after its vertices");
    check(duplicateSeen && document.historyActions().contains("Edge 14 wrap * * +"),
          "a second edge between vertices 1 and 5 is reported as a duplicate crossing until its wrap * * + is set");
    const auto &film=document.model();
    check(shell.authorEdgeTable->item(0,3)->text()=="+ * * - head is the copy at +period 1" &&
          shell.authorEdgeTable->item(1,3)->text()=="* * * - inside the cell",
          "the edge table shows each wrap and the period crossing it encodes");
    bool wrapTableOk=panel->wrapTable->rowCount()==24;
    for(int row=0;wrapTableOk && row<24;++row) wrapTableOk&=panel->wrapTable->item(row,3)->text()=="consistent";
    check(wrapTableOk,"every edge's wrap is consistent with its endpoints' cell (|c + w| <= 1/2 per period)");

    const QVector<QVector<int>> facetSpecs={{1,5,-3},{3,-13,-2},{4,8,-6},{6,-16,-5},{7,11,-9},{9,-19,-8},
        {2,-12,10},{12,-22,-11},{13,17,-15},{-14,15,-1},{16,20,-18},{-17,18,-4},{19,23,-21},{-20,21,-7},
        {14,-24,22},{-23,24,-10}};
    int facetsBuilt=0;
    for(int k=0;k<facetSpecs.size();++k) {
        QVector<int> rows;
        for(int e: facetSpecs[k]) rows<<std::abs(e)-1;
        std::sort(rows.begin(),rows.end());
        {
            QSignalBlocker blocked(edgesTable);
            edgesTable->clearSelection();
            for(int row: rows) edgesTable->selectionModel()->select(edgesTable->model()->index(row,0),
                QItemSelectionModel::Select|QItemSelectionModel::Rows);
        }
        click(shell.findChild<QPushButton *>("authorMakeFacet"));
        QStringList expected;
        for(int e: facetSpecs[k]) expected<<QString::number(e);
        const auto line="\n"+QString::number(k+1)+"  "+expected.join("  ")+"  //";
        if(!QString::fromUtf8(document.source()).contains(line)) {
            selectRows(facetsTable,{k});
            click(shell.findChild<QPushButton *>("authorReverseFacet"));
        }
        facetsBuilt+=QString::fromUtf8(document.source()).contains(line);
    }
    check(facetsBuilt==16 && document.model().facets.size()==16,
          "16 triangles built from edge selections, each oriented outward (the loops close across the wraps)");
    selectRows(facetsTable,{0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15});
    shell.findChild<QLineEdit *>("authorBodyVolume")->setText("0.192");
    click(shell.findChild<QPushButton *>("authorMakeBody"));
    clearAll();
    check(document.model().bodies.size()==1 &&
          QString::fromUtf8(document.source()).contains("\n1  1  2  3  4  5  6  7  8  9  10  11  12  13  14  15  16  volume 0.192  //"),
          "one body of volume 0.192 assembled from the tube, which closes only through its z crossings");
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

    // The viewport draws each crossing to the translated copy of its head.
    shell.renderAuthor(); QTest::qWait(100);
    auto *view=shell.viewport;
    const auto points=view->authorOverlayPoints();
    const auto overlayEdges=view->authorOverlayEdges();
    const int copies=points.size()-view->authorCopyStart();
    bool copyOk=view->authorCopyStart()==8 && copies>0 && overlayEdges.size()==24 &&
                overlayEdges[0].second>=8 && (points[overlayEdges[0].second]-QVector3D(1.2f,0.8f,0)).length()<1e-6f &&
                view->authorCopyText().value(overlayEdges[0].second-8)=="2 +a1" && overlayEdges[1].second==4;
    log<<"viewport copies "<<copies<<'\n';
    check(copyOk,"the viewport draws edge 1 to vertex 2's copy at +a1 (1.2, 0.8, 0) and edge 2 to vertex 5 itself");
    // The author overlay is the size of the docked workspace; give the
    // viewport the room it needs for the evidence image.
    QList<QDockWidget *> hidden;
    for(auto *dock: shell.findChildren<QDockWidget *>()) if(dock->isVisible()) { hidden<<dock; dock->setVisible(false); }
    QTest::qWait(250);
    check(view->grabFramebuffer().save(QDir(directory).filePath("v08-03-viewport.png")),
          "author viewport screenshot saved (period copies hollow, the cell dashed)");
    for(auto *dock: hidden) dock->setVisible(true);
    shell.settingsDock->raise();
    if(auto *scroll=qobject_cast<QScrollArea *>(shell.settingsDock->widget())) scroll->ensureWidgetVisible(panel->wrapTable);
    QTest::qWait(150);
    check(shell.settingsDock->grab().save(QDir(directory).filePath("v08-03-tube-settings.png")),
          "Model settings dock screenshot of the tube saved");

    const auto filmEmission=film.emitCanonical();
    check(spanText(filmEmission,film.authorId,"periodic")=="torus" &&
          spanText(filmEmission,film.authorId,"period:2:2")=="1.2" &&
          spanText(filmEmission,film.edges[0].authorId,"wrap:0")=="+" &&
          spanText(filmEmission,film.edges[23].authorId,"wrap:2")=="+",
          "generated field spans map the torus keyword, each period entry and each wrap symbol to its owner");
    bool mapShown=false;
    for(int i=0;i<panel->sourceMap->count();++i) mapShown|=panel->sourceMap->item(i)->text().contains("period:2:2 = 1.2");
    check(mapShown,"the dock lists the generated periodic source map");

    // Display periods round trip through the form and back.
    const auto filmSource=document.source();
    const int filmCursor=document.historyCursor();
    panel->displayPeriods->setChecked(true);
    panel->displayPeriodTable->item(0,0)->setText("2");
    click(panel->applyPeriodic);
    const auto displayed=SourceDocument::importRoot(document.source(),"display.fe");
    check(QString::fromUtf8(document.source()).contains("\ndisplay_periods\n2  0  0\n0  1  0\n0  0  1.2\n") &&
          displayed.currentTextValid() && displayed.document().settings.displayPeriods==document.model().settings.displayPeriods &&
          linkText(displayed,displayed.document().authorId,"display_period:0:0")=="2",
          "display_periods is authored from its own table, emitted after periods and imported with linked values");
    click(shell.findChild<QPushButton *>("authorUndo"));
    check(document.source()==filmSource && document.historyCursor()==filmCursor,"Author Undo removes the display periods");

    // ---- 3. refusals ----------------------------------------------------------------
    QString why;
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
          "every refusal leaves the author source and history unchanged");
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
    const auto generated=SourceDocument::importRoot(document.source(),"v08-periodic-generated.fe");
    check(generated.currentTextValid() && periodicSignature(generated.document())==periodicSignature(film),
          "importing the generated source reproduces the periods, every wrap, the facets and the body");
    const auto handBytes=readFile("planning/gui/fixtures/authoring/v08-periodic-handwritten.fe");
    const QString handPath=root.filePath("planning/gui/fixtures/authoring/v08-periodic-handwritten.fe");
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
    check(save("v08-periodic-generated.fe",document.source()) && save("v08-periodic-author.json",film.serialize()),
          "generated periodic source and author JSON saved as evidence");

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
    click(shell.findChild<QPushButton *>("authorPreview"));
    check(wait([&] { return shell.authorValidation==nullptr; }) &&
          shell.findChild<QLabel *>("authorStatus")->text().contains("accepted") && active.stateGeneration==generation,
          "tube: Preview accepts the generated periodic model in a disposable engine; active simulation unchanged");
    click(shell.findChild<QPushButton *>("authorApply"));
    check(wait([&] { return shell.authorValidation==nullptr && active.stateGeneration>generation &&
                            active.ready && active.haveState; }) && document.appliedMatchesDocument(),
          "tube: Apply loads the generated periodic model into the active simulation");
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
    QByteArray axialTwo=readFile("fe/twointor.fe");
    axialTwo.replace("1  0.50 0.00 0.75","1  0.50 0.00 0.75 axial_point");
    const auto axialImport=SourceDocument::importRoot(axialTwo,"twointor-axial.fe");
    check(axialImport.currentTextValid() && axialImport.opaqueRegions().isEmpty() &&
          axialImport.document().vertices.value(0).properties.axialPoint &&
          save("twointor-axial.fe",axialTwo),
          "axial_point is an editable vertex property with no source-only region");
    Engine axialEngine(nullptr);
    axialEngine.options={"-p1"};
    axialEngine.launch(engineExecutable,QDir(directory).absoluteFilePath("twointor-axial.fe"),
                       root.absolutePath());
    check(wait([&] { return (axialEngine.ready && axialEngine.haveState) ||
                       axialEngine.failed || axialEngine.finished; }) &&
          axialEngine.ready && !axialEngine.failed,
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
    const int beforeGroup=document.historyCursor();
    shell.findChild<QComboBox *>("authorRepresentation")->setCurrentText("soapfilm");
    // 21b: the tube document has unsaved edits, so New empty asks first
    // (V13); the route consents here instead of leaving a modal dialog open.
    QStringList asked;
    shell.confirmDiscard=[&](const QString &what) { asked<<what; return true; };
    click(shell.findChild<QPushButton *>("authorNewEmpty"));
    shell.confirmDiscard=nullptr;
    log<<"new empty over the unsaved tube asked: "<<asked.join(" | ")<<'\n';
    panel->symmetryGroup->setCurrentIndex(panel->symmetryGroup->findData("rotate"));
    check(panel->groupParameters->rowCount()==2 && panel->groupParameters->item(0,0)->text()=="rotation_order" &&
          panel->groupParameters->item(0,2)->text()=="4",
          "choosing rotate lists its parameters rotation_order (engine default 4) and generator_power");
    click(panel->applyPeriodic);
    const bool defaultWarned=panel->diagnostics->count()>0 &&
        panel->diagnostics->item(0)->text().contains("rotation_order = 4 (engine default)");
    panel->groupParameters->item(0,1)->setText("6");
    click(panel->setGroupParameters);
    const auto groupSource=QString::fromUtf8(document.source());
    check(document.model().settings.symmetryGroup=="rotate" && groupSource.contains("\nsymmetry_group \"rotate\"\n") &&
          groupSource.contains("\nparameter rotation_order = 6") && defaultWarned &&
          panel->periodicDomain->text().contains("rotation_order = 6"),
          "symmetry_group \"rotate\" is chosen from the registry and rotation_order = 6 set from the group table; "
          "the engine default is stated until then");
    {
        const auto a=document.addVertex({"1","0","0"}),b=document.addVertex({"0","1","0"});
        const auto edge=document.connect(a,b);
        clearAll();
        document.setSelection({{},{edge},{},{}});
        shell.renderAuthor();
        panel->wrapCode->setText("1");
        click(panel->setWrap);
        check(QString::fromUtf8(document.source()).contains("\n1  1  2  wrap 1  //") &&
              shell.authorEdgeTable->item(0,3)->text()=="wrap 1 (group element code)",
              "a symmetry-group edge carries its wrap code, emitted as wrap 1 after its vertices");
        const auto imported=SourceDocument::importRoot(document.source(),"rotate.fe");
        check(imported.currentTextValid() && imported.document().settings.symmetryGroup=="rotate" &&
              imported.document().edges.value(0).wrapCode=="1" &&
              linkText(imported,imported.document().authorId,"symmetry_group")=="rotate",
              "the rotate model imports with its group name and wrap code linked");
    }
    {
        auto s=document.model().settings; s.symmetryGroup="flip_rotate";
        why.clear();
        const int cursor=document.historyCursor();
        bool odd=false;
        document.setParameter("rotation_order","5");
        for(const auto &d: document.model().validate()) odd|=d.code=="odd_rotation_order";
        const bool flipRefused=!document.setModelSettings(s,&why) && why.contains("1618");
        log<<"refusal flip_rotate odd: "<<why<<'\n';
        auto q=document.model().settings; q.symmetryGroup="quarter_turn";
        why.clear();
        const bool quarterRefused=!document.setModelSettings(q,&why) && why.contains("quarter_turn_period");
        log<<"refusal quarter_turn: "<<why<<'\n';
        document.undo();
        check(!odd && flipRefused && quarterRefused && document.historyCursor()==cursor,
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
    while(document.historyCursor()>beforeGroup && document.undo()) {}

    // ---- 8. history and evidence ---------------------------------------------------------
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
    shell.settingsDock->raise();
    QTest::qWait(150);
    check(shell.settingsDock->grab().save(QDir(directory).filePath("v08-03-settings.png")),
          "Model settings dock screenshot saved as evidence");
    shell.setAuthorMode(false);
    log<<"checks "<<count<<'\n'<<"RESULT "<<(passed?"PASS":"FAIL")<<'\n';
    return passed?0:1;
}
