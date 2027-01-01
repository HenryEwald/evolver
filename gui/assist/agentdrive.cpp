#include "assist/agentdrive.h"
#include "../commandhistory.h"
#include "actions.h"
#include "assist/agentoverlay.h"
#include "assist/chatqueue.h"
#include "assist/ghostpointer.h"
#include "assist/uiinventory.h"
#include "engine.h"
#include "help/controlhelp.h"
#include "help/controllocator.h"
#include "shell.h"
#include "settings/settingrow.h"
#include "settings/settingsstore.h"
#include <QAbstractButton>
#include <QAbstractItemView>
#include <QAbstractSpinBox>
#include <QAction>
#include <QApplication>
#include <QAbstractSlider>
#include <QCheckBox>
#include <QComboBox>
#include <QCursor>
#include <QDialog>
#include <QDir>
#include <QDoubleSpinBox>
#include <QFile>
#include <QElapsedTimer>
#include <QFileInfo>
#include <QFileDialog>
#include <QFileSystemModel>
#include <QItemSelectionModel>
#include <QJsonDocument>
#include <QJsonArray>
#include <QKeyEvent>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMenuBar>
#include <QMouseEvent>
#include <QPlainTextEdit>
#include <QPointer>
#include <QPushButton>
#include <QRadioButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QSet>
#include <QStyle>
#include <QStyleOptionButton>
#include <QSpinBox>
#include <QTabBar>
#include <QTabWidget>
#include <QTextDocumentFragment>
#include <QTextStream>
#include <QTimer>
#include <QToolButton>
#include <QTreeView>
#include <QUndoStack>
#include <QWindow>
#ifdef Q_OS_WIN
#include <qt_windows.h>
#endif
#include <cmath>

namespace Assist {
namespace {

constexpr int MacroIdleMs = 60000;

// U2: keys the agent itself sends (dismiss's Escape, typed text) are not the
// user's Esc that stops a plan.
int agentKeyDepth = 0;

// One per Shell, found by object name (the project avoids Q_OBJECT).
class Drive : public QObject
{
public:
    explicit Drive(Shell &shell) : QObject(&shell), shell(shell)
    {
        setObjectName("agentDrive");
        idle.setSingleShot(true);
        idle.setInterval(MacroIdleMs);
        QObject::connect(&idle, &QTimer::timeout, this, [this] { endMacro(); });
        qApp->installEventFilter(this);
    }

    bool eventFilter(QObject *, QEvent *e) override
    {
        if (e->type() != QEvent::KeyPress || static_cast<QKeyEvent *>(e)->key() != Qt::Key_Escape || !active() ||
            agentKeyDepth > 0) return false;
        stop("The user pressed Esc and stopped the plan.");
        return true;
    }

    bool active() const { return !macroPlan.isEmpty() || (pointer && pointer->travelling()); }

    GhostPointer *ghost(QWidget *window)
    {
        if (!pointer) pointer = new GhostPointer(window);
        return pointer;
    }

    // Opens the plan's macro before its first Design operation.
    void beginMacro(const QString &planId)
    {
        if (planId.isEmpty() || macroPlan == planId) return;
        endMacro();
        const Plan *plan = shell.chat ? shell.chat->plans.find(planId) : nullptr;
        shell.designUndo.beginMacro("Agent: " + (plan ? plan->title : planId));
        macroPlan = planId;
        macroStart = shell.designUndo.index();
        idle.start();
    }

    void endMacro()
    {
        idle.stop();
        if (macroPlan.isEmpty()) return;
        macroPlan.clear();
        shell.designUndo.endMacro();
    }

    // After a step: the plan's last ui_act step ends its macro.
    void stepDone(const QString &planId)
    {
        if (planId.isEmpty()) return;
        const int done = ++stepsRun[planId];
        int steps = 0;
        if (const Plan *plan = shell.chat ? shell.chat->plans.find(planId) : nullptr)
            for (const auto &item : plan->items) steps += item.call.tool == "ui_act";
        if (macroPlan == planId) {
            if (done >= steps) endMacro();
            else idle.start();
        }
    }

    void stop(const QString &why)
    {
        ++scheduledStep;
        if (pointer) pointer->stop();
        const QString plan = macroPlan.isEmpty() ? runningPlan : macroPlan;
        if (!plan.isEmpty()) stopped.insert(plan);
        if (!macroPlan.isEmpty()) {
            endMacro();
            shell.designUndo.undo();
        }
        if (auto done = std::move(waiting)) {
            waiting = nullptr;
            done({{"error", why}});
        }
    }

