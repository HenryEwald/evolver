#include "expressions.h"
#include "declarations.h"
#include "programs.h"
#include "quantities.h"
#include "shell.h"
#include "authoring/editordocument.h"
#include "actions.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDesktopServices>
#include <QIcon>
#include <QPixmap>
#include <QUrl>
#include <QDockWidget>
#include <QFormLayout>
#include <QGridLayout>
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
#include <QSpinBox>
#include <QTableWidget>
#include <QTreeWidget>
#include <QVBoxLayout>

#include <algorithm>

using namespace Authoring;
using namespace Authoring::Expressions;

namespace {

constexpr int PathRole=Qt::UserRole+1;
constexpr int KeyRole=Qt::UserRole+2;
constexpr int ManualRole=Qt::UserRole+3;   // 21f: local manual URL of a picker entry

QString kindName(const Expr &e)
{
    const auto kind=e.kind;
    switch(kind) {
    case Kind::Hole: return "empty operand";
    case Kind::Number: return "number";
    case Kind::String: return "string";
    case Kind::Constant: return "constant";
    case Kind::Symbol: return "symbol";
    case Kind::InternalVariable: return "internal variable";
    case Kind::Attribute: return "attribute";
    case Kind::Unary: return "unary";
    case Kind::Binary: return "operator";
    case Kind::Conditional: return "conditional";
    case Kind::Call: return "function";
    case Kind::Aggregate: return "aggregate";
    case Kind::Opaque: return "opaque (not converted)";
    case Kind::FunctionCall: return "user function";
    case Kind::ArrayElement: return "array element";
    case Kind::Special: return userFunctionNumber(e.text)>=0?"user function (build)":"special function";
    case Kind::ArrayName: return "whole array";
    case Kind::StringExpr: return e.text=="concat"?"adjacent texts":e.text=="sprintf"?"sprintf text":"string keyword";
    case Kind::StringVariable: return "string variable";
    case Kind::ElementRef: return "element";
    case Kind::IndexedAttribute: return "indexed attribute";
    case Kind::QuantityValue:
        return e.text=="pdelta" || e.text=="pscale"?"parameter attribute":
               e.generator.isEmpty()?"quantity value":"quantity total";
    }
    return QString();
}

QString nodeLabel(const Expr &e)
{
    switch(e.kind) {
    case Kind::Hole: return QString::fromUtf8("□ empty - choose a value");
    case Kind::Number: {
        QString label=e.text+"  ("+e.numberClass+" literal, exact";
        if(significantDigits(e.text)>17) label+="; more digits than binary64 - engine REAL decides";
        return label+")";
    }
    case Kind::Attribute:
        if(!e.children.isEmpty() && e.children[0].kind==Kind::ElementRef) return "(element)."+e.text;
        if(!e.element.isEmpty()) return e.element+"[index]."+e.text;
        return (e.qualifier.isEmpty()?QString():e.qualifier+".")+e.text;
    // 21i: element paths, indexed attributes and quantity values.
    case Kind::ElementRef: {
        const auto word=e.spelling.isEmpty()?e.element:e.spelling;
        if(e.text=="name") return e.qualifier+"  element name"+(e.element.isEmpty()?QString():" ("+e.element+")");
        if(e.text=="indexed") return word+"[index]";
        return "(element)."+word+"[index]  subelement";
    }
    case Kind::IndexedAttribute: return "attribute[index]";
    case Kind::QuantityValue:
        if(!e.generator.isEmpty()) return e.generator+" "+e.qualifier;
        return e.qualifier+"."+(e.spelling.isEmpty()?e.text:e.spelling);
    case Kind::Aggregate:
        return e.text+" over "+e.generator+(e.binding.isEmpty()?"":" "+e.binding)+
               (e.hasPredicate?" where ...":"");
    case Kind::Conditional: return "if ? then : else";
    case Kind::Opaque: return e.text+"  [coverage "+e.coverageId+"]";
    case Kind::FunctionCall: return e.text+"( ... )  user function";
    case Kind::ArrayElement: return e.text+"[ ... ]  array element";
    case Kind::ArrayName: return e.text+"  whole array";
    case Kind::StringExpr:
        if(e.text=="concat") return "texts joined";
        if(e.text=="sprintf") return (e.spelling.isEmpty()?e.text:e.spelling)+"  format, values";
        return (e.spelling.isEmpty()?e.text:e.spelling)+"  text";
    case Kind::StringVariable: return e.text+"  string variable";
    case Kind::Special:
        if(userFunctionNumber(e.text)>=0) return e.text+"  user function of x, y, z";
        if(e.text=="valid_element") return (e.spelling.isEmpty()?e.text:e.spelling)+"( "+
                                           (e.generator.isEmpty()?e.element:e.generator)+"[index] )";
        if(e.text=="dot_product") return "a "+(e.spelling.isEmpty()?e.text:e.spelling)+" b";
        return (e.spelling.isEmpty()?e.text:e.spelling)+"( ... )";
    default: return e.spelling.isEmpty()?e.text:e.spelling;
    }
}

void addItem(QTreeWidgetItem *parent,QTreeWidget *tree,const Expr &e,const Path &path,
             const Path &selected,QTreeWidgetItem **selectedItem)
{
    auto item=parent?new QTreeWidgetItem(parent):new QTreeWidgetItem(tree);
    item->setText(0,nodeLabel(e));
    item->setText(1,kindName(e));
    item->setText(2,typeName(typeOf(e)));
    QVariantList encoded; for(int index: path) encoded<<index;
    item->setData(0,PathRole,encoded);
    if(e.kind==Kind::Hole) item->setForeground(0,QColor(200,40,40));
    if(e.kind==Kind::Opaque) item->setForeground(0,QColor(150,100,0));
    if(path==selected) *selectedItem=item;
    QStringList roles;
    if(e.kind==Kind::Conditional) roles={"test","then","else"};
    if(e.kind==Kind::Aggregate) {
        roles={"expression"};
        if(e.hasPredicate) roles<<"where";
        if(e.hasOrigin) roles<<"of";   // 21v: the element it runs through
    }
    if(e.kind==Kind::Attribute && !e.children.isEmpty() && e.children[0].kind==Kind::ElementRef) roles={"of"};
    else if(e.kind==Kind::Attribute && !e.element.isEmpty()) roles={"index"};
    if(e.kind==Kind::ElementRef) roles=e.text=="sub"?QStringList{"of","index"}:QStringList{"index"};
    if(e.kind==Kind::IndexedAttribute)
        for(int i=0;i<e.children.size();++i) roles<<(i==0?QString("attribute"):"index "+QString::number(i));
    if(e.kind==Kind::ArrayElement) for(int i=0;i<e.children.size();++i) roles<<"index "+QString::number(i+1);
    if(e.kind==Kind::FunctionCall) for(int i=0;i<e.children.size();++i) roles<<"argument "+QString::number(i+1);
    // 21h: sprintf's format and values, and the joined texts.
    if(e.kind==Kind::StringExpr && e.text=="sprintf")
        for(int i=0;i<e.children.size();++i) roles<<(i==0?QString("format"):"value "+QString::number(i));
    if(e.kind==Kind::StringExpr && e.text=="concat")
        for(int i=0;i<e.children.size();++i) roles<<"text "+QString::number(i+1);
    // 21g: each special operand is named by its role.
    if(e.kind==Kind::Special) {
        if(e.text=="dot_product") roles={"left array","right array"};
        else if(e.text=="matrix_inverse") roles={"array","inverse stored in"};
        else if(e.text=="valid_element") roles={"index"};
        else if(const auto *info=findSpecial(e.text)) for(const auto &kind: info->operands)
            roles<<(kind=="sized"?QString("array or string"):kind=="string"?QString("quoted name"):kind);
    }
    for(int i=0;i<e.children.size();++i) {
        auto childPath=path; childPath.append(i);
        addItem(item,tree,e.children[i],childPath,selected,selectedItem);
        if(i<roles.size()) item->child(i)->setText(0,roles[i]+": "+item->child(i)->text(0));
    }
    item->setExpanded(true);
}

} // namespace

