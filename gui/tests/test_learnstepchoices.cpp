// D-297 Task 40: what the maker offers for a step.
#include "unit.h"
#include "learn/index.h"
#include "learn/stepchoices.h"
#include "tutorial/lesson.h"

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
