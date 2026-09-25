// V08-01 acceptance gate: named quantities and method instances.
//
// The method browser is reconciled row by row with src/quantity.c
// basic_gen_methods[], read at run time.  Then a unit cube soap film whose
// volume is held by a fixed named quantity is built through the real Author,
// Constraints-and-boundaries, Quantities-and-methods and Expression builder
// widgets: one named method instance with a vector integrand, a fixed quantity
// referencing it, an energy quantity with an inline vector integrand, a 2-form
// flux, and edge and vertex integrals named on selected elements.  The
// generated source is previewed in a disposable engine and applied to the
// active simulation; an independently handwritten datafile runs in a separate
// real engine.  Both publish their quantities and run the same command script,
// and every printed energy, count and quantity value is compared as the
// engine's own %.17g text.  Invalid declarations are refused before any engine.
#include "authoring/editordocument.h"
#include "authoring/expression.h"
#include "authoring/methodcatalog.h"
#include "authoring/sourceimport.h"
#include "authoring/validation.h"
#include "declarations.h"
#include "engine.h"
#include "expressions.h"
#include "quantities.h"
#include "shell.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDir>
#include <QDockWidget>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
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

QString canonical(const QString &text,Context::Where where,int coordinates=3)
{
    if(text.isEmpty()) return QString();
    Context context; context.where=where; context.allowUnknownSymbols=true;
    context.spaceDimension=3; context.integrandCoordinates=coordinates;
    const auto parsed=parse(text,context);
    return parsed.expr?emitSource(*parsed.expr):"<unparsed:"+text+">";
}

QString instanceSignature(const MethodInstance &m)
{
    QStringList vector,form;
    for(const auto &v: m.vectorIntegrand) vector<<canonical(v,Context::MethodIntegrand);
    for(const auto &v: m.formIntegrand) form<<canonical(v,Context::MethodIntegrand);
    return QString("%1 global=%2 modulus=%3 k=%4 scalar=[%5] vector=[%6] form=[%7]")
        .arg(m.method.toLower()).arg(m.global).arg(canonical(m.modulus,Context::DatafileValue))
        .arg(m.kVectorOrder).arg(canonical(m.scalarIntegrand,Context::MethodIntegrand))
        .arg(vector.join(" | ")).arg(form.join(" | "));
}

// What both sources state: declarations, quantities and their methods,
// element values and namings by label, topology by label.
QStringList modelSignature(const ModelDocument &model)
{
    QStringList lines;
    lines<<"dimension "+QString::number(model.settings.spaceDimension)+" "+model.settings.representation;
    for(const auto &p: model.parameters)
        lines<<"parameter "+p.name.toUpper()+" = "+canonical(p.value,Context::DatafileValue);
    QHash<AuthorId,QString> names,vertexLabel,edgeLabel;
    for(const auto &m: model.methodInstances) {
        names.insert(m.authorId,"method "+m.name.toLower());
        lines<<"method_instance "+m.name.toLower()+" "+instanceSignature(m);
    }
    for(const auto &q: model.quantities) {
        names.insert(q.authorId,q.name.toLower());
        QStringList methods;
        for(const auto &use: q.methods)
            methods<<(use.inlineInstance?"inline "+instanceSignature(use.instance)
                                        :QString(use.globalMethod?"global_method ":"method ")+
                                         names.value(use.reference,"?"));
        lines<<QString("quantity %1 %2 target=%3 modulus=%4 tolerance=%5 volconst=%6 : %7")
                   .arg(q.name.toLower(),q.role,canonical(q.target,Context::DatafileValue),
                        canonical(q.modulus,Context::DatafileValue),canonical(q.tolerance,Context::DatafileValue),
                        canonical(q.volconst,Context::DatafileValue),methods.join(" ;; "));
    }
    auto properties=[&](const ElementProperties &p) {
        QStringList parts;
        if(p.fixed) parts<<"fixed";
        for(const auto &q: p.quantities) parts<<names.value(q,"?");
        return parts.join(",");
    };
    for(const auto &v: model.vertices) {
        vertexLabel.insert(v.authorId,v.sourceLabel);
        QStringList values;
        for(const auto &x: v.coordinates) values<<canonical(x,Context::DatafileValue);
        lines<<"vertex "+v.sourceLabel+" "+values.join(" ")+" ["+properties(v.properties)+"]";
    }
    for(const auto &e: model.edges) {
        edgeLabel.insert(e.authorId,e.sourceLabel);
        lines<<"edge "+e.sourceLabel+" "+vertexLabel.value(e.tail)+" "+vertexLabel.value(e.head)+
               " ["+properties(e.properties)+"]";
    }
    for(const auto &f: model.facets) {
        QStringList loop;
        for(const auto &r: f.boundary) loop<<(r.reversed?"-":"")+edgeLabel.value(r.target);
        lines<<"facet "+f.sourceLabel+" "+loop.join(" ")+" ["+properties(f.properties)+"]";
    }
    return lines;
}

