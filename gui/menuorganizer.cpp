// Files the menu bar's entries as the table in menulayout.cpp says.
#include "menulayout.h"
#include "theme.h"
#include <QAction>
#include <QHash>
#include <QMenu>
#include <QMenuBar>
#include <QSet>

namespace {
QString plain(QString text) { return text.remove('&').section('\t',0,0).trimmed(); }

QString keyOf(const QAction *action)
{
    if(auto menu=action->menu()) return '>'+(menu->objectName().isEmpty()?plain(menu->title()):menu->objectName());
    return action->objectName().isEmpty() ? '='+plain(action->text()) : action->objectName();
}

struct Found
{
    QHash<QString,QAction *> byKey;
    QList<QPair<QAction *,QMenu *>> entries;   // in menu order, with the menu each was in
    QSet<QAction *> elsewhere;                 // entries of menus that fill themselves
};

// A menu that the table only places (Open recent, Tutorials) fills itself.
void collect(QMenu *menu,const QSet<QString> &selfFilled,Found &found)
{
    for(auto action:menu->actions()) {
        if(action->isSeparator()) continue;
        const QString key=keyOf(action);
        if(!found.byKey.contains(key)) found.byKey.insert(key,action);
        if(action->menu() && !selfFilled.contains(key)) { collect(action->menu(),selfFilled,found); continue; }
        found.entries<<qMakePair(action,menu);
        if(action->menu()) for(auto inner:action->menu()->actions()) found.elsewhere<<inner;
    }
}
}

void MenuLayout::organize(QMenuBar *bar)
{
    QHash<QString,QMenu *> byPath;   // the top-level menus, then the submenus
    QSet<QString> own,selfFilled;
    QSet<QString> tops{"Evolve","Design"};   // their entries are in Model now
    for(const auto &menu:menus()) {
        if(menu.object.isEmpty()) tops<<menu.path;
        else own<<'>'+menu.object;
    }
    for(const auto &menu:menus())
        for(const auto &item:menu.items)
            if(item.names.first().startsWith('>') && !own.contains(item.names.first())) selfFilled<<item.names.first();

    Found found;
    QList<QMenu *> retired;
    for(auto top:bar->actions()) {
        if(!top->menu()) continue;
        const QString title=plain(top->text());
        if(!tops.contains(title)) {   // History
            for(auto action:top->menu()->actions()) found.elsewhere<<action;
            continue;
        }
        collect(top->menu(),selfFilled,found);
        if(title=="Evolve" || title=="Design") retired<<top->menu();
        else byPath.insert(title,top->menu());
    }
    if(!byPath.contains("Model") || !byPath.contains("Window")) return;

    // Submenus are never deleted: they own actions that now stand elsewhere.
    QSet<QMenu *> managed;
    for(const auto &menu:menus()) {
        if(!menu.object.isEmpty()) {
            auto known=found.byKey.value('>'+menu.object);
            auto sub=known?known->menu():bar->window()->findChild<QMenu *>(menu.object);
            const QString title=menu.path.section(" > ",-1);
            if(!sub) { sub=new QMenu(title,bar->window()); sub->setObjectName(menu.object); }
            if(plain(sub->title())!=title) sub->setTitle(title);
            byPath.insert(menu.path,sub);
        }
        if(auto target=byPath.value(menu.path)) managed<<target;
    }

    QSet<QAction *> placed;
    QHash<QMenu *,QList<QAction *>> wanted;   // nullptr is a separator
    auto picture=[](QAction *action,const QString &icon) {
        if(!icon.isEmpty() && action->property("themeIcon").toString()!=icon) Theme::themed(action,icon);
    };
    // Inner menus first, so that a submenu without entries is left out.
    for(auto it=menus().crbegin();it!=menus().crend();++it) {
        auto target=byPath.value(it->path);
        if(!target) continue;
        auto &list=wanted[target];
        for(const auto &item:it->items) {
            if(item.names.first()=="-") {
                if(!list.isEmpty() && list.last()) list<<nullptr;
                continue;
            }
            QAction *shown=nullptr;
            for(const auto &name:item.names) {
                QAction *action=found.byKey.value(name);
                if(own.contains(name)) {
                    auto sub=bar->window()->findChild<QMenu *>(name.mid(1));
                    action=sub && !wanted.value(sub).isEmpty()?sub->menuAction():nullptr;
                }
                if(!action) continue;
                placed<<action;
                if(!shown) { shown=action; continue; }
                // One entry serves both: help and tutorials find it by either name.
                shown->setProperty("standsFor",shown->property("standsFor").toStringList()<<action->objectName());
                if(!action->shortcut().isEmpty()) bar->window()->addAction(action);   // the key still works
            }
            if(!shown) continue;
            picture(shown,item.icon);
            list<<shown;
        }
        while(!list.isEmpty() && !list.last()) list.removeLast();
        picture(target->menuAction(),it->icon);
    }
    // What the table does not name stays where it was, after the known entries.
    for(const auto &[action,menu]:found.entries) {
        if(placed.contains(action) || found.elsewhere.contains(action)) continue;
        QMenu *target=managed.contains(menu) || retired.contains(menu)?menu:byPath.value("View");
        wanted[target]<<action;
        placed<<action;
    }

    for(auto it=wanted.cbegin();it!=wanted.cend();++it) {
        auto menu=it.key();
        for(auto action:menu->actions()) {
            menu->removeAction(action);
            if(action->isSeparator() && action->parent()==menu) action->deleteLater();
        }
        for(auto action:it.value()) {
            if(action) menu->addAction(action);
            else menu->addSeparator();
        }
    }
    for(auto menu:retired) {
        if(wanted.contains(menu)) continue;
        for(auto action:menu->actions()) menu->removeAction(action);
        bar->removeAction(menu->menuAction());
    }
}
