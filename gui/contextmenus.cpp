// VP6 (viewport design section 9): the live Model tree, viewport context
// menus and the tree's item menus.
//
// Nothing here adds a route to the engine. The tree is ModelTree::build over
// the last published state and sends nothing by itself; opening an item opens
// the panel that owns it. A context action calls the function the owning
// panel's own control calls (runSelectionMeshAction, runSelectionFixed, an
// ActionForm, a View QAction), so it carries the same generator and is refused
// for the same reasons, in the same words.
#include "shell.h"
#include "quickwheel.h"
#include "ribbon.h"
#include "workspacechrome.h"
#include <QSpinBox>
#include "settings/viewportsettings.h"
#include "settings/settingrow.h"
#include "settings/settingspec.h"
#include "settings/settingsstore.h"
#include "settings/settingswindow.h"
#include "feedback.h"
#include "viewporthud.h"
#include <QApplication>
#include <QScrollArea>
#include <QToolButton>
#include "refreshprobe.h"
#include "actions.h"
#include "engine.h"
#include "modeltree.h"
#include "theme.h"
#include <QStyledItemDelegate>
#include "viewport.h"
#include "help/helpfilter.h"
#include <QAction>
#include <QComboBox>
#include <QDockWidget>
#include <QFileInfo>
#include <QHash>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMenuBar>
#include <QPlainTextEdit>
#include <QSet>
#include <QStatusBar>
#include <QTimer>
#include <QTreeWidget>

namespace {
constexpr int keyRole=Qt::UserRole, kindRole=Qt::UserRole+1;

void raiseDock(QDockWidget *dock)
{
    if(!dock) return;
    dock->show(); dock->raise();
}

QMenu *viewSubmenu(QMenuBar *bar,const QString &title)
{
    for(auto top:bar->actions())
        if(top->menu() && QString(top->text()).remove('&')=="View")
            for(auto a:top->menu()->actions())
                if(a->menu() && a->text()==title) return a->menu();
    return nullptr;
}
}

// ---- the live tree ---------------------------------------------------------

void Shell::renderModelTree()
{
    if(!modelTree) return;
    if(!modelTree->property("modelTreeStyled").toBool()) {
        class TreeDelegate : public QStyledItemDelegate {
        public:
            using QStyledItemDelegate::QStyledItemDelegate;
        protected:
            void initStyleOption(QStyleOptionViewItem *option,const QModelIndex &index) const override
            {
                QStyledItemDelegate::initStyleOption(option,index);
                if(index.column()==1 && index.siblingAtColumn(0).data(kindRole)=="model" &&
                   option->text.contains(", ")) option->text=option->text.section(", ",0,0);
                if(index.column()!=0) return;
                const auto kind=index.data(kindRole).toString();
                if(kind=="model" && option->text.startsWith("Model: ")) option->text.remove(0,7);
                if(kind=="group" || kind=="model") option->font.setWeight(QFont::DemiBold);
                const QString icon=kind=="model"?"file-text":kind=="body"?"box":QString();
                if(!icon.isEmpty()) {
                    const auto role=option->state & QStyle::State_Selected?QPalette::HighlightedText:QPalette::Text;
                    option->icon=Theme::icon(icon,option->palette.color(role));
                    option->features|=QStyleOptionViewItem::HasDecoration;
                }
            }
        };
        modelTree->setItemDelegate(new TreeDelegate(modelTree));
        modelTree->setProperty("modelTreeStyled",true);
    }
    REFRESH_PROBE("Shell::renderModelTree");
    const auto values=publishedValues();
    QVector<NamedView> views;
    if(viewport && viewport->presentation.home) {
        auto home=*viewport->presentation.home; home.name="Home"; views << home;
    }
    if(viewport) views+=viewport->presentation.views;
    // The datafile name is the path this window loaded; the state has none.
    const bool present=values.value("model_present").toBool();
    const bool named=present && engine && !treeDatafile.isEmpty() &&
                     treeDatafileGeneration==engine->stateGeneration;
    const auto nodes=ModelTree::build(values,views,named?QFileInfo(treeDatafile).fileName():QString());
    // Update in place by key, so expansion, selection and scrolling survive
    // every published boundary.
    std::function<void(QTreeWidgetItem *,const QVector<TreeNode> &)> apply=
        [&](QTreeWidgetItem *parent,const QVector<TreeNode> &list) {
        auto count=[&]{return parent?parent->childCount():modelTree->topLevelItemCount();};
        auto at=[&](int i){return parent?parent->child(i):modelTree->topLevelItem(i);};
        QSet<QString> keys;
        for(const auto &n:list) keys.insert(n.key);
        for(int i=count()-1;i>=0;--i)
            if(!keys.contains(at(i)->data(0,keyRole).toString())) delete at(i);
        QHash<QString,QTreeWidgetItem *> existing;
        for(int i=0;i<count();++i) existing.insert(at(i)->data(0,keyRole).toString(),at(i));
        for(int i=0;i<list.size();++i) {
            const auto &n=list[i];
            auto item=existing.value(n.key);
            if(!item) {
                item=new QTreeWidgetItem;
                item->setData(0,keyRole,n.key);
                if(parent) parent->insertChild(i,item); else modelTree->insertTopLevelItem(i,item);
                if(n.key=="bodies" || n.key=="elements") item->setExpanded(true);
            } else if((parent?parent->indexOfChild(item):modelTree->indexOfTopLevelItem(item))!=i) {
                const bool expanded=item->isExpanded();
                if(parent) parent->insertChild(i,parent->takeChild(parent->indexOfChild(item)));
                else modelTree->insertTopLevelItem(i,modelTree->takeTopLevelItem(modelTree->indexOfTopLevelItem(item)));
                item->setExpanded(expanded);
            }
            if(item->text(0)!=n.text) { item->setText(0,n.text); item->setToolTip(0,n.text); }
            if(item->text(1)!=n.value) { item->setText(1,n.value); item->setToolTip(1,n.value); }
            bool numeric=false;
            n.value.toDouble(&numeric);
            item->setTextAlignment(1,(numeric || n.kind=="group"?Qt::AlignRight:Qt::AlignLeft) | Qt::AlignVCenter);
            item->setData(0,kindRole,n.kind);
            apply(item,n.children);
        }
    };
    apply(nullptr,nodes);
    modelTree->setProperty("modelTreeRevision",engine?QVariant(engine->stateRevision):QVariant());
}

