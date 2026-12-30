// D-297 Task 47: events of the app become steps.
#include "unit.h"
#include "learn/advice.h"
#include "learn/draft.h"
#include "learn/recorder.h"
#include "tutorial/lesson.h"

using namespace Learn;

UNIT_SUITE(learnRecorder)
{
    using E = RecordEvent;
    const auto use = [](int turn, const QString &target, const QString &value = {}, const QString &workspace = "Evolve") {
        return E{E::Use, turn, workspace, target, {}, value, {}};
    };
    const auto action = [](int turn, const QString &target, const QString &title, const QString &origin) { return E{E::Action, turn, "Evolve", target, title, {}, origin}; };
    const auto command = [](int turn, const QString &text, const QString &origin) { return E{E::Command, turn, "Evolve", {}, text, {}, origin}; };
    const auto finished = [](const QString &outcome = "ok") { return E{E::Finished, 0, {}, {}, outcome, {}, {}}; };
    const auto edit = [](int turn, const QString &target, const QString &what) { return E{E::Edit, turn, "Design", target, what, {}, {}}; };
    const auto workspace = [](int turn, const QString &from, const QString &to) { return E{E::Workspace, turn, from, {}, to, {}, {}}; };
    const auto run = [](const QList<E> &events) {
        Recorder r;
        for (const auto &e : events) r.add(e);
        return r;
    };
    // "target complete", for each step.
    const auto steps = [&](const QList<E> &events) {
        QStringList list;
        for (const auto &s : run(events).steps()) list << s.value("target").toString() + " " + s.value("complete").toString();
        return list;
    };
    const auto is = [&](const QList<E> &events, const QStringList &wanted, const QString &what) {
        const auto got = steps(events);
        u.check(got == wanted, what + ": " + got.join(", "));
    };

    // One press seen by three sources, in any order.
    is({action(1, "control:evolve.ribbon.refine", "Refine whole mesh", "Refine"), command(1, "'r'", "Refine"), use(1, "evolve.refine"), finished()},
       {"evolve.refine engine.refineSucceeded"}, "a press, its action and its command are one step");
    is({use(1, "evolve.refine"), action(1, "control:evolve.ribbon.refine", "Refine whole mesh", "Refine"), command(1, "'r'", "Refine"), finished()},
       {"evolve.refine engine.refineSucceeded"}, "also when the press is seen first");
    is({command(1, "go 5", "Run"), use(1, "evolve.run"), finished()}, {"evolve.run engine.runSucceeded"}, "a run");
    is({command(1, "g 10", "Console"), finished(), command(2, "go 5", "Console"), finished()},
       {"evolve.consoleInput engine.commandSucceeded", "evolve.consoleInput engine.runSucceeded"}, "each command typed is a step");
    is({use(1, "evolve.consoleInput", "g 1")}, {}, "what is typed in the console and not sent is none");

    // Fields.
    is({use(1, "evolve.runCount", "5"), use(3, "evolve.runCount", "8")}, {"evolve.runCount target.changed"}, "changes of one field merge");
    const auto field = run({use(1, "evolve.runCount", "5"), use(3, "evolve.runCount", "8")});
    u.check(field.steps().first().value("text").toString().startsWith("Set \"Run count\" to 8."), "with the last value: " + field.steps().first().value("text").toString());
    is({use(1, "evolve.runCount", "5"), use(2, "evolve.refine"), use(3, "evolve.runCount", "8")},
       {"evolve.runCount target.changed", "evolve.refine target.activated", "evolve.runCount target.changed"}, "but not across another step");
    is({use(3, "evolve.refine"), use(2, "evolve.runCount", "5")}, {"evolve.runCount target.changed", "evolve.refine target.activated"},
       "a value that is known late stays before the press that followed it");
    is({edit(1, "control:design.spinSpeed", "Set speed"), use(1, "control:design.spinSpeed", "2", "Design"), edit(4, "control:design.spinSpeed", "Set speed"),
        use(4, "control:design.spinSpeed", "3", "Design")}, {"control:design.spinSpeed target.changed"}, "a Design edit and its field are one step, and merge");
    is({command(1, "a := 1", "Inspector"), use(1, "evolve.inspector:a", "1"), finished(), command(2, "a := 2", "Inspector"), use(2, "evolve.inspector:a", "2"), finished()},
       {"evolve.inspector:a target.changed"}, "so are the commands of one Inspector field");
    is({edit(1, "", "Move feature"), edit(2, "", "Move feature"), edit(3, "", "Delete feature")}, {" design.valueChanged", " design.valueChanged"}, "an edit without a control is a step");
    const auto secret = run({use(1, "control:design.stlExport_unit", "C:\\Users\\me\\x.stl", "Design")}).steps().first();
    u.check(!secret.value("text").toString().contains("Users"), "a path of this computer is not written down");

    // Workspaces.
    const auto moved = run({workspace(1, "Evolve", "Design"), use(1, "workspace.design", "on")}).steps();
    u.check(moved.size() == 1 && moved[0].value("complete") == "workspace.Design" && moved[0].value("workspace") == "Evolve" && moved[0].value("title") == "Go to Design" && moved[0].value("text").toString().startsWith("Choose \"Design\"."),
            "a change of workspace is done in the one it leaves");
    is({use(1, "design.applyOpenEvolve", {}, "Design"), workspace(1, "Design", "Evolve")}, {"design.applyOpenEvolve evolve.appliedDocumentShown"},
       "a press that also changes the workspace stays one step");

    // What is not the author's, or did not work.
    is({command(1, "dump", "Autosave"), finished(), command(1, "dump", "Checkpoint"), finished(), command(1, "g", "Agent (test)"), finished(), action(1, "evolve.refine", "Refine", "Agent"),
        command(1, "view", "System"), finished(), command(1, "x", "section plane"), finished()}, {}, "the agent's and the app's own commands are left out");
    const auto failed = run({use(1, "evolve.refine"), command(2, "foo", "Console"), finished("error"), use(3, "evolve.run")});
    const auto lines = failed.lines();
    u.check(failed.count() == 2 && lines.size() == 3 && !lines[1].step && lines[1].text.contains("foo"), "a failed command is a line, not a step");
    is({use(1, "evolve.refine"), command(1, "'r'", "Refine"), finished("error")}, {}, "nor is the press that sent it");
    is({use(1, "evolve.refine"), action(1, "evolve.refine", "Refine", "Refine"), E{E::Refused, 1, "Evolve", {}, "Refine", {}, {}}}, {}, "nor an action that was refused");
    is({use(1, "evolve.refine"), command(1, "'r'", "Refine"), command(1, "u", "Autosave"), finished("error")}, {"evolve.refine engine.refineSucceeded"},
       "the failure of the app's own command is not the author's");

    // A form: opened from the menu, then run.
    const QString form = "control:evolve.ribbon.refine";
    is({use(1, form), action(4, form, "Refine whole mesh", "Form: Refine whole mesh"), command(4, "'r'", "Form: Refine whole mesh"), finished()},
       {form + " engine.refineSucceeded"}, "opening a form and running it is one step");

    // The steps are a tutorial.
    Draft draft;
    const auto made = run({use(1, "evolve.refine"), command(1, "'r'", "Refine"), finished(), use(2, "evolve.runCount", "5"), command(3, "g 3", "Console"), finished(),
                           workspace(4, "Evolve", "Editor"), workspace(5, "Editor", "Design"), use(6, "control:design.spinEnabled", "on", "Design"), edit(7, "", "Move feature")});
    for (const auto &s : made.steps()) {
        const int at = draft.addStep("action");
        for (const auto key : {"title", "text", "workspace", "target", "complete", "recorded"}) if (s.contains(key)) draft.setField(at, key, s.value(key));
    }
    draft.setLessonField("title", "T");
    draft.setLessonField("summary", "S");
    draft.setLessonField("objective", "O");
    draft.setId("t");
    QStringList faults, titles;
    for (const auto &d : draft.check()) faults << d.text();
    for (int i = 0; i < draft.stepCount(); ++i) titles << draft.step(i).value("title").toString();
    u.check(draft.stepCount() == 7 && faults.isEmpty(), "every step loads: " + faults.join("; "));
    u.check(titles == QStringList({"Choose Refine", "Set Run count", "Type a command", "Go to Editor", "Go to Design", "Turn on Steady spin", "Move feature"}), "titles: " + titles.join(", "));
    const auto asks = [&] {
        int n = 0;
        for (const auto &p : advise(draft)) n += p.text.startsWith("Edit this text") && !p.blocks;
        return n;
    };
    const QString text = draft.step(0).value("text").toString();
    u.check(asks() == 7 && text.contains("Refine") && text.count('.') >= 2, "each text is marked: " + text);
    draft.setField(0, "text", "Make the mesh finer.");
    u.check(asks() == 6 && !draft.step(0).contains("recorded"), "until it is changed");
    draft.undoStack()->undo();
    u.check(asks() == 7, "and Undo marks it again");
}
