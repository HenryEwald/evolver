// Guided tutorials (tutorial-system-plan.md milestone 2): lesson loading,
// module expansion, validation diagnostics and session transitions.
#include "unit.h"
#include "tutorial/lesson.h"
#include "tutorial/session.h"
#include "tutorial/placement.h"

#include <QFile>
#include <QHash>
#include <QJsonArray>

using namespace Tutorial;

namespace {
struct Files {
    QHash<QString, QByteArray> map;
    FileReader reader() const
    {
        return [this](const QString &path, QByteArray *bytes) {
            auto it = map.find(path);
            if (it == map.end()) return false;
            *bytes = it.value();
            return true;
        };
    }
};

bool mentions(const QList<Diagnostic> &d, const QString &field, const QString &text)
{
    for (const auto &x : d)
        if (x.field == field && x.text().contains(text)) return true;
    return false;
}

const char *goodLesson = R"({
  "format_version": 1, "id": "demo", "title": "Demo",
  "objective": "Run one step.",
  "practice": {"model": "fixtures/cube.fe"},
  "modules": ["intro", "shared/evolve.json#evolve.tour", "intro"],
  "library": {
    "intro": {"workspace": "Evolve", "title": "Look", "text": "This is the viewport.",
              "target": "evolve.viewport", "complete": "continue",
              "tag": "Viewport · The live surface."}
  }
})";

const char *sharedModules = R"({
  "format_version": 1, "kind": "evolver-tutorial-modules",
  "library": {
    "evolve.tour": {"title": "Tour", "steps": [
      {"id": "step", "workspace": "Evolve", "title": "Step", "text": "Choose Step.",
       "target": "evolve.step", "complete": "engine.stepSucceeded", "requires": "model",
       "hints": ["Look in the toolbar.", "Press F10."], "solution": "Choose Step or press F10.",
       "annotations": [{"target": "evolve.runCount", "label": "Run count", "text": "Used by Run."}]},
      "evolve.run"
    ]},
    "evolve.run": {"workspace": "Evolve", "title": "Run", "text": "Choose Run.",
                   "target": "evolve.run", "complete": "target.activated"}
  }
})";
} // namespace

UNIT_SUITE(tutorialLoad)
{
    Files f;
    f.map["/l/lesson.json"] = goodLesson;
    f.map["/l/shared/evolve.json"] = sharedModules;
    f.map["/l/fixtures/cube.fe"] = "vertices\n";
    QList<Diagnostic> d;
    const auto lesson = load("/l/lesson.json", &d, f.reader());
    for (const auto &x : d) u.check(false, "unexpected diagnostic: " + x.text());
    u.check(lesson.valid(), "a lesson with a shared module file loads");
    u.check(lesson.steps.size() == 4, "modules expand into four step instances");
    if (lesson.steps.size() == 4) {
        u.check(lesson.steps[0].instanceId == "intro", "a top-level module keeps its id");
        u.check(lesson.steps[1].instanceId == "evolve.tour/step", "an inline step is namespaced by its module");
        u.check(lesson.steps[2].instanceId == "evolve.tour/evolve.run", "a referenced step is namespaced by its module");
        u.check(lesson.steps[2].source == "/l/shared/evolve.json", "a reference resolves relative to its declaring file");
        u.check(lesson.steps[3].instanceId == "intro~2", "a repeated module gets a distinct instance id");
        u.check(lesson.steps[0].annotations.size() == 1 && lesson.steps[0].annotations[0].label == "Viewport"
                    && lesson.steps[0].annotations[0].text == "The live surface.",
                "the tag shorthand becomes an annotation on the target");
        u.check(lesson.steps[1].requiresModel && lesson.steps[1].hints.size() == 2
                    && !lesson.steps[1].solution.isEmpty(),
                "requires, hints and solution are read");
        u.check(lesson.steps[1].annotations.size() == 1 && lesson.steps[1].annotations[0].target == "evolve.runCount",
                "an annotation may name a second target");
    }
    u.check(lesson.files == QStringList({"/l/lesson.json", "/l/fixtures/cube.fe", "/l/shared/evolve.json"}),
            "files are listed in read order, the practice model included");
    u.check(lesson.practiceModel == "/l/fixtures/cube.fe", "the practice model resolves beside the lesson");
    u.check(lesson.contentVersion.size() == 64, "the content version is a SHA-256");

    Files g = f;
    g.map["/l/fixtures/cube.fe"] = "vertices\n1 0 0 0\n";
    u.check(load("/l/lesson.json", nullptr, g.reader()).contentVersion != lesson.contentVersion,
            "changing any file read changes the content version");
}

