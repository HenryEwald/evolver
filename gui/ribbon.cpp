#include "ribbon.h"
#include <QScopedValueRollback>
#include "theme.h"
#include <QAction>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QMenu>
#include <QResizeEvent>
#include <QStackedWidget>
#include <QStyle>
#include <QStyleFactory>
#include <QStyleOptionToolButton>
#include <QTabBar>
#include <QToolButton>
#include <QVBoxLayout>
#include <memory>

RibbonBar::RibbonBar(const QList<RibbonTab> &tabModel, QWidget *parent)
    : QWidget(parent), model(tabModel)
{
    auto column = new QVBoxLayout(this);
    column->setContentsMargins(4, 0, 4, 2);
    column->setSpacing(0);
    auto topWidget = new QWidget;
    topWidget->setFixedHeight(30);
    auto top = new QHBoxLayout(topWidget);
    top->setContentsMargins(0, 0, 0, 0);
    top->setSpacing(4);
    auto workspace = new QToolButton;
    workspace->setObjectName("ribbonWorkspace");
    workspace->setText("Design workspace");
    Theme::themed(workspace,"ev-document");
    workspace->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    workspace->setPopupMode(QToolButton::InstantPopup);
    auto menu = new QMenu(workspace);
    const QStringList names = {"Explore / Evolve", "Author", "Design"};
    for (int i = 0; i < names.size(); ++i)
        menu->addAction(names[i], this, [this, i] {
            if (workspaceChosen)
                workspaceChosen(i);
        });
    workspace->setMenu(menu);
    top->addWidget(workspace);
    tabs = new QTabBar;
    tabs->setObjectName("designRibbonTabs");
    tabs->setDocumentMode(true);
    tabs->setExpanding(false);
    pages = new QStackedWidget;
    pages->setObjectName("designRibbonPages");
    pages->setFixedHeight(64);
    pages->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
    for (const RibbonTab &tab : model) {
        auto page = new QWidget;
        page->setObjectName("ribbonPage_" + tab.name);
        auto row = new QHBoxLayout(page);
        row->setContentsMargins(0, 2, 0, 2);
        row->setSpacing(0);
        for (const RibbonGroup &group : tab.groups)
            row->addWidget(buildGroup(tab.name, group));
        row->addStretch();
        pages->addWidget(page);
        if (!tab.contextual)
            tabs->addTab(tab.name);
    }
    connect(tabs, &QTabBar::currentChanged, this, [this](int index) {
        if (index < 0)
            return;
        const bool user = !settingTab;
        const auto name = tabs->tabText(index);
        setCurrentTab(name);
        if (user && tabActivated)
            tabActivated(name);
    });
    top->addWidget(tabs);
    top->addStretch();
    documentName = new QLabel;
    documentName->setObjectName("ribbonDocument");
    top->addWidget(documentName);
    const QStringList quickActions = {"save", "undo", "redo"};
    for (const QString &name : quickActions) {
        const QString id = "design." + name;
        const ActionSpec *spec = Actions::find(id);
        auto control = new QToolButton;
        control->setObjectName("ribbon_" + name);
        Theme::themed(control,"ev-" + name);
        control->setAutoRaise(true);
        control->setToolTip(spec ? spec->title : name);
        control->setAccessibleName(control->toolTip());
        connect(control, &QToolButton::clicked, this, [this, id] {
            if (triggered)
                triggered(id);
        });
        buttons.insert(id, control);
        top->addWidget(control);
    }
    column->addWidget(topWidget);
    column->addWidget(pages);
    setFixedHeight(96);
    if (tabs->count() > 0)
        setCurrentTab(tabs->tabText(0));
}