ExpressionPanel::ExpressionPanel(Shell *owner,QWidget *parent):QWidget(parent),shell(owner)
{
    setObjectName("expressionPanel");
    auto layout=new QVBoxLayout(this);

    formula=new QLabel; formula->setObjectName("expressionFormula");
    formula->setTextInteractionFlags(Qt::TextSelectableByMouse);
    QFont big=formula->font(); big.setPointSizeF(big.pointSizeF()*1.4); formula->setFont(big);
    formula->setAccessibleName("Formula display");
    source=new QLineEdit; source->setObjectName("expressionSource"); source->setReadOnly(true);
    source->setAccessibleName("Generated Evolver expression source");
    auto views=new QFormLayout;
    views->addRow("Formula:",formula);
    views->addRow("Evolver source:",source);
    contextChoice=new QComboBox; contextChoice->setObjectName("expressionContext");
    contextChoice->addItems({"Command expression","Datafile value","Constraint formula",
                             "Boundary coordinate function","Method integrand",
                             "Quantity function"});   // 21p: a compound quantity's function
    views->addRow("Checked as:",contextChoice);
    layout->addLayout(views);

    tree=new QTreeWidget; tree->setObjectName("expressionTree");
    tree->setColumnCount(3); tree->setHeaderLabels({"Node","Kind","Type"});
    tree->header()->setSectionResizeMode(0,QHeaderView::Stretch);
    tree->setAccessibleName("Expression tree; select the node a gesture applies to");
    layout->addWidget(tree,2);

    auto pickerBox=new QGroupBox("Symbols and functions");
    auto pickerLayout=new QVBoxLayout(pickerBox);
    filter=new QLineEdit; filter->setObjectName("expressionPickerFilter");
    filter->setPlaceholderText("Filter: sqrt, area, pi, vertex_count ...");
    picker=new QListWidget; picker->setObjectName("expressionPicker");
    auto pickerButtons=new QHBoxLayout;
    insert=new QPushButton("Insert at selection"); insert->setObjectName("expressionInsert");
    elementChoice=new QComboBox; elementChoice->setObjectName("expressionElement");
    elementChoice->addItems({"vertex","edge","facet","body","facetedge"});
    elementIndex=new QLineEdit("1"); elementIndex->setObjectName("expressionElementIndex");
    elementIndex->setMaximumWidth(60);
    insertIndexed=new QPushButton("Insert as element[index].attribute");
    insertIndexed->setObjectName("expressionInsertIndexed");
    manual=new QPushButton("Manual"); manual->setObjectName("expressionPickerManual");
    manual->setToolTip("Open the local manual section of the selected symbol");
    manual->setEnabled(false);
    pickerButtons->addWidget(insert); pickerButtons->addWidget(manual); pickerButtons->addStretch();
    pickerButtons->addWidget(elementChoice); pickerButtons->addWidget(elementIndex);
    pickerButtons->addWidget(insertIndexed);
    pickerLayout->addWidget(filter); pickerLayout->addWidget(picker,1);
    pickerLayout->addLayout(pickerButtons);
    // 21i: the element an attribute is of, built without syntax: a named
    // element in scope, type[index], subelement steps and attribute indexes.
    auto pathRow=new QHBoxLayout;
    elementName=new QComboBox; elementName->setObjectName("expressionElementName");
    elementName->setToolTip("Element names in scope here (foreach and aggregate names)");
    ofNamed=new QPushButton("Of named element"); ofNamed->setObjectName("expressionOfNamed");
    ofNamed->setToolTip("Make the selected attribute an attribute of the chosen element name, as in ff.area, or "
                        "run the selected aggregate through that element's subelements, as in sum(ff.edges, length)");
    ofIndexed=new QPushButton("Of element[index]"); ofIndexed->setObjectName("expressionOfIndexed");
    ofIndexed->setToolTip("Make the selected attribute an attribute of the element type and index chosen above, "
                          "as in vertex[1].x, or run the selected aggregate through that element's "
                          "subelements, as in sum(edge[1].vertices, x)");
    throughSubelement=new QPushButton("Through subelement"); throughSubelement->setObjectName("expressionSubelement");
    throughSubelement->setToolTip("Insert a step through an indexed subelement of the chosen type before the "
                                  "selected attribute, as in ff.vertex[1].x; the index is left empty (on an "
                                  "aggregate: a step before its generator, as in sum(ff.vertex[1].edges, length))");
    attributeIndex=new QPushButton("Add attribute index"); attributeIndex->setObjectName("expressionAttributeIndex");
    attributeIndex->setToolTip("Index the selected array attribute (or add one more index), as in vv.newx[2]");
    pathRow->addWidget(new QLabel("Element path:")); pathRow->addWidget(elementName); pathRow->addWidget(ofNamed);
    pathRow->addWidget(ofIndexed); pathRow->addWidget(throughSubelement); pathRow->addWidget(attributeIndex);
    pathRow->addStretch();
    pickerLayout->addLayout(pathRow);
    layout->addWidget(pickerBox,2);

    auto gestures=new QGridLayout;
    literal=new QLineEdit("1"); literal->setObjectName("expressionLiteral");
    literal->setToolTip("Exact Evolver numeric lexeme: integer, real with e/E/d/D exponent, 0x hex or 101b binary");
    setLiteral=new QPushButton("Set literal"); setLiteral->setObjectName("expressionSetLiteral");
    // 21g: the literal field's text as a quoted string (is_defined, sizeof).
    setString=new QPushButton("Set as text"); setString->setObjectName("expressionSetString");
    setString->setToolTip("Place the field's text as a quoted string value (a text, an sprintf format, "
                          "is_defined(\"name\") or sizeof); quotes and backslashes are escaped for you");
    // 21h: one more value of the selected sprintf, or one more joined text.
    addOperand=new QPushButton("Add value"); addOperand->setObjectName("expressionAddOperand");
    addOperand->setToolTip("Append an empty value to the sprintf (or an empty text to the joined texts) that is "
                           "selected or contains the selection");
    operatorChoice=new QComboBox; operatorChoice->setObjectName("expressionOperator");
    for(const auto &op: operators()) if(op.binary && op.op!="=")
        operatorChoice->addItem(op.op+"   "+op.label,op.op);
    operatorChoice->addItem("=   equation (datafile formula)","=");
    combine=new QPushButton("Combine selection with operator"); combine->setObjectName("expressionCombine");
    conditional=new QPushButton("Make conditional"); conditional->setObjectName("expressionConditional");
    aggregateChoice=new QComboBox; aggregateChoice->setObjectName("expressionAggregate");
    aggregateChoice->addItems(aggregateFunctions());
    generatorChoice=new QComboBox; generatorChoice->setObjectName("expressionGenerator");
    generatorChoice->addItems(elementGenerators());
    binding=new QLineEdit; binding->setObjectName("expressionBinding");
    binding->setPlaceholderText("name (optional)"); binding->setMaximumWidth(110);
    withPredicate=new QCheckBox("where"); withPredicate->setObjectName("expressionWithPredicate");
    aggregate=new QPushButton("Aggregate selection"); aggregate->setObjectName("expressionWrapAggregate");
    // 21v: the manual's aggregate section.
    aggregateManual=new QPushButton("Manual"); aggregateManual->setObjectName("expressionAggregateManual");
    aggregateManual->setToolTip("Open the local manual section on aggregate functions (sum, avg, max, min, count "
                                "over an element generator)");
    {
        ActionSpec spec; spec.manualFile="syntax.htm"; spec.manualAnchor="aggregate functions";
        aggregateManual->setProperty("manualUrl",Actions::manualUrl(spec,Actions::documentationRoot()));
    }
    clear=new QPushButton("Clear node"); clear->setObjectName("expressionClear");
    nextHole=new QPushButton("Next empty"); nextHole->setObjectName("expressionNextHole");
    undo=new QPushButton("Expression Undo"); undo->setObjectName("expressionUndo");
    redo=new QPushButton("Expression Redo"); redo->setObjectName("expressionRedo");
    gestures->addWidget(new QLabel("Literal:"),0,0); gestures->addWidget(literal,0,1);
    auto literalButtons=new QHBoxLayout;
    literalButtons->addWidget(setLiteral); literalButtons->addWidget(setString); literalButtons->addWidget(addOperand);
    gestures->addLayout(literalButtons,0,2);
    gestures->addWidget(new QLabel("Operator:"),1,0); gestures->addWidget(operatorChoice,1,1);
    gestures->addWidget(combine,1,2);
    auto aggregateRow=new QHBoxLayout;
    aggregateRow->addWidget(aggregateChoice); aggregateRow->addWidget(generatorChoice);
    aggregateRow->addWidget(binding); aggregateRow->addWidget(withPredicate);
    aggregateRow->addWidget(aggregateManual);
    gestures->addWidget(new QLabel("Aggregate:"),2,0); gestures->addLayout(aggregateRow,2,1);
    gestures->addWidget(aggregate,2,2);
    auto editRow=new QHBoxLayout;
    editRow->addWidget(conditional); editRow->addWidget(clear); editRow->addWidget(nextHole);
    editRow->addStretch(); editRow->addWidget(undo); editRow->addWidget(redo);
    gestures->addLayout(editRow,3,0,1,3);
    layout->addLayout(gestures);

    auto importRow=new QHBoxLayout;
    importText=new QLineEdit; importText->setObjectName("expressionImportText");
    importText->setPlaceholderText("Evolver expression text, imported into the selected node");
    importButton=new QPushButton("Import text"); importButton->setObjectName("expressionImport");
    importRow->addWidget(importText,1); importRow->addWidget(importButton);
    layout->addLayout(importRow);

    problems=new QListWidget; problems->setObjectName("expressionDiagnostics");
    problems->setMaximumHeight(90);
    layout->addWidget(problems);

    auto commitRow=new QHBoxLayout;
    target=new QComboBox; target->setObjectName("expressionTarget");
    target->addItems({"Parameter value","Selected body target volume","Console input (print, not run)",
                      "Selected constraint formula","Selected boundary component",
                      "Selected quantity/method integrand field"});
    parameterName=new QLineEdit("side"); parameterName->setObjectName("expressionParameterName");
    parameterName->setMaximumWidth(120);
    commit=new QPushButton("Commit"); commit->setObjectName("expressionCommit");
    commitRow->addWidget(new QLabel("Commit to:")); commitRow->addWidget(target);
    commitRow->addWidget(parameterName); commitRow->addWidget(commit); commitRow->addStretch();
    layout->addLayout(commitRow);
    status=new QLabel; status->setObjectName("expressionStatus"); status->setWordWrap(true);
    layout->addWidget(status);

    connect(tree,&QTreeWidget::currentItemChanged,this,[this](QTreeWidgetItem *item) {
        if(refreshing || !item) return;
        Path path; for(const auto &v: item->data(0,PathRole).toList()) path.append(v.toInt());
        builder.select(path); refresh();
    });
    connect(filter,&QLineEdit::textChanged,this,[this] { populatePicker(); });
    connect(picker,&QListWidget::itemDoubleClicked,this,[this](QListWidgetItem *item) {
        pick(item->data(KeyRole).toString());
    });
    connect(picker,&QListWidget::currentItemChanged,this,[this](QListWidgetItem *item) {
        const auto url=item?item->data(ManualRole).toString():QString();
        manual->setProperty("manualUrl",url); manual->setEnabled(!url.isEmpty());
    });
    connect(manual,&QPushButton::clicked,this,[this] {
        const auto url=manual->property("manualUrl").toString();
        if(!url.isEmpty()) QDesktopServices::openUrl(QUrl(url));
    });
    connect(insert,&QPushButton::clicked,this,[this] {
        if(auto item=picker->currentItem()) pick(item->data(KeyRole).toString());
    });
    connect(insertIndexed,&QPushButton::clicked,this,[this] {
        auto item=picker->currentItem();
        const auto key=item?item->data(KeyRole).toString():QString();
        auto index=parse(elementIndex->text(),context());
        if(!key.startsWith("attribute:") || !index.expr) {
            status->setText("Choose an attribute in the picker and enter an index expression.");
            return;
        }
        builder.replaceSelected(elementAttribute(elementChoice->currentText(),*index.expr,key.mid(10)),
                                "Insert "+elementChoice->currentText()+" attribute");
        refresh();
    });
    connect(ofNamed,&QPushButton::clicked,this,[this] {
        const auto name=elementName->currentData().toString();
        if(name.isEmpty() || !builder.ofElement(Authoring::Expressions::elementName(name,elementName->currentData(Qt::UserRole+1).toString())))
            status->setText("Select an attribute or aggregate in the tree and an element name in scope.");
        refresh();
    });
    connect(ofIndexed,&QPushButton::clicked,this,[this] {
        auto index=parse(elementIndex->text(),context());
        if(!index.expr || !builder.ofElement(indexedElement(elementChoice->currentText(),*index.expr)))
            status->setText("Select an attribute or aggregate in the tree and enter an index expression.");
        refresh();
    });
    connect(throughSubelement,&QPushButton::clicked,this,[this] {
        if(!builder.throughSubelement(elementChoice->currentText()))
            status->setText("Select an attribute of a named or indexed element, or an aggregate that runs through one, first.");
        refresh();
    });
    connect(attributeIndex,&QPushButton::clicked,this,[this] {
        if(!builder.addAttributeIndex()) status->setText("Select an attribute in the tree first.");
        refresh();
    });
    connect(setLiteral,&QPushButton::clicked,this,[this] {
        if(!builder.setLiteral(literal->text()))
            status->setText("'"+literal->text()+"' is not one Evolver numeric literal.");
        refresh();
    });
    connect(setString,&QPushButton::clicked,this,[this] {
        const auto quoted=quoteText(literal->text());
        if(quoted.isEmpty()) {
            status->setText("A text cannot end in a backslash: the engine would read the closing quote as escaped. "
                            "Use / in paths.");
            return;
        }
        builder.replaceSelected(string(quoted),"Set text");
        refresh();
    });
    connect(addOperand,&QPushButton::clicked,this,[this] {
        if(!builder.addOperand()) status->setText("Select an sprintf or joined texts (or a node inside one) first.");
        else refresh();
    });
    connect(combine,&QPushButton::clicked,this,[this] {
        builder.wrapBinary(operatorChoice->currentData().toString()); refresh();
    });
    connect(conditional,&QPushButton::clicked,this,[this] { builder.wrapConditional(); refresh(); });
    connect(aggregateManual,&QPushButton::clicked,this,[this] {
        const auto url=aggregateManual->property("manualUrl").toString();
        if(!url.isEmpty()) QDesktopServices::openUrl(QUrl(url));
    });
    connect(aggregate,&QPushButton::clicked,this,[this] {
        builder.wrapAggregate(aggregateChoice->currentText(),generatorChoice->currentText(),
                              binding->text().trimmed(),withPredicate->isChecked());
        refresh();
    });
    connect(clear,&QPushButton::clicked,this,[this] { builder.clearSelected(); refresh(); });
    connect(nextHole,&QPushButton::clicked,this,[this] { builder.selectNextHole(); refresh(); });
    connect(undo,&QPushButton::clicked,this,[this] { builder.undo(); refresh(); });
    connect(redo,&QPushButton::clicked,this,[this] { builder.redo(); refresh(); });
    connect(importButton,&QPushButton::clicked,this,[this] {
        QList<Diagnostic> found;
        if(!builder.importText(importText->text(),context(),&found)) {
            // Invalid text never replaces the tree: the last valid expression stays.
            refresh();
            for(const auto &d: found) problems->insertItem(0,"Import refused: "+d.message);
            status->setText("Import refused; the expression above is unchanged.");
            return;
        }
        refresh();
    });
    connect(contextChoice,&QComboBox::currentIndexChanged,this,[this] { refresh(); });
    connect(commit,&QPushButton::clicked,this,[this] { commitResult(); });
    populatePicker();
    refresh();
}