UNIT_SUITE(tutorialValidate)
{
    auto diags = [](const QHash<QString, QByteArray> &map) {
        Files f;
        f.map = map;
        QList<Diagnostic> d;
        const auto lesson = load("/l/lesson.json", &d, f.reader());
        if (lesson.valid()) d.clear();
        return d;
    };
    {
        const auto d = diags({{"/l/lesson.json", "{ not json"}});
        u.check(d.size() == 1 && d[0].text().contains("invalid JSON"), "malformed JSON is reported with its offset");
    }
    {
        // Version 2 is read since D-251; the next one is not.
        const auto d = diags({{"/l/lesson.json", R"({"format_version": 4, "id": "x", "title": "X", "modules": ["a"]})"}});
        u.check(mentions(d, "format_version", "unsupported version 4"), "an incompatible version is refused");
    }
    {
        const auto d = diags({{"/l/lesson.json", R"({"format_version": 1, "id": "x", "title": "X",
            "modules": ["a", "missing", "other.json#b"],
            "library": {"a": {"workspace": "Evolve", "title": "A", "text": "t",
                              "target": "design.ribbon", "complete": "engine.flew", "colour": "red",
                              "annotations": [{"target": "nowhere", "placement": "sideways"}]}}})"}});
        u.check(mentions(d, "target", "is in Design, not Evolve"), "a target in another workspace is named");
        u.check(mentions(d, "complete", "unknown event \"engine.flew\""), "an unknown event is named");
        u.check(mentions(d, "colour", "unknown field"), "an unknown field is named");
        u.check(mentions(d, "annotations[0].target", "unknown target \"nowhere\""), "an unknown annotation target is named");
        u.check(mentions(d, "annotations[0].label", "is required"), "a missing annotation label is named");
        u.check(mentions(d, "annotations[0].placement", "sideways"), "an unknown placement is named");
        u.check(mentions(d, "modules[1]", "no module \"missing\""), "a missing module is named");
        u.check(mentions(d, "modules[2]", "cannot read /l/other.json"), "a missing module file is named");
        bool located = false;
        for (const auto &x : d) located |= x.field == "complete" && x.module == "a" && x.step == "a" && x.file == "/l/lesson.json";
        u.check(located, "a diagnostic names the file, module, step and field");
        u.check(Diagnostic{"/l/lesson.json", "a", "a", "complete", "boom"}.text() == "lesson.json, module a, field complete: boom",
                "the diagnostic text reads as file, module, field");
    }
    {
        const auto d = diags({{"/l/lesson.json", R"({"format_version": 1, "id": "x", "title": "X", "modules": ["a"],
            "library": {"a": {"steps": ["b"]}, "b": {"steps": ["a"]}}})"}});
        u.check(mentions(d, "steps[0]", "reference cycle"), "a reference cycle is reported instead of recursing");
    }
    {
        const auto d = diags({{"/l/lesson.json", R"({"format_version": 1, "id": "x", "title": "X", "modules": ["a"],
            "library": {"a": {"title": "A", "text": "t", "complete": "target.activated", "tag": "T · x"}}})"}});
        u.check(mentions(d, "complete", "needs a target"), "an activation event without a target is refused");
        u.check(mentions(d, "tag", "needs the step's target"), "a tag without a target is refused");
    }
    {
        const auto d = diags({{"/l/lesson.json", R"({"format_version": 1, "id": "x", "title": "X", "modules": ["a"],
            "practice": {"model": "gone.fe"},
            "library": {"a": {"steps": [{"id": "s", "title": "A", "text": "t", "complete": "continue"},
                                        {"id": "s", "title": "B", "text": "t", "complete": "continue"}]}}})"}});
        u.check(mentions(d, "practice.model", "cannot read /l/gone.fe"), "a missing practice model is named");
    }
    {
        const auto d = diags({{"/l/a.stl", "x"}, {"/l/m.fe", "x"}, {"/l/lesson.json", R"({"format_version": 1, "id": "x", "title": "X", "modules": ["a"],
            "practice": {"model": "m.fe", "files": ["a.stl", "gone.stl", "../up.stl"]},
            "library": {"a": {"title": "A", "text": "t", "complete": "continue"}}})"}});
        u.check(mentions(d, "practice.files[1]", "cannot read /l/gone.stl"), "a missing sample file is named");
        u.check(mentions(d, "practice.files[2]", "inside the lesson's folder"), "a sample file may not leave the lesson's folder");
    }
    {
        const auto d = diags({{"/l/lesson.json", R"({"format_version": 1, "id": "x", "title": "X", "modules": ["a"],
            "library": {"a": {"steps": [{"id": "s", "title": "A", "text": "t", "complete": "continue"},
                                        {"id": "s", "title": "B", "text": "t", "complete": "continue"}]}}})"}});
        u.check(mentions(d, "steps[1].id", "duplicate step instance \"a/s\""), "duplicate instance ids are refused");
    }
    {
        const auto d = diags({{"/l/lesson.json", R"({"format_version": 1, "id": "bad id", "title": "", "modules": []})"}});
        u.check(mentions(d, "id", "letters, digits") && mentions(d, "title", "is required")
                    && mentions(d, "modules", "non-empty"),
                "lesson id, title and modules are required");
    }
}

UNIT_SUITE(tutorialCatalog)
{
    QSet<QString> ids;
    bool unique = true, located = true;
    for (const auto &t : targets()) {
        unique &= !ids.contains(t.id);
        ids << t.id;
        located &= !t.objectName.isEmpty() && !t.label.isEmpty()
                   && (t.workspace.isEmpty() || knownWorkspace(t.workspace));
    }
    u.check(unique, "target ids are unique");
    u.check(located, "every target names an object, a label and a known workspace");
    u.check(findEvent("continue") && findEvent("target.activated") && findEvent("target.activated")->needsTarget,
            "the event catalog has continue and target activation");
}

UNIT_SUITE(tutorialSession)
{
    Files f;
    f.map["/l/lesson.json"] = goodLesson;
    f.map["/l/shared/evolve.json"] = sharedModules;
    f.map["/l/fixtures/cube.fe"] = "vertices\n";
    const auto lesson = load("/l/lesson.json", nullptr, f.reader());
    Session s(lesson);
    u.check(s.state() == Session::State::Intro && !s.currentStep(), "a session opens on its introduction");
    s.start();
    const auto t0 = s.token();
    u.check(s.state() == Session::State::Active && s.current() == 0, "start enters the first step");
    u.check(!s.event("engine.stepSucceeded"), "an event that is not the step's completion is ignored");
    u.check(s.continueStep() && s.current() == 1 && s.token() != t0, "Continue completes a reading step and changes the token");
    u.check(!s.continueStep(), "Continue does not complete an action step");
    const auto t1 = s.token();
    u.check(!s.event("engine.stepSucceeded", t0), "a reply carrying an older token cannot complete the step");
    u.check(s.nextHint() && s.hintsShown() == 1 && s.nextHint() && !s.nextHint(), "hints are shown one at a time, then stop");
    u.check(s.revealSolution() && !s.revealSolution() && s.assisted(1), "the solution is revealed once and marks the step assisted");
    u.check(s.review(0) && s.reviewing() && s.viewed() == 0 && s.current() == 1, "review shows an earlier step");
    u.check(!s.review(2), "review cannot look ahead");
    u.check(s.event("engine.stepSucceeded", t1) && s.current() == 2 && !s.reviewing(),
            "the current step still completes while reviewing, and the dock returns to it");
    u.check(s.hintsShown() == 0 && !s.solutionShown(), "help resets on the next step");
    const auto saved = s.progress();
    u.check(saved.value("step").toString() == "evolve.tour/evolve.run"
                && saved.value("completed").toArray().size() == 2
                && saved.value("assisted").toArray().size() == 1,
            "progress records the step instance, completed and assisted steps");
    const auto t2 = s.token();
    u.check(s.pause() && s.token() != t2 && !s.event("target.activated"), "a paused session accepts no events");
    u.check(s.resume() && s.event("target.activated") && s.current() == 3, "resume accepts events again");
    u.check(s.continueStep() && s.state() == Session::State::Finished && s.completedCount() == 4, "the last step finishes the lesson");
    u.check(Session::resumeIndex(lesson, s.progress()) == -1, "a finished lesson does not resume");

    Session r(lesson);
    r.restore(saved);
    u.check(r.state() == Session::State::Active && r.current() == 2 && r.completed(0) && r.completed(1) && r.assisted(1),
            "restore resumes at the saved step with its record");
    auto other = saved;
    other["content_version"] = QString(64, '0');
    u.check(Session::resumeIndex(lesson, other) == -1, "a record for other lesson content is not resumed");
    other = saved;
    other["step"] = "gone";
    u.check(Session::resumeIndex(lesson, other) == -1, "a record naming a removed step is not resumed");
    Session e(lesson);
    e.start();
    e.exit();
    u.check(!e.continueStep() && e.state() == Session::State::Exited, "exit ends the session");

    // D-297 Task 23: known steps. Steps: own scope; group of two; plain; last with its own scope.
    Lesson k;
    k.id = "known";
    k.formatVersion = 3;
    for (int i = 0; i < 5; ++i) {
        Step st;
        st.instanceId = st.title = QString("s%1").arg(i);
        st.complete = "continue";
        st.workspace = i < 3 ? "Evolve" : "Editor";
        k.steps << st;
    }
    k.steps[0].skips = {{"s0", {"a", "b"}}};
    k.steps[1].skips = {{"group", {"g"}}, {"s1", {"a"}}};
    k.steps[2].skips = {{"group", {"g"}}};
    k.steps[4].skips = {{"s4", {"a"}}};
    QSet<QString> known{"a"};
    auto knows = [&](const QString &skill) { return known.contains(skill); };
    Session n(k);
    u.check(n.skippable(knows) == 0 && !n.skip(1), "nothing is offered before the start");
    n.start();
    u.check(n.skippable(knows) == 0, "one of two skills is not enough");
    known << "b";
    u.check(n.skippable(knows) == 1, "a step is offered when every skill is known");
    const auto before = n.token();
    u.check(n.skip(1) && n.current() == 1 && n.token() != before && n.skipped(0) && !n.completed(0)
                && n.completedCount() == 0 && n.passedCount() == 1, "Skip passes the step without completing it");
    u.check(n.skippable(knows) == 1, "a step in a group can be offered by itself");
    known << "g";
    u.check(n.skippable(knows) == 2, "a known group is offered as a whole");
    u.check(n.review(0) && n.skippable(knows) == 0 && !n.skip(1), "nothing is offered while reviewing");
    n.returnToCurrent();
    n.declineSkip();
    u.check(n.skippable(knows) == 0 && n.continueStep() && n.current() == 2 && n.skippable(knows) == 0,
            "Do it anyway holds for the rest of the group");
    const auto part = n.progress();
    u.check(part.value("skipped").toArray() == QJsonArray{"s0"} && !saved.contains("skipped"), "the record lists skipped steps, when there are any");
    Session back(k);
    back.restore(part);
    u.check(back.current() == 2 && back.skipped(0) && back.completed(1) && !back.completed(0), "restore brings skipped steps back");
    n.continueStep();
    n.continueStep();
    u.check(n.current() == 4 && n.skippable(knows) == 1 && !n.skip(2) && n.skip(1) && n.state() == Session::State::Finished
                && n.completedCount() == 3 && n.progress().value("finished").toBool(), "skipping the last step finishes the lesson");
    const auto lines = recapLines(n);
    u.check(lines.value(0) == QString::fromUtf8("– s0 — skipped, known") && lines.value(1).contains("independently")
                && lines.last() == "3 of 5 steps done independently; 2 skipped, known.", "the recap says skipped, known: " + lines.join(" | "));
    u.check(workspaceRecap(n) == QString::fromUtf8("Evolve 2/3, one skipped · Editor 1/2, one skipped"), "and by workspace: " + workspaceRecap(n));
    Session whole(k);
    whole.start(1);
    u.check(whole.skip(whole.skippable(knows)) && whole.current() == 3 && whole.skipped(1) && whole.skipped(2), "Skip passes the whole group");
}

UNIT_SUITE(tutorialBundled)
{
    // Every lesson shipped in gui/tutorials loads with no diagnostic.
    const QStringList lessons = {":/tutorials/evolve-first-run.json", ":/tutorials/design-tour.json",
                                 ":/tutorials/p5-elliptic/lesson.json", ":/tutorials/tank-form/lesson.json", ":/tutorials/cavity/lesson.json",
                                 ":/tutorials/mesh-target/lesson.json", ":/tutorials/spin/lesson.json", ":/tutorials/export-solid/lesson.json",
                                 ":/tutorials/limit/lesson.json", ":/tutorials/study-family/lesson.json", ":/tutorials/sequences/lesson.json",
                                 ":/tutorials/converge/lesson.json", ":/tutorials/refine/lesson.json", ":/tutorials/stability/lesson.json", ":/tutorials/hessian-step/lesson.json", ":/tutorials/eigenmodes/lesson.json", ":/tutorials/fix-up/lesson.json", ":/tutorials/fix-vol/lesson.json", ":/tutorials/fix-spike/lesson.json", ":/tutorials/fix-hess/lesson.json", ":/tutorials/fix-refine/lesson.json", ":/tutorials/fix-load/lesson.json", ":/tutorials/sessile/lesson.json", ":/tutorials/catenoid/lesson.json", ":/tutorials/bridge/lesson.json", ":/tutorials/pendant/lesson.json", ":/tutorials/tank/lesson.json", ":/tutorials/fix-gen/lesson.json", ":/tutorials/fix-wall/lesson.json"};
    for (const auto &path : lessons) {
        QList<Diagnostic> d;
        const auto lesson = load(path, &d);
        for (const auto &x : d) u.check(false, path + ": " + x.text());
        u.check(lesson.valid(), "bundled lesson loads: " + path);
    }
    // The Problem 5 lesson (D-251, Task 17): twelve steps, the seed checkpoint and the four-blank exercise.
    const auto p5 = load(":/tutorials/p5-elliptic/lesson.json", nullptr);
    u.check(p5.valid() && p5.formatVersion == 3 && p5.id == "p5-elliptic-end-drop" && p5.steps.size() == 12
                && p5.checkpoints.contains("seed") && p5.steps[5].exercise.blanks.size() == 4,
            "the Problem 5 lesson has 12 steps, a seed checkpoint and four blanks");
    const auto cavity = load(":/tutorials/cavity/lesson.json", nullptr);
    u.check(cavity.practiceFiles == QStringList({"box.stl", "leak.stl"}), "the cavity lesson has its two mesh files");
    const auto sequences = load(":/tutorials/sequences/lesson.json", nullptr);
    u.check(sequences.practiceFiles.size() == 6 && sequences.practiceFiles.contains("bubble/bubble_3.dmp"),
            "the sequences lesson has its six saved surfaces");
}

UNIT_SUITE(tutorialPlacement)
{
    const QRect window(0, 0, 1000, 700);
    // A small button in the middle: the tag goes to its right by default.
    const QRect button(400, 300, 80, 30);
    auto p = placeTags(window, {button}, {{button, QSize(200, 60), "auto"}});
    u.check(p.size() == 1 && !p[0].collapsed && p[0].rect.left() > button.right() && window.contains(p[0].rect),
            "a tag goes beside its target, inside the window");
    // An authored side wins when it fits.
    p = placeTags(window, {button}, {{button, QSize(200, 60), "above"}});
    u.check(!p[0].collapsed && p[0].rect.bottom() < button.top(), "an authored placement is used when it fits");
    // At the right edge, "right" does not fit, so the next side is used.
    const QRect edge(930, 300, 60, 30);
    p = placeTags(window, {edge}, {{edge, QSize(200, 60), "right"}});
    u.check(!p[0].collapsed && window.contains(p[0].rect) && !p[0].rect.intersects(edge),
            "a tag that would leave the window moves to another side");
    // Two neighbouring targets do not get overlapping tags.
    const QRect a(400, 300, 80, 30), b(400, 340, 80, 30);
    p = placeTags(window, {a, b}, {{a, QSize(200, 60), "auto"}, {b, QSize(200, 60), "auto"}});
    u.check(p.size() == 2 && !p[0].collapsed && !p[1].collapsed && !p[0].rect.intersects(p[1].rect)
                && !p[0].rect.intersects(b) && !p[1].rect.intersects(a),
            "neighbouring tags avoid each other and every target");
    // No room anywhere: the tag collapses to its marker.
    const QRect crowded(10, 10, 980, 680);
    p = placeTags(window, {crowded, QRect(0, 0, 1000, 700)}, {{QRect(500, 350, 20, 20), QSize(200, 60), "auto"}});
    u.check(p[0].collapsed && p[0].marker == QPoint(500, 350), "a tag with no room collapses to its numbered marker");
    // A large target such as the viewport holds its own tag in its corner.
    const QRect viewport(100, 50, 800, 600);
    p = placeTags(window, {viewport}, {{viewport, QSize(200, 60), "auto"}});
    u.check(!p[0].collapsed && viewport.contains(p[0].rect), "a large target holds its tag inside its corner");
    // A field to the right is preferred clear: the tag goes below instead.
    const QRect field(500, 290, 200, 40);
    p = placeTags(window, {button}, {{button, QSize(200, 60), "auto"}}, 10, {field});
    u.check(!p[0].collapsed && !p[0].rect.intersects(field) && p[0].rect.top() > button.bottom(),
            "a tag leaves a nearby field uncovered when another side fits");
    // When every side covers some control, the tag is still placed.
    p = placeTags(window, {button}, {{button, QSize(200, 60), "auto"}}, 10, {QRect(0, 0, 1000, 700)});
    u.check(!p[0].collapsed, "covering a control is allowed when no side is clear of controls");
    // FIX-017: a toolbar row on the window's lower edge. Only the space above
    // is clear, and the first tag holds the middle of it.
    {
        QList<QRect> row;
        for (int i = 0; i < 12; ++i) row << QRect(500 + i * 34, 600, 31, 31);
        const QSize size(114, 30);
        const QRect low(0, 640, 1000, 60);
        const QList<QRect> targets = {row[5], row[6]};
        p = placeTags(window, targets, {{row[5], QSize(147, 30), "auto"}, {row[6], size, "auto"}}, 10, row + QList<QRect>{low});
        bool clear = !p[0].collapsed && !p[1].collapsed && !p[0].rect.intersects(p[1].rect);
        for (const auto &c : row + QList<QRect>{low}) clear = clear && !p[0].rect.intersects(c) && !p[1].rect.intersects(c);
        u.check(clear, "tags of neighbours in a toolbar slide apart and cover no button");
        // A dock whose header buttons fill its corner, on the window's lower edge.
        const QRect dock(0, 450, 1000, 250);
        const QList<QRect> buttons = {QRect(940, 455, 27, 27), QRect(970, 455, 27, 27), QRect(0, 380, 1000, 60)};
        p = placeTags(window, {dock}, {{dock, size, "auto"}}, 10, buttons);
        clear = !p[0].collapsed && dock.contains(p[0].rect);
        for (const auto &c : buttons) clear = clear && !p[0].rect.intersects(c);
        u.check(clear, "a dock holds its tag below its header buttons");
        // FIX-436: a field inside the highlighted dock shows its text there, clear of the field and the buttons.
        const QRect input(20, 640, 960, 30);
        p = placeTags(window, {dock, input}, {{input, QSize(200, 60), "auto", {dock}}}, 10, buttons);
        clear = !p[0].collapsed && window.contains(p[0].rect) && !p[0].rect.intersects(input);
        for (const auto &c : buttons) clear = clear && !p[0].rect.intersects(c);
        u.check(clear, "a tag may lie in the highlighted dock around its target");
        p = placeTags(window, {dock, input, QRect(0, 0, 1000, 640)}, {{input, QSize(200, 60), "auto", {dock}}}, 10, buttons);
        u.check(p[0].collapsed, "a tag still covers no other highlight");
        p = placeTags(window, {QRect(380, 280, 120, 70), button}, {{button, QSize(200, 60), "auto", {QRect(380, 280, 120, 70)}}}, 24);
        u.check(!p[0].collapsed && !p[0].rect.intersects(QRect(380, 280, 120, 70)), "a tag leaves the surrounding highlight clear when a side is");
    }
}
