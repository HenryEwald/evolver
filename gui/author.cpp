#include "shell.h"
#include "authoring/editordocument.h"
#include "authoring/validation.h"
#include "declarations.h"
#include "quantities.h"
#include "modelsettings.h"
#include "engine.h"
#include "actions.h"
#include "expressions.h"
#include "authoring/expression.h"

#include <QAction>
#include <QCheckBox>
#include <QComboBox>
#include <QColor>
#include <QDir>
#include <QDesktopServices>
#include <QDockWidget>
#include <QGroupBox>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QHeaderView>
#include <QIcon>
#include <QJsonArray>
#include <QPixmap>
#include <QItemSelectionModel>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QSaveFile>
#include <QTemporaryDir>
#include <QMenuBar>
#include <QPushButton>
#include <QPlainTextEdit>
#include <QShortcut>
#include <QSpinBox>
#include <QStatusBar>
#include <QTableWidget>
#include <QToolBar>
#include <QUrl>
#include <QVBoxLayout>
#include <algorithm>

using Authoring::EditorDocument;

namespace {

QStringList coordinateText(const QString &text)
{
    auto values=text.split(',',Qt::KeepEmptyParts);
    for(auto &value:values) value=value.trimmed();
    return values;
}

// 21m: the value grid of one extra attribute.  A scalar is one cell; an
// array has one column per entry of its last dimension and one row per
// combination of the others, row-major, so cell (r, c) is entry
// r * lastSize + c.  Headers name the indexes as the engine prints them
// (1-based: [2][1]).
void shapeAttributeGrid(QTableWidget *grid,const Authoring::ExtraAttribute &item,const QVector<QString> &entries)
{
    const int columns=item.sizes.isEmpty()?1:qMax(0,item.sizes.last());
    const int rows=columns>0?item.count()/columns:0;
    grid->clearContents();
    grid->setColumnCount(columns);
    grid->setRowCount(rows);
    QStringList columnLabels,rowLabels;
    for(int c=0;c<columns;++c) columnLabels<<(item.sizes.isEmpty()?QString("value"):"["+QString::number(c+1)+"]");
    for(int r=0;r<rows;++r) {
        QString label;
        int rest=r;
        for(int d=item.sizes.size()-2;d>=0;--d) {
            label.prepend("["+QString::number(rest%qMax(1,item.sizes[d])+1)+"]");
            rest/=qMax(1,item.sizes[d]);
        }
        rowLabels<<(label.isEmpty()?QString(item.name):item.name+label);
    }
    grid->setHorizontalHeaderLabels(columnLabels);
    grid->setVerticalHeaderLabels(rowLabels);
    for(int r=0;r<rows;++r) for(int c=0;c<columns;++c)
        grid->setItem(r,c,new QTableWidgetItem(entries.value(r*columns+c)));
}

QVector<QString> attributeGridEntries(const QTableWidget *grid)
{
    QVector<QString> entries;
    for(int r=0;r<grid->rowCount();++r) for(int c=0;c<grid->columnCount();++c)
        entries<<(grid->item(r,c)?grid->item(r,c)->text().trimmed():QString());
    return entries;
}

}

