#include "shell.h"
#include "authoring/editordocument.h"
#include "authoring/validation.h"
#include "declarations.h"
#include "engine.h"

#include <QAction>
#include <QCheckBox>
#include <QComboBox>
#include <QColor>
#include <QDir>
#include <QDockWidget>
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
    representation->addItems({"soapfilm","string"});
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

    auto instruction=new QLabel("Select two vertex rows, then Connect. Click the author workplane to place X/Y; use the table for exact and higher-dimensional coordinates.");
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
    authorEdgeTable->setColumnCount(3); authorEdgeTable->setHorizontalHeaderLabels({"Edge","Tail","Head"});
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
    auto remove=new QPushButton("Delete selection"); remove->setObjectName("authorDelete");
    auto undo=new QPushButton("Author Undo"); undo->setObjectName("authorUndo");
    auto redo=new QPushButton("Author Redo"); redo->setObjectName("authorRedo");
    operations->addWidget(connectVertices); operations->addWidget(remove);
    operations->addStretch(); operations->addWidget(undo); operations->addWidget(redo);
    layout->addLayout(operations);
    auto lifecycle=new QHBoxLayout;
    auto preview=new QPushButton("Preview in disposable engine"); preview->setObjectName("authorPreview");
    auto apply=new QPushButton("Apply to simulation"); apply->setObjectName("authorApply");
    lifecycle->addWidget(preview); lifecycle->addWidget(apply); lifecycle->addStretch();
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

    connect(empty,&QPushButton::clicked,this,[=] {
        authorDocument->newEmpty(representation->currentText(),dimension->value());
        QStringList zero; for(int i=0;i<dimension->value();++i) zero<<"0";
        coordinates->setText(zero.join(", ")); renderAuthor();
    });
    connect(useTemplate,&QPushButton::clicked,this,[=] {
        authorDocument->useTemplate(templates->currentText()); renderAuthor();
    });
    auto setSnap=[=] { authorDocument->setSnap(snap->isChecked(),grid->text()); };
    connect(snap,&QCheckBox::toggled,this,[=](bool) { setSnap(); });
    connect(grid,&QLineEdit::editingFinished,this,setSnap);
    connect(add,&QPushButton::clicked,this,[=] {
        const auto values=coordinateText(coordinates->text());
        if(values.size()!=authorDocument->model().settings.spaceDimension ||
                authorDocument->addVertex(values).isEmpty())
            status->setText("Vertex refused: enter one non-empty coordinate per model dimension.");
        renderAuthor();
    });
    connect(connectVertices,&QPushButton::clicked,this,[=] {
        const auto rows=authorVertexTable->selectionModel()->selectedRows();
        if(rows.size()!=2) { status->setText("Select exactly two vertex rows to connect."); return; }
        const auto &vertices=authorDocument->model().vertices;
        if(authorDocument->connect(vertices[rows[0].row()].authorId,
                                   vertices[rows[1].row()].authorId).isEmpty())
            status->setText("Edge refused: endpoints must differ and cannot duplicate an existing edge.");
        renderAuthor();
    });
    connect(makeFacet,&QPushButton::clicked,this,[=] {
        QVector<Authoring::AuthorId> ids;
        for(const auto &index:authorEdgeTable->selectionModel()->selectedRows())
            if(index.row()<authorDocument->model().edges.size())
                ids<<authorDocument->model().edges[index.row()].authorId;
        QString why;
        if(authorDocument->makeFacet(ids,&why).isEmpty()) status->setText("Facet refused: "+why);
        renderAuthor();
    });
    connect(reverseFacet,&QPushButton::clicked,this,[=] {
        const auto rows=authorFacetTable->selectionModel()->selectedRows();
        if(rows.size()!=1 || !authorDocument->reverseFacet(
                authorDocument->model().facets[rows[0].row()].authorId))
            status->setText("Select exactly one facet to reverse.");
        renderAuthor();
    });
    connect(makeBody,&QPushButton::clicked,this,[=] {
        QVector<Authoring::AuthorId> ids;
        for(const auto &index:authorFacetTable->selectionModel()->selectedRows())
            if(index.row()<authorDocument->model().facets.size())
                ids<<authorDocument->model().facets[index.row()].authorId;
        QString why;
        if(authorDocument->makeBody(ids,volume->text(),&why).isEmpty())
            status->setText("Body refused: "+why);
        renderAuthor();
    });
    connect(reverseBody,&QPushButton::clicked,this,[=] {
        const auto rows=authorBodyTable->selectionModel()->selectedRows();
        if(rows.size()!=1 || !authorDocument->reverseBody(
                authorDocument->model().bodies[rows[0].row()].authorId))
            status->setText("Select exactly one body to reverse.");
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
        if(!authorDocument->removeSelection()) status->setText("Nothing selected in the author document.");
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
        QVector<QString> values;
        values<<QString::number(point.x(),'g',17)<<QString::number(point.y(),'g',17);
        while(values.size()<authorDocument->model().settings.spaceDimension) values<<"0";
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
    setAuthorMode(false); renderAuthor();
}

void Shell::setAuthorMode(bool enabled)
{
    authorMode=enabled; viewport->authorMode=enabled;
    if(expressionDock) expressionDock->setVisible(enabled);
    if(declarationDock) declarationDock->setVisible(enabled);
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
    for(int axis=0;axis<document.settings.spaceDimension;++axis)
        headers<<(axis<3?QString(QChar('X'+axis)):"X"+QString::number(axis+1));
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
        for(int col=0;col<3;++col) authorEdgeTable->item(row,col)->setFlags(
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
        const QString normal=item.hasNormal?QString("[%1, %2, %3]").arg(item.normal.x(),0,'g',4)
            .arg(item.normal.y(),0,'g',4).arg(item.normal.z(),0,'g',4):"not numeric/degenerate";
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
        const QStringList values{body.sourceLabel,shell.join(' '),item.targetVolume,
                                 item.valid?"valid":item.problem};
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
    findChild<QLabel *>("authorStatus")->setText(QString("%1 V/E/F/B %2/%3/%4/%5%6. %7")
        .arg(report.summary).arg(document.vertices.size()).arg(document.edges.size())
        .arg(document.facets.size()).arg(document.bodies.size())
        .arg(authorDocument->isDirty()?" - modified":" - baseline")
        .arg(authorDocument->appliedMatchesDocument()?"Applied source matches this document.":
             "Simulation is separate; Preview/Apply is explicit."));
    findChild<QPushButton *>("authorPreview")->setEnabled(report.valid && !authorValidation);
    findChild<QPushButton *>("authorApply")->setEnabled(report.valid && !authorValidation && engine && engine->ready);

    QVector<QVector3D> points; QVector<QPair<int,int>> edges;
    QVector<int> selectedVertices,selectedEdges; QHash<QString,int> indices;
    for(int i=0;i<document.vertices.size();++i) {
        const auto &vertex=document.vertices[i]; indices.insert(vertex.authorId,i);
        double xyz[3]={0,0,0};
        for(int axis=0;axis<qMin(3,vertex.coordinates.size());++axis) {
            bool ok=false; const double value=vertex.coordinates[axis].toDouble(&ok);
            if(ok) xyz[axis]=value;
        }
        points.append(QVector3D(xyz[0],xyz[1],xyz[2]));
        if(selected.vertices.contains(vertex.authorId)) selectedVertices<<i;
    }
    for(int i=0;i<document.edges.size();++i) {
        edges.append({indices.value(document.edges[i].tail,-1),indices.value(document.edges[i].head,-1)});
        if(selected.edges.contains(document.edges[i].authorId)) selectedEdges<<i;
    }
    QVector<Viewport::AuthorFacetOverlay> facets;
    for(int i=0;i<document.facets.size();++i) {
        Viewport::AuthorFacetOverlay overlay;
        overlay.valid=report.facets[i].valid; overlay.hasNormal=report.facets[i].hasNormal;
        overlay.normal=report.facets[i].normal; overlay.centroid=report.facets[i].centroid;
        overlay.selected=selected.facets.contains(document.facets[i].authorId);
        for(const auto &reference:document.facets[i].boundary) {
            const auto edgeIndex=std::find_if(document.edges.cbegin(),document.edges.cend(),
                [&](const auto &edge) { return edge.authorId==reference.target; });
            if(edgeIndex==document.edges.cend()) continue;
            overlay.vertices<<indices.value(reference.reversed?edgeIndex->head:edgeIndex->tail,-1);
        }
        facets<<overlay;
    }
    if(authorMode) viewport->setAuthorOverlay(points,edges,selectedVertices,selectedEdges,facets);
    if(declarationPanel) declarationPanel->refresh();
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
        delete authorApplyDirectory;
        authorApplyDirectory=new QTemporaryDir;
        const auto path=authorApplyDirectory->isValid()
            ? QDir(authorApplyDirectory->path()).filePath("authored-model.fe"):QString();
        QSaveFile file(path);
        const bool applied=!path.isEmpty() && file.open(QIODevice::WriteOnly) &&
                file.write(authorDocument->source())==authorDocument->source().size() && file.commit() &&
                openModel(path);
        if(applied) {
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
