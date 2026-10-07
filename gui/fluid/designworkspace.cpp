#include "../shell.h"
#include "../actions.h"
#include "../ribbon.h"
#include "../docktitle.h"
#include "designcommands.h"
#include "browseroverlay.h"
#include "sketchpalette.h"
#include "../viewporthud.h"
#include "units.h"
#include "vecmath.h"
#include "profiles.h"
#include <QScopedValueRollback>
#include <QLineEdit>
#include <QPushButton>
#include <QLabel>
#include <QAction>
#include <QComboBox>
#include <QDockWidget>
#include <QFileInfo>
#include <QMenu>
#include <QMenuBar>
#include <QQuaternion>
#include <QScrollArea>
#include <QShortcut>
#include <QSpinBox>
#include <QStatusBar>
#include <QTimer>
#include <QToolBar>
#include <QTreeWidget>
#include <QSettings>
#include <QToolButton>
#include <QPainter>
#include <QVBoxLayout>
#include "../theme.h"

namespace {
struct SketchConstraintAction {
    const char *name;
    Fluid::ConstraintKind kind;
    bool pointAndCurve = false;
};
const SketchConstraintAction sketchConstraintActions[] = {
    {"horizontal", Fluid::ConstraintKind::Horizontal},
    {"coincident", Fluid::ConstraintKind::Coincident},
    {"tangent", Fluid::ConstraintKind::Tangent},
    {"equal", Fluid::ConstraintKind::Equal},
    {"parallel", Fluid::ConstraintKind::Parallel},
    {"perpendicular", Fluid::ConstraintKind::Perpendicular},
    {"fix", Fluid::ConstraintKind::Fixed},
    {"midpoint", Fluid::ConstraintKind::Midpoint},
    {"concentric", Fluid::ConstraintKind::Concentric},
    {"collinear", Fluid::ConstraintKind::Collinear},
    {"symmetric", Fluid::ConstraintKind::Symmetric},
    {"on_curve", Fluid::ConstraintKind::Coincident, true},
};
bool sketchConstraintApplicable(const Fluid::Sketch &sketch, const SketchConstraintAction &action,
                                const Fluid::SketchSelection &selection, QString *why)
{
    if (action.pointAndCurve && (selection.points.size() != 1 || selection.entities.size() != 1 || !selection.constraints.isEmpty())) {
        if (why)
            *why = "Select a point and a curve";
        return false;
    }
    Fluid::constraintsForSelection(sketch, action.kind, selection, 0, why);
    return Fluid::constraintApplicable(sketch, action.kind, selection);
}
class PropertiesExpandButton : public QToolButton {
public:
    using QToolButton::QToolButton;
    QSize sizeHint() const override
    {
        return QSize(24, 120);
    }
protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter painter(this);
        painter.translate(0, height());
        painter.rotate(-90);
        painter.drawText(QRect(0, 0, height(), width()), Qt::AlignCenter, text());
    }
};
}

int Shell::designFieldId(const QString &id, const QString &field)
{
    static QHash<QString, int> fields;
    const auto key = id + "/" + field;
    if (!fields.contains(key))
        fields[key] = int(fields.size());
    return fields[key];
}

void Shell::editSketch(const Fluid::Id &id)
{
    const Fluid::Sketch *found = nullptr;
    for (const auto &s : design.sketches)
        if (s.id == id)
            found = &s;
    if (!found)
        return;
    sketchEditing = id;
    auto evaluatorFor = [this](const Fluid::NewParameters &extra) {
        Fluid::FluidDesign d = design;
        for (const auto &p : extra)
            d.parameters.append({Authoring::newAuthorId(), p.first, p.second, false});
        return Fluid::Evaluator(d);
    };
    const QString session = Authoring::newAuthorId();
    auto commit = [this, id, session](const Fluid::Sketch &after, const QString &what, int key, const Fluid::NewParameters &extra) {
        Fluid::FluidDesign d = design;
        for (const auto &p : extra)
            d.parameters.append({Authoring::newAuthorId(), p.first, p.second, false});
        for (auto &s : d.sketches)
            if (s.id == id)
                s = after;
        // A synchronous Undo notification must not end this controller gesture.
        QScopedValueRollback<bool> committing(sketchCommitting, true);
        applyDesignEdit(d, what, key == 0 ? -1 : designFieldId(id, "sketch-gesture-" + session + "-" + QString::number(key)));
    };
    sketchController = std::make_unique<Fluid::SketchController>(*found, evaluatorFor, commit);
    viewport->sketchController = sketchController.get();
    QString why;
    viewport->sketchFrame = Fluid::sketchPlaneFrame(design, *found, &why).value_or(Fluid::PlaneFrame{});
    viewport->sketchUnit = Fluid::toSI(Fluid::Quantity::Length, design.units.length, 1);
    const double normal[] = {viewport->sketchFrame.n.x, viewport->sketchFrame.n.y, viewport->sketchFrame.n.z};
    viewport->standardView(normal);
    ribbon->setContextualVisible("SKETCH", true);
    viewport->designSelected.clear();
    if (!sketchPalette)
        sketchPalette = new SketchPalette(viewportCentre, this);
    viewport->setFocus();
    sketchPalette->show();
    sketchPalette->raise();
    viewport->sketchChanged();
    viewport->update();
}

