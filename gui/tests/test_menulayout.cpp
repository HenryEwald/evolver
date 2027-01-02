// The menu table: every submenu is placed once, every picture is used once and
// exists, and every row names a registry action that exists.
#include "unit.h"
#include "actions.h"
#include "menulayout.h"

#include <QFile>
#include <QHash>
#include <QSet>

UNIT_SUITE(menulayout)
{
    QSet<QString> objects,placed,names,missingIcons,missingActions,reused,repeated;
    QHash<QString,int> icons;
    for(const auto &menu:MenuLayout::menus()) if(!menu.object.isEmpty()) objects<<menu.object;
    for(const auto &menu:MenuLayout::menus()) {
        int count=0;
        for(const auto &item:menu.items) {
            if(item.names.first()=="-") continue;
            ++count;
            for(const auto &name:item.names) {
                if(names.contains(name) && !name.startsWith('=')) repeated<<name;
                names<<name;
                if(name.startsWith("action_") && !Actions::find(name.mid(7))) missingActions<<name;
            }
            if(item.names.first().startsWith('>')) placed<<item.names.first().mid(1);
            if(item.icon.isEmpty()) continue;
            const bool submenu=objects.contains(item.names.first().mid(1));
            if(!submenu && ++icons[item.icon]>1) reused<<item.icon;
            if(!QFile::exists(":/icons/lucide/"+item.icon+".svg") && !QFile::exists(":/icons/evolver/"+item.icon+".svg"))
                missingIcons<<item.icon;
        }
        u.check(count<=18,"at most 18 entries in "+menu.path);
        u.check(menu.path.count(" > ")<=3,"at most three submenu levels: "+menu.path);
        if(!menu.object.isEmpty() && !QFile::exists(":/icons/lucide/"+menu.icon+".svg") && !QFile::exists(":/icons/evolver/"+menu.icon+".svg"))
            missingIcons<<menu.path;
        if(!menu.object.isEmpty() && ++icons[menu.icon]>1) reused<<menu.icon;
    }
    auto list=[](const QSet<QString> &set) { return QStringList(set.values()).join(", "); };
    u.check((objects-placed).isEmpty(),"every submenu is placed: "+list(objects-placed));
    u.check(repeated.isEmpty(),"every entry has one row: "+list(repeated));
    u.check(missingActions.isEmpty(),"every registry row exists: "+list(missingActions));
    u.check(missingIcons.isEmpty(),"every picture exists: "+list(missingIcons));
    u.check(reused.isEmpty(),"every picture is used once: "+list(reused));

    QStringList syntax;
    for(const auto &action:Actions::all())
        if(action.title.contains('_') || (!action.title.isEmpty() && action.title.at(0).isLower())) syntax<<action.id+"="+action.title;
    u.check(syntax.isEmpty(),"no registry title is a command word: "+syntax.join(", "));
    u.check(MenuLayout::path("evolve.notch").startsWith("Mesh > "),"a registry action knows its submenu");
    const auto hits=Actions::search("hessian_normal_one");
    u.check(!hits.isEmpty(),"the engine's own word still finds a renamed action");
}
