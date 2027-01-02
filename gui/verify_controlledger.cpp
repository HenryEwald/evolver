// Workspace redesign (D-244), stage 1: the real-window control ledger.
//
// One run records, in the running Shell, every control a user can reach in
// each workspace and engine state: registry actions, menu items, toolbar
// actions, ribbon buttons, panel buttons and fields, tabs, docks, keyboard
// shortcuts and the viewport's context menus. Each row carries the
// workspace, its container, a stable identity (action ID or object name),
// the visible label, shortcut and scope, whether it is enabled and why not,
// the path a user takes to it and that path's click count from the
// workspace's own arrangement. The same source runs on the pre-redesign
// revision and on the candidate, so the two ledgers compare by identity and
// context (tools/compare-ledger.py in the validation notes).
//
// States: empty (no model), loaded (fe/cube.fe), selected (a picked facet),
// sketch (a Design sketch is open), busy (a long Run), debug (the Debug
// prompt of a breakpoint) and disconnected (the engine process has ended).
// The route sends only the commands that set those states up, through the
// shared dispatcher, in the same order on both revisions. Screenshots of each
// workspace in the loaded state are taken at 1600x960 in the light and dark
// schemes.
#include "actions.h"
#include "help/controllocator.h"
#include "commandhistory.h"
#include "engine.h"
#include "ribbon.h"
#include "shell.h"
#include "verify_workspacecommon.h"
#include "fluid/sketch.h"
#include "viewport.h"
#include <QAbstractButton>
#include <QAbstractSpinBox>
#include <QAction>
#include <QApplication>
#include <QComboBox>
#include <QDir>
#include <QDockWidget>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QLabel>
#include <QLineEdit>
#include <QMainWindow>
#include <QMenu>
#include <QMenuBar>
#include <QPointer>
#include <QScrollArea>
#include <QShortcut>
#include <QSlider>
#include <QStackedWidget>
#include <QTabBar>
#include <QTabWidget>
#include <QTextStream>
#include <QTimer>
#include <QToolBar>
#include <QToolButton>
#include <QWindow>
#include <QtTest/QTest>

namespace {

QString clean(QString text)
{
    text.replace('\t',' ').replace('\n',' ').replace('\r',' ');
    text.remove('&');
    return text.trimmed();
}

QString scopeName(Qt::ShortcutContext c)
{
    switch(c) {
    case Qt::WidgetShortcut: return "widget";
    case Qt::WidgetWithChildrenShortcut: return "widget-subtree";
    case Qt::WindowShortcut: return "window";
    case Qt::ApplicationShortcut: return "application";
    }
    return "window";
}

bool shown(const QWidget *w)
{
    return w && w->isVisible() && !w->visibleRegion().isEmpty();
}

struct Reach { int clicks=-1; QString path; };

class Ledger {
public:
    Ledger(Shell &s,QTextStream &o) : shell(s),out(o) {}
    QString state;
    int workspace=0;
    int rows=0;

    void row(const QString &kind,const QString &container,const QString &id,const QString &label,
             const QString &shortcut,const QString &scope,bool enabled,const QString &reason,
             const Reach &reach)
    {
        out<<state<<'\t'<<WorkspaceEvidence::names().value(workspace)<<'\t'<<kind<<'\t'<<clean(container)<<'\t'
           <<id<<'\t'<<clean(label)<<'\t'<<shortcut<<'\t'<<scope<<'\t'<<(enabled?"enabled":"disabled")<<'\t'
           <<clean(reason)<<'\t'<<clean(reach.path)<<'\t'<<reach.clicks<<'\n';
        ++rows;
    }

    // A menu entry: one click for the menu and one for each level below it.
    static Reach menuReach(QAction *action)
    {
        const auto chain=Help::menuChain(action);
        if(chain.size()<2) return {};
        QStringList names;
        for(auto a : chain) names<<clean(a->text());
        return {int(chain.size()),names.join(" > ")};
    }

