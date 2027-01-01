#include "ribbon.h"
#include <QTimer>
#include "announce.h"
#include "responsive.h"
#include <QMouseEvent>
#include <QScopedValueRollback>
#include <QStylePainter>
#include <QToolTip>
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
#include "motionwidgets.h"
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
    auto stripColumn = new QVBoxLayout(stripWidget);
    stripColumn->setContentsMargins(4, 0, 0, 0);
    stripColumn->setSpacing(0);
    auto strip = new QHBoxLayout;
    strip->setSpacing(4);
    stripColumn->addLayout(strip, 1);
    // D-244 stage 6: the strip's actions sit in one box at the end of the
    // first line, or on a second line of their own when the first is too
    // narrow for them (wrapStrip), so Apply is never clipped.
    stripActions = new QWidget;
    stripActions->setObjectName("designDocumentActions");
    auto acts = new QHBoxLayout(stripActions);
    acts->setContentsMargins(0, 0, 0, 0);
    acts->setSpacing(4);
    stripSecondLine = new QHBoxLayout;
    stripSecondLine->setSpacing(4);
    stripColumn->addLayout(stripSecondLine, 1);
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
    auto textButton = [this, acts](const char *name, const QString &text, const QString &id, const QString &tip) {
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
        acts->addWidget(b);
        return b;
    };
    openDesign = textButton("ribbonOpenDesign", "Open design...", "design.open", "Open a design or a datafile that carries one");
    newDesign = textButton("ribbonNewDesign", "New design", "design.new", "Start a new, untitled design");
    openEmbedded = textButton("ribbonOpenEmbeddedDesign", "Open its design", "design.open_embedded",
                              "Open the design carried by the live model's datafile");
    acts->addStretch(0);
    // Row 2: the task row.
    auto taskWidget = new QWidget;
    taskWidget->setObjectName("designTaskRow");
    taskWidget->setAccessibleName("Design tasks");
    taskWidget->setFixedHeight(28);
    taskRow = taskWidget;
    auto top = new QHBoxLayout(taskWidget);
    top->setContentsMargins(0, 0, 0, 0);
    top->setSpacing(4);
    tabs = new TaskTabBar;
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
        if (user)
            Announce::say(tabs, name + " task");
        if (user && tabActivated)
            tabActivated(name);
    });
    tabs->setAccessibleName("Design tasks");
    underline = new SelectionIndicator(tabs, SelectionIndicator::Shape::Underline, "designTaskUnderline");
    top->addWidget(tabs);
    top->addStretch();
    tabs->linesChanged = [this] { updateHeights(); };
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
        acts->addWidget(control);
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
    acts->addWidget(cancelApply);
    finishHint = new QLabel("Finish sketch to apply");
    finishHint->setObjectName("ribbonFinishToApply");
    finishHint->setProperty("mutedText", true);
    finishHint->hide();
    acts->addWidget(finishHint);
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
    acts->addWidget(applyOpen);
    strip->addWidget(stripActions);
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
    menu->setToolTipsVisible(true);   // FIX-630: a folded group shows the guidance of its commands too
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
        control->setProperty("ribbonAction", id);   // FIX-492: found by the command it runs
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
        // D-252 S5: the underline moves and stretches to the tab's width
        // (finish colour on SKETCH) while the tabs fit on one line; a wrapped
        // row snaps. The command row crossfades with exit x0.7.
        int before = -1;
        for (int k = 0; k < tabs->count(); ++k)
            if (tabs->tabText(k) == shownTab)
                before = k;
        if (underline && before >= 0 && before != i && tabs->lines() == 1) {
            const bool sketch = tabs->property("hasSketchTab").toBool() && i == tabs->count() - 1;
            underline->tint = sketch ? Theme::tokens(Theme::current()).finish : Theme::tokens(Theme::current()).accent;
            underline->travelTo(underline->markRect(tabs->tabRect(before)), underline->markRect(tabs->tabRect(i)), tabs);
        }
        shownTab = name;
        for (int page = 0; page < model.size(); ++page)
            if (model[page].name == name && pages->currentIndex() != page) {
                Motion::crossfade(pages, [this, page] { pages->setCurrentIndex(page); }, Motion::Standard, true);
            }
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
    // D-244 stage 6: a new active document is announced once.
    if (!documentLabel->fullText().isEmpty() && documentLabel->fullText() != name && isVisible())
        Announce::say(documentLabel, "Design document " + name);
    documentLabel->setFullText(name, path.isEmpty() ? QString() : QDir::toNativeSeparators(path));
    // D-252 S15: a state change fades the chip's border and text (Standard).
    const auto setState = [this, &state, &tone] {
        stateLabel->setText(state);
        stateLabel->setAccessibleName("Design document state " + state);
        if (stateLabel->property("tone").toString() != tone) {
            stateLabel->setProperty("tone", tone);
            stateLabel->style()->unpolish(stateLabel);
            stateLabel->style()->polish(stateLabel);
        }
    };
    if (stateLabel->text() != state || stateLabel->property("tone").toString() != tone)
        Motion::crossfade(stateLabel, setState);
    else
        setState();
}

