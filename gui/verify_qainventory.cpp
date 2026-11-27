// GUI quality campaign (planning/gui-qa/GOAL.md, phase 1): a runtime
// inventory of the production window. It lists the action registry, every
// menu item, toolbar and ribbon control, dock, workspace, theme and keyboard
// shortcut exactly as the running Shell builds them, so the campaign's
// scenario matrix is generated from the code instead of read by hand. It
// sends nothing to the engine and only switches workspaces through the
// production selector.
//
// Checks: every workspace can be entered and left, each workspace shows at
// least one control, and no two live shortcuts share a key sequence inside
// one workspace (Qt would report "Ambiguous shortcut overload" and run
// neither).
#include "verify_workspacecommon.h"
#include "actions.h"
#include "engine.h"
#include "ribbon.h"
#include "shell.h"
#include <QAbstractButton>
#include <QAction>
#include <QComboBox>
#include <QDir>
#include <QDockWidget>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QLabel>
#include <QMenu>
#include <QMenuBar>
#include <QShortcut>
#include <QTabBar>
#include <QTextStream>
#include <QToolBar>
#include <QToolButton>
#include <QWindow>
#include <QtTest/QTest>

namespace {

QString clean(QString text)
{
    text.replace('\t',' ').replace('\n',' ').replace('\r',' ');
    return text;
}

QString widgetPath(const QObject *object)
{
    QStringList parts;
    for(auto o=object;o;o=o->parent()) {
        QString name=o->objectName();
        if(name.isEmpty()) name=QString::fromLatin1(o->metaObject()->className());
        parts.prepend(name);
        if(o->inherits("QMainWindow")) break;
    }
    return parts.join('/');
}

// True when a widget is shown on screen in the current workspace: it and every
// ancestor are visible. A hidden dock or an inactive page is not live.
bool shown(const QWidget *w)
{
    return w && w->isVisible() && w->window() && w->window()->isVisible();
}

// Whether a QAction's shortcut can fire now, following Qt's WindowShortcut
// rule closely enough to find conflicts: the action is enabled and attached to
// a shown widget, or to a menu reachable from the menu bar.
bool actionLive(QAction *a,QMenuBar *bar)
{
    if(!a->isEnabled() || a->shortcut().isEmpty()) return false;
    if(a->shortcutContext()==Qt::ApplicationShortcut) return true;
    for(auto object : a->associatedObjects()) {
        auto w=qobject_cast<QWidget *>(object);
        if(!w) continue;
        if(auto menu=qobject_cast<QMenu *>(w)) {
            // A menu action is live when its menu hangs (transitively) off the
            // shown menu bar.
            QList<QMenu *> stack{menu}; QSet<QMenu *> seen;
            while(!stack.isEmpty()) {
                auto m=stack.takeLast(); if(seen.contains(m)) continue; seen.insert(m);
                for(auto owner : m->menuAction()->associatedObjects()) {
                    if(owner==bar && shown(bar)) return true;
                    if(auto parentMenu=qobject_cast<QMenu *>(owner)) stack << parentMenu;
                    else if(auto ow=qobject_cast<QWidget *>(owner); ow && shown(ow)) return true;
                }
            }
            continue;
        }
        if(shown(w)) {
            if(a->shortcutContext()==Qt::WidgetShortcut) return w->hasFocus();
            return true;
        }
    }
    return false;
}

void walkMenu(QTextStream &out,QMenu *menu,const QString &path,QSet<QMenu *> &seen)
{
    if(!menu || seen.contains(menu)) return;
    seen.insert(menu);
    // Populate menus built on aboutToShow, as a user opening them would.
    emit menu->aboutToShow();
    for(auto a : menu->actions()) {
        // Hidden items are not reachable by a user, so they are not listed.
        if(a->isSeparator() || !a->isVisible()) continue;
        const QString here=path+" > "+clean(a->text()).remove('&');
        out<<here<<'\t'<<a->objectName()<<'\t'<<a->shortcut().toString(QKeySequence::PortableText)
           <<'\t'<<(a->isEnabled()?"enabled":"disabled")<<'\t'<<(a->isCheckable()?"checkable":"")
           <<'\t'<<clean(a->toolTip())<<'\n';
        if(a->menu()) walkMenu(out,a->menu(),here,seen);
    }
    emit menu->aboutToHide();
}

}