bool Shell::newSketch(Fluid::SketchPlane plane, const QString &offset)
{
    Fluid::Sketch s;
    s.id = Authoring::newAuthorId();
    s.name = "Sketch " + QString::number(design.sketches.size() + 1);
    s.plane = plane;
    s.offset = offset;
    if (plane == Fluid::SketchPlane::Face) {
        s.faceFeature = designMovingFace.feature;
        s.faceIndex = designMovingFace.face;
    }
    s.points = {{0, 0, 0}};
    s.constraints = {{0, Fluid::ConstraintKind::Fixed, {0}, "0,0"}};
    QString why;
    if (!Fluid::sketchPlaneFrame(design, s, &why)) {
        statusBar()->showMessage(why);
        return false;
    }
    auto after = design;
    after.sketches.append(s);
    designSelection = s.id;
    sketchProfileIndex = 0;
    applyDesignEdit(after, "New sketch");
    if (design.features.isEmpty()) {
        auto parts = viewport->camera.decompose();
        parts.scale = Fluid::fromSI(Fluid::Quantity::Length, design.units.length, 1) * 0.5;
        for (int i = 0; i < 3; ++i)
            parts.translation[i] = 0;
        viewport->camera.compose(parts);
    }
    editSketch(s.id);
    return true;
}

void Shell::finishSketch()
{
    viewport->sketchController = nullptr;
    sketchController.reset();
    sketchEditing.clear();
    if (sketchPalette)
        sketchPalette->hide();
    if (viewport->hud)
        viewport->hud->sync(viewport->presentation, viewport->hasSnapshot(), viewport->snapshot().spaceDimension,
            viewport->sectionRefusal && viewport->sectionRefusal().isEmpty());
    if (auto chooser = viewportCentre->findChild<QWidget *>("sketchPlaneChooser"))
        chooser->hide();
    viewport->setDesignPlanePick(false);
    if (ribbon)
        ribbon->setContextualVisible("SKETCH", false);
    renderDesign();
}