    // The clicks to bring a dock's content on screen from this workspace's
    // arrangement: the redesign's panel rail or bottom selector, the Design
    // task tab that raises it, a dock tab (with any scroll-button presses
    // when the tab is clipped), or its Window menu toggle.
    Reach dockReach(QDockWidget *dock)
    {
        const QString title=clean(dock->windowTitle());
        // A docked panel in a tab group is on screen only when its tab is the
        // current one; a shown dock behind another tab still reports visible.
        auto tabOf=[&](int *index) -> QTabBar * {
            for(auto bar : shell.findChildren<QTabBar *>(QString(),Qt::FindDirectChildrenOnly)) {
                if(!shown(bar)) continue;
                for(int i=0;i<bar->count();++i) if(clean(bar->tabText(i))==title) { *index=i; return bar; }
            }
            return nullptr;
        };
        int tabIndex=-1;
        QTabBar *tabBar=dock->isFloating()?nullptr:tabOf(&tabIndex);
        const bool onTop=dock->isVisible() && (!tabBar || tabBar->currentIndex()==tabIndex);
        // Redesign: a labelled rail row or bottom selector for this dock.
        for(auto b : shell.findChildren<QAbstractButton *>()) {
            if(b->property("workspaceDock").toString()!=dock->objectName() || !shown(b)) continue;
            return {onTop?0:1,onTop?QString("shown"):QString("%1 > %2").arg(b->property("selectorGroup").toString(),clean(b->text()))};
        }
        if(onTop) return {0,"shown"};
        if(shell.designMode && shell.ribbon) {
            static const QHash<QString,QString> tasks={{"designProperties","DESIGN"},{"designFluidDock","FLUID"},
                {"designMeshDock","MESH"},{"designStudyDock","STUDY"},{"designResultsDock","RESULTS"},{"designResearchDock","RESEARCH"}};
            if(tasks.contains(dock->objectName())) {
                for(auto bar : shell.ribbon->findChildren<QTabBar *>())
                    for(int i=0;i<bar->count();++i)
                        if(bar->tabText(i).compare(tasks.value(dock->objectName()),Qt::CaseInsensitive)==0 && shown(bar))
                            return {1,"Design task "+bar->tabText(i)};
            }
        }
        if(!dock->isHidden() && tabBar) {
            // Behind a dock tab, with scroll-button presses when it is clipped.
            int scroll=0;
            const QRect r=tabBar->tabRect(tabIndex);
            if(r.right()>tabBar->width()-40 || r.left()<0) {
                int lastVisible=-1;
                for(int j=0;j<tabBar->count();++j) if(tabBar->tabRect(j).right()<=tabBar->width()-40) lastVisible=j;
                scroll=qMax(1,tabIndex-lastVisible);
            }
            return {1+scroll,QString("dock tab %1%2").arg(title,scroll?QString(" (clipped: %1 scroll clicks)").arg(scroll):QString())};
        }
        // Docks with their own opener: the Agent chip beside the menus, and
        // Design's Show datafile action.
        if(dock->objectName()=="agentDock") {
            auto chip=shell.findChild<QToolButton *>("agentChip");
            if(chip && shown(chip)) return {1,"Agent chip"};
        }
        if(dock->objectName()=="designDatafileDock" && shell.designMode) {
            if(shell.ribbon) {
                const auto r=reach(shell.ribbon->button("design.show_datafile"));
                if(r.clicks>=0) return {r.clicks,r.path+" (Show datafile)"};
            }
        }
        // Closed: its Window menu toggle.
        if(const auto r=menuReach(dock->toggleViewAction()); r.clicks>=0) return r;
        return {-1,"no entry point for closed dock "+title};
    }

