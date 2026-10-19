// gui/ribbon.h
#pragma once
#include "ribbonmodel.h"
#include <QHash>
#include <QWidget>
#include <functional>
class QHBoxLayout;
class QLabel;
class QStackedWidget;
class QTabBar;
class QToolButton;

// D-174 / RD-1: the Design ribbon. Row 1: workspace switch, tabs, document
// name, Save/Undo/Redo. Row 2: the current tab's groups.
class RibbonBar : public QWidget {
public:
    explicit RibbonBar(const QList<RibbonTab> &tabs, QWidget *parent = nullptr);
    std::function<void(const QString &actionId)> triggered;
    std::function<void(int workspaceIndex)> workspaceChosen;
    std::function<void(const QString &)> tabActivated;
    void setCurrentTab(const QString &name);
    QString currentTab() const;
    void setContextualVisible(const QString &name, bool visible);
    void setDocumentName(const QString &name);
    void addGroupWidget(const QString &tab, const QString &group, QWidget *widget);
    QToolButton *button(const QString &actionId) const;
    void setActionEnabled(const QString &actionId, bool enabled, const QString &tooltip);
    void setActionChecked(const QString &actionId, bool checked);
protected:
    void resizeEvent(QResizeEvent *) override;
private:
    bool settingTab = false;
    struct GroupView {
        QString tab;
        QString name;
        QWidget *expanded = nullptr;
        QToolButton *collapsed = nullptr;
        QHBoxLayout *row = nullptr;
    };
    QList<RibbonTab> model;
    QTabBar *tabs = nullptr;
    QStackedWidget *pages = nullptr;
    QLabel *documentName = nullptr;
    QList<GroupView> groups;
    QHash<QString, QToolButton *> buttons;
    QWidget *buildGroup(const QString &tab, const RibbonGroup &group);
    void relayout();
};
