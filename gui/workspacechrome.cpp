#include "docktitle.h"
#include "appsettings.h"
#include "settings/settingsstore.h"
#include <QApplication>
// gui/workspacechrome.cpp
// D-244: Evolve's panel rail and bottom drawer strip (workspacechrome.h).
#include "workspacechrome.h"
#include "responsive.h"
#include "shell.h"
#include "theme.h"
#include "motionwidgets.h"
#include <QAccessible>
#include <QDockWidget>
#include <QEvent>
#include <QFrame>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QMenu>
#include <QPushButton>
#include <QResizeEvent>
#include <QScreen>
#include <QScrollArea>
#include <QScrollBar>
#include <QStyle>
#include <QSet>
#include <QSettings>
#include <QTabBar>
#include <QTimer>
#include <QToolBar>
#include <QToolButton>
#include <QVBoxLayout>

namespace {
struct Pane { const char *name, *title, *icon; };
// Full panel titles (DockTitle keeps a dock's full title in its tooltip) and
// one outline icon family: information, step, triangulation, target, clock.
const Pane panes[]={
    {"inspector","Inspector","info"},{"evolution","Evolution","step-forward"},
    {"mesh","Mesh","ev-mesh"},{"selection","Selection","target"},
    {"modelPanel","Model","box"},{"displayPanel","Display","eye"},
    {"advancedAnalysis","Advanced Analysis","search"},{"files","Files","folder-open"},
    {"checkpoints","Checkpoints","save"},
    {"console","Console","terminal"},{"history","History","history"}};
const Pane *pane(const QString &name)
{
    for(const auto &p:panes) if(name==QLatin1String(p.name)) return &p;
    return nullptr;
}
}

namespace {
// D-252 QoL 6: the Evolve rail panel and drawer pane the user left, across
// switches and restarts. Verification routes neither read nor write it.
QSettings memory() { return appSettings(); }
}

WorkspaceChrome::WorkspaceChrome(Shell &s)
    : QObject(&s), shell(s)
{
    if(Motion::verificationLocked()) return;
    const auto panel=memory().value("workspace/evolve/panel").toString();
    const auto drawer=memory().value("workspace/evolve/drawer").toString();
    if((primaryPanels()+secondaryPanels()).contains(panel)) lastPanel=panel;
    if(drawerPanes().contains(drawer)) lastDrawer=drawer;
    railVisible=shell.settingsStore->value("workspace/evolve/rail").toBool();   // D-275 Task 11
}

QStringList WorkspaceChrome::primaryPanels() { return {"inspector","evolution","mesh","selection"}; }
QStringList WorkspaceChrome::secondaryPanels() { return {"modelPanel","displayPanel","advancedAnalysis","files","checkpoints"}; }
QStringList WorkspaceChrome::drawerPanes() { return {"console","history"}; }

QDockWidget *WorkspaceChrome::dock(const QString &name) const
{
    return shell.findChild<QDockWidget *>(name,Qt::FindDirectChildrenOnly);
}

bool WorkspaceChrome::evolve() const { return !shell.editorMode && !shell.designMode; }

QPushButton *WorkspaceChrome::makeRow(const QString &name,const QString &title,const QString &icon,QWidget *parent)
{
    // A flat push button, so its icon and label sit at the left edge.
    auto row=new QPushButton(parent);
    row->setObjectName("panelSelector_"+name);
    row->setProperty("workspaceDock",name);
    row->setProperty("selectorGroup",QStringLiteral("Panels"));
    row->setProperty("railRow",true);
    row->setText(title);
    row->setCheckable(true);
    row->setFlat(true);
    row->setAutoDefault(false);
    row->setFocusPolicy(Qt::TabFocus);
    row->setIconSize(QSize(16,16));
    row->setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Fixed);
    row->setAccessibleName(title+" panel");
    row->setToolTip(title+" panel");
    Theme::themed(row,icon);
    row->installEventFilter(this);
    connect(row,&QPushButton::clicked,this,[this,name] {
        if(auto d=dock(name)) openPanel(d); else refresh();
    });
    rows.insert(name,row);
    return row;
}

QToolButton *WorkspaceChrome::makeStripButton(QAction *action,const QString &objectName,const QString &text,const QString &icon)
{
    // The toolbar makes the button for the action, so the chrome contract
    // (every toolbar button is a command with a menu path) holds. Like Reset
    // layout, these layout actions have no shortcut and no command name:
    // Window > Drawer and the strip's own keyboard focus reach them, and
    // Ctrl+L stays Focus console's.
    action->setText(text);
    action->setToolTip(text);
    Theme::themed(action,icon);
    drawerBar->addAction(action);
    stripActions.append(action);
    auto button=qobject_cast<QToolButton *>(drawerBar->widgetForAction(action));
    button->setObjectName(objectName);
    button->setAutoRaise(true);
    button->setFocusPolicy(Qt::TabFocus);
    button->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    button->setIconSize(QSize(16,16));
    button->setAccessibleName(text);
    button->setToolTip(text);
    button->setProperty("stripButton",true);
    Theme::themed(button,icon);
    button->installEventFilter(this);
    return button;
}

