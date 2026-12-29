// D-297 Task 40: the maker's choices for a step (see stepchoices.h).
#include "learn/stepchoices.h"

#include "help/controlhelp.h"
#include "tutorial/lesson.h"

#include <QHash>
#include <QSet>
#include <algorithm>

namespace Learn {

const QList<ControlChoice> &controlChoices()
{
    static const QList<ControlChoice> list = [] {
        QList<ControlChoice> all;
        QSet<QString> named;
        const auto label = [](const QString &title, const QString &workspace) {
            return title + (workspace.isEmpty() ? QString(" (every workspace)") : " (" + workspace + ")");
        };
        for (const auto &t : Tutorial::targets()) {
            all << ControlChoice{t.id, label(t.label, t.workspace), t.workspace};
            named << t.id;
        }
        for (const auto &e : Help::catalog()) {
            const QString workspace = e.workspace == "global" ? QString() : e.workspace.left(1).toUpper() + e.workspace.mid(1);
            // The maker itself is not there for the learner.
            if (named.contains(e.id) || (!workspace.isEmpty() && !Tutorial::knownWorkspace(workspace)) || e.object.startsWith("maker")) continue;
            all << ControlChoice{"control:" + e.id, label(e.title, workspace), workspace};
        }
        QHash<QString, int> count;
        for (const auto &c : std::as_const(all)) ++count[c.label.toLower()];
        for (auto &c : all)
            if (count.value(c.label.toLower()) > 1) c.label += " " + c.target.mid(c.target.startsWith("control:") ? 8 : 0);
        std::sort(all.begin(), all.end(), [](const auto &a, const auto &b) { return a.label.compare(b.label, Qt::CaseInsensitive) < 0; });
        return all;
    }();
    return list;
}

QString controlLabel(const QString &target)
{
    for (const auto &c : controlChoices()) if (c.target == target) return c.label;
    return target;
}

QString controlWorkspace(const QString &target)
{
    if (!Tutorial::featureTarget(target).isEmpty()) return "Design";
    if (!Tutorial::blankTarget(target).isEmpty()) return "Editor";
    if (QString w; Tutorial::parameterisedTarget(target, &w)) return w;
    for (const auto &c : controlChoices()) if (c.target == target) return c.workspace;
    return {};
}

QString controlTyped(const QString &text)
{
    const QString t = text.trimmed();
    for (const auto &c : controlChoices())
        if (!c.label.compare(t, Qt::CaseInsensitive) || c.target == t) return c.target;
    QString problem;
    const bool parameter = Tutorial::parameterisedTarget(t, nullptr, &problem) && problem.isEmpty();
    return parameter || !Tutorial::featureTarget(t).isEmpty() || !Tutorial::blankTarget(t).isEmpty() ? t : QString();
}

namespace {

// Whether the target can be pressed, or holds a value. The rules of the
// loader, and for a named target what the help catalog says of it.
void targetUse(const QString &target, bool *press, bool *change)
{
    *press = *change = false;
    if (target.isEmpty() || !Tutorial::featureTarget(target).isEmpty() || !Tutorial::blankTarget(target).isEmpty()) return;
    if (Tutorial::parameterisedTarget(target)) {
        *change = !target.startsWith("editor.line:");
        return;
    }
    if (const QString id = Tutorial::controlTarget(target); !id.isEmpty()) {
        const auto *e = Help::find(id);
        *press = e && e->act == "trigger";
        *change = e && !e->act.isEmpty() && !*press;
        return;
    }
    const auto *t = Tutorial::findTarget(target);
    if (!t) return;
    const auto *e = Help::find(target);
    const QString act = e ? e->act : QString();
    // The workspace buttons are toggles, and Detach is a button of its panel.
    *press = act == "trigger" || act == "toggle" || !t->dock.isEmpty();
    *change = act == "set" || act == "select";
}

} // namespace

QList<DoneChoice> doneChoices(const DoneContext &c)
{
    bool press = false, change = false;
    targetUse(c.target, &press, &change);
    const auto in = [&](const QStringList &workspaces) { return c.workspace.isEmpty() || workspaces.contains(c.workspace); };
    QList<DoneChoice> list;
    for (const auto &e : Tutorial::events()) {
        bool ok = e.needs.isEmpty() && e.id != "continue" && e.id != "exercise.passed";
        if (e.id == "target.activated") ok = press;
        else if (e.id == "target.changed") ok = change;
        else if (e.id.startsWith("workspace.")) ok = c.workspace != e.id.mid(10);   // it is shown already
        else if (e.id == "evolve.appliedDocumentShown") ok = in({"Editor", "Design"});
        else if (e.id == "evolve.appliedPracticeShown") ok = c.afterExercise && in({"Editor"});
        else if (e.id == "design.detachedDocumentOpened") ok = c.practiceDesign && in({"Design"});
        else if (e.id == "design.valueChanged") ok = in({"Design"});
        else if (e.id == "engine.commandSucceeded") ok = in({"Evolve", "Design"});   // a study sends commands too
        else if (e.id == "model.loaded" || e.id.startsWith("engine.")) ok = ok && in({"Evolve"});
        if (ok) list << DoneChoice{e.id, doneText(e.id)};
    }
    return list;
}

QString doneText(const QString &event)
{
    const auto *e = Tutorial::findEvent(event);
    if (!e) return event;
    QString text = e->description;
    return text.replace("the step's target", "the control").replace("the lesson's", "the tutorial's");
}

} // namespace Learn