void Shell::buildAuthorPanel()
{
    if(authorDock) return;
    authorDocument=new EditorDocument;
    auto panel=new QWidget;
    auto layout=new QVBoxLayout(panel);

    auto start=new QHBoxLayout;
    auto representation=new QComboBox;
    representation->setObjectName("authorRepresentation");
    representation->addItems({"soapfilm","string","simplex"});
    auto dimension=new QSpinBox;
    dimension->setObjectName("authorDimension"); dimension->setRange(2,16); dimension->setValue(3);
    auto empty=new QPushButton("New empty"); empty->setObjectName("authorNewEmpty");
    auto templates=new QComboBox;
    templates->setObjectName("authorTemplate");
    templates->addItems({"String segment","Cube wireframe","Empty string","Empty soap film"});
    auto useTemplate=new QPushButton("Use template"); useTemplate->setObjectName("authorUseTemplate");
    start->addWidget(new QLabel("Model:")); start->addWidget(representation);
    start->addWidget(new QLabel("dimensions:")); start->addWidget(dimension);
    start->addWidget(empty); start->addWidget(templates); start->addWidget(useTemplate);
    layout->addLayout(start);

    // 21a: open a datafile or an author document as the editable model.
    auto files=new QHBoxLayout;
    auto openModel=new QPushButton("Open .fe..."); openModel->setObjectName("authorOpenModel");
    openModel->setToolTip("Open a datafile as the Author model: its text is kept exactly and widget edits rewrite "
                          "only the tokens they change");
    auto openDocument=new QPushButton("Open author document..."); openDocument->setObjectName("authorOpenDocument");
    auto saveDocument=new QPushButton("Save author document..."); saveDocument->setObjectName("authorSaveDocument");
    saveDocument->setToolTip("Save the model with its AuthorIds (and its kept text) as a versioned JSON document");
    files->addWidget(openModel); files->addWidget(openDocument); files->addWidget(saveDocument);
    files->addStretch();
    layout->addLayout(files);

    auto place=new QHBoxLayout;
    auto coordinates=new QLineEdit("0, 0, 0");
    coordinates->setObjectName("authorCoordinates");
    coordinates->setAccessibleName("Exact vertex coordinates");
    coordinates->setToolTip("Comma-separated exact coordinate expressions; all dimensions are editable here");
    auto add=new QPushButton("Place vertex"); add->setObjectName("authorPlaceVertex");
    auto snap=new QCheckBox("Snap"); snap->setObjectName("authorSnap");
    auto grid=new QLineEdit("0.25"); grid->setObjectName("authorSnapSpacing"); grid->setMaximumWidth(80);
    place->addWidget(new QLabel("Coordinates:")); place->addWidget(coordinates,1);
    place->addWidget(snap); place->addWidget(grid); place->addWidget(add);
    layout->addLayout(place);

    auto instruction=new QLabel("Select two vertex rows, then Connect. Click the author workplane to place on the projected X/Y axes; use the table for exact and higher-dimensional coordinates. A simplex model builds facets from vertex lists in Model settings.");
    instruction->setWordWrap(true); layout->addWidget(instruction);
    authorVertexTable=new QTableWidget;
    authorVertexTable->setObjectName("authorVertexTable");
    authorVertexTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    authorVertexTable->setSelectionMode(QAbstractItemView::ExtendedSelection);
    authorVertexTable->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    layout->addWidget(new QLabel("Vertices - coordinate cells are exact editable text"));
    layout->addWidget(authorVertexTable,2);
    authorEdgeTable=new QTableWidget;
    authorEdgeTable->setObjectName("authorEdgeTable");
    authorEdgeTable->setColumnCount(4);
    authorEdgeTable->setHorizontalHeaderLabels({"Edge","Tail","Head","Wrap / period crossing"});
    authorEdgeTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    authorEdgeTable->setSelectionMode(QAbstractItemView::ExtendedSelection);
    authorEdgeTable->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    layout->addWidget(new QLabel("Edges")); layout->addWidget(authorEdgeTable,1);

    auto facetTools=new QHBoxLayout;
    auto makeFacet=new QPushButton("Make facet from selected edges");
    makeFacet->setObjectName("authorMakeFacet");
    auto reverseFacet=new QPushButton("Reverse selected facet");
    reverseFacet->setObjectName("authorReverseFacet");
    facetTools->addWidget(makeFacet); facetTools->addWidget(reverseFacet);
    layout->addLayout(facetTools);
    authorFacetTable=new QTableWidget;
    authorFacetTable->setObjectName("authorFacetTable");
    authorFacetTable->setColumnCount(4);
    authorFacetTable->setHorizontalHeaderLabels({"Facet","Oriented loop","Normal","Validity"});
    authorFacetTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    authorFacetTable->setSelectionMode(QAbstractItemView::ExtendedSelection);
    authorFacetTable->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    layout->addWidget(new QLabel("Facets - arrows in the viewport show oriented normals"));
    layout->addWidget(authorFacetTable,1);

    auto bodyTools=new QHBoxLayout;
    auto volume=new QLineEdit("1"); volume->setObjectName("authorBodyVolume");
    auto makeBody=new QPushButton("Assemble body from selected facets");
    makeBody->setObjectName("authorMakeBody");
    auto reverseBody=new QPushButton("Reverse selected body");
    reverseBody->setObjectName("authorReverseBody");
    bodyTools->addWidget(new QLabel("Target volume:")); bodyTools->addWidget(volume);
    bodyTools->addWidget(makeBody); bodyTools->addWidget(reverseBody);
    layout->addLayout(bodyTools);
    // 21k: valued properties of the selected elements: a keyword the
    // selection's element types take, its value (a color from the swatch
    // list, or a number or constant expression), Set and Clear.
    auto valueRow=new QHBoxLayout;
    auto valueKeyword=new QComboBox; valueKeyword->setObjectName("authorValueKeyword");
    valueKeyword->addItems({"color","frontcolor","backcolor","density","tag","original","pressure","volconst"});
    valueKeyword->setToolTip("Edges: color, density, original. Facets: color, frontcolor, backcolor, density "
                             "(surface tension), tag, original. Bodies: pressure, volconst, density, original. "
                             "Vertices: original.");
    auto valueText=new QLineEdit; valueText->setObjectName("authorValueText");
    valueText->setAccessibleName("Element value");
    valueText->setPlaceholderText("value: number or constant expression (parameters allowed)");
    auto valueColor=new QComboBox; valueColor->setObjectName("authorValueColor");
    valueColor->setAccessibleName("Color");
    valueColor->addItem("choose a color...",QString());
    for(const auto &item: Authoring::Expressions::colors()) {
        QPixmap swatch(12,12); swatch.fill(QColor(item.swatch.isEmpty()?QString("#000000"):item.swatch));
        valueColor->addItem(QIcon(swatch),QString("%1 (%2)").arg(item.name).arg(item.value),item.name);
    }
    auto setValue=new QPushButton("Set on selection"); setValue->setObjectName("authorSetValue");
    auto clearValue=new QPushButton("Clear"); clearValue->setObjectName("authorClearValue");
    ActionSpec valueManual;
    valueManual.manualFile="datafile.htm"; valueManual.manualAnchor="faces section";
    const auto valueUrl=Actions::manualUrl(valueManual,Actions::documentationRoot());
    auto valueHelp=new QPushButton("Element values manual"); valueHelp->setObjectName("authorValueManual");
    valueHelp->setProperty("manualUrl",valueUrl); valueHelp->setEnabled(!valueUrl.isEmpty());
    valueHelp->setToolTip(valueUrl.isEmpty()?QString("No local manual page found for datafile.htm"):valueUrl);
    connect(valueHelp,&QPushButton::clicked,this,[valueUrl] {
        if(!valueUrl.isEmpty()) QDesktopServices::openUrl(QUrl(valueUrl));
    });
    auto valueFromBuilder=new QPushButton("From builder"); valueFromBuilder->setObjectName("authorValueFromBuilder");
    valueFromBuilder->setToolTip("Put the Expression builder's expression in the value field (density, pressure, "
                                 "volconst: constant expressions, parameters allowed)");
    connect(valueFromBuilder,&QPushButton::clicked,this,[this,valueText] {
        if(expressionPanel) valueText->setText(expressionPanel->builder.preservingSource());
    });
    valueRow->addWidget(new QLabel("Element value:")); valueRow->addWidget(valueKeyword);
    valueRow->addWidget(valueText,1); valueRow->addWidget(valueFromBuilder); valueRow->addWidget(valueColor);
    valueRow->addWidget(setValue); valueRow->addWidget(clearValue); valueRow->addWidget(valueHelp);
    layout->addLayout(valueRow);
    connect(valueColor,&QComboBox::activated,this,[valueColor,valueText,valueKeyword](int index) {
        const auto name=valueColor->itemData(index).toString();
        if(name.isEmpty()) return;
        valueText->setText(name);
        if(!valueKeyword->currentText().contains("color")) valueKeyword->setCurrentText("color");
    });
    auto applyValue=[this,valueKeyword,valueText](bool clear) {
        if(!authorDocument) return;
        QString why;
        if(!authorDocument->setElementValue(valueKeyword->currentText(),clear?QString():valueText->text(),&why))
            findChild<QLabel *>("authorStatus")->setProperty("refusal","Value not set: "+why+".");
        renderAuthor();
    };
    connect(setValue,&QPushButton::clicked,this,[applyValue] { applyValue(false); });
    connect(clearValue,&QPushButton::clicked,this,[applyValue] { applyValue(true); });
    // 21l: element flags of the selected elements, each with the element
    // types whose reader takes it and its manual section.
    auto flagRow=new QHBoxLayout;
    auto flagKeyword=new QComboBox; flagKeyword->setObjectName("authorFlagKeyword");
    flagKeyword->setAccessibleName("Element flag");
    struct FlagInfo { const char *flag; const char *meaning; const char *anchor; };
    static const FlagInfo flagInfo[]={
        {"fixed","vertices, edges, facets: the solver does not move it","fixed vertex"},
        {"efixed","edges: fixed, spelled efixed (the vertex and facet readers ignore efixed)","fixed edge"},
        {"no_refine","edges, facets: refine does not subdivide it","no_refine"},
        {"bare","vertices, edges: no adjacent facet or edge expected (no warning)","bare vertex"},
        {"hit_partner","vertices: marked as hitting a partner_hitting boundary","vertices"},
        {"axial_point","vertices: fixed on a symmetry axis","axial_point"},
        {"noncontent","edges, facets: left out of body volume and content","noncontent"},
        {"no_display","facets: not drawn (a file's nodisplay spelling is kept)","nodisplay"}};
    for(const auto &info: flagInfo) {
        flagKeyword->addItem(info.flag,QString(info.anchor));
        flagKeyword->setItemData(flagKeyword->count()-1,QString(info.meaning),Qt::ToolTipRole);
    }
    flagKeyword->setToolTip("Vertices: fixed, bare, hit_partner, axial_point. Edges: fixed (or efixed), no_refine, bare, "
                            "noncontent. Facets: fixed, no_refine, noncontent, no_display (also spelled nodisplay). "
                            "Bodies take no flag.");
    auto flagMeaning=new QLabel; flagMeaning->setObjectName("authorFlagMeaning");
    auto setFlag=new QPushButton("Set flag on selection"); setFlag->setObjectName("authorSetFlag");
    auto clearFlag=new QPushButton("Clear flag"); clearFlag->setObjectName("authorClearFlag");
    auto flagHelp=new QPushButton("Element flag manual"); flagHelp->setObjectName("authorFlagManual");
    auto showFlag=[flagKeyword,flagMeaning,flagHelp](int index) {
        ActionSpec spec;
        spec.manualFile="elements.htm"; spec.manualAnchor=flagKeyword->itemData(index).toString();
        const auto url=Actions::manualUrl(spec,Actions::documentationRoot());
        flagHelp->setProperty("manualUrl",url); flagHelp->setEnabled(!url.isEmpty());
        flagHelp->setToolTip(url.isEmpty()?QString("No local manual page found for elements.htm"):url);
        flagMeaning->setText(flagKeyword->itemData(index,Qt::ToolTipRole).toString());
    };
    connect(flagKeyword,&QComboBox::currentIndexChanged,this,showFlag);
    showFlag(0);
    connect(flagHelp,&QPushButton::clicked,this,[flagHelp] {
        const auto url=flagHelp->property("manualUrl").toString();
        if(!url.isEmpty()) QDesktopServices::openUrl(QUrl(url));
    });
    auto applyFlag=[this,flagKeyword](bool on) {
        if(!authorDocument) return;
        QString why;
        if(!authorDocument->setElementFlag(flagKeyword->currentText(),on,&why))
            findChild<QLabel *>("authorStatus")->setProperty("refusal","Flag not set: "+why+".");
        renderAuthor();
    };
    connect(setFlag,&QPushButton::clicked,this,[applyFlag] { applyFlag(true); });
    connect(clearFlag,&QPushButton::clicked,this,[applyFlag] { applyFlag(false); });
    flagRow->addWidget(new QLabel("Element flag:")); flagRow->addWidget(flagKeyword);
    flagRow->addWidget(flagMeaning,1); flagRow->addWidget(setFlag); flagRow->addWidget(clearFlag);
    flagRow->addWidget(flagHelp);
    layout->addLayout(flagRow);
    // 21m: an extra attribute's initial value on the selected elements: the
    // attribute (declared in the Declarations dock), one cell per entry of
    // its shape, each a number or constant expression; Set writes them as
    // the reader's initializer.  The grid shows the value of the first
    // selected element that has one.
    auto attributeRow=new QHBoxLayout;
    auto attributeChoice=new QComboBox; attributeChoice->setObjectName("authorAttribute");
    attributeChoice->setAccessibleName("Extra attribute");
    attributeChoice->setToolTip("Declare extra attributes in the Declarations dock");
    auto attributeGrid=new QTableWidget; attributeGrid->setObjectName("authorAttributeEntries");
    attributeGrid->setAccessibleName("Extra attribute value entries");
    attributeGrid->setMaximumHeight(110);
    attributeGrid->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    auto attributeShape=new QLabel; attributeShape->setObjectName("authorAttributeShape");
    attributeShape->setWordWrap(true);
    auto setAttribute=new QPushButton("Set on selection"); setAttribute->setObjectName("authorSetAttribute");
    auto clearAttribute=new QPushButton("Clear"); clearAttribute->setObjectName("authorClearAttribute");
    auto attributeFromBuilder=new QPushButton("Cell from builder");
    attributeFromBuilder->setObjectName("authorAttributeFromBuilder");
    attributeFromBuilder->setToolTip("Put the Expression builder's expression in the current cell (a constant "
                                     "expression; parameters allowed)");
    ActionSpec attributeManualSpec;
    attributeManualSpec.manualFile="elements.htm"; attributeManualSpec.manualAnchor="extra attributes";
    const auto attributeUrl=Actions::manualUrl(attributeManualSpec,Actions::documentationRoot());
    auto attributeHelp=new QPushButton("Extra attribute manual"); attributeHelp->setObjectName("authorAttributeManual");
    attributeHelp->setProperty("manualUrl",attributeUrl); attributeHelp->setEnabled(!attributeUrl.isEmpty());
    attributeHelp->setToolTip(attributeUrl.isEmpty()?QString("No local manual page found for elements.htm"):attributeUrl);
    connect(attributeHelp,&QPushButton::clicked,this,[attributeUrl] {
        if(!attributeUrl.isEmpty()) QDesktopServices::openUrl(QUrl(attributeUrl));
    });
    connect(attributeFromBuilder,&QPushButton::clicked,this,[this,attributeGrid] {
        auto *cell=attributeGrid->currentItem();
        if(!cell && attributeGrid->rowCount() && attributeGrid->columnCount()) cell=attributeGrid->item(0,0);
        if(cell && expressionPanel) cell->setText(expressionPanel->builder.preservingSource());
    });
    connect(attributeChoice,&QComboBox::currentIndexChanged,this,[this] {
        if(auto *choice=findChild<QComboBox *>("authorAttribute"); choice && !choice->property("refreshing").toBool())
            renderAuthor();
    });
    auto applyAttribute=[this,attributeChoice,attributeGrid](bool clear) {
        if(!authorDocument) return;
        const auto id=attributeChoice->currentData().toString();
        const auto *item=authorDocument->model().attribute(id);
        QString why="choose a declared extra attribute";
        const auto text=item && !clear?Authoring::attributeInitializerText(item->sizes,attributeGridEntries(attributeGrid))
                                      :QString();
        if(!item || !authorDocument->setAttributeValue(id,text,&why))
            findChild<QLabel *>("authorStatus")->setProperty("refusal","Attribute value not set: "+why+".");
        attributeGrid->setProperty("loaded",QString());
        renderAuthor();
    };
    connect(setAttribute,&QPushButton::clicked,this,[applyAttribute] { applyAttribute(false); });
    connect(clearAttribute,&QPushButton::clicked,this,[applyAttribute] { applyAttribute(true); });
    auto attributeControls=new QVBoxLayout;
    auto attributeTop=new QHBoxLayout;
    attributeTop->addWidget(new QLabel("Extra attribute:")); attributeTop->addWidget(attributeChoice,1);
    attributeTop->addWidget(attributeFromBuilder); attributeTop->addWidget(setAttribute);
    attributeTop->addWidget(clearAttribute); attributeTop->addWidget(attributeHelp);
    attributeControls->addLayout(attributeTop);
    attributeControls->addWidget(attributeShape);
    attributeRow->addLayout(attributeControls,1);
    attributeRow->addWidget(attributeGrid,1);
    layout->addLayout(attributeRow);
    authorBodyTable=new QTableWidget;
    authorBodyTable->setObjectName("authorBodyTable");
    authorBodyTable->setColumnCount(4);
    authorBodyTable->setHorizontalHeaderLabels({"Body","Oriented facets","Target volume","Validity"});
    authorBodyTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    authorBodyTable->setSelectionMode(QAbstractItemView::SingleSelection);
    authorBodyTable->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    layout->addWidget(new QLabel("Bodies")); layout->addWidget(authorBodyTable,1);

    auto operations=new QHBoxLayout;
    auto connectVertices=new QPushButton("Connect selected vertices");
    connectVertices->setObjectName("authorConnect");
    auto reverseEdge=new QPushButton("Reverse selected edge");
    reverseEdge->setObjectName("authorReverseEdge");
    auto remove=new QPushButton("Delete selection"); remove->setObjectName("authorDelete");
    auto undo=new QPushButton("Author Undo"); undo->setObjectName("authorUndo");
    auto redo=new QPushButton("Author Redo"); redo->setObjectName("authorRedo");
    operations->addWidget(connectVertices); operations->addWidget(reverseEdge); operations->addWidget(remove);
    operations->addStretch(); operations->addWidget(undo); operations->addWidget(redo);
    layout->addLayout(operations);
    auto lifecycle=new QHBoxLayout;
    auto preview=new QPushButton("Preview in disposable engine"); preview->setObjectName("authorPreview");
    auto apply=new QPushButton("Apply to simulation"); apply->setObjectName("authorApply");
    // V13: the document saved as a datafile; Apply then loads that file, so
    // the session's history names a model the plain CLI can load.
    auto saveModel=new QPushButton("Save model .fe..."); saveModel->setObjectName("authorSaveModel");
    saveModel->setToolTip("Write the document's datafile source; it becomes the document's saved baseline");
    lifecycle->addWidget(preview); lifecycle->addWidget(apply); lifecycle->addWidget(saveModel);
    lifecycle->addStretch();
    layout->addLayout(lifecycle);
    // 21b: the runtime binding's state, and where the manual says what an
    // element's `original` (its datafile number) is.
    auto bindingRow=new QHBoxLayout;
    auto binding=new QLabel; binding->setObjectName("authorBinding"); binding->setWordWrap(true);
    binding->setTextInteractionFlags(Qt::TextSelectableByMouse|Qt::TextSelectableByKeyboard);
    binding->setAccessibleName("Author to engine binding");
    ActionSpec identityManual;
    identityManual.manualFile="elements.htm"; identityManual.manualAnchor="original";
    const auto identityUrl=Actions::manualUrl(identityManual,Actions::documentationRoot());
    auto identityHelp=new QPushButton("Element identity manual"); identityHelp->setObjectName("authorBindingManual");
    identityHelp->setProperty("manualUrl",identityUrl); identityHelp->setEnabled(!identityUrl.isEmpty());
    identityHelp->setToolTip(identityUrl.isEmpty()?QString("No local manual page found for elements.htm"):identityUrl);
    connect(identityHelp,&QPushButton::clicked,this,[identityUrl] {
        if(!identityUrl.isEmpty()) QDesktopServices::openUrl(QUrl(identityUrl));
    });
    bindingRow->addWidget(binding,1); bindingRow->addWidget(identityHelp);
    layout->addLayout(bindingRow);
    auto status=new QLabel; status->setObjectName("authorStatus"); status->setWordWrap(true);
    layout->addWidget(status);

    // 21a: the model text, synchronized with the tables and forms.
    auto textBox=new QGroupBox("Model text");
    auto textLayout=new QVBoxLayout(textBox);
    auto textHelp=new QLabel("The model's datafile text. Edit it and Apply text to update the tables and forms "
                             "(one Author history entry); text that is not applied, or invalid, stays exactly as "
                             "typed while the editors keep the last valid model. A widget edit rewrites only what it "
                             "changes: a token, the words of one line, or the lines of an added or removed "
                             "element or declaration with its comments.");
    textHelp->setWordWrap(true); textLayout->addWidget(textHelp);
    authorSourceView=new QPlainTextEdit; authorSourceView->setObjectName("authorSource");
    authorSourceView->setAccessibleName("Model text");
    authorSourceView->setLineWrapMode(QPlainTextEdit::NoWrap);
    authorSourceView->setMinimumHeight(140);
    textLayout->addWidget(authorSourceView,2);
    auto textState=new QLabel; textState->setObjectName("authorTextState"); textState->setWordWrap(true);
    textLayout->addWidget(textState);
    auto textRow=new QHBoxLayout;
    auto applyText=new QPushButton("Apply text"); applyText->setObjectName("authorApplyText");
    auto discardText=new QPushButton("Discard text edits"); discardText->setObjectName("authorDiscardText");
    auto format=new QPushButton("Format"); format->setObjectName("authorFormat");
    format->setToolTip("Replace kept text with the generated form (one Author history entry)");
    ActionSpec datafileManual;
    datafileManual.manualFile="datafile.htm";
    const auto manual=Actions::manualUrl(datafileManual,Actions::documentationRoot());
    auto help=new QPushButton("Datafile manual"); help->setObjectName("authorManual");
    help->setProperty("manualUrl",manual); help->setEnabled(!manual.isEmpty());
    help->setToolTip(manual.isEmpty()?QString("No local manual page found for datafile.htm"):manual);
    connect(help,&QPushButton::clicked,this,[manual] {
        if(!manual.isEmpty()) QDesktopServices::openUrl(QUrl(manual));
    });
    // 21c: the lexical rules the model text follows (comments, line
    // splicing, case, whitespace, identifiers).
    ActionSpec syntaxManual;
    syntaxManual.manualFile="syntax.htm"; syntaxManual.manualAnchor="lexical format";
    const auto syntax=Actions::manualUrl(syntaxManual,Actions::documentationRoot());
    auto syntaxHelp=new QPushButton("Syntax manual"); syntaxHelp->setObjectName("authorSyntaxManual");
    syntaxHelp->setProperty("manualUrl",syntax); syntaxHelp->setEnabled(!syntax.isEmpty());
    syntaxHelp->setToolTip(syntax.isEmpty()?QString("No local manual page found for syntax.htm"):syntax);
    connect(syntaxHelp,&QPushButton::clicked,this,[syntax] {
        if(!syntax.isEmpty()) QDesktopServices::openUrl(QUrl(syntax));
    });
    // An external change to the file: Reload replaces the document (a new
    // baseline), Compare shows the file's text here as typed text to Apply
    // or Discard, and doing nothing keeps the document.
    auto reload=new QPushButton("Reload from disk"); reload->setObjectName("authorReload");
    auto compare=new QPushButton("Compare with disk"); compare->setObjectName("authorCompare");
    for(auto *b: {applyText,discardText,format,reload,compare}) textRow->addWidget(b);
    textRow->addStretch(); textRow->addWidget(syntaxHelp); textRow->addWidget(help);
    textLayout->addLayout(textRow);
    layout->addWidget(textBox,2);

    // 21e: the text's #define macros with what each use reads as, one
    // replacement edit at a time (only its bytes change), and the files the
    // engine opens while it loads the model.
    auto macroBox=new QGroupBox("Datafile macros and startup files");
    auto macroLayout=new QVBoxLayout(macroBox);
    auto macroHelp=new QLabel("A #define macro is text the engine's lexer puts in place of each later use of its "
                              "name (case-sensitive; the latest definition wins; uses are rescanned). The editors "
                              "keep the name where a field uses it; the table says what each use reads as.");
    macroHelp->setWordWrap(true); macroLayout->addWidget(macroHelp);
    auto macroTable=new QTableWidget(0,5); macroTable->setObjectName("authorMacroTable");
    macroTable->setAccessibleName("Datafile macros");
    macroTable->setHorizontalHeaderLabels({"Macro","Replacement","Line","Uses","Read as"});
    macroTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    macroTable->setSelectionMode(QAbstractItemView::SingleSelection);
    macroTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    macroTable->horizontalHeader()->setStretchLastSection(true);
    macroTable->setMinimumHeight(90);
    macroLayout->addWidget(macroTable);
    auto macroRow=new QHBoxLayout;
    auto macroBody=new QLineEdit; macroBody->setObjectName("authorMacroBody");
    macroBody->setAccessibleName("Macro replacement");
    macroBody->setPlaceholderText("replacement text of the selected macro, e.g. (-cos(angle*pi/180))");
    auto setMacro=new QPushButton("Set replacement"); setMacro->setObjectName("authorSetMacro");
    setMacro->setToolTip("Rewrite only the selected macro's replacement bytes (one Author history entry)");
    auto macroFromBuilder=new QPushButton("From builder"); macroFromBuilder->setObjectName("authorMacroFromBuilder");
    macroFromBuilder->setToolTip("Copy the Expression builder's current source into the replacement field");
    ActionSpec macroManualSpec; macroManualSpec.manualFile="datafile.htm"; macroManualSpec.manualAnchor="macros";
    const auto macroUrl=Actions::manualUrl(macroManualSpec,Actions::documentationRoot());
    auto macroManual=new QPushButton("Macro manual"); macroManual->setObjectName("authorMacroManual");
    macroManual->setProperty("manualUrl",macroUrl); macroManual->setEnabled(!macroUrl.isEmpty());
    connect(macroManual,&QPushButton::clicked,this,[macroUrl] {
        if(!macroUrl.isEmpty()) QDesktopServices::openUrl(QUrl(macroUrl));
    });
    ActionSpec libraryManualSpec; libraryManualSpec.manualFile="datafile.htm"; libraryManualSpec.manualAnchor="load_library";
    const auto libraryUrl=Actions::manualUrl(libraryManualSpec,Actions::documentationRoot());
    auto libraryManual=new QPushButton("load_library manual"); libraryManual->setObjectName("authorLibraryManual");
    libraryManual->setProperty("manualUrl",libraryUrl); libraryManual->setEnabled(!libraryUrl.isEmpty());
    connect(libraryManual,&QPushButton::clicked,this,[libraryUrl] {
        if(!libraryUrl.isEmpty()) QDesktopServices::openUrl(QUrl(libraryUrl));
    });
    macroRow->addWidget(new QLabel("Replacement:")); macroRow->addWidget(macroBody,1);
    macroRow->addWidget(macroFromBuilder); macroRow->addWidget(setMacro);
    macroRow->addWidget(macroManual); macroRow->addWidget(libraryManual);
    macroLayout->addLayout(macroRow);
    auto startupState=new QLabel; startupState->setObjectName("authorStartupFiles"); startupState->setWordWrap(true);
    macroLayout->addWidget(startupState);
    layout->addWidget(macroBox,1);
    connect(macroTable,&QTableWidget::itemSelectionChanged,this,[this,macroTable,macroBody] {
        const int row=macroTable->currentRow();
        const auto &macros=authorDocument->macros();
        if(row>=0 && row<macros.size()) macroBody->setText(macros[row].body);
    });
    connect(macroFromBuilder,&QPushButton::clicked,this,[this,macroBody] {
        if(expressionPanel) macroBody->setText(expressionPanel->builder.preservingSource());
    });
    connect(setMacro,&QPushButton::clicked,this,[this,macroTable,macroBody,status] {
        QString why;
        const int row=macroTable->currentRow();
        if(row<0) status->setProperty("refusal",QString("Macro not set: select a macro."));
        else if(!authorDocument->setMacroBody(row,macroBody->text(),&why))
            status->setProperty("refusal","Macro not set: "+why+".");
        renderAuthor();
        if(row>=0 && row<macroTable->rowCount()) macroTable->selectRow(row);
    });
    connect(authorSourceView,&QPlainTextEdit::textChanged,this,[this] {
        if(!authorSourceView->property("refreshing").toBool()) renderAuthor();
    });
    connect(applyText,&QPushButton::clicked,this,[this,status] {
        QString why;
        if(!applyAuthorText(&why)) status->setProperty("refusal","Text not applied: "+why+".");
        renderAuthor();
    });
    connect(discardText,&QPushButton::clicked,this,[this] { discardAuthorText(); });
    connect(reload,&QPushButton::clicked,this,[this,status] {
        QString why;
        if(!reloadAuthorFile(&why)) status->setProperty("refusal","Not reloaded: "+why+".");
        renderAuthor();
    });
    connect(compare,&QPushButton::clicked,this,[this,status] {
        QString why;
        if(!compareAuthorFile(&why)) status->setProperty("refusal","Nothing to compare: "+why+".");
        renderAuthor();
    });
    connect(format,&QPushButton::clicked,this,[this,status] {
        QString why;
        if(!formatAuthorText(&why)) status->setProperty("refusal","Not formatted: "+why+".");
        renderAuthor();
    });

    authorDock=new QDockWidget("Author - document tools",this);
    authorDock->setObjectName("author"); authorDock->setWidget(panel);
    addDockWidget(Qt::LeftDockWidgetArea,authorDock);
    tabifyDockWidget(modelDock,authorDock);
    for(auto action:menuBar()->actions()) if(action->menu() && action->text()=="&Window")
        action->menu()->insertAction(action->menu()->actions().isEmpty()?nullptr:
                                     action->menu()->actions().first(),authorDock->toggleViewAction());

    auto mode=new QComboBox;
    mode->setObjectName("workspaceMode"); mode->addItems({"Explore / Evolve","Editor","Design"});
    findChild<QToolBar *>("workspace")->addWidget(mode);
    connect(mode,&QComboBox::currentIndexChanged,this,[this](int index) {
        // D-238: workspace 1 is the Editor; the Author docks stay hidden
        // until Task 33 removes them.
        if(index!=2) setDesignMode(false);
        if(index!=1) setEditorMode(false);
        setAuthorMode(false);
        if(index==1) setEditorMode(true);
        if(index==2) setDesignMode(true);
    });
    // Only a user's choice carries the open .fe across; programmatic switches
    // (templates, Detach, verification routes) keep their own documents.
    connect(mode,&QComboBox::activated,this,[this](int index) { followWorkspaceFile(index); });

    // V13: a new document never replaces unsaved author edits silently.
    auto keepUnsaved=[this] {
        return authorDocument->isDirty() &&
            !askDiscard("The Author model document has changes that are not saved to a .fe file.");
    };
    connect(saveModel,&QPushButton::clicked,this,[this] {
        const auto suggestion=authorDocument->savedModelPath().isEmpty()?
            QDir(QDir::currentPath()).filePath("model.fe"):authorDocument->savedModelPath();
        const auto path=QFileDialog::getSaveFileName(this,"Save Author model",suggestion,
                                                     "Evolver datafiles (*.fe)");
        QString why;
        if(!path.isEmpty() && !saveAuthorModel(path,&why))
            findChild<QLabel *>("authorStatus")->setProperty("refusal","Not saved: "+why);
        renderAuthor();
    });
    connect(openModel,&QPushButton::clicked,this,[this,status] {
        const auto path=QFileDialog::getOpenFileName(this,"Open datafile as Author model",QString(),
                                                     "Evolver datafiles (*.fe);;All files (*)");
        QString why;
        if(!path.isEmpty() && !openAuthorModel(path,&why)) status->setProperty("refusal","Not opened: "+why);
        renderAuthor();
    });
    connect(openDocument,&QPushButton::clicked,this,[this,status] {
        const auto path=QFileDialog::getOpenFileName(this,"Open author document",QString(),
                                                     "Author documents (*.evmodel.json *.json)");
        QString why;
        if(!path.isEmpty() && !openAuthorDocument(path,&why)) status->setProperty("refusal","Not opened: "+why);
        renderAuthor();
    });
    connect(saveDocument,&QPushButton::clicked,this,[this,status] {
        const auto suggestion=authorDocument->savedDocumentPath().isEmpty()?
            QDir(QDir::currentPath()).filePath("model.evmodel.json"):authorDocument->savedDocumentPath();
        const auto path=QFileDialog::getSaveFileName(this,"Save author document",suggestion,
                                                     "Author documents (*.evmodel.json)");
        QString why;
        if(!path.isEmpty() && !saveAuthorDocument(path,&why)) status->setProperty("refusal","Not saved: "+why);
        renderAuthor();
    });
    connect(empty,&QPushButton::clicked,this,[=] {
        if(keepUnsaved()) return;
        authorDocument->newEmpty(representation->currentText(),dimension->value());
        QStringList zero; for(int i=0;i<dimension->value();++i) zero<<"0";
        coordinates->setText(zero.join(", ")); renderAuthor();
    });
    connect(useTemplate,&QPushButton::clicked,this,[=] {
        if(keepUnsaved()) return;
        authorDocument->useTemplate(templates->currentText()); renderAuthor();
    });
    auto setSnap=[=] { authorDocument->setSnap(snap->isChecked(),grid->text()); };
    connect(snap,&QCheckBox::toggled,this,[=](bool) { setSnap(); });
    connect(grid,&QLineEdit::editingFinished,this,setSnap);
    connect(add,&QPushButton::clicked,this,[=] {
        const auto values=coordinateText(coordinates->text());
        if(values.size()!=authorDocument->model().settings.spaceDimension ||
                authorDocument->addVertex(values).isEmpty())
            status->setProperty("refusal","Vertex refused: enter one non-empty coordinate per model dimension.");
        renderAuthor();
    });
    connect(connectVertices,&QPushButton::clicked,this,[=] {
        const auto rows=authorVertexTable->selectionModel()->selectedRows();
        if(rows.size()!=2) { status->setProperty("refusal","Select exactly two vertex rows to connect."); renderAuthor(); return; }
        const auto &vertices=authorDocument->model().vertices;
        if(authorDocument->connect(vertices[rows[0].row()].authorId,
                                   vertices[rows[1].row()].authorId).isEmpty())
            status->setProperty("refusal","Edge refused: endpoints must differ and cannot duplicate an existing edge.");
        renderAuthor();
    });
    connect(reverseEdge,&QPushButton::clicked,this,[=] {
        const auto rows=authorEdgeTable->selectionModel()->selectedRows();
        if(rows.size()!=1 || !authorDocument->reverseEdge(authorDocument->model().edges[rows[0].row()].authorId))
            status->setProperty("refusal","Select exactly one edge to reverse.");
        renderAuthor();
    });
    connect(makeFacet,&QPushButton::clicked,this,[=] {
        QVector<Authoring::AuthorId> ids;
        for(const auto &index:authorEdgeTable->selectionModel()->selectedRows())
            if(index.row()<authorDocument->model().edges.size())
                ids<<authorDocument->model().edges[index.row()].authorId;
        QString why;
        if(authorDocument->makeFacet(ids,&why).isEmpty()) status->setProperty("refusal","Facet refused: "+why);
        renderAuthor();
    });
    connect(reverseFacet,&QPushButton::clicked,this,[=] {
        const auto rows=authorFacetTable->selectionModel()->selectedRows();
        if(rows.size()!=1 || !authorDocument->reverseFacet(
                authorDocument->model().facets[rows[0].row()].authorId))
            status->setProperty("refusal","Select exactly one facet to reverse.");
        renderAuthor();
    });
    connect(makeBody,&QPushButton::clicked,this,[=] {
        QVector<Authoring::AuthorId> ids;
        for(const auto &index:authorFacetTable->selectionModel()->selectedRows())
            if(index.row()<authorDocument->model().facets.size())
                ids<<authorDocument->model().facets[index.row()].authorId;
        QString why;
        if(authorDocument->makeBody(ids,volume->text(),&why).isEmpty())
            status->setProperty("refusal","Body refused: "+why);
        renderAuthor();
    });
    connect(reverseBody,&QPushButton::clicked,this,[=] {
        const auto rows=authorBodyTable->selectionModel()->selectedRows();
        if(rows.size()!=1 || !authorDocument->reverseBody(
                authorDocument->model().bodies[rows[0].row()].authorId))
            status->setProperty("refusal","Select exactly one body to reverse.");
        renderAuthor();
    });
    connect(volume,&QLineEdit::editingFinished,this,[=] {
        const auto rows=authorBodyTable->selectionModel()->selectedRows();
        if(rows.size()==1) authorDocument->setBodyVolume(
            authorDocument->model().bodies[rows[0].row()].authorId,volume->text());
        renderAuthor();
    });
    connect(preview,&QPushButton::clicked,this,[this] { previewAuthor(false); });
    connect(apply,&QPushButton::clicked,this,[this] { previewAuthor(true); });
    connect(remove,&QPushButton::clicked,this,[this,status] {
        if(!authorDocument->removeSelection()) status->setProperty("refusal","Nothing selected in the author document.");
        renderAuthor();
    });
    connect(undo,&QPushButton::clicked,this,[this] { authorDocument->undo(); renderAuthor(); });
    connect(redo,&QPushButton::clicked,this,[this] { authorDocument->redo(); renderAuthor(); });
    connect(authorVertexTable,&QTableWidget::itemChanged,this,[this](QTableWidgetItem *item) {
        if(authorVertexTable->property("refreshing").toBool() || item->column()==0) return;
        const auto &vertices=authorDocument->model().vertices;
        // Columns 1..N hold coordinates, or boundary parameters p1..pk for a
        // vertex on a boundary; the last column is the read-only domain.
        if(item->row()>=0 && item->row()<vertices.size() &&
                item->column()-1<vertices[item->row()].coordinates.size())
            authorDocument->setVertexCoordinate(vertices[item->row()].authorId,item->column()-1,item->text());
        renderAuthor();
    });
    auto select=[this] {
        if(authorVertexTable->property("refreshing").toBool()) return;
        EditorDocument::Selection selected;
        const auto &document=authorDocument->model();
        for(const auto &index:authorVertexTable->selectionModel()->selectedRows())
            if(index.row()<document.vertices.size()) selected.vertices<<document.vertices[index.row()].authorId;
        for(const auto &index:authorEdgeTable->selectionModel()->selectedRows())
            if(index.row()<document.edges.size()) selected.edges<<document.edges[index.row()].authorId;
        for(const auto &index:authorFacetTable->selectionModel()->selectedRows())
            if(index.row()<document.facets.size()) selected.facets<<document.facets[index.row()].authorId;
        for(const auto &index:authorBodyTable->selectionModel()->selectedRows())
            if(index.row()<document.bodies.size()) selected.bodies<<document.bodies[index.row()].authorId;
        authorDocument->setSelection(selected); renderAuthor();
        // 21b: one selected author element selects the engine element bound
        // to it; the binding label says why when there is none.
        const auto all=selected.vertices+selected.edges+selected.facets+selected.bodies;
        if(all.size()==1 && authorBinding.state==AuthorBinding::State::Bound) {
            QString message;
            const bool selectedInEngine=selectAuthorElement(all.first(),&message);
            findChild<QLabel *>("authorStatus")->setText(selectedInEngine?message:"Not selected in the simulation: "+message);
        }
    };
    connect(authorVertexTable,&QTableWidget::itemSelectionChanged,this,select);
    connect(authorEdgeTable,&QTableWidget::itemSelectionChanged,this,select);
    connect(authorFacetTable,&QTableWidget::itemSelectionChanged,this,select);
    connect(authorBodyTable,&QTableWidget::itemSelectionChanged,this,select);
    viewport->authorClicked=[this](const QPointF &point) {
        if(!authorMode) return;
        // V08-04: the workplane's X and Y are the space axes the projection
        // shows there; every other coordinate starts at 0.
        QVector<QString> values(authorDocument->model().settings.spaceDimension,"0");
        const int x=authorProjection.value(0,0),y=authorProjection.value(1,1);
        if(x>=0 && x<values.size()) values[x]=QString::number(point.x(),'g',17);
        if(y>=0 && y<values.size()) values[y]=QString::number(point.y(),'g',17);
        authorDocument->addVertex(values); renderAuthor();
    };
    auto undoShortcut=new QShortcut(QKeySequence::Undo,this);
    undoShortcut->setObjectName("authorUndoShortcut");
    connect(undoShortcut,&QShortcut::activated,this,[this] {
        if(authorMode && authorDocument->undo()) renderAuthor();
    });
    auto redoShortcut=new QShortcut(QKeySequence::Redo,this);
    redoShortcut->setObjectName("authorRedoShortcut");
    connect(redoShortcut,&QShortcut::activated,this,[this] {
        if(authorMode && authorDocument->redo()) renderAuthor();
    });
    buildExpressionPanel();
    buildDeclarationPanel();
    buildQuantityPanel();
    buildModelSettingsPanel();
    buildProgramPanel();
    setAuthorMode(false); renderAuthor();
}