QWidget *WorkspaceChrome::wrap(QWidget *pages)
{
    auto centre=new QWidget(&shell);
    centre->setObjectName("workspaceCentre");
    auto layout=new QHBoxLayout(centre);
    layout->setContentsMargins(0,0,0,0);
    layout->setSpacing(0);
    layout->addWidget(pages,1);

    auto frame=new QFrame(centre);
    frame->setObjectName("evolvePanelRail");
    frame->setAttribute(Qt::WA_StyledBackground);
    frame->setAccessibleName("Evolve panels");
    auto column=new QVBoxLayout(frame);
    column->setContentsMargins(6,8,6,8);
    column->setSpacing(2);
    for(const auto &name:primaryPanels()) {
        const auto p=pane(name);
        column->addWidget(makeRow(name,p->title,p->icon,frame));
    }
    auto divider=new QFrame(frame);
    divider->setObjectName("evolveRailDivider");
    divider->setFrameShape(QFrame::HLine);
    divider->setFixedHeight(9);
    column->addWidget(divider);
    // The secondary list scrolls by itself on short windows, so the four
    // primary rows above it stay in place.
    secondary=new QScrollArea(frame);
    secondary->setObjectName("evolveRailSecondary");
    secondary->setFrameShape(QFrame::NoFrame);
    secondary->setWidgetResizable(true);
    secondary->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    secondary->setAccessibleName("More Evolve panels");
    auto list=new QWidget;
    list->setObjectName("evolveRailSecondaryList");
    auto rowsLayout=new QVBoxLayout(list);
    rowsLayout->setContentsMargins(0,0,0,0);
    rowsLayout->setSpacing(2);
    for(const auto &name:secondaryPanels()) {
        const auto p=pane(name);
        rowsLayout->addWidget(makeRow(name,p->title,p->icon,list));
    }
    rowsLayout->addStretch(1);
    secondary->setWidget(list);
    column->addWidget(secondary,1);
    railFrame=frame;
    layout->addWidget(frame);

    // The saved bottom toolbar hosts the header while the drawer is collapsed.
    // Move the same controls into the open pane's title when docked.
    drawerHost=new QToolBar("Console and History",&shell);
    drawerHost->setObjectName("evolveDrawer");
    drawerHost->setMovable(false);
    drawerHost->setFloatable(false);
    drawerHost->toggleViewAction()->setVisible(false);
    drawerHost->setContextMenuPolicy(Qt::PreventContextMenu);
    shell.addToolBar(Qt::BottomToolBarArea,drawerHost);
    auto host=new QWidget;
    auto hostLayout=new QHBoxLayout(host);
    hostLayout->setContentsMargins(0,0,0,0);
    drawerHost->addWidget(host);
    drawerBar=new QToolBar("Console and History",&shell);
    drawerBar->setObjectName("evolveDrawerHeader");
    drawerBar->setMovable(false);
    drawerBar->setFloatable(false);
    drawerBar->setAccessibleName("Console and History");
    drawerBar->toggleViewAction()->setVisible(false);
    drawerBar->setContextMenuPolicy(Qt::PreventContextMenu);
    drawerBar->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    if(auto overflow=drawerBar->findChild<QToolButton *>("qt_toolbar_ext_button")) {
        overflow->setAccessibleName("More drawer controls");
        overflow->setToolTip("More drawer controls");
    }
    for(const auto &name:drawerPanes()) {
        const auto p=pane(name);
        auto action=new QAction(this);
        action->setCheckable(true);
        auto button=makeStripButton(action,"drawerSelector_"+name,p->title,p->icon);
        button->setProperty("workspaceDock",name);
        button->setProperty("selectorGroup",QStringLiteral("Drawer"));
        button->setAccessibleName(QString(p->title)+" drawer");
        action->setToolTip(name=="console"?"Console (Ctrl+L)":"History - double-click a command to run it again");
        connect(action,&QAction::triggered,this,[this,name] {
            if(auto d=dock(name)) openDrawer(d); else refresh();
        });
        rows.insert(name,button);
    }
    auto spacer=new QWidget(drawerBar);
    spacer->setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Preferred);
    drawerBar->addWidget(spacer);
    panelAction=new QAction("Collapse panel",this);
    Theme::themed(panelAction,"panel-right-close");
    stripActions.append(panelAction);
    connect(panelAction,&QAction::triggered,this,[this] { setPanelCollapsed(!panelCollapsed()); });
    auto drawerAction=new QAction(this);
    drawerToggle=makeStripButton(drawerAction,"drawerCollapse","Collapse drawer","panel-bottom-close");
    drawerToggle->setToolButtonStyle(Qt::ToolButtonIconOnly);
    connect(drawerAction,&QAction::triggered,this,[this] { setDrawerCollapsed(!drawerCollapsed()); });
    hostLayout->addWidget(drawerBar);
    treeAction=new QAction("Collapse model tree",this);
    Theme::themed(treeAction,"panel-left-close");
    connect(treeAction,&QAction::triggered,this,[this] { setTreeCollapsed(!treeCollapsed); });
    edge=new SelectionIndicator(frame,SelectionIndicator::Shape::Edge,"railEdgeIndicator");
    line=new SelectionIndicator(drawerBar,SelectionIndicator::Shape::TopLine,"drawerLineIndicator");
    fitRail();
    // Decide before the first show, so a window opened on a short screen is
    // not held above it by the non-compact minimum.
    setCompactRail(Responsive::shortWindow(&shell,shell.height()));
    frame->installEventFilter(this);
    shell.installEventFilter(this);
    refresh();
    return centre;
}