// Double-click: open the owning panel at that item. Nothing is sent, except
// that restoring a view commits the camera exactly as View > Views does and
// opening an element type asks the browser for its first page.
void Shell::activateModelTreeItem(const QString &key)
{
    const auto group=key.section('/',0,0),name=key.section('/',1);
    modelTree->setProperty("modelTreeActivated",key);
    auto focus=[](QWidget *w) { if(!w) return; w->setFocus();
        if(auto edit=qobject_cast<QLineEdit *>(w)) edit->selectAll(); };
    if(group=="model") raiseDock(inspectorDock);
    else if(group=="parameters" && !name.isEmpty()) {
        raiseDock(modelPanelDock); focus(findChild<QLineEdit *>("modelParameter_"+name));
    } else if(group=="bodies" && !name.isEmpty()) {
        const auto body=name.section('/',0,0);
        raiseDock(modelPanelDock);
        auto field=findChild<QLineEdit *>("modelBodyTarget_"+body);
        if(!field || !field->isEnabled()) field=findChild<QLineEdit *>("modelBodyPressure_"+body);
        focus(field);
    } else if((group=="constraints" || group=="boundaries") && !name.isEmpty()) {
        raiseDock(modelPanelDock);
        if(auto list=findChild<QListWidget *>(group=="constraints"?"modelConstraintList":"modelBoundaryList"))
            for(int i=0;i<list->count();++i)
                if(list->item(i)->data(Qt::UserRole).toString()==name) {
                    list->setCurrentRow(i); list->scrollToItem(list->item(i)); list->setFocus(); break;
                }
    } else if((group=="quantities" || group=="method_instances") && !name.isEmpty()) {
        raiseDock(analysisDock);
        const bool method=group=="method_instances";
        if(auto list=findChild<QListWidget *>(method?"analysisMethodList":"analysisQuantityList"))
            for(int i=0;i<list->count();++i)
                if(list->item(i)->text().startsWith(name+" ")) {
                    list->setCurrentRow(i); list->scrollToItem(list->item(i)); break;
                }
        if(auto choice=findChild<QComboBox *>(method?"analysisMethodChoice":"analysisQuantityChoice")) {
            const int index=choice->findText(name);
            if(index>=0) choice->setCurrentIndex(index);
        }
    } else if(group=="elements" && !name.isEmpty()) {
        raiseDock(selectionDock);
        static const QHash<QString,int> plural={{"vertices",ElementKey::Vertex},{"edges",ElementKey::Edge},
            {"facets",ElementKey::Facet},{"bodies",ElementKey::Body},{"facetedges",ElementKey::Facetedge}};
        const int type=plural.value(name,ElementKey::None);
        if(auto types=findChild<QComboBox *>("browseType")) {
            const int index=types->findData(type);
            if(index>=0 && index!=types->currentIndex()) types->setCurrentIndex(index);
            else if(index>=0) { browseType=type; browseOffset=0; requestElementPage(type,0); }
        }
    } else if(group=="procedures" && !name.isEmpty()) {
        showProcedureInEditor(name);           // D-238: the Editor replaces the Source dock
    } else if(group=="views" && !name.isEmpty()) {
        if(name=="Home" && viewport->presentation.home) viewport->homeView();
        else for(const auto &v:viewport->presentation.views)
            if(v.name==name) { viewport->restoreView(v); break; }
    }
}

