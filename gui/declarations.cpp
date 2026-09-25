#include "declarations.h"
#include "expressions.h"
#include "shell.h"
#include "authoring/editordocument.h"
#include "actions.h"

#include <QCheckBox>
#include <QColor>
#include <QComboBox>
#include <QDesktopServices>
#include <QDir>
#include <QDockWidget>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QItemSelectionModel>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMenuBar>
#include <QPushButton>
#include <QScrollArea>
#include <QSpinBox>
#include <QTableWidget>
#include <QVBoxLayout>

using namespace Authoring;

namespace {

constexpr int IdRole=Qt::UserRole+1;

QTableWidget *declarationTable(const QString &name,const QStringList &headers)
{
    auto table=new QTableWidget;
    table->setObjectName(name);
    table->setColumnCount(headers.size());
    table->setHorizontalHeaderLabels(headers);
    table->setSelectionBehavior(QAbstractItemView::SelectRows);
    table->setSelectionMode(QAbstractItemView::SingleSelection);
    table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    table->setMinimumHeight(90);
    return table;
}

void setRow(QTableWidget *table,int row,const AuthorId &id,const QStringList &values)
{
    for(int column=0;column<values.size();++column) {
        auto item=new QTableWidgetItem(values[column]);
        item->setData(IdRole,id);
        item->setToolTip(values[column]);
        table->setItem(row,column,item);
    }
}

AuthorId currentId(const QTableWidget *table)
{
    const auto rows=table->selectionModel()->selectedRows();
    if(rows.size()!=1) return {};
    const auto item=table->item(rows[0].row(),0);
    return item?item->data(IdRole).toString():QString();
}

QString flagsText(const Constraint &item)
{
    QStringList flags;
    if(item.nonnegative) flags<<"nonnegative";
    if(item.nonpositive) flags<<"nonpositive";
    if(item.global) flags<<"global";
    if(item.convex) flags<<"convex";
    if(item.nonwall) flags<<"nonwall";
    return flags.isEmpty()?QString("two-sided"):flags.join(", ");
}

QString roleText(const QString &role)
{
    const auto kind=role.section(':',0,0),index=role.section(':',1);
    if(kind=="component_formula") return "x"+QString::number(index.toInt()+1)+" formula";
    if(kind=="component") return "x"+QString::number(index.toInt()+1)+" line";
    if(kind=="boundary_parameter") return "p"+QString::number(index.toInt()+1);
    if(kind=="coordinate") return "x"+QString::number(index.toInt()+1);
    return role;
}

} // namespace