Context ExpressionPanel::context() const
{
    Context result;
    result.where=contextChoice && contextChoice->currentIndex()==1?Context::DatafileValue:
                 contextChoice && contextChoice->currentIndex()==2?Context::ConstraintFormula:
                 contextChoice && contextChoice->currentIndex()==3?Context::BoundaryComponent:
                 contextChoice && contextChoice->currentIndex()==4?Context::MethodIntegrand:
                 contextChoice && contextChoice->currentIndex()==5?Context::QuantityFunction:
                 Context::Command;
    if(shell && shell->authorDocument) {
        const auto &model=shell->authorDocument->model();
        for(const auto &parameter: model.parameters) result.parameters<<parameter.name;
        result.spaceDimension=model.settings.spaceDimension;
        result.representation=model.settings.representation;
        // 21i: the model's quantities and named method instances, and the
        // extra attributes its text defines.
        for(const auto &q: model.quantities) if(!q.name.isEmpty()) result.quantities<<q.name;
        for(const auto &m: model.methodInstances) if(!m.name.isEmpty()) result.methodInstances<<m.name;
        result.extraAttributes=extraAttributesIn(QString::fromUtf8(shell->authorDocument->source()));
        // V07: a boundary function sees the selected boundary's p1..pk.
        result.boundaryParameters=1;
        if(shell->declarationPanel)
            if(const auto *boundary=model.boundary(shell->declarationPanel->selectedBoundary()))
                result.boundaryParameters=boundary->parameterCount;
    }
    // V11: the Program dock's functions and arrays, and the engine's
    // published ones, are known to the builder's checks.
    if(shell && shell->programPanel) {
        const auto &program=shell->programPanel->editor.program();
        for(const auto &v: program.variables) {
            if(v.role=="function")
                if(const auto *def=program.definitionOf(v.authorId))
                    result.functions.append({v.name,int(def->parameters.size())});
            if(const int dims=program.arrayDimensions(v.authorId)) result.arrays.append({v.name,dims});
            if(v.role=="global" || v.role=="local" || v.role=="parameter") result.parameters<<v.name;
        }
        result.strings=program.stringVariables();   // 21h
        for(const auto &symbol: shell->programPanel->editor.engineSymbols) {
            if(symbol.kind=="function") result.functions.append({symbol.name,symbol.argumentCount});
            if(symbol.kind=="array") result.arrays.append({symbol.name,0});
            if(symbol.kind=="string" && !result.strings.contains(symbol.name,Qt::CaseInsensitive))
                result.strings<<symbol.name;   // 21h
            // 21i: the engine's quantities and method instances.
            if(symbol.kind=="quantity" && !result.quantities.contains(symbol.name,Qt::CaseInsensitive))
                result.quantities<<symbol.name;
            if(symbol.kind=="method_instance" && !result.methodInstances.contains(symbol.name,Qt::CaseInsensitive))
                result.methodInstances<<symbol.name;
        }
        // 21i: the element names in scope where the Program dock inserts,
        // and extra attributes the program defines.
        result.elements=shell->programPanel->builderScopes();
        for(const auto &x: extraAttributesIn(QString::fromUtf8(shell->programPanel->editor.source())))
            if(std::none_of(result.extraAttributes.begin(),result.extraAttributes.end(),
                            [&](const ExtraAttributeInfo &e) { return e.name.compare(x.name,Qt::CaseInsensitive)==0; }))
                result.extraAttributes.append(x);
    }
    return result;
}