// The rail is as wide as its widest label, so no label is clipped, plus room
// for the secondary list's scroll bar when the window is short.
void WorkspaceChrome::fitRail()
{
    if(!railFrame) return;
    int width=0;
    for(auto row:rows) if(row->property("railRow").toBool()) {
        row->setMinimumWidth(0);
        width=qMax(width,row->sizeHint().width());
    }
    for(auto row:rows) if(row->property("railRow").toBool()) row->setMinimumWidth(width);
    const int bar=secondary->verticalScrollBar()->sizeHint().width();
    secondary->setMinimumWidth(width+bar);
    const auto m=railFrame->layout()->contentsMargins();
    railFrame->setFixedWidth(width+bar+m.left()+m.right());
    // The secondary list may shrink to one whole row (it scrolls), so the
    // rail never sets a taller minimum than the docks beside it.
    const int row=rows.value(secondaryPanels().first())->sizeHint().height();
    secondary->setMinimumHeight(row+2*secondary->frameWidth());
}

void WorkspaceChrome::setCompactRail(bool on)
{
    if(!railFrame || on==compactRail) return;
    compactRail=on;
    railFrame->setProperty("compact",on);
    railFrame->layout()->setContentsMargins(6,on?4:8,6,on?4:8);
    for(auto row:rows) if(row->property("railRow").toBool()) {
        row->style()->unpolish(row);
        row->style()->polish(row);
        row->updateGeometry();
    }
    fitRail();
}

void WorkspaceChrome::bind()
{
    if(!treeToggle) {
        auto tree=dock("model");
        auto title=tree?dynamic_cast<DockTitle *>(tree->titleBarWidget()):nullptr;
        if(title) {
            treeToggle=title->addControl(treeAction,"modelTreeCollapse");
            connect(tree,&QDockWidget::topLevelChanged,this,[this](bool floating) {
                if(floating) setTreeCollapsed(false);
                treeToggle->setVisible(!floating);
            });
        }
    }
    QStringList names=primaryPanels()+secondaryPanels()+drawerPanes();
    for(const auto &name:names) {
        auto d=dock(name);
        if(!d || bound.contains(d)) continue;
        bound.append(d);
        if(!drawerPanes().contains(name)) {
            addPanelSwitch(d);
            if(auto title=dynamic_cast<DockTitle *>(d->titleBarWidget())) {
                auto toggle=title->addControl(panelAction,"panelCollapse");
                connect(d,&QDockWidget::topLevelChanged,toggle,[toggle](bool floating) {
                    toggle->setVisible(!floating);
                });
            }
        }
        connect(d,&QDockWidget::visibilityChanged,this,[this,d](bool visible) {
            if(visible) parked.removeAll(d);
            if(visible && !d->isFloating() && !normalizing) opened(d);
            schedule();
        });
        d->installEventFilter(this);
        connect(d,&QDockWidget::topLevelChanged,this,[this] { schedule(); });
        // A Window menu toggle opens the pane as its selector does; Qt alone
        // would show it as a background tab, which is parked again.
        connect(d->toggleViewAction(),&QAction::triggered,this,[this,d](bool checked) {
            if(!checked || !evolve() || d->isFloating()) return;
            if(drawerPanes().contains(d->objectName())) openDrawer(d); else openPanel(d);
        });
        connect(d,&QDockWidget::dockLocationChanged,this,[this] { schedule(); });
    }
    fitRail();
    schedule();
}

void WorkspaceChrome::restoreRemembered()
{
    if(Motion::verificationLocked() || !evolve()) return;
    if(auto d=dock(lastPanel); d && activePanel() && activePanel()!=d) openPanel(d);
    if(auto d=dock(lastDrawer); d && activeDrawer() && activeDrawer()!=d) openDrawer(d);
}