DeclarationPanel::DeclarationPanel(Shell *owner,QWidget *parent):QWidget(parent),shell(owner)
{
    setObjectName("declarationPanel");
    auto layout=new QVBoxLayout(this);
    space=new QLabel; space->setObjectName("declarationSpace"); space->setWordWrap(true);
    layout->addWidget(space);

    // ---- parameters ------------------------------------------------------
    auto parameters=new QGroupBox("Parameters - exact datafile values, read top to bottom");
    auto parameterLayout=new QVBoxLayout(parameters);
    parameterTable=declarationTable("declParameterTable",{"Name","Exact value","Declared"});
    parameterLayout->addWidget(parameterTable);
    auto parameterRow=new QHBoxLayout;
    parameterName=new QLineEdit; parameterName->setObjectName("declParameterName");
    parameterName->setPlaceholderText("name"); parameterName->setMaximumWidth(120);
    parameterValue=new QLineEdit; parameterValue->setObjectName("declParameterValue");
    parameterValue->setPlaceholderText("exact value, e.g. 1.5 or RMAX/2");
    setParameter=new QPushButton("Declare / set"); setParameter->setObjectName("declSetParameter");
    removeParameter=new QPushButton("Remove"); removeParameter->setObjectName("declRemoveParameter");
    parameterRow->addWidget(parameterName); parameterRow->addWidget(new QLabel("="));
    parameterRow->addWidget(parameterValue,1); parameterRow->addWidget(setParameter);
    parameterRow->addWidget(removeParameter);
    parameterLayout->addLayout(parameterRow);
    // 21e: a parameter whose values the engine reads from a file of
    // `element-number value` lines when it loads the datafile.
    auto fileRow=new QHBoxLayout;
    parameterFile=new QLineEdit; parameterFile->setObjectName("declParameterFile");
    parameterFile->setPlaceholderText("values file, e.g. values.txt (parameter_file)");
    parameterFile->setAccessibleName("Parameter values file");
    setParameterFile=new QPushButton("Read values from file"); setParameterFile->setObjectName("declSetParameterFile");
    setParameterFile->setToolTip("parameter NAME parameter_file \"FILE\": the engine opens FILE from its working "
                                 "directory or EVOLVERPATH when it loads the datafile");
    ActionSpec fileManual; fileManual.manualFile="misc.htm"; fileManual.manualAnchor="parameter_file";
    const auto fileUrl=Actions::manualUrl(fileManual,Actions::documentationRoot());
    auto fileHelp=new QPushButton("parameter_file manual"); fileHelp->setObjectName("declParameterFileManual");
    fileHelp->setProperty("manualUrl",fileUrl); fileHelp->setEnabled(!fileUrl.isEmpty());
    connect(fileHelp,&QPushButton::clicked,this,[fileUrl] { if(!fileUrl.isEmpty()) QDesktopServices::openUrl(QUrl(fileUrl)); });
    fileRow->addWidget(new QLabel("Values file:")); fileRow->addWidget(parameterFile,1);
    fileRow->addWidget(setParameterFile); fileRow->addWidget(fileHelp);
    parameterLayout->addLayout(fileRow);
    parameterFileState=new QLabel; parameterFileState->setObjectName("declParameterFileState");
    parameterFileState->setWordWrap(true);
    parameterLayout->addWidget(parameterFileState);
    layout->addWidget(parameters);

    // ---- level-set constraints --------------------------------------------
    auto constraints=new QGroupBox("Level-set constraints f(x1..xN) = 0");
    auto constraintLayout=new QVBoxLayout(constraints);
    constraintTable=declarationTable("declConstraintTable",
        {"Constraint","Formula","Sign / flags","Domain","Assigned V/E/F"});
    constraintLayout->addWidget(constraintTable);
    auto formulaRow=new QHBoxLayout;
    constraintLabel=new QLineEdit; constraintLabel->setObjectName("declConstraintLabel");
    constraintLabel->setPlaceholderText("label (next number)"); constraintLabel->setMaximumWidth(120);
    constraintFormula=new QLineEdit; constraintFormula->setObjectName("declConstraintFormula");
    constraintFormula->setPlaceholderText("formula over coordinates, e.g. x^2 + y^2 = R^2");
    constraintFromBuilder=new QPushButton("From builder");
    constraintFromBuilder->setObjectName("declConstraintFromBuilder");
    constraintFromBuilder->setToolTip("Copy the Expression builder's current source into the formula field");
    // 21c: the formula goes to the builder as a tree; after an edit there,
    // From builder writes it back with its unchanged parts spelled as before.
    constraintToBuilder=new QPushButton("To builder");
    constraintToBuilder->setObjectName("declConstraintToBuilder");
    constraintToBuilder->setToolTip("Edit the formula field as a tree in the Expression builder");
    formulaRow->addWidget(constraintLabel); formulaRow->addWidget(constraintFormula,1);
    formulaRow->addWidget(constraintToBuilder); formulaRow->addWidget(constraintFromBuilder);
    constraintLayout->addLayout(formulaRow);
    auto flagRow=new QHBoxLayout;
    nonnegative=new QCheckBox("nonnegative (f >= 0)"); nonnegative->setObjectName("declNonnegative");
    nonpositive=new QCheckBox("nonpositive (f <= 0)"); nonpositive->setObjectName("declNonpositive");
    global=new QCheckBox("global"); global->setObjectName("declGlobal");
    convex=new QCheckBox("convex"); convex->setObjectName("declConvex");
    nonwall=new QCheckBox("nonwall"); nonwall->setObjectName("declNonwall");
    for(auto box:{nonnegative,nonpositive,global,convex,nonwall}) flagRow->addWidget(box);
    flagRow->addStretch();
    constraintLayout->addLayout(flagRow);
    auto constraintButtons=new QHBoxLayout;
    addConstraint=new QPushButton("Declare constraint"); addConstraint->setObjectName("declAddConstraint");
    updateConstraint=new QPushButton("Update selected"); updateConstraint->setObjectName("declUpdateConstraint");
    removeConstraint=new QPushButton("Remove selected"); removeConstraint->setObjectName("declRemoveConstraint");
    constraintButtons->addWidget(addConstraint); constraintButtons->addWidget(updateConstraint);
    constraintButtons->addWidget(removeConstraint); constraintButtons->addStretch();
    constraintLayout->addLayout(constraintButtons);
    layout->addWidget(constraints);

    // ---- parametric boundaries ----------------------------------------------
    auto boundaries=new QGroupBox("Parametric boundaries x_i = f_i(p1..pk)");
    auto boundaryLayout=new QVBoxLayout(boundaries);
    boundaryTable=declarationTable("declBoundaryTable",
        {"Boundary","Parameters","Coordinate functions","Domain","Assigned V/E/F"});
    boundaryLayout->addWidget(boundaryTable);
    auto boundaryHead=new QHBoxLayout;
    boundaryLabel=new QLineEdit; boundaryLabel->setObjectName("declBoundaryLabel");
    boundaryLabel->setPlaceholderText("label (next number)"); boundaryLabel->setMaximumWidth(120);
    boundaryParameters=new QSpinBox; boundaryParameters->setObjectName("declBoundaryParameters");
    boundaryParameters->setRange(1,4);
    boundaryParameters->setToolTip("Parameter count k (1..4 = MAXPARAM of the default build): "
                                   "1 is a curve, 2 a surface");
    boundaryConvex=new QCheckBox("convex"); boundaryConvex->setObjectName("declBoundaryConvex");
    boundaryNonwall=new QCheckBox("nonwall"); boundaryNonwall->setObjectName("declBoundaryNonwall");
    boundaryHead->addWidget(boundaryLabel); boundaryHead->addWidget(new QLabel("parameters p1..pk, k ="));
    boundaryHead->addWidget(boundaryParameters); boundaryHead->addWidget(boundaryConvex);
    boundaryHead->addWidget(boundaryNonwall); boundaryHead->addStretch();
    boundaryLayout->addLayout(boundaryHead);
    componentForm=new QFormLayout;
    boundaryLayout->addLayout(componentForm);
    auto builderRow=new QHBoxLayout;
    builderComponent=new QSpinBox; builderComponent->setObjectName("declBuilderComponent");
    builderComponent->setRange(1,3); builderComponent->setPrefix("x");
    componentFromBuilder=new QPushButton("Component from builder");
    componentFromBuilder->setObjectName("declComponentFromBuilder");
    componentToBuilder=new QPushButton("Component to builder");
    componentToBuilder->setObjectName("declComponentToBuilder");
    componentToBuilder->setToolTip("Edit the selected coordinate function as a tree in the Expression builder");
    builderRow->addWidget(componentToBuilder);
    builderRow->addWidget(componentFromBuilder); builderRow->addWidget(builderComponent);
    builderRow->addStretch();
    boundaryLayout->addLayout(builderRow);
    auto boundaryButtons=new QHBoxLayout;
    addBoundary=new QPushButton("Declare boundary"); addBoundary->setObjectName("declAddBoundary");
    updateBoundary=new QPushButton("Update selected"); updateBoundary->setObjectName("declUpdateBoundary");
    removeBoundary=new QPushButton("Remove selected"); removeBoundary->setObjectName("declRemoveBoundary");
    boundaryButtons->addWidget(addBoundary); boundaryButtons->addWidget(updateBoundary);
    boundaryButtons->addWidget(removeBoundary); boundaryButtons->addStretch();
    boundaryLayout->addLayout(boundaryButtons);
    layout->addWidget(boundaries);

    // ---- assignments to the author selection -------------------------------
    auto assignments=new QGroupBox("Assign the Author selection (vertices, edges, facets)");
    auto assignmentLayout=new QVBoxLayout(assignments);
    selectionDomain=new QLabel; selectionDomain->setObjectName("declSelectionDomain");
    selectionDomain->setWordWrap(true);
    assignmentLayout->addWidget(selectionDomain);
    auto constraintAssign=new QHBoxLayout;
    assignConstraint=new QComboBox; assignConstraint->setObjectName("declAssignConstraint");
    putOnConstraint=new QPushButton("Put on constraint"); putOnConstraint->setObjectName("declPutOnConstraint");
    takeOffConstraint=new QPushButton("Take off"); takeOffConstraint->setObjectName("declTakeOffConstraint");
    constraintAssign->addWidget(new QLabel("Constraint:")); constraintAssign->addWidget(assignConstraint,1);
    constraintAssign->addWidget(putOnConstraint); constraintAssign->addWidget(takeOffConstraint);
    assignmentLayout->addLayout(constraintAssign);
    auto boundaryAssign=new QHBoxLayout;
    assignBoundary=new QComboBox; assignBoundary->setObjectName("declAssignBoundary");
    boundaryValues=new QLineEdit; boundaryValues->setObjectName("declBoundaryValues");
    boundaryValues->setPlaceholderText("p1, p2 ... for each selected vertex");
    putOnBoundary=new QPushButton("Put on boundary"); putOnBoundary->setObjectName("declPutOnBoundary");
    releaseBoundary=new QPushButton("Release"); releaseBoundary->setObjectName("declReleaseBoundary");
    releaseBoundary->setToolTip("Leave the boundary; a vertex keeps the same point as exact coordinate expressions");
    boundaryAssign->addWidget(new QLabel("Boundary:")); boundaryAssign->addWidget(assignBoundary,1);
    boundaryAssign->addWidget(boundaryValues,1); boundaryAssign->addWidget(putOnBoundary);
    boundaryAssign->addWidget(releaseBoundary);
    assignmentLayout->addLayout(boundaryAssign);
    auto fixRow=new QHBoxLayout;
    fix=new QPushButton("Fix"); fix->setObjectName("declFix");
    unfix=new QPushButton("Unfix"); unfix->setObjectName("declUnfix");
    fixRow->addWidget(fix); fixRow->addWidget(unfix); fixRow->addStretch();
    assignmentLayout->addLayout(fixRow);
    layout->addWidget(assignments);

    diagnostics=new QListWidget; diagnostics->setObjectName("declDiagnostics");
    diagnostics->setMaximumHeight(110);
    layout->addWidget(new QLabel("Declaration and assignment diagnostics"));
    layout->addWidget(diagnostics);
    sourceMap=new QListWidget; sourceMap->setObjectName("declSourceMap");
    sourceMap->setMaximumHeight(110);
    layout->addWidget(new QLabel("Generated source map of the selected declaration"));
    layout->addWidget(sourceMap);
    status=new QLabel; status->setObjectName("declStatus"); status->setWordWrap(true);
    layout->addWidget(status);

    auto document=[this]() -> EditorDocument & { return *shell->authorDocument; };
    auto flags=[this] {
        ConstraintFlags value;
        value.nonnegative=nonnegative->isChecked(); value.nonpositive=nonpositive->isChecked();
        value.global=global->isChecked(); value.convex=convex->isChecked(); value.nonwall=nonwall->isChecked();
        return value;
    };
    auto componentTexts=[this] {
        QVector<QString> values;
        for(auto edit:components) values<<edit->text();
        return values;
    };
    connect(setParameter,&QPushButton::clicked,this,[=] {
        const auto name=parameterName->text().trimmed();
        const auto id=document().setParameter(name,parameterValue->text().trimmed());
        // 21a: a kept model text that cannot take the edit says why.
        QString why=id.isEmpty()?document().takeRefusal():QString();
        if(id.isEmpty() && why.isEmpty()) {
            ModelDocument candidate=document().model();
            bool found=false;
            for(auto &item:candidate.parameters) if(item.name==name) { item.value=parameterValue->text().trimmed(); found=true; }
            if(!found) candidate.parameters.append({newAuthorId(),name,parameterValue->text().trimmed(),false,{},{},{}});
            for(const auto &d:candidate.validate())
                if(d.severity==Diagnostic::Error && d.message.contains(name)) { why=d.message; break; }
            if(why.isEmpty()) why="enter a new name (letter or underscore first) or a changed value";
        }
        report(!id.isEmpty(),"Parameter "+name+" = "+parameterValue->text().trimmed(),why);
    });
    connect(setParameterFile,&QPushButton::clicked,this,[=] {
        const auto name=parameterName->text().trimmed();
        QString why;
        const auto id=document().setParameterFile(name,parameterFile->text().trimmed(),&why);
        if(id.isEmpty() && why.isEmpty()) why=document().takeRefusal();
        report(!id.isEmpty(),"Parameter "+name+" reads its values from "+parameterFile->text().trimmed(),why);
    });
    connect(removeParameter,&QPushButton::clicked,this,[=] {
        QString why; const bool ok=document().removeDeclaration(selectedParameter(),&why);
        report(ok,"Parameter removed",why);
    });
    connect(constraintFromBuilder,&QPushButton::clicked,this,[this] {
        if(shell->expressionPanel) constraintFormula->setText(shell->expressionPanel->builder.preservingSource());
    });
    connect(constraintToBuilder,&QPushButton::clicked,this,[this] {
        toBuilder(constraintFormula->text(),2);
    });
    connect(addConstraint,&QPushButton::clicked,this,[=] {
        QString why;
        const auto id=document().declareConstraint(constraintFormula->text(),constraintLabel->text(),flags(),&why);
        report(!id.isEmpty(),"Constraint declared",why);
        if(!id.isEmpty()) selectDeclaration(id);
    });
    connect(updateConstraint,&QPushButton::clicked,this,[=] {
        QString why;
        const auto id=selectedConstraint();
        const bool ok=!id.isEmpty() && document().updateConstraint(id,constraintFormula->text(),flags(),&why);
        report(ok,"Constraint updated",id.isEmpty()?"select a constraint row":why);
        if(ok) selectDeclaration(id);
    });
    connect(removeConstraint,&QPushButton::clicked,this,[=] {
        QString why; const bool ok=document().removeDeclaration(selectedConstraint(),&why);
        report(ok,"Constraint removed",why);
    });
    connect(componentFromBuilder,&QPushButton::clicked,this,[this] {
        const int axis=builderComponent->value()-1;
        if(shell->expressionPanel && axis>=0 && axis<components.size())
            components[axis]->setText(shell->expressionPanel->builder.preservingSource());
    });
    connect(componentToBuilder,&QPushButton::clicked,this,[this] {
        const int axis=builderComponent->value()-1;
        if(axis>=0 && axis<components.size()) toBuilder(components[axis]->text(),3);
    });
    connect(addBoundary,&QPushButton::clicked,this,[=] {
        QString why;
        const auto id=document().declareBoundary(boundaryParameters->value(),componentTexts(),
            boundaryLabel->text(),boundaryConvex->isChecked(),boundaryNonwall->isChecked(),&why);
        report(!id.isEmpty(),"Boundary declared",why);
        if(!id.isEmpty()) selectDeclaration(id);
    });
    connect(updateBoundary,&QPushButton::clicked,this,[=] {
        QString why; const auto id=selectedBoundary();
        const bool ok=!id.isEmpty() && document().updateBoundary(id,boundaryParameters->value(),
            componentTexts(),boundaryConvex->isChecked(),boundaryNonwall->isChecked(),&why);
        report(ok,"Boundary updated",id.isEmpty()?"select a boundary row":why);
        if(ok) selectDeclaration(id);
    });
    connect(removeBoundary,&QPushButton::clicked,this,[=] {
        QString why; const bool ok=document().removeDeclaration(selectedBoundary(),&why);
        report(ok,"Boundary removed",why);
    });
    connect(putOnConstraint,&QPushButton::clicked,this,[=] {
        QString why;
        const bool ok=document().assignConstraint(assignConstraint->currentData().toString(),true,&why);
        report(ok,"Selection put on constraint "+assignConstraint->currentText(),why);
    });
    connect(takeOffConstraint,&QPushButton::clicked,this,[=] {
        QString why;
        const bool ok=document().assignConstraint(assignConstraint->currentData().toString(),false,&why);
        report(ok,"Selection taken off constraint "+assignConstraint->currentText(),why);
    });
    connect(putOnBoundary,&QPushButton::clicked,this,[=] {
        QString why; QVector<QString> values;
        // Top-level commas separate parameters; commas inside atan2(...) do not.
        int depth=0; QString value;
        for(const QChar ch:boundaryValues->text()) {
            if(ch=='(') ++depth; else if(ch==')') --depth;
            if(ch==',' && depth==0) { values<<value.trimmed(); value.clear(); } else value+=ch;
        }
        if(!value.trimmed().isEmpty() || !values.isEmpty()) values<<value.trimmed();
        const bool ok=document().assignBoundary(assignBoundary->currentData().toString(),values,&why);
        report(ok,"Selection put on boundary "+assignBoundary->currentText(),why);
    });
    connect(releaseBoundary,&QPushButton::clicked,this,[=] {
        QString why; const bool ok=document().releaseBoundary(&why);
        report(ok,"Selection released from its boundary; vertices keep their exact point",why);
    });
    connect(fix,&QPushButton::clicked,this,[=] {
        QString why; const bool ok=document().setFixed(true,&why); report(ok,"Selection fixed",why);
    });
    connect(unfix,&QPushButton::clicked,this,[=] {
        QString why; const bool ok=document().setFixed(false,&why); report(ok,"Selection unfixed",why);
    });
    for(auto table:{parameterTable,constraintTable,boundaryTable})
        connect(table,&QTableWidget::itemSelectionChanged,this,[this,table] {
            if(refreshing) return;
            refreshing=true;
            for(auto other:{parameterTable,constraintTable,boundaryTable})
                if(other!=table && !currentId(table).isEmpty()) other->clearSelection();
            refreshing=false;
            // Never rebuild the tables from their own selection signal.
            loadSelectedIntoForms();
            refreshSourceMap();
        });
    rebuildComponents(3);
}

