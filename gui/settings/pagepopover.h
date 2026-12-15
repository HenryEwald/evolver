#pragma once
// D-275 Task 23: a page's settings in a frameless popover beside its gear
// button. The rows are the Settings window's SettingRow, so a change here
// reaches the page control in the same event-loop turn through the store.
// The popover is a Qt::Popup: Esc and a click outside close it.
#include "settings/settingrow.h"
#include <QFrame>
#include <QHash>
#include <QJsonObject>
#include <QPair>
#include <functional>

class QToolButton;
class SettingsStore;

namespace Settings {

// What a row needs from its window: the same hooks the Settings window gets.
struct PopoverHooks {
    SettingsStore *store=nullptr;
    SettingRow::EngineNote engineNote;
    std::function<QJsonObject()> engineState;
    QHash<QString,QPair<QString,std::function<void()>>> actions;   // key -> label, run
    // "All settings ›": opens the Settings window at a category.
    std::function<void(const QString &category)> openAll;
};

class PagePopover : public QFrame
{
public:
    // Rows for Settings::onPage(page) in registry order.
    PagePopover(const QString &page,const PopoverHooks &hooks,QWidget *parent=nullptr);

    QString page() const { return pageName; }
    QList<SettingRow *> rows() const { return list; }
    SettingRow *row(const QString &key) const;
    // Category of the first row; "All settings ›" opens the window there.
    QString firstCategory() const;
    // Shows the popover below `anchor`, right edges aligned and kept on the
    // anchor's screen; fades in with Motion::Fast (instant with motion Off).
    void popup(QWidget *anchor);
    void refresh();

private:
    QString pageName;
    PopoverHooks hooks;
    QList<SettingRow *> list;
    QToolButton *allLink=nullptr;
};

} // namespace Settings