void WorkspaceChrome::opened(QDockWidget *d)
{
    openedAt.insert(d,++sequence);
    const QString name=d->objectName();
    if(drawerPanes().contains(name)) lastDrawer=name;
    else lastPanel=name;
    if(!Motion::verificationLocked() && !normalizing)
        memory().setValue(drawerPanes().contains(name)?"workspace/evolve/drawer":"workspace/evolve/panel",name);
}

void WorkspaceChrome::park(QDockWidget *d)
{
    if(!isParked(d)) parked.append(d);
    d->hide();
}

bool WorkspaceChrome::isParked(QDockWidget *d) const
{
    for(const auto &p:parked) if(p==d) return true;
    return false;
}

void WorkspaceChrome::schedule()
{
    if(pending) return;
    pending=true;
    QTimer::singleShot(0,this,[this] {
        pending=false;
        if(evolve()) normalize(false);
        refresh();
    });
}

QTabBar *WorkspaceChrome::tabBarOf(QDockWidget *d,int *index) const
{
    if(!d || d->isFloating()) return nullptr;
    const QString title=d->windowTitle();
    for(auto bar:shell.findChildren<QTabBar *>(QString(),Qt::FindDirectChildrenOnly)) {
        // Qt parks a tab bar it no longer needs outside the window.
        if(!bar->isVisible() || !shell.rect().intersects(bar->geometry())) continue;
        for(int i=0;i<bar->count();++i) if(bar->tabText(i)==title) { if(index) *index=i; return bar; }
    }
    return nullptr;
}

// A dock is on top when it is shown and not behind another tab.
bool WorkspaceChrome::onTop(QDockWidget *d) const
{
    if(!d || !d->isVisible()) return false;
    int index=-1;
    auto bar=tabBarOf(d,&index);
    return !bar || bar->currentIndex()==index;
}

void WorkspaceChrome::exclusive(const QStringList &names,QDockWidget *keep,bool preferCurrentTab)
{
    QHash<int,QList<QDockWidget *>> open;
    for(const auto &name:names) if(auto d=dock(name))
        if(!d->isFloating() && !d->isHidden()) open[int(shell.dockWidgetArea(d))].append(d);
    for(auto it=open.cbegin();it!=open.cend();++it) {
        const auto &list=it.value();
        if(list.size()<2) continue;
        QDockWidget *survivor=keep && list.contains(keep)?keep:nullptr;
        if(!survivor && !preferCurrentTab) {
            quint64 latest=0;
            for(auto d:list) if(openedAt.value(d)>latest) { latest=openedAt.value(d); survivor=d; }
        }
        if(!survivor) for(auto d:list) if(onTop(d)) { survivor=d; break; }
        if(!survivor) survivor=list.first();
        for(auto d:list) if(d!=survivor) park(d);
        survivor->raise();
    }
}

// Parks the other open panes in keep's dock area before keep is shown.
// Showing a dock activates the window's layout at once; with both panes in
// the area for that moment its minimum can exceed a short window, which
// then grows (911x512 at 150%: 526 px) and does not shrink back.
void WorkspaceChrome::clearArea(const QStringList &names,QDockWidget *keep)
{
    const auto area=shell.dockWidgetArea(keep);
    for(const auto &name:names) if(auto d=dock(name))
        if(d!=keep && !d->isFloating() && !d->isHidden() && shell.dockWidgetArea(d)==area) park(d);
}

void WorkspaceChrome::normalize(bool preferCurrentTab)
{
    if(normalizing) return;
    normalizing=true;
    exclusive(primaryPanels()+secondaryPanels(),nullptr,preferCurrentTab);
    exclusive(drawerPanes(),nullptr,preferCurrentTab);
    normalizing=false;
}

void WorkspaceChrome::restored(const QJsonObject &saved)
{
    openedAt.clear();
    parked.clear();
    normalize(true);
    // A layout saved on another monitor arrangement can put a floating panel
    // off every screen; bring it back to the window's screen.
    auto screen=shell.screen()?shell.screen():QGuiApplication::primaryScreen();
    for(auto d:shell.findChildren<QDockWidget *>(QString(),Qt::FindDirectChildrenOnly)) {
        if(!d->isFloating() || !screen) continue;
        bool visible=false;
        for(auto s:QGuiApplication::screens()) visible|=s->availableGeometry().intersects(d->frameGeometry());
        if(!visible) {
            const QRect area=screen->availableGeometry();
            QRect r=d->frameGeometry();
            r.setSize(r.size().boundedTo(area.size()));
            r.moveCenter(area.center());
            d->setGeometry(r);
        }
    }
    const auto panel=saved.value("panel").toString(), drawer=saved.value("drawer").toString();
    if((primaryPanels()+secondaryPanels()).contains(panel)) lastPanel=panel;
    if(drawerPanes().contains(drawer)) lastDrawer=drawer;
    setTreeCollapsed(saved.value("tree_collapsed").toBool());
    refresh();
}