void DeclarationPanel::rebuildComponents(int dimension)
{
    if(components.size()==dimension) return;
    while(componentForm->rowCount()>0) componentForm->removeRow(0);
    components.clear();
    for(int axis=0;axis<dimension;++axis) {
        auto edit=new QLineEdit;
        edit->setObjectName("declBoundaryComponent"+QString::number(axis+1));
        edit->setPlaceholderText("x"+QString::number(axis+1)+" as a function of p1..pk");
        componentForm->addRow("x"+QString::number(axis+1)+":",edit);
        components<<edit;
    }
    builderComponent->setRange(1,dimension);
}

AuthorId DeclarationPanel::selectedConstraint() const { return currentId(constraintTable); }
AuthorId DeclarationPanel::selectedBoundary() const { return currentId(boundaryTable); }
AuthorId DeclarationPanel::selectedParameter() const { return currentId(parameterTable); }

void DeclarationPanel::selectDeclaration(const AuthorId &id)
{
    for(auto table:{parameterTable,constraintTable,boundaryTable})
        for(int row=0;row<table->rowCount();++row)
            if(table->item(row,0) && table->item(row,0)->data(IdRole).toString()==id) {
                table->selectRow(row);
                return;
            }
}

void DeclarationPanel::loadSelectedIntoForms()
{
    const auto &model=shell->authorDocument->model();
    if(const auto *item=model.constraint(selectedConstraint())) {
        constraintLabel->setText(item->sourceLabel); constraintFormula->setText(item->formula);
        nonnegative->setChecked(item->nonnegative); nonpositive->setChecked(item->nonpositive);
        global->setChecked(item->global); convex->setChecked(item->convex); nonwall->setChecked(item->nonwall);
    }
    if(const auto *item=model.boundary(selectedBoundary())) {
        boundaryLabel->setText(item->sourceLabel); boundaryParameters->setValue(item->parameterCount);
        boundaryConvex->setChecked(item->convex); boundaryNonwall->setChecked(item->nonwall);
        for(int axis=0;axis<components.size();++axis)
            components[axis]->setText(item->components.value(axis));
    }
    for(const auto &item:model.parameters) if(item.authorId==selectedParameter()) {
        parameterName->setText(item.name); parameterValue->setText(item.value);
        parameterFile->setText(item.valueFile);
    }
}

