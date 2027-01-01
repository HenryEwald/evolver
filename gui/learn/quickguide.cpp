#include "learn/quickguide.h"

#include <QRegularExpression>

namespace Learn {
namespace {

QString workspaceTitle(const QString &workspace)
{
    return workspace.left(1).toUpper() + workspace.mid(1);
}

// The workspace, then the panel, menu or form when `how` opens by naming it.
QString placeOf(const Help::Entry &e)
{
    const QString workspace = e.workspace == "global" ? QStringLiteral("Any workspace") : workspaceTitle(e.workspace);
    static const QRegularExpression named(
        "^(?:This control|(?:Edit|Read) (?:the|this) row|Read it) in the "
        "([A-Z][A-Za-z ]*? (?:panel|menu|form|ribbon)|viewport (?:controls|menu))\\b");
    QString area = named.match(e.how).captured(1);
    if (area.isEmpty()) area = Help::opens(e);   // FIX-477: a control of a dialog
    if (area.isEmpty() && e.how.startsWith("This ribbon button")) area = "ribbon";
    if (area.startsWith(workspaceTitle(e.workspace) + " ")) area = area.mid(e.workspace.size() + 1);
    if (area.isEmpty()) return workspace;
    return workspace + " > " + area.left(1).toUpper() + area.mid(1);
}

// Many `how` texts only say what the control sends, so the guide states the
// action itself from the kind of control.
QString actionStep(const Help::Entry &e)
{
    const QString name = "\"" + e.title + "\"";
    if (e.act == "trigger") return "Choose " + name + ".";
    if (e.act == "set") return "Enter a value in " + name + ".";
    if (e.act == "toggle") return "Turn " + name + " on or off.";
    if (e.act == "select") return "Choose an option in " + name + ".";
    return e.workspace == "global" ? "Find " + name + " in the window."
                                   : "Find " + name + " in the " + workspaceTitle(e.workspace) + " workspace.";
}

} // namespace

QStringList guideSteps(const Help::Entry &e)
{
    QStringList steps = sentences(e.how);
    static const QStringList instructions{"Choose", "Click", "Double-click", "Edit", "Hover", "Open",
                                          "Press",  "Read",  "Select",       "Set",  "Type"};
    const QString first = steps.value(0).section(' ', 0, 0);
    if (!instructions.contains(first)) steps.prepend(actionStep(e));
    else if (first == "Open" && steps.size() == 1) steps << actionStep(e);
    // FIX-477: the way to the dialog comes first, then the action in it.
    else if (!Help::opens(e).isEmpty() && !instructions.contains(steps.value(1).section(' ', 0, 0))) steps.insert(1, actionStep(e));
    return steps;
}

QStringList sentences(const QString &text)
{
    static const QRegularExpression abbreviation("(?:^|[\\s(])(?:e\\.g|i\\.e|etc|vs|cf)\\.$");
    QStringList list;
    const QString s = text.simplified();
    int from = 0;
    bool code = false;
    for (int i = 0; i < s.size(); ++i) {
        if (s[i] == '`') code = !code;
        if (code || (s[i] != '.' && s[i] != '!' && s[i] != '?')) continue;
        int end = i + 1;
        while (end < s.size() && QString(")\"'").contains(s[end])) ++end;
        if (end >= s.size() || s[end] != ' ') continue;
        // "Applying... and Cancel" and "e.g. this" go on.
        const bool ellipsis = i > 0 && s[i - 1] == '.';
        if (ellipsis && end + 1 < s.size() && s[end + 1].isLower()) continue;
        if (abbreviation.match(s.mid(from, i + 1 - from)).hasMatch()) continue;
        list << s.mid(from, end - from);
        from = end + 1;
        i = end;
    }
    if (from < s.size()) list << s.mid(from);
    return list;
}

QString undoText(const QString &undo, const QStringList &effects)
{
    const QString text = undo.trimmed();
    if (text.isEmpty() || text == "none")
        return effects == QStringList{"none"} ? "It does not change the model, so there is nothing to undo."
                                              : "Undo does not take this back.";
    if (text == "design-stack") return "Undo in Design takes this back.";
    if (text == "engine-checkpoint")
        return "Undo does not take this back. Create a checkpoint first if you may want to return.";
    const QString sentence = text.left(1).toUpper() + text.mid(1);
    return QString(".!?").contains(sentence.back()) ? sentence : sentence + ".";
}

QuickGuide quickGuide(const Help::Entry &e, const Index &index)
{
    QuickGuide g;
    g.id = e.id;
    g.title = e.title;
    g.place = placeOf(e);
    g.what = e.what;
    g.steps = guideSteps(e);
    g.when = e.when;
    for (const auto &in : e.inputs) {
        QStringList limits{in.unit, in.range};
        limits.removeAll(QString());
        g.inputs << GuideInput{in.name, limits.join(", "), in.meaning};
    }
    g.undo = undoText(e.undo, e.effects);
    // A view control's command is only a "// Local ..." note.
    if (!e.command.startsWith("//")) g.command = e.command;
    g.shortcut = e.shortcut;
    g.manual = e.manual;
    for (const QString &id : e.related) {
        const auto *r = Help::find(id);
        // The same control in another place is not a related one.
        if (r && !(r->title == e.title && r->what == e.what)) g.related << GuideLink{r->id, r->title};
    }
    for (const auto *t : index.teaching(e.id)) g.tutorials << GuideLink{t->id, t->title};
    return g;
}

QList<GuideSection> QuickGuide::sections() const
{
    QList<GuideSection> list;
    auto add = [&list](const QString &heading, QStringList lines, bool numbered = false) {
        lines.removeAll(QString());
        if (!lines.isEmpty()) list << GuideSection{heading, lines, numbered};
    };
    add("Where it is", {place});
    add("What it does", {what});
    add("How to use it", steps, true);
    add("When to use it", {when});
    QStringList inputLines;
    for (const auto &in : inputs)
        inputLines << in.name + (in.limits.isEmpty() ? QString() : " (" + in.limits + ")")
                          + (in.meaning.isEmpty() ? QString() : ": " + in.meaning);
    add("Inputs", inputLines);
    add("Undo", {undo});
    add("Command", {command});
    add("Shortcut", {shortcut});
    return list;
}

} // namespace Learn

namespace Tutorial {

Lesson quickLesson(const Help::Entry &e)
{
    Step s;
    s.instanceId = s.moduleId = "where";
    // Empty when lessons have no such workspace (global and Research controls).
    const QString workspace = e.workspace.left(1).toUpper() + e.workspace.mid(1);
    if (knownWorkspace(workspace)) s.workspace = workspace;
    s.title = e.title;
    s.text = e.what;
    s.target = "control:" + e.id;
    s.complete = "continue";
    s.kind = inferKind(s);
    if (validManualLink(e.manual)) s.manual = e.manual;

    Lesson l;
    l.formatVersion = FormatVersion;
    l.id = "guide." + e.id;
    l.title = e.title;
    l.summary = e.shortText;
    l.tools = QStringList{e.id};
    l.steps << s;
    return l;
}

} // namespace Tutorial
