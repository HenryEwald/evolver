#include "ribbon.h"
#include <QScopedValueRollback>
#include "theme.h"
#include "workspacebar.h"
#include <QAction>
#include <QDir>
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
    // Row 1: the document strip.
    auto stripWidget = new QWidget;
    stripWidget->setObjectName("designDocumentStrip");
    stripWidget->setAccessibleName("Design document");
    stripWidget->setAttribute(Qt::WA_StyledBackground);
    stripWidget->setFixedHeight(30);
    stripRow = stripWidget;
    columnLayout = column;
    auto strip = new QHBoxLayout(stripWidget);
    strip->setContentsMargins(4, 0, 0, 0);
    strip->setSpacing(4);
    // The name elides in the middle before a strip control is clipped; its
    // tooltip, keyboard focus and Ctrl+C give the full path (ElidedLabel).
    documentLabel = new ElidedLabel;
    documentLabel->setObjectName("ribbonDocument");
    documentLabel->setProperty("documentName", true);
    strip->addWidget(documentLabel);
    stateLabel = new QLabel;
    stateLabel->setObjectName("ribbonDocumentState");
    stateLabel->setProperty("documentState", true);
    strip->addWidget(stateLabel);
    // D-244 stage 5: the source binding and the live model's relation.
    applyStateLabel = new QLabel;
    applyStateLabel->setObjectName("ribbonApplyState");
    applyStateLabel->setProperty("documentState", true);
    strip->addWidget(applyStateLabel);
    relationLabel = new ElidedLabel;
    relationLabel->setObjectName("ribbonLiveRelation");
    relationLabel->setProperty("mutedText", true);
    strip->addWidget(relationLabel, 1);
    auto textButton = [this, strip](const char *name, const QString &text, const QString &id, const QString &tip) {
        auto b = new QToolButton;
        b->setObjectName(name);
        b->setText(text);
        b->setToolTip(tip);
        b->setAccessibleName(text);
        b->setAutoRaise(true);
        connect(b, &QToolButton::clicked, this, [this, id] {
            if (triggered)
                triggered(id);
        });
        b->hide();
        strip->addWidget(b);
        return b;
    };
    openDesign = textButton("ribbonOpenDesign", "Open design...", "design.open", "Open a design or a datafile that carries one");
    newDesign = textButton("ribbonNewDesign", "New design", "design.new", "Start a new, untitled design");
    openEmbedded = textButton("ribbonOpenEmbeddedDesign", "Open its design", "design.open_embedded",
                              "Open the design carried by the live model's datafile");
    strip->addStretch(0);
    // Row 2: the task row.
    auto taskWidget = new QWidget;
    taskWidget->setObjectName("designTaskRow");
    taskWidget->setAccessibleName("Design tasks");
    taskWidget->setFixedHeight(28);
    auto top = new QHBoxLayout(taskWidget);
    top->setContentsMargins(0, 0, 0, 0);
    top->setSpacing(4);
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
    tabs->setAccessibleName("Design tasks");
    top->addWidget(tabs);
    top->addStretch();
    // D-244: Finish sketch stays one click away on every task while a
    // sketch is open, not only on the SKETCH task's FINISH group.
    if (const ActionSpec *finish = Actions::find("design.sketch_finish")) {
        finishSketch = new QToolButton;
        finishSketch->setObjectName("ribbonFinishSketch");
        finishSketch->setText(finish->title);
        finishSketch->setToolTip(finish->title);
        finishSketch->setAccessibleName(finish->title);
        finishSketch->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
        finishSketch->setAutoRaise(true);
        finishSketch->setProperty("finishSketch", true);
        Theme::themed(finishSketch, finish->icon);
        connect(finishSketch, &QToolButton::clicked, this, [this] {
            if (triggered)
                triggered("design.sketch_finish");
        });
        finishSketch->hide();
        top->addWidget(finishSketch);
    }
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
        strip->addWidget(control);
    }
    // The combined action. While it runs it is disabled and Cancel stands to
    // its left, so a second click of a double click lands on nothing.
    cancelApply = new QToolButton;
    cancelApply->setObjectName("ribbonCancelApply");
    cancelApply->setText("Cancel");
    cancelApply->setToolTip("Cancel Apply and open Evolve");
    cancelApply->setAccessibleName("Cancel Apply and open Evolve");
    cancelApply->setAutoRaise(true);
    cancelApply->hide();
    connect(cancelApply, &QToolButton::clicked, this, [this] {
        if (triggered)
            triggered("workspace.cancel_apply");
    });
    strip->addWidget(cancelApply);
    finishHint = new QLabel("Finish sketch to apply");
    finishHint->setObjectName("ribbonFinishToApply");
    finishHint->setProperty("mutedText", true);
    finishHint->hide();
    strip->addWidget(finishHint);
    applyOpen = new QToolButton;
    applyOpen->setObjectName("ribbonApplyOpenEvolve");
    applyOpen->setText("Apply and open Evolve");
    applyOpen->setAccessibleName("Apply and open Evolve");
    applyOpen->setProperty("primaryAction", true);
    Theme::themed(applyOpen, "ev-apply");
    applyOpen->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    connect(applyOpen, &QToolButton::clicked, this, [this] {
        if (triggered)
            triggered("workspace.apply_open_evolve");
    });
    strip->addWidget(applyOpen);
    stripLayout = strip;
    column->addWidget(stripWidget);
    column->addWidget(taskWidget);
    column->addWidget(pages);
    setFixedHeight(124);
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
    groups.append({tab, group.name, expanded, collapsed, row, label, grid != nullptr});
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
    if (finishSketch && name == "SKETCH")
        finishSketch->setVisible(visible);
    tabs->style()->unpolish(tabs);tabs->style()->polish(tabs);tabs->update();
}