// The tree's item menu: the owning panel's actions for that item.
void Shell::showModelTreeMenu(const QPoint &at)
{
    auto item=modelTree->itemAt(at);
    if(!item) return;
    const auto key=item->data(0,keyRole).toString();
    const auto group=key.section('/',0,0),name=key.section('/',1);
    if(name.isEmpty() && group!="model") return;
    QMenu menu(this);
    menu.setObjectName("modelTreeContextMenu");
    menu.setToolTipsVisible(true);
    contextMenu=&menu;
    auto open=[&](const QString &text,const QString &id) {
        auto a=menu.addAction(text,this,[this,key]{activateModelTreeItem(key);});
        a->setObjectName(id); return a;
    };
    if(group=="model") open("Show in Inspector","treeShowInspector");
    else if(group=="parameters") open("Edit parameter","treeEditParameter");
    else if(group=="bodies") {
        auto target=findChild<QLineEdit *>("modelBodyTarget_"+name);
        auto pressure=findChild<QLineEdit *>("modelBodyPressure_"+name);
        auto a=menu.addAction("Set target volume",this,[this,target]{raiseDock(modelPanelDock);if(target){target->setFocus();target->selectAll();}});
        a->setObjectName("treeBodyTarget"); a->setEnabled(target && target->isEnabled());
        a->setToolTip(target && target->isEnabled()?QString():target?target->toolTip():QString("the Model panel shows no target for this body"));
        auto b=menu.addAction("Set pressure",this,[this,pressure]{raiseDock(modelPanelDock);if(pressure){pressure->setFocus();pressure->selectAll();}});
        b->setObjectName("treeBodyPressure"); b->setEnabled(pressure && pressure->isEnabled());
    } else if(group=="constraints" || group=="boundaries") open("Show in Model panel","treeShowModelPanel");
    else if(group=="quantities") {
        open("Show in Analysis panel","treeShowAnalysis");
        const auto spec=Actions::find("analysis.quantity_report");
        auto report=menu.addAction(spec?spec->title:QString("Report quantities"),this,[this] {
            runAnalysisAction("analysis.quantity_report",{},"Model tree");
        });
        report->setObjectName("treeQuantityReport");
        const auto status=spec?Actions::availability(*spec,publishedValues(),haveEngineState()):Actions::Status();
        report->setEnabled(spec && status.usable());
        report->setToolTip(status.usable()?spec->summary:status.explanation);
    } else if(group=="method_instances") open("Show in Analysis panel","treeShowAnalysis");
    else if(group=="elements") open("Browse "+name,"treeBrowseElements");
    else if(group=="procedures") open(item->data(0,kindRole).toString()=="procedure"?
                                      QString("Call procedure..."):QString("Show in Source symbols"),"treeProcedure");
    else if(group=="views") open("Restore view","treeRestoreView");
    if(controlHelp) controlHelp->addHelpItem(&menu,modelTree);   // D-258 Task 7
    menu.exec(modelTree->viewport()->mapToGlobal(at));
}

// ---- viewport context menus ------------------------------------------------

const QList<QPair<QString,QString>> &Shell::elementContextActions()
{
    static const QList<QPair<QString,QString>> actions={
        {"selection.inspect","Inspect"},{"viewport.selection","Zoom to"},
        {"mesh.refine_selected","Refine"},{"mesh.equiangulate_selected","Equiangulate"},
        {"mesh.delete_selected","Delete"},{"mesh.dissolve_selected","Dissolve"},
        {"model.fix","Set fixed"},{"model.unfix","Unset fixed"},
        {"model.set_attribute","Set colour..."},{"mesh.pop_selected","Pop"}};
    return actions;
}