QList<Diagnostic> ExpressionPanel::diagnostics() const
{
    return validate(builder.root(),context());
}

void ExpressionPanel::populatePicker()
{
    const auto needle=filter->text().trimmed().toLower();
    picker->clear();
    QListWidgetItem *last=nullptr;
    auto add=[&](const QString &key,const QString &label,const QString &tip,const QString &file=QString(),
                 const QString &anchor=QString()) {
        last=nullptr;
        if(!needle.isEmpty() && !label.toLower().contains(needle) && !tip.toLower().contains(needle)) return;
        auto item=new QListWidgetItem(label,picker);
        item->setData(KeyRole,key); item->setToolTip(tip);
        if(!file.isEmpty()) {
            ActionSpec spec; spec.manualFile=file; spec.manualAnchor=anchor;
            item->setData(ManualRole,Actions::manualUrl(spec,Actions::documentationRoot()));
        }
        last=item;
    };
    for(const auto &name: context().parameters)
        add("symbol:"+name,"parameter  "+name,"declared author parameter");
    for(const auto &c: constants())
        add("constant:"+c.name,"constant  "+c.name,c.summary,"syntax.htm","atomic values");
    // 21f: the named colors, each with the integer the lexer reads.
    for(const auto &c: colors()) {
        add("color:"+c.name,QString("color  %1 = %2").arg(c.name).arg(c.value)+
                (c.canonical!=c.name?"  (same as "+c.canonical+")":QString()),
            c.summary+"; the engine reads it as the integer "+QString::number(c.value),"syntax.htm","colors");
        if(last) {
            QPixmap swatch(12,12);
            swatch.fill(c.swatch.isEmpty()?QColor(0,0,0,0):QColor(c.swatch));
            last->setIcon(QIcon(swatch));
        }
    }
    for(const auto &f: unaryFunctions())
        add("function:"+f.name,"function  "+f.name+"(x)",f.summary+"; arity 1; lexer "+f.token);
    for(const auto &f: binaryFunctions())
        add("function:"+f.name,"function  "+f.name+"(a, b)",f.summary+"; arity 2; lexer "+f.token);
    for(const auto &op: operators()) if(!op.binary)
        add("unary:"+op.op,"prefix  "+op.op+"  "+op.label,op.summary,
            op.op=="eprint"?QString("misc.htm"):QString(),op.op=="eprint"?QString("eprint"):QString());   // 21z
    // 21i: each attribute with its measured element types, array shape and
    // manual section; then the extra attributes, quantities and method
    // instances known here and the quantity and parameter values.
    for(const auto &a: attributes())
        add("attribute:"+a.name,"attribute  "+a.name+(a.dimensions>0?"[i]":"")+"  ("+a.elements.join(", ")+")",
            a.summary+"; applies to "+a.elements.join(", ")+(a.error.isEmpty()?QString():"; another element is "
            "engine error "+a.error)+(a.note.isEmpty()?QString():"; "+a.note),a.helpFile,a.helpAnchor);
    const auto known=context();
    for(const auto &x: known.extraAttributes) {
        QString shape; for(int i=0;i<x.dimensions;++i) shape+="[i]";
        add("attribute:"+x.name,"attribute  "+x.name+shape+"  ("+x.element+" extra, "+x.type+")",
            "a user extra attribute of each "+x.element+(x.dimensions>0?QString("; %1 index(es)").arg(x.dimensions):
            QString()),"elements.htm","extra attributes");
    }
    for(const auto &q: known.quantities) {
        add("attribute:"+q,"attribute  "+q+"  (element's share of quantity "+q+")",
            "the element's own contribution to quantity "+q+" (0 where its methods do not apply)","elements.htm",
            "quantity attribute");
        add("total:"+q,"quantity  total "+q,"the quantity's value, the same as "+q+".value","quants.htm",
            "quantity value");
        for(const auto &a: quantityAttributes()) if(a.owners.contains("quantity"))
            add("qvalue:"+q+":"+a.name,"quantity  "+q+"."+a.name,a.summary,a.helpFile,a.helpAnchor);
    }
    for(const auto &m: known.methodInstances) {
        add("attribute:"+m,"attribute  "+m+"  (element's share of method instance "+m+")",
            "the element's own contribution to method instance "+m,"elements.htm","quantity attribute");
        for(const auto &a: quantityAttributes()) if(a.owners.contains("method_instance"))
            add("qvalue:"+m+":"+a.name,"method instance  "+m+"."+a.name,a.summary,"syntax.htm",
                "instance_name "+a.name);
    }
    for(const auto &p: known.parameters)
        for(const auto &a: quantityAttributes()) if(a.owners.contains("parameter"))
            add("qvalue:"+p+":"+a.name,"parameter  "+p+"."+a.name,a.summary,a.helpFile,a.helpAnchor);
    for(const auto &v: internalVariables()) {
        // 21f: mutability measured on the engine; a guarded name says which
        // build it needs, an alias which variable it means.
        QString mode=v.mutability=="read_only"?"read-only":v.mutability=="set_only"?"set-only":"read-write";
        if(!v.guard.isEmpty()) mode+=", needs "+v.guard;
        QString tip=v.summary+"; "+mode;
        if(!v.canonical.isEmpty()) tip+="; same as "+v.canonical;
        if(!v.note.isEmpty()) tip+="; "+v.note;
        if(v.volatileValue) tip+="; changes on every read";
        add("internal:"+v.name,"variable  "+v.name+"  ["+mode+"]",tip,v.helpFile,v.helpAnchor);
    }
    // 21g: matrix and special functions, the build's user functions and
    // whole arrays for their operands.
    for(const auto &f: specialFunctions()) {
        if(f.statement) continue;   // matrix_multiply is a Program block
        QStringList shape;
        for(const auto &kind: f.operands)
            shape<<(kind=="array"?QString("array"):kind=="sized"?QString("array or text"):
                    kind=="string"?QString("\"name\""):kind=="element"?QString("type[index]"):QString("number"));
        const auto label=f.infix?"special  array "+f.name+" array":"special  "+f.name+"("+shape.join(", ")+")";
        add("special:"+f.name,label,f.summary+"; engine errors "+f.errors,f.helpFile,f.helpAnchor);
    }
    // 21w: element creation (commands only); the count is the number of
    // operands the gesture makes.
    for(const auto &f: creationFunctions()) {
        const QString shape=f.name=="new_vertex"?"x, y, z":f.name=="new_edge"?"tail, head":
                            f.name=="new_facet"?"edge1, edge2, edge3":QString();
        const int count=f.name=="new_vertex" || f.name=="new_facet"?3:f.name=="new_edge"?2:0;
        add(QString("create:%1:%2").arg(f.name).arg(count),
            f.name=="new_body"?"create  new_body":"create  "+f.name+"("+shape+")",
            f.summary+"; engine errors "+f.errors,f.helpFile,f.helpAnchor);
        if(f.name=="new_facet")
            add("create:new_facet:4","create  new_facet(edge1, edge2, edge3, edge4)",f.summary,f.helpFile,f.helpAnchor);
    }
    for(const auto &u: userFunctions())
        add("usr:"+u.name,"user function  "+u.name+" = "+u.formula,
            u.summary+"; built into this engine (src/userfunc.c); a function of x, y, z usable only in constraint "
            "formulas and method integrands","syntax.htm","user funcs");
    // 21h: string expressions and the string variables in scope.
    for(const auto &f: stringForms())
        add("string:"+f.name,"text  "+f.label,f.summary+(f.volatileValue?"; changes between reads":QString())+
            "; lexer "+f.token,f.helpFile,f.helpAnchor);
    const auto current=context();
    for(const auto &name: current.strings)
        add("stringvar:"+name,"string variable  "+name,"a program variable that holds a text here (assigned a text "
            "by an earlier block)","syntax.htm","stringexpr");
    for(const auto &a: current.arrays)
        add("arrayname:"+a.first,"whole array  "+a.first,"the whole array, as an operand of a matrix function "
            "or sizeof","syntax.htm","matrix_multiply");
    // V11: user functions and arrays (the Program dock and the engine).
    for(const auto &f: current.functions)
        add(QString("userfunction:%1:%2").arg(f.first).arg(f.second),"user function  "+f.first+"( )",
            f.second<0?QString("published by the engine"):QString("%1 argument(s)").arg(f.second));
    for(const auto &a: current.arrays)
        add(QString("array:%1:%2").arg(a.first).arg(a.second),"array  "+a.first+"[ ]",
            a.second>0?QString("%1 dimension(s)").arg(a.second):QString("published by the engine"));
}

