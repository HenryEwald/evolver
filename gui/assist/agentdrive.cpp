#include "assist/agentdrive.h"
#include "actions.h"
#include "assist/agentoverlay.h"
#include "assist/chatqueue.h"
#include "assist/ghostpointer.h"
#include "assist/uiinventory.h"
#include "engine.h"
#include "help/controlhelp.h"
#include "shell.h"
#include <QAbstractButton>
#include <QAbstractItemView>
#include <QAbstractSpinBox>
#include <QAction>
#include <QApplication>
#include <QAbstractSlider>
#include <QComboBox>
#include <QCursor>
#include <QDialog>
#include <QDir>
#include <QDoubleSpinBox>
#include <QFile>
#include <QJsonArray>
#include <QKeyEvent>
#include <QLineEdit>
#include <QMenu>
#include <QMenuBar>
#include <QMouseEvent>
#include <QPlainTextEdit>
#include <QPointer>
#include <QPushButton>
#include <QSet>
#include <QSpinBox>
#include <QTabBar>
#include <QTabWidget>
#include <QTextDocumentFragment>
#include <QTextStream>
#include <QTimer>
#include <QToolButton>
#include <QUndoStack>
#include <QWindow>
#ifdef Q_OS_WIN
#include <qt_windows.h>
#endif
#include <cmath>