void DeclarationPanel::toBuilder(const QString &text,int context)
{
    auto *panel=shell->expressionPanel;
    if(!panel) { status->setText("Refused: the Expression builder is not open."); return; }
    panel->contextChoice->setCurrentIndex(context);
    panel->builder.reset(Authoring::Expressions::hole(),"Edit a declaration field");
    QList<Authoring::Diagnostic> found;
    const bool ok=panel->builder.importText(text,panel->context(),&found);
    panel->refresh();
    status->setText(ok?"The field is in the Expression builder; edit it there and use From builder, then Update.":
                       "Refused: the field does not read as one expression"+
                       (found.isEmpty()?QString():" ("+found.first().message+")")+".");
}

void DeclarationPanel::report(bool ok,const QString &done,const QString &why)
{
    shell->renderAuthor();
    status->setText(ok?done+" - one Author history entry; no engine was contacted.":
                       "Refused: "+why+". The author document is unchanged.");
}

void DeclarationPanel::refresh()
{
    if(!shell || !shell->authorDocument) return;
    const bool wasRefreshing=refreshing;
    refreshing=true;
    const auto &model=shell->authorDocument->model();
    const int n=model.settings.spaceDimension;
    rebuildComponents(n);
    space->setText(QString("Model space R^%1 (%2, coordinates x1..x%1). A constraint is a level set in "
        "that space; a boundary maps its own parameters p1..pk into it. Formulas are exact text: "
        "the engine alone evaluates them.")
        .arg(n).arg(model.settings.representation));

    const auto keepParameter=selectedParameter(),keepConstraint=selectedConstraint(),
               keepBoundary=selectedBoundary();
    auto assigned=[&](auto test) {
        int v=0,e=0,f=0;
        for(const auto &item:model.vertices) v+=test(item.properties);
        for(const auto &item:model.edges) e+=test(item.properties);
        for(const auto &item:model.facets) f+=test(item.properties);
        return QString("%1/%2/%3").arg(v).arg(e).arg(f);
    };
    parameterTable->setRowCount(model.parameters.size());
    for(int row=0;row<model.parameters.size();++row) {
        const auto &item=model.parameters[row];
        setRow(parameterTable,row,item.authorId,{item.name,item.valueFile.isEmpty()?item.value:
                   "values from file \""+item.valueFile+"\"",QString::number(row+1)});
    }
    // 21e: where the engine would open each parameter_file.
    QStringList files;
    for(const auto &item:model.parameters) if(!item.valueFile.isEmpty()) {
        const auto found=shell->engineFileResolution(item.valueFile,"parameter_file");
        files<<(found.path.isEmpty()?item.name+": not found - "+found.why:
                                     item.name+": "+QDir::toNativeSeparators(found.path));
    }
    parameterFileState->setText(files.isEmpty()?QString():"parameter_file: "+files.join("; ")+".");
    constraintTable->setRowCount(model.constraints.size());
    for(int row=0;row<model.constraints.size();++row) {
        const auto &item=model.constraints[row];
        setRow(constraintTable,row,item.authorId,{item.sourceLabel,item.formula,flagsText(item),
            model.constraintDomain(item),
            assigned([&](const ElementProperties &p) { return p.constraints.contains(item.authorId); })});
    }
    boundaryTable->setRowCount(model.boundaries.size());
    for(int row=0;row<model.boundaries.size();++row) {
        const auto &item=model.boundaries[row];
        QStringList functions;
        for(int axis=0;axis<item.components.size();++axis)
            functions<<"x"+QString::number(axis+1)+": "+item.components[axis];
        setRow(boundaryTable,row,item.authorId,{item.sourceLabel,
            "p1"+(item.parameterCount>1?"..p"+QString::number(item.parameterCount):QString()),
            functions.join(";  "),model.boundaryDomain(item),
            assigned([&](const ElementProperties &p) { return p.boundary==item.authorId; })});
    }
    for(const auto &id:{keepParameter,keepConstraint,keepBoundary}) if(!id.isEmpty()) selectDeclaration(id);

    auto fill=[](QComboBox *box,const QVector<QPair<QString,AuthorId>> &items) {
        const auto keep=box->currentData().toString();
        box->clear();
        for(const auto &item:items) box->addItem(item.first,item.second);
        const int index=box->findData(keep);
        if(index>=0) box->setCurrentIndex(index);
    };
    QVector<QPair<QString,AuthorId>> constraintItems,boundaryItems;
    for(const auto &item:model.constraints) constraintItems.append({item.sourceLabel+": "+item.formula,item.authorId});
    for(const auto &item:model.boundaries)
        boundaryItems.append({item.sourceLabel+" ("+QString::number(item.parameterCount)+" parameter"+
                              (item.parameterCount==1?"":"s")+")",item.authorId});
    fill(assignConstraint,constraintItems); fill(assignBoundary,boundaryItems);

    const auto &selected=shell->authorDocument->selection();
    QStringList domains;
    for(const auto &vertex:model.vertices) if(selected.vertices.contains(vertex.authorId))
        domains<<"vertex "+vertex.sourceLabel+": "+model.vertexDomain(vertex);
    for(const auto &edge:model.edges) if(selected.edges.contains(edge.authorId)) {
        const auto summary=model.propertySummary(edge.properties);
        domains<<"edge "+edge.sourceLabel+": "+(summary.isEmpty()?QString("free"):summary);
    }
    for(const auto &facet:model.facets) if(selected.facets.contains(facet.authorId)) {
        const auto summary=model.propertySummary(facet.properties);
        domains<<"facet "+facet.sourceLabel+": "+(summary.isEmpty()?QString("free"):summary);
    }
    selectionDomain->setText(domains.isEmpty()?QString("Nothing selected in the Author tables."):
        (domains.size()>6?domains.mid(0,6).join("; ")+QString("; ... (%1 elements)").arg(domains.size()):
                          domains.join("; ")));

    diagnostics->clear();
    QHash<AuthorId,QString> owners;
    for(const auto &item:model.parameters) owners.insert(item.authorId,"parameter "+item.name);
    for(const auto &item:model.constraints) owners.insert(item.authorId,"constraint "+item.sourceLabel);
    for(const auto &item:model.boundaries) owners.insert(item.authorId,"boundary "+item.sourceLabel);
    for(const auto &item:model.vertices) owners.insert(item.authorId,"vertex "+item.sourceLabel);
    for(const auto &item:model.edges) owners.insert(item.authorId,"edge "+item.sourceLabel);
    for(const auto &item:model.facets) owners.insert(item.authorId,"facet "+item.sourceLabel);
    for(const auto &d:model.validate()) {
        auto item=new QListWidgetItem((d.severity==Diagnostic::Error?"Error: ":"Warning: ")+d.message+
                                      "  ["+owners.value(d.authorId,"document")+", "+d.field+"]",diagnostics);
        item->setForeground(d.severity==Diagnostic::Error?QColor(190,30,30):QColor(150,100,0));
    }
    if(diagnostics->count()==0) diagnostics->addItem("No declaration or assignment problems.");

    refreshSourceMap();
    refreshing=wasRefreshing;
}