    // The path and click count to one control.
    Reach reach(QWidget *control)
    {
        if(!control) return {};
        QStringList steps; int clicks=1;
        for(QWidget *w=control;w && w!=&shell;w=w->parentWidget()) {
            QWidget *parent=w->parentWidget();
            if(auto dock=qobject_cast<QDockWidget *>(w)) {
                const auto d=dockReach(dock);
                if(d.clicks<0) return {-1,d.path};
                clicks+=d.clicks;
                steps.prepend(d.clicks?d.path:"panel "+clean(dock->windowTitle()));
                continue;
            }
            if(auto stack=qobject_cast<QStackedWidget *>(parent)) {
                if(stack==shell.centreStack) {
                    if(stack->currentWidget()!=w) return {-1,"another workspace's page"};
                    continue;
                }
                if(stack->currentWidget()!=w) {
                    if(auto tabs=qobject_cast<QTabWidget *>(stack->parentWidget())) {
                        clicks+=1; steps.prepend("tab "+clean(tabs->tabText(tabs->indexOf(w))));
                    } else if(stack->objectName()=="designRibbonPages") {
                        clicks+=1; steps.prepend("task "+w->objectName().section('_',1));
                    } else {
                        clicks+=1; steps.prepend("page "+(stack->objectName().isEmpty()?QString("of a stack"):stack->objectName()));
                    }
                }
                continue;
            }
            if(auto bar=qobject_cast<QToolBar *>(parent)) {
                if(!w->isVisibleTo(bar) && bar->isVisible()) { clicks+=1; steps.prepend(clean(bar->windowTitle())+" overflow"); }
                else steps.prepend(clean(bar->windowTitle())+" toolbar");
                if(bar->isHidden()) return {-1,"toolbar "+bar->objectName()+" hidden in this workspace"};
                continue;
            }
            if(w->isHidden() && w!=control) {
                if(w->objectName().startsWith("ribbonGroup_")) {
                    clicks+=1; steps.prepend("collapsed group "+w->objectName().section('_',2));
                    continue;
                }
                return {-1,"inside hidden "+(w->objectName().isEmpty()?QString::fromLatin1(w->metaObject()->className()):w->objectName())};
            }
        }
        if(control->isHidden()) return {-1,"hidden"};
        if(steps.isEmpty()) steps << "window";
        return {clicks,steps.join(" > ")};
    }

    void walkMenu(QMenu *menu,const QString &path,int depth,QSet<QMenu *> &seen,const QString &container)
    {
        if(!menu || seen.contains(menu)) return;
        seen.insert(menu);
        emit menu->aboutToShow();
        for(auto a : menu->actions()) {
            if(a->isSeparator() || !a->isVisible()) continue;
            const QString here=path+" > "+clean(a->text());
            QString id=a->objectName();
            if(id.isEmpty()) id=a->property("navigationId").toString();
            row("menu",container,id,here,a->shortcut().toString(QKeySequence::PortableText),
                a->shortcut().isEmpty()?QString():scopeName(a->shortcutContext()),a->isEnabled(),
                a->isEnabled()?QString():a->toolTip(),{depth+1,here});
            if(a->menu()) walkMenu(a->menu(),here,depth+1,seen,container);
        }
        emit menu->aboutToHide();
    }