QWidget *RibbonBar::buildGroup(const QString &tab, const RibbonGroup &group)
{
    auto holder = new QWidget;
    auto forms = new QHBoxLayout(holder);
    forms->setContentsMargins(0, 0, 0, 0);
    forms->setSpacing(0);
    auto expanded = new QWidget;
    expanded->setObjectName("ribbonGroup_" + tab + "_" + group.name);
    expanded->setProperty("ribbonGroup",true);
    auto column = new QVBoxLayout(expanded);
    column->setContentsMargins(10, 1, 10, 1);
    column->setSpacing(0);
    auto row = new QHBoxLayout;
    row->setSpacing(2);
    auto menu = new QMenu(expanded);
    QGridLayout *grid = nullptr;
    if (group.name == "CONSTRAINTS") {
        grid = new QGridLayout;
        grid->setSpacing(0);
        row->addLayout(grid);
    }
    int index = 0;
    for (const QString &id : group.actionIds) {
        const ActionSpec *spec = Actions::find(id);
        if (!spec)
            continue;
        auto action = menu->addAction(spec->title);
        Theme::themed(action,spec->icon);
        action->setCheckable(id.startsWith("design.sketch_tool_"));
        connect(action, &QAction::triggered, this, [this, id] {
            if (triggered)
                triggered(id);
        });
        auto control = new QToolButton;
        QString objectName = "ribbon_" + id;
        objectName.replace('.', '_');
        if (id == "design.create_domed_tank") objectName = "designCreateDomedTank";
        if (id == "design.role_obstacle") objectName = "designRoleObstacle";
        action->setObjectName(objectName + "Action");
        control->setObjectName(objectName);
        control->setDefaultAction(action);
        control->setToolTip(spec->title);
        control->setAccessibleName(spec->title);
        control->setAutoRaise(true);
        control->setIconSize(QSize(22, 22));
        control->setToolButtonStyle(spec->ribbonLarge ? Qt::ToolButtonTextBesideIcon : Qt::ToolButtonIconOnly);
        if (grid) {
            control->setFixedSize(24, 22);
            control->setIconSize(QSize(15, 15));
            grid->addWidget(control, index / 7, index % 7);
        } else {
            control->setFixedHeight(36);
            if (spec->ribbonLarge)
                control->setMinimumWidth(36);
            else
                control->setFixedWidth(36);
            row->addWidget(control);
        }
        buttons.insert(id, control);
        ++index;
    }
    column->addLayout(row);
    auto label = new QToolButton;
    label->setObjectName("ribbonGroupLabel_" + tab + "_" + group.name);
    label->setText(group.name.toUpper());
    label->setAutoRaise(true);
    label->setPopupMode(QToolButton::InstantPopup);
    label->setMenu(menu);
    label->setStyleSheet("QToolButton { border: none; padding: 0px; font-size: 10.5px; font-weight: 600; }");
    label->ensurePolished();
    QStyleOptionToolButton option;
    option.initFrom(label);
    option.features = QStyleOptionToolButton::HasMenu;
    // Theme::apply installs Fusion. Its stylesheet wrapper reports zero for
    // PM_MenuButtonIndicator on styled tool buttons; use the actual base
    // style's metric before explicitly sizing the stylesheet subcontrol.
    const std::unique_ptr<QStyle> metrics(QStyleFactory::create("Fusion"));
    const int indicator = metrics->pixelMetric(QStyle::PM_MenuButtonIndicator, &option, label);
    // InstantPopup's stylesheet indicator is painted over the content unless
    // its own width and a separate text padding are both reserved.
    label->setStyleSheet(QString("QToolButton { border: none; padding: 0px; padding-right: %1px; font-size: 10.5px; font-weight: 600; }"
                                "QToolButton::menu-indicator { subcontrol-origin: padding; subcontrol-position: right center; width: %2px; height: %2px; }")
                            .arg(indicator + 6).arg(indicator));
    label->setMinimumWidth(label->fontMetrics().horizontalAdvance(label->text()) + indicator + 6);
    label->setProperty("menuIndicatorWidth", indicator);
    label->setFixedHeight(label->fontMetrics().height());
    column->addWidget(label, 0, Qt::AlignHCenter);
    auto collapsed = new QToolButton;
    collapsed->setObjectName("ribbonCollapsed_"+tab+"_"+group.name);
    collapsed->setText(group.name);
    collapsed->setAutoRaise(true);
    collapsed->setIconSize(QSize(22, 22));
    collapsed->setToolButtonStyle(Qt::ToolButtonTextUnderIcon);
    collapsed->setPopupMode(QToolButton::InstantPopup);
    collapsed->setMenu(menu);
    collapsed->setStyleSheet(QString("QToolButton { padding-right: %1px; }"
        "QToolButton::menu-indicator { subcontrol-origin: padding; subcontrol-position: right center; width: %2px; height: %2px; }")
        .arg(indicator+6).arg(indicator));
    collapsed->setMinimumWidth(collapsed->fontMetrics().horizontalAdvance(collapsed->text())+indicator+6);
    collapsed->setProperty("menuIndicatorWidth",indicator);
    if (!menu->actions().isEmpty())
        Theme::themed(collapsed,menu->actions().first()->property("themeIcon").toString());
    forms->addWidget(expanded);
    forms->addWidget(collapsed);
    collapsed->hide();
    groups.append({tab, group.name, expanded, collapsed, row});
    return holder;
}