void Shell::setAuthorMode(bool enabled)
{
    authorMode=enabled; viewport->authorMode=enabled;
    if(expressionDock) expressionDock->setVisible(enabled);
    if(declarationDock) declarationDock->setVisible(enabled);
    if(quantityDock) quantityDock->setVisible(enabled);
    if(settingsDock) settingsDock->setVisible(enabled);
    if(programDock) programDock->setVisible(enabled);
    if(authorDock) { authorDock->setVisible(enabled); if(enabled) authorDock->raise(); }
    if(!enabled) viewport->clearAuthorOverlay(); else renderAuthor();
    statusBar()->showMessage(enabled?
        "Author workspace - Undo/Redo changes only the author document; simulation is unchanged":
        "Explore / Evolve workspace - author document retained; simulation controls are live");
    viewport->update();
}

void Shell::renderAuthor()
{
    if(!authorDocument || !authorVertexTable || !authorEdgeTable ||
            !authorFacetTable || !authorBodyTable) return;
    const auto &document=authorDocument->model();
    const auto selected=authorDocument->selection();
    renderAuthorBinding();
    authorVertexTable->setProperty("refreshing",true);
    authorEdgeTable->setProperty("refreshing",true);
    authorFacetTable->setProperty("refreshing",true);
    authorBodyTable->setProperty("refreshing",true);
    QStringList headers{"Vertex"};
    // V08-04: above R^3 every axis is named x1..xN, as the datafile does.
    const bool highDimension=document.settings.spaceDimension>3;
    for(int axis=0;axis<document.settings.spaceDimension;++axis)
        headers<<(!highDimension?QString(QChar('X'+axis)):"x"+QString::number(axis+1));
    headers<<"Domain / assignments";
    authorVertexTable->setColumnCount(headers.size());
    authorVertexTable->setHorizontalHeaderLabels(headers);
    authorVertexTable->setRowCount(document.vertices.size());
    for(int row=0;row<document.vertices.size();++row) {
        const auto &vertex=document.vertices[row];
        auto label=new QTableWidgetItem(vertex.sourceLabel); label->setFlags(label->flags()&~Qt::ItemIsEditable);
        authorVertexTable->setItem(row,0,label);
        const bool onBoundary=!vertex.properties.boundary.isEmpty();
        for(int axis=0;axis<document.settings.spaceDimension;++axis) {
            auto cell=new QTableWidgetItem(axis<vertex.coordinates.size()?vertex.coordinates[axis]:QString());
            if(onBoundary) {
                // V07: a boundary vertex is edited by its parameters, not coordinates.
                cell->setBackground(QColor(40,70,110));
                cell->setToolTip(axis<vertex.coordinates.size()?"boundary parameter p"+QString::number(axis+1):
                                 "position comes from the boundary's coordinate functions");
                if(axis>=vertex.coordinates.size()) { cell->setText(QString::fromUtf8("—"));
                    cell->setFlags(cell->flags()&~Qt::ItemIsEditable); }
            }
            authorVertexTable->setItem(row,axis+1,cell);
        }
        QString domain=document.vertexDomain(vertex);
        const auto summary=document.propertySummary(vertex.properties);
        if(!summary.isEmpty()) domain+=" ["+summary+"]";
        auto domainCell=new QTableWidgetItem(domain);
        domainCell->setFlags(domainCell->flags()&~Qt::ItemIsEditable);
        authorVertexTable->setItem(row,document.settings.spaceDimension+1,domainCell);
        if(selected.vertices.contains(vertex.authorId))
            authorVertexTable->selectionModel()->select(authorVertexTable->model()->index(row,0),
                QItemSelectionModel::Select|QItemSelectionModel::Rows);
    }
    authorEdgeTable->setRowCount(document.edges.size());
    QHash<QString,QString> labels;
    for(const auto &vertex:document.vertices) labels.insert(vertex.authorId,vertex.sourceLabel);
    for(int row=0;row<document.edges.size();++row) {
        const auto &edge=document.edges[row];
        authorEdgeTable->setItem(row,0,new QTableWidgetItem(edge.sourceLabel));
        authorEdgeTable->setItem(row,1,new QTableWidgetItem(labels.value(edge.tail)));
        authorEdgeTable->setItem(row,2,new QTableWidgetItem(labels.value(edge.head)));
        // V08-03: the crossing this edge's wrap encodes.
        const bool wrapped=!edge.wrap.isEmpty() || !edge.wrapCode.isEmpty();
        // 21k: and its valued properties.
        QString wrapText=wrapped || document.torus()?document.edgeWrapText(edge):QString();
        if(const auto summary=document.propertySummary(edge.properties); !summary.isEmpty())
            wrapText+=(wrapText.isEmpty()?QString():QString(" "))+"["+summary+"]";
        authorEdgeTable->setItem(row,3,new QTableWidgetItem(wrapText));
        for(int col=0;col<4;++col) authorEdgeTable->item(row,col)->setFlags(
            authorEdgeTable->item(row,col)->flags()&~Qt::ItemIsEditable);
        if(selected.edges.contains(edge.authorId))
            authorEdgeTable->selectionModel()->select(authorEdgeTable->model()->index(row,0),
                QItemSelectionModel::Select|QItemSelectionModel::Rows);
    }
    const auto report=authorDocument->report();
    QHash<QString,QString> edgeLabels,facetLabels;
    for(const auto &edge:document.edges) edgeLabels.insert(edge.authorId,edge.sourceLabel);
    for(const auto &facet:document.facets) facetLabels.insert(facet.authorId,facet.sourceLabel);
    authorFacetTable->setRowCount(document.facets.size());
    for(int row=0;row<document.facets.size();++row) {
        const auto &facet=document.facets[row]; QStringList loop;
        for(const auto &reference:facet.boundary)
            loop<<(reference.reversed?"-":"+")+edgeLabels.value(reference.target,"?");
        const auto &item=report.facets[row];
        QString normal=item.hasNormal?QString("[%1, %2, %3]").arg(item.normal.x(),0,'g',4)
            .arg(item.normal.y(),0,'g',4).arg(item.normal.z(),0,'g',4):"not numeric/degenerate";
        // 21k: with a body whose volume is evaluated, which side the normal faces.
        if(item.hasNormal) for(const auto &b:report.bodies) if(b.volume) {
            for(const auto &body:document.bodies) if(body.authorId==b.authorId)
                for(const auto &reference:body.boundary) if(reference.target==facet.authorId)
                    normal+=QString((reference.reversed==(*b.volume<0))?" out of":" into")+" body "+b.label;
        }
        if(const auto summary=document.propertySummary(facet.properties); !summary.isEmpty()) loop<<"["+summary+"]";
        // V08-04: a simplex facet shows its ordered vertices and orientation.
        if(document.simplex()) {
            loop={"vertices "+item.vertices+" ("+item.orientation+")"};
            if(item.content) normal="oriented content "+QString::number(*item.content,'g',6);
            else if(!item.hasNormal) normal="orientation from vertex order";
        }
        const QStringList values{facet.sourceLabel,loop.join(' '),normal,
                                 item.valid?"valid":item.problem};
        for(int col=0;col<values.size();++col) {
            auto cell=new QTableWidgetItem(values[col]); cell->setFlags(cell->flags()&~Qt::ItemIsEditable);
            if(!item.valid) cell->setBackground(QColor(120,35,35));
            authorFacetTable->setItem(row,col,cell);
        }
        if(selected.facets.contains(facet.authorId))
            authorFacetTable->selectionModel()->select(authorFacetTable->model()->index(row,0),
                QItemSelectionModel::Select|QItemSelectionModel::Rows);
    }
    authorBodyTable->setRowCount(document.bodies.size());
    for(int row=0;row<document.bodies.size();++row) {
        const auto &body=document.bodies[row]; QStringList shell;
        for(const auto &reference:body.boundary)
            shell<<(reference.reversed?"-":"+")+facetLabels.value(reference.target,"?");
        const auto &item=report.bodies[row];
        QString validity=item.valid?"valid":item.problem;
        if(item.content) validity+="; oriented content "+QString::number(*item.content,'g',6);
        if(!item.orientation.isEmpty()) validity+="; "+item.orientation;
        QString bodyValues=item.targetVolume;
        if(!body.pressure.isEmpty()) bodyValues+=(bodyValues.isEmpty()?"":"; ")+QString("pressure ")+body.pressure;
        if(!body.volconst.isEmpty()) bodyValues+=(bodyValues.isEmpty()?"":"; ")+QString("volconst ")+body.volconst;
        if(body.density) bodyValues+=(bodyValues.isEmpty()?"":"; ")+QString("density ")+*body.density;
        if(!body.original.isEmpty()) bodyValues+=(bodyValues.isEmpty()?"":"; ")+QString("original ")+body.original;
        const QStringList values{body.sourceLabel,shell.join(' '),bodyValues,validity};
        for(int col=0;col<values.size();++col) {
            auto cell=new QTableWidgetItem(values[col]); cell->setFlags(cell->flags()&~Qt::ItemIsEditable);
            if(!item.valid) cell->setBackground(QColor(120,35,35));
            authorBodyTable->setItem(row,col,cell);
        }
        if(selected.bodies.contains(body.authorId))
            authorBodyTable->selectionModel()->select(authorBodyTable->model()->index(row,0),
                QItemSelectionModel::Select|QItemSelectionModel::Rows);
    }
    authorVertexTable->setProperty("refreshing",false);
    authorEdgeTable->setProperty("refreshing",false);
    authorFacetTable->setProperty("refreshing",false);
    authorBodyTable->setProperty("refreshing",false);
    auto undo=findChild<QPushButton *>("authorUndo"),redo=findChild<QPushButton *>("authorRedo");
    undo->setEnabled(authorDocument->canUndo()); redo->setEnabled(authorDocument->canRedo());
    undo->setText(authorDocument->canUndo()?"Author Undo: "+authorDocument->undoText():"Author Undo");
    redo->setText(authorDocument->canRedo()?"Author Redo: "+authorDocument->redoText():"Author Redo");
    // A refused tool action states why ahead of the summary until the next
    // render, so the reason is not replaced by the refresh that follows it.
    auto *statusLabel=findChild<QLabel *>("authorStatus");
    // 21a: a gesture the kept text cannot take says why, ahead of the
    // gesture's own generic message.
    const auto kept=authorDocument->takeRefusal();
    const auto refusal=kept.isEmpty()?statusLabel->property("refusal").toString():"Refused: "+kept;
    statusLabel->setProperty("refusal",QString());
    statusLabel->setText((refusal.isEmpty()?QString():refusal+" ")+QString("%1 V/E/F/B %2/%3/%4/%5%6. %7")
        .arg(report.summary).arg(document.vertices.size()).arg(document.edges.size())
        .arg(document.facets.size()).arg(document.bodies.size())
        .arg(authorDocument->isDirty()?QString(" - modified, not saved"):
             !authorFilePath.isEmpty()?" - saved as "+QFileInfo(authorFilePath).fileName():
             !authorDocument->savedModelPath().isEmpty()?
                 " - saved as "+QFileInfo(authorDocument->savedModelPath()).fileName():QString(" - baseline"))
        .arg(authorDocument->appliedMatchesDocument()?"Applied source matches this document.":
             "Simulation is separate; Preview/Apply is explicit."));
    // 21a: the model text pane follows the document unless text is typed.
    const bool pending=authorTextPending();
    if(authorSourceView && !pending) {
        const auto text=QString::fromUtf8(authorDocument->source()).replace("\r\n","\n");
        if(authorSourceView->toPlainText()!=text) {
            authorSourceView->setProperty("refreshing",true);
            authorSourceView->setPlainText(text);
            authorSourceView->setProperty("refreshing",false);
        }
        authorShownText=text;
    }
    if(auto *textState=findChild<QLabel *>("authorTextState")) {
        const auto &regions=authorDocument->sourceOnlyRegions();
        QStringList labels;
        for(const auto &region:regions) if(!labels.contains(region.label)) labels<<region.label;
        QString text;
        if(pending) {
            const auto typed=Authoring::SourceDocument::importRoot(authorSourceView->toPlainText().toUtf8(),{},
                                                                   &authorDocument->model());
            if(typed.currentTextValid())
                text=QString("Text edited and valid (%1 vertices, %2 edges, %3 facets, %4 bodies): Apply text to "
                             "update the editors, or Discard.")
                     .arg(typed.document().vertices.size()).arg(typed.document().edges.size())
                     .arg(typed.document().facets.size()).arg(typed.document().bodies.size());
            else {
                const auto d=typed.diagnostics().value(0);
                text=QString("Text not valid (line %1, column %2): %3. It stays as typed; the editors show the last "
                             "valid model.").arg(d.line).arg(d.column).arg(d.message);
            }
        } else if(authorDocument->textPreserved())
            text=QString("Text kept exactly as opened or typed; widget edits rewrite only the tokens they change.%1")
                 .arg(regions.isEmpty()?QString():
                      QString(" %1 region(s) are kept as source-only text, edited here: %2.")
                          .arg(regions.size()).arg(labels.join("; ")));
        else text="Text generated from the editors.";
        // 21d: an alias spelling stays as written; say what it reads as.
        QStringList spelled;
        if(!pending) for(const auto &alias:authorDocument->aliasSpellings()) {
            const auto entry=QString("%1 = %2 (%3)").arg(alias.spelling,alias.canonical,alias.meaning);
            if(!spelled.contains(entry)) spelled<<entry;
        }
        textState->setProperty("aliasSpellings",spelled);
        if(!spelled.isEmpty())
            text+=" Keyword spellings kept as written, each read as its canonical keyword: "+spelled.join("; ")+
                  " (Datafile manual).";
        if(authorFileChangedOnDisk())
            text+=" "+QFileInfo(authorFilePath).fileName()+" has changed on disk since it was opened or saved here: "
                  "Reload, Compare, or keep this document (a save over it asks first).";
        textState->setText(text);
    }
    // 21e: macros, startup files and the read section of the kept text.
    if(auto *macroTable=findChild<QTableWidget *>("authorMacroTable")) {
        const auto &macros=authorDocument->macros();
        const int keep=macroTable->currentRow();
        macroTable->setRowCount(macros.size());
        const auto source=authorDocument->source();
        auto lineOf=[&](qsizetype offset) { return int(source.left(offset).count('\n'))+1; };
        for(int row=0;row<macros.size();++row) {
            const auto &macro=macros[row];
            QStringList uses;
            QString readAs;
            for(const auto &use:macro.uses) {
                const auto where=authorDocument->ownerAt(use.source.byteBegin);
                const auto entry=QString("line %1 (%2)").arg(lineOf(use.source.byteBegin)).arg(where);
                if(!uses.contains(entry)) uses<<entry;
                if(readAs.isEmpty() && !use.inMacro) readAs=use.expansion;
            }
            if(readAs.isEmpty()) readAs=macro.uses.isEmpty()?QString("(not used)"):macro.uses.first().expansion;
            QString name=macro.name;
            if(macro.redefines>=0) name+=" (redefined)";
            if(macro.recursive) name+=" (endless)";
            const QStringList cells={name,macro.body,QString::number(lineOf(macro.source.byteBegin)),
                                     uses.isEmpty()?QString("none"):uses.join("; "),readAs};
            for(int column=0;column<cells.size();++column) {
                auto *item=new QTableWidgetItem(cells[column]);
                item->setToolTip(cells[column]);
                macroTable->setItem(row,column,item);
            }
        }
        if(keep>=0 && keep<macros.size()) macroTable->selectRow(keep);
        macroTable->setProperty("macroCount",int(macros.size()));
        // A new or changed text shows the selected macro's own replacement,
        // not text left from the previous one.
        const auto shown=qHash(source);
        if(macroTable->property("sourceHash").toUInt()!=shown) {
            macroTable->setProperty("sourceHash",uint(shown));
            if(auto *body=findChild<QLineEdit *>("authorMacroBody")) {
                const int row=macroTable->currentRow();
                body->setText(row>=0 && row<macros.size()?macros[row].body:QString());
            }
        }
    }
    if(auto *startupState=findChild<QLabel *>("authorStartupFiles")) {
        QStringList parts;
        const auto &settings=document.settings;
        if(settings.keepMacros) parts<<"keep_macros: the macros stay active for the read section and commands.";
        if(settings.keepOriginals) parts<<"keep_originals: engine element ids keep the datafile numbers.";
        if(settings.symmetricContent) parts<<"symmetric_content: body volumes use the symmetric divergence form.";
        const auto libraryRefusal=dynamicLibraryRefusal();
        for(const auto &library:settings.loadLibraries) {
            const auto found=engineFileResolution(library,"load_library");
            parts<<QString("load_library \"%1\": %2; %3.").arg(library,
                found.path.isEmpty()?"not found - "+found.why:"found at "+QDir::toNativeSeparators(found.path),
                libraryRefusal.isEmpty()?QString("the engine can load it"):"not applied: "+libraryRefusal);
        }
        for(const auto &parameter:document.parameters) if(!parameter.valueFile.isEmpty()) {
            const auto found=engineFileResolution(parameter.valueFile,"parameter_file");
            parts<<QString("parameter %1 parameter_file \"%2\": %3.").arg(parameter.name,parameter.valueFile,
                found.path.isEmpty()?"not found - "+found.why:"found at "+QDir::toNativeSeparators(found.path));
        }
        if(const auto &read=authorDocument->readSection(); read && read->hasCode)
            parts<<QString("Read section from line %1: a program, edited in the Program dock (Import read section).")
                   .arg(read->line);
        if(!authorDocument->keptSource().isEmpty())
            parts<<"Format is off: the generated text would drop "+authorDocument->keptSource().join(", ")+".";
        startupState->setText(parts.isEmpty()?QString("No macros, startup files or read program."):parts.join(" "));
    }
    const bool changedOnDisk=authorFileChangedOnDisk();
    if(auto *b=findChild<QPushButton *>("authorReload")) b->setEnabled(changedOnDisk);
    if(auto *b=findChild<QPushButton *>("authorCompare"))
        b->setEnabled(changedOnDisk && !pending && QFileInfo(authorFilePath).suffix().toLower()=="fe");
    // Typed text is applied or discarded before a save, as in the Program dock.
    for(const auto &name:{"authorSaveModel","authorSaveDocument"})
        if(auto *b=findChild<QPushButton *>(name)) b->setEnabled(!pending);
    if(auto *b=findChild<QPushButton *>("authorApplyText")) b->setEnabled(pending);
    if(auto *b=findChild<QPushButton *>("authorDiscardText")) b->setEnabled(pending);
    if(auto *b=findChild<QPushButton *>("authorFormat"))
        b->setEnabled(!pending && authorDocument->textPreserved() && authorDocument->sourceOnlyRegions().isEmpty() &&
                     authorDocument->keptSource().isEmpty());
    findChild<QPushButton *>("authorPreview")->setEnabled(report.valid && !authorValidation);
    findChild<QPushButton *>("authorApply")->setEnabled(report.valid && !authorValidation && engine && engine->ready);

    // V08-04: the edge-loop tools do not apply to a simplex model, whose
    // facets are vertex lists (Model settings - Simplex incidence).
    for(const auto &name:{"authorConnect","authorMakeFacet","authorReverseEdge"})
        if(auto *button=findChild<QPushButton *>(name)) button->setEnabled(!document.simplex());
    QVector<QVector3D> points; QVector<QPair<int,int>> edges;
    QVector<int> selectedVertices,selectedEdges; QHash<QString,int> indices;
    for(int i=0;i<document.vertices.size();++i) {
        const auto &vertex=document.vertices[i]; indices.insert(vertex.authorId,i);
        // V08-04: each viewport axis shows the space axis the projection
        // chooses (x1, x2, x3 by default); non-numeric text is drawn at 0.
        double xyz[3]={0,0,0};
        for(int view=0;view<3;++view) {
            const int axis=authorProjection.value(view,-1);
            if(axis<0 || axis>=vertex.coordinates.size()) continue;
            bool ok=false; const double value=vertex.coordinates[axis].toDouble(&ok);
            if(ok) xyz[view]=value;
        }
        points.append(QVector3D(xyz[0],xyz[1],xyz[2]));
        if(selected.vertices.contains(vertex.authorId)) selectedVertices<<i;
    }
    // V08-03: in a torus model with numeric periods a wrapped edge is drawn to
    // the translated copy of its head, and a facet through its edges' copies,
    // so the viewport shows each crossing; the cell outline is the parallelogram
    // of the first two period vectors.
    const auto cell=document.torus()?document.numericPeriods():std::nullopt;
    auto shift=[&](const QVector<int> &wrap,int sign) {
        QVector3D offset;
        if(!cell) return offset;
        for(int i=0;i<wrap.size() && i<cell->size();++i)
            for(int axis=0;axis<qMin(3,int((*cell)[i].size()));++axis)
                offset[axis]+=float(sign*wrap[i]*(*cell)[i][axis]);
        return offset;
    };
    const int firstCopy=points.size();
    QVector<QString> copyLabels;
    auto copyOf=[&](int vertex,const QVector3D &offset,const QString &label) {
        if(vertex<0 || offset.isNull()) return vertex;
        points.append(points[vertex]+offset); copyLabels<<label;
        return int(points.size()-1);
    };
    auto crossingLabel=[&](const QVector<int> &wrap,int sign) {
        QStringList parts;
        for(int i=0;i<wrap.size();++i) if(wrap[i]) parts<<QString(sign*wrap[i]>0?"+":"-")+"a"+QString::number(i+1);
        return parts.join(' ');
    };
    for(int i=0;i<document.edges.size();++i) {
        const auto &edge=document.edges[i];
        const int tail=indices.value(edge.tail,-1),head=indices.value(edge.head,-1);
        const auto offset=shift(edge.wrap,1);
        edges.append({tail,copyOf(head,offset,labels.value(edge.head)+" "+crossingLabel(edge.wrap,1))});
        if(selected.edges.contains(edge.authorId)) selectedEdges<<i;
    }
    QVector<Viewport::AuthorFacetOverlay> facets;
    // V08-04: a simplex model draws the projected edges of every facet (the
    // engine derives these edges; they are not author edges) and a triangle
    // for each 2-simplex.
    if(document.simplex()) {
        QSet<QPair<int,int>> drawn;
        for(int i=0;i<document.facets.size();++i) {
            const auto &facet=document.facets[i];
            QVector<int> corners;
            for(const auto &id:facet.vertices) corners<<indices.value(id,-1);
            for(int a=0;a<corners.size();++a) for(int b=a+1;b<corners.size();++b) {
                const auto pair=qMakePair(qMin(corners[a],corners[b]),qMax(corners[a],corners[b]));
                if(pair.first<0 || drawn.contains(pair)) continue;
                drawn.insert(pair); edges.append(pair);
            }
            if(corners.size()==3) {
                Viewport::AuthorFacetOverlay overlay;
                overlay.valid=report.facets[i].valid; overlay.hasNormal=report.facets[i].hasNormal;
                overlay.normal=report.facets[i].normal; overlay.centroid=report.facets[i].centroid;
                overlay.selected=selected.facets.contains(facet.authorId);
                overlay.vertices=corners;
                facets<<overlay;
            }
        }
    }
    for(int i=0;i<document.facets.size() && !document.simplex();++i) {
        Viewport::AuthorFacetOverlay overlay;
        overlay.valid=report.facets[i].valid; overlay.hasNormal=report.facets[i].hasNormal;
        overlay.normal=report.facets[i].normal; overlay.centroid=report.facets[i].centroid;
        overlay.selected=selected.facets.contains(document.facets[i].authorId);
        QVector<int> net(document.settings.spaceDimension,0);
        for(const auto &reference:document.facets[i].boundary) {
            const auto edgeIndex=std::find_if(document.edges.cbegin(),document.edges.cend(),
                [&](const auto &edge) { return edge.authorId==reference.target; });
            if(edgeIndex==document.edges.cend()) continue;
            const auto &vertex=reference.reversed?edgeIndex->head:edgeIndex->tail;
            overlay.vertices<<copyOf(indices.value(vertex,-1),shift(net,1),
                                     labels.value(vertex)+" "+crossingLabel(net,1));
            for(int k=0;k<net.size();++k) net[k]+=(reference.reversed?-1:1)*edgeIndex->wrap.value(k,0);
        }
        facets<<overlay;
    }
    QVector<QVector3D> outline;
    if(cell) {
        const auto axis=[&](int i) {
            QVector3D v;
            for(int k=0;i<cell->size() && k<qMin(3,int((*cell)[i].size()));++k) v[k]=float((*cell)[i][k]);
            return v;
        };
        outline={QVector3D(),axis(0),axis(0)+axis(1),axis(1)};
    }
    if(authorMode) {
        viewport->setAuthorOverlay(points,edges,selectedVertices,selectedEdges,facets);
        viewport->setAuthorPeriodic(cell?firstCopy:-1,copyLabels,outline);
    }
    // 21m: the extra attribute choices, and the value grid of the chosen one,
    // loaded from the first selected element that gives it a value whenever
    // the attribute or the selection changes (typed cells stay otherwise).
    if(auto *choice=findChild<QComboBox *>("authorAttribute")) {
        auto *grid=findChild<QTableWidget *>("authorAttributeEntries");
        auto *shape=findChild<QLabel *>("authorAttributeShape");
        const auto keep=choice->currentData().toString();
        choice->setProperty("refreshing",true);
        choice->clear();
        for(const auto &item: document.attributes)
            choice->addItem(item.name+" ("+item.element+" "+item.type+Authoring::attributeSizesText(item.sizes)+")",
                            item.authorId);
        const int index=choice->findData(keep);
        if(index>=0) choice->setCurrentIndex(index);
        choice->setProperty("refreshing",false);
        const auto *item=document.attribute(choice->currentData().toString());
        QString value,owner;
        if(item) {
            auto look=[&](const QVector<Authoring::AttributeValue> &extras,const QString &label) {
                if(!owner.isEmpty()) return;
                for(const auto &extra: extras) if(extra.attribute==item->authorId) { value=extra.value; owner=label; }
            };
            for(const auto &v: document.vertices) if(selected.vertices.contains(v.authorId)) look(v.properties.extras,"vertex "+v.sourceLabel);
            for(const auto &e: document.edges) if(selected.edges.contains(e.authorId)) look(e.properties.extras,"edge "+e.sourceLabel);
            for(const auto &f: document.facets) if(selected.facets.contains(f.authorId)) look(f.properties.extras,"facet "+f.sourceLabel);
            for(const auto &b: document.bodies) if(selected.bodies.contains(b.authorId)) look(b.extras,"body "+b.sourceLabel);
        }
        const QString key=(item?item->authorId+Authoring::attributeSizesText(item->sizes):QString())+"|"+
            selected.vertices.join(',')+selected.edges.join(',')+selected.facets.join(',')+selected.bodies.join(',')+
            "|"+value;
        if(grid && grid->property("loaded").toString()!=key) {
            grid->setProperty("loaded",key);
            if(item) shapeAttributeGrid(grid,*item,Authoring::parseAttributeInitializer(value,item->sizes).entries);
            else { grid->clear(); grid->setRowCount(0); grid->setColumnCount(0); }
        }
        if(shape) shape->setText(!item?QString(document.attributes.isEmpty()?"No extra attributes: declare one in "
                                     "the Declarations dock.":"Choose an extra attribute."):
            document.attributeDomain(*item)+(owner.isEmpty()?QString(" Select ")+item->element+
                "s and set their value; empty cells are 0.":" Showing "+owner+"'s value."));
    }
    if(declarationPanel) declarationPanel->refresh();
    if(quantityPanel) quantityPanel->refresh();
    if(settingsPanel) settingsPanel->refresh();
}

