// gui/announce.h
#pragma once
#include <QString>
#include <QStringList>
class QObject;

// D-244 stage 6: what the shell says to assistive technology. The selected
// Design task, the active document and the outcome of Apply and open Evolve
// are announced with Qt's announcement event, which the platform bridge
// passes to a running screen reader. recent() keeps the last announcements
// so a verification route can read what was said without one.
namespace Announce {
void say(QObject *source, const QString &text, bool assertive = false);
QStringList recent();
void clear();
}
