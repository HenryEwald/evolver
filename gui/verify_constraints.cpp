// V07 acceptance gate: constraints and boundaries authoring.
//
// A constrained, parameterized soap film is built from an empty author
// document through the real Author, Constraints-and-boundaries and Expression
// builder widgets: two parameters, two level-set constraints, one parametric
// boundary, their element assignments and the film itself.  The generated
// source is previewed in a disposable engine and applied to the active
// simulation; an independently handwritten datafile runs in a separate real
// engine.  Both run the same command script, and every printed energy, count
// and constraint/boundary residual is compared as the engine's own %.17g text.
// Invalid assignments and expressions are refused before any engine sees them.
#include "authoring/editordocument.h"
#include "authoring/expression.h"
#include "authoring/sourceimport.h"
#include "authoring/validation.h"
#include "declarations.h"
#include "engine.h"
#include "expressions.h"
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
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QRegularExpression>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QTableWidget>
#include <QTemporaryDir>
#include <QTextStream>
#include <QtTest/QTest>
#include <cmath>

using namespace Authoring;
using namespace Authoring::Expressions;

namespace {

bool hasDiagnostic(const QList<Diagnostic> &diagnostics,const QString &code,const AuthorId &owner={})
{
    for(const auto &d: diagnostics)
        if(d.code==code && (owner.isEmpty() || d.authorId==owner)) return true;
    return false;
}

// A formula normalized through the V06 importer, so spacing and redundant
// parentheses do not decide an IR comparison.
QString canonical(const QString &text,Context::Where where,int parameters=0)
{
    Context context; context.where=where; context.allowUnknownSymbols=true;
    context.boundaryParameters=parameters; context.spaceDimension=3;
    const auto parsed=parse(text,context);
    return parsed.expr?emitSource(*parsed.expr):"<unparsed:"+text+">";
}

// The part of a model document both sources state: declarations, element
// values and assignments by label, and topology by label.  AuthorIds and
// generated comments are not part of the comparison.
QStringList modelSignature(const ModelDocument &model)
{
    QStringList lines;
    lines<<"dimension "+QString::number(model.settings.spaceDimension)+" "+model.settings.representation;
    for(const auto &p: model.parameters)
        lines<<"parameter "+p.name.toUpper()+" = "+canonical(p.value,Context::DatafileValue);
    QHash<AuthorId,QString> constraintLabel,boundaryLabel,vertexLabel,edgeLabel;
    for(const auto &c: model.constraints) {
        constraintLabel.insert(c.authorId,c.sourceLabel);
        lines<<QString("constraint %1 %2%3%4 : %5").arg(c.sourceLabel).arg(c.nonnegative).arg(c.nonpositive)
                   .arg(c.global).arg(canonical(c.formula,Context::ConstraintFormula));
    }
    for(const auto &b: model.boundaries) {
        boundaryLabel.insert(b.authorId,b.sourceLabel);
        QStringList components;
        for(const auto &c: b.components) components<<canonical(c,Context::BoundaryComponent,b.parameterCount);
        lines<<"boundary "+b.sourceLabel+" k="+QString::number(b.parameterCount)+" : "+components.join(" | ");
    }
    auto properties=[&](const ElementProperties &p) {
        QStringList parts;
        if(p.fixed) parts<<"fixed";
        for(const auto &c: p.constraints) parts<<"c"+constraintLabel.value(c,"?");
        if(!p.boundary.isEmpty()) parts<<"b"+boundaryLabel.value(p.boundary,"?");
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

} // namespace

int verifyConstraints(Shell &shell,Engine &active,const QString &engineExecutable,
                      const QString &directory)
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
    QFile v06(root.filePath("planning/gui/validation/V06-native/checks.txt"));
    check(v06.open(QIODevice::ReadOnly) && v06.readAll().contains("RESULT PASS"),
          "prerequisite V06 evidence records RESULT PASS");
    check(wait([&] { return active.ready && active.haveState; }),"active simulation reaches a ready boundary");
    const auto activePid=active.childProcessId();
    const auto activeGeneration=active.stateGeneration,activeRevision=active.stateRevision;

    shell.setAuthorMode(true);
    auto *panel=shell.declarationPanel;
    auto *builder=shell.expressionPanel;
    check(panel && builder && shell.declarationDock && shell.declarationDock->isVisible(),
          "Constraints and boundaries dock is part of the Author workspace");
    shell.declarationDock->raise();
    QTest::qWait(150);
    auto &document=*shell.authorDocument;

    // ---- 1. empty document -----------------------------------------------------
    shell.findChild<QComboBox *>("authorRepresentation")->setCurrentText("soapfilm");
    shell.findChild<QSpinBox *>("authorDimension")->setValue(3);
    click(shell.findChild<QPushButton *>("authorNewEmpty"));
    check(document.model().vertices.isEmpty() && document.model().parameters.isEmpty() &&
          document.model().constraints.isEmpty() && document.model().boundaries.isEmpty() &&
          document.historySize()==1,"New empty soap-film document in R^3 starts the model");
    check(panel->space->text().contains("R^3") && panel->components.size()==3,
          "the declaration dock states the model space and offers x1..x3 coordinate functions");

    // ---- 2. parameters ------------------------------------------------------
    panel->parameterName->setText("RMAX"); panel->parameterValue->setText("1");
    click(panel->setParameter);
    check(document.model().parameters.size()==1 && document.model().parameters[0].value=="1",
          "parameter RMAX = 1 declared through the declaration widgets");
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
    builder->builder.reset(hole()); builder->contextChoice->setCurrentIndex(1); builder->refresh();
    const bool zmaxBuilt=pickKey("symbol:RMAX");
    combine("/"); click(builder->nextHole);
    builder->literal->setText("2"); click(builder->setLiteral);
    builder->target->setCurrentIndex(0); builder->parameterName->setText("ZMAX"); click(builder->commit);
    check(zmaxBuilt && document.model().parameters.size()==2 &&
          document.model().parameters[1].name=="ZMAX" && document.model().parameters[1].value=="RMAX / 2",
          "parameter ZMAX = RMAX / 2 built in the Expression builder and committed");

    const int historyBeforeInvalidParameters=document.historySize();
    const auto sourceBeforeInvalidParameters=document.source();
    auto refusedParameter=[&](const QString &name,const QString &value) {
        panel->parameterName->setText(name); panel->parameterValue->setText(value);
        click(panel->setParameter);
        return panel->status->text().startsWith("Refused");
    };
    check(refusedParameter("p1","1") && refusedParameter("x2","1") && refusedParameter("pi","3"),
          "reserved names p1, x2 and pi are refused as parameters (lexer PARAM_/COORD_/constant tokens)");
    check(refusedParameter("BAD","RMAX +") && refusedParameter("BAD","z = 1") &&
          refusedParameter("BAD","sum(facets, area)"),
          "a syntax error, an equation and a runtime aggregate are refused as parameter values");
    check(document.historySize()==historyBeforeInvalidParameters &&
          document.source()==sourceBeforeInvalidParameters,
          "refused parameters leave the author source and history unchanged");

    // ---- 3. level-set constraints ----------------------------------------------
    builder->builder.reset(hole()); builder->contextChoice->setCurrentIndex(2); builder->refresh();
    const bool zPicked=pickKey("attribute:z");
    combine("="); click(builder->nextHole);
    const bool zmaxPicked=pickKey("symbol:ZMAX");
    check(zPicked && zmaxPicked && builder->builder.source()=="z = ZMAX" && builder->diagnostics().isEmpty(),
          "constraint formula z = ZMAX built in the builder checks cleanly as a constraint formula");
    click(panel->constraintFromBuilder);
    panel->constraintLabel->clear();
    click(panel->addConstraint);
    check(document.model().constraints.size()==1 && document.model().constraints[0].sourceLabel=="1" &&
          document.model().constraints[0].formula=="z = ZMAX",
          "constraint 1 declared from the builder with the next free label");
    panel->constraintLabel->clear();   // a selected row fills the label field
    panel->constraintFormula->setText("x^2 + y^2 = RMAX^2");
    click(panel->addConstraint);
    check(document.model().constraints.size()==2 && document.model().constraints[1].sourceLabel=="2",
          "constraint 2 x^2 + y^2 = RMAX^2 declared from exact text");
    check(panel->constraintTable->rowCount()==2 &&
          panel->constraintTable->item(0,3)->text().contains("R^3") &&
          panel->constraintTable->item(0,3)->text().contains("codimension 1"),
          "constraint rows state their level-set domain in R^3 and codimension");

    const int historyBeforeInvalidConstraints=document.historySize();
    auto refusedConstraint=[&](const QString &formula,bool positive=false,bool negative=false) {
        panel->constraintLabel->clear(); panel->constraintFormula->setText(formula);
        panel->nonnegative->setChecked(positive); panel->nonpositive->setChecked(negative);
        click(panel->addConstraint);
        const bool refused=panel->status->text().startsWith("Refused");
        panel->nonnegative->setChecked(false); panel->nonpositive->setChecked(false);
        return refused;
    };
    check(refusedConstraint("x4 = 0") && panel->status->text().contains("only 3 coordinates"),
          "a coordinate beyond the model dimension (x4 in R^3) is refused with the dimension named");
    check(refusedConstraint("z = p1") && panel->status->text().contains("boundary parameter"),
          "a boundary parameter in a level-set formula is refused");
    check(refusedConstraint("x^2 +") && refusedConstraint("z = 1 = 2") &&
          refusedConstraint("sin(1, 2) = z"),
          "syntax errors, a nested equation and a wrong function arity are refused");
    check(refusedConstraint("z - 1",true,true),"nonnegative together with nonpositive is refused");
    check(document.historySize()==historyBeforeInvalidConstraints,
          "refused constraints add no Author history entry");

    // ---- 4. parametric boundary --------------------------------------------------
    panel->boundaryLabel->clear(); panel->boundaryParameters->setValue(1);
    panel->components[0]->setText("RMAX * cos(p1)");
    panel->components[1]->setText("RMAX * sin(p1)");
    panel->components[2]->setText("0");
    click(panel->addBoundary);
    check(document.model().boundaries.size()==1 && document.model().boundaries[0].components.size()==3,
          "boundary 1 with one parameter and three coordinate functions declared");
    const auto boundaryId=document.model().boundaries.value(0).authorId;
    panel->selectDeclaration(boundaryId);
    builder->builder.reset(hole()); builder->contextChoice->setCurrentIndex(3); builder->refresh();
    const bool zmaxAgain=pickKey("symbol:ZMAX");
    const bool negated=pickKey("unary:-");
    panel->builderComponent->setValue(3);
    builder->target->setCurrentIndex(4); click(builder->commit);
    check(zmaxAgain && negated && document.model().boundaries[0].components[2]=="-ZMAX",
          "boundary x3 = -ZMAX built in the builder and committed to the selected boundary component");
    check(panel->boundaryTable->item(0,3)->text().contains("curve") &&
          panel->boundaryTable->item(0,3)->text().contains("R^1 -> R^3"),
          "the boundary row states its domain: a curve p1 in R^1 -> R^3");

    const int historyBeforeInvalidBoundaries=document.historySize();
    QString why;
    check(document.declareBoundary(1,{"RMAX * cos(p2)","0","0"},{},false,false,&why).isEmpty() &&
          why.contains("p2") && why.contains("1 parameter"),
          "a component using p2 on a one-parameter boundary is refused");
    check(document.declareBoundary(1,{"x + p1","0","0"},{},false,false,&why).isEmpty() &&
          why.contains("space coordinate"),"a space coordinate inside a boundary function is refused");
    check(document.declareBoundary(2,{"p1","p2"},{},false,false,&why).isEmpty() && why.contains("x1..x3"),
          "two coordinate functions in R^3 are refused");
    check(document.declareBoundary(5,{"p1","p2","p3"},{},false,false,&why).isEmpty() &&
          why.contains("1 to 4"),"more than MAXPARAM (4) boundary parameters is refused");
    check(document.historySize()==historyBeforeInvalidBoundaries,"refused boundaries add no history");

    // ---- 5. vertices and their assignments ------------------------------------------
    auto *coordinates=shell.findChild<QLineEdit *>("authorCoordinates");
    auto *place=shell.findChild<QPushButton *>("authorPlaceVertex");
    const QStringList angle={"0","pi/3","2*pi/3","pi","4*pi/3","5*pi/3"};
    for(const auto &a: angle) {
        coordinates->setText("RMAX*cos("+a+"), RMAX*sin("+a+"), ZMAX"); click(place);
    }
    for(int k=0;k<6;++k) { coordinates->setText("0, 0, -1"); click(place); }
    check(document.model().vertices.size()==12,"twelve vertices placed with exact coordinate expressions");
    auto *vertices=shell.authorVertexTable,*edgesTable=shell.authorEdgeTable,*facetsTable=shell.authorFacetTable;
    auto clearAll=[&] {
        for(auto table:{vertices,edgesTable,facetsTable,shell.authorBodyTable}) table->clearSelection();
        QTest::qWait(10);
    };
    auto selectRows=[&](QTableWidget *table,const QVector<int> &rows) {
        clearAll();
        for(int row: rows)
            table->selectionModel()->select(table->model()->index(row,0),
                QItemSelectionModel::Select|QItemSelectionModel::Rows);
        QTest::qWait(10);
    };
    for(int k=0;k<6;++k) {
        selectRows(vertices,{6+k});
        panel->boundaryValues->setText(angle[k]);
        click(panel->putOnBoundary);
    }
    bool boundaryVertices=true;
    for(int k=0;k<6;++k) {
        const auto &v=document.model().vertices[6+k];
        boundaryVertices&=v.properties.boundary==boundaryId && v.coordinates==QVector<QString>{angle[k]};
    }
    check(boundaryVertices,"vertices 7-12 are put on boundary 1 with exact p1 values 0 .. 5*pi/3");
    check(vertices->item(7,1)->text()=="pi/3" && vertices->item(7,4)->text().contains("boundary 1") &&
          vertices->item(7,2)->text()==QString::fromUtf8("—"),
          "the vertex table shows a boundary vertex by its parameter and its domain, not by coordinates");
    const auto c1=document.model().constraints.value(0).authorId,c2=document.model().constraints.value(1).authorId;
    selectRows(vertices,{0,1,2,3,4,5});
    panel->assignConstraint->setCurrentIndex(panel->assignConstraint->findData(c1)); click(panel->putOnConstraint);
    panel->assignConstraint->setCurrentIndex(panel->assignConstraint->findData(c2)); click(panel->putOnConstraint);
    bool upper=true;
    for(int k=0;k<6;++k) upper&=document.model().vertices[k].properties.constraints==QVector<AuthorId>{c1,c2};
    check(upper,"vertices 1-6 are put on constraints 1 and 2, one Author entry per constraint");
    check(panel->selectionDomain->text().contains("2 level set(s): a curve in R^3"),
          "two level sets on a vertex in R^3 are stated as a curve");

    // ---- 6. edges and facets ---------------------------------------------------------
    auto connectRows=[&](int tail,int head) {
        {
            QSignalBlocker blocked(vertices);
            vertices->clearSelection();
            vertices->selectionModel()->select(vertices->model()->index(tail,0),
                QItemSelectionModel::Select|QItemSelectionModel::Rows);
            vertices->selectionModel()->select(vertices->model()->index(head,0),
                QItemSelectionModel::Select|QItemSelectionModel::Rows);
        }
        click(shell.findChild<QPushButton *>("authorConnect"));
    };
    for(int k=0;k<6;++k) connectRows(k,(k+1)%6);
    for(int k=0;k<6;++k) connectRows(6+k,6+(k+1)%6);
    for(int k=0;k<6;++k) connectRows(k,6+k);
    bool edgeOrder=document.model().edges.size()==18;
    auto vertexLabel=[&](const AuthorId &id) {
        for(const auto &v: document.model().vertices) if(v.authorId==id) return v.sourceLabel;
        return QString();
    };
    for(int k=0;edgeOrder && k<6;++k)
        edgeOrder&=vertexLabel(document.model().edges[k].tail)==QString::number(k+1) &&
                   vertexLabel(document.model().edges[k].head)==QString::number((k+1)%6+1);
    check(edgeOrder,"18 edges connected from selected vertex rows with their authored direction");
    selectRows(edgesTable,{0,1,2,3,4,5});
    panel->assignConstraint->setCurrentIndex(panel->assignConstraint->findData(c1)); click(panel->putOnConstraint);
    panel->assignConstraint->setCurrentIndex(panel->assignConstraint->findData(c2)); click(panel->putOnConstraint);
    selectRows(edgesTable,{6,7,8,9,10,11});
    panel->assignBoundary->setCurrentIndex(panel->assignBoundary->findData(boundaryId));
    panel->boundaryValues->clear();
    click(panel->putOnBoundary);
    bool edgeAssignments=true;
    for(int k=0;k<6;++k) {
        edgeAssignments&=document.model().edges[k].properties.constraints==QVector<AuthorId>{c1,c2};
        edgeAssignments&=document.model().edges[6+k].properties.boundary==boundaryId;
    }
    check(edgeAssignments,"upper ring edges are on both constraints and lower ring edges on boundary 1");
    for(int k=0;k<6;++k) {
        {
            QSignalBlocker blocked(edgesTable);
            edgesTable->clearSelection();
            for(int row: {k,12+(k+1)%6,6+k,12+k})
                edgesTable->selectionModel()->select(edgesTable->model()->index(row,0),
                    QItemSelectionModel::Select|QItemSelectionModel::Rows);
        }
        click(shell.findChild<QPushButton *>("authorMakeFacet"));
    }
    const auto emitted=QString::fromUtf8(document.source());
    check(document.model().facets.size()==6 && emitted.contains("\n1  1  14  -7  -13") &&
          emitted.contains("\n6  6  13  -12  -18"),
          "six oriented quadrilateral facets are built from edge selections (loops as in fe/cat.fe)");
    const auto report=document.report();
    int warnings=0; for(const auto &d: report.diagnostics) warnings+=d.severity==Diagnostic::Warning;
    check(report.valid && warnings==0,"the visually built model validates with no errors or warnings");
    clearAll();

    // ---- 7. invalid assignments -----------------------------------------------
    const int historyBeforeInvalidAssignments=document.historySize();
    const auto sourceBeforeInvalidAssignments=document.source();
    selectRows(vertices,{0});
    panel->assignBoundary->setCurrentIndex(panel->assignBoundary->findData(boundaryId));
    panel->boundaryValues->setText("0"); click(panel->putOnBoundary);
    check(panel->status->text().contains("both a constraint and a boundary"),
          "a constrained vertex cannot also be put on a boundary (engine error 1126)");
    selectRows(vertices,{6});
    panel->assignConstraint->setCurrentIndex(panel->assignConstraint->findData(c1)); click(panel->putOnConstraint);
    check(panel->status->text().contains("both a constraint and a boundary"),
          "a boundary vertex cannot also be put on a constraint");
    panel->boundaryValues->setText("0, pi"); click(panel->putOnBoundary);
    check(panel->status->text().contains("1 parameter(s)"),
          "two parameter values for a one-parameter boundary are refused");
    clearAll();
    check(!document.removeDeclaration(c1,&why) && why.contains("still assigned"),
          "an assigned constraint cannot be removed");
    check(!document.removeDeclaration(document.model().parameters[0].authorId,&why) && why.contains("RMAX"),
          "a parameter still used by formulas cannot be removed");
    check(document.historySize()==historyBeforeInvalidAssignments &&
          document.source()==sourceBeforeInvalidAssignments,
          "every refused assignment leaves source and history unchanged");
    selectRows(vertices,{7});
    click(panel->releaseBoundary);
    const auto released=document.model().vertices[7];
    check(released.properties.boundary.isEmpty() && released.coordinates.size()==3 &&
          released.coordinates[0]=="(RMAX * cos(pi / 3))" &&
          (released.coordinates[2]=="(-ZMAX)" || released.coordinates[2]=="-ZMAX"),
          "release keeps the same point as exact expressions: the boundary functions at p1 = pi/3");
    const auto releasedCoordinates=released.coordinates;
    click(shell.findChild<QPushButton *>("authorUndo"));
    check(document.source()==sourceBeforeInvalidAssignments,"Author Undo restores the boundary assignment exactly");
    selectRows(edgesTable,{12});
    panel->assignBoundary->setCurrentIndex(panel->assignBoundary->findData(boundaryId));
    panel->boundaryValues->clear();
    click(panel->putOnBoundary);
    const bool edgeAccepted=!panel->status->text().startsWith("Refused");
    const bool warned=hasDiagnostic(document.model().validate(),"edge_boundary_endpoint");
    check(edgeAccepted && warned && document.report().valid,
          "an edge put on a boundary whose endpoints are not on it is accepted with a warning only");
    if(edgeAccepted) click(shell.findChild<QPushButton *>("authorUndo"));
    check(document.source()==sourceBeforeInvalidAssignments,"Author Undo removes the warned edge assignment");
    clearAll();

    // ---- 8. source and IR mappings ---------------------------------------------
    const auto &model=document.model();
    const auto emission=model.emitCanonical();
    const auto zmaxId=model.parameters[1].authorId;
    check(spanText(emission,zmaxId,"value")=="RMAX / 2" &&
          spanText(emission,c1,"formula")=="z = ZMAX" &&
          spanText(emission,boundaryId,"component_formula:2")=="-ZMAX" &&
          spanText(emission,model.vertices[7].authorId,"boundary_parameter:0")=="pi/3" &&
          spanText(emission,model.vertices[0].authorId,"coordinate:0")=="RMAX*cos(0)",
          "generated field spans map parameter values, formulas, components and vertex values to their owners");
    int componentLines=0;
    for(const auto &span: emission.spans) componentLines+=span.authorId==boundaryId && span.role.startsWith("component:");
    check(componentLines==3,"each boundary coordinate function is its own generated line span");
    panel->selectDeclaration(c1); QTest::qWait(20);
    bool mapShown=false;
    for(int i=0;i<panel->sourceMap->count();++i) mapShown|=panel->sourceMap->item(i)->text().contains("formula:  z = ZMAX");
    check(mapShown,"the dock lists the selected constraint's generated source span");

    const auto generated=SourceDocument::importRoot(document.source(),"v07-generated.fe");
    check(generated.currentTextValid() && modelSignature(generated.document())==modelSignature(model),
          "importing the generated source reproduces the same declarations, values, assignments and topology");
    QFile handFile(root.filePath("planning/gui/fixtures/authoring/v07-catenoid-handwritten.fe"));
    check(handFile.open(QIODevice::ReadOnly),"the handwritten reference datafile is readable");
    const auto handBytes=handFile.readAll();
    const auto handwritten=SourceDocument::importRoot(handBytes,handFile.fileName());
    const auto handSignature=modelSignature(handwritten.document()),visualSignature=modelSignature(model);
    QStringList signatureDiff;
    for(int i=0;i<qMax(handSignature.size(),visualSignature.size());++i)
        if(handSignature.value(i)!=visualSignature.value(i))
            signatureDiff<<handSignature.value(i)+" || "+visualSignature.value(i);
    log<<"signature_differences "<<signatureDiff.join(" ;; ")<<'\n';
    check(handwritten.currentTextValid() && signatureDiff.isEmpty(),
          "the handwritten datafile imports to the same IR as the visually built model");
    const auto &hand=handwritten.document();
    check(linkText(handwritten,hand.constraints.value(0).authorId,"formula")=="z = ZMAX" &&
          linkText(handwritten,hand.boundaries.value(0).authorId,"component_formula:0")=="RMAX * cos(p1)" &&
          linkText(handwritten,hand.vertices.value(7).authorId,"boundary_parameter:0")=="pi/3" &&
          linkText(handwritten,hand.parameters.value(1).authorId,"value")=="RMAX / 2",
          "handwritten multi-line declarations map formulas, components and parameters to exact source bytes");
    QFile catFile(root.filePath("fe/cat.fe")),moundFile(root.filePath("fe/mound.fe"));
    catFile.open(QIODevice::ReadOnly); moundFile.open(QIODevice::ReadOnly);
    const auto cat=SourceDocument::importRoot(catFile.readAll(),catFile.fileName());
    int catBoundaryVertices=0,catBoundaryEdges=0;
    for(const auto &v: cat.document().vertices) catBoundaryVertices+=!v.properties.boundary.isEmpty() && v.coordinates.size()==1;
    for(const auto &e: cat.document().edges) catBoundaryEdges+=!e.properties.boundary.isEmpty();
    check(cat.currentTextValid() && cat.document().boundaries.size()==2 && catBoundaryVertices==12 &&
          catBoundaryEdges==12 && cat.document().boundaries[1].components.value(2)=="-ZMAX",
          "fe/cat.fe imports two boundaries, 12 parameterized vertices and 12 boundary edges");
    // fe/mound.fe's declarations, vertices and edges, imported on their own.
    // 21j: its energy integrand is e1..e3 of constraint 1, not opaque.
    const auto moundBytes=moundFile.readAll();
    const auto mound=SourceDocument::importRoot(moundBytes.left(moundBytes.indexOf("\nfaces")),moundFile.fileName());
    bool integrandOpaque=false;
    for(const auto &region: mound.opaqueRegions()) integrandOpaque|=region.coverageId=="data.constraints";
    int moundOnConstraint=0;
    for(const auto &v: mound.document().vertices) moundOnConstraint+=v.properties.constraints.size();
    for(const auto &e: mound.document().edges) moundOnConstraint+=e.properties.constraints.size();
    check(mound.currentTextValid() && mound.document().constraints.size()==1 &&
          mound.document().constraints[0].formula=="x3 = 0" && moundOnConstraint==8 && !integrandOpaque &&
          mound.document().constraints[0].integrands.energy==QVector<QString>{"-(WALLT*y)","0","0"},
          "fe/mound.fe's multi-line constraint imports with 4 vertex and 4 edge assignments; "
          "its energy integrand is e1..e3 of constraint 1, not opaque (21j)");
    QList<Diagnostic> roundTripDiagnostics;
    const auto roundTrip=ModelDocument::deserialize(model.serialize(),&roundTripDiagnostics);
    check(roundTrip && roundTrip->emitCanonical().source==emission.source,
          "author JSON keeps boundaries, assignments and constraint flags exactly");

    // ---- 9. engine authority for names the document cannot resolve -------------
    // The undeclared name sits in the last boundary function, which the next
    // declaration does not immediately follow: the engine reports a syntax
    // error on the line after the offending token (lexer lookahead), and the
    // line mapping takes the declaration that precedes that line.
    auto unresolved=model;
    unresolved.boundaries[0].components[2]="-UNDECLARED_V07";
    const auto unresolvedDiagnostics=unresolved.validate();
    check(!ModelDocument::hasErrors(unresolvedDiagnostics) &&
          hasDiagnostic(unresolvedDiagnostics,"unknown_symbol",boundaryId),
          "an undeclared name in a formula is a warning in authoring, not a guess");
    DisposableValidation unresolvedValidation;
    unresolvedValidation.start(unresolved,QFileInfo(engineExecutable).absoluteFilePath(),root.absolutePath());
    check(wait([&] { return unresolvedValidation.isFinished(); }),"disposable validation of the unresolved name completes");
    bool mapped=false;
    for(const auto &d: unresolvedValidation.result().engineDiagnostics) mapped|=d.authorId==boundaryId;
    check(!unresolvedValidation.result().accepted && mapped,
          "the engine rejects the undeclared name and its diagnostic maps back to boundary 1");
    for(const auto &d: unresolvedValidation.result().engineDiagnostics)
        log<<"unresolved_boundary_diagnostic line "<<d.line<<" author "<<(d.authorId==boundaryId?"boundary1":d.authorId)
           <<" "<<d.message.simplified()<<'\n';
    // Recorded, not asserted: the same name in constraint 1, which constraint 2
    // follows on the next line, is reported one line late.
    auto lookahead=model;
    lookahead.constraints[0].formula="z = UNDECLARED_V07";
    DisposableValidation lookaheadValidation;
    lookaheadValidation.start(lookahead,QFileInfo(engineExecutable).absoluteFilePath(),root.absolutePath());
    wait([&] { return lookaheadValidation.isFinished(); });
    for(const auto &d: lookaheadValidation.result().engineDiagnostics)
        log<<"lookahead_constraint_diagnostic line "<<d.line<<" author "
           <<(d.authorId==c1?"constraint1":d.authorId==c2?"constraint2":d.authorId)<<" "<<d.message.simplified()<<'\n';
    for(const auto &d: mound.diagnostics())
        log<<"mound_import_diagnostic "<<d.code<<" line "<<d.line<<" "<<d.message<<'\n';
    log<<"mound_constraints "<<mound.document().constraints.size()<<" valid "<<mound.currentTextValid()<<'\n';

    // ---- 10. preview, apply and residuals ------------------------------------------
    check(active.childProcessId()==activePid && active.stateGeneration==activeGeneration &&
          active.stateRevision==activeRevision,
          "authoring all declarations and assignments left the active simulation untouched");
    QFile generatedFile(QDir(directory).filePath("v07-generated.fe"));
    check(generatedFile.open(QIODevice::WriteOnly) && generatedFile.write(document.source())==document.source().size(),
          "generated source saved as evidence");
    generatedFile.close();
    QFile authorJson(QDir(directory).filePath("v07-author.json"));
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
    const auto generatedConstraints=active.stateValues.value("constraints").toArray();
    const auto generatedBoundaries=active.stateValues.value("boundaries").toArray();
    const auto generatedCounts=active.stateValues.value("counts").toObject();

    Engine probe(nullptr);
    probe.options={"-p1"};
    probe.launch(engineExecutable,handFile.fileName(),root.absolutePath());
    check(wait([&] { return (probe.ready && probe.haveState) || probe.failed || probe.finished; }) &&
          probe.ready && !probe.failed,"a separate real engine loads the handwritten datafile");
    const auto handConstraints=probe.stateValues.value("constraints").toArray();
    const auto handBoundaries=probe.stateValues.value("boundaries").toArray();
    const auto handCounts=probe.stateValues.value("counts").toObject();
    check(generatedConstraints==handConstraints && generatedConstraints.size()==2 &&
          generatedBoundaries==handBoundaries && generatedBoundaries.size()==1,
          "both engines publish identical constraint and boundary declarations (engine-printed formulas)");
    check(generatedCounts==handCounts,"both engines load identical element counts");
    log<<"published_constraints "<<QJsonDocument(generatedConstraints).toJson(QJsonDocument::Compact)<<'\n'
       <<"published_boundaries "<<QJsonDocument(generatedBoundaries).toJson(QJsonDocument::Compact)<<'\n'
       <<"published_counts "<<QJsonDocument(generatedCounts).toJson(QJsonDocument::Compact)<<'\n';

    QFile script(root.filePath("planning/gui/fixtures/authoring/v07-residuals.cmd"));
    check(script.open(QIODevice::ReadOnly|QIODevice::Text),"the shared residual command script is readable");
    QStringList commands;
    for(const auto &line: QString::fromUtf8(script.readAll()).split('\n'))
        if(!line.trimmed().isEmpty() && !line.trimmed().startsWith("//")) commands<<line;
    auto run=[&](Engine &engine,bool viaShell) {
        int sent=0;
        for(const auto &command: commands) {
            const bool ok=viaShell?shell.dispatch(command,"V07 residuals"):engine.submit(command);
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
          QString("all %1 residual commands run in both engines").arg(commands.size()));
    auto values=[&](const QByteArray &bytes) {
        QMap<QString,QString> result;
        const QRegularExpression line("V07 (\\S+) (\\S+) (\\S+)");
        auto it=line.globalMatch(QString::fromUtf8(bytes));
        while(it.hasNext()) { const auto m=it.next(); result.insert(m.captured(1)+" "+m.captured(2),m.captured(3)); }
        return result;
    };
    // stdout is its own channel (D-009): wait for the text, not the boundary.
    wait([&] { return values(active.stdoutBytes).size()>=44 && values(probe.stdoutBytes).size()>=44; },15000);
    const auto generatedValues=values(active.stdoutBytes),handValues=values(probe.stdoutBytes);
    QFile table(QDir(directory).filePath("residuals.txt"));
    table.open(QIODevice::WriteOnly|QIODevice::Text);
    QTextStream rows(&table);
    rows<<"stage quantity\tgenerated\thandwritten\tequal\n";
    int identical=0; double worstResidual=0;
    for(auto it=handValues.cbegin();it!=handValues.cend();++it) {
        const auto g=generatedValues.value(it.key());
        rows<<it.key()<<'\t'<<g<<'\t'<<it.value()<<'\t'<<(g==it.value()?"yes":"NO")<<'\n';
        identical+=g==it.value();
        if(it.key().endsWith("_residual")) worstResidual=qMax(worstResidual,std::fabs(g.toDouble()));
    }
    table.close();
    log<<"residual_values "<<handValues.size()<<" identical "<<identical<<'\n'
       <<"worst_residual "<<QString::number(worstResidual,'g',17)<<'\n';
    check(handValues.size()==44 && identical==44,
          "all 44 energies, counts and residuals print identically (%.17g) for generated and handwritten source");
    check(handValues.value("r2g20 on_c1")=="24" && handValues.value("r2g20 on_b1")=="24" &&
          generatedValues.value("r2g20 on_c2")=="24",
          "refinement keeps the new ring vertices on their constraints and boundary (24 each)");
    check(worstResidual<1e-12,"every constraint and boundary residual stays below 1e-12 absolute");
    const double energyLoad=generatedValues.value("load energy").toDouble(),
                 energyFinal=generatedValues.value("r2g20 energy").toDouble();
    log<<"energy_load "<<generatedValues.value("load energy")<<" energy_final "<<generatedValues.value("r2g20 energy")<<'\n';
    check(energyLoad==6.0 && energyFinal>5.9 && energyFinal<6.0,
          "the constrained film starts at area 6 and evolves below it after refinement");
    probe.stop();
    wait([&] { return probe.finished; },10000);
    const auto stderrText=QString::fromUtf8(active.stderrBytes.right(4000));
    log<<"active_stderr_tail_json "<<QJsonDocument(QJsonArray{stderrText}).toJson(QJsonDocument::Compact)<<'\n';

    // ---- 11. history and evidence ----------------------------------------------------
    const auto actions=document.historyActions();
    check(actions.contains("Declare parameter RMAX") && actions.contains("Declare parameter ZMAX") &&
          actions.contains("Declare constraint 1") && actions.contains("Declare boundary 1") &&
          actions.contains("Edit boundary 1 x3") && actions.contains("Put selection on boundary 1") &&
          actions.contains("Put selection on constraint 2"),
          "every declaration, formula commit and assignment is a named Author history entry");
    QFile map(QDir(directory).filePath("sourcemap.txt"));
    if(map.open(QIODevice::WriteOnly|QIODevice::Text)) {
        QTextStream out(&map);
        QHash<AuthorId,QString> owner;
        for(const auto &p: model.parameters) owner.insert(p.authorId,"parameter "+p.name);
        for(const auto &c: model.constraints) owner.insert(c.authorId,"constraint "+c.sourceLabel);
        for(const auto &b: model.boundaries) owner.insert(b.authorId,"boundary "+b.sourceLabel);
        for(const auto &v: model.vertices) owner.insert(v.authorId,"vertex "+v.sourceLabel);
        for(const auto &span: emission.fields)
            out<<"line "<<span.line<<" bytes "<<span.byteBegin<<"-"<<span.byteEnd<<" "
               <<owner.value(span.authorId,"element")<<" "<<span.role<<" = "
               <<QString::fromUtf8(emission.source.mid(span.byteBegin,span.byteEnd-span.byteBegin))<<'\n';
        out<<"\n# handwritten import signature\n"<<handSignature.join('\n')<<'\n';
    }
    shell.declarationDock->raise();
    panel->selectDeclaration(boundaryId);
    QTest::qWait(150);
    check(shell.declarationDock->grab().save(QDir(directory).filePath("v07-declarations.png")),
          "Constraints and boundaries dock screenshot saved as evidence");
    log<<"released_coordinates "<<QStringList(releasedCoordinates.begin(),releasedCoordinates.end()).join(" | ")<<'\n';
    shell.setAuthorMode(false);
    log<<"checks "<<count<<'\n'<<"RESULT "<<(passed?"PASS":"FAIL")<<'\n';
    return passed?0:1;
}