    void capture()
    {
        QCoreApplication::processEvents();
        // Workspace switching.
        for(int target=0;target<3;++target) {
            if(target==workspace) continue;
            const auto g=WorkspaceEvidence::userGesture(shell,target);
            row("workspace","workspace switch","workspace."+WorkspaceEvidence::names().value(target).toLower(),
                "to "+WorkspaceEvidence::names().value(target),QString(),QString(),g.clicks>=0,
                g.clicks>=0?QString():g.control,{g.clicks,g.control});
        }
        // Registry actions and their menu or ribbon entrances.
        const auto values=shell.publishedValues();
        const bool have=shell.haveEngineState();
        for(const auto &spec : Actions::all()) {
            const auto status=Actions::availability(spec,values,have);
            auto item=shell.findChild<QAction *>("action_"+spec.id);
            QString where; Reach r;
            if(item) {
                if(const auto m=menuReach(item); m.clicks>=0) { where=m.path; r=m; }
                if(where.isEmpty()) where="menu item without a visible menu";
            }
            if(shell.designMode && shell.ribbon) {
                if(auto b=shell.ribbon->button(spec.id)) {
                    const auto rb=reach(b);
                    if(rb.clicks>=0 && (r.clicks<0 || rb.clicks<r.clicks)) r=rb;
                    where+=(where.isEmpty()?"":" | ")+QString("ribbon ")+rb.path;
                }
            }
            if(where.isEmpty()) where="action search only";
            row("registry",spec.menu.isEmpty()?spec.ribbonTab:spec.menu,spec.id,spec.title,QString(),QString(),
                status.usable(),status.usable()?QString():status.explanation,{r.clicks,where});
        }
        // Menus from the menu bar.
        QSet<QMenu *> seen;
        for(auto a : shell.menuBar()->actions())
            if(a->menu() && a->isVisible()) walkMenu(a->menu(),clean(a->text()),0,seen,"menu bar");
        // Toolbars and their actions.
        for(auto bar : shell.findChildren<QToolBar *>()) {
            for(auto a : bar->actions()) {
                if(a->isSeparator()) continue;
                QWidget *w=bar->widgetForAction(a);
                QString id=a->objectName();
                QString label=a->text();
                if(id.isEmpty() && w) id=w->objectName();
                if(label.isEmpty() && w) {
                    if(auto ab=qobject_cast<QAbstractButton *>(w)) label=ab->text();
                    else label=QString::fromLatin1(w->metaObject()->className());
                }
                Reach r;
                if(!bar->isVisible()) r={-1,"toolbar "+bar->objectName()+" hidden in this workspace"};
                else if(w && !w->isVisibleTo(bar)) r={2,clean(bar->windowTitle())+" overflow > "+clean(label)};
                else r={1,clean(bar->windowTitle())+" toolbar > "+clean(label)};
                row("toolbar",bar->objectName(),id,label,a->shortcut().toString(QKeySequence::PortableText),
                    a->shortcut().isEmpty()?QString():scopeName(a->shortcutContext()),a->isEnabled(),
                    a->isEnabled()?QString():a->toolTip(),r);
            }
        }
        // Buttons and form fields in the window (panels, ribbons, overlays,
        // floating docks). Toolbar members are listed above.
        auto container=[&](QWidget *w) {
            for(auto p=w->parentWidget();p;p=p->parentWidget()) {
                if(auto d=qobject_cast<QDockWidget *>(p)) return "dock:"+d->objectName();
                if(qobject_cast<QToolBar *>(p)) return "toolbar:"+p->objectName();
                if(p==shell.centreStack) break;
                if(!p->objectName().isEmpty() && (p->objectName().startsWith("ribbonPage_") || p->objectName()=="designRibbon" ||
                   p->objectName()=="editorRibbon" || p->objectName().startsWith("ide") || p->objectName().startsWith("design") ||
                   p->objectName().startsWith("workspace") || p->objectName().startsWith("evolve") || p->objectName().startsWith("drawer")))
                    return "widget:"+p->objectName();
            }
            return QString("window");
        };
        auto inMenu=[](QWidget *w) { for(auto p=w;p;p=p->parentWidget()) if(qobject_cast<QMenu *>(p)) return true; return false; };
        QList<QWidget *> controls;
        for(auto w : shell.findChildren<QWidget *>()) {
            if(inMenu(w)) continue;
            if(qobject_cast<QAbstractButton *>(w) || qobject_cast<QLineEdit *>(w) || qobject_cast<QAbstractSpinBox *>(w) ||
               qobject_cast<QComboBox *>(w) || qobject_cast<QSlider *>(w)) {
                if(qobject_cast<QLineEdit *>(w) && qobject_cast<QAbstractSpinBox *>(w->parentWidget())) continue;
                if(qobject_cast<QLineEdit *>(w) && qobject_cast<QComboBox *>(w->parentWidget())) continue;
                if(w->objectName().startsWith("qt_")) continue;
                controls << w;
            }
        }
        for(auto w : controls) {
            QString id=w->objectName(), label;
            bool checkedState=false;
            if(auto b=qobject_cast<QAbstractButton *>(w)) {
                label=b->text();
                if(auto tb=qobject_cast<QToolButton *>(w); tb && tb->defaultAction()) {
                    if(id.isEmpty()) id=tb->defaultAction()->objectName();
                    if(label.isEmpty()) label=tb->defaultAction()->text();
                }
                if(label.isEmpty()) label=b->accessibleName();
                if(label.isEmpty()) label=b->toolTip();
                checkedState=b->isCheckable() && b->isChecked();
            } else label=w->accessibleName().isEmpty()?w->toolTip():w->accessibleName();
            if(id.isEmpty() && label.isEmpty()) continue;
            if(id.isEmpty()) id="~"+clean(label).left(60);
            QString kind=QString::fromLatin1(w->metaObject()->className());
            if(checkedState) kind+="[on]";
            const auto r=reach(w);
            QString shortcut,scope;
            if(auto b=qobject_cast<QAbstractButton *>(w); b && !b->shortcut().isEmpty())
                shortcut=b->shortcut().toString(QKeySequence::PortableText),scope="window";
            row("control:"+kind,container(w),id,label,shortcut,scope,w->isEnabled(),
                w->isEnabled()?QString():w->toolTip(),r);
        }
        // Tabs: dock tab bars, the Design task row, Editor bottom tabs.
        for(auto bar : shell.findChildren<QTabBar *>()) {
            if(inMenu(bar)) continue;
            const auto br=reach(bar);
            const QString owner=bar->objectName().isEmpty()?(bar->parentWidget()==&shell?QString("dock tabs"):
                QString::fromLatin1(bar->parentWidget()->metaObject()->className())+":"+bar->parentWidget()->objectName()):bar->objectName();
            for(int i=0;i<bar->count();++i) {
                Reach r=br;
                if(r.clicks>=0) {
                    const QRect t=bar->tabRect(i);
                    if(t.right()>bar->width() || t.left()<0) { r.clicks+=1; r.path+=" (clipped tab)"; }
                    r.path+=" > "+clean(bar->tabText(i));
                }
                row("tab",owner,owner+"#"+clean(bar->tabText(i)),bar->tabText(i),QString(),QString(),
                    bar->isTabEnabled(i),QString(),r);
            }
        }
        // Docks.
        for(auto dock : shell.findChildren<QDockWidget *>()) {
            const auto r=dockReach(dock);
            QStringList tabs;
            for(auto other : shell.tabifiedDockWidgets(dock)) tabs << other->objectName();
            const bool onScreen=r.clicks==0;
            row("dock",QString("area %1%2%3").arg(int(shell.dockWidgetArea(dock))).arg(dock->isFloating()?" floating":"")
                .arg(tabs.isEmpty()?QString():" with "+tabs.join(',')),dock->objectName(),dock->toolTip().isEmpty()?dock->windowTitle():dock->toolTip(),
                dock->toggleViewAction()->shortcut().toString(QKeySequence::PortableText),QString(),
                onScreen,onScreen?QString():(dock->isHidden()?"closed":"behind a tab"),r);
        }
        // Keyboard shortcuts: every QAction and QShortcut with a sequence.
        for(auto a : shell.findChildren<QAction *>()) {
            for(const auto &seq : a->shortcuts()) {
                const QString key=seq.toString(QKeySequence::PortableText);
                if(key.isEmpty()) continue;
                QString owner=a->objectName();
                if(owner.isEmpty() && a->parent()) owner=a->parent()->objectName()+"/"+clean(a->text());
                row("shortcut",scopeName(a->shortcutContext()),owner,a->text(),key,scopeName(a->shortcutContext()),
                    a->isEnabled(),a->isEnabled()?QString():a->toolTip(),{0,"keyboard "+key});
            }
        }
        for(auto sc : shell.findChildren<QShortcut *>()) {
            const QString key=sc->key().toString(QKeySequence::PortableText);
            if(key.isEmpty()) continue;
            QString owner=sc->objectName();
            if(owner.isEmpty() && sc->parent()) owner=sc->parent()->objectName()+"/shortcut";
            row("shortcut",scopeName(sc->context()),owner,sc->whatsThis(),key,scopeName(sc->context()),
                sc->isEnabled(),QString(),{0,"keyboard "+key});
        }
    }