QJsonObject WorkspaceChrome::state() const
{
    QJsonObject result;
    result.insert("version",1);
    result.insert("panel",activePanel()?activePanel()->objectName():lastPanel);
    result.insert("drawer",activeDrawer()?activeDrawer()->objectName():lastDrawer);
    result.insert("panel_collapsed",panelCollapsed());
    result.insert("drawer_collapsed",drawerCollapsed());
    if(treeCollapsed) result.insert("tree_collapsed",true);
    return result;
}

void WorkspaceChrome::prepare(bool toEvolve)
{
    if(toEvolve || !railFrame) return;
    railFrame->hide();
    drawerBar->hide();
    drawerHost->hide();
}

void WorkspaceChrome::sync()
{
    if(!railFrame) return;
    const bool on=evolve();
    railFrame->setVisible(on && (railVisible || panelCollapsed()));
    if(on) schedule(); else refresh();
    positionDrawerHeader();
}

void WorkspaceChrome::openPanel(QDockWidget *d)
{
    if(!d) return;
    collapsedPanels.clear();
    if(d->isFloating()) {
        // A floating panel is raised where it is.
        d->show(); d->raise(); d->activateWindow();
    } else {
        swapPane(activePanel()!=d?activePanel():nullptr,[&] {
            opened(d);
            clearArea(primaryPanels()+secondaryPanels(),d);
            normalizing=true;
            d->show(); d->raise();
            normalizing=false;
            exclusive(primaryPanels()+secondaryPanels(),d,false);
        });
    }
    lastPanel=d->objectName();
    refresh();
}

void WorkspaceChrome::openDrawer(QDockWidget *d)
{
    if(!d) return;
    if(d->isFloating()) {
        d->show(); d->raise(); d->activateWindow();
    } else {
        swapPane(activeDrawer()!=d?activeDrawer():nullptr,[&] {
            opened(d);
            clearArea(drawerPanes(),d);
            normalizing=true;
            d->show(); d->raise();
            normalizing=false;
            exclusive(drawerPanes(),d,false);
        });
    }
    lastDrawer=d->objectName();
    refresh();
}

QDockWidget *WorkspaceChrome::activePanel() const
{
    for(const auto &name:primaryPanels()+secondaryPanels())
        if(auto d=dock(name)) if(!d->isFloating() && shell.dockWidgetArea(d)==Qt::RightDockWidgetArea && onTop(d)) return d;
    return nullptr;
}

QDockWidget *WorkspaceChrome::activeDrawer() const
{
    for(const auto &name:drawerPanes())
        if(auto d=dock(name)) if(!d->isFloating() && onTop(d)) return d;
    return nullptr;
}

// The panel area is the right dock area: collapsing it hides whatever is open
// there, so the viewport gets the width back; showing it brings that back.
bool WorkspaceChrome::panelCollapsed() const
{
    for(auto d:shell.findChildren<QDockWidget *>(QString(),Qt::FindDirectChildrenOnly))
        if(!d->isFloating() && !d->isHidden() && shell.dockWidgetArea(d)==Qt::RightDockWidgetArea
           && !d->property("workspaceIndependent").toBool()) return false;
    return true;
}

bool WorkspaceChrome::drawerCollapsed() const
{
    for(const auto &name:drawerPanes()) if(auto d=dock(name)) if(!d->isFloating() && !d->isHidden()) return false;
    return true;
}

void WorkspaceChrome::setPanelCollapsed(bool collapsed)
{
    if(collapsed) {
        collapsedPanels.clear();
        if(auto active=activePanel()) { lastPanel=active->objectName(); panelWidth=active->width(); }
        QList<QDockWidget *> closing;
        QRect area;
        for(auto d:shell.findChildren<QDockWidget *>(QString(),Qt::FindDirectChildrenOnly))
            if(!d->isFloating() && !d->isHidden() && shell.dockWidgetArea(d)==Qt::RightDockWidgetArea
               && !d->property("workspaceIndependent").toBool()) { closing.append(d); area|=d->geometry(); }
        // D-252 S3: the state changes at once; a grab of the panel area slides
        // out to the right and fades (Emphasis exit) while the viewport grows.
        Motion::crossfade(&shell,[&] {
            for(auto d:closing) { collapsedPanels.append(d); park(d); }
        },Motion::Emphasis,true,QPoint(area.width(),0),area);
        refresh();
        return;
    }
    const auto again=collapsedPanels;
    QDockWidget *panel=dock(lastPanel);
    for(const auto &d:again) if(d && d!=panel && !(primaryPanels()+secondaryPanels()).contains(d->objectName())) d->show();
    auto opening=panel?panel:dock("inspector");
    openPanel(opening);
    growDock(opening,Qt::Horizontal,panelWidth);
}

