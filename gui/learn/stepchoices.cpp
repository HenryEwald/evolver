// D-297 Task 40: the maker's choices for a step (see stepchoices.h).
#include "learn/stepchoices.h"

#include "help/controlhelp.h"
#include "tutorial/exercise.h"
#include "tutorial/lesson.h"

#include <QHash>
#include <QJsonArray>
#include <QRegularExpression>
#include <QSet>
#include <algorithm>
#include <cmath>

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
    if (const QString blank = Tutorial::blankTarget(target); !blank.isEmpty()) return "Blank " + blank + " in the datafile";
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

const QList<QuizKind> &quizKinds()
{
    static const QList<QuizKind> list = {{"single", "One right answer"}, {"multi", "Several right answers"}, {"numeric", "A number"},
                                         {"hotspot", "Click a place"}, {"blank", "Fill in"}};
    return list;
}

const QList<QuizKind> &quizPlaces()
{
    static const QList<QuizKind> list = {{"contact-line", "Contact line"}, {"free-surface", "Free surface"}, {"wall", "Wall"}};
    return list;
}

QJsonObject quizAs(const QJsonObject &quiz, const QString &type)
{
    QJsonObject o{{"type", type}};
    for (const char *key : {"question", "explanation", "in"})
        if (quiz.contains(key)) o.insert(key, quiz.value(key));
    const QString was = quiz.value("type").toString();
    if (type == "single" || type == "multi") {
        auto choices = quiz.value("choices").toArray();
        while (choices.size() < 2) choices << QJsonObject{{"text", ""}};
        bool one = false;
        for (int i = 0; type == "single" && i < choices.size(); ++i) {   // the first right one stays right
            auto c = choices[i].toObject();
            if (!c.value("correct").toBool()) continue;
            if (one) c.remove("correct");
            one = true;
            choices[i] = c;
        }
        o.insert("choices", choices);
    } else if (type == was) {
        return quiz;
    } else if (type == "hotspot") {
        QJsonArray regions;
        for (const auto &p : quizPlaces()) regions << QJsonObject{{"id", p.type}};
        o.insert("target", "evolve.viewport");
        o.insert("regions", regions);
    } else if (type == "blank") {
        o.insert("text", "");
        o.insert("blanks", QJsonArray());
    }
    return o;
}

QString gapsShown(const QString &text, const QStringList &ids)
{
    QString out = text;
    for (const auto &id : ids) out.replace("{{blank:" + id + "}}", "{" + id + "}");
    return out;
}

QString gapsStored(const QString &shown, const QStringList &ids)
{
    QString out = shown;
    for (const auto &id : ids) out.replace("{" + id + "}", "{{blank:" + id + "}}");
    return out;
}