    // A modal context menu: read its entries while it is open, then close it.
    void contextMenu(const QString &name,std::function<void()> open)
    {
        QStringList entries;
        QTimer::singleShot(400,&shell,[&] {
            if(auto m=shell.contextMenu.data()) {
                for(auto a : m->actions()) {
                    if(a->isSeparator()) continue;
                    QString id=a->objectName();
                    if(id.isEmpty()) id=a->property("contextId").toString();
                    if(id.isEmpty()) id=a->property("navigationId").toString();
                    row("context",name,id,name+" > "+clean(a->text()),a->shortcut().toString(QKeySequence::PortableText),
                        QString(),a->isEnabled(),a->isEnabled()?QString():a->toolTip(),{2,"right-click > "+clean(a->text())});
                }
                m->close();
            }
        });
        open();
        QTest::qWait(100);
    }

private:
    Shell &shell;
    QTextStream &out;
};

}

int verifyControlLedger(Shell &shell,Engine &engine,const QString &directory)
{
    QDir().mkpath(directory); const QDir out(QFileInfo(directory).absoluteFilePath());
    QFile checks(out.filePath("checks.txt"));
    if(!checks.open(QIODevice::WriteOnly|QIODevice::Text)) return 2;
    QTextStream log(&checks); bool passed=true; int count=0;
    auto check=[&](bool ok,const QString &name) {
        ++count; log<<(ok?"PASS ":"FAIL ")<<name<<'\n'; log.flush(); passed &= ok;
    };
    auto wait=[&](auto condition,int limit=30000) {
        QElapsedTimer t; t.start();
        while(!condition() && t.elapsed()<limit) QTest::qWait(20);
        return condition();
    };
    auto settled=[&] { return engine.ready && !engine.busy() && engine.inputContext().isEmpty(); };
    QFile ledgerFile(out.filePath("ledger.tsv"));
    if(!ledgerFile.open(QIODevice::WriteOnly|QIODevice::Text)) return 2;
    QTextStream ledgerOut(&ledgerFile);
    ledgerOut<<"state\tworkspace\tkind\tcontainer\tid\tlabel\tshortcut\tscope\tenabled\treason\tpath\tclicks\n";
    Ledger ledger(shell,ledgerOut);
    QFile boundaryFile(out.filePath("boundaries.txt"));
    boundaryFile.open(QIODevice::WriteOnly|QIODevice::Text);
    QTextStream boundaries(&boundaryFile);
    auto boundary=[&](const QString &what) {
        boundaries<<what<<": workspace="<<WorkspaceEvidence::names().value(WorkspaceEvidence::current(shell))
                  <<" model="<<QFileInfo(shell.loadedModelPath).fileName()<<" generation="<<engine.stateGeneration
                  <<" revision="<<engine.stateRevision<<" history="<<shell.historyRecords.size()
                  <<" busy="<<(engine.busy()?"yes":"no")<<" prompt="<<engine.inputContext()<<'\n';
        boundaries.flush();
    };

    check(wait([&] { return engine.ready || engine.inputContext()=="file_name"; }),"real engine ready");
    shell.resize(1600,960);
    QTest::qWait(300);
    check(shell.isVisible() && shell.windowHandle() && shell.windowHandle()->isExposed(),"real Qt window exposed");
    auto theme=[&](int scheme) {
        if(auto a=shell.findChild<QAction *>("themeScheme"+QString::number(scheme))) a->trigger();
        QTest::qWait(200);
    };
    theme(2);
    log<<"MEASURED window "<<shell.width()<<"x"<<shell.height()<<" dpr "<<shell.devicePixelRatioF()
       <<" platform "<<QGuiApplication::platformName()<<'\n';

    auto captureAll=[&](const QString &state,QList<int> workspaces={0,1,2}) {
        ledger.state=state;
        for(int ws : workspaces) {
            const bool in=WorkspaceEvidence::quietSwitch(shell,ws);
            check(in,state+": entered "+WorkspaceEvidence::names().value(ws));
            ledger.workspace=ws;
            const int before=ledger.rows;
            ledger.capture();
            log<<"MEASURED "<<state<<" "<<WorkspaceEvidence::names().value(ws)<<" rows "<<(ledger.rows-before)<<'\n';
            boundary(state+" "+WorkspaceEvidence::names().value(ws));
        }
        ledgerOut.flush();
    };
    auto shot=[&](const QString &name) {
        QTest::qWait(250); QCoreApplication::processEvents();
        shell.grab().save(out.filePath(name+".png"));
    };

    // 1. Empty: an engine with no model.
    check(wait([&] { return engine.inputContext()=="file_name" || (settled() && !engine.stateValues.value("model_present").toBool()); }),
          "engine at a prompt with no model");
    captureAll("empty");
    WorkspaceEvidence::quietSwitch(shell,0);
    shot("empty-evolve");

    // 2. Loaded: fe/cube.fe through File > Open's route.
    const QString cube=QDir::current().absoluteFilePath("fe/cube.fe");
    const quint64 before=engine.geometrySnapshot;
    check(shell.openModel(cube,"Open"),"cube.fe sent through the Open route");
    check(wait([&] { return settled() && engine.stateValues.value("model_present").toBool() && engine.geometrySnapshot>before; }),
          "cube.fe loaded and drawn");
    QTest::qWait(500);
    boundary("after load");
    captureAll("loaded");
    for(int ws : {0,1,2}) {
        WorkspaceEvidence::quietSwitch(shell,ws);
        shot("loaded-"+WorkspaceEvidence::names().value(ws).toLower()+"-light");
    }
    theme(1);
    for(int ws : {0,1,2}) {
        WorkspaceEvidence::quietSwitch(shell,ws);
        shot("loaded-"+WorkspaceEvidence::names().value(ws).toLower()+"-dark");
    }
    theme(2);
    WorkspaceEvidence::quietSwitch(shell,0);
    // Context menus of the viewport: on empty space, then on a facet.
    ledger.state="loaded"; ledger.workspace=0;
    const QPoint corner(8,shell.viewport->height()-8);
    ledger.contextMenu("viewport empty",[&] { shell.showViewportContextMenu(corner,shell.viewport->mapToGlobal(corner)); });

    // 3. Selected: the facet under the viewport's centre.
    const QPoint centre=shell.viewport->rect().center();
    const auto pick=shell.viewport->pickAt(centre);
    check(pick.hit,"a facet under the viewport centre");
    if(pick.hit) shell.selectFromPick(pick);
    check(wait([&] { return shell.selection.isSet() && settled(); },10000),"the engine confirmed the picked element");
    QTest::qWait(300);
    ledger.state="selected"; ledger.workspace=0;
    ledger.contextMenu("viewport element",[&] { shell.showViewportContextMenu(centre,shell.viewport->mapToGlobal(centre)); });
    captureAll("selected");
    WorkspaceEvidence::quietSwitch(shell,0);
    shell.clearSelection("control ledger");

    // 4. Sketch: an untitled design with an open XY sketch.
    shell.startUntitledDesign();
    check(WorkspaceEvidence::settle(shell,2),"an untitled design in Design");
    check(shell.newSketch(Fluid::SketchPlane::XY,"0"),"a new XY sketch");
    QTest::qWait(300);
    captureAll("sketch",{2});
    shot("sketch-design");
    shell.finishSketch();
    QTest::qWait(200);
    WorkspaceEvidence::quietSwitch(shell,0);

    // 5. Busy: a long Run, captured while the engine works, then stopped.
    check(wait(settled),"engine idle before the long run");
    check(shell.dispatch("g 1000000","Run"),"a long run sent through the dispatcher");
    check(wait([&] { return engine.busy(); },5000),"the engine is busy");
    captureAll("busy");
    WorkspaceEvidence::quietSwitch(shell,0);
    shell.requestStop();
    check(wait(settled,60000),"Stop returned the engine to a prompt");

    // 6. Debug: a breakpoint in a procedure read from a script.
    const QString script=out.filePath("ledger-debug.cmd");
    {
        QFile f(script);
        if(f.open(QIODevice::WriteOnly|QIODevice::Text))
            f.write("ledgerproc := {\n  printf \"first\\n\";\n  printf \"second\\n\";\n}\n");
    }
    check(shell.dispatch("read "+Actions::quoteString(script),"Ledger script") && wait(settled),"the debug fixture was read");
    check(shell.dispatch("breakpoint ledgerproc 3","Ledger breakpoint") && wait(settled),"a breakpoint was set");
    check(shell.dispatch("ledgerproc","Ledger call"),"the procedure was called");
    const bool atDebug=wait([&] { return !engine.inputContext().isEmpty() && engine.promptFor().startsWith("Debug"); },15000);
    check(atDebug,"the engine waits at the Debug prompt: "+engine.promptFor().trimmed());
    if(atDebug) {
        captureAll("debug",{1,0});
        WorkspaceEvidence::quietSwitch(shell,1);
        shot("debug-editor");
        WorkspaceEvidence::quietSwitch(shell,0);
        engine.submit("q");
        check(wait(settled,15000),"Continue returned the engine to its main prompt");
    }

    // 7. Disconnected: the engine process has ended.
    engine.terminateOwnedProcess("control ledger: disconnected state");
    check(wait([&] { return engine.failed || engine.finished; },10000),"the engine process ended");
    QTest::qWait(500);
    captureAll("disconnected");
    WorkspaceEvidence::quietSwitch(shell,0);
    shot("disconnected-evolve");

    ledgerOut.flush(); ledgerFile.close();
    log<<"MEASURED ledger rows "<<ledger.rows<<'\n';
    check(ledger.rows>1000,"the ledger lists the window's controls ("+QString::number(ledger.rows)+" rows)");
    log<<"summary "<<(passed?"passed":"failed")<<" "<<count<<" checks\n";
    log.flush();
    return passed?0:1;
}
