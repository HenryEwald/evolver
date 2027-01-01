#pragma once
// D-297 Task 3: where a catalogued control is on screen. Shared by the agent
// overlay and the tutorials, so both point at the same widget for an id.
#include <QList>
#include <QPointer>
#include <QRect>
#include <QString>
#include <QWidget>

class QAction;

namespace Help {

struct Entry;

struct Located {
    QPointer<QWidget> widget;   // the control; an unexposed one when no other matches
    QRect rect;                 // its visible part, in its top-level window's coordinates
    QString where;              // "Design > Properties"; without a widget its place in the menus, else the workspace alone
    bool menuOnly = false;      // the command is in a menu and has no widget
    bool visible = false;
};

// The control of a catalog id in `window` and its dialogs. A non-empty
// `workspace` ("evolve", "design" or "editor") accepts only entries of that
// workspace and global ones; for another entry only `where` is set. An
// unknown id gives an empty result.
Located locate(QWidget *window, const QString &workspace, const QString &catalogId);
// The widget an entry describes: an exposed match first, else a hidden or
// covered one, else null.
QWidget *findControl(QWidget *window, const Entry &);
// The actions that open a tutorial, tutorialOpen.*, are made when first needed
// (D-297 Task 68): with the Help > Tutorials menu, or by this.
void needTutorialActions(QWidget *window);
// The actions an entry describes; a menu command may have no widget.
QList<QAction *> findActions(QWidget *window, const Entry &);

// Whether the control shows on screen: visible, in its window, with some of
// it not covered (a control in a hidden dock tab is visible but unexposed).
bool exposed(QWidget *);
// The visible part in its top-level window's coordinates; null when none.
QRect exposedRect(QWidget *);
// "Design menu > Fluid setup"; empty when no menu of the menu bar has the action.
QString menuPathOf(QAction *);
// FIX-499: the menu bar item of an entry, or null. Menus that fill or enable
// their items when they open are brought up to date first, as for a user. An
// item that can be chosen now is preferred.
QAction *menuAction(QWidget *window, const Entry &);
// From the menu of the menu bar down to the item itself; empty when no menu of
// the menu bar has the action.
QList<QAction *> menuChain(QAction *);
// The first of the chain that is hidden or disabled: why the item cannot be
// chosen. Null when it can.
QAction *menuBlock(QAction *);
// The workspace, then each dock, tab and dialog the control is in.
QString whereOf(QWidget *window, QWidget *widget, const QString &workspace);

} // namespace Help