namespace Assist {
namespace {

constexpr int MacroIdleMs = 60000;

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
        if (e->type() != QEvent::KeyPress || static_cast<QKeyEvent *>(e)->key() != Qt::Key_Escape || !active()) return false;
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

QString widgetName(const QWidget *widget)
{
    if (!widget) return {};
    return widget->objectName().isEmpty() ? QString::fromLatin1(widget->metaObject()->className()) : widget->objectName();
}

// Clip to ancestor bounds. Sibling occlusion is decided by the hit test.
QRect visibleRect(QWidget *widget)
{
    QRect result(widget->mapToGlobal(QPoint()),widget->size());
    for (auto *parent=widget; !parent->isWindow() && parent->parentWidget();) {
        parent=parent->parentWidget();
        result=result.intersected(QRect(parent->mapToGlobal(QPoint()),parent->size()));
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

QRect realTarget(QWidget *widget, const QString &action, const QJsonValue &value, QAction *menuAction=nullptr)
{
    if (menuAction) {
        QRect rect;
        if (auto *menu=qobject_cast<QMenu *>(widget)) rect=menu->actionGeometry(menuAction);
        if (auto *menu=qobject_cast<QMenuBar *>(widget)) rect=menu->actionGeometry(menuAction);
        return visibleRect(widget).intersected(QRect(widget->mapToGlobal(rect.topLeft()),rect.size()));
    }
    if (action=="select") {
        if (auto *bar=tabBar(widget)) {
            const auto rect=bar->tabRect(tabIndex(*bar,valueText(value)));
            return visibleRect(bar).intersected(QRect(bar->mapToGlobal(rect.topLeft()),rect.size()));
        }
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

void sendClick(QWidget *widget, const QPoint &global)
{
    const QPointer<QWidget> receiver(widget);
    const QPoint local=widget->mapFromGlobal(global), scene=widget->window()->mapFromGlobal(global);
    QMouseEvent press(QEvent::MouseButtonPress,local,scene,global,Qt::LeftButton,Qt::LeftButton,Qt::NoModifier);
    QCoreApplication::sendEvent(widget,&press);
    if (!receiver) return;
    QMouseEvent release(QEvent::MouseButtonRelease,local,scene,global,Qt::LeftButton,Qt::NoButton,Qt::NoModifier);
    QCoreApplication::sendEvent(receiver,&release);
}

void sendKey(const QPointer<QWidget> &widget, int key, Qt::KeyboardModifiers modifiers={}, const QString &text={})
{
    if (!widget) return;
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

QJsonObject realOperate(Shell &shell, QWidget *widget, const QString &action, const QJsonValue &value,
                        QWidget *(*hitTest)(const QPoint &)=QApplication::widgetAt,QAction *menuAction=nullptr)
{
    auto *bar=action=="select" ? tabBar(widget) : nullptr;
    const auto text=valueText(value);
    const int tab=bar ? tabIndex(*bar,text) : -1;
    if (bar && tab<0) return {{"error","no tab named " + text}};
    auto *target=bar ? static_cast<QWidget *>(bar) : widget;
    const QRect rect=realTarget(widget,action,value,menuAction);
    if (rect.isEmpty()) return {{"error","target_not_visible"}};
    auto covered=[](QWidget *hit) { return QJsonObject{{"error","covered"},{"covered_by",widgetName(hit)}}; };
    auto within=[](QWidget *root,QWidget *hit) {
        return hit && (hit==root || root->isAncestorOf(hit) || hit==root->focusProxy());
    };
    auto *hit=hitTest(rect.center());
    if (!within(target,hit)) return covered(hit);
    const auto hint=target->sizeHint();
    const bool small=rect.width()<16 || rect.height()<16 ||
                     (!bar && !menuAction && (rect.width()*2<hint.width() || rect.height()*2<hint.height()));
    const auto before=observe(shell);
    QJsonObject result;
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

    if (action=="trigger" || action=="go_to_workspace" || bar) {
        sendClick(hit,rect.center());
        if (bar && guard) result["value"]=QString(bar->tabText(bar->currentIndex())).remove('&');
    } else if (action=="toggle" && button && button->isCheckable()) {
        const bool wanted=value.isBool() ? value.toBool() : !button->isChecked();
        if (button->isChecked()!=wanted) sendClick(hit,rect.center());
        if (guard) result["value"]=button->isChecked();
    } else if (action=="set" && (line || spin || plain)) {
        if ((!value.isString() && text.isEmpty()) ||
            (line && line->isReadOnly()) || (spin && spin->isReadOnly()) || (plain && plain->isReadOnly()))
            return {{"error","set requires a value and an editable control"}};
        const QPointer<QWidget> editor=spin ? spin->findChild<QLineEdit *>() : widget;
        sendClick(hit,rect.center());
        sendKey(editor,Qt::Key_A,Qt::ControlModifier,"a");
        if (text.isEmpty()) sendKey(editor,Qt::Key_Backspace);
        else for (const auto ch : text) {
            if (ch=='\n') sendKey(editor,Qt::Key_Return,{},"\r");
            else sendKey(editor,ch.toUpper().unicode(),{},QString(ch));
        }
        if (!plain) sendKey(editor,Qt::Key_Return,{},"\r");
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
        if (index<0) return {{"error","no item named " + text}};
        sendClick(hit,rect.center());
        if (!guard) return {{"error","target_went_away"}};
        auto *view=combo->view();
        if (!view->isVisible()) return {{"error","popup_not_visible"}};
        const auto item=view->model()->index(index,combo->modelColumn(),combo->rootModelIndex());
        view->scrollTo(item);
        auto *viewport=view->viewport();
        const QRect area=view->visualRect(item).intersected(viewport->rect());
        if (area.isEmpty()) return {{"error","item_not_visible"}};
        const QPoint point=viewport->mapToGlobal(area.center());
        auto *itemHit=hitTest(point);
        if (!within(viewport,itemHit)) return covered(itemHit);
        sendClick(itemHit,point);
        if (guard) result["value"]=combo->currentText();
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
                    const QString &origin)
{
    const auto *spec = Actions::find(e.object);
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

void uiAct(Shell &shell, const QJsonObject &args, std::function<void(QJsonObject)> done)
{
    auto &d = drive(shell);
    const QString path=args.value("object_path").toString().trimmed();
    const QString target = path.isEmpty() ? args.value("target").toString().trimmed() : path;
    const QString action = args.value("action").toString();
    const QString planId = args.value("plan_id").toString().trimmed();
    const bool real = args.value("input") == "real";
    const QJsonValue value = args.value("value");
    if (!planId.isEmpty() && d.stopped.contains(planId)) { done({{"error", "The user stopped plan " + planId + "."}}); return; }
    if (d.waiting) { done({{"error", "another ui_act step is still running"}}); return; }
    if (!shell.agentOverlay) { done({{"error", "the agent overlay is not available"}}); return; }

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
    const bool viaRegistry = !real && entry && action == "trigger" && Actions::find(entry->object);
    if (real || (action != "go_to_workspace" && !viaRegistry)) {
        if (!w || !resolved.visible) {
            done({{"error", QString("%1 is not on screen; it is in %2. Switch there with go_to_workspace or open its panel first")
                                .arg(target, resolved.where.isEmpty() ? QString("another view") : resolved.where)}});
            return;
        }
        if (!w->isEnabled()) { done({{"error", QString("%1 cannot be used now: %2").arg(target, disabledWhy(w))}}); return; }
        if (real && !ownsForeground(w->window())) { done({{"error","window_not_active"}}); return; }
    }

    const QString where = resolved.where;
    const bool design = action != "go_to_workspace" && entry && entry->workspace == "design";
    auto run = [&shell, &d, entry, action, value, planId, target, where, ws, design, real,
                menu = QPointer<QAction>(raw.action), menuTarget=bool(raw.action), w = QPointer<QWidget>(w), done] {
        d.waiting = nullptr;
        QJsonObject r;
        if (real) {
            if (!w || !w->isVisible()) { done({{"error","target_not_visible"}}); return; }
            if (menuTarget && (!menu || !menu->isVisible() || !menu->isEnabled())) {
                done({{"error","menu action is unavailable"}}); return;
            }
            if (!ownsForeground(w->window())) { done({{"error","window_not_active"}}); return; }
            if (!w->isEnabled()) { done({{"error",disabledWhy(w)}}); return; }
            if (design) d.beginMacro(planId);
            d.runningPlan=planId;
            r=realOperate(shell,w,action,value,QApplication::widgetAt,menu);
        } else if (action == "go_to_workspace") {
            shell.selectWorkspace(ws, Shell::WorkspaceReason::Programmatic);
            if (shell.workspace() != ws) r = {{"error", "the workspace did not change"}};
            else r = {{"value", target.startsWith("workspace.") ? target.mid(10) : target}};
        } else {
            if (w.isNull() && !Actions::find(entry->object)) { done({{"error", target + " went away before the step ran"}}); return; }
            if (design) d.beginMacro(planId);
            d.runningPlan = planId;
            r = operate(shell, *entry, w, action, value, "agent");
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
    if (w && resolved.visible) {
        QPoint tip = resolved.rect.center();
        if (real) tip=w->window()->mapFromGlobal(realTarget(w,action,value,raw.action).center());
        else if (auto *tabs = qobject_cast<QTabWidget *>(w); tabs && action == "select")
            for (int i = 0; i < tabs->count(); ++i)
                if (QString(tabs->tabText(i)).remove('&').compare(valueText(value), Qt::CaseInsensitive) == 0)
                    tip = tabs->tabBar()->mapTo(w->window(), tabs->tabBar()->tabRect(i).center());
        d.waiting = done;
        d.ghost(w->window())->travel(w->window(), tip, run);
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
    dialog.setGeometry(-4000,-4000,300,200);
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
    // Native widgetAt may exclude off-desktop coordinates. Hit-test the
    // fixture's own window there, without taking the user's foreground.
    const auto hit=[](const QPoint &point) -> QWidget * {
        if (auto *native=QApplication::widgetAt(point)) return native;
        for (auto *window : QApplication::topLevelWidgets())
            if (window->isVisible() && qobject_cast<QDialog *>(window) &&
                window->geometry().contains(point))
                return window->childAt(window->mapFromGlobal(point));
        return nullptr;
    };
    const auto blocked=realOperate(shell,&covered,"trigger",{},hit);
    check(blocked["error"]=="covered" && blocked["covered_by"]=="fixtureCover","occluded button reports covering widget");
    check(realOperate(shell,&small,"trigger",{},hit)["warning"]=="small_target","6x6 button reports small_target");
    const auto noopResult=realOperate(shell,&noop,"trigger",{},hit);
    check(noopResult["warning"]=="no_effect" &&
          noopResult["effect"].toObject()["signals"].toArray().contains("clicked"),"click with no effect reports no_effect");
    const auto normalResult=realOperate(shell,&normal,"trigger",{},hit);
    check(normal.isChecked() && !normalResult.contains("warning"),"normal button acts through mouse events");
    check(QCursor::pos()==cursor && QApplication::activeWindow()==foreground,"cursor and active window stayed in place");
    log << (passed ? "RESULT PASS\n" : "RESULT FAIL\n");
    return passed ? 0 : 1;
}

}  // namespace Assist