QString spanText(const Emission &emission,const AuthorId &id,const QString &role)
{
    for(const auto &span: emission.fields)
        if(span.authorId==id && span.role==role)
            return QString::fromUtf8(emission.source.mid(span.byteBegin,span.byteEnd-span.byteBegin));
    return QString();
}

QString linkText(const SourceDocument &source,const AuthorId &id,const QString &role)
{
    for(const auto &link: source.links(id))
        if(link.role==role)
            return QString::fromUtf8(source.sourceBytes().mid(link.byteBegin,link.byteEnd-link.byteBegin));
    return QString();
}

// basic_gen_methods[] as src/quantity.c states it, comments removed.
struct SourceMethod { QString name,element; QStringList needs,specs; };
QList<SourceMethod> sourceMethods(const QByteArray &bytes)
{
    QString text=QString::fromLatin1(bytes);
    text.remove(QRegularExpression("/\\*.*?\\*/",QRegularExpression::DotMatchesEverythingOption));
    text.remove(QRegularExpression("//[^\\n]*"));
    const int start=text.indexOf("basic_gen_methods[] =");
    const int open=text.indexOf('{',start),close=text.indexOf("};",start);
    const auto body=text.mid(open+1,close-open-1);
    QList<SourceMethod> result;
    const QRegularExpression row("\\{\\s*\"([^\"]+)\"\\s*,\\s*(\\w+)\\s*,([^,]*),([^,]*),");
    auto flags=[](const QString &value) {
        QStringList out;
        for(const auto &f: value.split(QRegularExpression("[|\\s]+"),Qt::SkipEmptyParts))
            if(f!="0" && f!="NOSPEC") out<<f;
        return out;
    };
    auto it=row.globalMatch(body);
    while(it.hasNext()) {
        const auto m=it.next();
        result.append({m.captured(1),m.captured(2).toLower(),flags(m.captured(3)),flags(m.captured(4))});
    }
    return result;
}

} // namespace