    Shell &shell;
    QPointer<GhostPointer> pointer;
    QString macroPlan, runningPlan;
    int macroStart = 0;
    QTimer idle;
    QHash<QString, int> stepsRun;
    QSet<QString> stopped;
    std::function<void(QJsonObject)> waiting;   // the step whose pointer is travelling
    quint64 scheduledStep = 0;
};

Drive &drive(Shell &shell)
{
    if (auto *d = shell.findChild<QObject *>("agentDrive", Qt::FindDirectChildrenOnly)) return *static_cast<Drive *>(d);
    return *new Drive(shell);
}

QString valueText(const QJsonValue &v)
{
    if (v.isString()) return v.toString();
    if (v.isBool()) return v.toBool() ? "true" : "false";
    if (v.isDouble()) return QString::number(v.toDouble(), 'g', 17);
    return {};
}

bool workspaceOf(const QString &name, Shell::Workspace *ws)
{
    const QString w = name.startsWith("workspace.") ? name.mid(10) : name;
    if (w == "evolve") *ws = Shell::Workspace::Evolve;
    else if (w == "design") *ws = Shell::Workspace::Design;
    else if (w == "editor") *ws = Shell::Workspace::Editor;
    else return false;
    return true;
}

QString disabledWhy(QWidget *w)
{
    const QString tip = QTextDocumentFragment::fromHtml(w->toolTip()).toPlainText().trimmed();
    return tip.isEmpty() ? QString("it is disabled") : "it is disabled: " + tip;
}

// What the engine or the application state lacks for the command; else empty.
QString commandWhy(Shell &shell, const QString &id)
{
    const auto *spec = Actions::find(id);
    return spec ? Actions::availability(*spec, shell.publishedValues(), shell.haveEngineState()).explanation : QString();
}

QString disabledWhy(Shell &shell, const Help::Entry *e, QWidget *w)
{
    const QString why = e ? commandWhy(shell, e->object) : QString();
    return why.isEmpty() ? disabledWhy(w) : "it is disabled: " + why;
}

// FIX-499: why a menu item cannot be chosen; empty when it can.
QString menuWhy(Shell &shell, const Help::Entry &e, QAction *item)
{
    auto *block = Help::menuBlock(item);
    if (!block) return {};
    const QString path = Help::menuPathOf(block);
    if (!block->isVisible()) return path + " is hidden";
    if (block == item) {
        for (const QString &id : {e.object, item->property("navigationId").toString(), item->property("contextId").toString()})
            if (const QString why = commandWhy(shell, id); !why.isEmpty()) return "it is disabled: " + why;
        // Without a tooltip of its own an action returns its text.
        const QString tip = QTextDocumentFragment::fromHtml(item->toolTip()).toPlainText().trimmed();
        if (!tip.isEmpty() && QString(tip).remove('.') != QString(item->text()).remove('&').remove('.')) return "it is disabled: " + tip;
    }
    return path + " is disabled";
}

QString plainLabel(const QAbstractButton &button)
{
    return QString(button.text()).remove('&').trimmed();
}

// FIX-502: selecting a radio button needs no value. A given one must name this
// button: another choice of the group has its own id, which the lesson and
// consent checks must see.
QString radioProblem(const QRadioButton &radio, const QJsonValue &value)
{
    const QString text = valueText(value);
    if (text.isEmpty() || text == "true" || text.compare(plainLabel(radio), Qt::CaseInsensitive) == 0) return {};
    return QString("this control selects \"%1\", not \"%2\"; use the id of the other choice").arg(plainLabel(radio), text);
}

// A choice can rebuild its panel: the button to read back is then the new one.
QRadioButton *currentRadio(Shell &shell, const QPointer<QRadioButton> &radio, const QString &name)
{
    if (radio && radio->isVisible()) return radio;
    if (!name.isEmpty())
        for (auto *other : shell.findChildren<QRadioButton *>(name))
            if (other->isVisible()) return other;
    return nullptr;
}

QString widgetName(const QWidget *widget)
{
    if (!widget) return {};
    return widget->objectName().isEmpty() ? QString::fromLatin1(widget->metaObject()->className()) : widget->objectName();
}

// Real input works in the target window's own coordinates, so a test
// window off every screen (-4000,-4000) needs no screen mapping.
QPoint inWindow(QWidget *widget, const QPoint &point)
{
    return widget->isWindow() ? point : widget->mapTo(widget->window(),point);
}

// Clip to ancestor bounds. Sibling occlusion is decided by the hit test.
QRect visibleRect(QWidget *widget)
{
    QRect result(inWindow(widget,QPoint()),widget->size());
    for (auto *parent=widget; !parent->isWindow() && parent->parentWidget();) {
        parent=parent->parentWidget();
        result=result.intersected(QRect(inWindow(parent,QPoint()),parent->size()));
    }
    return result;
}

int tabIndex(const QTabBar &bar, const QString &text)
{
    for (int i=0; i<bar.count(); ++i)
        if (QString(bar.tabText(i)).remove('&').compare(text,Qt::CaseInsensitive)==0) return i;
    return -1;
}

QTabBar *tabBar(QWidget *widget)
{
    if (auto *tabs=qobject_cast<QTabWidget *>(widget)) return tabs->tabBar();
    return qobject_cast<QTabBar *>(widget);
}

// The first item, depth first, whose display text in any column matches.
QModelIndex viewItem(const QAbstractItemView &view, const QString &text)
{
    const auto *model=view.model();
    if (!model) return {};
    QModelIndex folded;
    QList<QModelIndex> parents{view.rootIndex()};
    while (!parents.isEmpty()) {
        const auto parent=parents.takeFirst();
        for (int row=0; row<model->rowCount(parent); ++row)
            for (int column=0; column<model->columnCount(parent); ++column) {
                const auto index=model->index(row,column,parent);
                const auto shown=index.data(Qt::DisplayRole).toString().remove('&').trimmed();
                if (shown==text) return index;
                if (!folded.isValid() && shown.compare(text,Qt::CaseInsensitive)==0) folded=index;
                if (column==0 && model->hasChildren(index)) parents.append(index);
            }
    }
    return folded;
}

QRect realTarget(QWidget *widget, const QString &action, const QJsonValue &value, QAction *menuAction=nullptr)
{
    if (menuAction) {
        QRect rect;
        if (auto *menu=qobject_cast<QMenu *>(widget)) rect=menu->actionGeometry(menuAction);
        if (auto *menu=qobject_cast<QMenuBar *>(widget)) rect=menu->actionGeometry(menuAction);
        return visibleRect(widget).intersected(QRect(inWindow(widget,rect.topLeft()),rect.size()));
    }
    if (action=="select") {
        if (auto *bar=tabBar(widget)) {
            const auto rect=bar->tabRect(tabIndex(*bar,valueText(value)));
            return visibleRect(bar).intersected(QRect(inWindow(bar,rect.topLeft()),rect.size()));
        }
    }
    // A check box or radio button accepts a click only on its indicator and
    // label (hitButton); a form row stretches it, so its centre can miss.
    auto *check=qobject_cast<QCheckBox *>(widget);
    auto *radio=qobject_cast<QRadioButton *>(widget);
    if (check || radio) {
        auto *button=static_cast<QAbstractButton *>(widget);
        QStyleOptionButton option;
        option.initFrom(button);
        option.text=button->text();
        option.icon=button->icon();
        option.iconSize=button->iconSize();
        const QRect rect=button->style()->subElementRect(check ? QStyle::SE_CheckBoxClickRect : QStyle::SE_RadioButtonClickRect,
                                                         &option,button);
        if (!rect.isEmpty()) return visibleRect(widget).intersected(QRect(inWindow(widget,rect.topLeft()),rect.size()));
    }
    return visibleRect(widget);
}

bool ownsForeground(const QWidget *window)
{
    if (!window->isVisible() || window->isMinimized()) return false;
#ifdef Q_OS_WIN
    DWORD process=0;
    GetWindowThreadProcessId(GetForegroundWindow(),&process);
    if (process!=GetCurrentProcessId()) return false;
#endif
    return window->isActiveWindow() || window==QApplication::activePopupWidget();
}

QString realInputBlock(QWidget *window, bool unattended)
{
    if (!unattended) return ownsForeground(window) ? QString() : QString("window_not_active");
    if (!window->isVisible() || window->isMinimized()) return "target_not_visible";
    auto owns=[window](QWidget *blocker) {
        auto *owner = window;
        while (owner && owner!=blocker) owner=owner->parentWidget();
        return owner!=nullptr;
    };
    // A click outside a popup closes it and reaches the target, as on the
    // desktop. A filename completer is the usual case in Qt file pickers.
    while (auto *popup=QApplication::activePopupWidget()) {
        if (owns(popup)) break;
        popup->close();
        if (QApplication::activePopupWidget()==popup) return "window_blocked";
    }
    if (auto *modal=QApplication::activeModalWidget(); modal && !owns(modal)) return "window_blocked";
    return {};
}

// point is in window's coordinates. The window's visibleRegion() had a hole
// under the Design command dialog, which lies over the OpenGL viewport, so
// its OK and Cancel were refused (2026-12-11, DPR 1.5); childAt finds them.
QWidget *inputHit(QWidget *window, const QPoint &point, bool unattended)
{
    if (!unattended) return QApplication::widgetAt(window->mapToGlobal(point));
    if (!window->rect().contains(point)) return nullptr;
    if (auto *child=window->childAt(point)) return child;
    return window;
}

// scene is in the coordinates of widget's window.
void sendClick(QWidget *widget, const QPoint &scene)
{
    const QPointer<QWidget> receiver(widget);
    const QPoint local=widget->mapFrom(widget->window(),scene), global=widget->window()->mapToGlobal(scene);
    QMouseEvent press(QEvent::MouseButtonPress,local,scene,global,Qt::LeftButton,Qt::LeftButton,Qt::NoModifier);
    QCoreApplication::sendEvent(widget,&press);
    if (!receiver) return;
    QMouseEvent release(QEvent::MouseButtonRelease,local,scene,global,Qt::LeftButton,Qt::NoButton,Qt::NoModifier);
    QCoreApplication::sendEvent(receiver,&release);
}

void sendKey(const QPointer<QWidget> &widget, int key, Qt::KeyboardModifiers modifiers={}, const QString &text={})
{
    if (!widget) return;
    struct Depth { Depth() { ++agentKeyDepth; } ~Depth() { --agentKeyDepth; } } depth;
    QKeyEvent press(QEvent::KeyPress,key,modifiers,text);
    QCoreApplication::sendEvent(widget,&press);
    if (!widget) return;
    QKeyEvent release(QEvent::KeyRelease,key,modifiers,text);
    QCoreApplication::sendEvent(widget,&release);
}

struct UiState {
    qint64 revision;
    qsizetype history;
    int undo, workspace;
    QWidget *focus;
    QSet<QWidget *> windows;
    QHash<QWidget *, QVariantList> values;
};

UiState observe(const Shell &shell)
{
    UiState state{shell.engine ? qint64(shell.engine->stateRevision) : -1,
                  shell.historyRecords.size(),shell.designUndo.index(),int(shell.workspace()),QApplication::focusWidget(),{},{}};
    for (auto *window : QApplication::topLevelWidgets()) {
        if (!window->isVisible()) continue;
        state.windows.insert(window);
        for (auto *child : window->findChildren<QWidget *>()) {
            if (!child->isVisible() || child->objectName()=="agentGhostPointer") continue;
            auto &value=state.values[child];
            value={child->isEnabled(),child->property("text"),child->property("checked"),child->property("value"),
                   child->property("currentIndex"),child->property("plainText")};
        }
    }
    return state;
}

// A popup or modal window opened since the press began, as effect.opened.
QJsonObject openedWindow(const QPointer<QWidget> &popupBefore, const QPointer<QWidget> &modalBefore)
{
    QWidget *popup=QApplication::activePopupWidget(), *modal=QApplication::activeModalWidget();
    QWidget *shown=popup && popup!=popupBefore ? popup : modal && modal!=modalBefore ? modal : nullptr;
    if (!shown) return {};
    return {{"kind",shown==popup ? "popup" : "modal"},{"object_path",widgetPath(*shown)},
            {"class",QString::fromLatin1(shown->metaObject()->className())}};
}

// A refused real input names the popup or modal window in the way, which may
// have opened after the press that caused it replied (a dialog that follows a
// file picker opens only once the picker's event loop returns).
QJsonObject blockedError(const QString &error)
{
    QJsonObject reply{{"error",error}};
    if (error!="window_blocked") return reply;
    QWidget *popup=QApplication::activePopupWidget();
    QWidget *open=popup ? popup : QApplication::activeModalWidget();
    if (open)
        reply["blocked_by"]=QJsonObject{{"kind",popup ? "popup" : "modal"},{"object_path",widgetPath(*open)},
                                        {"class",QString::fromLatin1(open->metaObject()->className())}};
    return reply;
}

// Sends Escape to the open popup, or else the active modal window, as a
// user would; returns {dismissed, value} or {error}.
QJsonObject dismissOpen()
{
    QWidget *popup=QApplication::activePopupWidget();
    QWidget *open=popup ? popup : QApplication::activeModalWidget();
    if (!open) return {{"error","nothing_to_dismiss"}};
    const QJsonObject shown{{"kind",popup ? "popup" : "modal"},{"object_path",widgetPath(*open)},
                            {"class",QString::fromLatin1(open->metaObject()->className())}};
    const QPointer<QWidget> guard(open);
    auto *focus=open->focusWidget();
    sendKey(focus && open->isAncestorOf(focus) ? focus : open,Qt::Key_Escape);
    if (guard && guard->isVisible()) return {{"error","dismiss_refused"},{"dismissed",shown}};
    return {{"dismissed",shown},{"value",true}};
}

// opened, when set, receives the result as soon as the press opens a QMenu
// or modal QDialog whose exec() would otherwise hold the call until it closes.
QJsonObject realOperate(Shell &shell, QWidget *widget, const QString &action, const QJsonValue &value,
                        bool unattended,QAction *menuAction=nullptr,
                        const std::function<void(const QJsonObject &)> &opened={})
{
    auto *bar=action=="select" ? tabBar(widget) : nullptr;
    const auto text=valueText(value);
    const int tab=bar ? tabIndex(*bar,text) : -1;
    if (bar && tab<0) return {{"error","no tab named " + text}};
    auto *target=bar ? static_cast<QWidget *>(bar) : widget;
    // A user scrolls a panel to reach a control below its fold; do the same
    // before aiming, so the control is not refused as target_not_visible.
    bool scrolled=false;
    for (auto *parent=target->parentWidget(); parent && !parent->isWindow(); parent=parent->parentWidget()) {
        auto *area=qobject_cast<QScrollArea *>(parent);
        if (!area || !area->widget() || !area->widget()->isAncestorOf(target)) continue;
        const int x=area->horizontalScrollBar()->value(), y=area->verticalScrollBar()->value();
        area->ensureWidgetVisible(target,8,8);
        scrolled|=x!=area->horizontalScrollBar()->value() || y!=area->verticalScrollBar()->value();
    }
    if (scrolled) target->window()->update();
    const QRect rect=realTarget(widget,action,value,menuAction);
    if (rect.isEmpty()) return {{"error","target_not_visible"}};
    auto covered=[](QWidget *hit,const QPoint &point,QWidget *window) {
        if (hit) return QJsonObject{{"error","covered"},{"covered_by",widgetName(hit)}};
        // Nothing of the window lies under the point: the control is outside
        // the window or its visible region, not behind another widget. Both
        // are in the window's own coordinates.
        return QJsonObject{{"error","target_outside_window"},
                           {"point",QJsonArray{point.x(),point.y()}},
                           {"window_rect",QJsonArray{0,0,window->width(),window->height()}}};
    };
    auto within=[](QWidget *root,QWidget *hit) {
        return hit && (hit==root || root->isAncestorOf(hit) || hit==root->focusProxy());
    };
    auto *hit=inputHit(target->window(),rect.center(),unattended);
    if (!within(target,hit)) return covered(hit,rect.center(),target->window());
    const auto hint=target->sizeHint();
    const bool small=rect.width()<16 || rect.height()<16 ||
                     (!bar && !menuAction && !qobject_cast<QAbstractItemView *>(widget) && (rect.width()*2<hint.width() || rect.height()*2<hint.height()));
    const auto before=observe(shell);
    QJsonObject result;
    if (scrolled) result["scrolled"]=true;
    QJsonArray signalsSeen;
    QObject connections;
    const auto guard=QPointer<QWidget>(widget);
    auto signal=[&](const char *name) { signalsSeen.append(QLatin1String(name)); };
    auto *button=qobject_cast<QAbstractButton *>(widget);
    auto *combo=qobject_cast<QComboBox *>(widget);
    auto *spin=qobject_cast<QAbstractSpinBox *>(widget);
    auto *line=qobject_cast<QLineEdit *>(widget);
    auto *plain=qobject_cast<QPlainTextEdit *>(widget);
    auto *slider=qobject_cast<QAbstractSlider *>(widget);
    auto *view=qobject_cast<QAbstractItemView *>(widget);
    if (view && view->selectionModel())
        QObject::connect(view->selectionModel(),&QItemSelectionModel::currentChanged,&connections,[&] { signal("currentChanged"); });
    if (menuAction) QObject::connect(menuAction,&QAction::triggered,&connections,[&] { signal("triggered"); });
    if (button) {
        QObject::connect(button,&QAbstractButton::clicked,&connections,[&] { signal("clicked"); });
        if (auto *tool=qobject_cast<QToolButton *>(button); tool && tool->defaultAction())
            QObject::connect(tool->defaultAction(),&QAction::triggered,&connections,[&] { signal("triggered"); });
    }
    if (combo) QObject::connect(combo,&QComboBox::currentIndexChanged,&connections,[&] { signal("currentIndexChanged"); });
    if (bar) QObject::connect(bar,&QTabBar::currentChanged,&connections,[&] { signal("currentIndexChanged"); });
    if (auto *integer=qobject_cast<QSpinBox *>(spin))
        QObject::connect(integer,&QSpinBox::valueChanged,&connections,[&] { signal("valueChanged"); });
    if (auto *number=qobject_cast<QDoubleSpinBox *>(spin))
        QObject::connect(number,&QDoubleSpinBox::valueChanged,&connections,[&] { signal("valueChanged"); });

    const QPointer<QWidget> popupBefore=QApplication::activePopupWidget(), modalBefore=QApplication::activeModalWidget();
    QJsonObject openedNow;
    auto press=[&] {
        // Timers run inside a QMenu or QDialog exec() loop, so this watch sees
        // the new window while sendClick is still inside the press.
        QTimer watch;
        watch.setInterval(25);
        QObject::connect(&watch,&QTimer::timeout,[&] {
            const auto shown=openedWindow(popupBefore,modalBefore);
            if (shown.isEmpty()) return;
            watch.stop();
            openedNow=shown;
            QJsonObject early{{"effect",QJsonObject{{"opened",shown},{"windows_changed",true},{"signals",signalsSeen}}}};
            if (small) { early["warning"]="small_target"; early["warnings"]=QJsonArray{"small_target"}; }
            opened(early);
        });
        if (opened) watch.start();
        sendClick(hit,rect.center());
    };
    if (action=="trigger" || action=="go_to_workspace" || bar) {
        press();
        if (bar && guard) result["value"]=QString(bar->tabText(bar->currentIndex())).remove('&');
    } else if (action=="toggle" && button && button->isCheckable()) {
        const bool wanted=value.isBool() ? value.toBool() : !button->isChecked();
        if (button->isChecked()!=wanted) press();
        if (guard) result["value"]=button->isChecked();
    } else if (action=="set" && (line || spin || plain)) {
        if ((!value.isString() && text.isEmpty()) ||
            (line && line->isReadOnly()) || (spin && spin->isReadOnly()) || (plain && plain->isReadOnly()))
            return {{"error","set requires a value and an editable control"}};
        // Let the tester check the filename and use the dialog's Open or
        // Save button. Return can be consumed by the filename completer.
        const bool fileName = unattended && line && line->objectName()=="fileNameEdit" &&
                              qobject_cast<QFileDialog *>(line->window());
        const QPointer<QWidget> editor=spin ? spin->findChild<QLineEdit *>() : widget;
        sendClick(hit,rect.center());
        sendKey(editor,Qt::Key_A,Qt::ControlModifier,"a");
        if (text.isEmpty()) sendKey(editor,Qt::Key_Backspace);
        else for (const auto ch : text) {
            if (ch=='\n') sendKey(editor,Qt::Key_Return,{},"\r");
            else sendKey(editor,ch.toUpper().unicode(),{},QString(ch));
        }
        // In a dialog Return presses the default button and closes it before the
        // other fields are set; Tab commits the field as a user moving on would.
        bool dialogField = false;
        for (QWidget *w = editor; w && !dialogField; w = w->parentWidget())
            dialogField = w->objectName() == "commandDialog" || (qobject_cast<QDialog *>(w) && !qobject_cast<QFileDialog *>(w));
        if (!plain && !fileName) {
            if (dialogField) sendKey(editor,Qt::Key_Tab,{},"\t");
            else sendKey(editor,Qt::Key_Return,{},"\r");
        }
        if (guard) result["value"]=spin ? QJsonValue::fromVariant(widget->property("value")) :
            QJsonValue(line ? line->text() : plain->toPlainText());
    } else if (action=="set" && slider) {
        bool ok=false;
        const int desired=text.toInt(&ok);
        if (!ok || desired<slider->minimum() || desired>slider->maximum() ||
            qAbs(qint64(desired)-slider->value())>1000 || slider->singleStep()!=1)
            return {{"error","slider value is outside the range of keyboard adjustment"}};
        const auto direction=desired>slider->value() ? Qt::Key_Up : Qt::Key_Down;
        const int count=int(qAbs(qint64(desired)-slider->value()));
        for (int i=0;i<count;++i) sendKey(guard,direction);
        if (guard) result["value"]=slider->value();
    } else if (action=="select" && combo) {
        int index=combo->findText(text,Qt::MatchFixedString);
        if (index<0) index=combo->findData(text);
        if (index<0) {
            QStringList items;
            for (int i=0;i<combo->count() && items.size()<20;++i) items.append(combo->itemText(i));
            return {{"error","no item named " + text},{"items",QJsonArray::fromStringList(items)}};
        }
        sendClick(hit,rect.center());
        if (!guard) return {{"error","target_went_away"}};
        auto *view=combo->view();
        if (!view->isVisible()) return {{"error","popup_not_visible"}};
        const auto item=view->model()->index(index,combo->modelColumn(),combo->rootModelIndex());
        view->scrollTo(item);
        auto *viewport=view->viewport();
        const QRect area=view->visualRect(item).intersected(viewport->rect());
        if (area.isEmpty()) return {{"error","item_not_visible"}};
        const QPoint point=inWindow(viewport,area.center());
        auto *itemHit=inputHit(viewport->window(),point,unattended);
        if (!within(viewport,itemHit)) return covered(itemHit,point,viewport->window());
        sendClick(itemHit,point);
        if (guard) result["value"]=combo->currentText();
    } else if (auto *radio=qobject_cast<QRadioButton *>(widget); action=="select" && radio) {
        if (const auto problem=radioProblem(*radio,value); !problem.isEmpty()) return {{"error",problem}};
        const QString name=radio->objectName();
        const QPointer<QRadioButton> pressed(radio);
        if (!radio->isChecked()) press();
        if (auto *now=currentRadio(shell,pressed,name)) {
            if (!now->isChecked()) return {{"error",plainLabel(*now)+" reads back not selected"}};
            result["value"]=plainLabel(*now);
        }
    } else if (action=="select" && view) {
        // A list or tree row: open its folded parents, scroll it into view and
        // click it, as a user would.
        const auto item=viewItem(*view,text);
        if (!item.isValid()) {
            QStringList items;
            for (int row=0; view->model() && row<view->model()->rowCount(view->rootIndex()) && items.size()<20; ++row)
                items << view->model()->index(row,0,view->rootIndex()).data(Qt::DisplayRole).toString();
            return {{"error","no item named " + text},{"items",QJsonArray::fromStringList(items)}};
        }
        if (auto *tree=qobject_cast<QTreeView *>(view))
            for (auto parent=item.parent(); parent.isValid() && parent!=view->rootIndex(); parent=parent.parent())
                tree->expand(parent);
        view->scrollTo(item);
        auto *viewport=view->viewport();
        const QRect area=view->visualRect(item).intersected(viewport->rect());
        if (area.isEmpty()) return {{"error","item_not_visible"}};
        const QPoint point=inWindow(viewport,area.center());
        auto *itemHit=inputHit(viewport->window(),point,unattended);
        if (!within(viewport,itemHit)) return covered(itemHit,point,viewport->window());
        sendClick(itemHit,point);
        if (guard) result["value"]=view->currentIndex().data(Qt::DisplayRole).toString();
    } else {
        return {{"error","unsupported real input for " + action}};
    }
    const auto after=observe(shell);
    QJsonObject effect;
    if (before.revision!=after.revision) effect["revision"]=QString::number(after.revision);
    if (before.history!=after.history) effect["history_changed"]=true;
    if (before.undo!=after.undo) effect["undo_changed"]=true;
    if (before.workspace!=after.workspace) effect["workspace_changed"]=true;
    if (before.focus!=after.focus) effect["focus_changed"]=true;
    if (before.windows!=after.windows) effect["windows_changed"]=true;
    if (before.values!=after.values) effect["controls_changed"]=true;
    if (openedNow.isEmpty()) openedNow=openedWindow(popupBefore,modalBefore);
    if (!openedNow.isEmpty()) effect["opened"]=openedNow;
    QJsonArray warnings;
    if (small) warnings.append("small_target");
    if (effect.isEmpty()) warnings.append("no_effect");
    effect["signals"]=signalsSeen;
    result["effect"]=effect;
    if (!warnings.isEmpty()) {
        result["warning"]=warnings.first();
        result["warnings"]=warnings;
    }
    return result;
}

// Operates the widget; returns {value?} read back or {error}.
QJsonObject operate(Shell &shell, const Help::Entry &e, QWidget *w, const QString &action, const QJsonValue &value,
                    const QString &origin, QAction *item)
{
    const auto *spec = Actions::find(e.object);
    if (item && !spec && action == "trigger") {
        item->trigger();
        return {};
    }
    if (item && action == "toggle") {
        if (!item->isCheckable()) return {{"error", e.id + " is not a checkable command"}};
        const bool want = value.isBool() ? value.toBool() : !item->isChecked();
        const QPointer<QAction> guard(item);
        if (item->isChecked() != want) item->trigger();
        if (!guard) return {};
        if (guard->isChecked() != want)
            return {{"error", QString("%1 reads back %2 after the toggle, not %3").arg(e.id, guard->isChecked() ? "on" : "off", want ? "on" : "off")}};
        return {{"value", want}};
    }
    if (action == "trigger") {
        if (spec) {
            QMap<QString, QString> values;
            const QJsonObject given = value.toObject();
            for (auto it = given.begin(); it != given.end(); ++it) values.insert(it.key(), valueText(it.value()));
            if (!shell.runAction(*spec, values, origin)) return {{"error", spec->title + " was not run; the Console says why"}};
            return {};
        }
        if (auto *b = qobject_cast<QAbstractButton *>(w)) {
            auto *tool = qobject_cast<QToolButton *>(w);
            if (tool && tool->defaultAction()) tool->defaultAction()->trigger();
            else b->click();
            return {};
        }
        return {{"error", QString("%1 is a %2, which cannot be triggered").arg(e.id, w->metaObject()->className())}};
    }
    if (action == "toggle") {
        auto *b = qobject_cast<QAbstractButton *>(w);
        if (!b || !b->isCheckable()) return {{"error", e.id + " is not a checkable control"}};
        const bool want = value.isBool() ? value.toBool() : !b->isChecked();
        if (b->isChecked() != want) {
            auto *tool = qobject_cast<QToolButton *>(w);
            if (tool && tool->defaultAction()) tool->defaultAction()->trigger();
            else b->click();
        }
        if (b->isChecked() != want)
            return {{"error", QString("%1 reads back %2 after the toggle, not %3").arg(e.id, b->isChecked() ? "on" : "off", want ? "on" : "off")}};
        return {{"value", b->isChecked()}};
    }
    if (action == "set") {
        const QString text = valueText(value);
        if (text.isEmpty() && !value.isString()) return {{"error", "set needs a value"}};
        if (auto *spin = qobject_cast<QSpinBox *>(w)) {
            bool ok = false;
            const int v = text.toInt(&ok);
            if (!ok || v < spin->minimum() || v > spin->maximum())
                return {{"error", QString("%1 takes a whole number from %2 to %3").arg(e.id).arg(spin->minimum()).arg(spin->maximum())}};
            spin->setValue(v);
            emit spin->editingFinished();
            if (spin->value() != v) return {{"error", QString("%1 reads back %2, not %3").arg(e.id).arg(spin->value()).arg(v)}};
            return {{"value", spin->value()}};
        }
        if (auto *spin = qobject_cast<QDoubleSpinBox *>(w)) {
            bool ok = false;
            const double v = text.toDouble(&ok);
            if (!ok || v < spin->minimum() || v > spin->maximum())
                return {{"error", QString("%1 takes a number from %2 to %3").arg(e.id).arg(spin->minimum()).arg(spin->maximum())}};
            spin->setValue(v);
            emit spin->editingFinished();
            if (std::abs(spin->value() - v) > 0.5 * std::pow(10.0, -spin->decimals()))
                return {{"error", QString("%1 reads back %2, not %3").arg(e.id).arg(spin->value()).arg(text)}};
            return {{"value", spin->value()}};
        }
        if (auto *line = qobject_cast<QLineEdit *>(w)) {
            if (line->isReadOnly()) return {{"error", e.id + " is read-only"}};
            line->setText(text);
            emit line->returnPressed();
            emit line->editingFinished();
            // A field that sends its text and clears itself (the Console) has
            // committed it; another text means the control rejected it.
            if (!line->text().isEmpty() && line->text() != text)
                return {{"error", QString("%1 reads back \"%2\", not \"%3\"").arg(e.id, line->text(), text)}};
            return {{"value", line->text()}};
        }
        if (auto *edit = qobject_cast<QPlainTextEdit *>(w)) {
            if (edit->isReadOnly()) return {{"error", e.id + " is read-only"}};
            edit->setPlainText(text);
            if (edit->toPlainText() != text) return {{"error", QString("%1 reads back other text than it was given").arg(e.id)}};
            return {{"value", edit->toPlainText()}};
        }
        return {{"error", QString("%1 is a %2, which ui_act cannot set").arg(e.id, w->metaObject()->className())}};
    }
    if (action == "select") {
        if (auto *tabs = qobject_cast<QTabWidget *>(w)) {
            const QString text = valueText(value);
            for (int i = 0; i < tabs->count(); ++i)
                if (QString(tabs->tabText(i)).remove('&').compare(text, Qt::CaseInsensitive) == 0) {
                    tabs->setCurrentIndex(i);
                    if (tabs->currentIndex() != i) return {{"error", QString("%1 reads back tab %2").arg(e.id, tabs->tabText(tabs->currentIndex()))}};
                    return {{"value", QString(tabs->tabText(i)).remove('&')}};
                }
            return {{"error", QString("%1 has no tab \"%2\"").arg(e.id, text)}};
        }
        if (auto *radio = qobject_cast<QRadioButton *>(w)) {
            if (const QString problem = radioProblem(*radio, value); !problem.isEmpty()) return {{"error", problem}};
            const QString name = radio->objectName();
            const QPointer<QRadioButton> clicked(radio);
            if (!radio->isChecked()) radio->click();
            auto *now = currentRadio(shell, clicked, name);
            if (!now) return {};
            if (!now->isChecked()) return {{"error", e.id + " reads back not selected"}};
            return {{"value", plainLabel(*now)}};
        }
        auto *combo = qobject_cast<QComboBox *>(w);
        if (!combo) return {{"error", QString("%1 is a %2, which ui_act cannot select in").arg(e.id, w->metaObject()->className())}};
        const QString text = valueText(value);
        int index = combo->findText(text);
        if (index < 0) index = combo->findText(text, Qt::MatchFixedString);
        if (index < 0) index = combo->findData(text);
        if (index < 0) {
            QStringList items;
            for (int i = 0; i < combo->count() && i < 20; ++i) items << combo->itemText(i);
            return {{"error", QString("%1 has no item \"%2\"; items: %3").arg(e.id, text, items.join(", "))}};
        }
        combo->setCurrentIndex(index);
        emit combo->activated(index);
        if (combo->currentIndex() != index)
            return {{"error", QString("%1 reads back \"%2\", not \"%3\"").arg(e.id, combo->currentText(), combo->itemText(index))}};
        return {{"value", combo->currentText()}};
    }
    return {{"error", "unknown action " + action}};
}

}  // namespace

void uiAct(Shell &shell, const QJsonObject &args, std::function<void(QJsonObject)> done, std::function<bool()> current)
{
    auto &d = drive(shell);
    const QString path=args.value("object_path").toString().trimmed();
    const QString target = path.isEmpty() ? args.value("target").toString().trimmed() : path;
    const QString action = args.value("action").toString();
    const QString planId = args.value("plan_id").toString().trimmed();
    const bool real = args.value("input") == "real";
    const bool unattended = real && shell.property("testUnattended").toBool();
    const QJsonValue value = args.value("value");
    if (!planId.isEmpty() && d.stopped.contains(planId)) { done({{"error", "The user stopped plan " + planId + "."}}); return; }
    if (d.waiting) { done({{"error", "another ui_act step is still running"}}); return; }
    if (!shell.agentOverlay) { done({{"error", "the agent overlay is not available"}}); return; }
    if (action == "dismiss") {
        // Closes the open popup or modal window with Escape, as a user would.
        if (!shell.property("testProfile").isValid() || !real) {
            done({{"error","dismiss requires test mode and real input"}}); return;
        }
        auto r=dismissOpen();
        if (!r.contains("error")) { r["target"]=r.value("dismissed").toObject().value("object_path"); r["action"]=action; }
        done(r);
        return;
    }

    // The workspace switch: target evolve, design, editor or workspace.<name>.
    Shell::Workspace ws{};
    const Help::Entry *entry = path.isEmpty() ? Help::find(target) : nullptr;
    UiTarget raw;
    if (!path.isEmpty()) {
        if (!shell.property("testProfile").isValid() || !real) {
            done({{"error","object_path requires test mode and real input"}}); return;
        }
        raw=resolveUiPath(path);
        if (!raw.widget || (!raw.action && !interactiveWidget(raw.widget) && !tabBar(raw.widget))) {
            done({{"error","object path does not name a visible interactive control"}}); return;
        }
        if (raw.action && (action!="trigger" || !raw.action->isEnabled())) {
            done({{"error","menu actions must be enabled and use trigger"}}); return;
        }
    } else if (action == "go_to_workspace") {
        if (!workspaceOf(target, &ws)) { done({{"error", "go_to_workspace takes evolve, design or editor"}}); return; }
        entry = Help::find("workspace." + (target.startsWith("workspace.") ? target.mid(10) : target));
    } else if (!entry) {
        done({{"error", "unknown target " + target + "; use ids from ui_snapshot"}});
        return;
    } else if (entry->act.isEmpty() || entry->act != action) {
        done({{"error", entry->act.isEmpty() ? target + " has no catalog act binding; the agent cannot operate it"
                                             : QString("%1 takes act %2, not %3").arg(target, entry->act, action)}});
        return;
    }

    const auto resolved = entry ? shell.agentOverlay->resolve(entry->id) :
        AgentOverlay::Resolved{raw.widget,{},path,raw.widget!=nullptr};
    QWidget *w = resolved.widget;
    // D-275 Task 30: Automation, Secret and Action rows of Settings stay with the user.
    if (auto *row = w ? SettingRow::owning(w) : nullptr; row && !Settings::agentWritable(row->spec())) {
        done({{"error", QString("Setting %1 (%2) is not open to the agent; ask the user to change it")
                            .arg(row->spec().title, row->spec().key)}});
        return;
    }
    const bool viaRegistry = !real && entry && action == "trigger" && Actions::find(entry->object);
    // FIX-499: a command without a button on screen is operated in the menu
    // bar, and refused where the user could not choose it there.
    QAction *item = nullptr;
    if (!real && entry && (action == "trigger" || action == "toggle") &&
        !(resolved.visible && qobject_cast<QAbstractButton *>(w)))
        item = Help::menuAction(&shell, *entry);
    if (item) {
        const auto *block = Help::menuBlock(item);
        // A registry command also runs from another workspace, where its menu is hidden.
        if (block && (!viaRegistry || (block == item && item->isVisible()))) {
            done({{"error", QString("%1 cannot be used now: %2").arg(target, menuWhy(shell, *entry, item))}});
            return;
        }
    }
    const bool viaMenu = item && !viaRegistry;
    if (viaRegistry && w && !w->isEnabled()) {
        done({{"error", QString("%1 cannot be used now: %2").arg(target, disabledWhy(shell, entry, w))}});
        return;
    }
    if (viaMenu) w = nullptr;
    if (real || (action != "go_to_workspace" && !viaRegistry && !viaMenu)) {
        if (!w || !resolved.visible) {
            done({{"error", QString("%1 is not on screen; it is in %2. Switch there with go_to_workspace or open its panel first")
                                .arg(target, resolved.where.isEmpty() ? QString("another view") : resolved.where)}});
            return;
        }
        if (!w->isEnabled()) { done({{"error", QString("%1 cannot be used now: %2").arg(target, disabledWhy(shell, entry, w))}}); return; }
        if (real) {
            const auto error=realInputBlock(w->window(),unattended);
            if (!error.isEmpty()) { done(blockedError(error)); return; }
        }
    }

    const QString where = viaMenu ? Help::menuPathOf(item) : resolved.where;
    const bool design = action != "go_to_workspace" && entry && entry->workspace == "design";
    auto run = [&shell, &d, current, entry, action, value, planId, target, where, ws, design, real, unattended, viaMenu,
                item = QPointer<QAction>(viaMenu ? item : nullptr),
                menu = QPointer<QAction>(raw.action), menuTarget=bool(raw.action), w = QPointer<QWidget>(w), done] {
        d.waiting = nullptr;
        if (!current() || (!real && QApplication::activeModalWidget()) ||
            (!real && w && !w->isEnabled())) {
            done({{"error","Step cancelled or target unavailable"}}); return;
        }
        if (viaMenu) {   // the state can change while the pointer travels
            const QString why = item ? menuWhy(shell, *entry, item) : QString("its menu item went away");
            if (!why.isEmpty()) { done({{"error", QString("%1 cannot be used now: %2").arg(target, why)}}); return; }
        }
        QJsonObject r;
        if (real) {
            if (!w || !w->isVisible()) { done({{"error","target_not_visible"}}); return; }
            if (menuTarget && (!menu || !menu->isVisible() || !menu->isEnabled())) {
                done({{"error","menu action is unavailable"}}); return;
            }
            const auto error=realInputBlock(w->window(),unattended);
            if (!error.isEmpty()) { done(blockedError(error)); return; }
            if (!w->isEnabled()) { done({{"error",disabledWhy(w)}}); return; }
            if (design) d.beginMacro(planId);
            d.runningPlan=planId;
            // Unattended input replies while a popup or modal opened by the
            // press is still open; the press finishes when it closes.
            const bool setting=shell.settingsStore && SettingRow::owning(w.data());
            bool replied=false;
            auto early=[&](const QJsonObject &partial) {
                QJsonObject reply=partial;
                reply["target"]=target;
                reply["action"]=action;
                reply["where"]=where;
                reply["pointer"]=false;
                replied=true;
                // U2: the window the press opened now belongs to whoever acts
                // next (the user or the agent's next request, which sets its
                // own actor); a Settings change in it is not this step's.
                if (setting && shell.settingsStore) shell.settingsStore->setActor(QString());
                done(reply);
            };
            // D-275 Task 30: a Settings row changed here records source "agent".
            if(setting) shell.settingsStore->setActor("agent");
            r=realOperate(shell,w,action,value,unattended,menu,
                          unattended ? std::function<void(const QJsonObject &)>(early) : std::function<void(const QJsonObject &)>());
            if(setting) shell.settingsStore->setActor(QString());
            // A directory load can clear the filename asynchronously. Wait
            // outside the socket callback and stop if the picker goes away.
            auto *line=qobject_cast<QLineEdit *>(w.data());
            QFileInfo chosen(QDir::fromNativeSeparators(valueText(value)));
            if (unattended && action=="set" && !r.contains("error") && line &&
                line->objectName()=="fileNameEdit" && chosen.isAbsolute()) {
                QPointer<QFileDialog> dialog=qobject_cast<QFileDialog *>(line->window());
                if (dialog) {
                    const auto folder=chosen.isDir()?chosen.absoluteFilePath():chosen.absolutePath();
                    const auto name=chosen.isDir()?QString():chosen.fileName();
                    auto *timer=new QTimer(&d);
                    const auto step=++d.scheduledStep;
                    d.waiting=done;
                    auto loaded=std::make_shared<bool>(false);
                    if(auto *model=dialog->findChild<QFileSystemModel *>())
                        QObject::connect(model,&QFileSystemModel::directoryLoaded,timer,[loaded,folder](const QString &path) {
                            if(QDir::cleanPath(path)==QDir::cleanPath(folder)) *loaded=true;
                        });
                    QObject::connect(timer,&QTimer::timeout,&d,[=,&d,ticks=0,tries=0]() mutable {
                        if(step!=d.scheduledStep) { timer->deleteLater(); return; }
                        if(!current() || !dialog || !w || !w->isVisible() || !w->isEnabled() ||
                           !realInputBlock(dialog,unattended).isEmpty() || dialog->directory().absolutePath()!=folder) {
                            r={{"error","File selection cancelled or target changed"}};
                        } else {
                            if(!*loaded && ++ticks<17) return;
                            if(tries && line->text()==name) {
                                r["value"]=name; r["target"]=target; r["action"]=action;
                                r["where"]=where; r["pointer"]=false;
                                d.stepDone(planId);
                            } else if(++tries<=10) {
                                line->setText(name);
                                if(dialog && !chosen.isDir()) dialog->selectFile(chosen.absoluteFilePath());
                                return;
                            } else r={{"error","File selection did not settle"}};
                        }
                        timer->stop(); timer->deleteLater(); d.waiting=nullptr; done(r);
                    });
                    dialog->setDirectory(folder);
                    timer->start(300);
                    return;
                }
            }
            if (replied) {
                if (!r.contains("error") && !d.stopped.contains(planId)) d.stepDone(planId);
                return;
            }
        } else if (action == "go_to_workspace") {
            shell.selectWorkspace(ws, Shell::WorkspaceReason::Programmatic);
            if (shell.workspace() != ws) r = {{"error", "the workspace did not change"}};
            else r = {{"value", target.startsWith("workspace.") ? target.mid(10) : target}};
        } else {
            if (w.isNull() && !viaMenu && !Actions::find(entry->object)) { done({{"error", target + " went away before the step ran"}}); return; }
            if (design) d.beginMacro(planId);
            d.runningPlan = planId;
            const bool setting = shell.settingsStore && w && SettingRow::owning(w.data());
            if (setting) shell.settingsStore->setActor("agent");
            r = operate(shell, *entry, w, action, value, "agent", item);
            if (setting) shell.settingsStore->setActor(QString());
        }
        if (!r.contains("error")) {
            r["target"] = target;
            r["action"] = action;
            r["where"] = where;
            r["pointer"] = bool(d.pointer && d.pointer->isVisible());
            d.stepDone(planId);
        }
        done(r);
    };
    // The pointer goes to the control first; a registry action without a
    // visible control runs where it is.
    if (unattended) {
        // A click can open a blocking Qt file picker. Return from the socket's
        // read callback first so the same client can operate the dialog.
        d.waiting=done;
        const auto step=++d.scheduledStep;
        QTimer::singleShot(0,&d,[&d,step,run] {
            if (d.scheduledStep==step) run();
        });
    } else if (w && resolved.visible) {
        QPoint tip = resolved.rect.center();
        if (real) tip=realTarget(w,action,value,raw.action).center();
        else if (auto *tabs = qobject_cast<QTabWidget *>(w); tabs && action == "select")
            for (int i = 0; i < tabs->count(); ++i)
                if (QString(tabs->tabText(i)).remove('&').compare(valueText(value), Qt::CaseInsensitive) == 0)
                    tip = tabs->tabBar()->mapTo(w->window(), tabs->tabBar()->tabRect(i).center());
        d.waiting = done;
        d.ghost(w->window())->travel(w->window(), tip, run);
    } else if (auto *bar = viaMenu ? shell.menuBar() : nullptr; bar && bar->isVisible()) {
        // The pointer shows the menu that holds the command.
        d.waiting = done;
        const auto title = bar->actionGeometry(Help::menuChain(item).first());
        d.ghost(bar->window())->travel(bar->window(), bar->mapTo(bar->window(), title.center()), run);
    } else {
        run();
    }
}

bool agentRunActive(Shell &shell)
{
    auto *d = shell.findChild<QObject *>("agentDrive", Qt::FindDirectChildrenOnly);
    return d && static_cast<Drive *>(d)->active();
}

void stopAgentRun(Shell &shell, const QString &why)
{
    if (auto *d = shell.findChild<QObject *>("agentDrive", Qt::FindDirectChildrenOnly)) static_cast<Drive *>(d)->stop(why);
}

GhostPointer *ghostPointer(Shell &shell)
{
    auto *d = shell.findChild<QObject *>("agentDrive", Qt::FindDirectChildrenOnly);
    return d ? static_cast<Drive *>(d)->pointer.data() : nullptr;
}

int verifyRealInput(Shell &shell, const QString &directory)
{
    QFile checks(QDir(directory).filePath("checks.txt"));
    if (!checks.open(QIODevice::WriteOnly | QIODevice::Text)) return 2;
    QTextStream log(&checks);
    bool passed=true;
    auto check=[&](bool condition,const char *name) {
        log << (condition ? "PASS " : "FAIL ") << name << '\n';
        log.flush();
        passed &= condition;
    };
    QDialog dialog(&shell);
    dialog.setAttribute(Qt::WA_ShowWithoutActivating);
    dialog.setWindowModality(Qt::ApplicationModal);
    dialog.setGeometry(-4000,-4000,440,200);
    QPushButton covered("Covered",&dialog), small(&dialog), noop("No effect",&dialog), normal("Normal",&dialog);
    covered.setGeometry(10,10,100,30);
    small.setGeometry(10,60,6,6);
    noop.setGeometry(10,80,100,30);
    normal.setGeometry(10,120,100,30);
    normal.setCheckable(true);
    for (auto *button : {&covered,&small,&noop,&normal}) button->setFocusPolicy(Qt::NoFocus);
    QWidget cover(&dialog);
    cover.setObjectName("fixtureCover");
    cover.setGeometry(covered.geometry());
    cover.raise();
    dialog.show();
    QApplication::processEvents();
    check(dialog.windowHandle() && dialog.windowHandle()->isExposed(),"native fixture dialog is exposed");
    const auto cursor=QCursor::pos();
    const auto foreground=QApplication::activeWindow();
#ifdef Q_OS_WIN
    const auto nativeForeground=GetForegroundWindow();
#endif
    check(realInputBlock(&shell,true)=="window_blocked" && realInputBlock(&dialog,true).isEmpty(),
          "unattended input respects the application's modal dialog");
    const auto blocked=realOperate(shell,&covered,"trigger",{},true);
    check(blocked["error"]=="covered" && blocked["covered_by"]=="fixtureCover","occluded button reports covering widget");
    check(realOperate(shell,&small,"trigger",{},true)["warning"]=="small_target","6x6 button reports small_target");
    const auto noopResult=realOperate(shell,&noop,"trigger",{},true);
    check(noopResult["warning"]=="no_effect" &&
          noopResult["effect"].toObject()["signals"].toArray().contains("clicked"),"click with no effect reports no_effect");
    const auto normalResult=realOperate(shell,&normal,"trigger",{},true);
    check(normal.isChecked() && !normalResult.contains("warning"),"normal button acts through mouse events");
    check(QCursor::pos()==cursor && QApplication::activeWindow()==foreground,"cursor and active window stayed in place");
#ifdef Q_OS_WIN
    check(GetForegroundWindow()==nativeForeground,"the Windows foreground stayed in place");
#endif
    QMenu popup(&shell);
    popup.addAction("Fixture popup");
    popup.popup(QPoint(-4000,-3700));
    QApplication::processEvents();
    const bool popupShown=QApplication::activePopupWidget()==&popup;
    check(popupShown && realInputBlock(&dialog,true).isEmpty() && !popup.isVisible(),
          "unattended input closes an unrelated popup before acting");
    // A press that opens a QMenu or a modal QDialog through exec() replies
    // while it is open; dismiss closes it with Escape. A QPushButton menu
    // (popup(), not exec()) is named in the ordinary reply instead.
    QToolButton toolMenu(&dialog);
    QPushButton pushMenu("Menu",&dialog), modalButton("Modal",&dialog);
    toolMenu.setText("Tool menu");
    toolMenu.setGeometry(150,10,100,30);
    pushMenu.setGeometry(150,60,100,30);
    modalButton.setGeometry(150,110,100,30);
    toolMenu.setPopupMode(QToolButton::InstantPopup);
    QMenu blockingMenu(&toolMenu), plainMenu(&pushMenu);
    blockingMenu.setObjectName("fixtureBlockingMenu");
    blockingMenu.addAction("Fixture item");
    plainMenu.setObjectName("fixtureMenu");
    plainMenu.addAction("Fixture item");
    toolMenu.setMenu(&blockingMenu);
    pushMenu.setMenu(&plainMenu);
    for (QWidget *button : std::initializer_list<QWidget *>{&toolMenu,&pushMenu,&modalButton}) { button->setFocusPolicy(Qt::NoFocus); button->show(); }
    QObject::connect(&modalButton,&QPushButton::clicked,&dialog,[&dialog] {
        QDialog inner(&dialog);
        inner.setObjectName("fixtureModal");
        inner.setAttribute(Qt::WA_ShowWithoutActivating);
        inner.setGeometry(-3900,-3900,200,100);
        inner.exec();
    });
    QApplication::processEvents();
    for (QWidget *button : std::initializer_list<QWidget *>{&toolMenu,&modalButton}) {
        const bool modal=button==&modalButton;
        QJsonObject early, dismissed;
        QElapsedTimer clock;
        clock.start();
        qint64 earlyMs=-1;
        const auto finished=realOperate(shell,button,"trigger",{},true,nullptr,[&](const QJsonObject &partial) {
            early=partial;
            earlyMs=clock.elapsed();
            // The tester's next request arrives inside the open window's loop.
            QTimer::singleShot(50,&dialog,[&] { dismissed=dismissOpen(); });
        });
        const auto opened=early.value("effect").toObject().value("opened").toObject();
        const QString kind=modal ? "modal" : "popup";
        log << kind << " early reply after " << earlyMs << " ms: "
            << QJsonDocument(early).toJson(QJsonDocument::Compact) << '\n';
        check(opened.value("kind")==kind && !opened.value("object_path").toString().isEmpty() && earlyMs>=0 && earlyMs<2000,
              modal ? "a modal dialog opened by the press replies at once with effect.opened"
                    : "a blocking QMenu opened by the press replies at once with effect.opened");
        check(dismissed.value("value")==true && dismissed.value("dismissed").toObject().value("kind")==kind &&
              !QApplication::activePopupWidget() && QApplication::activeModalWidget()==&dialog,
              modal ? "dismiss closes the modal dialog with Escape" : "dismiss closes the blocking QMenu with Escape");
        check(finished.value("effect").toObject().value("opened").toObject().value("kind")==kind,
              "the press's final result also names the opened window");
    }
    const auto plain=realOperate(shell,&pushMenu,"trigger",{},true,nullptr,[](const QJsonObject &) {});
    const auto plainOpened=plain.value("effect").toObject().value("opened").toObject();
    const auto plainDismissed=dismissOpen();
    check(plainOpened.value("kind")=="popup" && plainOpened.value("object_path").toString().endsWith("fixtureMenu") &&
          plainDismissed.value("value")==true && !QApplication::activePopupWidget(),
          "a non-blocking QMenu is named in the reply and dismiss closes it");
    {
        // U2: the agent's own Escape (dismiss) is not the user's Esc, which
        // stops the running plan; the user's Esc still does.
        auto &d=drive(shell);
        const QString plan="u2-dismiss-fixture";
        d.beginMacro(plan);
        QDialog inner(&dialog);
        inner.setObjectName("fixtureModalDuringPlan");
        inner.setAttribute(Qt::WA_ShowWithoutActivating);
        inner.setWindowModality(Qt::ApplicationModal);
        inner.setGeometry(-3900,-3900,200,100);
        inner.show();
        QApplication::processEvents();
        const auto closed=dismissOpen();
        check(closed.value("value")==true && !inner.isVisible() && d.active() && !d.stopped.contains(plan),
              "an agent dismiss during a plan closes the window and does not stop the plan");
        QKeyEvent esc(QEvent::KeyPress,Qt::Key_Escape,Qt::NoModifier);
        QCoreApplication::sendEvent(&dialog,&esc);
        check(d.stopped.contains(plan) && !d.active() && dialog.isVisible(),
              "the user's Esc during a plan still stops it");
        d.stopped.remove(plan);
    }
    // A check box stretched across a form row: its centre lies past the label.
    QCheckBox wide("Wide",&dialog);
    wide.setGeometry(10,160,280,30);
    wide.setFocusPolicy(Qt::NoFocus);
    wide.show();
    QApplication::processEvents();
    const auto wideResult=realOperate(shell,&wide,"toggle",{},true);
    check(wide.isChecked() && wideResult["value"]==true &&
          wideResult["effect"].toObject()["signals"].toArray().contains("clicked"),
          "a check box wider than its label toggles through its indicator");
    // FIX-502: radio buttons, one of them rebuilt by its own choice.
    QRadioButton first("First choice",&dialog), second("Second choice",&dialog);
    first.setGeometry(300,90,130,25);
    second.setGeometry(300,120,130,25);
    first.setChecked(true);
    for (auto *radio : {&first,&second}) { radio->setFocusPolicy(Qt::NoFocus); radio->show(); }
    QApplication::processEvents();
    const auto wrongChoice=realOperate(shell,&second,"select",QString("First choice"),true);
    check(wrongChoice["error"].toString().contains("selects \"Second choice\"") && first.isChecked(),
          "a radio button refuses the name of another choice");
    const auto radioResult=realOperate(shell,&second,"select",{},true);
    check(second.isChecked() && !first.isChecked() && radioResult["value"]=="Second choice" &&
          radioResult["effect"].toObject()["signals"].toArray().contains("clicked"),
          "select presses a radio button and reads its name back");
    // A control below the fold of a scrolled panel.
    QScrollArea area(&dialog);
    area.setGeometry(150,150,140,45);
    auto *page=new QWidget;
    page->resize(120,400);
    auto *deep=new QPushButton("Deep",page);
    deep->setGeometry(5,350,100,30);
    deep->setCheckable(true);
    deep->setFocusPolicy(Qt::NoFocus);
    area.setWidget(page);
    area.show();
    QApplication::processEvents();
    const auto deepResult=realOperate(shell,deep,"trigger",{},true);
    check(deep->isChecked() && deepResult["scrolled"]==true && !deepResult.contains("error"),
          "a control below a scroll area's fold is scrolled into view and acts");
    // A list row below the visible rows, as in the Design template library.
    QListWidget list(&dialog);
    list.setGeometry(300,10,120,60);
    for (int i=0;i<20;++i) list.addItem(QString("Item %1").arg(i));
    list.show();
    QApplication::processEvents();
    const auto listResult=realOperate(shell,&list,"select",QString("Item 17"),true);
    log << "list select: " << QJsonDocument(listResult).toJson(QJsonDocument::Compact) << '\n';
    check(interactiveWidget(&list) && list.currentRow()==17 && listResult["value"]=="Item 17" && !listResult.contains("warning") &&
          listResult["effect"].toObject()["signals"].toArray().contains("currentChanged"),
          "a list row out of view is scrolled to and selected by a click");
    check(realOperate(shell,&list,"select",QString("Missing"),true)["error"]=="no item named Missing",
          "a list select names a missing row");
    log << (passed ? "RESULT PASS\n" : "RESULT FAIL\n");
    return passed ? 0 : 1;
}

}  // namespace Assist