Authoring::FileResolution Shell::engineFileResolution(const QString &spelling,const QString &kind) const
{
    // The engine runs in its working directory with the EVOLVERPATH it was
    // launched with (engine.cpp); without one, this process's.
    if(engine && !engine->workingDirectory().isEmpty())
        return Authoring::resolveEngineFile(spelling,kind,QDir(engine->workingDirectory()).absolutePath(),
                                            engine->searchPath());
    return Authoring::resolveEngineFile(spelling,kind,QDir::currentPath(),qEnvironmentVariable("EVOLVERPATH"));
}

QString Shell::dynamicLibraryRefusal() const
{
    // src/userfunc.c load_library(): only an engine compiled with ENABLE_DLL
    // loads a library; any other stops the datafile with error 2204.  The
    // bridge publishes no dynamic_libraries capability, so it is unknown and
    // a load_library model is not sent to an engine.
    const auto capabilities=engine?engine->stateValues.value("capabilities").toObject():QJsonObject();
    if(capabilities.value("dynamic_libraries").toBool()) return {};
    return capabilities.contains("dynamic_libraries")?
        QString("the engine reports dynamic_libraries false: it was not compiled with ENABLE_DLL and would stop "
                "with error 2204"):
        QString("this engine does not report a dynamic_libraries capability, so it is not known to load "
                "libraries; builds without ENABLE_DLL (this repository's CMake defines none) stop with error 2204");
}