QString RibbonBar::documentName() const { return documentLabel->fullText(); }

void RibbonBar::setApplyState(const QString &state, const QString &tone)
{
    const auto setState = [this, &state, &tone] {
        applyStateLabel->setText(state);
        applyStateLabel->setAccessibleName("Design source binding " + state);
        if (applyStateLabel->property("tone").toString() != tone) {
            applyStateLabel->setProperty("tone", tone);
            applyStateLabel->style()->unpolish(applyStateLabel);
            applyStateLabel->style()->polish(applyStateLabel);
        }
    };
    if (applyStateLabel->text() != state || applyStateLabel->property("tone").toString() != tone)
        Motion::crossfade(applyStateLabel, setState);
    else
        setState();
    wrapStrip();
}

QString RibbonBar::applyState() const { return applyStateLabel->text(); }

void RibbonBar::setLiveRelation(const QString &text, const QString &detail, bool offerDesignFiles, bool offerEmbedded)
{
    relationLabel->setFullText(text, detail);
    openDesign->setVisible(offerDesignFiles);
    newDesign->setVisible(offerDesignFiles);
    openEmbedded->setVisible(offerEmbedded);
    wrapStrip();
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
    wrapStrip();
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
    // Text size changes (a style sheet font rule, a font change) resize the
    // strip and the tasks; measure again once the children have theirs.
    if ((event->type() == QEvent::FontChange || event->type() == QEvent::StyleChange) && !heightsPending) {
        heightsPending = true;
        QTimer::singleShot(0, this, [this] {
            heightsPending = false;
            wrapStrip();
            updateHeights();
        });
    }
    if (event->type() == QEvent::Show && window() != watchedWindow) {
        if (watchedWindow)
            watchedWindow->removeEventFilter(this);
        watchedWindow = window();
        watchedWindow->installEventFilter(this);
        setCompact(Responsive::shortWindow(watchedWindow, watchedWindow->height()));
    }
    return QWidget::event(event);
}

bool RibbonBar::eventFilter(QObject *object, QEvent *event)
{
    if (object == watchedWindow && event->type() == QEvent::Resize)
        setCompact(Responsive::shortWindow(watchedWindow, static_cast<QResizeEvent *>(event)->size().height()));
    return QWidget::eventFilter(object, event);
}

void RibbonBar::setCompact(bool on)
{
    if (on == compactRows)
        return;
    compactRows = on;
    pages->setFixedHeight(on ? 40 : 64);
    columnLayout->setContentsMargins(4, 0, 4, on ? 0 : 2);
    for (const GroupView &view : groups) {
        if (view.label)
            view.label->setVisible(!on);
        view.collapsed->setToolButtonStyle(on ? Qt::ToolButtonTextBesideIcon : Qt::ToolButtonTextUnderIcon);
    }
    setProperty("compactRows", on);
    updateHeights();
    relayout();
}

int RibbonBar::taskLines() const { return tabs->lines(); }