// The element types each operation applies to, as doc/commands.htm gives
// them: refine edges and facets, equiangulate edges, delete edges and facets,
// dissolve vertices, edges and facets, pop vertices and edges, fixed on
// vertices, edges and facets, and colour on edges and facets.
QStringList Shell::elementContextTypes(const QString &id)
{
    static const QHash<QString,QStringList> types={
        {"selection.inspect",{"vertex","edge","facet"}},{"viewport.selection",{"vertex","edge","facet"}},
        {"mesh.refine_selected",{"edge","facet"}},{"mesh.equiangulate_selected",{"edge"}},
        {"mesh.delete_selected",{"edge","facet"}},{"mesh.dissolve_selected",{"vertex","edge","facet"}},
        {"model.fix",{"vertex","edge","facet"}},{"model.unfix",{"vertex","edge","facet"}},
        {"model.set_attribute",{"edge","facet"}},{"mesh.pop_selected",{"vertex","edge"}}};
    return types.value(id);
}

QString Shell::elementContextRefusal(const QString &id) const
{
    if(id=="selection.inspect" || id=="viewport.selection")
        return selection.isSet()?QString():QString("nothing is selected");
    if(const auto spec=Actions::find(id)) {
        const auto status=Actions::availability(*spec,publishedValues(),haveEngineState());
        if(!status.usable()) return status.explanation;
    }
    QString why;
    if(id.startsWith("mesh.")) meshSelectionSelector(&why);
    else if(id=="model.fix" || id=="model.unfix") modelSelectionSelector(&why,{"vertex","edge","facet"});
    else if(id=="model.set_attribute") modelSelectionSelector(&why,{"edge","facet"});
    return why;
}

bool Shell::runElementContextAction(const QString &id)
{
    setProperty("lastContextAction",id);
    if(id=="selection.inspect") { raiseDock(selectionDock); return selection.isSet(); }
    if(id=="viewport.selection") { viewport->zoomToSelection(); return true; }
    // The Mesh panel's own origins, so History reads the same either way.
    static const QHash<QString,QString> meshOrigins={
        {"mesh.refine_selected","Mesh refine (selection)"},
        {"mesh.equiangulate_selected","Mesh equiangulate (selection)"},
        {"mesh.delete_selected","Mesh delete (selection)"},
        {"mesh.dissolve_selected","Mesh dissolve (selection)"},
        {"mesh.pop_selected","Mesh pop (selection)"}};
    if(meshOrigins.contains(id)) return runSelectionMeshAction(id,meshOrigins.value(id));
    if(id=="model.fix") return runSelectionFixed(id,"Fix selection");
    if(id=="model.unfix") return runSelectionFixed(id,"Unfix selection");
    if(id=="model.set_attribute") {
        QString why;
        if(modelSelectionSelector(&why,{"edge","facet"}).isEmpty()) {
            transcript->appendPlainText("[Set colour not sent: "+why+"]");
            return false;
        }
        // The registry's own form: the user captures the selection and picks
        // the colour there, and the form sends through Shell::dispatch.
        auto form=openActionForm(id);
        if(!form) return false;
        form->setValue("scope","confirmed selection");
        form->setValue("property","color");
        return true;
    }
    return false;
}