void Shell::previewAuthor(bool applyAfterValidation)
{
    if(!authorDocument || !engine || authorValidation) return;
    const auto report=authorDocument->report();
    if(!report.valid) { findChild<QLabel *>("authorStatus")->setText(report.summary); return; }
    // 21e: a file the engine opens while loading is named before any engine
    // runs: a dynamic library needs the capability, a parameter file must be
    // where the engine looks.
    const auto &model=authorDocument->model();
    if(!model.settings.loadLibraries.isEmpty()) {
        const auto refusal=dynamicLibraryRefusal();
        if(!refusal.isEmpty()) {
            findChild<QLabel *>("authorStatus")->setText("Refused: load_library \""+model.settings.loadLibraries.first()+
                                                         "\" - "+refusal);
            return;
        }
    }
    for(const auto &parameter:model.parameters) if(!parameter.valueFile.isEmpty()) {
        const auto found=engineFileResolution(parameter.valueFile,"parameter_file");
        if(found.path.isEmpty()) {
            findChild<QLabel *>("authorStatus")->setText("Refused: parameter "+parameter.name+" parameter_file "+
                found.why+"; the engine would stop with error 1356 (Cannot open parameter file).");
            return;
        }
    }
    if(engine->executablePath().isEmpty()) {
        findChild<QLabel *>("authorStatus")->setText("Preview unavailable: active engine path is unknown.");
        return;
    }
    authorValidation=new Authoring::DisposableValidation(this);
    auto validation=authorValidation;
    validation->completed=[this,validation,applyAfterValidation](const Authoring::ValidationResult &result) {
        if(validation!=authorValidation) return;
        authorValidation=nullptr;
        if(!result.accepted) {
            renderAuthor();
            findChild<QLabel *>("authorStatus")->setText("Disposable preview rejected: "+
                (result.failure.isEmpty()?QString("engine diagnostic"):result.failure));
            validation->deleteLater(); return;
        }
        // 21k: the disposable engine's body volumes at load.  A body whose
        // volume has the opposite sign of its target faces inward: the engine
        // would reach the target by turning the surface inside out (V14:
        // volume -1 against target 1).  Apply is refused; Preview says so.
        QStringList inward;
        for(const auto &entry: result.state.value("bodies").toArray()) {
            const auto body=entry.toObject();
            // Protocol v1 reals are decimal strings.
            const double volume=body.value("volume").toString().toDouble(),
                         target=body.value("target_volume").toString().toDouble();
            if(body.value("fixed_volume").toBool() && volume*target<0)
                inward<<QString("body %1 loads with volume %2 against target %3")
                           .arg(body.value("ordinal").toVariant().toString())
                           .arg(QString::number(volume,'g',6),QString::number(target,'g',6));
        }
        const QString inwardText=inward.isEmpty()?QString():
            inward.join("; ")+" in the disposable engine: its facets face inward, and the engine would turn the "
            "surface inside out to reach the target. Reverse body makes the normals point out";
        if(!applyAfterValidation) {
            renderAuthor();
            findChild<QLabel *>("authorStatus")->setText(inward.isEmpty()?
                QString("Disposable preview accepted. Active simulation unchanged."):
                "Disposable preview accepted with a warning: "+inwardText+". Active simulation unchanged.");
            validation->deleteLater(); return;
        }
        if(!inward.isEmpty()) {
            renderAuthor();
            findChild<QLabel *>("authorStatus")->setText("Apply refused: "+inwardText+". Active simulation unchanged.");
            transcript->appendPlainText("[Author Apply refused: "+inwardText+"]\n");
            validation->deleteLater(); return;
        }
        // V13: a document saved and unchanged since is applied from its own
        // file, so the load in History names a datafile the CLI can open;
        // otherwise a private candidate file holds the exact source.
        const auto source=authorDocument->source();
        const auto saved=authorDocument->savedModelPath();
        QFile savedFile(saved);
        const bool fromSaved=!saved.isEmpty() && !authorDocument->isDirty() &&
            savedFile.open(QIODevice::ReadOnly) && savedFile.readAll()==source;
        QString path=saved;
        bool written=fromSaved;
        if(!fromSaved) {
            delete authorApplyDirectory;
            authorApplyDirectory=new QTemporaryDir;
            path=authorApplyDirectory->isValid()
                ? QDir(authorApplyDirectory->path()).filePath("authored-model.fe"):QString();
            QSaveFile file(path);
            written=!path.isEmpty() && file.open(QIODevice::WriteOnly) &&
                    file.write(source)==source.size() && file.commit();
        }
        // 21b: the binding waits for the generation this load makes.
        const quint64 before=engine->stateGeneration;
        const bool applied=written && applyValidatedSource(path,source);
        if(applied) {
            beginAuthorBinding(before);
            modelOrigin=ModelOrigin::Author;
            modelLoadBytes=source;
            authorDocument->noteApplied(path);
            transcript->appendPlainText("[Author Apply: disposable preview passed; loading generated source. "
                                        "Author history remains separate from simulation topology.]\n");
        }
        validation->deleteLater(); renderAuthor();
        if(!applied)
            findChild<QLabel *>("authorStatus")->setText("Preview passed, but Apply could not load the candidate.");
    };
    // 21a: kept text is validated as it is; generated text from the model.
    if(authorDocument->textPreserved())
        validation->startDatafile(authorDocument->source(),engine->executablePath(),engine->workingDirectory());
    else
        validation->start(authorDocument->model(),engine->executablePath(),engine->workingDirectory());
    if(authorValidation) {
        renderAuthor();
        findChild<QLabel *>("authorStatus")->setText(applyAfterValidation?
            "Validating in a disposable engine before Apply...":"Validating in a disposable engine; active simulation unchanged...");
    }
}

