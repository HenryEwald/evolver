#include "../motion.h"
#include "../motionwidgets.h"
#include "../tutorial/player.h"
#include "../appsettings.h"
#include "../settings/settingsstore.h"
#include "placefluid.h"
#include "placefluidpanel.h"
#include "../shell.h"
#include "../cad/cadshell.h"
#include "../workspacechrome.h"
#include "../criticalpanel.h"
#include "../actions.h"
#include "../ribbon.h"
#include "../researchpanel.h"
#include "../docktitle.h"
#include "../menulayout.h"
#include "../responsive.h"
#include "designcommands.h"
#include "commandwiring.h"
#include "browseroverlay.h"
#include "sketchpalette.h"
#include "sectionpanel.h"
#include "overlaylayout.h"
#include "accelerationpanel.h"
#include "historybar.h"
#include "startcard.h"
#include "tankfamilypanel.h"
#include "../cad/planarcavitypanel.h"
#include "spinpanel.h"
#include "../viewporthud.h"
#include "units.h"
#include "vecmath.h"
#include "profiles.h"
#include "datafilepanel.h"
#include "../authoring/editordocument.h"
#include <QScopedValueRollback>
#include <QCryptographicHash>
#include <QDialog>
#include <QElapsedTimer>
#include <QFile>
#include <QFontDatabase>
#include <QHBoxLayout>
#include <QMessageBox>
#include <QPlainTextEdit>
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
#include <QScrollBar>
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
#include "../export/sequencepanel.h"
#include "../export/stlexportpanel.h"