namespace {
QAction *viewGroup(Shell &shell,const QString &name)
{
    auto group=viewSubmenu(shell.menuBar(),name);
    return group ? group->menuAction() : nullptr;
}

// Clockwise from Fit. Keep the same three camera anchors across 3D tasks.
QString bindViewportWheel(QuickWheel &menu,Shell &shell,bool engineView)
{
    auto &v=*shell.viewport;
    auto named=[&](int i,const QString &name,const QString &label,const QString &icon) {
        menu.bind(i,label,icon,shell.findChild<QAction *>(name));
    };
    named(0,"fitViewAction","Fit view","maximize");
    menu.bind(4,"Views","view-cube",viewGroup(shell,"Standard views"));
    menu.bind(7,"Home","house",v.navigationActions.value(7));
    named(5,"actionSectionPlane","Section","ev-section");
    menu.bind(6,"Style","layers",viewGroup(shell,"Visual style"));
    if(!engineView) {
        auto chooser=shell.viewportCentre->findChild<QWidget *>("sketchPlaneChooser");
        if(chooser && chooser->isVisible()) {
            const QStringList names={"XY","XZ","YZ","Face"};
            for(int i=0;i<4;++i)
                menu.bind(i==3?5:i+1,names[i],i==3?"target":"ev-plane",
                          chooser->findChild<QAbstractButton *>("sketchPlane"+names[i]));
            return "Plane";
        }
        const auto tab=shell.ribbon->currentTab();
        auto tool=[&](int i,const QString &id,const QString &label,const QString &icon=QString()) {
            const auto spec=Actions::find(id);
            menu.bind(i,label,icon.isEmpty() && spec ? spec->icon : icon,shell.ribbon->button(id));
        };
        if(tab=="FLUID") {
            tool(1,"design.place_fluid","Place fluid");
            tool(2,"design.show_fluid_setup","Materials");
            tool(3,"design.contact_angles","Contact");
            tool(5,"design.gravity","Gravity");
            tool(6,"design.fill_tank","Fill tank");
        } else if(tab=="MESH") {
            tool(1,"design.show_mesh","Sizing");
            tool(2,"design.preview_mesh","Preview");
            tool(3,"design.measure","Measure");
        } else if(tab=="STUDY") {
            tool(1,"design.show_study","Setup");
            tool(2,"design.study_preview","Preview");
            tool(3,"design.study_solve","Solve");
            tool(5,"design.show_datafile","Datafile");
            tool(6,"stability.convergence","Monitor");
        } else if(tab=="RESULTS") {
            tool(1,"design.show_results","Report");
            tool(2,"design.show_regime","Map");
            tool(3,"stability.classify","Classify");
            tool(5,"stability.modes","Modes");
            tool(6,"stability.track","Track");
        } else if(tab=="RESEARCH") {
            tool(1,"research.open","Open","folder-open");
            tool(2,"research.workspace","Scores","layout-dashboard");
            tool(3,"research.figures","Figures","ev-results");
            tool(5,"research.report","Report","ev-report");
            tool(6,"research.manifest","Manifest","file-text");
        } else {
            tool(1,"design.sketch_new","Sketch");
            tool(2,"design.move","Move");
            tool(3,"design.rotate","Rotate");
            tool(5,"design.measure","Measure");
            tool(6,"design.duplicate","Duplicate");
            return "Design";
        }
        return tab;
    }

    auto dock=shell.workspaceChrome ? shell.workspaceChrome->activePanel() : nullptr;
    const QString panel=dock ? dock->objectName() : QString();
    auto action=[&](int i,const QString &id,const QString &label,const QString &icon) {
        named(i,"action_"+id,label,icon);
    };
    if(panel=="mesh") {
        named(1,"refineAction","Refine all","ev-mesh");
        action(2,"mesh.equiangulate","Equiangulate","ev-line");
        action(3,"mesh.average","Average all","ev-move");
        action(5,"analysis.consistency","Check","ev-checks");
        return "Mesh";
    }
    if(panel=="selection" || panel=="displayPanel") {
        menu.bind(1,"Zoom to","focus",v.navigationActions.value(9));
        menu.bind(2,"Grid","grid-3x3",v.findChild<QAction *>("viewport.grid"));
        menu.bind(3,"Camera","camera",v.navigationActions.value(8));
        if(panel=="displayPanel") return "Display";
        action(2,"analysis.element_lists","Elements","list-tree");
        action(3,"analysis.list_attributes","Attributes","list-ordered");
        return "Selection";
    }
    if(panel=="modelPanel") {
        action(1,"analysis.information","Info","info");
        action(2,"analysis.volumes","Volumes","box");
        action(3,"analysis.quantity_report","Quantities","list-ordered");
        action(5,"analysis.consistency","Check","ev-checks");
        return "Model";
    }
    if(panel=="advancedAnalysis") {
        action(1,"analysis.hessian","Hessian","ev-mesh");
        action(2,"analysis.ritz","Ritz","ev-modes");
        action(3,"analysis.eigenprobe","Eigenprobe","search");
        action(5,"analysis.stability_test","Stability","ev-checks");
        return "Analysis";
    }
    if(panel=="files" || panel=="checkpoints") {
        named(1,"openModelAction","Open","folder-open");
        named(2,"saveSnapshotAction","Snapshot","save");
        named(3,"createCheckpointAction","Checkpoint","history");
        menu.bind(5,"Copy image","copy",v.findChild<QAction *>("viewport.copy_image"));
        if(panel=="files") return "Files";
        named(1,"modelUndo","Undo","ev-undo");
        return "Checkpoints";
    }
    named(1,"stepAction","Step","step-forward");
    if(auto stop=shell.findChild<QAction *>("stopAction"); stop && stop->isEnabled())
        menu.bind(2,"Stop","circle-stop",stop);
    else named(2,"runAction","Run "+QString::number(shell.runCount->value()),"play");
    named(3,"refineAction","Refine all","ev-mesh");
    if(panel=="evolution") {
        action(5,"evolve.recalc","Recalculate","refresh-cw");
        action(6,"evolve.scale","Scale","ruler");
        return "Evolution";
    }
    return "Evolve";
}
}

