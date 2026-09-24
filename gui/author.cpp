#include "shell.h"
#include "authoring/editordocument.h"
#include "authoring/validation.h"
#include "declarations.h"
#include "quantities.h"
#include "modelsettings.h"
#include "engine.h"

#include <QAction>
#include <QCheckBox>
#include <QComboBox>
#include <QColor>
#include <QDir>
#include <QDockWidget>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QHeaderView>
#include <QItemSelectionModel>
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
    auto status=new QLabel; status->setObjectName("authorStatus"); status->setWordWrap(true);
    layout->addWidget(status);

    authorDock=new QDockWidget("Author - document tools",this);
    authorDock->setObjectName("author"); authorDock->setWidget(panel);
    addDockWidget(Qt::LeftDockWidgetArea,authorDock);
    tabifyDockWidget(modelDock,authorDock);
    for(auto action:menuBar()->actions()) if(action->menu() && action->text()=="&Window")
        action->menu()->insertAction(action->menu()->actions().isEmpty()?nullptr:
                                     action->menu()->actions().first(),authorDock->toggleViewAction());

    auto mode=new QComboBox;
    mode->setObjectName("workspaceMode"); mode->addItems({"Explore / Evolve","Author"});
    findChild<QToolBar *>("workspace")->addWidget(mode);
    connect(mode,&QComboBox::currentIndexChanged,this,[this](int index) { setAuthorMode(index==1); });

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
    connect(undoShortcut,&QShortcut::activated,this,[this] {
        if(authorMode && authorDocument->undo()) renderAuthor();
    });
    auto redoShortcut=new QShortcut(QKeySequence::Redo,this);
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
        authorEdgeTable->setItem(row,3,new QTableWidgetItem(wrapped || document.torus()?
                                                            document.edgeWrapText(edge):QString()));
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
        const QStringList values{body.sourceLabel,shell.join(' '),item.targetVolume,validity};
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
    const auto refusal=statusLabel->property("refusal").toString();
    statusLabel->setProperty("refusal",QString());
    statusLabel->setText((refusal.isEmpty()?QString():refusal+" ")+QString("%1 V/E/F/B %2/%3/%4/%5%6. %7")
        .arg(report.summary).arg(document.vertices.size()).arg(document.edges.size())
        .arg(document.facets.size()).arg(document.bodies.size())
        .arg(authorDocument->isDirty()?QString(" - modified, not saved"):
             !authorDocument->savedModelPath().isEmpty()?
                 " - saved as "+QFileInfo(authorDocument->savedModelPath()).fileName():QString(" - baseline"))
        .arg(authorDocument->appliedMatchesDocument()?"Applied source matches this document.":
             "Simulation is separate; Preview/Apply is explicit."));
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
    if(declarationPanel) declarationPanel->refresh();
    if(quantityPanel) quantityPanel->refresh();
    if(settingsPanel) settingsPanel->refresh();
}

void Shell::previewAuthor(bool applyAfterValidation)
{
    if(!authorDocument || !engine || authorValidation) return;
    const auto report=authorDocument->report();
    if(!report.valid) { findChild<QLabel *>("authorStatus")->setText(report.summary); return; }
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
        if(!applyAfterValidation) {
            renderAuthor();
            findChild<QLabel *>("authorStatus")->setText("Disposable preview accepted. Active simulation unchanged.");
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
        const bool applied=written && openModel(path);
        if(applied) {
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
    if(found!=FileKind::Unknown && found!=FileKind::Datafile) {
        if(why) *why=QFileInfo(absolute).fileName()+" is "+fileKindName(found)+", not an Evolver datafile";
        return false;
    }
    const auto source=authorDocument->source();
    QSaveFile file(absolute);
    if(!file.open(QIODevice::WriteOnly) || file.write(source)!=source.size() || !file.commit()) {
        if(why) *why="could not write "+absolute;
        return false;
    }
    authorDocument->markSaved(absolute);
    transcript->appendPlainText("[Author model saved to "+QDir::toNativeSeparators(absolute)+
                                "; Apply now loads this file]");
    return true;
}