void WorkspaceChrome::growDock(QDockWidget *d,Qt::Orientation orientation,int size)
{
    // D-252 S3/S4: a user's open grows the dock (Emphasis, in-out) to the size
    // it had; the window keeps its size because only the dock split moves.
    const int ms=Motion::duration(Motion::Emphasis,true);
    if(!d || d->isFloating() || size<=0 || ms<=0 || !shell.isVisible()) return;
    const int from=orientation==Qt::Horizontal?qMax(d->minimumSizeHint().width(),24):qMax(d->minimumSizeHint().height(),24);
    if(from>=size) return;
    sizeArea(orientation,from,size,ms);
}

void WorkspaceChrome::sizeArea(Qt::Orientation orientation,int from,int size,int ms)
{
    // The area is sized, not one dock: a pane chosen while the area grows
    // takes the rest of the change, so the end matches motion Off.
    QPointer<WorkspaceChrome> self(this);
    Motion::animate(&shell,orientation==Qt::Horizontal?"panelAreaWidth":"drawerAreaHeight",from,size,ms,Motion::inOut(),
        [self,orientation](const QVariant &v) {
            if(!self) return;
            auto target=orientation==Qt::Horizontal?self->activePanel():self->activeDrawer();
            if(target && target->isVisible() && !target->isFloating())
                self->shell.resizeDocks({target},{v.toInt()},orientation);
        });
}

void WorkspaceChrome::resetDock(QDockWidget *d,Qt::Orientation orientation,int size)
{
    const int from=orientation==Qt::Horizontal?d->width():d->height();
    const int ms=Motion::duration(Motion::Standard,true);
    if(ms<=0) { shell.resizeDocks({d},{size},orientation); return; }
    sizeArea(orientation,from,size,ms);
}

void WorkspaceChrome::swapPane(QDockWidget *outgoing,const std::function<void()> &swap)
{
    // D-252 S3/S4: the outgoing pane's grab fades out (Standard x0.7) and
    // moves 8 px, so the incoming pane, live from the first frame, shows
    // through; with motion Off this is just the swap.
    if(!outgoing || outgoing->isFloating() || !evolve()) { swap(); return; }
    Motion::crossfade(outgoing,swap,Motion::Standard,true,QPoint(0,Motion::slide()));
}

void WorkspaceChrome::setDrawerCollapsed(bool collapsed)
{
    if(collapsed) {
        if(auto active=activeDrawer()) { lastDrawer=active->objectName(); drawerHeight=active->height(); }
        QRect area;
        for(const auto &name:drawerPanes()) if(auto d=dock(name)) if(!d->isFloating() && !d->isHidden()) area|=d->geometry();
        Motion::crossfade(&shell,[&] {
            for(const auto &name:drawerPanes()) if(auto d=dock(name)) if(!d->isFloating() && !d->isHidden()) park(d);
        },Motion::Emphasis,true,QPoint(0,area.height()),area);
        refresh();
        return;
    }
    auto pane=dock(lastDrawer);
    auto opening=pane?pane:dock("console");
    openDrawer(opening);
    growDock(opening,Qt::Vertical,drawerHeight);
}

void WorkspaceChrome::refresh()
{
    // Critique F6: the rail is optional, but a collapsed panel has no title
    // to switch from, so the rail shows while the panel is collapsed and is
    // the way back (as before).
    if(railFrame && evolve() && !shell.isHidden()) {
        const bool want=railVisible || panelCollapsed();
        if(railFrame->isVisible()!=want) railFrame->setVisible(want);
    }
    // Watch the dock tab bars Qt creates, so a tab click updates the rail.
    for(auto bar:shell.findChildren<QTabBar *>(QString(),Qt::FindDirectChildrenOnly)) {
        bool known=false;
        for(const auto &w:watchedTabs) known|=w==bar;
        if(known) continue;
        watchedTabs.append(bar);
        connect(bar,&QTabBar::currentChanged,this,[this] { schedule(); });
    }
    for(auto it=rows.cbegin();it!=rows.cend();++it) {
        auto row=it.value();
        auto d=dock(it.key());
        const bool on=d && onTop(d);
        row->setEnabled(d!=nullptr);
        auto action=qobject_cast<QToolButton *>(row)?static_cast<QToolButton *>(row)->defaultAction():nullptr;
        if(action) action->setEnabled(d!=nullptr);
        if(row->isChecked()!=on) {
            if(action) action->setChecked(on); else row->setChecked(on);
            if(on) { QAccessibleEvent event(row,QAccessible::Selection); QAccessible::updateAccessibility(&event); }
        }
        if(d) row->setProperty("floatingPanel",d->isFloating());
    }
    positionDrawerHeader();
    // D-252 S3/S4: the accent edge and the drawer line travel from the row
    // they last marked to the newly selected one (a click checks its own row
    // before this runs, so the checked state cannot say where they were); at
    // rest the style sheet draws them.
    for(auto it=rows.cbegin();it!=rows.cend();++it) {
        auto row=it.value();
        if(!row->isChecked()) continue;
        const bool rail=row->property("railRow").toBool();
        auto &shown=rail?railShown:drawerShown;
        auto mark=rail?edge:line;
        if(mark && shown && shown!=row && shown->isVisible() && row->isVisible()) {
            mark->tint=Theme::tokens(Theme::current()).accent;
            mark->travel(shown,row);
        }
        shown=row;
    }
    const bool collapsed=panelCollapsed();
    panelAction->setText(collapsed?"Show panel":"Collapse panel");
    panelAction->setToolTip(collapsed?"Show the panel area":"Collapse the panel area to widen the viewport");
    Theme::themed(panelAction,collapsed?"panel-right-open":"panel-right-close");
    if(drawerToggle) {
        const bool c=drawerCollapsed();
        auto a=drawerToggle->defaultAction();
        a->setText(c?"Show drawer":"Collapse drawer");
        drawerToggle->setAccessibleName(a->text());
        a->setToolTip(c?"Show the Console and History drawer":"Collapse the Console and History drawer");
        Theme::themed(a,c?"panel-bottom-open":"panel-bottom-close");
    }
}