QString valueLabel(const QString &path)
{
    if (path == "total_energy") return "Total energy";
    if (path == "total_area") return "Total area";
    if (path == "space_dimension") return "Space dimension";
    if (path.startsWith("counts.")) return "Number of " + path.mid(7);
    static const QHash<QString, QString> design{{"activeShape", "Active fluid shape"}, {"checks.errors", "Errors in Checks"},
        {"closedProfiles", "Closed profiles"}, {"openChains", "Open chains"},
        {"convertedWalls", "Converted walls"},
        {"stepReferences", "STEP references in mm"}, {"uniformGravity", "Uniform gravity"},
        {"accelerationModel", "Acceleration field"},
        {"extrusions", "Solid extrusions"}, {"revolutions", "Solid revolutions"},
        {"checks.warnings", "Warnings in Checks"}, {"report.state", "Results report"},
        {"stability.verdict", "Stability verdict"}, {"stability.negative", "Negative eigenvalues"}, {"stability.lowest", "Lowest eigenvalue"},
        {"stability.newton", "Last Newton step"}, {"stability.mode", "Mode shown"}, {"stability.surface", "Surface shown by Stability"},
        {"stability.perturb", "Perturbation"}, {"stability.plusEnergy", "Energy of the plus side"}, {"stability.minusEnergy", "Energy of the minus side"},
        {"limitSearch.result", "Limit search result"}, {"limitSearch.parameter", "Limit search parameter"}, {"limitSearch.lower", "Limit, lower end"},
        {"limitSearch.upper", "Limit, upper end"}, {"limitSearch.width", "Limit, width of the bracket"}, {"limitFamily.result", "Limit family result"},
        {"limitFamily.cases", "Limit family cases"}, {"limitFamily.bracketed", "Limit family cases bracketed"}, {"limitFamily.unresolved", "Limit family cases unresolved"},
        {"sweepSetup.body", "Sweep body"}, {"sweepSetup.variable", "Sweep variable"}, {"sweepSetup.from", "Sweep from"},
        {"sweepSetup.to", "Sweep to"}, {"sweepSetup.step", "Sweep step"}, {"sweep.result", "Sweep"}, {"sweep.rows", "Sweep rows"},
        {"regimeSetup.shapes", "Regime map shapes"}, {"regimeSetup.angles", "Regime map angles"}, {"regimeSetup.stage", "Regime map stage"},
        {"regimeMap.result", "Regime map"}, {"regimeMap.points", "Regime map points"}, {"regimeMap.cells", "Regime map cells"},
        {"regimeMap.winners", "Shapes that win in the regime map"},
        {"sequence.folder", "Sequence folder"}, {"sequence.file", "Sequence file"}, {"sequence.state", "Sequence frame state"},
        {"sequence.frames", "Sequence frames"}, {"sequence.missing", "Sequence frames missing"}, {"sequence.curvature", "Mean curvature of the frame"},
        {"agent.state", "Agent"}, {"agent.client", "Agent client"}, {"agent.project", "Agent's project folder"}, {"agent.level", "Agent may"},
        {"agent.messages", "Messages to the agent"}, {"agent.replies", "Replies of the agent"},
        {"research.project", "Research project"}, {"research.selected", "Research target selected"}, {"research.report", "Research report"}};
    if (path.startsWith("design:")) {
        const QString what = path.mid(7);
        if (what.startsWith("liquid.")) return "Liquid in " + what.mid(7);
        if (what.startsWith("wallAngle.")) return "Wall angle in degrees for " + what.mid(10);
        if (what.startsWith("parameterValues.")) return "Design parameter " + what.mid(16);
        if (what.startsWith("parameters.")) return "Expression of design parameter " + what.mid(11);
        if (what.startsWith("features.") && what.endsWith(".suppressed")) return what.mid(9, what.size() - 20) + " suppressed";
        if (what.startsWith("runtime.")) return what.mid(8) + " is a runtime parameter";
        if (what.startsWith("sweep.first.")) return "First sweep row, " + what.mid(12);
        if (what.startsWith("sweep.last.")) return "Last sweep row, " + what.mid(11);
        if (what.startsWith("report.row.")) return "Results table: " + what.mid(11).replace('_', ' ');
        if (what.startsWith("report.force.")) return "Force on " + what.mid(13);
        if (what.startsWith("report.workForce.")) return "Virtual work force for " + what.mid(17);
        return design.value(what, path);
    }
    static const QRegularExpression item("^(bodies|quantities|parameters)\\[([^\\]]+)\\]\\.(volume|pressure|value|target_volume)$");
    const auto m = item.match(path);
    if (!m.hasMatch()) return path;
    const QString list = m.captured(1), name = m.captured(2), what = m.captured(3);
    if (list == "bodies" && what == "target_volume") return "Target volume of body " + name;
    if (list == "bodies" && what != "value") return (what == "volume" ? "Volume of body " : "Pressure of body ") + name;
    if (list == "quantities" && what == "value") return "Quantity " + name;
    if (list == "parameters" && what == "value") return "Parameter " + name;
    return path;
}

QList<ValueChoice> publishedChoices(const QJsonObject &state)
{
    QList<ValueChoice> list;
    const auto add = [&](const QString &path, bool always = false) {
        const QString value = Tutorial::stateValue(state, path);
        bool number = false;
        value.toDouble(&number);
        if (number || always) list << ValueChoice{path, valueLabel(path), number ? value : QString()};
    };
    add("total_energy", true);
    add("total_area", true);
    for (const auto b : state.value("bodies").toArray()) {
        const QString at = "bodies[" + b.toObject().value("ordinal").toVariant().toString() + "]";
        add(at + ".volume");
        add(at + ".pressure");
    }
    for (const auto q : state.value("quantities").toArray()) add("quantities[" + q.toObject().value("name").toString() + "].value");
    // The app keeps some of its own numbers in parameters.
    for (const auto p : state.value("parameters").toArray())
        if (const QString name = p.toObject().value("name").toString(); !name.startsWith("gui_")) add("parameters[" + name + "].value");
    return list;
}

QList<ValueChoice> loadedChoices(const QJsonObject &state)
{
    QList<ValueChoice> list;
    const auto add = [&](const QString &path) {
        const QString value = Tutorial::stateValue(state, path);
        bool number = false;
        value.toDouble(&number);
        if (number) list << ValueChoice{path, valueLabel(path), value};
    };
    add("space_dimension");
    for (const char *what : {"vertices", "edges", "facets", "bodies"}) add(QString("counts.") + what);
    for (const auto b : state.value("bodies").toArray())
        add("bodies[" + b.toObject().value("ordinal").toVariant().toString() + "].target_volume");
    // A body's volume and pressure are not calculated before a run.
    for (const auto &c : publishedChoices(state))
        if (!c.value.isEmpty() && !c.path.startsWith("bodies[")) list << c;
    return list;
}