bool Shell::saveAuthorModel(const QString &path,QString *why)
{
    if(!authorDocument || path.isEmpty()) { if(why) *why="there is no Author document"; return false; }
    const auto absolute=QFileInfo(path).absoluteFilePath();
    // A save refuses to write over a file of another kind (phase 19).
    const auto found=fileKind(absolute);
    if(found!=FileKind::Unknown && found!=FileKind::Datafile && found!=FileKind::DatafileWithDesign) {
        if(why) *why=QFileInfo(absolute).fileName()+" is "+fileKindName(found)+", not an Evolver datafile";
        return false;
    }
    const auto source=authorDocument->source();
    if(!writeAuthorFile(absolute,source,why)) return false;
    authorDocument->markSaved(absolute);
    transcript->appendPlainText("[Author model saved to "+QDir::toNativeSeparators(absolute)+
                                "; Apply now loads this file]");
    return true;
}

// ---- 21a: open, save and text/visual synchronization ------------------------------

bool Shell::authorFileChangedOnDisk() const
{
    if(authorFilePath.isEmpty()) return false;
    QFile file(authorFilePath);
    if(!file.open(QIODevice::ReadOnly)) return true;
    return file.size()!=authorFileBytes.size() || file.readAll()!=authorFileBytes;
}

bool Shell::writeAuthorFile(const QString &path,const QByteArray &bytes,QString *why)
{
    const auto absolute=QFileInfo(path).absoluteFilePath();
    // A file another program changed since this document last read or wrote
    // it is not replaced without consent.
    if(absolute==authorFilePath && QFileInfo::exists(absolute) && authorFileChangedOnDisk() &&
       !askDiscard(QFileInfo(absolute).fileName()+" has changed on disk since it was opened or saved here; "
                   "saving replaces those external changes.")) {
        if(why) *why=QFileInfo(absolute).fileName()+" changed on disk; it was not overwritten";
        return false;
    }
    QSaveFile file(absolute);
    if(!file.open(QIODevice::WriteOnly) || file.write(bytes)!=bytes.size() || !file.commit()) {
        if(why) *why="could not write "+absolute;
        return false;
    }
    authorFilePath=absolute; authorFileBytes=bytes;
    return true;
}