bool ExpressionPanel::pick(const QString &key)
{
    const auto kind=key.section(':',0,0),name=key.section(':',1);
    bool ok=false;
    if(kind=="function") ok=builder.wrapCall(name);
    else if(kind=="unary") ok=builder.wrapUnary(name);
    else if(kind=="constant") ok=builder.replaceSelected(constant(name),"Insert "+name);
    else if(kind=="color") ok=builder.replaceSelected(color(name),"Insert color "+name);
    else if(kind=="symbol") ok=builder.replaceSelected(symbol(name),"Insert "+name);
    else if(kind=="internal") ok=builder.replaceSelected(internalVariable(name),"Insert "+name);
    else if(kind=="attribute") ok=builder.replaceSelected(attribute(name),"Insert "+name);
    else if(kind=="userfunction") ok=builder.wrapFunctionCall(name.section(':',0,0),qMax(0,name.section(':',1,1).toInt()));
    else if(kind=="array") ok=builder.wrapArrayElement(name.section(':',0,0),qMax(1,name.section(':',1,1).toInt()));
    else if(kind=="special") ok=builder.wrapSpecial(name,elementChoice->currentText());
    else if(kind=="usr") ok=builder.wrapSpecial(name);
    else if(kind=="create") ok=builder.wrapCreation(name.section(':',0,0),name.section(':',1,1).toInt());   // 21w

    else if(kind=="arrayname") ok=builder.replaceSelected(arrayName(name),"Insert array "+name);
    else if(kind=="string") ok=builder.wrapString(name);
    else if(kind=="stringvar") ok=builder.replaceSelected(stringVariable(name),"Insert "+name);
    // 21i: name.attribute and total name.
    else if(kind=="qvalue") ok=builder.replaceSelected(quantityValue(name.section(':',0,0),name.section(':',1,1)),
                                                     "Insert "+name.section(':',0,0)+"."+name.section(':',1,1));
    else if(kind=="total") ok=builder.replaceSelected(totalValue(name),"Insert total "+name);
    refresh();
    return ok;
}