QList<ValueChoice> goalChoices(const QJsonObject &state, const QStringList &design, const std::function<std::optional<QString>(const QString &)> &read)
{
    auto list = publishedChoices(state);
    for (const char *what : {"vertices", "edges", "facets", "bodies"}) {
        const QString path = QString("counts.") + what, value = Tutorial::stateValue(state, path);
        if (!value.isEmpty()) list << ValueChoice{path, valueLabel(path), value};
    }
    for (const auto &path : design)
        if (const auto value = read(path)) list << ValueChoice{"design:" + path, valueLabel("design:" + path), *value};
    return list;
}

bool isCount(const QString &path)
{
    static const QRegularExpression count("^(counts\\.\\w+|space_dimension|design:(convertedWalls|stepReferences|closedProfiles|openChains|extrusions|revolutions|checks\\.\\w+|stability\\.(negative|mode)|limitFamily\\.(cases|bracketed|unresolved)|sweep\\.rows|regimeMap\\.(points|cells)|sequence\\.(frames|missing)))$");
    return count.match(path).hasMatch();
}

double suggestedTolerance(const QString &path, double value)
{
    if (isCount(path)) return 0;
    return value == 0 ? 0.001 : QString::number(std::abs(value) / 100, 'g', 1).toDouble();
}

QString outcomePattern(const QString &command)
{
    QString text = command.trimmed();
    while (text.endsWith(';')) text = text.chopped(1).trimmed();
    return "^\\s*" + QRegularExpression::escape(text) + "\\s*;?\\s*$";
}

QString commandOf(const QString &pattern)
{
    static const QRegularExpression ends("^\\^\\\\s\\*(.+)\\\\s\\*;\\?\\\\s\\*\\$$"), escaped("\\\\(.)");
    const QString command = ends.match(pattern).captured(1).replace(escaped, "\\1");
    return outcomePattern(command) == pattern ? command : QString();
}

PatternTry tryPattern(const QString &pattern, const QString &recorded)
{
    PatternTry t;
    const QRegularExpression finds(pattern);
    if (!finds.isValid()) {
        t.text = QString("This is not a regular expression: %1, at character %2.").arg(finds.errorString()).arg(finds.patternErrorOffset() + 1);
        return t;
    }
    // Commands that have nothing in common but being commands. None is short,
    // so "any three letters" counts as every command too.
    static const QStringList unrelated = {"refine edge[3]", "hessian_seek", "print total_area; r; g 5", "set facet color red where id == 1",
                                          "my_procedure(2)", "dump \"cube.dmp\"", "{ u; V 3 } 4", "scale := 0.25", "zoom_vertex 12"};
    t.usable = false;
    for (const auto &c : unrelated) t.usable |= !finds.match(c).hasMatch();
    t.matches = !recorded.isEmpty() && finds.match(recorded).hasMatch();
    if (!t.usable) t.text = "This matches every command. Keep a part that only the wanted command has.";
    else if (recorded.isEmpty()) t.text = "There is no recorded command to compare with. Run it while Test or Record is on.";
    else t.text = (t.matches ? "Matches the recorded command: " : "Does not match the recorded command: ") + recorded;
    return t;
}

QString outcomeLabel(const QString &event, const QString &pattern)
{
    if (!pattern.isEmpty()) {
        // A pattern made here is shown as the command it finds.
        const QString command = commandOf(pattern);
        return !command.isEmpty() ? QString("\"%1\" finished").arg(command) : "A command like " + pattern + " finished";
    }
    if (event == "model.loaded") return "A model was loaded";
    if (event == "engine.refineSucceeded") return "The mesh was refined";
    if (event == "engine.stepSucceeded") return "A step finished";
    if (event == "engine.runSucceeded") return "A run finished";
    if (event == "engine.commandSucceeded") return "Any command finished";
    return event;
}

QList<OutcomeChoice> outcomeChoices(const QStringList &seen)
{
    QList<OutcomeChoice> list;
    QSet<QString> had;
    for (const auto &s : seen) {
        const QString event = s.section('\t', 0, 0), command = s.section('\t', 1);
        // A load names a file on this computer, so only the outcome itself is offered.
        const bool any = event != "engine.commandSucceeded";
        if (!any && command.trimmed().startsWith("load ")) continue;
        const QString pattern = any ? QString() : outcomePattern(command), label = outcomeLabel(event, pattern);
        if (had.contains(label)) continue;
        had << label;
        list << OutcomeChoice{event, pattern, label};
    }
    return list;
}

} // namespace Learn