void DeclarationPanel::refreshSourceMap()
{
    const auto &model=shell->authorDocument->model();
    sourceMap->clear();
    AuthorId focus=selectedConstraint();
    if(focus.isEmpty()) focus=selectedBoundary();
    if(focus.isEmpty()) focus=selectedParameter();
    if(!focus.isEmpty()) {
        const auto emission=model.emitCanonical();
        auto add=[&](const GeneratedSpan &span) {
            if(span.authorId!=focus) return;
            sourceMap->addItem(QString("line %1  bytes %2-%3  %4:  %5").arg(span.line)
                .arg(span.byteBegin).arg(span.byteEnd).arg(roleText(span.role))
                .arg(QString::fromUtf8(emission.source.mid(span.byteBegin,span.byteEnd-span.byteBegin)).trimmed()));
        };
        for(const auto &span:emission.spans) add(span);
        for(const auto &span:emission.fields) add(span);
    }
}

void Shell::buildDeclarationPanel()
{
    if(declarationDock) return;
    declarationPanel=new DeclarationPanel(this);
    auto scroll=new QScrollArea;
    scroll->setWidgetResizable(true);
    scroll->setWidget(declarationPanel);
    declarationDock=new QDockWidget("Constraints and boundaries - author document",this);
    declarationDock->setObjectName("declarations");
    declarationDock->setWidget(scroll);
    addDockWidget(Qt::LeftDockWidgetArea,declarationDock);
    if(authorDock) tabifyDockWidget(authorDock,declarationDock);
    for(auto action:menuBar()->actions()) if(action->menu() && action->text()=="&Window")
        action->menu()->insertAction(action->menu()->actions().isEmpty()?nullptr:
                                     action->menu()->actions().first(),declarationDock->toggleViewAction());
    declarationDock->setVisible(false);
}