void ExpressionPanel::refresh()
{
    refreshing=true;
    const auto &root=builder.root();
    formula->setText(display(root));
    source->setText(emitSource(root));
    tree->clear();
    QTreeWidgetItem *selectedItem=nullptr;
    addItem(nullptr,tree,root,{},builder.selection(),&selectedItem);
    if(selectedItem) tree->setCurrentItem(selectedItem);
    const auto found=diagnostics();
    problems->clear();
    int errors=0;
    for(const auto &d: found) {
        auto item=new QListWidgetItem((d.severity==Diagnostic::Error?"Error: ":"Warning: ")+d.message,problems);
        item->setForeground(d.severity==Diagnostic::Error?QColor(190,30,30):QColor(150,100,0));
        errors+=d.severity==Diagnostic::Error;
    }
    status->setText(QString("Type %1; %2 error(s), %3 warning(s). Checks are guidance; the engine parses "
                            "and evaluates the committed source.")
                    .arg(typeName(typeOf(root))).arg(errors).arg(found.size()-errors));
    undo->setEnabled(builder.canUndo()); redo->setEnabled(builder.canRedo());
    commit->setEnabled(errors==0);
    refreshing=false;
    // Repopulate when the names in scope change (V11: functions and arrays too).
    QStringList names=context().parameters;
    for(const auto &f: context().functions) names<<"f:"+f.first;
    for(const auto &a: context().arrays) names<<"a:"+a.first;
    for(const auto &s: context().strings) names<<"s:"+s;
    // 21i: quantities, instances, extra attributes and element names too.
    const auto current=context();
    for(const auto &q: current.quantities) names<<"q:"+q;
    for(const auto &m: current.methodInstances) names<<"m:"+m;
    for(const auto &x: current.extraAttributes) names<<"x:"+x.name;
    QStringList scopes;
    for(const auto &e: current.elements) if(!e.first.isEmpty()) scopes<<e.first+"|"+e.second;
    if(elementName->property("scopes").toStringList()!=scopes) {
        elementName->setProperty("scopes",scopes);
        elementName->clear();
        for(int i=scopes.size()-1;i>=0;--i) {
            const auto name=scopes[i].section('|',0,0),type=scopes[i].section('|',1,1);
            elementName->addItem(name+" ("+type+")",name);
            elementName->setItemData(elementName->count()-1,type,Qt::UserRole+1);
        }
    }
    if(picker->count()==0 || picker->property("parameters").toStringList()!=names) {
        picker->setProperty("parameters",names); populatePicker();
    }
}

