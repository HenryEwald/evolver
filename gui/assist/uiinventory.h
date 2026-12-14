#pragma once
#include <QObject>
#include <QUrl>
#include <QStringList>
#include <QRect>
#include <QJsonObject>
#include <QVariant>
#include "settings/settingspec.h"

class QAction;
class QWidget;

namespace Assist {

inline QString objectSegment(const QObject &object,const QObjectList &siblings)
{
    const QString name=object.objectName();
    const auto type=object.metaObject();
    int index=0, count=0;
    for (const auto *sibling : siblings) {
        if (name.isEmpty() ? sibling->objectName().isEmpty() && sibling->metaObject()==type
                           : sibling->objectName()==name) {
            if (sibling==&object) index=count;
            ++count;
        }
    }
    if (name.isEmpty()) return QString("%1[%2]").arg(type->className()).arg(index);
    const QString encoded=QString::fromLatin1(QUrl::toPercentEncoding(name));
    return count>1 ? QString("%1[%2]").arg(encoded).arg(index) : encoded;
}

inline QString objectPath(const QObject &object,const QObjectList &roots)
{
    QStringList segments;
    for (auto *part=&object; part; part=part->parent())
        segments.prepend(objectSegment(*part,part->parent() ? part->parent()->children() : roots));
    return "/" + segments.join('/');
}

struct UiTarget {
    QWidget *widget=nullptr;
    QAction *action=nullptr;
};

bool interactiveWidget(const QWidget *);
QString widgetPath(const QWidget &);
UiTarget resolveUiPath(const QString &);
QObjectList topLevelObjects();
QList<QWidget *> visibleWidgets();
QRect actionRect(QWidget *,QAction *);
QString menuPath(const QString &,QWidget *,QAction *);

// D-275 Task 30: the "setting" object of an inventory row whose control sits
// in a Settings row. A secret reports only its state text ("Set", "Not set").
QJsonObject settingInventory(const Settings::Spec &spec,const QVariant &value,const QString &secretState=QString());

}