void RibbonBar::updateHeights()
{
    // At the usual text size the rows keep their D-244 heights (strip 30, or
    // 28 compact; task row 28; command row 64, or 40 compact), so the ribbon
    // is 124 or 96 px. Larger text makes the strip's lines and the task
    // lines as tall as what they show; nothing is clipped vertically.
    int content = 0;
    for (QWidget *w : {static_cast<QWidget *>(documentLabel), static_cast<QWidget *>(stateLabel),
                       static_cast<QWidget *>(applyStateLabel), stripActions})
        if (w && !w->isHidden())
            content = qMax(content, w->sizeHint().height());
    const int stripLine = qMax(compactRows ? 28 : 30, content);
    const int stripLines = stripTwoLines ? 2 : 1;
    const int lines = tabs->lines();
    const int taskLine = qMax(28, tabs->lineHeight());
    stripRow->setFixedHeight(stripLine * stripLines);
    taskRow->setFixedHeight(taskLine * lines);
    if (lines > 1)
        tabs->setFixedHeight(tabs->lineHeight() * lines);
    else {
        tabs->setMinimumHeight(0);
        tabs->setMaximumHeight(QWIDGETSIZE_MAX);
    }
    setFixedHeight(stripLine * stripLines + taskLine * lines + (compactRows ? 40 + 0 : 64 + 2));
    setProperty("taskLines", lines);
    setProperty("stripLines", stripLines);
}

void RibbonBar::wrapStrip()
{
    // The first line needs the state chips, a few letters of the name and of
    // the live model's relation (both elide), and the actions box whole.
    auto shown = [](QWidget *w) { return w && !w->isHidden() ? w->sizeHint().width() : 0; };
    const int spacing = stripLayout->spacing();
    const int reserve = qMin(documentLabel->sizeHint().width(), 120) + (relationLabel->fullText().isEmpty() ? 0 : 48);
    const int needed = reserve + shown(stateLabel) + shown(applyStateLabel) + stripActions->sizeHint().width() + 4 * spacing;
    const int available = stripRow->width() - stripRow->contentsMargins().left() - 4;
    const bool wrap = available > 0 && needed > available;
    if (wrap == stripTwoLines)
        return;
    stripTwoLines = wrap;
    if (wrap) {
        stripLayout->removeWidget(stripActions);
        stripSecondLine->addStretch(1);
        stripSecondLine->addWidget(stripActions);
    } else {
        stripSecondLine->removeWidget(stripActions);
        while (QLayoutItem *item = stripSecondLine->takeAt(0))
            delete item;
        stripLayout->addWidget(stripActions);
    }
    updateHeights();
}

