#include "quantities.h"
#include "declarations.h"
#include "expressions.h"
#include "shell.h"
#include "authoring/editordocument.h"
#include "authoring/methodcatalog.h"
#include "actions.h"

#include <QCheckBox>
#include <QColor>
#include <QComboBox>
#include <QDesktopServices>
#include <QUrl>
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

using namespace Authoring;

namespace {

constexpr int IdRole=Qt::UserRole+1;

QTableWidget *table(const QString &name,const QStringList &headers)
{
    auto result=new QTableWidget;
    result->setObjectName(name);
    result->setColumnCount(headers.size());
    result->setHorizontalHeaderLabels(headers);
    result->setSelectionBehavior(QAbstractItemView::SelectRows);
    result->setSelectionMode(QAbstractItemView::SingleSelection);
    result->setEditTriggers(QAbstractItemView::NoEditTriggers);
    result->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    result->setMinimumHeight(90);
    return result;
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

QLineEdit *field(const QString &name,const QString &placeholder)
{
    auto edit=new QLineEdit;
    edit->setObjectName(name);
    edit->setPlaceholderText(placeholder);
    return edit;
}

QString integrandText(const MethodInstance &item)
{
    QStringList parts;
    if(!item.scalarIntegrand.isEmpty()) parts<<"scalar: "+item.scalarIntegrand;
    auto list=[&](const QString &kind,const QVector<QString> &values) {
        QStringList components;
        for(int c=0;c<values.size();++c) components<<"q"+QString::number(c+1)+": "+values[c];
        if(!components.isEmpty()) parts<<kind+" "+components.join(", ");
    };
    list("vector",item.vectorIntegrand);
    list("form",item.formIntegrand);
    return parts.isEmpty()?QString("-"):parts.join("; ");
}

// 21p: a button that opens one local manual section.
QPushButton *manualButton(QWidget *owner,const QString &name,const QString &text,const QString &file,
                          const QString &anchor)
{
    ActionSpec spec; spec.manualFile=file; spec.manualAnchor=anchor;
    const auto url=Actions::manualUrl(spec,Actions::documentationRoot());
    auto *button=new QPushButton(text); button->setObjectName(name);
    button->setProperty("manualUrl",url); button->setEnabled(!url.isEmpty());
    button->setToolTip(url.isEmpty()?"No local manual page found for "+file:url);
    QObject::connect(button,&QPushButton::clicked,owner,[url] { if(!url.isEmpty()) QDesktopServices::openUrl(QUrl(url)); });
    return button;
}

// 21p: what a method needs beyond its integrand, from the catalog's
// gradient column and the measured family notes.
QString needsText(const MethodInfo &info)
{
    QStringList parts;
    const auto notes=methodNotes(info.name);
    if(!notes.family.isEmpty()) parts<<notes.family+" family";
    if(!info.gradient) parts<<"no gradient: info_only only (energy, fixed or conserved is engine error 1578)";
    else if(!info.hessian) parts<<"no Hessian";
    if(!notes.facetsError.isEmpty()) parts<<(notes.soapfilmOnly?"soapfilm model only":"needs 2-D facets, not a "
                                             "string model")+QString(" (error %1)").arg(notes.facetsError);
    if(!notes.linearError.isEmpty()) parts<<"linear model only (error "+notes.linearError+")";
    for(const auto &need: notes.attributes) {
        QString sized;
        for(const int size: need.sizes) sized+="["+QString::number(size)+"]";
        parts<<"needs "+need.element+" attribute "+need.name+(need.real?" real"+sized:QString())+
               " (error "+need.error+")";
    }
    if(notes.maxSpaceDimension>0) parts<<"space dimension at most "+QString::number(notes.maxSpaceDimension)+
                                         " (error "+notes.maxDimensionError+")";
    return parts.join("; ");
}

// Readable names for generated field roles.
QString roleText(const QString &role)
{
    QString text=role;
    text.replace(QRegularExpression("^method:(\\d+):"),"method \\1 ");
    text.replace(QRegularExpression("(vector|form)_formula:(\\d+)"),"\\1 component \\2");
    return text;
}

} // namespace

QuantityPanel::QuantityPanel(Shell *owner,QWidget *parent):QWidget(parent),shell(owner)
{
    setObjectName("quantityPanel");
    auto layout=new QVBoxLayout(this);
    space=new QLabel; space->setObjectName("quantitySpace"); space->setWordWrap(true);
    layout->addWidget(space);

    // ---- method browser --------------------------------------------------
    auto browser=new QGroupBox("Method browser - compiled basic_gen_methods[]");
    auto browserLayout=new QVBoxLayout(browser);
    methodCount=new QLabel; methodCount->setObjectName("quantityMethodCount");
    methodFilter=field("quantityMethodFilter","search methods, e.g. integral, facet, knot");
    methodList=new QListWidget; methodList->setObjectName("quantityMethodList");
    methodList->setMaximumHeight(130);
    methodDetail=new QLabel; methodDetail->setObjectName("quantityMethodDetail"); methodDetail->setWordWrap(true);
    browserLayout->addWidget(methodCount); browserLayout->addWidget(methodFilter);
    browserLayout->addWidget(methodList); browserLayout->addWidget(methodDetail);
    layout->addWidget(browser);

    // ---- method instance editor -------------------------------------------
    auto editor=new QGroupBox("Method instance - method, flags and integrand");
    auto editorLayout=new QVBoxLayout(editor);
    auto head=new QFormLayout;
    instanceName=field("quantityInstanceName","name for a named method_instance (inline methods leave it empty)");
    methodName=field("quantityMethodName","method from the browser, e.g. facet_vector_integral");
    instanceGlobal=new QCheckBox("global (every element of the method's type)");
    instanceGlobal->setObjectName("quantityInstanceGlobal");
    instanceModulus=field("quantityInstanceModulus","instance modulus (default 1)");
    kVectorOrder=field("quantityKVectorOrder","k_vector_order (k-vector methods only)");
    head->addRow("Instance name:",instanceName);
    head->addRow("Method:",methodName);
    head->addRow("",instanceGlobal);
    head->addRow("Instance modulus:",instanceModulus);
    head->addRow("k_vector_order:",kVectorOrder);
    // 21p: a per-element modulus, a real extra attribute of the method's element.
    elementModulus=new QComboBox; elementModulus->setObjectName("quantityElementModulus");
    elementModulus->setToolTip("element_modulus: each element's value of this real extra attribute multiplies its "
                               "contribution");
    {
        auto row=new QHBoxLayout; row->addWidget(elementModulus,1);
        auto *manual=manualButton(this,"quantityElementModulusManual","Manual","quants.htm","element_modulus");
        manuals<<manual; row->addWidget(manual);
        head->addRow("element_modulus:",row);
    }
    editorLayout->addLayout(head);
    integrandKind=new QLabel; integrandKind->setObjectName("quantityIntegrandKind"); integrandKind->setWordWrap(true);
    editorLayout->addWidget(integrandKind);
    auto integrands=new QFormLayout;
    scalarIntegrand=field("quantityScalarIntegrand","scalar integrand over x1..xN");
    integrands->addRow("scalar_integrand:",scalarIntegrand);
    editorLayout->addLayout(integrands);
    componentForm=new QFormLayout;
    editorLayout->addLayout(componentForm);
    auto builderRow=new QHBoxLayout;
    builderField=new QComboBox; builderField->setObjectName("quantityBuilderField");
    integrandFromBuilder=new QPushButton("Field from builder");
    integrandFromBuilder->setObjectName("quantityIntegrandFromBuilder");
    integrandFromBuilder->setToolTip("Copy the Expression builder's current source into the chosen integrand field");
    builderRow->addWidget(integrandFromBuilder); builderRow->addWidget(builderField); builderRow->addStretch();
    editorLayout->addLayout(builderRow);
    auto instanceButtons=new QHBoxLayout;
    declareInstance=new QPushButton("Declare named instance"); declareInstance->setObjectName("quantityDeclareInstance");
    updateInstance=new QPushButton("Update selected"); updateInstance->setObjectName("quantityUpdateInstance");
    removeInstance=new QPushButton("Remove selected"); removeInstance->setObjectName("quantityRemoveInstance");
    instanceButtons->addWidget(declareInstance); instanceButtons->addWidget(updateInstance);
    instanceButtons->addWidget(removeInstance); instanceButtons->addStretch();
    editorLayout->addLayout(instanceButtons);
    instanceTable=table("quantityInstanceTable",{"Instance","Method","Element","Integrand","Domain","Used by"});
    editorLayout->addWidget(instanceTable);
    layout->addWidget(editor);

    // ---- quantities ---------------------------------------------------------
    auto quantities=new QGroupBox("Named quantities - role, value settings and methods");
    auto quantityLayout=new QVBoxLayout(quantities);
    auto settings=new QFormLayout;
    quantityName=field("quantityName","quantity name");
    quantityRole=new QComboBox; quantityRole->setObjectName("quantityRole");
    quantityRole->addItems({"energy","fixed","conserved","info_only"});
    quantityTarget=field("quantityTarget","fixed target value, e.g. TARGETVOL");
    quantityModulus=field("quantityModulus","quantity modulus (default 1)");
    quantityTolerance=field("quantityTolerance","tolerance (positive)");
    quantityVolconst=field("quantityVolconst","volconst (added to the value)");
    // 21p: a sum of methods, or a compound function of values.
    quantityKind=new QComboBox; quantityKind->setObjectName("quantityKind");
    quantityKind->addItem("sum of methods (the method below)","methods");
    quantityKind->addItem("function of values (compound)","function");
    quantityKind->setToolTip("A compound quantity is a function of the values of method instances and quantities "
                             "declared above it, such as qa.value^3");
    quantityLagrange=field("quantityLagrangeMultiplier","starting Lagrange multiplier (fixed or conserved)");
    quantityFunction=field("quantityFunction","function of values, e.g. qa.value^3 (from the Expression builder)");
    functionFromBuilder=new QPushButton("Function from builder");
    functionFromBuilder->setObjectName("quantityFunctionFromBuilder");
    functionFromBuilder->setToolTip("Copy the Expression builder's current source into the function");
    methodSource=new QComboBox; methodSource->setObjectName("quantityMethodSource");
    globalMethod=new QCheckBox("global_method (a named instance on every element)");
    globalMethod->setObjectName("quantityGlobalMethod");
    methodIndex=new QSpinBox; methodIndex->setObjectName("quantityMethodIndex"); methodIndex->setRange(1,32);
    methodIndex->setToolTip("Which of the selected quantity's methods the editor shows and Update replaces");
    settings->addRow("Name:",quantityName);
    settings->addRow("Role:",quantityRole);
    settings->addRow("Target (fixed):",quantityTarget);
    settings->addRow("Modulus:",quantityModulus);
    settings->addRow("Tolerance:",quantityTolerance);
    settings->addRow("Volconst:",quantityVolconst);
    {
        auto row=new QHBoxLayout; row->addWidget(quantityLagrange,1);
        auto *manual=manualButton(this,"quantityLagrangeManual","Manual","datafile.htm","lagrange_multiplier");
        manuals<<manual; row->addWidget(manual);
        settings->addRow("Lagrange multiplier:",row);
    }
    settings->addRow("Kind:",quantityKind);
    {
        auto row=new QHBoxLayout; row->addWidget(quantityFunction,1); row->addWidget(functionFromBuilder);
        auto *manual=manualButton(this,"quantityFunctionManual","Manual","datafile.htm","named quantity decl");
        manuals<<manual; row->addWidget(manual);
        settings->addRow("Function:",row);
    }
    settings->addRow("Method:",methodSource);
    settings->addRow("",globalMethod);
    settings->addRow("Method number:",methodIndex);
    quantityLayout->addLayout(settings);
    auto quantityButtons=new QHBoxLayout;
    declareQuantity=new QPushButton("Declare quantity"); declareQuantity->setObjectName("quantityDeclare");
    updateQuantity=new QPushButton("Update selected"); updateQuantity->setObjectName("quantityUpdate");
    addMethod=new QPushButton("Add method"); addMethod->setObjectName("quantityAddMethod");
    removeQuantity=new QPushButton("Remove selected"); removeQuantity->setObjectName("quantityRemove");
    for(auto button:{declareQuantity,updateQuantity,addMethod,removeQuantity}) quantityButtons->addWidget(button);
    quantityButtons->addStretch();
    quantityLayout->addLayout(quantityButtons);
    quantityTable=table("quantityTable",{"Quantity","Role","Settings","Methods","Domain","Named by V/E/F"});
    quantityLayout->addWidget(quantityTable);
    {
        auto row=new QHBoxLayout;
        for(auto *manual: {manualButton(this,"quantityManual","Named quantities manual","quants.htm","named quantities"),
                           manualButton(this,"quantityMethodListManual","Method list manual","quants.htm","method list")}) {
            manuals<<manual; row->addWidget(manual);
        }
        row->addStretch();
        quantityLayout->addLayout(row);
    }
    layout->addWidget(quantities);

    // ---- element naming ----------------------------------------------------
    auto naming=new QGroupBox("Name a quantity or instance on the Author selection");
    auto namingLayout=new QVBoxLayout(naming);
    selectionSummary=new QLabel; selectionSummary->setObjectName("quantitySelectionSummary");
    selectionSummary->setWordWrap(true);
    namingLayout->addWidget(selectionSummary);
    auto assignRow=new QHBoxLayout;
    assignTarget=new QComboBox; assignTarget->setObjectName("quantityAssignTarget");
    nameOnSelection=new QPushButton("Selection names it"); nameOnSelection->setObjectName("quantityNameOnSelection");
    stopNaming=new QPushButton("Stop naming"); stopNaming->setObjectName("quantityStopNaming");
    assignRow->addWidget(assignTarget,1); assignRow->addWidget(nameOnSelection); assignRow->addWidget(stopNaming);
    namingLayout->addLayout(assignRow);
    layout->addWidget(naming);

    diagnostics=new QListWidget; diagnostics->setObjectName("quantityDiagnostics");
    diagnostics->setMaximumHeight(110);
    layout->addWidget(new QLabel("Quantity and method diagnostics"));
    layout->addWidget(diagnostics);
    sourceMap=new QListWidget; sourceMap->setObjectName("quantitySourceMap");
    sourceMap->setMaximumHeight(110);
    layout->addWidget(new QLabel("Generated source map of the selected declaration"));
    layout->addWidget(sourceMap);
    status=new QLabel; status->setObjectName("quantityStatus"); status->setWordWrap(true);
    layout->addWidget(status);

    auto document=[this]() -> EditorDocument & { return *shell->authorDocument; };
    connect(methodFilter,&QLineEdit::textChanged,this,[this] { populateMethods(); });
    connect(methodList,&QListWidget::currentRowChanged,this,[this] {
        const auto *item=methodList->currentItem();
        if(!item || refreshing) return;
        methodName->setText(item->data(Qt::UserRole).toString());
    });
    connect(methodName,&QLineEdit::textChanged,this,[this] { rebuildIntegrandFields(); });
    connect(kVectorOrder,&QLineEdit::textChanged,this,[this] { rebuildIntegrandFields(); });
    connect(integrandFromBuilder,&QPushButton::clicked,this,[this] {
        if(!shell->expressionPanel) return;
        // 21c: unchanged imported subexpressions keep their spelling.
        const auto text=shell->expressionPanel->builder.preservingSource();
        const auto key=builderField->currentData().toString();
        if(key=="scalar") scalarIntegrand->setText(text);
        else if(key.startsWith("q")) {
            const int c=key.mid(1).toInt()-1;
            if(c>=0 && c<components.size()) components[c]->setText(text);
        }
    });
    connect(functionFromBuilder,&QPushButton::clicked,this,[this] {
        if(!shell->expressionPanel) return;
        quantityFunction->setText(shell->expressionPanel->builder.preservingSource());
        quantityKind->setCurrentIndex(quantityKind->findData("function"));
    });
    connect(quantityKind,&QComboBox::currentIndexChanged,this,[this](int) {
        const bool compound=quantityKind->currentData().toString()=="function";
        quantityFunction->setEnabled(compound);   // Function from builder also switches the kind
        methodSource->setEnabled(!compound); globalMethod->setEnabled(!compound);
    });
    quantityFunction->setEnabled(false);
    connect(declareInstance,&QPushButton::clicked,this,[=] {
        QString why;
        const auto id=document().declareMethodInstance(editorInstance(),&why);
        report(!id.isEmpty(),"Method instance "+instanceName->text().trimmed()+" declared",why);
        if(!id.isEmpty()) selectDeclaration(id);
    });
    connect(updateInstance,&QPushButton::clicked,this,[=] {
        QString why; const auto id=selectedInstance();
        const bool ok=!id.isEmpty() && document().updateMethodInstance(id,editorInstance(),&why);
        report(ok,"Method instance updated",id.isEmpty()?"select a method instance row":why);
        if(ok) selectDeclaration(id);
    });
    connect(removeInstance,&QPushButton::clicked,this,[=] {
        QString why; const bool ok=document().removeDeclaration(selectedInstance(),&why);
        report(ok,"Method instance removed",why);
    });
    connect(declareQuantity,&QPushButton::clicked,this,[=] {
        QString why;
        const auto id=document().declareQuantity(editorQuantity(),&why);
        report(!id.isEmpty(),"Quantity "+quantityName->text().trimmed()+" declared",why);
        if(!id.isEmpty()) selectDeclaration(id);
    });
    connect(updateQuantity,&QPushButton::clicked,this,[=] {
        QString why; const auto id=selectedQuantity();
        const auto *existing=document().model().quantity(id);
        bool ok=false;
        if(existing) {
            // Settings from the form; the editor's method replaces method N.
            auto value=editorQuantity();
            // 21p: a compound quantity keeps no method list.
            value.methods=value.function.isEmpty()?existing->methods:QVector<QuantityMethod>();
            const int index=value.function.isEmpty()?methodIndex->value()-1:-1;
            auto method=editorMethod();
            if(index>=0 && index<value.methods.size()) {
                if(method.inlineInstance && value.methods[index].inlineInstance)
                    method.instance.authorId=value.methods[index].instance.authorId;
                value.methods[index]=method;
            } else if(index==value.methods.size()) value.methods.append(method);
            ok=document().updateQuantity(id,value,&why);
        }
        report(ok,"Quantity updated",existing?why:"select a quantity row");
        if(ok) selectDeclaration(id);
    });
    connect(addMethod,&QPushButton::clicked,this,[=] {
        QString why; const auto id=selectedQuantity();
        const auto *existing=document().model().quantity(id);
        bool ok=false;
        if(existing) {
            auto value=*existing;
            value.methods.append(editorMethod());
            ok=document().updateQuantity(id,value,&why);
        }
        report(ok,"Method added to the quantity",existing?why:"select a quantity row");
        if(ok) selectDeclaration(id);
    });
    connect(removeQuantity,&QPushButton::clicked,this,[=] {
        QString why; const bool ok=document().removeDeclaration(selectedQuantity(),&why);
        report(ok,"Quantity removed",why);
    });
    connect(nameOnSelection,&QPushButton::clicked,this,[=] {
        QString why;
        const bool ok=document().assignQuantity(assignTarget->currentData().toString(),true,&why);
        report(ok,"The selection names "+assignTarget->currentText(),why);
    });
    connect(stopNaming,&QPushButton::clicked,this,[=] {
        QString why;
        const bool ok=document().assignQuantity(assignTarget->currentData().toString(),false,&why);
        report(ok,"The selection stops naming "+assignTarget->currentText(),why);
    });
    connect(methodIndex,&QSpinBox::valueChanged,this,[this] { if(!refreshing) loadSelectedIntoForms(); });
    for(auto view:{quantityTable,instanceTable})
        connect(view,&QTableWidget::itemSelectionChanged,this,[this,view] {
            if(refreshing) return;
            refreshing=true;
            for(auto other:{quantityTable,instanceTable})
                if(other!=view && !currentId(view).isEmpty()) other->clearSelection();
            refreshing=false;
            loadSelectedIntoForms();
            refreshSourceMap();
        });
    populateMethods();
    rebuildIntegrandFields();
}

void QuantityPanel::populateMethods()
{
    const auto needle=methodFilter->text().trimmed().toLower();
    const auto keep=methodName?methodName->text():QString();
    const bool was=refreshing; refreshing=true;
    methodList->clear();
    const int n=shell && shell->authorDocument?shell->authorDocument->model().settings.spaceDimension:3;
    for(const auto &method: methodCatalog()) {
        const auto summary=method.integrandSummary(n);
        const auto label=method.name+"   ["+method.element+"]   "+summary;
        if(!needle.isEmpty() && !label.toLower().contains(needle)) continue;
        auto item=new QListWidgetItem(label,methodList);
        item->setData(Qt::UserRole,method.name);
        item->setToolTip("needs: "+(method.needs.isEmpty()?QString("-"):method.needs.join(", "))+
                         "; datafile: "+(method.specs.isEmpty()?QString("-"):method.specs.join(", ")));
        if(method.name==keep) methodList->setCurrentItem(item);
    }
    methodCount->setText(QString("%1 compiled methods (src/quantity.c basic_gen_methods[]); %2 shown")
                         .arg(methodCatalog().size()).arg(methodList->count()));
    refreshing=was;
}

void QuantityPanel::rebuildIntegrandFields()
{
    const int n=shell && shell->authorDocument?shell->authorDocument->model().settings.spaceDimension:3;
    const auto *info=findMethod(methodName->text().trimmed());
    int count=0; QString kind;
    if(info && info->vectorIntegrand()) { count=vectorComponents(n); kind="vector_integrand"; }
    if(info && info->kVectorIntegrand()) {
        bool ok=false; const int k=kVectorOrder->text().trimmed().toInt(&ok);
        count=ok && k>=1 && k<n?kVectorComponents(n,k):0; kind="vector_integrand (k-vector)";
    }
    if(info && info->formIntegrand()) { count=formComponents(n); kind="form_integrand"; }
    QStringList keep;
    for(auto edit:components) keep<<edit->text();
    while(componentForm->rowCount()>0) componentForm->removeRow(0);
    components.clear();
    for(int c=0;c<count;++c) {
        auto edit=field("quantityComponent"+QString::number(c+1),kind+" component q"+QString::number(c+1));
        edit->setText(keep.value(c));
        componentForm->addRow("q"+QString::number(c+1)+":",edit);
        components<<edit;
    }
    scalarIntegrand->setEnabled(!info || info->scalarIntegrand());
    kVectorOrder->setEnabled(!info || info->kVectorIntegrand());
    methodDetail->setText(info?info->name+" acts on each "+info->element+"; "+info->integrandSummary(n)+
                               (info->orientable()?"; orientable (a reversed element subtracts)":"")+
                               (info->needs.isEmpty()?QString():"; engine needs "+info->needs.join(", "))+
                               (needsText(*info).isEmpty()?QString():"; "+needsText(*info)):
                          methodName->text().trimmed().isEmpty()?QString("Choose a method in the browser."):
                          "'"+methodName->text().trimmed()+"' is not a compiled method (engine error 1559).");
    integrandKind->setText(!info?QString("No integrand fields until a compiled method is chosen."):
        QString("%1 reads: %2.").arg(info->name,info->integrandSummary(n)));
    // 21p: real scalar extra attributes of the method's element.
    {
        const auto keep=elementModulus->currentData().toString();
        elementModulus->clear();
        elementModulus->addItem("none (the instance modulus only)",QString());
        if(shell && shell->authorDocument && info)
            for(const auto &attribute: shell->authorDocument->model().attributes)
                if(attribute.element==info->element && attribute.type=="real" && attribute.sizes.isEmpty())
                    elementModulus->addItem(attribute.name+"  ("+attribute.element+" attribute)",attribute.name);
        int index=elementModulus->findData(keep);
        if(index<0 && !keep.isEmpty()) { elementModulus->addItem(keep+" (not a real "+(info?info->element:QString())+
                                                                 " attribute)",keep); index=elementModulus->count()-1; }
        elementModulus->setCurrentIndex(qMax(0,index));
    }
    const auto keepField=builderField->currentData().toString();
    builderField->clear();
    if(!info || info->scalarIntegrand()) builderField->addItem("scalar_integrand","scalar");
    for(int c=0;c<count;++c) builderField->addItem("q"+QString::number(c+1),"q"+QString::number(c+1));
    const int index=builderField->findData(keepField);
    if(index>=0) builderField->setCurrentIndex(index);
}

MethodInstance QuantityPanel::editorInstance() const
{
    MethodInstance item;
    item.name=instanceName->text().trimmed();
    item.method=methodName->text().trimmed();
    item.global=instanceGlobal->isChecked();
    item.modulus=instanceModulus->text().trimmed();
    if(kVectorOrder->isEnabled()) item.kVectorOrder=kVectorOrder->text().trimmed();
    if(scalarIntegrand->isEnabled()) item.scalarIntegrand=scalarIntegrand->text().trimmed();
    const auto *info=findMethod(item.method);
    QVector<QString> values;
    for(auto edit:components) values<<edit->text().trimmed();
    if(info && info->formIntegrand()) item.formIntegrand=values; else item.vectorIntegrand=values;
    item.elementModulus=elementModulus->currentData().toString();   // 21p
    return item;
}

QuantityMethod QuantityPanel::editorMethod() const
{
    QuantityMethod use;
    const auto source=methodSource->currentData().toString();
    if(source.isEmpty()) {
        use.instance=editorInstance();
        use.instance.name.clear();   // inline instances are named by the engine
    } else {
        use.inlineInstance=false;
        use.reference=source;
        use.globalMethod=globalMethod->isChecked();
    }
    return use;
}

Quantity QuantityPanel::editorQuantity() const
{
    Quantity item;
    item.name=quantityName->text().trimmed();
    item.role=quantityRole->currentText();
    item.target=item.role=="fixed"?quantityTarget->text().trimmed():QString();
    item.modulus=quantityModulus->text().trimmed();
    item.tolerance=quantityTolerance->text().trimmed();
    item.volconst=quantityVolconst->text().trimmed();
    item.lagrangeMultiplier=quantityLagrange->text().trimmed();   // 21p
    if(quantityKind->currentData().toString()=="function") item.function=quantityFunction->text().trimmed();
    else item.methods.append(editorMethod());
    return item;
}

AuthorId QuantityPanel::selectedQuantity() const { return currentId(quantityTable); }
AuthorId QuantityPanel::selectedInstance() const { return currentId(instanceTable); }

void QuantityPanel::selectDeclaration(const AuthorId &id)
{
    for(auto view:{quantityTable,instanceTable})
        for(int row=0;row<view->rowCount();++row)
            if(view->item(row,0) && view->item(row,0)->data(IdRole).toString()==id) {
                view->selectRow(row);
                return;
            }
}

bool QuantityPanel::integrandTarget(AuthorId *owner,int *method,QString *kind,int *component,QString *why) const
{
    const auto &model=shell->authorDocument->model();
    const auto key=builderField->currentData().toString();
    const MethodInstance *instance=nullptr;
    if(const auto *item=model.quantity(selectedQuantity())) {
        const int index=methodIndex->value()-1;
        if(index<0 || index>=item->methods.size() || !item->methods[index].inlineInstance) {
            if(why) *why="quantity "+item->name+" has no inline method "+QString::number(index+1);
            return false;
        }
        *owner=item->authorId; *method=index; instance=&item->methods[index].instance;
    } else if(const auto *item=model.methodInstance(selectedInstance())) {
        *owner=item->authorId; *method=-1; instance=item;
    } else {
        if(why) *why="select a quantity or method instance row in Quantities and methods";
        return false;
    }
    if(key=="scalar") { *kind="scalar"; *component=0; return true; }
    if(!key.startsWith("q")) { if(why) *why="choose an integrand field"; return false; }
    const auto *info=findMethod(instance->method);
    *kind=info && info->formIntegrand()?"form":"vector";
    *component=key.mid(1).toInt()-1;
    return true;
}

void QuantityPanel::loadInstance(const MethodInstance &item)
{
    instanceName->setText(item.name);
    methodName->setText(item.method);
    instanceGlobal->setChecked(item.global);
    instanceModulus->setText(item.modulus);
    kVectorOrder->setText(item.kVectorOrder);
    rebuildIntegrandFields();
    {   // 21p
        int index=elementModulus->findData(item.elementModulus);
        if(index<0 && !item.elementModulus.isEmpty()) {
            elementModulus->addItem(item.elementModulus+" (not a real attribute of this element)",item.elementModulus);
            index=elementModulus->count()-1;
        }
        elementModulus->setCurrentIndex(qMax(0,index));
    }
    scalarIntegrand->setText(item.scalarIntegrand);
    const auto &values=item.formIntegrand.isEmpty()?item.vectorIntegrand:item.formIntegrand;
    for(int c=0;c<components.size();++c) components[c]->setText(values.value(c));
}

void QuantityPanel::loadSelectedIntoForms()
{
    const auto &model=shell->authorDocument->model();
    const bool was=refreshing; refreshing=true;
    if(const auto *item=model.quantity(selectedQuantity())) {
        quantityName->setText(item->name);
        quantityRole->setCurrentText(item->role);
        quantityTarget->setText(item->target); quantityModulus->setText(item->modulus);
        quantityTolerance->setText(item->tolerance); quantityVolconst->setText(item->volconst);
        quantityLagrange->setText(item->lagrangeMultiplier);   // 21p
        quantityFunction->setText(item->function);
        quantityKind->setCurrentIndex(quantityKind->findData(item->function.isEmpty()?"methods":"function"));
        const int index=qBound(0,methodIndex->value()-1,qMax(0,int(item->methods.size())-1));
        if(index<item->methods.size()) {
            const auto &use=item->methods[index];
            if(use.inlineInstance) {
                methodSource->setCurrentIndex(0);
                loadInstance(use.instance);
            } else {
                const int source=methodSource->findData(use.reference);
                if(source>=0) methodSource->setCurrentIndex(source);
                globalMethod->setChecked(use.globalMethod);
                if(const auto *named=model.methodInstance(use.reference)) loadInstance(*named);
            }
        }
    }
    if(const auto *item=model.methodInstance(selectedInstance())) loadInstance(*item);
    refreshing=was;
}

void QuantityPanel::report(bool ok,const QString &done,const QString &why)
{
    shell->renderAuthor();
    status->setText(ok?done+" - one Author history entry; no engine was contacted.":
                       "Refused: "+why+". The author document is unchanged.");
}

void QuantityPanel::refresh()
{
    if(!shell || !shell->authorDocument) return;
    const bool wasRefreshing=refreshing;
    refreshing=true;
    const auto &model=shell->authorDocument->model();
    const int n=model.settings.spaceDimension;
    space->setText(QString("Model space R^%1 (%2). An integrand sees coordinates x1..x%1; a vector integrand has "
        "%3 components, a 2-form %4. Values and integrands are exact text: the engine alone evaluates them.")
        .arg(n).arg(model.settings.representation).arg(vectorComponents(n)).arg(formComponents(n)));
    const auto keepQuantity=selectedQuantity(),keepInstance=selectedInstance();
    auto named=[&](const AuthorId &id) {
        int v=0,e=0,f=0;
        for(const auto &item:model.vertices) v+=item.properties.quantities.contains(id);
        for(const auto &item:model.edges) e+=item.properties.quantities.contains(id);
        for(const auto &item:model.facets) f+=item.properties.quantities.contains(id);
        return QString("%1/%2/%3").arg(v).arg(e).arg(f);
    };
    instanceTable->setRowCount(model.methodInstances.size());
    for(int row=0;row<model.methodInstances.size();++row) {
        const auto &item=model.methodInstances[row];
        const auto *info=findMethod(item.method);
        QStringList users;
        for(const auto &q:model.quantities) for(const auto &use:q.methods)
            if(!use.inlineInstance && use.reference==item.authorId) users<<"quantity "+q.name;
        users<<"elements "+named(item.authorId);
        setRow(instanceTable,row,item.authorId,{item.name,item.method+(item.global?" (global)":"")+
            (item.elementModulus.isEmpty()?QString():" element_modulus "+item.elementModulus),
            info?info->element:QString("?"),integrandText(item),model.instanceDomain(item),users.join(", ")});
    }
    quantityTable->setRowCount(model.quantities.size());
    for(int row=0;row<model.quantities.size();++row) {
        const auto &item=model.quantities[row];
        QStringList settings,methods;
        if(!item.target.isEmpty()) settings<<"= "+item.target;
        if(!item.modulus.isEmpty()) settings<<"modulus "+item.modulus;
        if(!item.tolerance.isEmpty()) settings<<"tolerance "+item.tolerance;
        if(!item.volconst.isEmpty()) settings<<"volconst "+item.volconst;
        if(!item.lagrangeMultiplier.isEmpty()) settings<<"lagrange_multiplier "+item.lagrangeMultiplier;   // 21p
        if(!item.function.isEmpty()) methods<<"function "+item.function;
        for(const auto &use:item.methods) {
            if(use.inlineInstance) methods<<use.instance.method+(use.instance.global?" global":"")+
                                            " {"+integrandText(use.instance)+"}";
            else if(const auto *ref=model.methodInstance(use.reference))
                methods<<(use.globalMethod?"global_method ":"method ")+ref->name;
        }
        setRow(quantityTable,row,item.authorId,{item.name,item.role,settings.isEmpty()?QString("-"):settings.join(", "),
            methods.join("; "),model.quantityDomain(item),named(item.authorId)});
    }
    for(const auto &id:{keepQuantity,keepInstance}) if(!id.isEmpty()) selectDeclaration(id);

    const auto keepSource=methodSource->currentData().toString();
    methodSource->clear();
    methodSource->addItem("inline: the method instance fields above",QString());
    for(const auto &item:model.methodInstances) methodSource->addItem("named instance "+item.name,item.authorId);
    if(methodSource->findData(keepSource)>=0) methodSource->setCurrentIndex(methodSource->findData(keepSource));
    const auto keepTarget=assignTarget->currentData().toString();
    assignTarget->clear();
    for(const auto &item:model.quantities) assignTarget->addItem("quantity "+item.name,item.authorId);
    for(const auto &item:model.methodInstances) assignTarget->addItem("method "+item.name,item.authorId);
    if(assignTarget->findData(keepTarget)>=0) assignTarget->setCurrentIndex(assignTarget->findData(keepTarget));

    const auto &selected=shell->authorDocument->selection();
    QStringList summary;
    for(const auto &v:model.vertices) if(selected.vertices.contains(v.authorId))
        summary<<"vertex "+v.sourceLabel+(v.properties.quantities.isEmpty()?QString():": "+model.propertySummary(v.properties));
    for(const auto &e:model.edges) if(selected.edges.contains(e.authorId))
        summary<<"edge "+e.sourceLabel+(e.properties.quantities.isEmpty()?QString():": "+model.propertySummary(e.properties));
    for(const auto &f:model.facets) if(selected.facets.contains(f.authorId))
        summary<<"facet "+f.sourceLabel+(f.properties.quantities.isEmpty()?QString():": "+model.propertySummary(f.properties));
    selectionSummary->setText(summary.isEmpty()?QString("Nothing selected in the Author tables."):
        (summary.size()>6?summary.mid(0,6).join("; ")+QString("; ... (%1 elements)").arg(summary.size()):
                          summary.join("; ")));

    diagnostics->clear();
    QHash<AuthorId,QString> owners;
    for(const auto &item:model.quantities) owners.insert(item.authorId,"quantity "+item.name);
    for(const auto &item:model.methodInstances) owners.insert(item.authorId,"method instance "+item.name);
    for(const auto &item:model.vertices) owners.insert(item.authorId,"vertex "+item.sourceLabel);
    for(const auto &item:model.edges) owners.insert(item.authorId,"edge "+item.sourceLabel);
    for(const auto &item:model.facets) owners.insert(item.authorId,"facet "+item.sourceLabel);
    for(const auto &d:model.validate()) {
        if(!owners.contains(d.authorId)) continue;
        auto item=new QListWidgetItem((d.severity==Diagnostic::Error?"Error: ":"Warning: ")+d.message+
                                      "  ["+owners.value(d.authorId)+", "+d.field+"]",diagnostics);
        item->setForeground(d.severity==Diagnostic::Error?QColor(190,30,30):QColor(150,100,0));
    }
    if(diagnostics->count()==0) diagnostics->addItem("No quantity, method or naming problems.");
    refreshSourceMap();
    refreshing=wasRefreshing;
    rebuildIntegrandFields();
}

void QuantityPanel::refreshSourceMap()
{
    const auto &model=shell->authorDocument->model();
    sourceMap->clear();
    AuthorId focus=selectedQuantity();
    if(focus.isEmpty()) focus=selectedInstance();
    if(focus.isEmpty()) return;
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

void Shell::buildQuantityPanel()
{
    if(quantityDock) return;
    quantityPanel=new QuantityPanel(this);
    auto scroll=new QScrollArea;
    scroll->setWidgetResizable(true);
    scroll->setWidget(quantityPanel);
    quantityDock=new QDockWidget("Quantities and methods - author document",this);
    quantityDock->setObjectName("quantities");
    quantityDock->setWidget(scroll);
    addDockWidget(Qt::LeftDockWidgetArea,quantityDock);
    if(authorDock) tabifyDockWidget(authorDock,quantityDock);
    for(auto action:menuBar()->actions()) if(action->menu() && action->text()=="&Window")
        action->menu()->insertAction(action->menu()->actions().isEmpty()?nullptr:
                                     action->menu()->actions().first(),quantityDock->toggleViewAction());
    quantityDock->setVisible(false);
}
