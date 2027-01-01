// D-297 Task 40: what the maker offers for a step.
#include "unit.h"
#include "learn/draft.h"
#include "learn/exercisemake.h"
#include "learn/index.h"
#include "learn/stepchoices.h"
#include "tutorial/activity.h"
#include "tutorial/lesson.h"
#include "tutorial/practice.h"

#include <QJsonArray>
#include <QRegularExpression>
#include <QSet>

using namespace Learn;

namespace {

QStringList events(const QString &target, const QString &workspace, bool design = false, bool exercise = false)
{
    QStringList list;
    for (const auto &c : doneChoices({target, workspace, design, exercise})) list << c.event;
    return list;
}

} // namespace

UNIT_SUITE(learnStepChoices)
{
    // Every label leads back to its own target.
    QSet<QString> labels;
    QStringList wrong;
    for (const auto &c : controlChoices()) {
        labels << c.label.toLower();
        if (controlTyped(c.label) != c.target || controlLabel(c.target) != c.label || controlWorkspace(c.target) != c.workspace) wrong << c.target;
    }
    u.check(controlChoices().size() > 1000 && labels.size() == controlChoices().size() && wrong.isEmpty(), "each label names one control " + wrong.mid(0, 5).join(", "));
    u.check(controlTyped(" refine (evolve) ") == "evolve.refine" && controlTyped("feature:Plate") == "feature:Plate" && controlTyped("editor.line:3") == "editor.line:3"
                && controlTyped("editor.line:x").isEmpty() && controlTyped("no such thing").isEmpty() && controlTyped("").isEmpty(),
            "a typed name or target is understood, anything else is not");
    u.check(controlWorkspace("feature:Plate") == "Design" && controlWorkspace("editor.line:3") == "Editor" && controlWorkspace("workspace.design").isEmpty(), "a target tells its workspace");

    u.check(events("evolve.refine", "Evolve").contains("target.activated") && !events("evolve.refine", "Evolve").contains("target.changed"), "a button is pressed");
    u.check(events("evolve.runCount", "Evolve").contains("target.changed") && !events("evolve.runCount", "Evolve").contains("target.activated"), "a field is changed");
    const auto none = events({}, {});
    u.check(!none.contains("target.activated") && !none.contains("target.changed") && none.contains("workspace.Design"), "without a control only events of the app are offered");
    const auto design = events("feature:Plate", "Design");
    u.check(design.contains("design.valueChanged") && !design.contains("engine.runSucceeded") && !design.contains("target.activated") && !design.contains("workspace.Design"),
            "the workspace limits the choices");
    u.check(!events({}, "Design").contains("design.detachedDocumentOpened") && events({}, "Design", true).contains("design.detachedDocumentOpened")
                && !events({}, "Editor").contains("evolve.appliedPracticeShown") && events({}, "Editor", false, true).contains("evolve.appliedPracticeShown"),
            "what needs a practice design or an exercise waits for it");
    bool plain = true;
    for (const auto &c : doneChoices({"evolve.refine", {}, true, true}))
        plain &= c.text.endsWith('.') && !c.text.contains("the step's target") && Tutorial::findEvent(c.event)->needs.isEmpty() && c.event != "continue";
    u.check(plain, "each choice is a sentence, and none needs another kind of step");

    // Task 42: one type of question turned into another.
    QStringList types;
    for (const auto &k : quizKinds()) types << k.type;
    u.check(types == Tutorial::quizTypes(), "every type of question is offered");
    const QJsonObject multi{{"type", "multi"}, {"question", "Which?"}, {"explanation", "Both."},
        {"choices", QJsonArray{QJsonObject{{"text", "A"}}, QJsonObject{{"text", "B"}, {"correct", true}}, QJsonObject{{"text", "C"}, {"correct", true}, {"feedback", "Not C."}}}}};
    const auto single = quizAs(multi, "single").value("choices").toArray();
    u.check(single.size() == 3 && single[1].toObject().value("correct").toBool() && !single[2].toObject().contains("correct")
                && single[2].toObject().value("feedback") == "Not C.", "one right answer keeps the first one right, and every choice");
    for (const auto &k : quizKinds()) {
        const auto q = quizAs(multi, k.type);
        QStringList left;
        for (const char *key : {"choices", "answer", "regions", "text", "blanks", "target"}) if (q.contains(key)) left << key;
        const QStringList own = k.type == "hotspot" ? QStringList{"regions", "target"} : k.type == "blank" ? QStringList{"text", "blanks"}
                                : k.type == "numeric" ? QStringList() : QStringList{"choices"};
        u.check(q.value("type") == k.type && q.value("question") == "Which?" && q.value("explanation") == "Both." && left == own,
                k.type + " keeps the question and holds only its own fields: " + left.join(", "));
        if (k.type != "single" && k.type != "multi") u.check(quizAs(q, k.type) == q, k.type + " as itself is unchanged");
    }
    const QStringList gaps{"gap1", "gap2"};
    const QString stored = "{value:total_energy} is {{blank:gap1}} times {{blank:gap2}} of {gap3}";
    u.check(gapsShown(stored, gaps) == "{value:total_energy} is {gap1} times {gap2} of {gap3}" && gapsStored(gapsShown(stored, gaps), gaps) == stored,
            "a gap is shown short and stored in full");

    // What the engine publishes, by name.
    const QJsonObject state{{"total_energy", "6"}, {"total_area", "5.5"}, {"bodies", QJsonArray{QJsonObject{{"ordinal", "2"}, {"volume", "1"}}}},
        {"quantities", QJsonArray{QJsonObject{{"name", "lift"}, {"value", "0.5"}}}},
        {"parameters", QJsonArray{QJsonObject{{"name", "gui_x"}, {"value", "1"}}, QJsonObject{{"name", "angle"}, {"value", "60"}}, QJsonObject{{"name", "word"}, {"value", "abc"}}}}};
    QStringList values;
    for (const auto &v : publishedChoices(state)) values << v.path + "=" + v.label + "=" + v.value;
    u.check(values == QStringList({"total_energy=Total energy=6", "total_area=Total area=5.5", "bodies[2].volume=Volume of body 2=1",
                                   "quantities[lift].value=Quantity lift=0.5", "parameters[angle].value=Parameter angle=60"}),
            "the published numbers have names: " + values.join(", "));
    const auto empty = publishedChoices({});
    u.check(empty.size() == 2 && empty[0].value.isEmpty() && valueLabel("design:x") == "design:x", "without a model energy and area are still offered");

    // What a goal can measure and wait for (Task 44).
    values.clear();
    const auto read = [](const QString &path) { return path == "gone" ? std::nullopt : std::optional<QString>(path == "parameterValues.AR" ? "2" : "minimum"); };
    for (const auto &v : goalChoices(QJsonObject{{"counts", QJsonObject{{"facets", 24}}}}, {"parameterValues.AR", "stability.verdict", "gone", "features.End drop.suppressed"}, read))
        values << v.path + "=" + v.label + "=" + v.value;
    u.check(values == QStringList({"total_energy=Total energy=", "total_area=Total area=", "counts.facets=Number of facets=24", "design:parameterValues.AR=Design parameter AR=2",
                                   "design:stability.verdict=Stability verdict=minimum", "design:features.End drop.suppressed=End drop suppressed=minimum"}),
            "a goal can use the engine and the design: " + values.join(", "));
    u.check(suggestedTolerance("total_energy", 4.836) == 0.05 && suggestedTolerance("total_energy", -120) == 1 && suggestedTolerance("total_energy", 0) > 0
                && suggestedTolerance("counts.facets", 24) == 0 && suggestedTolerance("design:checks.guard_missing", 1) == 0, "a tolerance is suggested");
    QStringList seen = Tutorial::outcomesOf("g 10; ") + Tutorial::outcomesOf("r") + Tutorial::outcomesOf("go 5") + Tutorial::outcomesOf("go 5") + Tutorial::outcomesOf("load \"C:/me/a.fe\"");
    QStringList outcomes;
    for (const auto &o : outcomeChoices(seen)) outcomes << o.label;
    u.check(outcomes == QStringList({"\"g 10\" finished", "A run finished", "\"r\" finished", "The mesh was refined", "\"go 5\" finished", "A model was loaded"}),
            "outcomes are offered once, and no file of this computer: " + outcomes.join(", "));
    const QString odd = "print total_energy*(1+2) >> \"a.txt\"";
    const QRegularExpression finds(outcomePattern(odd + ";"));
    u.check(finds.match("  " + odd + " ; ").hasMatch() && !finds.match(odd + "x").hasMatch() && outcomeLabel("engine.commandSucceeded", outcomePattern(odd)) == "\"" + odd + "\" finished"
                && outcomeLabel("engine.commandSucceeded", "^(g|go) 5$").startsWith("A command like"), "a command is found by its own text and shown as typed");

    // FIX-500: a pattern for more than the recorded command.
    const QString dumped = "dump \"C:/me/a.dmp\"";
    const auto same = tryPattern(outcomePattern(dumped), dumped), wide = tryPattern("^\\s*dump\\s+\".+\"\\s*;?\\s*$", dumped), other = tryPattern("^\\s*list", dumped);
    u.check(commandOf(outcomePattern(dumped)) == dumped && commandOf("^dump.*$").isEmpty(), "a pattern made here gives its command back");
    u.check(same.usable && same.matches && wide.usable && wide.matches && wide.text == "Matches the recorded command: " + dumped, "a wider pattern still matches: " + wide.text);
    u.check(QRegularExpression("^\\s*dump\\s+\".+\"\\s*;?\\s*$").match("dump \"D:/mine/b.dmp\"").hasMatch(), "and it matches another file");
    u.check(other.usable && !other.matches && other.text == "Does not match the recorded command: " + dumped, other.text);
    const auto broken = tryPattern("dump (", dumped), unknown = tryPattern("^my_report\\b", {});
    u.check(!broken.usable && broken.text.startsWith("This is not a regular expression: "), broken.text);
    u.check(unknown.usable && !unknown.matches && unknown.text.startsWith("There is no recorded command"), unknown.text);
    for (const char *p : {"", ".*", "^.*$", ".", "^", "$", ".+", "\\w", "[a-z]", "(?i)[A-Z]+", "\\s*", "dump|.*", "^(?!quit)", ".{3,}", "^\\s*.*;?\\s*$", "(g|go)?"})
        u.check(!tryPattern(p, dumped).usable, QString("\"%1\" matches every command and is refused").arg(p));
    for (const char *p : {"\\bsolve\\b", "(g|go)\\s*\\d+\\s*;\\s*v", "^\\s*'?g(o)?'?\\b", "cp-[0-9]", "facet\\[[0-9]+\\]\\.area", "^\\s*procedure\\s+my_report\\s*\\(\\s*\\)\\s*\\{[\\s\\S]+\\}\\s*;?\\s*$", "r"})
        u.check(tryPattern(p, {}).usable, QString("\"%1\" is accepted").arg(p));

    // The files of a blank or repair step (Task 43).
    const QJsonArray two{QJsonObject{{"id", "b"}, {"solution", "2"}}, QJsonObject{{"id", "a"}, {"check", QJsonObject{{"accept", QJsonArray{"one"}}}}}};
    const QByteArray templ = "x {{blank:a}} y {{blank:b}}\n{{blank:c}}";
    QList<Tutorial::BlankRange> at;
    const QByteArray full = filledIn(templ, two, true, &at);
    u.check(full == "x one y 2\n{{blank:c}}" && at[0].begin == 8 && at[0].end == 9 && at[1].begin == 2 && markedUp(full, two, at) == templ,
            "answers go into a file and out again");
    u.check(filledIn(templ, two, false) == "x  y \n{{blank:c}}", "the learner's file has the blanks empty");
    const QString message = "Edge 12 (line 4): vertex 9 not defined. a\\b";
    u.check(QRegularExpression("^" + problemPattern(message) + "$").match(message).hasMatch()
                && !QRegularExpression(problemPattern(message)).match("Edge 12 line 4: vertex 9 not defined!").hasMatch(), "an error is found by its own text");
    Draft files;
    files.addFile("Cube.fe", "1");
    files.addFile("cube-2.fe", "2");
    u.check(freeName(files, "cube.fe", "3") == "cube-3.fe" && freeName(files, "Cube.fe", "1") == "Cube.fe", "a file does not take the name of another");

    // The solved file must pass and the learner's must not.
    const auto run = [](bool accepted, const char *volume = "1") {
        Tutorial::EngineRun r;
        r.accepted = accepted;
        if (!accepted) r.firstError = "line 3: syntax error";
        else r.state = QJsonObject{{"counts", QJsonObject{{"edges", 12}}}, {"bodies", QJsonArray{QJsonObject{{"ordinal", "1"}, {"target_volume", volume}}}}};
        return r;
    };
    Tutorial::Exercise fill, mend;
    fill.blanks << Tutorial::BlankDef{"b", "B", {"token", {"2"}}, {}, {}, "2", {}};
    mend.repair.problem = "syntax";
    const QList<Tutorial::BlankRange> place{{8, 9, false}};
    const auto made = [&](const Tutorial::Exercise &e, const Tutorial::EngineRun &solved, const Tutorial::EngineRun &start, const char *answer = "2") {
        return compareRuns(e, {answer}, place, solved, start);
    };
    u.check(made(fill, run(true), run(false)).ok && made(fill, run(true), run(true, "3")).ok && made(mend, run(true), run(false)).ok, "they differ");
    u.check(!made(fill, run(true), run(true)).ok && !made(mend, run(true), run(true, "3")).ok, "a text the engine takes either way is no exercise");
    u.check(!made(fill, run(false), run(false)).ok && !made(mend, run(false), run(false)).ok && !made(fill, run(true), run(false), "3").ok,
            "a solved file that fails, or an answer that is not accepted, is told");
    Tutorial::EngineRun unrun = run(false);
    unrun.infrastructure = true;
    u.check(made(mend, run(true), unrun).text.startsWith("Could not check"), "an engine that did not run proves nothing");
    fill.engine = mend.engine = {{"bodies[1].target_volume", 1, 1e-9, "", ""}};
    u.check(made(fill, run(true), run(true, "0")).ok && made(mend, run(true), run(true, "0")).ok && !made(mend, run(true), run(true)).ok
                && !made(fill, run(true, "2"), run(false)).ok, "with a value to read it is the value that must differ");
    QStringList loaded;
    for (const auto &v : loadedChoices(run(true).state)) loaded << v.label + "=" + v.value;
    u.check(loaded == QStringList({"Number of edges=12", "Target volume of body 1=1"}), "the values of a loaded file have names: " + loaded.join(", "));

    // What the bundled tutorials use is offered.
    QStringList missing;
    int actions = 0;
    for (const auto &e : bundled().entries()) {
        QList<Tutorial::Diagnostic> problems;
        const auto lesson = Tutorial::load(e.path, &problems);
        bool exercise = false;
        for (const auto &s : lesson.steps) {
            if (s.kind == "action") {
                ++actions;
                if (!events(s.target, s.workspace, !lesson.practiceDesign.isEmpty(), exercise).contains(s.complete))
                    missing << e.id + "/" + s.instanceId + " " + s.target + " " + s.workspace + " " + s.complete;
            }
            exercise |= s.exercise.present();
        }
    }
    u.check(actions > 30 && missing.isEmpty(), QString("%1 action steps, not offered: %2").arg(actions).arg(missing.join("; ")));
}