void RibbonBar::setDocument(const QString &name, const QString &path, const QString &state, const QString &tone)
{
    documentLabel->setFullText(name, path.isEmpty() ? QString() : QDir::toNativeSeparators(path));
    stateLabel->setText(state);
    stateLabel->setAccessibleName("Design document state " + state);
    if (stateLabel->property("tone").toString() != tone) {
        stateLabel->setProperty("tone", tone);
        stateLabel->style()->unpolish(stateLabel);
        stateLabel->style()->polish(stateLabel);
    }
}

QString RibbonBar::documentName() const { return documentLabel->fullText(); }

void RibbonBar::setApplyState(const QString &state, const QString &tone)
{
    applyStateLabel->setText(state);
    applyStateLabel->setAccessibleName("Design source binding " + state);
    if (applyStateLabel->property("tone").toString() != tone) {
        applyStateLabel->setProperty("tone", tone);
        applyStateLabel->style()->unpolish(applyStateLabel);
        applyStateLabel->style()->polish(applyStateLabel);
    }
}

QString RibbonBar::applyState() const { return applyStateLabel->text(); }

void RibbonBar::setLiveRelation(const QString &text, const QString &detail, bool offerDesignFiles, bool offerEmbedded)
{
    relationLabel->setFullText(text, detail);
    openDesign->setVisible(offerDesignFiles);
    newDesign->setVisible(offerDesignFiles);
    openEmbedded->setVisible(offerEmbedded);
}

QString RibbonBar::liveRelation() const { return relationLabel->fullText(); }

void RibbonBar::setHandoff(bool pending, bool sketching, const QString &message, bool allowed)
{
    applyOpen->setVisible(!sketching);
    finishHint->setVisible(sketching);
    applyOpen->setEnabled(allowed && !pending);
    applyOpen->setText(pending ? "Applying..." : "Apply and open Evolve");
    applyOpen->setToolTip(message.isEmpty() ? QString("Validate and apply this design, then show Evolve once the engine holds it")
                                            : message);
    cancelApply->setVisible(pending);
}
QString RibbonBar::documentState() const { return stateLabel->text(); }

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

bool RibbonBar::event(QEvent *event)
{
    // The ribbon follows its window's height; the window is known once the
    // ribbon is shown in it.
    if (event->type() == QEvent::Show && window() != watchedWindow) {
        if (watchedWindow)
            watchedWindow->removeEventFilter(this);
        watchedWindow = window();
        watchedWindow->installEventFilter(this);
        setCompact(watchedWindow->height() < CompactHeight);
    }
    return QWidget::event(event);
}

bool RibbonBar::eventFilter(QObject *object, QEvent *event)
{
    if (object == watchedWindow && event->type() == QEvent::Resize)
        setCompact(static_cast<QResizeEvent *>(event)->size().height() < CompactHeight);
    return QWidget::eventFilter(object, event);
}

void RibbonBar::setCompact(bool on)
{
    if (on == compactRows)
        return;
    compactRows = on;
    stripRow->setFixedHeight(on ? 28 : 30);
    pages->setFixedHeight(on ? 40 : 64);
    columnLayout->setContentsMargins(4, 0, 4, on ? 0 : 2);
    for (const GroupView &view : groups) {
        if (view.label)
            view.label->setVisible(!on);
        view.collapsed->setToolButtonStyle(on ? Qt::ToolButtonTextBesideIcon : Qt::ToolButtonTextUnderIcon);
    }
    setFixedHeight(on ? 96 : 124);
    setProperty("compactRows", on);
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
    QVector<bool> collapsed = Ribbon::collapse(expandedWidths, collapsedWidths, pages->width());
    // A two-row grid group (SKETCH > CONSTRAINTS) needs the caption's height,
    // so a compact row shows it folded into its menu.
    if (compactRows) {
        int at = 0;
        for (const GroupView &view : groups) {
            if (view.tab != currentTab())
                continue;
            if (view.grid)
                collapsed[at] = true;
            ++at;
        }
    }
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
