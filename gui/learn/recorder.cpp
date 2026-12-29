#include "learn/recorder.h"

#include "help/controlhelp.h"
#include "learn/quickguide.h"
#include "learn/stepchoices.h"
#include "tutorial/lesson.h"
#include "tutorial/practice.h"

#include <QRegularExpression>

namespace Learn {

namespace {

const QString consoleTarget = QStringLiteral("evolve.consoleInput");

// Typed or sent by the author without a control of its own.
bool standsAlone(const QString &origin)
{
    return origin == "Console" || origin == "Inspector" || origin == "editor" || origin.startsWith("Form: ") || origin.startsWith("Menu: ");
}

const Help::Entry *entryOf(const QString &target)
{
    const QString id = Tutorial::controlTarget(target);
    return Help::find(id.isEmpty() ? target : id);
}

bool offered(const QString &target, const QString &workspace, const QString &event)
{
    DoneContext c;
    c.target = target;
    c.workspace = workspace;
    for (const auto &d : doneChoices(c)) if (d.event == event) return true;
    return false;
}

QString placeOf(const QString &target, const QString &workspace)
{
    const QString own = controlWorkspace(target);
    return own.isEmpty() ? workspace : own;
}

QString nameOf(const QString &target)
{
    if (const QString p = Tutorial::targetParameter(target); Tutorial::parameterisedTarget(target)) return p;
    if (const auto *t = Tutorial::findTarget(target)) return t->label;
    const auto *e = entryOf(target);
    return e ? e->title : target;
}

// A path of this computer is nothing for a learner.
bool isPath(const QString &value)
{
    static const QRegularExpression path("^\\s*\"?(?:[A-Za-z]:[\\\\/]|/|\\\\\\\\)");
    return path.match(value).hasMatch();
}

} // namespace

bool Recorder::ignored(const QString &origin)
{
    return origin.startsWith("agent", Qt::CaseInsensitive) || QStringList{"Autosave", "Checkpoint", "System", "Restore state", "Exit"}.contains(origin);
}

Recorder::Entry *Recorder::at(int turn)
{
    for (auto &e : list_) if (e.turn == turn && e.failure.isEmpty()) return &e;
    return nullptr;
}

Recorder::Entry *Recorder::before(int turn)
{
    for (int i = int(list_.size()) - 1; i >= 0; --i) if (list_[i].turn < turn && list_[i].isStep()) return &list_[i];
    return nullptr;
}

Recorder::Entry *Recorder::insert(const RecordEvent &v)
{
    Entry e;
    e.turn = v.turn;
    e.id = next_++;
    e.workspace = v.workspace;
    // A value is committed a moment after its key: a later press may be here already.
    int i = int(list_.size());
    while (i > 0 && list_[i - 1].turn > v.turn) --i;
    list_.insert(i, e);
    return &list_[i];
}

void Recorder::add(const RecordEvent &v)
{
    using K = RecordEvent;
    if (v.kind == K::Finished) {
        if (!running_) return;
        for (auto &e : list_) {
            if (e.id != running_) continue;
            if (v.text == "ok") e.done = true;
            // After an earlier command of the step went well, the step stays.
            else if (!e.done) e.failure = "\"" + e.shown + "\" failed";
            else {
                Entry line;
                line.turn = e.turn;
                line.failure = "\"" + e.shown + "\" failed";
                list_ << line;
            }
            break;
        }
        running_ = 0;
        return;
    }
    if (ignored(v.origin)) {
        if (v.kind == K::Command) running_ = 0;
        return;
    }
    Entry *e = at(v.turn), *last = before(v.turn);
    switch (v.kind) {
    case K::Use: {
        // What is typed there counts when it is sent.
        if (v.target.isEmpty() || (v.target == consoleTarget && !(e && !e->command.isEmpty()))) return;
        // A tick button that a tutorial takes as a command, such as a workspace.
        const bool pressed = offered(v.target, placeOf(v.target, v.workspace), "target.activated");
        const QString value = pressed ? QString() : v.value;
        if (!value.isEmpty() && last && last->target == v.target && !(e && e->direct)) {   // the same field again
            last->turn = v.turn;
            if (e) {   // its command or edit was seen first
                const int id = e->id;
                last->id = id;
                if (!e->command.isEmpty()) last->command = e->command;
                last->shown = e->shown;
                last->done |= e->done;
                for (int i = 0; i < list_.size(); ++i)
                    if (list_[i].id == id && &list_[i] != last) { list_.removeAt(i); break; }
                e = nullptr;
                for (auto &x : list_) if (x.id == id) e = &x;
            } else e = last;
        }
        if (!e) e = insert(v);
        if (!e->direct) {
            e->target = v.target;
            e->direct = true;
        }
        if (e->target == v.target) e->value = value;
        return;
    }
    case K::Action:
        if (!e && v.origin.startsWith("Form: ") && last && !v.target.isEmpty() && last->target == v.target && last->command.isEmpty()) {
            // The form was opened by the step before: one operation.
            (e = last)->turn = v.turn;
        }
        if (!e) e = insert(v);
        if (e->target.isEmpty()) e->target = v.target;
        if (e->text.isEmpty()) e->text = v.text;
        e->own = true;
        e->form |= v.origin.startsWith("Form: ");
        return;
    case K::Refused:
        if (e && e->command.isEmpty()) e->failure = "\"" + (v.text.isEmpty() ? title(*e) : v.text) + "\" was not carried out";
        return;
    case K::Command:
        if (!e) e = insert(v);
        running_ = e->id;
        e->shown = v.text.trimmed();
        if (e->command.isEmpty()) e->command = e->shown;
        if (standsAlone(v.origin)) e->own = true;
        if (v.origin == "Console") e->target = consoleTarget;
        return;
    case K::Edit:
        if (!e && last && last->edit && last->target == v.target && (!v.target.isEmpty() || last->text == v.text)) (e = last)->turn = v.turn;
        if (!e) e = insert(v);
        if (e->target.isEmpty()) e->target = v.target;
        if (e->text.isEmpty()) e->text = v.text;
        e->edit = e->own = true;
        return;
    case K::Workspace: {
        const QString target = "workspace." + v.text.toLower();
        if (e && e->isStep() && !e->target.startsWith("workspace.")) return;   // what was pressed also changes the workspace
        if (!e) e = insert(v);
        e->target = target;
        e->workspace = v.workspace;
        e->value.clear();
        e->text = v.text;
        e->own = true;
        return;
    }
    case K::Finished:
        return;
    }
}

QString Recorder::complete(const Entry &e)
{
    const QString workspace = placeOf(e.target, e.workspace);
    if (e.target.startsWith("workspace.")) {
        for (const auto &w : Tutorial::workspaceNames()) if (e.target == "workspace." + w.toLower()) return "workspace." + w;
    }
    if (e.target.endsWith(".applyOpenEvolve")) return "evolve.appliedDocumentShown";
    const auto can = [&](const QString &event) { return offered(e.target, workspace, event); };
    if (!e.command.isEmpty()) {
        // The outcomes are listed from any command to the most exact.
        const auto outcomes = Tutorial::outcomesOf(e.command);
        for (int i = int(outcomes.size()) - 1; i > 0; --i)
            if (const QString event = outcomes[i].section('\t', 0, 0); can(event)) return event;
        if (e.target == consoleTarget || e.form) return "engine.commandSucceeded";
    }
    for (const auto event : {"target.activated", "target.changed"}) if (can(event)) return event;
    return e.edit ? "design.valueChanged" : "engine.commandSucceeded";
}

QString Recorder::title(const Entry &e)
{
    if (e.target == consoleTarget) return "Type a command";
    if (e.target.startsWith("workspace.")) return "Go to " + nameOf(e.target);
    if (e.target.isEmpty()) return e.text.isEmpty() ? QString("Send a command") : e.text;
    if (e.value == "on" || e.value == "off") return "Turn " + e.value + " " + nameOf(e.target);
    return (e.value.isEmpty() ? "Choose " : "Set ") + nameOf(e.target);
}

QString Recorder::text(const Entry &e)
{
    const QString name = "\"" + nameOf(e.target) + "\"";
    if (e.target == consoleTarget) return "Type \"" + e.command + "\" in the console and press Enter.";
    if (e.target.isEmpty()) return e.text.isEmpty() ? "Send \"" + e.command + "\"." : e.text + ".";
    const auto *entry = entryOf(e.target);
    QString how, what;
    if (entry) {
        how = guideSteps(*entry).value(0);
        what = sentences(entry->what).value(0);
    } else if (const auto *t = Tutorial::findTarget(e.target)) what = t->description;
    if (e.value == "on" || e.value == "off") how = "Turn " + name + " " + e.value + ".";
    else if (!e.value.isEmpty()) how = isPath(e.value) ? "Set " + name + "." : "Set " + name + " to " + e.value + ".";
    else if (how.isEmpty() || (entry && entry->act == "toggle")) how = "Choose " + name + ".";
    return (how + " " + what).remove('`').trimmed();
}

QList<Recorder::Line> Recorder::lines() const
{
    QList<Line> lines;
    for (const auto &e : list_) {
        if (!e.failure.isEmpty()) lines << Line{e.failure, false};
        else if (e.isStep()) lines << Line{title(e) + (e.value.isEmpty() || e.value == "on" || e.value == "off" || isPath(e.value) ? QString() : ": " + e.value), true};
    }
    return lines;
}

QList<QJsonObject> Recorder::steps() const
{
    QList<QJsonObject> steps;
    for (const auto &e : list_) {
        if (!e.isStep()) continue;
        QJsonObject o{{"kind", "action"}, {"title", title(e)}, {"text", text(e)}, {"complete", complete(e)}, {"recorded", true}};
        if (const QString w = placeOf(e.target, e.workspace); !w.isEmpty()) o.insert("workspace", w);
        if (!e.target.isEmpty()) o.insert("target", e.target);
        steps << o;
    }
    return steps;
}

int Recorder::count() const
{
    int n = 0;
    for (const auto &e : list_) n += e.isStep();
    return n;
}

} // namespace Learn