void Shell::showViewportContextMenu(const QPoint &pixel,const QPoint &global)
{
    QuickWheel menu(this);
    QString caption;
    menu.setObjectName("viewportContextMenu");
    menu.setToolTipsVisible(true);
    contextMenu=&menu;
    const bool engineView=viewport->cameraMode==CameraMode::Engine;
    Viewport::Pick pick;
    if(engineView) pick=viewport->pickAt(pixel);
    QTimer refresh;
    if(pick.hit && !pick.synthetic && viewport->picked) {
        // Exactly the left-click path: select, then the engine confirms.
        viewport->picked(pick);
        // T4 (FIX-091): bind the menu to the oriented target and the picture
        // it was opened over. A changed target, or a picture the model moved
        // past, retires every item; nothing falls back to other elements.
        const int targetType=pick.type;
        const quint64 targetId=pick.id, targetGeneration=engine?engine->geometryGeneration:0;
        auto targetChanged=[this,targetType,targetId,targetGeneration]() -> QString {
            if(const auto stale=pictureStaleReason(); !stale.isEmpty()) return stale;
            if(!engine || engine->geometryGeneration!=targetGeneration)
                return QStringLiteral("another model was loaded after the menu opened");
            if(!selection.isSet() || selection.type!=targetType || selection.packedId!=targetId)
                return QStringLiteral("the selection changed after the menu opened");
            return QString();
        };
        const auto word=elementTypeWord(pick.type);
        caption=word;
        menu.setProperty("elementType",word);
        menu.addSection(viewport->hoverText(pick));
        QList<QAction *> actions;
        for(const auto &entry:elementContextActions()) {
            if(!elementContextTypes(entry.first).contains(word)) continue;
            auto a=menu.addAction(entry.second);
            a->setObjectName("context_"+entry.first);
            a->setProperty("contextId",entry.first);
            const auto id=entry.first;
            connect(a,&QAction::triggered,this,[this,id,targetChanged]{
                // T4 (FIX-091): act only on the element under the pointer when
                // the menu opened, in the picture it opened over.
                if(const auto why=targetChanged(); !why.isEmpty()) {
                    transcript->appendPlainText("[Context action not sent: "+why+"]");
                    notify("Context action not sent: "+why,6000);
                    return;
                }
                runElementContextAction(id);
            });
            actions << a;
        }
        // Confirmation is asynchronous: each item enables only once the
        // engine has confirmed the selection and the capability is available.
        auto update=[this,actions,targetChanged] {
            for(auto a:actions) {
                const auto id=a->property("contextId").toString();
                auto why=targetChanged();
                if(why.isEmpty()) why=elementContextRefusal(id);
                const auto spec=Actions::find(id);
                a->setEnabled(why.isEmpty());
                a->setToolTip(why.isEmpty()?(spec?spec->summary:a->text()):why);
            }
        };
        update();
        connect(&refresh,&QTimer::timeout,&menu,update);
        refresh.start(50);
        auto element=[&](int i,const QString &id,const QString &label,const QString &icon) {
            menu.bind(i,label,icon,menu.findChild<QAction *>("context_"+id));
        };
        element(0,"selection.inspect","Inspect","search");
        element(1,"viewport.selection","Zoom to","focus");
        if(word=="vertex") element(2,"mesh.pop_selected","Pop","move-3d");
        else element(2,"mesh.refine_selected","Refine","ev-mesh");
        if(word=="edge") element(3,"mesh.equiangulate_selected","Equiangulate","ev-line");
        else menu.bind(3,"Fit view","maximize",findChild<QAction *>("fitViewAction"));
        element(4,"model.fix","Set fixed","pin");
        element(5,"model.unfix","Unfix","ev-move");
        if(word=="vertex") menu.bind(6,"Home","house",viewport->navigationActions.value(7));
        else element(6,"model.set_attribute","Colour","palette");
        if(word=="edge") element(7,"mesh.pop_selected","Pop","move-3d");
        else menu.bind(7,"Views","view-cube",viewGroup(*this,"Standard views"));
    } else {
        auto add=[&](QAction *a){ if(a) menu.addAction(a); };
        auto sub=[&](const QString &title){ if(auto m=viewSubmenu(menuBar(),title)) menu.addMenu(m); };
        sub("Standard views");
        add(findChild<QAction *>("fitViewAction"));
        add(viewport->navigationActions.value(7));                  // Home
        add(findChild<QAction *>("setHomeViewAction"));
        add(findChild<QAction *>("saveNamedViewAction"));
        menu.addSeparator();
        sub("Visual style");
        add(viewport->navigationActions.value(8));                  // Perspective
        add(viewport->findChild<QAction *>("viewport.grid"));
        add(findChild<QAction *>("actionSectionPlane"));
        menu.addSeparator();
        add(viewport->findChild<QAction *>("viewport.copy_image"));
        caption=bindViewportWheel(menu,*this,engineView);
    }
    if(controlHelp) controlHelp->addHelpItem(&menu,viewport);   // D-258 Task 7
    menu.openWheel(global,caption);
}

