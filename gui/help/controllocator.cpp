#include "help/controllocator.h"
#include "help/controlhelp.h"
#include "tutorial/coach.h"
#include <QAction>
#include <QDockWidget>
#include <QMenu>
#include <QMenuBar>
#include <QStackedWidget>
#include <QStringList>
#include <QTabWidget>
#include <QToolBar>
#include <QToolButton>

namespace Help {

namespace {

QString capitalised(const QString &s)
{
    return s.isEmpty() ? s : s.left(1).toUpper() + s.mid(1);
}

bool matchesAction(QAction *a, const QString &object)
{
    if (!a) return false;
    const QString name = a->objectName();
    if (name == object || name == "action_" + object) return true;
    for (const char *key : {"navigationId", "contextId"})
        if (a->property(key).toString() == object) return true;
    return false;
}

} // namespace

bool exposed(QWidget *c)
{
    return c && c->isVisible() && !c->visibleRegion().isEmpty();
}

QRect exposedRect(QWidget *c)
{
    const QRect visible = c->visibleRegion().boundingRect();
    if (visible.isEmpty()) return QRect();
    const QRect r(c->mapTo(c->window(), visible.topLeft()), visible.size());
    return r.intersected(c->window()->rect());
}

QWidget *findControl(QWidget *window, const Entry &entry)
{
    if (!window) return nullptr;
    const QString &object = entry.object;
    // As the help filter resolves a widget, in reverse: the object name,
    // then a tool button's action, then any widget showing the action. An
    // exposed match wins over one in a covered dock tab or hidden panel.
    QWidget *fallback = nullptr;
    auto consider = [&](QWidget *c) {
        if (exposed(c)) return true;
        if (!fallback) fallback = c;
        return false;
    };
    if (auto *c=Tutorial::Coach::namedTarget(window,object,false,&fallback)) return c;
    // FIX-068: a generated-id field names its catalog object in a property.
    for (auto *c : window->findChildren<QWidget *>())
        if (c->property(HelpObjectProperty).toString() == object && consider(c)) return c;
    for (auto *b : window->findChildren<QToolButton *>())
        if (matchesAction(b->defaultAction(), object) && consider(b)) return b;
    for (auto *a : window->findChildren<QAction *>()) {
        if (!matchesAction(a, object)) continue;
        for (auto *o : a->associatedObjects()) {
            QWidget *c = nullptr;
            if (auto *bar = qobject_cast<QToolBar *>(o)) c = bar->widgetForAction(a);
            else if (auto *ow = qobject_cast<QWidget *>(o); ow && !qobject_cast<QMenu *>(ow)) c = ow;
            if (c && consider(c)) return c;
        }
    }
    // FIX-492: a Design command of the ribbon, also on a tab that is not open.
    if (!fallback)
        for (auto *b : window->findChildren<QToolButton *>())
            if (b->property("ribbonAction").toString() == object && consider(b)) return b;
    return fallback;
}

void needTutorialActions(QWidget *window)
{
    if (auto *menu = window ? window->findChild<QMenu *>("tutorialMenu") : nullptr) emit menu->aboutToShow();
}

QList<QAction *> findActions(QWidget *window, const Entry &entry)
{
    QList<QAction *> list;
    if (entry.object.startsWith("tutorialOpen.")) needTutorialActions(window);
    if (window)
        for (auto *a : window->findChildren<QAction *>())
            if (matchesAction(a, entry.object)) list << a;
    // Two commands that do the same share one menu entry (MenuLayout::organize).
    if (window)
        for (auto *a : window->findChildren<QAction *>()) {
            const QStringList others = a->property("standsFor").toStringList();
            if (!list.contains(a) && (others.contains(entry.object) || others.contains("action_" + entry.object))) list << a;
        }
    return list;
}

QString menuPathOf(QAction *action)
{
    // Up through the submenus; a menu of the menu bar ends the way.
    for (auto *o : action ? action->associatedObjects() : QList<QObject *>()) {
        if (qobject_cast<QMenuBar *>(o)) return QString(action->text()).remove('&') + " menu";
        auto *menu = qobject_cast<QMenu *>(o);
        const QString above = menu ? menuPathOf(menu->menuAction()) : QString();
        if (above.isEmpty()) continue;
        QString own = QString(action->text()).remove('&');
        while (own.endsWith('.')) own.chop(1);   // the dots of "Save As..."
        return above + " > " + own;
    }
    return QString();
}

QList<QAction *> menuChain(QAction *action)
{
    for (auto *o : action ? action->associatedObjects() : QList<QObject *>()) {
        if (qobject_cast<QMenuBar *>(o)) return {action};
        auto *menu = qobject_cast<QMenu *>(o);
        auto above = menu ? menuChain(menu->menuAction()) : QList<QAction *>();
        if (!above.isEmpty()) return above << action;
    }
    return {};
}

QAction *menuBlock(QAction *action)
{
    for (auto *a : menuChain(action))
        if (!a->isVisible() || !a->isEnabled()) return a;
    return nullptr;
}

QAction *menuAction(QWidget *window, const Entry &entry)
{
    QList<QPointer<QMenu>> menus;
    for (auto *a : findActions(window, entry))
        for (auto *above : menuChain(a))
            if (auto *menu = above->menu(); menu && !menus.contains(menu)) menus << menu;
    for (const auto &menu : menus)
        if (menu && !menu->isVisible()) emit menu->aboutToShow();
    // A menu may have made its items again.
    QAction *first = nullptr;
    for (auto *a : findActions(window, entry)) {
        if (menuChain(a).isEmpty()) continue;
        if (!menuBlock(a)) return a;
        if (!first) first = a;
    }
    return first;
}

QString whereOf(QWidget *window, QWidget *widget, const QString &workspace)
{
    // Outermost first: the workspace, then each dock and tab the control is in.
    QStringList parts;
    for (QWidget *w = widget; w && w != window; w = w->parentWidget()) {
        if (auto *dock = qobject_cast<QDockWidget *>(w)) {
            if (!dock->windowTitle().isEmpty()) parts.prepend(dock->windowTitle());
        } else if (auto *stack = qobject_cast<QStackedWidget *>(w->parentWidget())) {
            if (auto *tabs = qobject_cast<QTabWidget *>(stack->parentWidget())) {
                const int i = tabs->indexOf(w);
                if (i >= 0 && !tabs->tabText(i).isEmpty()) parts.prepend(QString(tabs->tabText(i)).remove('&'));
            } else if (w->objectName().startsWith("ribbonPage_")) {
                parts.prepend(w->objectName().mid(11) + " tab of the ribbon");
            }
        }
        if (w->isWindow() && w != window && !w->windowTitle().isEmpty() && !qobject_cast<QDockWidget *>(w))
            parts.prepend(w->windowTitle());
    }
    if (workspace != "global" && !workspace.isEmpty()) parts.prepend(capitalised(workspace));
    return parts.join(" > ");
}

Located locate(QWidget *window, const QString &workspace, const QString &catalogId)
{
    Located r;
    const Entry *e = window ? find(catalogId) : nullptr;
    if (!e) return r;
    const bool global = e->workspace == "global";
    r.where = capitalised(global ? QString() : e->workspace);
    if (!workspace.isEmpty() && !global && e->workspace != workspace) return r;
    QWidget *c = findControl(window, *e);
    if (!c) {
        for (auto *a : findActions(window, *e))
            if (const QString path = menuPathOf(a); !path.isEmpty()) {
                r.where = path;
                r.menuOnly = true;
                break;
            }
        return r;
    }
    r.widget = c;
    r.where = whereOf(window, c, e->workspace);
    if (exposed(c)) r.rect = exposedRect(c);
    r.visible = !r.rect.isEmpty();
    return r;
}

} // namespace Help