int verifyQuantities(Shell &shell,Engine &active,const QString &engineExecutable,const QString &directory)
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

    // ---- 0. prerequisite and the active simulation -------------------------
    QFile v07(root.filePath("planning/gui/validation/V07-native/checks.txt"));
    check(v07.open(QIODevice::ReadOnly) && v07.readAll().contains("RESULT PASS"),
          "prerequisite V07 evidence records RESULT PASS");
    check(wait([&] { return active.ready && active.haveState; }),"active simulation reaches a ready boundary");
    const auto activePid=active.childProcessId();
    const auto activeGeneration=active.stateGeneration,activeRevision=active.stateRevision;

    shell.setAuthorMode(true);
    auto *panel=shell.quantityPanel;
    auto *declarations=shell.declarationPanel;
    auto *builder=shell.expressionPanel;
    check(panel && declarations && builder && shell.quantityDock && shell.quantityDock->isVisible(),
          "Quantities and methods dock is part of the Author workspace");
    shell.quantityDock->raise();
    QTest::qWait(150);
    auto &document=*shell.authorDocument;

    // ---- 1. method catalog reconciliation ---------------------------------
    QFile quantitySource(root.filePath("src/quantity.c"));
    check(quantitySource.open(QIODevice::ReadOnly),"src/quantity.c is readable");
    const auto engineMethods=sourceMethods(quantitySource.readAll());
    const auto &catalog=methodCatalog();
    QStringList catalogDiff;
    for(int i=0;i<qMax(engineMethods.size(),catalog.size());++i) {
        const auto a=i<engineMethods.size()?engineMethods[i].name+"/"+engineMethods[i].element+"/"+
            engineMethods[i].needs.join('|')+"/"+engineMethods[i].specs.join('|'):QString("<none>");
        const auto b=i<catalog.size()?catalog[i].name+"/"+catalog[i].element+"/"+catalog[i].needs.join('|')+
            "/"+catalog[i].specs.join('|'):QString("<none>");
        if(a!=b) catalogDiff<<a+" || "+b;
    }
    log<<"catalog_rows engine "<<engineMethods.size()<<" browser "<<catalog.size()<<'\n'
       <<"catalog_differences "<<catalogDiff.join(" ;; ")<<'\n';
    check(engineMethods.size()>100 && catalogDiff.isEmpty(),
          QString("the method browser lists all %1 basic_gen_methods[] rows with identical element type, "
                  "NEED_* and SPEC_* flags, in table order").arg(engineMethods.size()));
    int scalar=0,vector=0,kvector=0,form=0,extra=0;
    for(const auto &m: catalog) {
        scalar+=m.scalarIntegrand(); vector+=m.vectorIntegrand(); kvector+=m.kVectorIntegrand();
        form+=m.formIntegrand(); extra+=m.extraDimensions();
    }
    log<<"integrand_methods scalar "<<scalar<<" vector "<<vector<<" kvector "<<kvector<<" form "<<form
       <<" extradim "<<extra<<'\n';
    panel->methodFilter->clear(); QTest::qWait(10);
    check(panel->methodList->count()==catalog.size() && panel->methodCount->text().contains(QString::number(catalog.size())),
          "the browser shows every compiled method when unfiltered");
    panel->methodFilter->setText("2form"); QTest::qWait(10);
    check(panel->methodList->count()==2,"searching '2form' finds facet_2form_integral and facet_2form_sq_integral");

    // ---- 2. cube film through the author widgets -------------------------------
    auto *templates=shell.findChild<QComboBox *>("authorTemplate");
    templates->setCurrentText("Cube wireframe");
    click(shell.findChild<QPushButton *>("authorUseTemplate"));
    check(document.model().vertices.size()==8 && document.model().edges.size()==12 &&
          document.model().quantities.isEmpty(),"the cube wireframe template starts the model (8 vertices, 12 edges)");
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
    // Loops as fe/cube.fe orients them (outward normals); a facet the
    // loop builder orients inward is reversed with the Reverse facet tool.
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
    check(loopsOk,"six outward facets built from edge selections and the Reverse facet tool (loops as in fe/cube.fe)");
    clearAll();

    // ---- 3. parameters -----------------------------------------------------------
    declarations->parameterName->setText("GRAV"); declarations->parameterValue->setText("0.5");
    click(declarations->setParameter);
    declarations->parameterName->setText("TARGETVOL"); declarations->parameterValue->setText("1");
    click(declarations->setParameter);
    check(document.model().parameters.size()==2,"parameters GRAV = 0.5 and TARGETVOL = 1 declared");

    auto pickKey=[&](const QString &key) {
        builder->filter->setText(key.section(':',1));
        for(int i=0;i<builder->picker->count();++i)
            if(builder->picker->item(i)->data(Qt::UserRole+2).toString()==key) {
                builder->picker->setCurrentRow(i); click(builder->insert); return true;
            }
        return false;
    };
    auto combine=[&](const QString &op) {
        builder->operatorChoice->setCurrentIndex(builder->operatorChoice->findData(op)); click(builder->combine);
    };
    auto chooseMethod=[&](const QString &name) {
        panel->methodFilter->setText(name); QTest::qWait(10);
        for(int i=0;i<panel->methodList->count();++i)
            if(panel->methodList->item(i)->data(Qt::UserRole).toString()==name) {
                panel->methodList->setCurrentRow(i); QTest::qWait(10); return panel->methodName->text()==name;
            }
        return false;
    };
    auto clearEditor=[&] {
        panel->instanceName->clear(); panel->instanceModulus->clear(); panel->kVectorOrder->clear();
        panel->scalarIntegrand->clear(); panel->instanceGlobal->setChecked(false);
        for(auto edit: panel->components) edit->clear();
        panel->quantityTarget->clear(); panel->quantityModulus->clear(); panel->quantityTolerance->clear();
        panel->quantityVolconst->clear(); panel->globalMethod->setChecked(false);
        panel->methodSource->setCurrentIndex(0); panel->methodIndex->setValue(1);
        panel->quantityTable->clearSelection(); panel->instanceTable->clearSelection();
    };
    auto builderField=[&](const QString &key) {
        panel->builderField->setCurrentIndex(panel->builderField->findData(key));
        click(panel->integrandFromBuilder);
    };

    // ---- 4. named method instance cvol -------------------------------------------
    clearEditor();
    const bool cvolMethod=chooseMethod("facet_vector_integral");
    check(cvolMethod && panel->components.size()==3 && !panel->scalarIntegrand->isEnabled() &&
          panel->integrandKind->text().contains("vector_integrand q1..q3"),
          "choosing facet_vector_integral offers exactly q1..q3 in R^3 and no scalar integrand");
    builder->builder.reset(hole()); builder->contextChoice->setCurrentIndex(4); builder->refresh();
    const bool zPicked=pickKey("attribute:z");
    check(zPicked && builder->builder.source()=="z" && builder->diagnostics().isEmpty(),
          "z checks cleanly in the Method integrand context");
    panel->components[0]->setText("0"); panel->components[1]->setText("0");
    builderField("q3");
    panel->instanceName->setText("cvol"); panel->instanceGlobal->setChecked(true);
    click(panel->declareInstance);
    const auto &model0=document.model();
    check(model0.methodInstances.size()==1 && model0.methodInstances[0].name=="cvol" &&
          model0.methodInstances[0].vectorIntegrand==QVector<QString>({"0","0","z"}) &&
          model0.methodInstances[0].global,
          "named instance cvol: facet_vector_integral global, q3 = z from the Expression builder");
    const auto cvolId=document.model().methodInstances.value(0).authorId;

    // ---- 5. fixed quantity vol referencing cvol ------------------------------------
    clearEditor();
    panel->quantityName->setText("vol"); panel->quantityRole->setCurrentText("fixed");
    panel->quantityTarget->setText("TARGETVOL"); panel->quantityTolerance->setText("1e-9");
    panel->methodSource->setCurrentIndex(panel->methodSource->findData(cvolId));
    click(panel->declareQuantity);
    check(document.model().quantities.size()==1 && document.model().quantities[0].role=="fixed" &&
          !document.model().quantities[0].methods.value(0).inlineInstance &&
          document.model().quantities[0].methods.value(0).reference==cvolId,
          "fixed quantity vol = TARGETVOL, tolerance 1e-9, references method instance cvol");

    // ---- 6. energy quantity pot with an inline integrand built in the builder ------
    clearEditor();
    chooseMethod("facet_vector_integral");
    builder->builder.reset(hole()); builder->contextChoice->setCurrentIndex(4); builder->refresh();
    pickKey("attribute:z"); combine("^"); click(builder->nextHole);
    builder->literal->setText("2"); click(builder->setLiteral);
    builder->builder.select({}); combine("/"); click(builder->nextHole);
    builder->literal->setText("2"); click(builder->setLiteral);
    const auto potSource=builder->builder.source();
    panel->components[0]->setText("0"); panel->components[1]->setText("0");
    builderField("q3");
    panel->instanceGlobal->setChecked(true);
    panel->quantityName->setText("pot"); panel->quantityRole->setCurrentText("energy");
    panel->quantityModulus->setText("GRAV");
    click(panel->declareQuantity);
    check(document.model().quantities.size()==2 && document.model().quantities[1].modulus=="GRAV" &&
          document.model().quantities[1].methods.value(0).instance.vectorIntegrand.value(2)==potSource &&
          potSource.contains("^") && potSource.contains("/"),
          "energy quantity pot, modulus GRAV, inline global facet_vector_integral with q3 = "+potSource);

    // ---- 7. 2-form flux; q3 committed by the builder's integrand target -------------
    clearEditor();
    chooseMethod("facet_2form_integral");
    check(panel->components.size()==3 && panel->integrandKind->text().contains("form_integrand q1..q3"),
          "facet_2form_integral offers the three components of a 2-form in R^3");
    panel->components[0]->setText("x"); panel->components[1]->setText("y"); panel->components[2]->setText("x");
    panel->instanceGlobal->setChecked(true);
    panel->quantityName->setText("flux"); panel->quantityRole->setCurrentText("info_only");
    click(panel->declareQuantity);
    const auto fluxId=document.model().quantities.value(2).authorId;
    panel->selectDeclaration(fluxId); QTest::qWait(20);
    panel->builderField->setCurrentIndex(panel->builderField->findData("q3"));
    builder->builder.reset(hole()); builder->contextChoice->setCurrentIndex(4); builder->refresh();
    pickKey("attribute:z");
    builder->target->setCurrentIndex(5); click(builder->commit);
    check(document.model().quantities.size()==3 &&
          document.model().quantities[2].methods.value(0).instance.formIntegrand==QVector<QString>({"x","y","z"}),
          "info_only flux: facet_2form_integral, form q3 = z committed from the Expression builder");

    // ---- 8. edge and vertex integrals named on selected elements ---------------------
    clearEditor();
    chooseMethod("edge_scalar_integral");
    panel->scalarIntegrand->setText("1");
    panel->quantityName->setText("toplen"); panel->quantityRole->setCurrentText("info_only");
    click(panel->declareQuantity);
    clearEditor();
    chooseMethod("vertex_scalar_integral");
    panel->scalarIntegrand->setText("z");
    panel->quantityName->setText("zsum"); panel->quantityRole->setCurrentText("info_only");
    click(panel->declareQuantity);
    check(document.model().quantities.size()==5,"info_only toplen (edge_scalar_integral 1) and zsum "
          "(vertex_scalar_integral z) declared");
    const auto toplenId=document.model().quantities.value(3).authorId,zsumId=document.model().quantities.value(4).authorId;
    selectRows(edgesTable,{4,5,6,7});
    panel->assignTarget->setCurrentIndex(panel->assignTarget->findData(toplenId)); click(panel->nameOnSelection);
    selectRows(vertices,{4,5,6,7});
    panel->assignTarget->setCurrentIndex(panel->assignTarget->findData(zsumId)); click(panel->nameOnSelection);
    bool named=true;
    for(int k=4;k<8;++k) {
        named&=document.model().edges[k].properties.quantities==QVector<AuthorId>{toplenId};
        named&=document.model().vertices[k].properties.quantities==QVector<AuthorId>{zsumId};
    }
    check(named,"top edges 5-8 name toplen and top vertices 5-8 name zsum, one Author entry each");
    selectRows(facetsTable,{0});
    panel->assignTarget->setCurrentIndex(panel->assignTarget->findData(zsumId)); click(panel->nameOnSelection);
    const bool warnedElement=!panel->status->text().startsWith("Refused");
    bool elementWarning=false;
    for(const auto &d: document.model().validate()) elementWarning|=d.code=="quantity_element";
    check(warnedElement && elementWarning,"naming a vertex-only quantity on a facet is accepted with a warning only");
    click(shell.findChild<QPushButton *>("authorUndo"));
    clearAll();
    check(panel->quantityTable->rowCount()==5 && panel->quantityTable->item(3,5)->text()=="0/4/0" &&
          panel->quantityTable->item(4,5)->text()=="4/0/0" && panel->quantityTable->item(0,4)->text().contains("Lagrange"),
          "the quantity table states roles, domains and V/E/F namings");
    const auto report=document.report();
    int warnings=0; for(const auto &d: report.diagnostics) warnings+=d.severity==Diagnostic::Warning;
    check(report.valid && warnings==0,"the visually built model validates with no errors or warnings");

    // ---- 9. refusals -----------------------------------------------------------------
    const int historyBefore=document.historySize();
    const auto sourceBefore=document.source();
    QString why;
    auto quantityWith=[&](const QString &name,const QString &role,const QString &target,const MethodInstance &m) {
        Quantity q; q.name=name; q.role=role; q.target=target;
        QuantityMethod use; use.instance=m; q.methods={use};
        return q;
    };
    auto method=[](const QString &name,const QString &scalar={},const QVector<QString> &vector={},
                   const QVector<QString> &form={}) {
        MethodInstance m; m.method=name; m.scalarIntegrand=scalar; m.vectorIntegrand=vector; m.formIntegrand=form;
        return m;
    };
    auto refused=[&](const Quantity &q,const QString &needle) {
        why.clear();
        const bool no=document.declareQuantity(q,&why).isEmpty();
        log<<"refusal "<<q.name<<": "<<why<<'\n';
        return no && why.contains(needle);
    };
    check(refused(quantityWith("bad1","energy",{},method("facet_nonsense")),"1559"),
          "an unknown method is refused (engine error 1559)");
    check(refused(quantityWith("bad2","energy",{},method("facet_vector_integral",{},{"0","z"})),"q1..q3"),
          "two vector components in R^3 are refused");
    check(refused(quantityWith("bad3","energy",{},method("facet_vector_integral","z",{"0","0","z"})),"1714"),
          "a scalar integrand on a vector method is refused (engine error 1714)");
    check(refused(quantityWith("bad4","energy",{},method("edge_scalar_integral")),"1725"),
          "a scalar method without its integrand is refused (engine error 1725)");
    check(refused(quantityWith("bad5","fixed",{},method("facet_area")),"1735") &&
          refused(quantityWith("bad6","energy","1",method("facet_area")),"only a fixed quantity"),
          "a fixed quantity without a target, and a target on an energy quantity, are refused");
    check(refused(quantityWith("bad7","energy",{},method("vertex_scalar_integral","x4")),"only 3 coordinates"),
          "a coordinate beyond R^3 in an integrand is refused with the dimension named");
    check(refused(quantityWith("x2","energy",{},method("facet_area")),"engine token") &&
          refused(quantityWith("vol","energy",{},method("facet_area")),"duplicated"),
          "a reserved name and a duplicate quantity name are refused");
    {
        auto q=quantityWith("bad8","fixed","1",method("facet_area")); q.tolerance="-1";
        check(refused(q,"2128"),"a nonpositive tolerance is refused (engine error 2128)");
    }
    check(refused(quantityWith("bad9","energy",{},method("simplex_k_vector_integral",{},{"x"})),"k_vector_order"),
          "a k-vector method without k_vector_order is refused");
    check(refused(quantityWith("bad10","energy",{},method("facet_2form_integral",{},{},{"x","y"})),"q1..q3"),
          "a 2-form with two components in R^3 is refused");
    check(!document.removeDeclaration(cvolId,&why) && why.contains("quantity vol") &&
          !document.removeDeclaration(toplenId,&why) && why.contains("edge"),
          "an instance still referenced and a quantity still named by elements cannot be removed");
    check(!document.removeDeclaration(document.model().parameters[0].authorId,&why) && why.contains("GRAV"),
          "a parameter used as a quantity modulus cannot be removed");
    panel->quantityName->setText("bad11"); panel->quantityRole->setCurrentText("energy");
    panel->methodSource->setCurrentIndex(0); chooseMethod("facet_vector_integral");
    for(auto edit: panel->components) edit->clear();
    click(panel->declareQuantity);
    check(panel->status->text().startsWith("Refused") && panel->status->text().contains("empty"),
          "the panel refuses a vector integrand with empty components and says so");
    check(document.historySize()==historyBefore && document.source()==sourceBefore,
          "every refusal leaves the author source and history unchanged");

    // ---- 10. source and IR mappings -----------------------------------------------------
    const auto &model=document.model();
    const auto emission=model.emitCanonical();
    const auto volId=model.quantities[0].authorId,potId=model.quantities[1].authorId;
    check(spanText(emission,volId,"target")=="TARGETVOL" && spanText(emission,volId,"tolerance")=="1e-9" &&
          spanText(emission,cvolId,"vector_formula:2")=="z" &&
          spanText(emission,potId,"method:0:vector_formula:2")==potSource &&
          spanText(emission,fluxId,"method:0:form_formula:2")=="z" &&
          spanText(emission,toplenId,"method:0:scalar_formula")=="1",
          "generated field spans map targets, settings and every integrand component to their owners");
    int componentLines=0;
    for(const auto &span: emission.spans) componentLines+=span.authorId==potId && span.role.startsWith("method:0:vector:");
    check(componentLines==3,"each vector component is its own generated qK: line span");
    panel->selectDeclaration(potId); QTest::qWait(20);
    bool mapShown=false;
    for(int i=0;i<panel->sourceMap->count();++i) mapShown|=panel->sourceMap->item(i)->text().contains("vector component 2");
    check(mapShown,"the dock lists the selected quantity's generated integrand spans");
    const auto emitted=QString::fromUtf8(document.source());
    check(emitted.contains("\n5  0  0  1  zsum  //") && emitted.contains("\n5  5  6  toplen  //"),
          "elements name quantities bare, the spelling every element section accepts");

    const auto generated=SourceDocument::importRoot(document.source(),"v08-generated.fe");
    check(generated.currentTextValid() && modelSignature(generated.document())==modelSignature(model),
          "importing the generated source reproduces the same quantities, methods, namings and topology");
    QFile handFile(root.filePath("planning/gui/fixtures/authoring/v08-quantities-handwritten.fe"));
    check(handFile.open(QIODevice::ReadOnly),"the handwritten reference datafile is readable");
    const auto handwritten=SourceDocument::importRoot(handFile.readAll(),handFile.fileName());
    const auto handSignature=modelSignature(handwritten.document()),visualSignature=modelSignature(model);
    QStringList signatureDiff;
    for(int i=0;i<qMax(handSignature.size(),visualSignature.size());++i)
        if(handSignature.value(i)!=visualSignature.value(i))
            signatureDiff<<handSignature.value(i)+" || "+visualSignature.value(i);
    log<<"signature_differences "<<signatureDiff.join(" ;; ")<<'\n';
    for(const auto &d: handwritten.diagnostics()) log<<"handwritten_import_diagnostic "<<d.message<<'\n';
    check(handwritten.currentTextValid() && signatureDiff.isEmpty() && handwritten.opaqueRegions().isEmpty() && handwritten.readSection(),
          "the handwritten datafile imports to the same IR as the visual model; its read section is a program record, not source-only (21e)");
    const auto &hand=handwritten.document();
    check(linkText(handwritten,hand.quantities.value(0).authorId,"target")=="TARGETVOL" &&
          linkText(handwritten,hand.methodInstances.value(0).authorId,"vector_formula:2")=="z" &&
          linkText(handwritten,hand.quantities.value(1).authorId,"method:0:vector_formula:2")=="z^2/2" &&
          linkText(handwritten,hand.quantities.value(2).authorId,"method:0:form_formula:0")=="x",
          "handwritten multi-line integrands map each component to its exact source bytes");
    QFile qmoundFile(root.filePath("fe/qmound.fe")),knottyFile(root.filePath("fe/knotty.fe"));
    qmoundFile.open(QIODevice::ReadOnly); knottyFile.open(QIODevice::ReadOnly);
    const auto qmoundBytes=qmoundFile.readAll();
    const auto qmound=SourceDocument::importRoot(qmoundBytes.left(qmoundBytes.indexOf("\nvertices")),qmoundFile.fileName());
    const auto &qm=qmound.document();
    check(qm.quantities.size()==1 && qm.quantities[0].role=="fixed" && qm.quantities[0].target=="1" &&
          qm.quantities[0].methods.value(0).instance.method=="facet_vector_integral" &&
          qm.quantities[0].methods.value(0).instance.global &&
          qm.quantities[0].methods.value(0).instance.vectorIntegrand==QVector<QString>({"0","0","z"}),
          "fe/qmound.fe's volume quantity imports: fixed = 1, global facet_vector_integral, q1..q3 = 0, 0, z");
    // knotty.fe's `boundary 1 parameter 1` spelling and extra attributes are
    // V08c/V12 scope; its quantity declarations are imported on their own.
    const auto knottyBytes=knottyFile.readAll();
    const auto knotty=SourceDocument::importRoot(knottyBytes.left(knottyBytes.indexOf("\nvertices")),knottyFile.fileName());
    const auto &kn=knotty.document();
    int knotGlobal=0;
    for(const auto &q: kn.quantities) knotGlobal+=q.methods.size()==1 && q.methods[0].instance.global;
    const auto *knotLength=kn.quantities.isEmpty()?nullptr:&kn.quantities.last();
    check(kn.quantities.size()==9 && knotGlobal==9 && knotLength && knotLength->name=="knot_length" &&
          knotLength->role=="fixed" && knotLength->target=="24" &&
          knotLength->methods[0].instance.method=="edge_tension" && kn.quantities[0].role=="energy",
          "fe/knotty.fe's nine global knot and length quantities import with roles, moduli and targets");
    QList<Diagnostic> roundTripDiagnostics;
    const auto roundTrip=ModelDocument::deserialize(model.serialize(),&roundTripDiagnostics);
    check(roundTrip && roundTrip->emitCanonical().source==emission.source,
          "author JSON keeps instances, quantities, integrands and namings exactly");

    // ---- 11. preview, apply and the engine's published quantities ------------------------
    check(active.childProcessId()==activePid && active.stateGeneration==activeGeneration &&
          active.stateRevision==activeRevision,
          "authoring every declaration and naming left the active simulation untouched");
    QFile generatedFile(QDir(directory).filePath("v08-generated.fe"));
    check(generatedFile.open(QIODevice::WriteOnly) && generatedFile.write(document.source())==document.source().size(),
          "generated source saved as evidence");
    generatedFile.close();
    QFile authorJson(QDir(directory).filePath("v08-author.json"));
    if(authorJson.open(QIODevice::WriteOnly)) authorJson.write(model.serialize());
    authorJson.close();
    click(shell.findChild<QPushButton *>("authorPreview"));
    check(wait([&] { return shell.authorValidation==nullptr; }) &&
          shell.findChild<QLabel *>("authorStatus")->text().contains("accepted") &&
          active.stateGeneration==activeGeneration,
          "Preview accepts the generated model in a disposable engine; active simulation unchanged");
    click(shell.findChild<QPushButton *>("authorApply"));
    check(wait([&] { return shell.authorValidation==nullptr && active.stateGeneration>activeGeneration &&
                            active.ready && active.haveState; }) &&
          document.appliedMatchesDocument(),"Apply loads the generated model into the active simulation");
    const auto generatedQuantities=active.stateValues.value("quantities").toArray();
    const auto generatedCounts=active.stateValues.value("counts").toObject();

    Engine probe(nullptr);
    probe.options={"-p1"};
    probe.launch(engineExecutable,handFile.fileName(),root.absolutePath());
    check(wait([&] { return (probe.ready && probe.haveState) || probe.failed || probe.finished; }) &&
          probe.ready && !probe.failed,"a separate real engine loads the handwritten datafile");
    const auto handQuantities=probe.stateValues.value("quantities").toArray();
    const auto handCounts=probe.stateValues.value("counts").toObject();
    QStringList publishedNames;
    for(const auto &q: handQuantities) publishedNames<<q.toObject().value("name").toString()+":"+
                                                       q.toObject().value("kind").toString();
    log<<"published_quantities "<<QJsonDocument(generatedQuantities).toJson(QJsonDocument::Compact)<<'\n'
       <<"published_counts "<<QJsonDocument(generatedCounts).toJson(QJsonDocument::Compact)<<'\n'
       <<"published_names "<<publishedNames.join(" ")<<'\n';
    check(generatedQuantities==handQuantities && !handQuantities.isEmpty(),
          "both engines publish identical quantities: names, kinds, values, targets, moduli and method instances");
    check(publishedNames.contains("vol:fixed") && publishedNames.contains("pot:energy") &&
          publishedNames.contains("flux:info") && publishedNames.contains("toplen:info") &&
          publishedNames.contains("zsum:info"),"the engine reads each declared role");
    check(generatedCounts==handCounts,"both engines load identical element counts");

    QFile script(root.filePath("planning/gui/fixtures/authoring/v08-quantities.cmd"));
    check(script.open(QIODevice::ReadOnly|QIODevice::Text),"the shared quantity command script is readable");
    QStringList commands;
    for(const auto &line: QString::fromUtf8(script.readAll()).split('\n'))
        if(!line.trimmed().isEmpty() && !line.trimmed().startsWith("//")) commands<<line;
    auto run=[&](Engine &engine,bool viaShell) {
        int sent=0;
        for(const auto &command: commands) {
            const bool ok=viaShell?shell.dispatch(command,"V08 quantities"):engine.submit(command);
            if(!ok) break;
            ++sent;
            QTest::qWait(1);
            if(!wait([&] { return (engine.ready && !engine.busy()) || engine.failed || engine.finished; })) break;
        }
        return sent;
    };
    const int generatedSent=run(active,true);
    const int handSent=run(probe,false);
    check(generatedSent==commands.size() && handSent==commands.size(),
          QString("all %1 script commands run in both engines").arg(commands.size()));
    auto values=[&](const QByteArray &bytes) {
        QMap<QString,QString> result;
        const QRegularExpression line("V08 (\\S+) (\\S+) (\\S+)");
        auto it=line.globalMatch(QString::fromUtf8(bytes));
        while(it.hasNext()) { const auto m=it.next(); result.insert(m.captured(1)+" "+m.captured(2),m.captured(3)); }
        return result;
    };
    const int expectedValues=44;
    wait([&] { return values(active.stdoutBytes).size()>=expectedValues && values(probe.stdoutBytes).size()>=expectedValues; },15000);
    const auto generatedValues=values(active.stdoutBytes),handValues=values(probe.stdoutBytes);
    QFile table(QDir(directory).filePath("quantities.txt"));
    table.open(QIODevice::WriteOnly|QIODevice::Text);
    QTextStream rows(&table);
    rows<<"stage quantity\tgenerated\thandwritten\tequal\n";
    int identical=0; double worstVolume=0;
    for(auto it=handValues.cbegin();it!=handValues.cend();++it) {
        const auto g=generatedValues.value(it.key());
        rows<<it.key()<<'\t'<<g<<'\t'<<it.value()<<'\t'<<(g==it.value()?"yes":"NO")<<'\n';
        identical+=g==it.value();
        if(it.key().endsWith(" vol")) worstVolume=qMax(worstVolume,std::fabs(g.toDouble()-1.0));
    }
    table.close();
    log<<"quantity_values "<<handValues.size()<<" identical "<<identical<<'\n'
       <<"worst_volume_deviation "<<QString::number(worstVolume,'g',17)<<'\n'
       <<"energy_load "<<generatedValues.value("load energy")<<" energy_final "<<generatedValues.value("r2g10 energy")<<'\n';
    check(handValues.size()==expectedValues && identical==expectedValues,
          QString("all %1 energies, counts and quantity values print identically (%.17g) for generated and "
                  "handwritten source").arg(expectedValues));
    check(worstVolume<1e-8,"the fixed quantity holds the volume at 1 within 1e-8 at every stage");
    check(generatedValues.value("load energy").toDouble()>6.2499 && generatedValues.value("load energy").toDouble()<6.2501 &&
          std::fabs(generatedValues.value("load pot").toDouble()-0.25)<1e-12 &&
          generatedValues.value("r2g10 energy").toDouble()<generatedValues.value("load energy").toDouble(),
          "the film starts at area 6 plus potential GRAV*1/2 = 0.25 and evolves downward");
    probe.stop();
    wait([&] { return probe.finished; },10000);

    // ---- 12. history and evidence -------------------------------------------------------
    const auto actions=document.historyActions();
    check(actions.contains("Declare method instance cvol") && actions.contains("Declare quantity vol") &&
          actions.contains("Declare quantity pot") && actions.contains("Edit quantity flux form q3") &&
          actions.contains("Selection names toplen") && actions.contains("Selection names zsum"),
          "every declaration, integrand commit and naming is a named Author history entry");
    QFile map(QDir(directory).filePath("sourcemap.txt"));
    if(map.open(QIODevice::WriteOnly|QIODevice::Text)) {
        QTextStream out(&map);
        QHash<AuthorId,QString> owner;
        for(const auto &q: model.quantities) owner.insert(q.authorId,"quantity "+q.name);
        for(const auto &m: model.methodInstances) owner.insert(m.authorId,"method_instance "+m.name);
        for(const auto &span: emission.fields)
            if(owner.contains(span.authorId))
                out<<"line "<<span.line<<" bytes "<<span.byteBegin<<"-"<<span.byteEnd<<" "
                   <<owner.value(span.authorId)<<" "<<span.role<<" = "
                   <<QString::fromUtf8(emission.source.mid(span.byteBegin,span.byteEnd-span.byteBegin))<<'\n';
        out<<"\n# handwritten import signature\n"<<handSignature.join('\n')<<'\n';
    }
    shell.quantityDock->raise();
    panel->methodFilter->clear();
    panel->selectDeclaration(potId);
    QTest::qWait(150);
    check(shell.quantityDock->grab().save(QDir(directory).filePath("v08-quantities.png")),
          "Quantities and methods dock screenshot saved as evidence");
    shell.setAuthorMode(false);
    log<<"checks "<<count<<'\n'<<"RESULT "<<(passed?"PASS":"FAIL")<<'\n';
    return passed?0:1;
}
