#pragma once
// The one place that says where each menu entry goes and which picture it has.
// Panels and the action registry create their entries in any menu; organize()
// (menuorganizer.cpp) then files every entry under the named submenu of its row
// in menulayout.cpp. The table needs no widgets, so the MCP server links it too.
#include <QList>
#include <QString>
#include <QStringList>
class QMenuBar;

namespace MenuLayout {
struct Item
{
    // Object names of the same command, best first: the first one that exists
    // is shown, the others leave the menus. "-" is a separator. A name that
    // starts with '=' is the title of an entry without an object name.
    QStringList names;
    QString icon;
};
struct Menu
{
    QString path;      // "Mesh > Refine and divide"
    QString object;    // object name of the submenu; empty for a top-level menu
    QString icon;
    QList<Item> items; // '>' + object name places a submenu
};
const QList<Menu> &menus();
// The picture of a registry action, or an empty string.
QString icon(const QString &actionId);
// The title of a registry action whose row is built in a loop, where the
// engine's own word would otherwise be the title. Empty for the others.
QString title(const QString &actionId);
// The submenu path of a registry action ("Mesh > Pop"), or an empty string.
QString path(const QString &actionId);
// Safe to call again after a panel or workspace adds entries. An entry without
// a row stays at the end of the top-level menu it was added to.
void organize(QMenuBar *bar);
}