void Shell::installContextMenus()
{
    viewport->contextRequested=[this](const QPoint &pixel,const QPoint &global) {
        showViewportContextMenu(pixel,global);
    };
    // D-275 Task 10: every presentation change, whoever made it, reaches the
    // settings store, so the Display panel, HUD and Settings window agree.
    viewport->presentationChanged=[this] {
        Settings::syncFromPresentation(*settingsStore,viewport->presentation);
        renderModelTree();
    };
    connect(modelTree,&QTreeWidget::itemDoubleClicked,this,[this](QTreeWidgetItem *item) {
        activateModelTreeItem(item->data(0,keyRole).toString());
    });
    connect(modelTree,&QTreeWidget::customContextMenuRequested,this,
            [this](const QPoint &at) { showModelTreeMenu(at); });
}

// ---- D-275 Task 24: settings from a page control and back -----------------

// The registry key a page control of this window changes: its settingKey
// property, or a registry row that names it as its control. Rows of the
// Settings window and the page popover have their own reset and answer none.
QString Shell::settingKeyOf(QWidget *widget) const
{
    bool mine=false;
    for(QWidget *p=widget;p;p=p->parentWidget()) {
        if(dynamic_cast<SettingRow *>(p)) return {};
        if(p==this) { mine=true;break; }
    }
    if(!mine) return {};
    const QString key=widget->property("settingKey").toString();
    if(!key.isEmpty()) return Settings::find(key)?key:QString();
    const QString name=widget->objectName();
    if(name.isEmpty()) return {};
    for(const auto &spec:Settings::all())
        if(spec.controls.contains(name)) return spec.key;
    return {};
}

void Shell::addSettingMenuItems(QMenu *menu,const QString &key)
{
    const auto *spec=Settings::find(key);
    if(!menu || !spec || !settingsStore) return;
    menu->addSeparator();
    auto show=menu->addAction("Show in Settings");
    show->setObjectName("showInSettings");
    show->setToolTip("Open the Settings window at this setting");
    connect(show,&QAction::triggered,this,[this,key] { showSettingInWindow(key); });
    auto reset=menu->addAction("Reset to default");
    reset->setObjectName("resetSettingFromPage");
    const bool engineRow=spec->scope==Settings::Scope::Engine;
    reset->setToolTip(engineRow?"Return to the value at model load":"Return to the default");
    reset->setEnabled(spec->type!=Settings::Type::Secret && spec->type!=Settings::Type::Action &&
                      settingsStore->isModified(key));
    connect(reset,&QAction::triggered,this,[this,key,engineRow] {
        settingsStore->reset(key);
        if(engineRow && settingsStore->lastRefused()) statusBar()->showMessage(settingsStore->lastNote(),5000);
    });
}

void Shell::showSettingInWindow(const QString &key)
{
    showSettingsWindow();
    if(settingsWindow) settingsWindow->showRow(key);
}

// Opens a chain of menus: chain[0] is the root menu's action (a menu bar
// item, or the menuAction of a button's menu), each later entry an item of
// the menu before it. In the last menu the item that holds the key's value
// is selected.
QWidget *Shell::openMenuChain(const QList<QAction *> &chain,const QString &key,const QPoint &rootAt)
{
    if(chain.isEmpty() || !chain.first()->menu()) return nullptr;
    while(QWidget *popup=QApplication::activePopupWidget()) popup->close();
    QMenu *menu=chain.first()->menu();
    // A minimized window's menu bar opens nothing; its menus still pop up.
    if(menuBar()->actions().contains(chain.first()) && !isMinimized()) menuBar()->setActiveAction(chain.first());
    if(!menu->isVisible()) {
        const QPoint at=menuBar()->actions().contains(chain.first())
            ?menuBar()->mapToGlobal(menuBar()->actionGeometry(chain.first()).bottomLeft()):rootAt;
        menu->popup(at);
    }
    for(int i=1;i<chain.size();++i) {
        menu->setActiveAction(chain.at(i));
        auto *sub=chain.at(i)->menu();
        if(!sub) break;
        if(!sub->isVisible()) sub->popup(menu->mapToGlobal(menu->actionGeometry(chain.at(i)).topRight()));
        menu=sub;
    }
    QAction *item=nullptr;
    for(auto *a:menu->actions())
        if(a->property("settingKey").toString()==key && (!item || a->isChecked())) item=a;
    if(item) menu->setActiveAction(item);
    menu->setProperty("settingRevealKey",key);
    setProperty("lastSettingReveal",menu->title().remove('&'));
    return menu;
}

