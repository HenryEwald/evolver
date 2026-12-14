#include "assist/uiinventory.h"
#include <QAbstractButton>
#include <QAbstractItemView>
#include <QAbstractSlider>
#include <QAbstractSpinBox>
#include <QApplication>
#include <QComboBox>
#include <QLineEdit>
#include <QMenu>
#include <QMenuBar>
#include <QPlainTextEdit>
#include <QTabBar>

namespace Assist {
QObjectList topLevelObjects()
{
    QObjectList roots;
    for (auto *window : QApplication::topLevelWidgets()) if (!window->parent()) roots.append(window);
    return roots;
}

QList<QWidget *> visibleWidgets()
{
    QList<QWidget *> widgets;
    for (auto *window : QApplication::topLevelWidgets()) {
        if (!window->isVisible() || window->isMinimized()) continue;
        widgets.append(window);
        for (auto *child : window->findChildren<QWidget *>())
            if (child->isVisible() && child->window()==window) widgets.append(child);
    }
    return widgets;
}

QRect actionRect(QWidget *widget,QAction *action)
{
    if (auto *menu=qobject_cast<QMenu *>(widget)) return menu->actionGeometry(action);
    if (auto *bar=qobject_cast<QMenuBar *>(widget)) return bar->actionGeometry(action);
    return {};
}

QString menuPath(const QString &path,QWidget *widget,QAction *action)
{
    QObjectList siblings;
    for (auto *a : widget->actions()) siblings.append(a);
    return path + "/@" + objectSegment(*action,siblings);
}

bool interactiveWidget(const QWidget *widget)
{
    if (qobject_cast<const QLineEdit *>(widget) &&
        (qobject_cast<const QAbstractSpinBox *>(widget->parentWidget()) ||
         qobject_cast<const QComboBox *>(widget->parentWidget()))) return false;
    return qobject_cast<const QAbstractButton *>(widget) || qobject_cast<const QLineEdit *>(widget) ||
           qobject_cast<const QAbstractSpinBox *>(widget) || qobject_cast<const QComboBox *>(widget) ||
           qobject_cast<const QTabBar *>(widget) || qobject_cast<const QAbstractSlider *>(widget) ||
           qobject_cast<const QPlainTextEdit *>(widget) || qobject_cast<const QAbstractItemView *>(widget);
}

QString widgetPath(const QWidget &widget) { return objectPath(widget,topLevelObjects()); }

UiTarget resolveUiPath(const QString &path)
{
    const auto roots=topLevelObjects();
    for (auto *widget : visibleWidgets()) {
        const auto candidate=objectPath(*widget,roots);
        if (candidate==path) return {widget,nullptr};
        if (path.startsWith(candidate+"/@"))
            for (auto *action : widget->actions())
                if (action->isVisible() && !actionRect(widget,action).isEmpty() &&
                    menuPath(candidate,widget,action)==path) return {widget,action};
    }
    return {};
}

}

namespace Assist {

QJsonObject settingInventory(const Settings::Spec &spec,const QVariant &value,const QString &secretState)
{
    QJsonObject out{{"key",spec.key},{"title",spec.title},{"scope",Settings::scopeId(spec.scope)},
                    {"agent_writable",Settings::agentWritable(spec)}};
    if(spec.type==Settings::Type::Secret) out["value"]=secretState.isEmpty() ? QString("•••") : secretState;
    else if(spec.type!=Settings::Type::Action) out["value"]=QJsonValue::fromVariant(value);
    return out;
}

}