void RibbonBar::setCurrentTab(const QString &name)
{
    QScopedValueRollback<bool> guard(settingTab, true);
    for (int i = 0; i < tabs->count(); ++i) {
        if (tabs->tabText(i) != name)
            continue;
        tabs->setCurrentIndex(i);
        for (int page = 0; page < model.size(); ++page)
            if (model[page].name == name)
                pages->setCurrentIndex(page);
        relayout();
        return;
    }
}

QString RibbonBar::currentTab() const
{
    return tabs->tabText(tabs->currentIndex());
}

void RibbonBar::setContextualVisible(const QString &name, bool visible)
{
    QScopedValueRollback<bool> guard(settingTab, true);
    bool contextual = false;
    for (const RibbonTab &tab : model)
        if (tab.name == name && tab.contextual)
            contextual = true;
    if (!contextual)
        return;
    int index = -1;
    for (int i = 0; i < tabs->count(); ++i)
        if (tabs->tabText(i) == name)
            index = i;
    if (visible) {
        if (index < 0)
            index = tabs->addTab(name);
        setCurrentTab(name);
    } else {
        if (index >= 0)
            tabs->removeTab(index);
        setCurrentTab("DESIGN");
    }
    tabs->setProperty("hasSketchTab",visible);
    tabs->style()->unpolish(tabs);tabs->style()->polish(tabs);tabs->update();
}

void RibbonBar::setDocumentName(const QString &name)
{
    documentName->setText(name);
}

void RibbonBar::addGroupWidget(const QString &tab, const QString &group, QWidget *widget)
{
    if (!widget)
        return;
    for (const GroupView &view : groups) {
        if (view.tab == tab && view.name == group) {
            view.row->addWidget(widget);
            relayout();
            return;
        }
    }
}

QToolButton *RibbonBar::button(const QString &actionId) const
{
    return buttons.value(actionId, nullptr);
}

void RibbonBar::setActionEnabled(const QString &actionId, bool enabled, const QString &tooltip)
{
    QToolButton *control = button(actionId);
    if (!control)
        return;
    if (control->defaultAction()) {
        control->defaultAction()->setEnabled(enabled);
        control->defaultAction()->setToolTip(tooltip);
    }
    control->setEnabled(enabled);
    control->setToolTip(tooltip);
}

void RibbonBar::setActionChecked(const QString &actionId, bool checked)
{
    const auto control = button(actionId);
    if (control && control->defaultAction() && control->defaultAction()->isCheckable())
        control->defaultAction()->setChecked(checked);
}

void RibbonBar::resizeEvent(QResizeEvent *event)
{
    QWidget::resizeEvent(event);
    relayout();
}

void RibbonBar::relayout()
{
    QVector<int> expandedWidths;
    QVector<int> collapsedWidths;
    for (const GroupView &view : groups) {
        if (view.tab != currentTab())
            continue;
        expandedWidths.append(view.expanded->sizeHint().width());
        collapsedWidths.append(view.collapsed->sizeHint().width());
    }
    const QVector<bool> collapsed = Ribbon::collapse(expandedWidths, collapsedWidths, pages->width());
    QStringList names;
    int index = 0;
    for (const GroupView &view : groups) {
        if (view.tab != currentTab())
            continue;
        view.expanded->setVisible(!collapsed[index]);
        view.collapsed->setVisible(collapsed[index]);
        if (collapsed[index])
            names.append(view.name);
        ++index;
    }
    setProperty("collapsedGroups", names);
}