bool Shell::runSketchAction(const QString &id)
{
    if (id == "design.sketch_new") {
        auto chooser = viewportCentre->findChild<QWidget *>("sketchPlaneChooser");
        if (!chooser) {
            chooser = new QWidget(viewportCentre);
            chooser->setObjectName("sketchPlaneChooser");
            chooser->setAutoFillBackground(true);
            auto layout = new QVBoxLayout(chooser);
            layout->addWidget(new QLabel("Choose sketch plane"));
            auto offset = new QLineEdit("0");
            offset->setObjectName("sketchPlaneOffset");
            layout->addWidget(offset);
            const QStringList names = {"XY", "XZ", "YZ", "Face"};
            for (int i = 0; i < names.size(); ++i) {
                auto button = new QPushButton(i == 3 ? "Pick a planar face" : names[i]);
                button->setObjectName("sketchPlane" + names[i]);
                layout->addWidget(button);
                connect(button, &QPushButton::clicked, this, [this, chooser, offset, i] {
                    viewport->setDesignPlanePick(false);
                    newSketch(Fluid::SketchPlane(i), offset->text());
                    chooser->hide();
                });
            }
            auto cancel = new QPushButton("Cancel");
            layout->addWidget(cancel);
            connect(cancel, &QPushButton::clicked, chooser, &QWidget::hide);
            connect(cancel, &QPushButton::clicked, this, [this] {
                viewport->setDesignPlanePick(false);
            });
            // A click on an origin plane in the viewport presses that plane's button.
            viewport->designPlanePicked = [chooser](int plane) {
                const QStringList planes = {"XY", "XZ", "YZ"};
                if (plane < 0 || plane >= planes.size())
                    return;
                if (auto button = chooser->findChild<QPushButton *>("sketchPlane" + planes[plane]))
                    button->click();
            };
            viewport->designPlanePickCancelled = [chooser] {
                chooser->hide();
            };
            // Esc cancels plane picking from any focus in the window, not only
            // the viewport's; enabled only while the planes show.
            auto escape = new QShortcut(QKeySequence(Qt::Key_Escape), this);
            escape->setObjectName("planePickEscape");
            escape->setContext(Qt::WindowShortcut);
            escape->setEnabled(false);
            connect(escape, &QShortcut::activated, this, [this, chooser] {
                viewport->setDesignPlanePick(false);
                chooser->hide();
            });
            viewport->designPlanePickChanged = [escape](bool on) {
                escape->setEnabled(on);
            };
        }
        chooser->findChild<QPushButton *>("sketchPlaneFace")->setEnabled(designMovingFace.hit);
        chooser->adjustSize();
        chooser->move(qMax(0, viewportCentre->width() - chooser->width() - 12), 12);
        chooser->show();
        chooser->raise();
        viewport->setDesignPlanePick(true);
        return true;
    }
    if (id == "design.sketch_edit") {
        editSketch(designSelection);
        return sketchController != nullptr && sketchEditing == designSelection;
    }
    if (id == "design.sketch_finish") {
        finishSketch();
        return true;
    }
    if (!sketchController)
        return false;
    if (id.startsWith("design.sketch_tool_")) {
        const QStringList tools = {"select", "line", "rectangle", "circle", "arc", "dimension"};
        const int index = tools.indexOf(id.mid(19));
        if (index < 0)
            return false;
        sketchController->setTool(Fluid::SketchTool(index));
    } else if (id == "design.sketch_construction") {
        sketchController->toggleConstruction();
    } else if (id == "design.sketch_delete_constraint") {
        sketchController->key(Qt::Key_Delete, Qt::NoModifier);
    } else {
        bool found = false;
        for (const auto &action : sketchConstraintActions)
            if (id == "design.sketch_constraint_" + QString(action.name)) {
                if (action.pointAndCurve && !sketchConstraintApplicable(sketchController->sketch(), action, sketchController->view().selection, nullptr))
                    return false;
                sketchController->applyConstraint(action.kind);
                found = true;
            }
        if (!found)
            return false;
    }
    viewport->sketchChanged();
    viewport->update();
    renderDesign();
    return true;
}

void Shell::setPropertiesCollapsed(bool collapsed)
{
    propertiesCollapsed = collapsed;
    auto current = propertiesDock->widget();
    current->hide();
    current->setParent(this);
    propertiesDock->setWidget(collapsed ? propertiesRail : propertiesScroll);
    propertiesDock->widget()->show();
    propertiesDock->titleBarWidget()->setVisible(!collapsed);
    propertiesDock->setMinimumWidth(collapsed ? 24 : 0);
    propertiesDock->setMaximumWidth(collapsed ? 24 : QWIDGETSIZE_MAX);
    if (!collapsed)
        resizeDocks({propertiesDock}, {330}, Qt::Horizontal);
    QSettings().setValue("design/propertiesCollapsed", collapsed);
}

void Shell::startUntitledDesign()
{
    if (!browser)
        buildDesignWorkspace();
    if (auto mode = findChild<QComboBox *>("workspaceMode"))
        mode->setCurrentIndex(2);
    design = Fluid::FluidDesign::empty();
    finishSketch();
    designPath.clear();
    designSelection.clear();
    designHidden.clear();
    designMeshPreview = false;
    designUndo.clear();
    designUndo.setClean();
    renderDesign();
    ribbon->setDocumentName("Untitled.fe");
}