void RibbonBar::relayout()
{
    wrapStrip();
    QVector<int> expandedWidths;
    QVector<int> collapsedWidths;
    QVector<int> first;
    for (const GroupView &view : groups) {
        if (view.tab != currentTab())
            continue;
        // D-259: the CAD groups fold first, keeping MODIFY, ASSIGN, CONSTRUCT and INSPECT on the ribbon.
        if (view.tab == "DESIGN" && (view.name == "INSERT" || view.name == "SHAPE"))
            first.append(int(expandedWidths.size()));
        expandedWidths.append(view.expanded->sizeHint().width());
        collapsedWidths.append(view.collapsed->sizeHint().width());
    }
    QVector<bool> collapsed = Ribbon::collapse(expandedWidths, collapsedWidths, pages->width(), first);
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

// D-244 stage 6 ------------------------------------------------------------

TaskTabBar::TaskTabBar(QWidget *parent) : QTabBar(parent)
{
    // No scroll arrows and no elision: a task is either whole on its line
    // or on the next one.
    setUsesScrollButtons(false);
    setElideMode(Qt::ElideNone);
    setMouseTracking(true);
}

int TaskTabBar::lineHeight() const
{
    int height = 0;
    for (int i = 0; i < count(); ++i)
        height = qMax(height, tabSizeHint(i).height());
    return height > 0 ? height : QTabBar::sizeHint().height();
}

QVector<QRect> TaskTabBar::layoutFor(int width, int *lines) const
{
    QVector<int> widths;
    for (int i = 0; i < count(); ++i)
        widths.append(tabSizeHint(i).width());
    const QVector<int> rows = Responsive::flowRows(widths, width, 0);
    const int height = lineHeight();
    QVector<QRect> out;
    int x = 0, row = 0;
    for (int i = 0; i < widths.size(); ++i) {
        if (rows[i] != row) {
            row = rows[i];
            x = 0;
        }
        out.append(QRect(x, row * height, widths[i], height));
        x += widths[i];
    }
    if (lines)
        *lines = rows.isEmpty() ? 1 : rows.last() + 1;
    return out;
}

int TaskTabBar::linesFor(int width) const
{
    int lines = 1;
    layoutFor(width, &lines);
    return lines;
}

QRect TaskTabBar::taskRect(int index) const
{
    if (index < 0 || index >= count())
        return {};
    return rects.isEmpty() ? tabRect(index) : rects.value(index);
}

int TaskTabBar::taskAt(const QPoint &pos) const
{
    if (rects.isEmpty())
        return tabAt(pos);
    for (int i = 0; i < rects.size(); ++i)
        if (rects[i].contains(pos))
            return i;
    return -1;
}

QSize TaskTabBar::minimumSizeHint() const
{
    // The widest task; narrower rows wrap the rest.
    int width = 0;
    for (int i = 0; i < count(); ++i)
        width = qMax(width, tabSizeHint(i).width());
    return QSize(width, lineHeight());
}

void TaskTabBar::rewrap()
{
    int lines = 1;
    const QVector<QRect> next = layoutFor(width(), &lines);
    const int before = lineCount, beforeHeight = measuredHeight;
    if (lines > 1)
        rects = next;
    else
        rects.clear();
    lineCount = lines;
    measuredHeight = lineHeight();
    update();
    if ((lines != before || measuredHeight != beforeHeight) && linesChanged)
        linesChanged();
}

void TaskTabBar::resizeEvent(QResizeEvent *event)
{
    QTabBar::resizeEvent(event);
    rewrap();
}

void TaskTabBar::tabLayoutChange()
{
    QTabBar::tabLayoutChange();
    rewrap();
}

void TaskTabBar::paintEvent(QPaintEvent *event)
{
    if (rects.isEmpty()) {
        QTabBar::paintEvent(event);
        return;
    }
    QStylePainter painter(this);
    auto draw = [&](int i) {
        QStyleOptionTab option;
        initStyleOption(&option, i);
        option.rect = rects.value(i);
        option.state &= ~QStyle::State_MouseOver;
        if (i == hovered)
            option.state |= QStyle::State_MouseOver;
        painter.drawControl(QStyle::CE_TabBarTab, option);
    };
    for (int i = 0; i < count(); ++i)
        if (i != currentIndex())
            draw(i);
    if (currentIndex() >= 0)
        draw(currentIndex());
}

void TaskTabBar::mousePressEvent(QMouseEvent *event)
{
    if (rects.isEmpty()) {
        QTabBar::mousePressEvent(event);
        return;
    }
    if (event->button() != Qt::LeftButton) {
        event->ignore();
        return;
    }
    const int index = taskAt(event->position().toPoint());
    if (index >= 0 && isTabEnabled(index)) {
        setCurrentIndex(index);
        emit tabBarClicked(index);
    }
    event->accept();
}

void TaskTabBar::mouseMoveEvent(QMouseEvent *event)
{
    if (rects.isEmpty()) {
        QTabBar::mouseMoveEvent(event);
        return;
    }
    const int index = taskAt(event->position().toPoint());
    if (index != hovered) {
        hovered = index;
        update();
    }
    event->accept();
}

void TaskTabBar::mouseReleaseEvent(QMouseEvent *event)
{
    if (rects.isEmpty())
        QTabBar::mouseReleaseEvent(event);
    else
        event->accept();
}

bool TaskTabBar::event(QEvent *event)
{
    if (!rects.isEmpty()) {
        if (event->type() == QEvent::Leave && hovered >= 0) {
            hovered = -1;
            update();
        }
        if (event->type() == QEvent::ToolTip) {
            const auto help = static_cast<QHelpEvent *>(event);
            const int index = taskAt(help->pos());
            if (index >= 0 && !tabToolTip(index).isEmpty())
                QToolTip::showText(help->globalPos(), tabToolTip(index), this);
            else
                QToolTip::hideText();
            return true;
        }
    }
    return QTabBar::event(event);
}
