// gui/announce.cpp
#include "announce.h"
#include <QAccessible>
#include <QObject>

namespace {
QStringList &said()
{
    static QStringList list;
    return list;
}
}

void Announce::say(QObject *source, const QString &text, bool assertive)
{
    if (text.isEmpty())
        return;
    said().append(text);
    while (said().size() > 64)
        said().removeFirst();
    if (!source)
        return;
    QAccessibleAnnouncementEvent event(source, text);
    event.setPoliteness(assertive ? QAccessible::AnnouncementPoliteness::Assertive
                                  : QAccessible::AnnouncementPoliteness::Polite);
    QAccessible::updateAccessibility(&event);
}

QStringList Announce::recent() { return said(); }

void Announce::clear() { said().clear(); }