bool Shell::openAuthorModel(const QString &path,QString *why)
{
    if(!authorDocument) buildAuthorPanel();
    const auto absolute=QFileInfo(path).absoluteFilePath();
    QFile file(absolute);
    if(!file.open(QIODevice::ReadOnly)) { if(why) *why="could not read "+absolute; return false; }
    const auto bytes=file.readAll();
    if(authorDocument->isDirty() &&
       !askDiscard("The Author model document has changes that are not saved; opening "+
                   QFileInfo(absolute).fileName()+" would replace them.")) {
        if(why) *why="the unsaved Author changes were kept";
        return false;
    }
    QString problem;
    if(!authorDocument->openSource(bytes,absolute,&problem)) {
        if(why) *why=QFileInfo(absolute).fileName()+" is not a valid model at "+problem+"; nothing was changed";
        return false;
    }
    // The opened file is the saved baseline: Apply loads it by its own path.
    authorDocument->markSaved(absolute);
    authorFilePath=absolute; authorFileBytes=bytes;
    discardAuthorText();
    transcript->appendPlainText("[Author model opened from "+QDir::toNativeSeparators(absolute)+
                                "; its text is kept exactly]");
    return true;
}

bool Shell::openAuthorDocument(const QString &path,QString *why)
{
    if(!authorDocument) buildAuthorPanel();
    const auto absolute=QFileInfo(path).absoluteFilePath();
    QFile file(absolute);
    if(!file.open(QIODevice::ReadOnly)) { if(why) *why="could not read "+absolute; return false; }
    const auto bytes=file.readAll();
    if(authorDocument->isDirty() &&
       !askDiscard("The Author model document has changes that are not saved; opening "+
                   QFileInfo(absolute).fileName()+" would replace them.")) {
        if(why) *why="the unsaved Author changes were kept";
        return false;
    }
    QString problem;
    if(!authorDocument->openDocument(bytes,&problem)) {
        if(why) *why=QFileInfo(absolute).fileName()+": "+problem+"; nothing was changed";
        return false;
    }
    authorDocument->markDocumentSaved(absolute);
    authorFilePath=absolute; authorFileBytes=bytes;
    discardAuthorText();
    return true;
}