void WorkspaceChrome::positionDrawerHeader()
{
    auto pane=evolve()?activeDrawer():nullptr;
    auto title=pane?dynamic_cast<DockTitle *>(pane->titleBarWidget()):nullptr;
    if(title!=drawerTitle) {
        auto focus=QApplication::focusWidget();
        const bool restoreFocus=focus && drawerBar->isAncestorOf(focus);
        if(drawerTitle) drawerTitle->setLeadingWidget(nullptr);
        drawerTitle=title;
        if(title) title->setLeadingWidget(drawerBar);
        else {
            auto host=drawerHost->widgetForAction(drawerHost->actions().first());
            host->layout()->addWidget(drawerBar);
        }
        drawerBar->setVisible(evolve());
        if(restoreFocus && evolve()) focus->setFocus();
    }
    drawerHost->setVisible(evolve() && !title);
    drawerBar->setVisible(evolve());
    if(title) title->layout()->activate();
}

void WorkspaceChrome::setTreeCollapsed(bool collapsed)
{
    auto tree=dock("model");
    auto title=tree?dynamic_cast<DockTitle *>(tree->titleBarWidget()):nullptr;
    if(!title || !treeToggle || treeCollapsed==collapsed || (collapsed && tree->isFloating())) return;
    if(collapsed) treeWidth=tree->width();
    treeCollapsed=collapsed;
    tree->widget()->setVisible(!collapsed);
    title->setCompact(collapsed);
    treeAction->setText(collapsed?"Expand model tree":"Collapse model tree");
    treeAction->setToolTip(treeAction->text());
    treeToggle->setAccessibleName(treeAction->text());
    Theme::themed(treeAction,collapsed?"panel-left-open":"panel-left-close");
    const int width=title->sizeHint().width();
    tree->setMaximumWidth(collapsed?width:QWIDGETSIZE_MAX);
    shell.resizeDocks({tree},{collapsed?width:treeWidth},Qt::Horizontal);
}

void WorkspaceChrome::setRailEnabled(bool on)
{
    railVisible=on;
    if(railAction && railAction->isChecked()!=on) railAction->setChecked(on);
    // D-275 Task 11: applySetting calls back here only on a difference.
    if(!Motion::verificationLocked() && shell.settingsStore->value("workspace/evolve/rail").toBool()!=on)
        shell.settingsStore->setValue("workspace/evolve/rail",on,"page");
    if(railFrame) railFrame->setVisible(evolve() && (on || panelCollapsed()));
    refresh();
}

// Critique F6: the panel's own title opens the list of Evolve panels, so the
// rail's 160 px go to the viewport. Choosing one opens it as its rail row does.
void WorkspaceChrome::addPanelSwitch(QDockWidget *d)
{
    auto title=dynamic_cast<DockTitle *>(d->titleBarWidget());
    const auto p=pane(d->objectName());
    if(!title || !p) return;
    auto holder=new QWidget(title);
    auto row=new QHBoxLayout(holder);
    row->setContentsMargins(0,0,0,0);
    auto button=new QToolButton(holder);
    button->setObjectName("panelSwitch_"+d->objectName());
    button->setText(p->title);
    button->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    button->setPopupMode(QToolButton::InstantPopup);
    button->setAutoRaise(true);
    button->setFocusPolicy(Qt::TabFocus);
    button->setIconSize(QSize(16,16));
    button->setAccessibleName(QString(p->title)+" panel. Choose another Evolve panel");
    button->setToolTip("Choose an Evolve panel");
    button->setProperty("panelSwitch",true);
    Theme::themed(button,p->icon);
    auto menu=new QMenu(button);
    menu->setObjectName("panelSwitchMenu_"+d->objectName());
    auto add=[&](const QStringList &names) {
        for(const auto &name:names) {
            const auto q=pane(name);
            auto a=menu->addAction(q->title);
            Theme::themed(a,q->icon);
            a->setObjectName("panelSwitchChoice_"+name);
            a->setCheckable(true);
            a->setChecked(name==d->objectName());
            connect(a,&QAction::triggered,this,[this,name] { if(auto target=dock(name)) openPanel(target); else refresh(); });
        }
    };
    add(primaryPanels());
    menu->addSeparator();
    add(secondaryPanels());
    button->setMenu(menu);
    row->addWidget(button);
    row->addStretch(1);
    title->setLeadingWidget(holder);
}