int verifyQaInventory(Shell &shell,Engine &active,const QString &,const QString &directory)
{
    QDir().mkpath(directory); const QDir out(QFileInfo(directory).absoluteFilePath());
    QFile checks(out.filePath("checks.txt"));
    if(!checks.open(QIODevice::WriteOnly|QIODevice::Text)) return 2;
    QTextStream log(&checks); bool passed=true; int count=0;
    auto check=[&](bool ok,const QString &name) {
        ++count; log<<(ok?"PASS ":"FAIL ")<<name<<'\n'; log.flush(); passed &= ok;
    };
    auto table=[&](const QString &name,const QString &header) {
        auto f=new QFile(out.filePath(name),&shell);
        f->open(QIODevice::WriteOnly|QIODevice::Text);
        auto s=new QTextStream(f); *s<<header<<'\n';
        return std::make_pair(f,s);
    };
    QElapsedTimer t; t.start();
    while(!(active.ready && !active.busy()) && t.elapsed()<30000) QTest::qWait(20);
    check(active.ready,"real engine ready");
    check(shell.isVisible() && shell.windowHandle() && shell.windowHandle()->isExposed(),
          "real Qt window exposed");
    QTest::qWait(500);

    // 1. The action registry.
    {
        auto [f,s]=table("actions.tsv","id\tcoverage_row\ttitle\tmenu\tribbon_tab\tribbon_group\tcapability\tneeds_model\tletter\tparameters\tcommand");
        for(const auto &a : Actions::all())
            *s<<a.id<<'\t'<<a.coverageRow<<'\t'<<clean(a.title)<<'\t'<<a.menu<<'\t'<<a.ribbonTab<<'\t'
              <<a.ribbonGroup<<'\t'<<a.capability<<'\t'<<(a.needsModel?"yes":"no")<<'\t'<<a.letter
              <<'\t'<<a.parameters.size()<<'\t'<<clean(a.commandTemplate)<<'\n';
        s->flush(); delete s; f->close();
        log<<"registry actions "<<Actions::all().size()<<'\n';
    }

    // 2. Workspaces, per workspace: docks, toolbars, menus, buttons, shortcuts.
    auto mode=WorkspaceEvidence::selector(shell);
    check(mode!=nullptr,"workspace selector exists");
    QStringList workspaces;
    if(mode) for(int i=0;i<mode->count();++i) workspaces << mode->itemText(i);
    log<<"workspaces "<<workspaces.join(" | ")<<'\n';

    auto [mf,ms]=table("menus.tsv","workspace\tpath\tobject\tshortcut\tstate\tcheckable\ttooltip");
    auto [df,ds]=table("docks.tsv","workspace\tobject\ttitle\tarea\tshown\tfloating\ttabbed_with");
    auto [bf,bs]=table("controls.tsv","workspace\tkind\tpath\ttext\tobject\tenabled\ttooltip");
    auto [kf,ks]=table("shortcuts.tsv","workspace\tsequence\tkind\towner\ttext\tcontext\tlive");
    QStringList conflicts;
    for(int w=0;w<qMax(1,workspaces.size());++w) {
        const QString ws=workspaces.value(w,"default");
        if(mode) { mode->setCurrentIndex(w); QTest::qWait(600); }
        check(!mode || mode->currentIndex()==w,"workspace "+ws+" entered through the selector");
        QSet<QMenu *> seen;
        QString menuText;
        {
            QTextStream m(&menuText);
            for(auto a : shell.menuBar()->actions())
                if(a->menu() && a->isVisible()) walkMenu(m,a->menu(),clean(a->text()).remove('&'),seen);
        }
        QMap<QString,int> paths;
        for(const auto &line : menuText.split('\n',Qt::SkipEmptyParts)) {
            *ms<<ws<<'\t'<<line<<'\n';
            ++paths[line.section('\t',0,0)];
        }
        QStringList twice;
        for(auto it=paths.begin();it!=paths.end();++it) if(it.value()>1) twice << it.key();
        for(const auto &d : twice) log<<"duplicate menu item "<<ws<<": "<<d<<'\n';
        check(twice.isEmpty(),"workspace "+ws+" menus list no item twice ("+QString::number(twice.size())+" duplicates)");
        // An Alt mnemonic shared by two menu-bar menus (or a menu and a label
        // buddy) is ambiguous: Alt+key
        // then only highlights a title and opens no menu (pairwise keyboard
        // cases found Alt+E for Evolve and Mesh).
        QMap<QChar,QStringList> letters;
        for(auto a : shell.menuBar()->actions()) {
            if(!a->menu() || !a->isVisible()) continue;
            const QString t=a->text(); const int at=t.indexOf('&');
            if(at>=0 && at+1<t.size()) letters[t.at(at+1).toLower()] << clean(t).remove('&');
        }
        // A label buddy mnemonic in the main window takes the same Alt+key.
        for(auto label : shell.findChildren<QLabel *>()) {
            if(!label->buddy() || !label->isVisible() || label->window()!=&shell) continue;
            const QString t=label->text(); const int at=t.indexOf('&');
            if(at>=0 && at+1<t.size() && t.at(at+1)!='&') letters[t.at(at+1).toLower()] << "label \""+clean(t).remove('&')+"\"";
        }
        QStringList shared;
        for(auto it=letters.begin();it!=letters.end();++it) if(it.value().size()>1) shared << QString("Alt+%1: %2").arg(it.key().toUpper(),it.value().join(", "));
        for(const auto &s : shared) log<<"shared menu mnemonic "<<ws<<": "<<s<<'\n';
        check(shared.isEmpty(),"workspace "+ws+" menu-bar mnemonics are unique ("+shared.join("; ")+")");
        // QA-019: at the smallest supported width (1024 px) every menu is on
        // the menu bar, not in the overflow extension behind the corner widgets.
        {
            const QSize was=shell.size();
            shell.resize(1024,was.height());
            for(int i=0;i<20 && shell.width()!=1024;++i) QTest::qWait(10);
            QTest::qWait(50); QCoreApplication::processEvents();
            QWidget *corner=shell.menuBar()->cornerWidget(Qt::TopRightCorner);
            const int limit=corner && corner->isVisible()?corner->geometry().left():shell.menuBar()->width();
            QStringList hidden;
            for(auto a : shell.menuBar()->actions()) {
                if(!a->menu() || !a->isVisible()) continue;
                const QRect r=shell.menuBar()->actionGeometry(a);
                if(r.isEmpty() || r.right()>=limit) hidden << clean(a->text()).remove('&');
            }
            log<<"MEASURED "<<ws<<" menu bar at width "<<shell.width()<<": corner starts at "<<limit<<"\n";
            check(hidden.isEmpty(),"workspace "+ws+" every menu is shown on the menu bar at 1024 px ("+hidden.join(", ")+")");
            shell.resize(was);
            for(int i=0;i<20 && shell.size()!=was;++i) QTest::qWait(10);
            QCoreApplication::processEvents();
        }
        for(auto dock : shell.findChildren<QDockWidget *>()) {
            QStringList tabs;
            for(auto other : shell.tabifiedDockWidgets(dock)) tabs << other->objectName();
            *ds<<ws<<'\t'<<dock->objectName()<<'\t'<<clean(dock->windowTitle())<<'\t'
               <<int(shell.dockWidgetArea(dock))<<'\t'<<(dock->isVisible()?"shown":"hidden")<<'\t'
               <<(dock->isFloating()?"floating":"")<<'\t'<<tabs.join(',')<<'\n';
        }
        int liveControls=0;
        for(auto button : shell.findChildren<QAbstractButton *>()) {
            if(!shown(button)) continue;
            ++liveControls;
            *bs<<ws<<'\t'<<button->metaObject()->className()<<'\t'<<widgetPath(button->parentWidget())<<'\t'
               <<clean(button->text())<<'\t'<<button->objectName()<<'\t'<<(button->isEnabled()?"yes":"no")<<'\t'
               <<clean(button->toolTip())<<'\n';
        }
        for(auto bar : shell.findChildren<QTabBar *>()) {
            if(!shown(bar)) continue;
            for(int i=0;i<bar->count();++i)
                *bs<<ws<<"\tTab\t"<<widgetPath(bar)<<'\t'<<clean(bar->tabText(i))<<"\t\t"
                   <<(bar->isTabEnabled(i)?"yes":"no")<<'\t'<<clean(bar->tabToolTip(i))<<'\n';
        }
        check(liveControls>0,"workspace "+ws+" shows controls ("+QString::number(liveControls)+")");
        // Shortcuts.
        QMap<QString,QStringList> live;
        for(auto a : shell.findChildren<QAction *>()) {
            for(const auto &seq : a->shortcuts()) {
                const QString key=seq.toString(QKeySequence::PortableText);
                if(key.isEmpty()) continue;
                const bool on=actionLive(a,shell.menuBar());
                const QString owner=a->objectName().isEmpty()?widgetPath(a->parent()):a->objectName();
                *ks<<ws<<'\t'<<key<<"\tQAction\t"<<owner<<'\t'<<clean(a->text()).remove('&')<<'\t'
                   <<int(a->shortcutContext())<<'\t'<<(on?"live":"")<<'\n';
                if(on) live[key] << "QAction "+owner+" \""+clean(a->text()).remove('&')+"\"";
            }
        }
        for(auto sc : shell.findChildren<QShortcut *>()) {
            const QString key=sc->key().toString(QKeySequence::PortableText);
            if(key.isEmpty()) continue;
            auto pw=qobject_cast<QWidget *>(sc->parent());
            bool on=sc->isEnabled() && pw && shown(pw);
            if(on && sc->context()==Qt::WidgetShortcut) on=pw->hasFocus();
            // WidgetWithChildrenShortcut conflicts only with shortcuts in the
            // same subtree; it is recorded but kept out of the window-level map.
            const bool windowLevel=sc->context()==Qt::WindowShortcut || sc->context()==Qt::ApplicationShortcut;
            *ks<<ws<<'\t'<<key<<"\tQShortcut\t"<<widgetPath(sc->parent())<<"\t\t"<<int(sc->context())<<'\t'
               <<(on?(windowLevel?"live":"live-subtree"):"")<<'\n';
            if(on && windowLevel) live[key] << "QShortcut "+widgetPath(sc->parent());
        }
        for(auto it=live.begin();it!=live.end();++it)
            if(it.value().size()>1) conflicts << ws+" "+it.key()+": "+it.value().join(" ; ");
    }
    for(auto [f,s] : {std::make_pair(mf,ms),std::make_pair(df,ds),std::make_pair(bf,bs),std::make_pair(kf,ks)}) {
        s->flush(); delete s; f->close();
    }
    for(const auto &c : conflicts) log<<"conflict "<<c<<'\n';
    check(conflicts.isEmpty(),"no two live window shortcuts share a key sequence in one workspace ("
          +QString::number(conflicts.size())+" conflicts)");
    if(mode) { mode->setCurrentIndex(0); QTest::qWait(300); }
    check(!mode || mode->currentIndex()==0,"returned to the first workspace");

    // 3. Themes and presentations offered by the Preferences menu.
    QStringList themes;
    for(auto a : shell.findChildren<QAction *>())
        if(a->objectName().startsWith("themeScheme")) themes << a->text();
    log<<"themes "<<themes.join(" | ")<<'\n';
    check(!themes.isEmpty(),"theme choices exist");
    log<<"elapsed "<<t.elapsed()<<" ms\n";
    log<<"summary "<<(passed?"passed":"failed")<<" "<<count<<" checks\n";
    return passed?0:1;
}