bool Shell::saveAuthorDocument(const QString &path,QString *why)
{
    if(!authorDocument || path.isEmpty()) { if(why) *why="there is no Author document"; return false; }
    const auto absolute=QFileInfo(path).absoluteFilePath();
    // A save refuses to write over a file of another kind (phase 19).
    const auto found=fileKind(absolute);
    if(found!=FileKind::Unknown) {
        if(why) *why=QFileInfo(absolute).fileName()+" is "+fileKindName(found)+", not an author document";
        return false;
    }
    if(!writeAuthorFile(absolute,authorDocument->serializeDocument(),why)) return false;
    authorDocument->markDocumentSaved(absolute);
    transcript->appendPlainText("[Author document saved to "+QDir::toNativeSeparators(absolute)+"]");
    return true;
}

bool Shell::reloadAuthorFile(QString *why)
{
    if(authorFilePath.isEmpty()) { if(why) *why="the document has no file"; return false; }
    const auto path=authorFilePath;
    return QFileInfo(path).suffix().toLower()=="fe"?openAuthorModel(path,why):openAuthorDocument(path,why);
}

bool Shell::compareAuthorFile(QString *why)
{
    if(!authorFileChangedOnDisk()) { if(why) *why="the file has not changed on disk"; return false; }
    if(QFileInfo(authorFilePath).suffix().toLower()!="fe") { if(why) *why="the file is not a datafile"; return false; }
    if(authorTextPending()) { if(why) *why="apply or discard the typed text first"; return false; }
    QFile file(authorFilePath);
    if(!file.open(QIODevice::ReadOnly)) { if(why) *why="could not read "+authorFilePath; return false; }
    authorSourceView->setPlainText(QString::fromUtf8(file.readAll()).replace("\r\n","\n"));
    renderAuthor();
    return true;
}

bool Shell::authorTextPending() const
{
    return authorSourceView && authorSourceView->toPlainText()!=authorShownText;
}

bool Shell::applyAuthorText(QString *why)
{
    if(!authorTextPending()) { if(why) *why="the text is unchanged"; return false; }
    auto bytes=authorSourceView->toPlainText().toUtf8();
    // The pane shows lines; the text's own newline style is kept.
    if(authorDocument->source().contains("\r\n")) bytes.replace("\n","\r\n");
    QString problem;
    QList<Authoring::SourceDiagnostic> diagnostics;
    if(!authorDocument->applyText(bytes,&problem,&diagnostics)) {
        if(why) *why="the text is not valid at "+problem+"; it stays as typed and the editors keep the last "
                     "valid model";
        return false;
    }
    authorShownText=authorSourceView->toPlainText();
    // 21b: an ambiguous identity is said where the text was applied.
    for(const auto &d: diagnostics)
        if(d.code=="identity_changed") {
            findChild<QLabel *>("authorStatus")->setProperty("refusal",d.message);
            transcript->appendPlainText("[Author text: "+d.message+"]");
        }
    renderAuthor();
    return true;
}

void Shell::discardAuthorText()
{
    if(!authorSourceView) return;
    authorSourceView->setProperty("refreshing",true);
    authorSourceView->setPlainText(QString::fromUtf8(authorDocument->source()).replace("\r\n","\n"));
    authorSourceView->setProperty("refreshing",false);
    authorShownText=authorSourceView->toPlainText();
    renderAuthor();
}

bool Shell::formatAuthorText(QString *why)
{
    if(authorTextPending()) { if(why) *why="apply or discard the typed text first"; return false; }
    if(!authorDocument->formatText(why)) return false;
    renderAuthor();
    return true;
}

bool Shell::applyValidatedSource(const QString &path,const QByteArray &source)
{
    if(seedSweepRunning())return false;
    QFile file(path);
    if(!file.open(QIODevice::ReadOnly)||file.readAll()!=source)return false;
    return openModel(path);
}
