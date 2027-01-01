// D-297 Task 9: quick guides from the help catalog.
#include "unit.h"
#include "learn/quickguide.h"

#include <QSet>

using namespace Learn;

UNIT_SUITE(learnQuickGuide)
{
    // Every entry of the catalog.
    const auto &index = bundled();
    QStringList bare, headings, badLessons, lostManual;
    int withTutorial = 0;
    for (const auto &e : Help::catalog()) {
        const auto g = quickGuide(e, index);
        const auto parts = g.sections();
        if (g.id != e.id || g.title.trimmed().isEmpty() || g.place.trimmed().isEmpty() || g.steps.isEmpty()
            || g.what.isEmpty() || g.undo.isEmpty() || g.inputs.size() != e.inputs.size())
            bare << e.id;
        QSet<QString> seen;
        for (const auto &p : parts) {
            bool empty = p.heading.trimmed().isEmpty() || p.lines.isEmpty() || seen.contains(p.heading);
            for (const auto &line : p.lines) empty = empty || line.trimmed().isEmpty();
            if (empty) headings << e.id;
            seen.insert(p.heading);
        }
        if (!seen.contains("Where it is") || !seen.contains("How to use it")) headings << e.id;
        withTutorial += !g.tutorials.isEmpty();

        const auto l = Tutorial::quickLesson(e);
        const auto s = l.steps.value(0);
        // The loader's own rule: a target outside the global entries needs its workspace.
        const bool place = e.workspace == "global" || e.workspace == "research" ? s.workspace.isEmpty()
                                                                                : s.workspace.toLower() == e.workspace;
        if (!l.valid() || l.steps.size() != 1 || l.id.isEmpty() || index.find(l.id) || s.title.isEmpty() || s.text.isEmpty()
            || Tutorial::controlTarget(s.target) != e.id || s.complete != "continue" || s.kind != "read" || !place)
            badLessons << e.id;
        if (!e.manual.isEmpty() && s.manual.isEmpty()) lostManual << e.id;
    }
    u.check(Help::catalog().size() > 1600, "the whole catalog is read");
    u.check(bare.isEmpty(), "every control has a title, a place, a step and an undo text: " + bare.mid(0, 5).join(", "));
    u.check(headings.isEmpty(), "no guide has an empty heading: " + headings.mid(0, 5).join(", "));
    u.check(badLessons.isEmpty(), "every control has a one-step lesson that rings it: " + badLessons.mid(0, 5).join(", "));
    u.check(lostManual.isEmpty(), "every manual link is one a lesson accepts: " + lostManual.mid(0, 5).join(", "));
    u.check(withTutorial > 0, "some guides name a tutorial");

    // One entry in full.
    const auto *refine = Help::find("evolve.refine");
    u.check(refine, "the catalog has Refine");
    if (refine) {
        const auto g = quickGuide(*refine, index);
        u.check(g.title == "Refine" && g.place == "Evolve" && g.command == "'r'" && g.shortcut == "Ctrl+R"
                    && g.manual == "single.htm#r" && !g.when.isEmpty(),
                "Refine's guide has its place, command, shortcut and manual page");
        u.check(g.steps.size() == 3 && g.steps[0] == "Choose \"Refine\"." && g.steps[1].endsWith("letter 'r'.")
                    && g.steps[2].startsWith("The engine runs"),
                "Refine's steps begin with the action and break at sentence ends");
        u.check(g.undo.contains("checkpoint") && !g.undo.contains("engine-checkpoint"), "Refine's undo is in words");
        QStringList titles;
        for (const auto &p : g.sections()) titles << p.heading;
        u.check(titles == QStringList({"Where it is", "What it does", "How to use it", "When to use it", "Undo", "Command", "Shortcut"}),
                "Refine's headings: " + titles.join(", "));
    }

    // Each kind of control.
    Help::Entry e;
    e.id = "design.x";
    e.workspace = "design";
    e.title = "Gap";
    e.what = "The gap.";
    e.how = "Nothing is sent to the engine.";
    e.undo = "design-stack";
    auto first = [&](const QString &act) { e.act = act; return quickGuide(e, index).steps.value(0); };
    u.check(first("trigger") == "Choose \"Gap\"." && first("set") == "Enter a value in \"Gap\"."
                && first("toggle") == "Turn \"Gap\" on or off." && first("select") == "Choose an option in \"Gap\"."
                && first({}) == "Find \"Gap\" in the Design workspace.",
            "the first step follows the kind of control");
    e.act = "set";
    e.how = "Edit the row in the Tank family form, then press Apply.";
    e.inputs = {{"gap", "design length", "greater than 0", "Width."}, {"n", {}, "1 or more", {}}, {"name", {}, {}, "A name."}};
    e.command = "// Local note";
    auto g = quickGuide(e, index);
    u.check(g.steps == QStringList{e.how} && g.place == "Design > Tank family form", "an instruction stays the first step and names the form");
    u.check(g.command.isEmpty(), "a local note is not a command");
    QStringList lines;
    for (const auto &p : g.sections()) if (p.heading == "Inputs") lines = p.lines;
    u.check(lines == QStringList({"gap (design length, greater than 0): Width.", "n (1 or more)", "name: A name."}),
            "inputs show their limits: " + lines.join(" | "));
    e.how = "Open Mesh in Design.";
    u.check(quickGuide(e, index).steps == QStringList({"Open Mesh in Design.", "Enter a value in \"Gap\"."}),
            "opening the panel is followed by the action");
    e.how = "Press F2 on a name in the Editor to open the Rename preview dialog. The list shows every change.";
    g = quickGuide(e, index);
    u.check(g.place == "Design > Rename preview dialog" && g.steps.size() == 3 && g.steps[0].startsWith("Press F2")
                && g.steps[1] == "Enter a value in \"Gap\".",
            "the way to open a dialog comes first, then the action; the place names the dialog");

    // Tutorials and related controls.
    int taught = 0;
    for (const auto &t : index.entries())
        for (const auto &tool : t.tools)
            if (const auto *entry = Help::find(tool)) {
                bool named = false;
                for (const auto &link : quickGuide(*entry, index).tutorials) named = named || (link.id == t.id && link.title == t.title);
                taught += !named;
            }
    u.check(taught == 0, "a guide names every tutorial that teaches its control");
    e.related = {"evolve.refine", "no.such.control"};
    g = quickGuide(e, index);
    u.check(g.related.size() == 1 && g.related[0].id == "evolve.refine" && g.related[0].title == "Refine",
            "related controls have titles; an unknown id is left out");

    // Undo and sentences.
    u.check(undoText("none", {"none"}).contains("nothing to undo") && undoText("none", {"file"}) == "Undo does not take this back."
                && undoText("design-stack") == "Undo in Design takes this back."
                && undoText("reopen the file to go back") == "Reopen the file to go back.",
            "undo texts are sentences");
    u.check(sentences("One. Two `a. B` three! (Four.) 1.5 five... six, e.g. seven? Eight")
                == QStringList({"One.", "Two `a. B` three!", "(Four.)", "1.5 five... six, e.g. seven?", "Eight"}),
            "sentences break only at their ends");
    u.check(sentences("  ").isEmpty(), "no text has no sentences");
}
