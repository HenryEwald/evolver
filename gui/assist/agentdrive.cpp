#include "assist/agentdrive.h"
#include "actions.h"
#include "assist/agentoverlay.h"
#include "assist/chatqueue.h"
#include "assist/ghostpointer.h"
#include "help/controlhelp.h"
#include "shell.h"
#include <QAbstractButton>
#include <QAction>
#include <QApplication>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QJsonArray>
#include <QKeyEvent>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPointer>
#include <QSet>
#include <QSpinBox>
#include <QTabBar>
#include <QTabWidget>
#include <QTextDocumentFragment>
#include <QTimer>
#include <QToolButton>
#include <QUndoStack>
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
    const QString target = args.value("target").toString().trimmed(), action = args.value("action").toString();
    const QString planId = args.value("plan_id").toString().trimmed();
    const QJsonValue value = args.value("value");
    if (!planId.isEmpty() && d.stopped.contains(planId)) { done({{"error", "The user stopped plan " + planId + "."}}); return; }
    if (d.waiting) { done({{"error", "another ui_act step is still running"}}); return; }
    if (!shell.agentOverlay) { done({{"error", "the agent overlay is not available"}}); return; }

    // The workspace switch: target evolve, design, editor or workspace.<name>.
    Shell::Workspace ws{};
    const Help::Entry *entry = Help::find(target);
    if (action == "go_to_workspace") {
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

    const auto resolved = entry ? shell.agentOverlay->resolve(entry->id) : AgentOverlay::Resolved{};
    QWidget *w = resolved.widget;
    const bool viaRegistry = entry && action == "trigger" && Actions::find(entry->object);
    if (action != "go_to_workspace" && !viaRegistry) {
        if (!w || !resolved.visible) {
            done({{"error", QString("%1 is not on screen; it is in %2. Switch there with go_to_workspace or open its panel first")
                                .arg(target, resolved.where.isEmpty() ? QString("another view") : resolved.where)}});
            return;
        }
        if (!w->isEnabled()) { done({{"error", QString("%1 cannot be used now: %2").arg(target, disabledWhy(w))}}); return; }
    }

    const QString where = resolved.where;
    const bool design = action != "go_to_workspace" && entry && entry->workspace == "design";
    auto run = [&shell, &d, entry, action, value, planId, target, where, ws, design, w = QPointer<QWidget>(w), done] {
        d.waiting = nullptr;
        QJsonObject r;
        if (action == "go_to_workspace") {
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
        if (auto *tabs = qobject_cast<QTabWidget *>(w); tabs && action == "select")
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

}  // namespace Assist