// The "Also on" link of a row: a menu path opens its menus; a page switches
// workspace if needed, raises its dock and flashes the control. The flash is
// Feedback::flash (the accent fill rows and values use); the tutorial coach
// is left to lessons, whose scene it is.
QWidget *Shell::revealSettingOnPage(const QString &key,const QString &page)
{
    const QStringList path=page.split(QStringLiteral(" › "));
    if(path.isEmpty() || path.first().isEmpty()) return nullptr;
    auto plain=[](QString t) {
        t.remove('&');
        while(t.endsWith(QChar(0x2026)) || t.endsWith('.')) t.chop(1);
        return t.trimmed();
    };
    for(auto *top:menuBar()->actions()) {
        if(!top->menu() || plain(top->text())!=path.first()) continue;
        QList<QAction *> chain{top};
        QMenu *menu=top->menu();
        for(int i=1;i<path.size() && menu;++i) {
            QAction *next=nullptr;
            for(auto *a:menu->actions()) if(plain(a->text())==path.at(i)) { next=a;break; }
            if(!next) { chain.clear();break; }
            chain<<next;
            menu=next->menu();
        }
        if(!chain.isEmpty()) return openMenuChain(chain,key,QPoint());
        break;
    }
    // Menus open without activating this window: an activation change closes popups.
    raise();activateWindow();
    const QString head=path.first();
    if(head=="Design") selectWorkspace(Workspace::Design);
    else if(head=="Editor") selectWorkspace(Workspace::Editor);
    else if(head=="Evolve" && workspace()!=Workspace::Evolve) selectWorkspace(Workspace::Evolve);
    static const QHash<QString,QString> docks={{"Evolve › Display","displayPanel"},{"Evolve › Evolution","evolution"},
                                               {"Console","console"},{"Inspector","inspector"}};
    QString dockName=docks.value(path.mid(0,2).join(QStringLiteral(" › ")),docks.value(head));
    QDockWidget *dock=dockName.isEmpty()?nullptr:findChild<QDockWidget *>(dockName);
    if(dock && !dock->isVisible() && workspace()!=Workspace::Evolve) {
        selectWorkspace(Workspace::Evolve);
    }
    raiseDock(dock);
    QWidget *target=nullptr;
    if(head=="viewport HUD" && viewport) target=viewport->hud;
    if(!target)
        for(auto *w:(dock?static_cast<QWidget *>(dock):static_cast<QWidget *>(this))->findChildren<QWidget *>()) {
            if(w->window()!=this || settingKeyOf(w)!=key) continue;
            if(!target || (w->isVisible() && !target->isVisible())) target=w;
        }
    if(!target) {
        // A menu item bound to the key (the Editor's settings menu): open
        // its menus from the button that owns the root menu.
        for(auto *a:findChildren<QAction *>()) {
            if(a->property("settingKey").toString()!=key) continue;
            QList<QAction *> chain;
            QMenu *menu=nullptr;
            for(auto *o:a->associatedObjects()) if((menu=qobject_cast<QMenu *>(o))) break;
            while(menu) {
                chain.prepend(menu->menuAction());
                QMenu *parentMenu=nullptr;
                for(auto *o:menu->menuAction()->associatedObjects()) if((parentMenu=qobject_cast<QMenu *>(o))) break;
                menu=parentMenu;
            }
            if(chain.isEmpty()) continue;
            QPoint at=mapToGlobal(rect().center());
            for(auto *button:findChildren<QToolButton *>())
                if(button->menu()==chain.first()->menu() && button->isVisible()) { at=button->mapToGlobal(button->rect().bottomLeft());break; }
            return openMenuChain(chain,key,at);
        }
        // A toolbar action named like the page (Window › Engine › Startup options).
        for(auto *a:findChildren<QAction *>())
            if(plain(a->text())==path.last())
                for(auto *o:a->associatedObjects())
                    if(auto *w=qobject_cast<QWidget *>(o); w && !qobject_cast<QMenu *>(w) && w->isVisible()) { target=w;break; }
    }
    if(!target) target=dock;
    if(!target) return nullptr;
    for(QWidget *p=target->parentWidget();p;p=p->parentWidget())
        if(auto *scroll=qobject_cast<QScrollArea *>(p)) scroll->ensureWidgetVisible(target);
    target->setProperty("settingRevealed",target->property("settingRevealed").toInt()+1);
    setProperty("lastSettingReveal",target->objectName());
    Feedback::flash(target);
    return target;
}