void ExpressionPanel::commitResult()
{
    if(!shell || !shell->authorDocument) return;
    const int choice=target->currentIndex();
    auto check=context();
    if(choice<2) check.where=Context::DatafileValue;
    if(choice==3) check.where=Context::ConstraintFormula;
    if(choice==4) check.where=Context::BoundaryComponent;
    if(choice==5) check.where=Context::MethodIntegrand;
    const auto found=validate(builder.root(),check);
    if(hasErrors(found)) {
        status->setText("Not committed: "+found.first().message); return;
    }
    const auto text=emitSource(builder.root());
    if(choice==0) {
        if(shell->authorDocument->setParameter(parameterName->text().trimmed(),text).isEmpty()) {
            status->setText("Not committed: enter a parameter name (letter or underscore first) and a changed value.");
            return;
        }
        status->setText("Committed parameter "+parameterName->text().trimmed()+" = "+text+
                        " as one Author history entry.");
    } else if(choice==1) {
        const auto rows=shell->authorBodyTable?shell->authorBodyTable->selectionModel()->selectedRows():QModelIndexList{};
        const auto &bodies=shell->authorDocument->model().bodies;
        if(rows.size()!=1 || rows[0].row()>=bodies.size() ||
           !shell->authorDocument->setBodyVolume(bodies[rows[0].row()].authorId,text)) {
            status->setText("Not committed: select exactly one body whose volume differs.");
            return;
        }
        status->setText("Committed body target volume "+text+" as one Author history entry.");
    } else if(choice==3 || choice==4) {
        // V07: the builder's tree becomes a declaration formula, one Author
        // history entry, checked again by document validation.
        auto *panel=shell->declarationPanel;
        QString why; bool ok=false;
        if(choice==3) {
            const auto id=panel?panel->selectedConstraint():QString();
            ok=!id.isEmpty() && shell->authorDocument->setConstraintFormula(id,text,&why);
            if(id.isEmpty()) why="select a constraint row in Constraints and boundaries";
        } else {
            const auto id=panel?panel->selectedBoundary():QString();
            const int axis=panel?panel->builderComponent->value()-1:-1;
            ok=!id.isEmpty() && shell->authorDocument->setBoundaryComponent(id,axis,text,&why);
            if(id.isEmpty()) why="select a boundary row in Constraints and boundaries";
        }
        if(!ok) { status->setText("Not committed: "+why+"."); return; }
        status->setText("Committed "+text+" to the "+(choice==3?QString("constraint formula"):
                        "boundary component x"+QString::number(panel->builderComponent->value()))+
                        " as one Author history entry.");
    } else if(choice==5) {
        // V08-01: the tree becomes one integrand field of the selected
        // quantity's method or named instance, one Author history entry.
        AuthorId owner; int method=-1,component=0; QString kind,why;
        auto *panel=shell->quantityPanel;
        const bool ok=panel && panel->integrandTarget(&owner,&method,&kind,&component,&why) &&
                      shell->authorDocument->setIntegrand(owner,method,kind,component,text,&why);
        if(!ok) { status->setText("Not committed: "+why+"."); return; }
        status->setText("Committed "+text+" to the "+(kind=="scalar"?QString("scalar integrand"):
                        kind+" component q"+QString::number(component+1))+" as one Author history entry.");
    } else {
        shell->input->setText("print "+text);
        shell->input->setFocus();
        status->setText("Placed 'print "+text+"' in the console input. It runs only when you press Enter.");
        return;
    }
    shell->renderAuthor();
    populatePicker();
}

void Shell::buildExpressionPanel()
{
    if(expressionDock) return;
    expressionPanel=new ExpressionPanel(this);
    expressionDock=new QDockWidget("Expression builder - author document",this);
    expressionDock->setObjectName("expressions");
    expressionDock->setWidget(expressionPanel);
    addDockWidget(Qt::LeftDockWidgetArea,expressionDock);
    if(authorDock) tabifyDockWidget(authorDock,expressionDock);
    for(auto action:menuBar()->actions()) if(action->menu() && action->text()=="&Window")
        action->menu()->insertAction(action->menu()->actions().isEmpty()?nullptr:
                                     action->menu()->actions().first(),expressionDock->toggleViewAction());
    expressionDock->setVisible(false);
}