void WorkspaceChrome::addToMenu(QMenu *window)
{
    if(!window || stripActions.isEmpty()) return;
    // Critique F6: the rail is optional; the panel titles switch panels.
    if(!railAction) {
        railAction=new QAction("Panel &rail",this);
        railAction->setObjectName("panelRailAction");
        railAction->setCheckable(true);
        railAction->setToolTip("Show the Evolve panel list beside the open panel");
        railAction->setChecked(railVisible);
        connect(railAction,&QAction::toggled,this,[this](bool on) { setRailEnabled(on); });
    }
    window->addAction(railAction);
    auto drawer=window->addMenu("&Drawer");
    drawer->setObjectName("windowDrawerMenu");
    window->addAction(treeAction);
    for(int i=0;i<stripActions.size();++i) {
        if(i==drawerPanes().size()) drawer->addSeparator();
        drawer->addAction(stripActions[i]);
    }
}

QList<QAbstractButton *> WorkspaceChrome::siblings(QAbstractButton *button) const
{
    QList<QAbstractButton *> list;
    if(button->property("railRow").toBool()) {
        for(const auto &name:primaryPanels()+secondaryPanels()) if(auto r=rows.value(name)) list.append(r);
    } else {
        for(const auto &name:drawerPanes()) if(auto r=rows.value(name)) list.append(r);
        list<<drawerToggle;
    }
    return list;
}

// Tab enters a selector; the arrow keys, Home and End move between its
// entries; Enter and Return open the focused one (Space is the button's own).
bool WorkspaceChrome::eventFilter(QObject *object,QEvent *event)
{
    // raise() on a dock that only this class hid opens it again: code that
    // brought a background tab forward (product actions and tests alike)
    // keeps working now that background tabs are closed panes.
    if(event->type()==QEvent::ZOrderChange && !raising && evolve()) {
        auto d=qobject_cast<QDockWidget *>(object);
        if(d && d->isHidden() && isParked(d)) {
            raising=true;
            if(drawerPanes().contains(d->objectName())) openDrawer(d); else openPanel(d);
            raising=false;
        }
        return false;
    }
    // D-252 QoL 5: double-clicking the separator of the panel or drawer
    // restores its default size (360 px wide, 180 px tall), eased.
    if(object==&shell && event->type()==QEvent::MouseButtonDblClick && evolve()) {
        const auto shape=shell.cursor().shape();
        QDockWidget *target=nullptr;
        if(shape==Qt::SplitHCursor) target=activePanel();
        if(shape==Qt::SplitVCursor) target=activeDrawer();
        if(target && !target->isFloating()) {
            const auto orientation=shape==Qt::SplitHCursor?Qt::Horizontal:Qt::Vertical;
            resetDock(target,orientation,orientation==Qt::Horizontal?DefaultPanelWidth:DefaultDrawerHeight);
            return true;
        }
    }
    if(object==railFrame && (event->type()==QEvent::FontChange || event->type()==QEvent::StyleChange)) fitRail();
    if(object==&shell && event->type()==QEvent::Resize)
        setCompactRail(Responsive::shortWindow(&shell,static_cast<QResizeEvent *>(event)->size().height()));
    auto button=qobject_cast<QAbstractButton *>(object);
    if(!button || event->type()!=QEvent::KeyPress) return QObject::eventFilter(object,event);
    auto key=static_cast<QKeyEvent *>(event);
    if(key->modifiers()&~Qt::KeypadModifier) return QObject::eventFilter(object,event);
    const auto list=siblings(button);
    const int at=list.indexOf(button);
    if(at<0) return QObject::eventFilter(object,event);
    const bool vertical=button->property("railRow").toBool();
    const int back=vertical?Qt::Key_Up:Qt::Key_Left, forward=vertical?Qt::Key_Down:Qt::Key_Right;
    int next=-1;
    if(key->key()==back) next=(at+list.size()-1)%list.size();
    else if(key->key()==forward) next=(at+1)%list.size();
    else if(key->key()==Qt::Key_Home) next=0;
    else if(key->key()==Qt::Key_End) next=list.size()-1;
    else if(key->key()==Qt::Key_Return || key->key()==Qt::Key_Enter) { button->click(); return true; }
    if(next<0) return QObject::eventFilter(object,event);
    list[next]->setFocus(Qt::TabFocusReason);
    if(secondary && list[next]->parentWidget()==secondary->widget()) secondary->ensureWidgetVisible(list[next],0,4);
    return true;
}