void Shell::buildDesignWorkspace()
{
    if(browser) return;
    ribbon = new RibbonBar(Ribbon::build(Actions::all()));
    ribbon->setObjectName("designRibbon");
    ribbon->triggered = [this](const QString &id) {
        runRibbonAction(id);
    };
    ribbon->workspaceChosen = [this](int index) {
        if (auto mode = findChild<QComboBox *>("workspaceMode"))
            mode->setCurrentIndex(index);
    };
    viewport->sketchChanged = [this] {
        if (!sketchController)
            return;
        const auto &sketch = sketchController->sketch();
        const auto &selection = sketchController->view().selection;
        for (const auto &action : sketchConstraintActions) {
            const QString id = "design.sketch_constraint_" + QString(action.name);
            QString why;
            const bool enabled = sketchConstraintApplicable(sketch, action, selection, &why);
            const auto spec = Actions::find(id);
            ribbon->setActionEnabled(id, enabled, enabled && spec ? spec->title : why);
        }
        if (sketchPalette)
            sketchPalette->refresh();
    };
    connect(&designUndo, &QUndoStack::indexChanged, this, [this] {
        if (!sketchController || sketchCommitting)
            return;
        for (const auto &s : design.sketches)
            if (s.id == sketchEditing) {
                sketchController->reset(s);
                QString why;
                viewport->sketchFrame = Fluid::sketchPlaneFrame(design, s, &why).value_or(Fluid::PlaneFrame{});
                viewport->sketchChanged();
                viewport->update();
                return;
            }
        finishSketch();
    });
    designRunCount = new QSpinBox;
    designRunCount->setObjectName("designRunCount");
    designRunCount->setRange(1, 100000);
    designRunCount->setValue(10);
    designRunCount->setAccessibleName("Iterations to run");
    designRunCount->setToolTip("Iteration count used by Run");
    ribbon->addGroupWidget("STUDY", "RUN", designRunCount);
    ribbonHost = new QToolBar("Design ribbon", this);
    ribbonHost->setObjectName("designRibbonHost");
    ribbonHost->setMovable(false);
    ribbonHost->setFloatable(false);
    ribbonHost->addWidget(ribbon);
    addToolBarBreak(Qt::TopToolBarArea);
    addToolBar(Qt::TopToolBarArea, ribbonHost);
    ribbonHost->hide();
    connect(&designUndo,&QUndoStack::cleanChanged,this,[this](bool clean){
        if(auto mode=findChild<QComboBox *>("workspaceMode"))
            mode->setItemText(2,clean?"Design":"Design *");
        renderFiles();
    });
    browser = new BrowserOverlay(viewportCentre);
    browser->setObjectName("designBrowser");
    browser->tree()->setObjectName("designTree");
    browser->hide();
    browser->raise();
    auto tree = browser->tree();
    propertiesScroll = new QScrollArea;
    auto scroll = propertiesScroll;
    scroll->setWidgetResizable(true);
    propertiesDock=new QDockWidget("Properties",this);
    propertiesDock->setObjectName("designProperties");
    propertiesDock->setWidget(scroll);
    addDockWidget(Qt::RightDockWidgetArea,propertiesDock);
    DockTitle::install(propertiesDock);
    auto collapse = new QToolButton(propertiesDock->titleBarWidget());
    collapse->setObjectName("propertiesCollapse");
    collapse->setIcon(Theme::icon("ev-collapse"));
    collapse->setToolTip("Collapse Properties");
    propertiesDock->titleBarWidget()->layout()->addWidget(collapse);
    propertiesRail = new QWidget(this);
    propertiesRail->setFixedWidth(24);
    auto railLayout = new QVBoxLayout(propertiesRail);
    railLayout->setContentsMargins(0, 0, 0, 0);
    auto expand = new PropertiesExpandButton(propertiesRail);
    expand->setObjectName("propertiesExpand");
    expand->setText("PROPERTIES");
    expand->setToolTip("Expand Properties");
    railLayout->addWidget(expand);
    railLayout->addStretch();
    propertiesRail->hide();
    connect(collapse, &QToolButton::clicked, this, [this] {
        setPropertiesCollapsed(true);
    });
    connect(expand, &QToolButton::clicked, this, [this] {
        setPropertiesCollapsed(false);
    });
    designFluidDock = designPanelDock("Fluid setup", "designFluidDock");
    designMeshDock = designPanelDock("Mesh", "designMeshDock");
    designStudyDock = designPanelDock("Study", "designStudyDock");
    designResultsDock = designPanelDock("Results", "designResultsDock");
    connect(tree,&QTreeWidget::currentItemChanged,this,[this](QTreeWidgetItem *item) {
        designSelection=item?item->data(0,Qt::UserRole).toString():QString();
        // Never delete a QTreeWidgetItem while Qt is emitting its change signal.
        QTimer::singleShot(0,this,[this]{renderDesign();});
    });
    connect(tree,&QTreeWidget::itemChanged,this,[this](QTreeWidgetItem *item) {
        const auto id=item->data(0,Qt::UserRole).toString();
        if(!design.feature(id)) return;
        if(item->checkState(0)==Qt::Checked) designHidden.remove(id);
        else designHidden.insert(id);
        QTimer::singleShot(0,this,[this]{renderDesign();});
    });
    connect(tree,&QTreeWidget::customContextMenuRequested,this,[this,tree](QPoint pos) {
        auto item=tree->itemAt(pos);
        if(!item) return;
        const auto id=item->data(0,Qt::UserRole).toString();
        auto f=design.feature(id);
        if(!f) return;
        QMenu menu;
        auto suppress=menu.addAction("Suppress");
        suppress->setCheckable(true);
        suppress->setChecked(f->suppressed);
        if(menu.exec(tree->mapToGlobal(pos))==suppress) {
            auto after=design;
            for(auto &feature:after.features)
                if(feature.id==id) feature.suppressed=!feature.suppressed;
            applyDesignEdit(after,"Suppress feature");
        }
    });
    tree->reordered=[this,tree] {
        auto after=design;
        after.features.clear();
        auto parent=tree->topLevelItem(3);
        for(int i=0;i<parent->childCount();++i)
            if(auto f=design.feature(parent->child(i)->data(0,Qt::UserRole).toString()))
                after.features<<*f;
        QTimer::singleShot(0,this,[this,after]{applyDesignEdit(after,"Reorder features");});
    };
    QMenu *edit=nullptr;
    for(auto a:menuBar()->actions())
        if(a->menu() && QString(a->text()).remove('&')=="Edit") edit=a->menu();
    if(!edit) edit=menuBar()->addMenu("&Edit");
    auto undo=designUndo.createUndoAction(this,"Design Undo");
    undo->setObjectName("designUndo");
    edit->addAction(undo);
    auto redo=designUndo.createRedoAction(this,"Design Redo");
    redo->setObjectName("designRedo");
    edit->addAction(redo);
    for(auto widget:{static_cast<QWidget *>(browser),static_cast<QWidget *>(propertiesDock),static_cast<QWidget *>(viewport)}) {
        for(bool back:{true,false}) {
            auto shortcut=new QShortcut(QKeySequence(back?"Ctrl+Z":"Ctrl+Y"),widget);
            shortcut->setObjectName(back?"designUndoShortcut":"designRedoShortcut");
            shortcut->setContext(Qt::WidgetWithChildrenShortcut);
            connect(shortcut,&QShortcut::activated,this,[this,back] {
                if(designMode) {
                    if(back) designUndo.undo();
                    else designUndo.redo();
                }
            });
        }
    }
    designUndo.setClean();
    renderDesign();
    propertiesDock->hide();
    QMenu *file = nullptr;
    for (auto a : menuBar()->actions())
        if (a->menu() && QString(a->text()).remove('&') == "File")
            file = a->menu();
    if (file)
        for (const auto &id : QStringList{"new", "new_template", "open", "save", "save_as"}) {
            auto a = file->addAction(id == "new" ? "New design" : id == "new_template" ? "New design from template..." : id == "open" ? "Open design..." : id == "save" ? "Save design" : "Save design As...");
            a->setObjectName("designFile_" + id);
            connect(a, &QAction::triggered, this, [this, id] {
                runDesignAction("design." + id);
            });
        }
    setPropertiesCollapsed(QSettings().value("design/propertiesCollapsed", false).toBool());
    viewport->designPicked=[this](const auto &pick){pickDesignFace(pick);};
    viewport->designDragStarted=[this](int axis) {
        const auto f=design.feature(designSelection);
        if(!f)return false;
        bool ok=true;
        const auto component=axis==0?f->origin.x:axis==1?f->origin.y:f->origin.z;
        component.toDouble(&ok);
        if(viewport->designRotate)
            for(const auto &s:{f->rotationAxis.x,f->rotationAxis.y,f->rotationAxis.z,f->rotationDegrees}) {
                bool numeric;
                s.toDouble(&numeric);
                ok&=numeric;
            }
        if(!ok) {
            statusBar()->showMessage("origin is an expression; edit it in Properties");
            return false;
        }
        designDragBefore=design;
        return true;
    };
    viewport->designDragged=[this](int axis,double distance,double degrees,bool finished) {
        auto after=designDragBefore;
        for(auto &f:after.features)if(f.id==designSelection) {
            if(!viewport->designRotate) {
                if(distance==0)continue;
                auto component=axis==0?&f.origin.x:axis==1?&f.origin.y:&f.origin.z;
                *component=QString::number(component->toDouble()+Fluid::fromSI(Fluid::Quantity::Length,design.units.length,distance),'g',17);
            } else {
                if(degrees==0)continue;
                auto old=QQuaternion::fromAxisAndAngle(float(f.rotationAxis.x.toDouble()),float(f.rotationAxis.y.toDouble()),float(f.rotationAxis.z.toDouble()),float(f.rotationDegrees.toDouble()));
                const auto rotation=QQuaternion::fromAxisAndAngle(axis==0?1.f:0,axis==1?1.f:0,axis==2?1.f:0,float(degrees))*old;
                QVector3D a;
                float angle;
                rotation.getAxisAndAngle(&a,&angle);
                if(a.lengthSquared()==0)a=QVector3D(0,0,1);
                f.rotationAxis={QString::number(a.x(),'g',17),QString::number(a.y(),'g',17),QString::number(a.z(),'g',17)};
                f.rotationDegrees=QString::number(angle,'g',17);
            }
        }
        if(finished) {
            design=designDragBefore;
            applyDesignEdit(after,viewport->designRotate?"Rotate feature":"Move feature");
        } else {
            design=after;
            renderDesign();
        }
    };
    auto place=edit->addAction("Place on face");
    place->setObjectName("designPlaceOnFace");
    connect(place,&QAction::triggered,this,[this]{
        if(designMode&&!designSelection.isEmpty()) {
            designPlaceStage=1;
            statusBar()->showMessage("Pick the moving feature face, then a target face");
        }
    });
}