namespace {
struct DesignTask {
    const char *tab;
    const char *panel;
    QDockWidget *Shell::*dock;
};
const DesignTask designTasks[] = {
    {"DESIGN", "Properties", &Shell::propertiesDock},
    {"FLUID", "Fluid setup", &Shell::designFluidDock},
    {"MESH", "Mesh", &Shell::designMeshDock},
    {"STUDY", "Study", &Shell::designStudyDock},
    {"RESULTS", "Results", &Shell::designResultsDock},
    {"RESEARCH", "Research", &Shell::designResearchDock}
};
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
    {"curvature", Fluid::ConstraintKind::Curvature},
};
bool sketchConstraintApplicable(const Fluid::Sketch &sketch, const SketchConstraintAction &action,
                                const Fluid::SketchSelection &selection, QString *why)
{
    if (action.pointAndCurve && (selection.points.size() != 1 || selection.entities.size() != 1 || !selection.constraints.isEmpty())) {
        if (why)
            *why = "Select a point and a curve";
        return false;
    }
    if (!selection.constraints.isEmpty()) {
        if (why)
            *why = "Select geometry, not constraint labels";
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

// What the Datafile dock shows depends on the design and the user's text.
QByteArray datafileHash(const Fluid::FluidDesign &design)
{
    return QCryptographicHash::hash(design.serialize() + '\0' + design.userText, QCryptographicHash::Sha256);
}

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
    if (sketchEditing.isEmpty())
        designSelectionBeforeSketch = designSelection;
    designSelection = id;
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
    viewport->sketchUnit = Fluid::toSI(Fluid::Quantity::Length, Fluid::effectiveUnits(design.units).length, 1);
    // Dimensionless designs have no unit to show; "1" is only the internal marker.
    viewport->sketchUnitLabel = design.units.system == "dimensionless" ? QString() : Fluid::effectiveUnits(design.units).length;
    const double normal[] = {viewport->sketchFrame.n.x, viewport->sketchFrame.n.y, viewport->sketchFrame.n.z};
    // The sketch origin is the alignment pivot. Finished sketches elsewhere
    // in the scene must not move this workplane while turning normal to it.
    const double origin[] = {viewport->sketchFrame.origin.x, viewport->sketchFrame.origin.y, viewport->sketchFrame.origin.z};
    QString note;
    viewport->navigation.animateTo(Navigation::standardTarget(viewport->camera, origin, normal, &note));
    ribbon->setContextualVisible("SKETCH", true);
    viewport->designSelected.clear();
    if (!sketchPalette)
        sketchPalette = new SketchPalette(viewportCentre, this);
    viewport->setFocus();
    sketchPalette->show();
    sketchPalette->raise();
    viewport->sketchChanged();
    renderDesign();
    propertiesScroll->verticalScrollBar()->setValue(0);
    viewport->update();
    layoutDesignOverlays();
}

bool Shell::newSketch(Fluid::SketchPlane plane, const QString &offset, const Fluid::Id &planeRef)
{
    Fluid::Sketch s;
    s.id = Authoring::newAuthorId();
    s.name = "Sketch " + QString::number(design.sketches.size() + 1);
    s.plane = plane;
    s.offset = offset;
    s.planeRef = planeRef;
    if (plane == Fluid::SketchPlane::Face) {
        s.faceFeature = designMovingFace.feature;
        s.faceIndex = designMovingFace.face;
    }
    s.points = {{0, 0, 0}};
    s.constraints = {{0, Fluid::ConstraintKind::Fixed, {0}, "0,0"}};
    QString why;
    if (!Fluid::sketchPlaneFrame(design, s, &why)) {
        notify(why);
        return false;
    }
    auto after = design;
    after.sketches.append(s);
    designSelection = s.id;
    sketchProfileIndex = 0;
    applyDesignEdit(after, "New sketch");
    if (design.features.isEmpty()) {
        auto parts = viewport->camera.decompose();
        parts.scale = Fluid::fromSI(Fluid::Quantity::Length, Fluid::effectiveUnits(design.units).length, 1) * 0.5;
        for (int i = 0; i < 3; ++i)
            parts.translation[i] = 0;
        viewport->camera.compose(parts);
    }
    editSketch(s.id);
    return true;
}

void Shell::finishSketch()
{
    const bool wasEditing=!sketchEditing.isEmpty();
    viewport->sketchController = nullptr;
    sketchController.reset();
    sketchEditing.clear();
    if (design.feature(designSelectionBeforeSketch))
        designSelection = designSelectionBeforeSketch;
    designSelectionBeforeSketch.clear();
    if (sketchPalette)
        sketchPalette->hide();
    if (viewport->hud)
        viewport->hud->sync(viewport->presentation, viewport->hasSnapshot(), viewport->snapshot().spaceDimension,
            viewport->sectionRefusal && viewport->sectionRefusal().isEmpty());
    if (auto chooser = viewportCentre->findChild<QWidget *>("sketchPlaneChooser"))
        chooser->hide();
    viewport->setDesignPlanePick(false);
    if (ribbon && wasEditing)
        ribbon->setContextualVisible("SKETCH", false);
    if (viewport->sketchChanged)
        viewport->sketchChanged();
    renderDesign();
    layoutDesignOverlays();
    if(wasEditing&&designMode&&propertiesDock) {
        propertiesDock->show();
        propertiesDock->raise();
    }
}

// One button per construction plane of the design; the sketch's own offset adds to the plane's.
void Shell::fillConstructionPlaneChoices(QWidget *chooser, QLineEdit *offset)
{
    auto holder = chooser->findChild<QWidget *>("sketchPlaneConstruction");
    if (!holder)
        return;
    auto layout = holder->layout();
    while (auto item = layout->takeAt(0)) {
        delete item->widget();
        delete item;
    }
    for (const auto &plane : design.planes) {
        auto button = new QPushButton(plane.name, holder);
        button->setObjectName("sketchPlaneRef_" + plane.id);
        Theme::setListRow(button, "square-dashed");
        button->setToolTip("Parallel to " + plane.base.toUpper() + ", offset " + plane.offset);
        layout->addWidget(button);
        const auto id = plane.id;
        const auto base = plane.base == "xz" ? Fluid::SketchPlane::XZ : plane.base == "yz" ? Fluid::SketchPlane::YZ : Fluid::SketchPlane::XY;
        connect(button, &QPushButton::clicked, this, [this, chooser, offset, id, base] {
            viewport->setDesignPlanePick(false);
            newSketch(base, offset->text(), id);
            chooser->hide();
        });
    }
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
            auto heading = new QLabel;
            Theme::setCaption(heading, "Choose sketch plane");
            layout->addWidget(heading);
            auto offset = new QLineEdit("0");
            offset->setObjectName("sketchPlaneOffset");
            layout->addWidget(offset);
            const QStringList names = {"XY", "XZ", "YZ", "Face"};
            for (int i = 0; i < names.size(); ++i) {
                auto button = new QPushButton(i == 3 ? "Pick a planar face" : names[i]);
                button->setObjectName("sketchPlane" + names[i]);
                Theme::setListRow(button, i == 3 ? "target" : "square-dashed");
                layout->addWidget(button);
                connect(button, &QPushButton::clicked, this, [this, chooser, offset, i] {
                    if (i == 3 && !designMovingFace.hit) {
                        viewport->designFacePickOnly = true;
                        viewport->setDesignPlanePick(true);
                        notify("Click a planar face of a solid to start the sketch");
                        return;
                    }
                    viewport->setDesignPlanePick(false);
                    if (newSketch(Fluid::SketchPlane(i), offset->text()))
                        chooser->hide();
                    else
                        viewport->setDesignPlanePick(true);
                });
            }
            auto construction = new QWidget(chooser);
            construction->setObjectName("sketchPlaneConstruction");
            auto constructionLayout = new QVBoxLayout(construction);
            constructionLayout->setContentsMargins(0, 0, 0, 0);
            layout->addWidget(construction);
            auto cancel = new QPushButton("Cancel");
            Theme::setRole(cancel, "command");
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
            viewport->designSketchFacePicked = [this, chooser, offset](const Fluid::DesignPick &pick) {
                designMovingFace = pick;
                if (!newSketch(Fluid::SketchPlane::Face, offset->text()))
                    return;
                viewport->setDesignPlanePick(false);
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
        chooser->findChild<QPushButton *>("sketchPlaneFace")->setEnabled(true);
        fillConstructionPlaneChoices(chooser, chooser->findChild<QLineEdit *>("sketchPlaneOffset"));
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
        const int index = Fluid::sketchToolNames().indexOf(id.mid(19));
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
                sketchController->chooseConstraint(action.pointAndCurve ? Fluid::ConstraintKind::PointOnEntity : action.kind);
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

// R4 Project (Task 40): the picked design face's boundary loops, projected
// orthogonally into the sketch frame in design length units, become fixed
// projected sketch geometry through the controller's one Undo entry.
bool Shell::projectDesignFace(const Fluid::DesignPick &pick)
{
    if (!sketchController || sketchController->tool() != Fluid::SketchTool::Project)
        return false;
    const Fluid::Face *face = nullptr;
    QStringList problems;
    const auto solids = Fluid::evaluate(design, &problems);
    for (const auto &solid : solids)
        for (const auto &candidate : solid.faces)
            if (pick.hit && candidate.feature == pick.feature && candidate.index == pick.face)
                face = &candidate;
    if (!face) {
        notify("Click a face of the design to project its edges");
        return false;
    }
    const auto &frame = viewport->sketchFrame;
    const double unit = viewport->sketchUnit;
    QVector<QVector<QPointF>> loops;
    for (const auto &loop : face->loops) {
        QVector<QPointF> projected;
        for (const auto &q : loop.points) {
            const auto d = q - frame.origin;
            const QPointF p(Fluid::dot(d, frame.eu) / unit, Fluid::dot(d, frame.ev) / unit);
            if (projected.isEmpty() || projected.last() != p)
                projected.append(p);
        }
        loops.append(projected);
    }
    const bool done = sketchController->projectLoops(loops);
    notify(done ? "Projected the face edges into the sketch" : sketchController->view().message);
    viewport->sketchChanged();
    viewport->update();
    renderDesign();
    return done;
}

// What the view was fitted to: a later change of either asks for a new fit.
static QRect designFitKey(const Viewport &view)
{
    const QRect insets = view.property("designFitInsets").toRect();
    return QRect(QPoint(insets.left() * 10000 + insets.top(), insets.width() * 10000 + insets.height()), view.size());
}

void Shell::settleDesignPage()
{
    if (!designMode) return;
    if (!designBrowserChoice) browser->setCollapsed(viewportCentre->width() < 760);
    layoutDesignOverlays();
    if (const auto key = designFitKey(*viewport); key != designFittedTo) {
        viewport->fit();
        designFittedTo = key;
    }
}

void Shell::presentDesignDocument(const std::function<void()> &swap, bool drawIn)
{
    const auto change = [&] {
        swap();
        if (designMode) {
            viewport->fit();
            designFittedTo = designFitKey(*viewport);
        }
        if (drawIn) viewport->presentDesign();
    };
    if (designMode) Motion::reshape(this, change, [this] { settleDesignPage(); });
    else change();
}

void Shell::setPropertiesCollapsed(bool collapsed)
{
    if (designMode && propertiesCollapsed != collapsed && propertiesDock->isVisible() && !Motion::reshapePending(this)) {
        Motion::reshape(this, [this, collapsed] { applyPropertiesCollapsed(collapsed); }, [this] { layoutDesignOverlays(); });
        return;
    }
    applyPropertiesCollapsed(collapsed);
}

void Shell::applyPropertiesCollapsed(bool collapsed)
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
    // D-275 Task 11: the store owns the key; applySetting calls back only on a difference.
    if (settingsStore->value("design/propertiesCollapsed").toBool() != collapsed)
        settingsStore->setValue("design/propertiesCollapsed", collapsed, "page");
}

void Shell::replaceDesignDocument(const Fluid::FluidDesign &next, const QString &path)
{
    finishSketch();
    design = next;
    designPath = path;
    designDiskPath.clear();
    designDiskSha256.clear();
    designSelection.clear();
    designHidden.clear();
    designMeshPreview = false;
    // FIX-510: the drawn datafile belongs to the earlier document. An edit keeps it until the new text is
    // ready, but another document may never replace it, for example when its text cannot be drawn.
    datafileDrawn = Fluid::DatafileScene();
    datafileSceneKey.clear();
    datafileOwnerShown.clear();
    ++designDocument;
    designMergeStop = -1;
    designUndo.clear();
    designUndo.setClean();
    if (fluidResults && fluidResultsSource && fluidResultsSource->designId != next.id)
        fluidHistoricalReport = HistoricalReport{std::move(*fluidResults), std::move(*fluidResultsSource)};
    fluidResults.reset();
    fluidResultsSource.reset();
    fluidResultsStatus.clear();
    studyStatus.clear();
    if (seedSweepRunning()) {
        cancelSeedSweep();
        fluidSweepStatus = "Design replaced; earlier seed results are historical.";
    }
    if (tutorial) tutorial->designChanged();   // D-251: design.valueChanged
}

void Shell::startUntitledDesign(WorkspaceReason reason)
{
    if (!browser)
        buildDesignWorkspace();
    selectWorkspace(Workspace::Design, reason);
    auto next = Fluid::FluidDesign::created();
    next.userText.clear();
    presentDesignDocument([&] {
        replaceDesignDocument(next, {});
        renderDesign();
    }, false);
    refreshWorkspaceBar();
}

void Shell::buildDesignWorkspace()
{
    if(browser) return;
    ribbon = new RibbonBar(Ribbon::build(Actions::all()));
    ribbon->setObjectName("designRibbon");
    ribbon->tabActivated = [this](const QString &name) {
        if(!designMode||commandDialog||syncingTask)return;
        QScopedValueRollback<bool> guard(syncingTask,true);
        for(const auto &task:designTasks)if(name==task.tab) {
            auto dock=this->*task.dock;
            if(!dock)return;
            if(dock==propertiesDock)Motion::reshape(this,[dock]{dock->show();dock->raise();},[this]{layoutDesignOverlays();});
            else showDesignPanel(task.panel);
            return;
        }
    };
    ribbon->triggered = [this](const QString &id) {
        // D-244 stage 5: the document strip's own actions.
        if (id == "workspace.apply_open_evolve") {
            applyAndOpenEvolve("Design");
            return;
        }
        if (id == "workspace.cancel_apply") {
            cancelHandoff("Cancelled.");
            return;
        }
        if (id == "design.open_embedded") {
            QString why;
            if (!openDesign(loadedModelPath, &why) && !why.isEmpty())
                notify(why);
            refreshWorkspaceBar();
            return;
        }
        if (id == "design.open" || id == "design.new") {
            runDesignAction(id);
            refreshWorkspaceBar();
            return;
        }
        runRibbonAction(id);
    };
    viewport->sketchChanged = [this] {
        const QStringList tools = Fluid::sketchToolNames();
        for (int i = 0; i < tools.size(); ++i)
            ribbon->setActionChecked("design.sketch_tool_" + tools[i], sketchController && int(sketchController->tool()) == i);
        if (!sketchController)
            return;
        const auto &sketch = sketchController->sketch();
        const auto &selection = sketchController->view().selection;
        for (const auto &action : sketchConstraintActions) {
            const QString id = "design.sketch_constraint_" + QString(action.name);
            QString why;
            const bool enabled = sketchConstraintApplicable(sketch, action, selection, &why);
            const auto spec = Actions::find(id);
            ribbon->setActionEnabled(id, true, enabled && spec ? spec->title : "Choose constraint, then pick geometry: " + why);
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
    designRunCount->setAlignment(Qt::AlignRight);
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
    connect(&designUndo,&QUndoStack::cleanChanged,this,[this](bool){
        refreshWorkspaceBar();
        renderFiles();
    });
    browser = new BrowserOverlay(viewportCentre);
    browser->setObjectName("designBrowser");
    browser->layoutRequested=[this]{layoutDesignOverlays();};
    browser->collapseChosen=[this]{designBrowserChoice=true;layoutDesignOverlays();};
    if(viewport->hud)viewport->hud->layoutRequested=[this]{layoutDesignOverlays();};
    historyBar = new HistoryBar(viewportCentre, this);
    designStartCard = new StartCard(viewportCentre, this);
    viewport->designTriangleCountChanged = [this](qsizetype count) {
        browser->setTriangleCount(count);
    };
    browser->setTriangleCount(viewport->designScene().triangles.size());
    browser->tree()->setObjectName("designTree");
    browser->hide();
    browser->raise();
    auto tree = browser->tree();
    propertiesScroll = new QScrollArea;
    Responsive::makeVerticalScroll(propertiesScroll);
    auto scroll = propertiesScroll;
    scroll->setWidgetResizable(true);
    propertiesDock=new QDockWidget("Properties",this);
    propertiesDock->setObjectName("designProperties");
    connect(propertiesDock,&QDockWidget::visibilityChanged,this,[this](bool visible) {
        if(visible)syncDesignTask(propertiesDock);
    });
    propertiesDock->setWidget(scroll);
    addDockWidget(Qt::RightDockWidgetArea,propertiesDock);
    DockTitle::install(propertiesDock);
    static_cast<DockTitle *>(propertiesDock->titleBarWidget())->addSettingsButton("Design");   // D-275 Task 23
    auto collapse = new QToolButton(propertiesDock->titleBarWidget());
    collapse->setObjectName("propertiesCollapse");
    Theme::themed(collapse,"ev-collapse");
    collapse->setToolTip("Collapse Properties");
    collapse->setAccessibleName("Collapse Properties");   // D-244 stage 6: icon-only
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
    // A covered dock tab stays "visible" to its children, so they get no Hide
    // event: without this a saved frame or STL preview stays over the design.
    connect(designResultsDock, &QDockWidget::visibilityChanged, this, [this] {
        QTimer::singleShot(0, this, [this] {
            StlExportController::of(this)->updatePreview();
            SequenceController::of(this)->updatePreview();
        });
    });
    buildResearchDock(*this);
    buildDatafileDock();
    connect(tree,&QTreeWidget::currentItemChanged,this,[this](QTreeWidgetItem *item) {
        designSelection=item?item->data(0,Qt::UserRole).toString():QString();
        if(commandDialog) {
            const auto routed=Fluid::routeBrowserSelection(commandDialog->session().kind(),design,commandDialog->session().context(),designSelection,sketchProfileIndex);
            if(routed)
                commandDialog->setContext(*routed);
        }
        if(designSelection.startsWith("datafile/")&&designSelection!="datafile/geometry") {
            showDatafileOwner(designSelection.mid(9),true);
        } else if(!designSelection.isEmpty()&&!commandDialog&&sketchEditing.isEmpty()&&propertiesDock&&!propertiesDock->isFloating()&&
                  !(designFluidDock&&designFluidDock->property("designPanelExposed").toBool()&&
                    std::any_of(design.fluids.cbegin(),design.fluids.cend(),[this](const auto &f){return f.id==designSelection;}))) {
            // Choosing an item to edit brings Properties back to the front of
            // its tab group, so a Mesh or Study tab shown earlier no longer
            // hides the selected item's fields. A fluid chosen while the Fluid
            // panel is in front stays there. The ribbon tab stays.
            QScopedValueRollback<bool> guard(syncingTask,true);
            if(propertiesDock->isHidden())propertiesDock->show();
            propertiesDock->raise();
        }
        // Never delete a QTreeWidgetItem while Qt is emitting its change signal.
        QTimer::singleShot(0,this,[this]{renderDesign();});
    });
    connect(tree,&QTreeWidget::itemChanged,this,[this](QTreeWidgetItem *item) {
        if(Cad::referenceItemChanged(*this,item))return;   // D-259: Show/Hide is a Design edit
        const auto id=item->data(0,Qt::UserRole).toString();
        if(id=="datafile/geometry") {
            designDatafileGeometry=item->checkState(0)==Qt::Checked;
            QTimer::singleShot(0,this,[this]{renderDesign();});
            return;
        }
        // Task 39: a starting shape's check box is its radio (one Undo entry).
        if(item->data(0,Qt::UserRole+1).toString()=="starting_shape") {
            const auto after=item->checkState(0)==Qt::Checked?Fluid::activateShape(design,id):std::nullopt;
            if(after)QTimer::singleShot(0,this,[this,after]{applyDesignEdit(*after,"Activate starting shape");});
            else QTimer::singleShot(0,this,[this]{renderDesign();});
            return;
        }
        const bool sketch = std::any_of(design.sketches.cbegin(), design.sketches.cend(), [&](const auto &s) { return s.id == id; });
        if(!design.feature(id) && !sketch) return;
        if(item->checkState(0)==Qt::Checked) designHidden.remove(id);
        else designHidden.insert(id);
        QTimer::singleShot(0,this,[this]{renderDesign();});
    });
    connect(tree,&QTreeWidget::customContextMenuRequested,this,[this,tree](QPoint pos) {
        auto item=tree->itemAt(pos);
        if(!item) return;
        if(Cad::referenceContextMenu(*this,tree,item,pos))return;   // D-259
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
    // QA-016: Alt+E is the Iterations label, so Edit uses Alt+I.
    QMenu *edit=nullptr;
    for(auto a:menuBar()->actions())
        if(a->menu() && QString(a->text()).remove('&')=="Edit") edit=a->menu();
    if(!edit) edit=menuBar()->addMenu("Ed&it");
    // Like QUndoStack::createUndoAction, but a pending datafile typing burst
    // is applied before the step.
    for (bool back : {true, false}) {
        const QString prefix = back ? "Design Undo" : "Design Redo";
        auto action = new QAction(prefix, this);
        action->setObjectName(back ? "designUndo" : "designRedo");
        // A disabled step names why: nothing to undo or redo in the Design history.
        const QString none = back ? "Nothing to undo in the Design document" : "Nothing to redo in the Design document";
        auto enable = [action, none](bool on) { action->setEnabled(on); action->setToolTip(on ? QString() : none); };
        enable(back ? designUndo.canUndo() : designUndo.canRedo());
        connect(&designUndo, back ? &QUndoStack::canUndoChanged : &QUndoStack::canRedoChanged, action, enable);
        connect(&designUndo, back ? &QUndoStack::undoTextChanged : &QUndoStack::redoTextChanged, action, [action, prefix](const QString &text) {
            action->setText(text.isEmpty() ? prefix : prefix + " " + text);
        });
        connect(action, &QAction::triggered, this, [this, back] {
            stepDesignUndo(!back);
        });
        edit->addAction(action);
    }
    for(auto widget:{static_cast<QWidget *>(browser),static_cast<QWidget *>(propertiesDock),static_cast<QWidget *>(viewport),static_cast<QWidget *>(designDatafileDock)}) {
        for(bool back:{true,false}) {
            auto shortcut=new QShortcut(QKeySequence(back?"Ctrl+Z":"Ctrl+Y"),widget);
            shortcut->setObjectName(back?"designUndoShortcut":"designRedoShortcut");
            shortcut->setContext(Qt::WidgetWithChildrenShortcut);
            connect(shortcut,&QShortcut::activated,this,[this,back] {
                if(designMode)
                    stepDesignUndo(!back);
            });
        }
    }
    // A fresh workspace starts clean. Edits made before it was first built
    // (a Design action, an agent or a tutorial) stay unsaved: marking them
    // clean let the shared-datafile sync replace the edited design without
    // asking (syncDesignDatafile only protects an unclean document).
    if (designUndo.count() == 0)
        designUndo.setClean();
    renderDesign();
    propertiesDock->hide();
    QMenu *file = nullptr;
    for (auto a : menuBar()->actions())
        if (a->menu() && QString(a->text()).remove('&') == "File")
            file = a->menu();
    if (file)
        for (const auto &id : QStringList{"new", "new_template", "open", "save", "save_as"}) {
            auto a = file->addAction(id == "new" ? "New design" : id == "new_template" ? "New design from template..." : id == "open" ? "Open design..." : id == "save" ? "Save design" : "Save design as...");
            a->setObjectName("designFile_" + id);
            connect(a, &QAction::triggered, this, [this, id] {
                runDesignAction("design." + id);
            });
        }
    if (file) {
        // D-259: File > Import CAD (Ctrl+I), the same action as DESIGN > INSERT.
        auto a = file->addAction("Import CAD...");
        a->setObjectName("designFile_import_cad");
        a->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_I));
        Theme::themed(a, "ev-import");
        connect(a, &QAction::triggered, this, [this] { runDesignAction("design.import_cad"); });
    }
    Cad::installDropTarget(*this, viewport);
    setPropertiesCollapsed(settingsStore->value("design/propertiesCollapsed").toBool());
    viewport->designPicked=[this](const auto &pick){pickDesignFace(pick);};
    viewport->designPickFacesOnly = [this] {
        if (!commandDialog)
            return false;
        const auto key = commandDialog->activeSelection();
        return key == "moving" || key == "target" || key == "first" || key == "second" || key == "tank";
    };
    viewport->commandHandleStarted = [this](int index) {
        return commandDialog && commandDialog->beginHandle(index);
    };
    viewport->commandHandleDragged = [this](double displacement) {
        if (commandDialog)
            commandDialog->dragHandle(displacement);
    };
    viewport->sketchFacePicked = [this](const Fluid::DesignPick &pick) {
        projectDesignFace(pick);
    };
    viewport->designDragStarted=[this](int axis) {
        designDragInDialog = !commandDialog.isNull();
        designDragDialog = commandDialog;
        if (designDragInDialog)
            return designDragDialog->beginGizmo();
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
            notify("origin is an expression; edit it in Properties");
            return false;
        }
        designDragBefore=design;
        return true;
    };
    viewport->designDragged=[this](int axis,double distance,double degrees,bool finished) {
        if (designDragInDialog) {
            if (designDragDialog && designDragDialog == commandDialog)
                designDragDialog->dragGizmo(axis, distance, degrees);
            if (finished) {
                designDragInDialog = false;
                designDragDialog = nullptr;
            }
            return;
        }
        auto after=designDragBefore;
        for(auto &f:after.features)if(f.id==designSelection) {
            if(!viewport->designRotate) {
                if(distance==0)continue;
                auto component=axis==0?&f.origin.x:axis==1?&f.origin.y:&f.origin.z;
                *component=QString::number(component->toDouble()+Fluid::fromSI(Fluid::Quantity::Length,Fluid::effectiveUnits(design.units).length,distance),'g',17);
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
    // Open Place fluid for the selected host with P, and close it with Esc.
    viewport->designKey=[this](int key,Qt::KeyboardModifiers modifiers) {
        if(!designMode||modifiers!=Qt::NoModifier)return false;
        if(key==Qt::Key_Escape&&placeFluidPanel){placeFluidPanel->reject();return true;}
        if(key!=Qt::Key_P)return false;
        if(!Fluid::placeFluidHosts(design).contains(designSelection))return false;
        return showPlaceFluid();
    };
    auto place=edit->addAction("Place on face");
    place->setObjectName("designPlaceOnFace");
    connect(place,&QAction::triggered,this,[this]{
        if(designMode&&!designSelection.isEmpty())
            runDesignAction("design.place");
    });
    MenuLayout::organize(menuBar());
    orderMenuBar();
}

void Shell::syncDesignTask(QDockWidget *dock)
{
    if(!designMode||!ribbon||!dock||!sketchEditing.isEmpty()||syncingTask)return;
    QScopedValueRollback<bool> guard(syncingTask,true);
    for(const auto &task:designTasks)if(this->*task.dock==dock) {
        ribbon->setCurrentTab(task.tab);
        return;
    }
}

void Shell::layoutDesignOverlays()
{
    if(!designMode||!browser||layingOutDesignOverlays)return;
    QScopedValueRollback<bool> guard(layingOutDesignOverlays,true);
    Fluid::installSpinOverlay(*this);
    auto hud=viewport->hud;
    auto hint=findChild<QLabel *>("sketchHint");
    auto status=findChild<QLabel *>("sketchStatusChip");
    if(designStartCard) {
        auto chooser=viewportCentre->findChild<QWidget *>("sketchPlaneChooser");
        designStartCard->setVisible(!designStartCard->dismissed()&&!designFacts().hasContent&&design.references.isEmpty()&&sketchEditing.isEmpty()&&
            !(chooser&&chooser->isVisible())&&!(commandDialog&&commandDialog->isVisible())&&
            !tankFamilyFormOpen(*this)&&!Cad::planarCavityFormOpen(*this)&&!viewport->showingExportPreview());   // D-EXP-6: the export preview owns the viewport
        if(designStartCard->isVisible())designStartCard->raise();
    }
    auto requested=[](QWidget *widget) {
        return widget&&widget->isVisible()?widget->sizeHint().expandedTo(widget->minimumSize()).boundedTo(widget->maximumSize()):QSize();
    };
    Fluid::OverlayRequest request;
    request.centre=viewportCentre->size();request.historyReserve=historyReserve();
    request.cubeReserve=viewport->presentation.showCube?128:0;
    request.browser=requested(browser);request.hud=hud&&hud->isVisible()?hud->expandedSizeHint():QSize();
    request.section=requested(designSectionPanel);
    request.palette=sketchPalette&&sketchPalette->isVisible()?
        sketchPalette->sizeHint().boundedTo(QSize(sketchPalette->maximumWidth(),QWIDGETSIZE_MAX)):QSize();
    request.hint=requested(hint);request.status=requested(status);
    request.startCard=requested(designStartCard);
    request.startCardMinimum=request.startCard.isEmpty()?0:designStartCard->minimumSizeHint().width();
    if(!request.startCard.isEmpty()) {
        request.startCard=designStartCard->formSizeHint(false).boundedTo(designStartCard->maximumSize());
        request.startCardMinimumHeight=designStartCard->formMinimumHeight(false);
    }
    request.browserMinimumHeight=browser->foldedHeight();
    Fluid::OverlayPlacement placement;
    for(int pass=0;pass<2;++pass) {
        placement=Fluid::placeOverlays(request);
        bool again=false;
        if(pass==0&&hud) {
            hud->setDesignCompact(placement.hudCompact);
            if(placement.hudCompact){request.hud=requested(hud);again=true;}
        }
        auto wrap=[&](QLabel *label,QSize &size,const QRect &rect) {
            if(label&&rect.width()>0&&rect.width()<size.width()) {
                const int height=label->heightForWidth(rect.width());
                if(height>0){size=QSize(rect.width(),height);again=true;}
            }
        };
        wrap(hint,request.hint,placement.hint);wrap(status,request.status,placement.status);
        if(!again)break;
    }
    // QA-024: a viewport too short for the Browser's header and one row folds
    // the Browser, and unfolds it again when room returns, unless the user
    // chose with the collapse button.
    if(!designBrowserChoice&&browser->isVisible()) {
        const bool roomy=placement.browserRoom>=browser->expandedMinimumHeight();
        const bool fold=!browser->collapsed()&&!roomy, unfold=browser->collapsed()&&designBrowserFoldedForHeight&&roomy;
        if(fold||unfold) {
            browser->setCollapsed(fold);
            designBrowserFoldedForHeight=fold;
            request.browser=requested(browser);
            placement=Fluid::placeOverlays(request);
        }
    }
    // QA-024: the start card shows whole or not at all. When the full card
    // does not fit, its compact form (no descriptions) may.
    if(designStartCard&&designStartCard->isVisible()) {
        bool compact=false;
        if(placement.startCard.isEmpty()) {
            auto shorter=request;
            shorter.startCard=designStartCard->formSizeHint(true).boundedTo(designStartCard->maximumSize());
            shorter.startCardMinimumHeight=designStartCard->formMinimumHeight(true);
            const auto fitted=Fluid::placeOverlays(shorter);
            if(!fitted.startCard.isEmpty()){compact=true;request=shorter;placement=fitted;}
        }
        designStartCard->setCompact(compact);
        if(placement.startCard.isEmpty())designStartCard->hide();
    }
    auto place=[&](QWidget *widget,const QRect &rect) {
        if(!widget||!widget->isVisible())return;
        const QPoint position=widget->parentWidget()->mapFromGlobal(viewportCentre->mapToGlobal(rect.topLeft()));
        widget->setGeometry(QRect(position,rect.size()));
    };
    place(browser,placement.browser);place(hud,placement.hud);place(designSectionPanel,placement.section);
    if(sketchPalette&&sketchPalette->isVisible())sketchPalette->setMaximumHeight(placement.palette.height());
    place(sketchPalette,placement.palette);place(hint,placement.hint);place(status,placement.status);
    place(designStartCard,placement.startCard);
    browser->updateMask();
    const auto margins=placement.fitInsets;
    const QRect encoded(margins.left(),margins.top(),margins.right(),margins.bottom());
    if(!viewport->property("designFitInsets").isValid()||viewport->property("designFitInsets").toRect()!=encoded)
        viewport->setProperty("designFitInsets",QVariant::fromValue(encoded));
}

void Shell::setDesignMode(bool on)
{
    if(on && !browser) buildDesignWorkspace();
    if(on) syncDesignDatafile();
    if(!browser || designMode==on) return;
    if (on)
        setProperty("beforeDesignLayout", saveState());
    if (!on)
        appSettings().setValue("layout/design", saveState());
    designMode=on;
    if(!on&&designStartCard)designStartCard->hide();
    if(viewport->hud) {
        viewport->hud->designLayout=on;
        viewport->hud->setDesignCompact(false);
    }
    if(on) {
        designBrowserChoice=false;designBrowserFoldedForHeight=false;
        QTimer::singleShot(0,this,[this] {
            // With a page change running, its settle step does this unseen.
            if(!Motion::crossfadeOverlay(this))settleDesignPage();
        });
    } else viewport->setProperty("designFitInsets",QVariant());
    if (!on && commandDialog)
        commandDialog->reject();
    if (!on && designSectionPanel)
        designSectionPanel->close();
    if (!on)
        finishSketch();
    viewport->setCameraMode(on?CameraMode::Local:CameraMode::Engine);
    // QA-007: on the way out, hide the Design ribbon and docks before the
    // Explore toolbars and docks come back. While both sets are shown the
    // window's minimum height passes 640 px, the window grows, and it does
    // not shrink again.
    if (!on) {
        ribbonHost->hide();
        propertiesDock->hide();
        for (auto dock : {designFluidDock, designMeshDock, designStudyDock, designResultsDock, designDatafileDock, designResearchDock})
            dock->hide();
        // FIX-022: the Checks dock is created on first use, after this list.
        if (auto checks = findChild<QDockWidget *>("designChecksDock")) checks->hide();
    }
    // Preserve the user's dock layout while the design owns the centre view.
    for(auto dock:findChildren<QDockWidget *>()) {
        if (dock == propertiesDock || dock == designFluidDock || dock == designMeshDock ||
            dock == designStudyDock || dock == designResultsDock || dock == designDatafileDock || dock == designResearchDock
            || dock->objectName() == "designChecksDock"
            || dock->property("workspaceIndependent").toBool())   // the Tutorial dock follows the learner
            continue;
        if(on) {
            dock->setProperty("beforeDesignVisible",dock->isVisible());
            dock->hide();
        } else if(dock->property("beforeDesignVisible").toBool()) dock->show();
    }
    for (const char *name : {"workflow", "workspace", "evolveDrawer"})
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
        refreshWorkspaceBar();
    browser->setVisible(on);
    historyBar->setVisible(on);
    historyBar->raise();
    browser->setBottomInset(historyReserve());
    if(viewport->hud) {
        viewport->hud->bottomInset=historyReserve();
        viewport->hud->reposition();
    }
    if(on)
        historyBar->refresh();
    propertiesDock->setVisible(on);
    for (auto dock : {designFluidDock, designMeshDock, designStudyDock, designResultsDock, designDatafileDock, designResearchDock})
        dock->hide();
    if (on) {
        const bool restored = appSettings().contains("layout/design") &&
            restoreState(appSettings().value("layout/design").toByteArray());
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
        designFittedTo=designFitKey(*viewport);
    }
    refreshDesignGhosts();
    // Critique F3/F7: plain words, timed, so no stale message stays behind.
    statusLine(on?"Design: changes stay here until you apply them":"Your design stays open in Design",5000);
    refreshDesignStatus();
    layoutDesignOverlays();
    refreshWorkspaceBar();
    if(workspaceChrome) workspaceChrome->sync();
}

bool Shell::runRibbonAction(const QString &id)
{
    if (runResearchAction(*this,id)) return true;
    if (Critical::runAction(*this,id)) return true;   // D-243
    if (id == "agent.dock") {
        if (auto dock=findChild<QDockWidget *>("agentDock")) { dock->show(); dock->raise(); }
        return true;
    }
    if (id == "evolve.go")
        return runAction("evolve.go", {{"count", QString::number(designRunCount->value())}}, "Design ribbon");
    if (id == "design.undo") {
        stepDesignUndo(false);
        return true;
    }
    if (id == "design.redo") {
        stepDesignUndo(true);
        return true;
    }
    if (id == "viewport.section") {
        toggleDesignSection();
        return true;
    }
    return runDesignAction(id);
}

void Shell::buildDatafileDock()
{
    designDatafileDock = new QDockWidget("Datafile", this);
    designDatafileDock->setObjectName("designDatafileDock");
    datafilePanel = new DatafilePanel;
    designDatafileDock->setWidget(datafilePanel);
    DockTitle::install(designDatafileDock);
    addDockWidget(Qt::RightDockWidgetArea, designDatafileDock);
    designDatafileDock->hide();
    datafileRegenerate = new QTimer(this);
    datafileRegenerate->setSingleShot(true);
    datafileRegenerate->setInterval(300);
    connect(datafileRegenerate, &QTimer::timeout, this, [this] {
        regenerateDatafile();
    });
    connect(designDatafileDock, &QDockWidget::visibilityChanged, this, [this](bool visible) {
        if (visible)
            scheduleDatafileRegeneration();
    });
    datafilePanel->caretLine = [this](int line) {
        const auto owner = Fluid::ownerAtLine(datafileDrawn, line);
        if (owner == datafileOwnerShown)
            return;
        showDatafileOwner(owner, false);
        updateDatafileScene();
    };
    datafilePanel->userTextEdited = [this](const QByteArray &userText) {
        editDatafileUserText(userText);
    };
    datafilePanel->saveAs = [this] {
        runDesignAction("design.save_as");
    };
    datafilePanel->compare = [this] {
        compareDatafile();
    };
    datafilePanel->unlink = [this] {
        unlinkDesign();
    };
    datafilePanel->undoRedo = [this](bool redo) {
        stepDesignUndo(redo);
    };
}

void Shell::stepDesignUndo(bool redo)
{
    if (datafilePanel)
        datafilePanel->flushPendingEdit();
    if (redo)
        designUndo.redo();
    else
        designUndo.undo();
    showDesignUndone();
}

void Shell::showDesignUndone()
{
    // Show the undone text at once, so typing straight after Undo builds on
    // it; a worker result from before the step fails its hash check.
    if (designDatafileDock && designDatafileDock->isVisible()) {
        datafileRegenerate->stop();
        regenerateDatafile(true);
        Authoring::EditorDocument scratch;
        QString why;
        QList<Authoring::SourceDiagnostic> diagnostics;
        const bool imported = scratch.openSource(datafilePanel->text(), designPath, &why, &diagnostics);
        if (!imported && diagnostics.isEmpty() && !why.isEmpty()) {
            Authoring::SourceDiagnostic diagnostic;
            diagnostic.message = why;
            diagnostics << diagnostic;
        }
        datafilePanel->setDiagnostics(diagnostics);
    }
}

bool Shell::showDatafileDock()
{
    if (!browser)
        buildDesignWorkspace();
    designDatafileDock->show();
    designDatafileDock->raise();
    scheduleDatafileRegeneration();
    return true;
}

void Shell::scheduleDatafileRegeneration()
{
    const bool dockShown = designDatafileDock && designDatafileDock->isVisible();
    const bool sceneWaits = !design.userText.isEmpty() && !design.features.isEmpty() && !generatedCache.find(design.sha256Hex());
    if (!dockShown && !sceneWaits)
        return;
    if (dockShown) {
        if (auto name = datafilePanel->findChild<QLabel *>("datafileName"))
            name->setText(designDisplayName());
        if (datafileHash(design) == datafileShownHash && !sceneWaits)
            return;
        if (auto chip = datafilePanel->findChild<QLabel *>("datafileLinked"))
            chip->setText("Linked · regenerating");
    }
    datafileRegenerate->start();
}

void Shell::regenerateDatafile(bool now)
{
    const bool dockShown = designDatafileDock && designDatafileDock->isVisible();
    // designPrepared() comes back here when the text arrives.
    if (!now && !design.features.isEmpty() && !generatedCache.find(design.sha256Hex())) {
        const bool sceneWaits = !design.userText.isEmpty();
        if ((!dockShown && !sceneWaits) || !preparedDesign())
            return;
    }
    if (dockShown && !now && datafileHash(design) == datafileShownHash) {
        if (auto chip = datafilePanel->findChild<QLabel *>("datafileLinked"))
            chip->setText("Linked · up to date");
    } else if (dockShown) {
        QStringList problems;
        const QByteArray bytes = designFileBytes(&problems);
        showGeneratedDatafile(bytes, datafileHash(design), problems);
    }
    datafileGenerated();
}

void Shell::showGeneratedDatafile(const QByteArray &fileText, const QByteArray &hash, const QStringList &problems)
{
    datafilePanel->setText(fileText);
    datafileShownHash = hash;
    if (auto chip = datafilePanel->findChild<QLabel *>("datafileLinked"))
        chip->setText("Linked · up to date");
    if (!problems.isEmpty())
        notify("Datafile: " + problems.join("; "));
}

void Shell::editDatafileUserText(const QByteArray &userText)
{
    auto after = design;
    after.userText = userText;
    applyDesignEdit(after, "Edit datafile", designFieldId(design.id, "datafile"));
    Authoring::EditorDocument scratch;
    QString why;
    QList<Authoring::SourceDiagnostic> diagnostics;
    const bool imported = scratch.openSource(datafilePanel->text(), designPath, &why, &diagnostics);
    if (!imported && diagnostics.isEmpty() && !why.isEmpty()) {
        Authoring::SourceDiagnostic diagnostic;
        diagnostic.message = why;
        diagnostics << diagnostic;
    }
    datafilePanel->setDiagnostics(diagnostics);
    scheduleDatafileRegeneration();
}

void Shell::compareDatafile()
{
    QByteArray saved;
    QFile file(designPath);
    const bool hasSaved = !designPath.isEmpty() && file.open(QIODevice::ReadOnly);
    if (hasSaved)
        saved = file.readAll();
    auto dialog = new QDialog(this);
    dialog->setObjectName("datafileCompareDialog");
    dialog->setWindowTitle("Compare with last saved - " + designDisplayName());
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    auto layout = new QHBoxLayout(dialog);
    const QStringList titles = {hasSaved ? "Last saved" : "Last saved (not saved yet)", "Current"};
    const QStringList names = {"datafileCompareSaved", "datafileCompareCurrent"};
    const QList<QByteArray> texts = {saved, datafilePanel->text()};
    for (int i = 0; i < 2; ++i) {
        auto column = new QVBoxLayout;
        column->addWidget(new QLabel(titles[i]));
        auto view = new QPlainTextEdit(QString::fromUtf8(texts[i]));
        view->setObjectName(names[i]);
        view->setReadOnly(true);
        view->setLineWrapMode(QPlainTextEdit::NoWrap);
        view->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
        column->addWidget(view);
        layout->addLayout(column);
    }
    dialog->resize(1100, 700);
    dialog->show();
}

void Shell::unlinkDesign()
{
    // The burst and the generated blocks are both current, not what the
    // panel showed up to 300 ms ago.
    datafilePanel->flushPendingEdit();
    QStringList problems;
    const QByteArray fileText = designFileBytes(&problems);
    QString question = "The generated blocks become ordinary text and the design is cleared. Undo restores it.";
    // Generation problems can leave generated blocks out of the text; the
    // user unlinks only after reading them.
    if (!problems.isEmpty())
        question += "\n\nGenerating the datafile reported problems, so generated blocks may be missing:\n- " + problems.join("\n- ");
    const auto answer = QMessageBox::question(this, "Unlink design", question, QMessageBox::Yes | QMessageBox::No,
        problems.isEmpty() ? QMessageBox::Yes : QMessageBox::No);
    if (answer != QMessageBox::Yes)
        return;
    // Discard the form settings too. Otherwise saving the unlinked source
    // would immediately reattach its design metadata and generated loads.
    auto after = Fluid::FluidDesign::empty();
    after.name=design.name;after.id=design.id;
    after.userText = Fluid::unlinkedText(fileText);
    designSelection.clear();
    applyDesignEdit(after, "Unlink design");
}
