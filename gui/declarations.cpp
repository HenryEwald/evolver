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
#include <QRegularExpression>
#include <QScrollArea>
#include <QSpinBox>
#include <QTableWidget>
#include <QVBoxLayout>
#include <functional>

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

QString arrayIndex(int flat,const QVector<int> &sizes)
{
    QStringList parts;
    for(int dimension=0;dimension<sizes.size();++dimension) {
        int stride=1;
        for(int k=dimension+1;k<sizes.size();++k) stride*=sizes[k];
        parts<<QString::number(stride>0?(flat/stride)%sizes[dimension]+1:1);
    }
    return "["+parts.join("][")+"]";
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

// 21j: "energy e1..e3, content c1..c3, content_rank 2".
QString integrandText(const DeclarationIntegrands &in)
{
    QStringList parts;
    auto range=[](const QString &letter,int count) {
        return letter+"1"+(count>1?".."+letter+QString::number(count):QString());
    };
    if(!in.energy.isEmpty()) parts<<"energy "+range("e",in.energy.size());
    if(!in.content.isEmpty()) parts<<"content "+range("c",in.content.size());
    if(!in.contentRank.trimmed().isEmpty()) parts<<"content_rank "+in.contentRank.trimmed();
    return parts.join(", ");
}

QString roleText(const QString &role)
{
    const auto kind=role.section(':',0,0),index=role.section(':',1);
    if(kind=="energy_formula") return "e"+QString::number(index.toInt()+1)+" formula";
    if(kind=="content_formula") return "c"+QString::number(index.toInt()+1)+" formula";
    if(kind=="energy" && !index.isEmpty()) return "e"+QString::number(index.toInt()+1)+" line";
    if(kind=="content" && !index.isEmpty()) return "c"+QString::number(index.toInt()+1)+" line";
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
    parameterTable=declarationTable("declParameterTable",{"Name","Exact value","Optimization","Declared"});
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
    // 21n: optimizing_parameter with its pdelta and pscale.
    auto optimizationRow=new QHBoxLayout;
    parameterOptimizing=new QCheckBox("Optimizing");
    parameterOptimizing->setObjectName("declParameterOptimizing");
    parameterOptimizing->setToolTip("optimizing_parameter: the iteration moves the value with the vertex coordinates, "
                                    "by a finite-difference gradient");
    parameterDelta=new QLineEdit; parameterDelta->setObjectName("declParameterDelta");
    parameterDelta->setAccessibleName("Parameter pdelta");
    parameterDelta->setPlaceholderText("engine default 0.0001");
    parameterDelta->setToolTip("pdelta: the parameter step of the finite-difference gradient (a constant expression)");
    parameterScale=new QLineEdit; parameterScale->setObjectName("declParameterScale");
    parameterScale->setAccessibleName("Parameter pscale");
    parameterScale->setPlaceholderText("engine default 1");
    parameterScale->setToolTip("pscale: multiplies the parameter's motion, matching it to the surface energy");
    setOptimization=new QPushButton("Set optimization"); setOptimization->setObjectName("declSetOptimization");
    ActionSpec optimizingSpec; optimizingSpec.manualFile="datafile.htm"; optimizingSpec.manualAnchor="optimizing_parameter";
    const auto optimizingUrl=Actions::manualUrl(optimizingSpec,Actions::documentationRoot());
    optimizationManual=new QPushButton("Manual"); optimizationManual->setObjectName("declOptimizationManual");
    optimizationManual->setProperty("manualUrl",optimizingUrl);
    optimizationManual->setEnabled(!optimizingUrl.isEmpty());
    optimizationManual->setToolTip(optimizingUrl.isEmpty()?QString("No local manual page found for datafile.htm")
                                                           :optimizingUrl);
    connect(optimizationManual,&QPushButton::clicked,this,[optimizingUrl] {
        if(!optimizingUrl.isEmpty()) QDesktopServices::openUrl(QUrl(optimizingUrl));
    });
    optimizationRow->addWidget(parameterOptimizing);
    optimizationRow->addWidget(new QLabel("pdelta:")); optimizationRow->addWidget(parameterDelta,1);
    optimizationRow->addWidget(new QLabel("pscale:")); optimizationRow->addWidget(parameterScale,1);
    optimizationRow->addWidget(setOptimization); optimizationRow->addWidget(optimizationManual);
    parameterLayout->addLayout(optimizationRow);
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

    // ---- 21m extra attributes ---------------------------------------------
    auto attributes=new QGroupBox("Extra attributes - values every element of one type holds");
    attributes->setObjectName("declAttributes");
    auto attributeLayout=new QVBoxLayout(attributes);
    attributeTable=declarationTable("declAttributeTable",{"Name","Element","Type","Sizes","Values given","Domain"});
    attributeLayout->addWidget(attributeTable);
    auto attributeRow=new QHBoxLayout;
    attributeElement=new QComboBox; attributeElement->setObjectName("declAttributeElement");
    attributeElement->setAccessibleName("Extra attribute element type");
    attributeElement->addItems({"vertex","edge","facet","body","facetedge"});
    attributeName=new QLineEdit; attributeName->setObjectName("declAttributeName");
    attributeName->setAccessibleName("Extra attribute name");
    attributeName->setPlaceholderText("name, e.g. ref_coord"); attributeName->setMaximumWidth(160);
    attributeType=new QComboBox; attributeType->setObjectName("declAttributeType");
    attributeType->setAccessibleName("Extra attribute datatype");
    attributeType->addItems(attributeDatatypes());
    attributeType->setToolTip("real holds any number; the integer types store the value converted (2.7 is 2)");
    attributeSizes=new QLineEdit; attributeSizes->setObjectName("declAttributeSizes");
    attributeSizes->setAccessibleName("Extra attribute array sizes");
    attributeSizes->setPlaceholderText("sizes: empty = one value, 3 = a vector, 3 2 = a 3 by 2 array");
    attributeRow->addWidget(new QLabel("Element:")); attributeRow->addWidget(attributeElement);
    attributeRow->addWidget(attributeName); attributeRow->addWidget(new QLabel("Type:"));
    attributeRow->addWidget(attributeType); attributeRow->addWidget(attributeSizes,1);
    attributeLayout->addLayout(attributeRow);
    auto attributeButtons=new QHBoxLayout;
    addAttribute=new QPushButton("Declare attribute"); addAttribute->setObjectName("declAddAttribute");
    updateAttribute=new QPushButton("Update selected"); updateAttribute->setObjectName("declUpdateAttribute");
    removeAttribute=new QPushButton("Remove selected"); removeAttribute->setObjectName("declRemoveAttribute");
    ActionSpec attributeHelp; attributeHelp.manualFile="datafile.htm"; attributeHelp.manualAnchor="extra decl";
    const auto attributeUrl=Actions::manualUrl(attributeHelp,Actions::documentationRoot());
    attributeManual=new QPushButton("Extra attribute manual"); attributeManual->setObjectName("declAttributeManual");
    attributeManual->setProperty("manualUrl",attributeUrl); attributeManual->setEnabled(!attributeUrl.isEmpty());
    attributeManual->setToolTip(attributeUrl.isEmpty()?QString("No local manual page found for datafile.htm"):attributeUrl);
    connect(attributeManual,&QPushButton::clicked,this,[attributeUrl] {
        if(!attributeUrl.isEmpty()) QDesktopServices::openUrl(QUrl(attributeUrl));
    });
    attributeButtons->addWidget(addAttribute); attributeButtons->addWidget(updateAttribute);
    attributeButtons->addWidget(removeAttribute); attributeButtons->addStretch();
    attributeButtons->addWidget(attributeManual);
    attributeLayout->addLayout(attributeButtons);
    attributeDomain=new QLabel; attributeDomain->setObjectName("declAttributeDomain"); attributeDomain->setWordWrap(true);
    attributeLayout->addWidget(attributeDomain);
    layout->addWidget(attributes);

    // Header arrays have one value per index tuple.  The grid writes nested
    // braces, while empty trailing cells remain omitted initializer values.
    auto arrays=new QGroupBox("Header arrays - global values available when the model loads");
    auto arraysLayout=new QVBoxLayout(arrays);
    headerArrayTable=declarationTable("declHeaderArrayTable",{"Name","Type","Dimensions","Initializer"});
    arraysLayout->addWidget(headerArrayTable);
    auto headerRow=new QHBoxLayout;
    headerName=new QLineEdit; headerName->setObjectName("declHeaderArrayName");
    headerName->setPlaceholderText("array name");
    headerType=new QComboBox; headerType->setObjectName("declHeaderArrayType");
    headerType->addItems({"real","integer"});
    headerSizes=new QLineEdit; headerSizes->setObjectName("declHeaderArraySizes");
    headerSizes->setPlaceholderText("dimensions, e.g. 2 3");
    headerShape=new QPushButton("Make value grid"); headerShape->setObjectName("declHeaderArrayShape");
    headerRow->addWidget(headerName); headerRow->addWidget(headerType);
    headerRow->addWidget(headerSizes); headerRow->addWidget(headerShape);
    arraysLayout->addLayout(headerRow);
    headerValues=new QTableWidget; headerValues->setObjectName("declHeaderArrayValues");
    headerValues->setColumnCount(2); headerValues->setHorizontalHeaderLabels({"Index (starts at 1)","Value (blank = 0)"});
    headerValues->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    headerValues->setMinimumHeight(120); arraysLayout->addWidget(headerValues);
    auto headerButtons=new QHBoxLayout;
    addHeaderArray=new QPushButton("Declare array"); addHeaderArray->setObjectName("declAddHeaderArray");
    updateHeaderArray=new QPushButton("Update selected"); updateHeaderArray->setObjectName("declUpdateHeaderArray");
    removeHeaderArray=new QPushButton("Remove selected"); removeHeaderArray->setObjectName("declRemoveHeaderArray");
    ActionSpec arrayHelp; arrayHelp.manualFile="syntax.htm"; arrayHelp.manualAnchor="arrays";
    const auto arrayUrl=Actions::manualUrl(arrayHelp,Actions::documentationRoot());
    headerArrayManual=new QPushButton("Array manual"); headerArrayManual->setObjectName("declHeaderArrayManual");
    headerArrayManual->setProperty("manualUrl",arrayUrl); headerArrayManual->setEnabled(!arrayUrl.isEmpty());
    connect(headerArrayManual,&QPushButton::clicked,this,[arrayUrl] {
        if(!arrayUrl.isEmpty()) QDesktopServices::openUrl(QUrl(arrayUrl));
    });
    headerButtons->addWidget(addHeaderArray); headerButtons->addWidget(updateHeaderArray);
    headerButtons->addWidget(removeHeaderArray); headerButtons->addStretch(); headerButtons->addWidget(headerArrayManual);
    arraysLayout->addLayout(headerButtons);
    layout->addWidget(arrays);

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

    // ---- 21j energy and content integrands --------------------------------
    auto integrands=new QGroupBox("Energy and content integrands of the selected constraint or boundary");
    integrands->setObjectName("declIntegrands");
    auto integrandLayout=new QVBoxLayout(integrands);
    integrandTarget=new QLabel; integrandTarget->setObjectName("declIntegrandTarget");
    integrandTarget->setWordWrap(true);
    integrandDomain=new QLabel; integrandDomain->setObjectName("declIntegrandDomain");
    integrandDomain->setWordWrap(true);
    integrandLayout->addWidget(integrandTarget); integrandLayout->addWidget(integrandDomain);
    hasEnergy=new QCheckBox("Energy integrand (e1..eK), added to the total energy");
    hasEnergy->setObjectName("declHasEnergy");
    energyForm=new QFormLayout;
    hasContent=new QCheckBox("Content integrand (c1..cK), added to the volume of bodies on its edges");
    hasContent->setObjectName("declHasContent");
    contentForm=new QFormLayout;
    integrandLayout->addWidget(hasEnergy); integrandLayout->addLayout(energyForm);
    integrandLayout->addWidget(hasContent); integrandLayout->addLayout(contentForm);
    auto rankRow=new QHBoxLayout;
    contentRank=new QLineEdit; contentRank->setObjectName("declContentRank");
    contentRank->setPlaceholderText("content_rank (constant; empty = 0)");
    contentRank->setAccessibleName("Content rank");
    contentRank->setToolTip("content_rank: where two constraints with content meet, the content of the one with the "
                            "higher rank counts on a positively oriented facet (src/lexinit2.c); the engine truncates "
                            "it to an integer");
    partnerHitting=new QCheckBox("partner_hitting (boundary)"); partnerHitting->setObjectName("declPartnerHitting");
    partnerHitting->setToolTip("partner_hitting: a boundary flag read with convex and nonwall, used with the "
                               "hit_partner vertex attribute");
    rankRow->addWidget(new QLabel("content_rank:")); rankRow->addWidget(contentRank,1);
    rankRow->addWidget(partnerHitting);
    integrandLayout->addLayout(rankRow);
    auto integrandBuilderRow=new QHBoxLayout;
    integrandComponent=new QComboBox; integrandComponent->setObjectName("declIntegrandComponent");
    integrandComponent->setAccessibleName("Integrand component");
    integrandToBuilder=new QPushButton("Component to builder"); integrandToBuilder->setObjectName("declIntegrandToBuilder");
    integrandToBuilder->setToolTip("Edit the chosen component as a tree in the Expression builder (checked as an "
                                   "integrand over x1..xN)");
    integrandFromBuilder=new QPushButton("Component from builder"); integrandFromBuilder->setObjectName("declIntegrandFromBuilder");
    integrandFromBuilder->setToolTip("Put the Expression builder's expression in the chosen component");
    setIntegrands=new QPushButton("Set integrands"); setIntegrands->setObjectName("declSetIntegrands");
    integrandManual=new QPushButton("Integrand manual"); integrandManual->setObjectName("declIntegrandManual");
    integrandBuilderRow->addWidget(integrandComponent); integrandBuilderRow->addWidget(integrandToBuilder);
    integrandBuilderRow->addWidget(integrandFromBuilder); integrandBuilderRow->addStretch();
    integrandBuilderRow->addWidget(setIntegrands); integrandBuilderRow->addWidget(integrandManual);
    integrandLayout->addLayout(integrandBuilderRow);
    layout->addWidget(integrands);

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
    connect(setOptimization,&QPushButton::clicked,this,[=] {
        const auto id=selectedParameter();
        QString why;
        const bool ok=!id.isEmpty() && document().setParameterOptimization(id,parameterOptimizing->isChecked(),
            parameterDelta->text(),parameterScale->text(),&why);
        report(ok,parameterName->text().trimmed()+(parameterOptimizing->isChecked()?" is optimizing":" is fixed"),
               id.isEmpty()?"select a parameter row":why);
        if(ok) selectDeclaration(id);
    });
    connect(setParameterFile,&QPushButton::clicked,this,[=] {
        const auto name=parameterName->text().trimmed();
        QString why;
        const auto id=document().setParameterFile(name,parameterFile->text().trimmed(),&why);
        if(id.isEmpty() && why.isEmpty()) why=document().takeRefusal();
        report(!id.isEmpty(),"Parameter "+name+" reads its values from "+parameterFile->text().trimmed(),why);
    });
    // ---- 21m extra attribute gestures -------------------------------------
    connect(addAttribute,&QPushButton::clicked,this,[=] {
        QString why;
        const auto value=attributeFromForm(&why);
        const auto id=value?document().declareAttribute(*value,&why):AuthorId();
        report(!id.isEmpty(),"Extra attribute "+attributeName->text().trimmed()+" declared",why);
        if(!id.isEmpty()) selectDeclaration(id);
    });
    connect(updateAttribute,&QPushButton::clicked,this,[=] {
        QString why;
        const auto id=selectedAttribute();
        const auto value=attributeFromForm(&why);
        const bool ok=!id.isEmpty() && value && document().updateAttribute(id,*value,&why);
        report(ok,"Extra attribute updated",id.isEmpty()?"select an extra attribute row":why);
        if(ok) selectDeclaration(id);
    });
    connect(removeAttribute,&QPushButton::clicked,this,[=] {
        QString why;
        const auto id=selectedAttribute();
        const bool ok=!id.isEmpty() && document().removeAttribute(id,&why);
        report(ok,"Extra attribute removed",id.isEmpty()?"select an extra attribute row":why);
    });
    connect(attributeTable,&QTableWidget::itemSelectionChanged,this,[this] {
        if(refreshing) return;
        const auto *item=shell->authorDocument?shell->authorDocument->model().attribute(selectedAttribute()):nullptr;
        if(!item) return;
        attributeElement->setCurrentText(item->element);
        attributeName->setText(item->name);
        attributeType->setCurrentText(item->type);
        QStringList sizes;
        for(const int size: item->sizes) sizes<<QString::number(size);
        attributeSizes->setText(sizes.join(' '));
        attributeDomain->setText(shell->authorDocument->model().attributeDomain(*item));
    });
    connect(headerShape,&QPushButton::clicked,this,[this] {
        const auto words=headerSizes->text().split(QRegularExpression("[\\s,xX\\[\\]]+"),Qt::SkipEmptyParts);
        int total=1; bool ok=!words.isEmpty() && words.size()<=8;
        QVector<int> sizes;
        for(const auto &word:words) { bool valid=false; const int n=word.toInt(&valid);
            ok&=valid && n>=0 && total<=4096/qMax(1,n); total*=qMax(0,n); sizes.append(n); }
        if(!ok) { report(false,{},"Give 1 to 8 dimensions with at most 4096 cells"); return; }
        const int old=headerValues->rowCount(); headerValues->setRowCount(total);
        for(int row=0;row<total;++row) {
            headerValues->setItem(row,0,new QTableWidgetItem(arrayIndex(row,sizes)));
            headerValues->item(row,0)->setFlags(Qt::ItemIsEnabled);
            if(row>=old || !headerValues->item(row,1)) headerValues->setItem(row,1,new QTableWidgetItem);
        }
    });
    connect(addHeaderArray,&QPushButton::clicked,this,[=] {
        QString why; const auto value=headerArrayFromForm(&why);
        const auto id=value?document().declareHeaderArray(*value,&why):AuthorId();
        report(!id.isEmpty(),"Header array declared",why);
        if(!id.isEmpty()) selectDeclaration(id);
    });
    connect(updateHeaderArray,&QPushButton::clicked,this,[=] {
        QString why; const auto id=selectedHeaderArray(); const auto value=headerArrayFromForm(&why);
        const bool ok=!id.isEmpty() && value && document().updateHeaderArray(id,*value,&why);
        report(ok,"Header array updated",id.isEmpty()?"select a header array row":why);
        if(ok) selectDeclaration(id);
    });
    connect(removeHeaderArray,&QPushButton::clicked,this,[=] {
        QString why; const auto id=selectedHeaderArray();
        const bool ok=!id.isEmpty() && document().removeHeaderArray(id,&why);
        report(ok,"Header array removed",id.isEmpty()?"select a header array row":why);
    });
    connect(headerArrayTable,&QTableWidget::itemSelectionChanged,this,[this] {
        if(refreshing || !shell->authorDocument) return;
        const auto *item=shell->authorDocument->model().headerArray(selectedHeaderArray());
        if(!item) return;
        headerName->setText(item->name); headerType->setCurrentText(item->type);
        QStringList sizes; for(const int n:item->sizes) sizes<<QString::number(n);
        headerSizes->setText(sizes.join(' '));
        const auto entries=parseAttributeInitializer(item->initializer,item->sizes).entries;
        headerValues->setRowCount(entries.size());
        for(int row=0;row<entries.size();++row) {
        headerValues->setItem(row,0,new QTableWidgetItem(arrayIndex(row,item->sizes)));
            headerValues->item(row,0)->setFlags(Qt::ItemIsEnabled);
            headerValues->setItem(row,1,new QTableWidgetItem(entries[row]));
        }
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
    // ---- 21j integrand gestures ---------------------------------------------
    connect(hasEnergy,&QCheckBox::toggled,this,[this](bool on) { for(auto edit:energyEdits) edit->setEnabled(on); });
    connect(hasContent,&QCheckBox::toggled,this,[this](bool on) { for(auto edit:contentEdits) edit->setEnabled(on); });
    connect(integrandToBuilder,&QPushButton::clicked,this,[this] {
        if(auto *edit=integrandEdit(integrandComponent->currentIndex())) toBuilder(edit->text(),4);
    });
    connect(integrandFromBuilder,&QPushButton::clicked,this,[this] {
        const int index=integrandComponent->currentIndex();
        auto *edit=integrandEdit(index);
        if(!edit || !shell->expressionPanel) return;
        edit->setText(shell->expressionPanel->builder.preservingSource());
        (index<energyEdits.size()?hasEnergy:hasContent)->setChecked(true);
        status->setText("The builder's expression is in "+integrandComponent->currentText()+"; use Set integrands.");
    });
    connect(setIntegrands,&QPushButton::clicked,this,[=] {
        const auto id=integrandOwner();
        DeclarationIntegrands value;
        if(hasEnergy->isChecked()) for(auto edit:energyEdits) value.energy<<edit->text();
        if(hasContent->isChecked()) for(auto edit:contentEdits) value.content<<edit->text();
        value.contentRank=contentRank->text();
        QString why;
        const bool ok=!id.isEmpty() && document().setIntegrands(id,value,
            partnerHitting->isEnabled() && partnerHitting->isChecked(),&why);
        report(ok,"Integrands set",id.isEmpty()?"select a constraint or boundary row":why);
        if(ok) selectDeclaration(id);
    });
    connect(integrandManual,&QPushButton::clicked,this,[this] {
        const auto url=integrandManual->property("manualUrl").toString();
        if(!url.isEmpty()) QDesktopServices::openUrl(QUrl(url));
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

void DeclarationPanel::rebuildIntegrands(int count)
{
    if(energyEdits.size()==count) return;
    auto rebuild=[&](QFormLayout *form,QVector<QLineEdit *> &edits,const QString &letter,QCheckBox *box) {
        while(form->rowCount()>0) form->removeRow(0);
        edits.clear();
        for(int k=0;k<count;++k) {
            auto edit=new QLineEdit;
            const auto name=letter+QString::number(k+1);
            edit->setObjectName("declIntegrand"+name);
            edit->setAccessibleName("Integrand component "+name);
            edit->setPlaceholderText(name+" over the coordinates x1..xN");
            edit->setEnabled(box->isChecked());
            form->addRow(name+":",edit);
            edits<<edit;
        }
    };
    rebuild(energyForm,energyEdits,"e",hasEnergy);
    rebuild(contentForm,contentEdits,"c",hasContent);
    integrandComponent->clear();
    for(int k=0;k<count;++k) integrandComponent->addItem("e"+QString::number(k+1));
    for(int k=0;k<count;++k) integrandComponent->addItem("c"+QString::number(k+1));
}

QLineEdit *DeclarationPanel::integrandEdit(int index) const
{
    if(index<0) return nullptr;
    if(index<energyEdits.size()) return energyEdits[index];
    index-=energyEdits.size();
    return index<contentEdits.size()?contentEdits[index]:nullptr;
}

AuthorId DeclarationPanel::integrandOwner() const
{
    const auto constraint=selectedConstraint();
    return constraint.isEmpty()?selectedBoundary():constraint;
}

void DeclarationPanel::loadIntegrands(bool force)
{
    const auto &model=shell->authorDocument->model();
    const auto id=integrandOwner();
    const auto *in=model.integrands(id);
    const auto *constraint=model.constraint(id);
    const auto *boundary=model.boundary(id);
    int count=model.integrandComponents();
    if(in) count=qMax(count,qMax(in->energy.size(),in->content.size()));
    const std::optional<DeclarationIntegrands> stored=in?std::optional<DeclarationIntegrands>(*in):std::nullopt;
    const bool partner=boundary && boundary->partnerHitting;
    if(!force && id==loadedOwner && stored==loadedIntegrands && partner==loadedPartner && count==loadedComponents)
        return;
    loadedOwner=id; loadedIntegrands=stored; loadedPartner=partner; loadedComponents=count;
    rebuildIntegrands(qMax(1,count));
    const QString name=constraint?"constraint "+constraint->sourceLabel:boundary?"boundary "+boundary->sourceLabel:QString();
    integrandTarget->setText(name.isEmpty()?QString("Select a constraint or boundary row to edit its integrands."):
        "Editing "+name+": each component is an expression over x1..x"+
        QString::number(model.settings.spaceDimension)+" (not p1..pk); "+
        QString::number(model.integrandComponents())+" component(s) in this model.");
    integrandDomain->setText(in?model.integrandDomain(*in):QString());
    hasEnergy->setChecked(in && !in->energy.isEmpty());
    hasContent->setChecked(in && !in->content.isEmpty());
    for(int k=0;k<energyEdits.size();++k) energyEdits[k]->setText(in?in->energy.value(k):QString());
    for(int k=0;k<contentEdits.size();++k) contentEdits[k]->setText(in?in->content.value(k):QString());
    contentRank->setText(in?in->contentRank:QString());
    partnerHitting->setEnabled(boundary!=nullptr);
    partnerHitting->setChecked(boundary && boundary->partnerHitting);
    for(auto widget:std::initializer_list<QWidget *>{hasEnergy,hasContent,contentRank,integrandComponent,
                                                     integrandToBuilder,integrandFromBuilder,setIntegrands})
        widget->setEnabled(in!=nullptr);
    // The manual's declaration section for the owner's kind.
    ActionSpec manual; manual.manualFile="datafile.htm";
    manual.manualAnchor=boundary?"boundary decl":"constraint decl";
    const auto url=Actions::manualUrl(manual,Actions::documentationRoot());
    integrandManual->setProperty("manualUrl",url);
    integrandManual->setEnabled(!url.isEmpty());
}

AuthorId DeclarationPanel::selectedConstraint() const { return currentId(constraintTable); }
AuthorId DeclarationPanel::selectedBoundary() const { return currentId(boundaryTable); }
AuthorId DeclarationPanel::selectedParameter() const { return currentId(parameterTable); }
AuthorId DeclarationPanel::selectedAttribute() const { return currentId(attributeTable); }
AuthorId DeclarationPanel::selectedHeaderArray() const { return currentId(headerArrayTable); }

std::optional<HeaderArray> DeclarationPanel::headerArrayFromForm(QString *why) const
{
    HeaderArray value; value.name=headerName->text().trimmed(); value.type=headerType->currentText();
    const auto words=headerSizes->text().split(QRegularExpression("[\\s,xX\\[\\]]+"),Qt::SkipEmptyParts);
    int total=1;
    if(words.isEmpty() || words.size()>8) { if(why) *why="Give 1 to 8 dimensions"; return std::nullopt; }
    for(const auto &word:words) {
        bool ok=false; const int n=word.toInt(&ok);
        if(!ok || n<0 || total>4096/qMax(1,n)) {
            if(why) *why="Sizes must be nonnegative integers with at most 4096 cells";
            return std::nullopt;
        }
        value.sizes.append(n); total*=n;
    }
    if(headerValues->rowCount()!=total) {
        if(why) *why="Click Make value grid after setting the dimensions";
        return std::nullopt;
    }
    QVector<QString> entries;
    for(int row=0;row<total;++row) entries.append(headerValues->item(row,1)?
        headerValues->item(row,1)->text().trimmed():QString());
    // Trim only trailing empty cells in each brace group.  Interior blank
    // cells become explicit zero, since a comma cannot skip an array entry.
    std::function<QString(int,int)> group=[&](int depth,int base) -> QString {
        int stride=1; for(int k=depth+1;k<value.sizes.size();++k) stride*=value.sizes[k];
        QStringList parts;
        for(int i=0;i<value.sizes[depth];++i) {
            const auto part=depth==value.sizes.size()-1?entries.value(base+i):
                group(depth+1,base+i*stride);
            parts<<part;
        }
        while(!parts.isEmpty() && (parts.last().isEmpty() || parts.last()=="{}")) parts.removeLast();
        for(auto &part:parts) if(part.isEmpty() || part=="{}")
            part=depth==value.sizes.size()-1?"0":
                attributeInitializerText(value.sizes.mid(depth+1),QVector<QString>(stride));
        return "{"+parts.join(", ")+"}";
    };
    value.initializer=group(0,0);
    return value;
}

std::optional<ExtraAttribute> DeclarationPanel::attributeFromForm(QString *why) const
{
    ExtraAttribute value;
    value.element=attributeElement->currentText();
    value.name=attributeName->text().trimmed();
    value.type=attributeType->currentText();
    // Sizes are whole numbers separated by spaces, commas or x ("3 2", "3x2").
    const auto words=attributeSizes->text().split(QRegularExpression("[\\s,xX\\[\\]]+"),Qt::SkipEmptyParts);
    for(const auto &word: words) {
        bool ok=false; const int size=word.toInt(&ok);
        if(!ok || size<0) {
            if(why) *why="the sizes '"+attributeSizes->text()+"' are not whole numbers of at least 0, one per "
                         "dimension (the reader takes integer literals only, engine error 1069)";
            return std::nullopt;
        }
        value.sizes.append(size);
    }
    return value;
}

void DeclarationPanel::selectDeclaration(const AuthorId &id)
{
    for(auto table:{parameterTable,attributeTable,headerArrayTable,constraintTable,boundaryTable})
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
        parameterOptimizing->setChecked(item.optimizing);
        parameterDelta->setText(item.delta); parameterScale->setText(item.scale);
    }
    loadIntegrands(true);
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
               keepBoundary=selectedBoundary(),keepAttribute=selectedAttribute(),
               keepHeaderArray=selectedHeaderArray();
    // 21m: extra attribute declarations and how many elements give a value.
    attributeTable->setRowCount(model.attributes.size());
    for(int row=0;row<model.attributes.size();++row) {
        const auto &item=model.attributes[row];
        setRow(attributeTable,row,item.authorId,{item.name,item.element,item.type,
            item.sizes.isEmpty()?QString("scalar"):attributeSizesText(item.sizes),
            QString::number(model.attributeUses(item.authorId).size()),model.attributeDomain(item)});
    }
    if(const auto *item=model.attribute(keepAttribute)) attributeDomain->setText(model.attributeDomain(*item));
    else attributeDomain->setText(model.attributes.isEmpty()?QString("No extra attributes. Declare one to give "
        "every element of a type its own value (vector, matrix or number); set values in the Author dock."):
        QString());
    headerArrayTable->setRowCount(model.headerArrays.size());
    for(int row=0;row<model.headerArrays.size();++row) {
        const auto &item=model.headerArrays[row];
        setRow(headerArrayTable,row,item.authorId,{item.name,item.type,attributeSizesText(item.sizes),
            item.initializer});
    }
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
                   "values from file \""+item.valueFile+"\"",model.optimizationText(item),QString::number(row+1)});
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
        const auto withIntegrands=integrandText(item.integrands);
        setRow(constraintTable,row,item.authorId,{item.sourceLabel,item.formula,
            flagsText(item)+(withIntegrands.isEmpty()?QString():"; "+withIntegrands),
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
            functions.join(";  ")+(integrandText(item.integrands).isEmpty()?QString():
                                   ";  "+integrandText(item.integrands)+(item.partnerHitting?", partner_hitting":"")),
            model.boundaryDomain(item),
            assigned([&](const ElementProperties &p) { return p.boundary==item.authorId; })});
    }
    for(const auto &id:{keepParameter,keepAttribute,keepHeaderArray,keepConstraint,keepBoundary})
        if(!id.isEmpty()) selectDeclaration(id);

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
    for(const auto &item:model.attributes) owners.insert(item.authorId,"extra attribute "+item.name);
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

    loadIntegrands();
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