void Shell::setDesignMode(bool on)
{
    if(on && !browser) buildDesignWorkspace();
    if(!browser || designMode==on) return;
    if (on)
        setProperty("beforeDesignLayout", saveState());
    if (!on)
        QSettings().setValue("layout/design", saveState());
    designMode=on;
    if (!on)
        finishSketch();
    viewport->setCameraMode(on?CameraMode::Local:CameraMode::Engine);
    // Preserve the user's dock layout while the design owns the centre view.
    for(auto dock:findChildren<QDockWidget *>()) {
        if (dock == propertiesDock || dock == designFluidDock || dock == designMeshDock ||
            dock == designStudyDock || dock == designResultsDock)
            continue;
        if(on) {
            dock->setProperty("beforeDesignVisible",dock->isVisible());
            dock->hide();
        } else if(dock->property("beforeDesignVisible").toBool()) dock->show();
    }
    for (const char *name : {"workflow", "workspace"})
        if (auto bar = findChild<QToolBar *>(name)) {
            if (on) {
                bar->setProperty("beforeDesignVisible", bar->isVisible());
                bar->hide();
            } else if (bar->property("beforeDesignVisible").toBool()) {
                bar->show();
            }
        }
    ribbonHost->setVisible(on);
    if (on)
        ribbon->setDocumentName(designPath.isEmpty() ? "Untitled" : QFileInfo(designPath).fileName());
    browser->setVisible(on);
    propertiesDock->setVisible(on);
    for (auto dock : {designFluidDock, designMeshDock, designStudyDock, designResultsDock})
        dock->hide();
    if (on) {
        const bool restored = QSettings().contains("layout/design") &&
            restoreState(QSettings().value("layout/design").toByteArray());
        if (!restored)
            resizeDocks({propertiesDock}, {330}, Qt::Horizontal);
    } else {
        restoreState(property("beforeDesignLayout").toByteArray());
    }
    for(auto shortcut:findChildren<QShortcut *>()) {
        if(shortcut->objectName().startsWith("design")) shortcut->setEnabled(on);
        if(shortcut->objectName().startsWith("author")) shortcut->setEnabled(!on);
    }
    for(auto name:{"designUndo","designRedo"})
        if(auto a=findChild<QAction *>(name)) a->setVisible(on);
    if(on) {
        renderDesign();
        viewport->fit();
    }
    refreshDesignGhosts();
    statusBar()->showMessage(on?"Design workspace - local document, local camera, Design Undo":"Design document retained");
}

bool Shell::runRibbonAction(const QString &id)
{
    if (id == "evolve.go")
        return runAction("evolve.go", {{"count", QString::number(designRunCount->value())}}, "Design ribbon");
    if (id == "design.undo") {
        designUndo.undo();
        return true;
    }
    if (id == "design.redo") {
        designUndo.redo();
        return true;
    }
    if (id == "viewport.section") {
        statusBar()->showMessage(viewport->sectionRefusal ? viewport->sectionRefusal() : QString("Section plane requires the Explore / Evolve engine viewport"));
        return false;
    }
    return runDesignAction(id);
}
