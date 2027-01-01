// Guided tutorials, overlay coach (overlay-coach-plan.md, D-251): card
// placement, hysteresis, the settle check and edge markers.
#include "unit.h"
#include "tutorial/card.h"
#include "tutorial/coachplace.h"

#include <QPushButton>

using namespace Tutorial;

UNIT_SUITE(tutorialCoachPlace)
{
    const QRect bounds = QRect(0, 0, 1280, 760).adjusted(12, 12, -12, -12);
    const QSize card(360, 220);
    auto request = [&](const QRect &target, const QString &placement = "auto") {
        CardRequest q;
        q.bounds = bounds;
        q.target = target;
        q.card = card;
        q.placement = placement;
        return q;
    };
    auto clear = [&](const CardPlacement &p, const QRect &t) {
        return bounds.contains(p.rect) && !p.rect.intersects(t.adjusted(-6, -6, 6, 6));
    };

    // Each side, in the order right, below, left, above.
    const QRect button(300, 300, 80, 30);
    auto p = placeCard(request(button));
    u.check(p.side == "right" && p.rect.left() == button.left() + button.width() + 18 && clear(p, button) && !p.overlaps,
            "auto puts the card to the right of its target, 18 px away");
    u.check(p.rect.center().y() == button.center().y() || qAbs(p.rect.center().y() - button.center().y()) <= 1,
            "a side card is centred on its target");
    const QRect nearRight(1000, 300, 80, 30);
    p = placeCard(request(nearRight));
    u.check(p.side == "below" && p.rect.top() == nearRight.top() + nearRight.height() + 18 && clear(p, nearRight),
            "no room on the right: below");
    const QRect bottomRight(1000, 600, 80, 30);
    p = placeCard(request(bottomRight));
    u.check(p.side == "left" && p.rect.right() < bottomRight.left() - 6 && clear(p, bottomRight), "no room right or below: left");
    // A full-width strip along the bottom leaves only above.
    const QRect strip(12, 660, 1256, 60);
    p = placeCard(request(strip));
    u.check(p.side == "above" && p.rect.bottom() < strip.top() - 6 && clear(p, strip), "a bottom strip: above");
    // An authored side is tried first.
    p = placeCard(request(button, "below"));
    u.check(p.side == "below" && clear(p, button), "an authored side wins when it fits");
    p = placeCard(request(nearRight, "right"));
    u.check(p.side == "below", "an authored side that does not fit falls back to the auto order");

    // Clamping: a target near the top edge gets a right card pushed down into the bounds.
    const QRect top(300, 14, 80, 20);
    p = placeCard(request(top));
    u.check(p.side == "right" && p.rect.top() == bounds.top() && bounds.contains(p.rect), "a side card is clamped into the bounds");
    const QRect leftEdge(14, 300, 20, 30);
    p = placeCard(request(leftEdge, "below"));
    u.check(p.side == "below" && p.rect.left() == bounds.left(), "a below card is clamped horizontally");

    // Corner fallback: a target covering nearly the whole window.
    const QRect huge(20, 20, 1240, 720);
    p = placeCard(request(huge));
    u.check(p.overlaps && p.side == "corner" && bounds.contains(p.rect)
                && p.rect.right() == bounds.left() + bounds.width() - 12 - 1
                && p.rect.bottom() == bounds.top() + bounds.height() - 12 - 1,
            "no side fits: the lower right corner, overlaps reported");

    // Centring when there is no target.
    p = placeCard(request(QRect()));
    u.check(p.side == "centre" && qAbs(p.rect.center().x() - bounds.center().x()) <= 1
                && qAbs(p.rect.center().y() - bounds.center().y()) <= 1 && !p.overlaps,
            "a step with no target centres the card");

    // inside-tr: inside the target's top right corner, 12 px in.
    const QRect viewport(200, 100, 900, 600);
    p = placeCard(request(viewport, "inside-tr"));
    u.check(p.side == "inside-tr" && p.rect.right() == viewport.left() + viewport.width() - 12 - 1
                && p.rect.top() == viewport.top() + 12 && viewport.contains(p.rect),
            "inside-tr sits 12 px inside the target's top right corner");
    p = placeCard(request(button, "inside-tr"));
    u.check(p.side != "inside-tr" && clear(p, button), "inside-tr on a target smaller than the card uses the auto order");

    // Hysteresis.
    u.check(keepPlacement(button, card, button.translated(3, -2), card), "a target that moved 3 px keeps the placement");
    u.check(!keepPlacement(button, card, button.translated(4, 0), card), "a target that moved 4 px is placed again");
    u.check(!keepPlacement(button, card, button.translated(0, 40), card), "a target that moved 40 px is placed again");
    u.check(keepPlacement(button, card, button, QSize(360, 223)), "a card 3 px taller keeps the placement");
    u.check(!keepPlacement(button, card, button, QSize(360, 260)), "a card 40 px taller is placed again");
    u.check(!keepPlacement(QRect(), card, button, card), "a target that appeared is placed");

    // Settle check.
    SettleTracker s;
    s.reset(1000);
    u.check(!s.feed(QRect(10, 10, 50, 20), 1016), "the first frame does not settle");
    u.check(!s.feed(QRect(30, 10, 50, 20), 1032), "a moved rectangle does not settle");
    u.check(s.feed(QRect(30, 10, 50, 20), 1048) && s.settled() && s.last() == QRect(30, 10, 50, 20),
            "two equal frames settle");
    s.reset(2000);
    int frame = 0;
    bool early = false;
    for (qint64 t = 2016; t < 2300; t += 16) early |= s.feed(QRect(frame++, 0, 50, 20), t);
    u.check(!early, "a rectangle that keeps moving does not settle before 300 ms");
    u.check(s.feed(QRect(frame, 0, 50, 20), 2300), "it settles at 300 ms");
    s.reset(3000);
    u.check(!s.settled(), "reset clears the settled state");

    // Edge markers.
    const QRect view(0, 0, 1000, 700);
    QString side;
    QPoint m = edgeMarker(view, QRect(-200, 300, 50, 20), &side);
    u.check(side == "left" && m.x() == view.left() && m.y() == QRect(-200, 300, 50, 20).center().y(), "a target off the left edge: marker on the left edge");
    m = edgeMarker(view, QRect(1200, 300, 50, 20), &side);
    u.check(side == "right" && m.x() == view.right() && m.y() == QRect(1200, 300, 50, 20).center().y(), "off the right edge");
    m = edgeMarker(view, QRect(400, -100, 50, 20), &side);
    u.check(side == "above" && m.y() == view.top() && m.x() == QRect(400, -100, 50, 20).center().x(), "off the top edge");
    m = edgeMarker(view, QRect(400, 900, 50, 20), &side);
    u.check(side == "below" && m.y() == view.bottom() && m.x() == QRect(400, 900, 50, 20).center().x(), "off the bottom edge");
    m = edgeMarker(view, QRect(1100, 1300, 50, 20), &side);
    u.check(side == "below" && m.x() == view.right() && m.y() == view.bottom(),
            "off a corner: the farther axis decides and the point is clamped");
    m = edgeMarker(view, QRect(400, 300, 50, 20), &side);
    u.check(side.isEmpty() && m == QRect(400, 300, 50, 20).center(), "a visible target has no edge side");
}

// ---- Lesson format version 2 (Task 8) --------------------------------------
#include "tutorial/activity.h"
#include "tutorial/lesson.h"
#include "help/controlhelp.h"
#include <QHash>

namespace {
struct MemoryFiles {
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
bool says(const QList<Diagnostic> &d, const QString &field, const QString &text)
{
    for (const auto &x : d)
        if (x.field == field && x.text().contains(text)) return true;
    return false;
}
// A version 2 lesson whose single library step is `step`.
QByteArray lesson2(const QString &step, int version = 2)
{
    return QString(R"({"format_version": %1, "id": "v2", "title": "V2", "modules": ["s"], "library": {"s": %2}})")
        .arg(version).arg(step).toUtf8();
}
Lesson loadOne(const QString &step, QList<Diagnostic> *d, int version = 2)
{
    MemoryFiles f;
    f.map["/l/lesson.json"] = lesson2(step, version);
    return load("/l/lesson.json", d, f.reader());
}
} // namespace

UNIT_SUITE(tutorialFormat3)
{
    u.check(FormatVersion == 3, "this build reads format version 3");
    // A lesson of `version` with extra root fields and one library entry "s".
    auto text = [](const QString &root, const QString &entry, int version) {
        return QString(R"({"format_version": %1, "id": "v3", "title": "V3", %2 "modules": ["s"], "library": {"s": %3}})")
            .arg(QString::number(version), root, entry).toUtf8();
    };
    const QString read = R"({"kind": "read", "title": "T", "text": "x"})";
    auto loadV = [&](const QString &root, const QString &entry, QList<Diagnostic> *d, int version = 3) {
        MemoryFiles f;
        f.map["/l/lesson.json"] = text(root, entry, version);
        return load("/l/lesson.json", d, f.reader());
    };
    QList<Diagnostic> d;
    auto l = loadV(R"("category": "fix", "group": "Hessian and stability", "icon": "wrench", "level": "advanced",
                      "minutes": 120, "skills": ["a"], "tools": ["run.go"], "problems": ["p"], "prerequisites": ["q"],
                      "runs_on": ["practice", "own"], "offer_on": [{"source": "engine-error", "match": "singular.*matrix"}],)",
                   R"({"kind": "read", "title": "T", "text": "x", "skill": "a", "skip_if": ["b", "c"]})", &d);
    u.check(l.valid() && d.isEmpty() && l.formatVersion == 3, "a lesson with every version 3 field loads");
    u.check(l.category == "fix" && l.group == "Hessian and stability" && l.icon == "wrench" && l.level == "advanced"
                && l.minutes == 120, "category, group, icon, level and minutes are read");
    u.check(l.skills == QStringList{"a"} && l.tools == QStringList{"run.go"} && l.problems == QStringList{"p"}
                && l.prerequisites == QStringList{"q"} && l.runsOn == QStringList({"practice", "own"}),
            "skills, tools, problems, prerequisites and runs_on are read");
    u.check(l.offerOn.size() == 1 && l.offerOn[0].source == "engine-error" && l.offerOn[0].match == "singular.*matrix",
            "offer_on is read");
    u.check(!l.steps.isEmpty() && l.steps[0].skill == "a" && l.steps[0].skips.size() == 1
                && l.steps[0].skips[0].id == "s" && l.steps[0].skips[0].skills == QStringList({"b", "c"}),
            "a step's skill and skip_if are read");
    const QString group = R"({"skip_if": ["g"], "steps": [{"id": "one", "kind": "read", "title": "T", "text": "x", "skip_if": ["h", "g"]},
                             {"id": "two", "kind": "read", "title": "T", "text": "x"}]})";
    l = loadV(QString(), group, &d);
    u.check(l.valid() && l.steps.size() == 2 && l.steps[0].skips.size() == 2 && l.steps[0].skips[0].id == "s"
                && l.steps[0].skips[0].skills == QStringList{"g"} && l.steps[0].skips[1].skills == QStringList({"h", "g"})
                && l.steps[1].skips.size() == 1 && l.steps[1].skips[0].id == "s", "a group's skip_if covers its steps");
    for (const char *complete : {"model.loaded", "design.detachedDocumentOpened", "evolve.appliedDocumentShown", "evolve.appliedPracticeShown"}) {
        l = loadV(QString(), QString(R"({"kind": "action", "title": "T", "text": "x", "complete": "%1", "skip_if": ["a"]})").arg(complete), &d);
        u.check(!l.valid() && says(d, "skip_if", "later steps depend"), QString("skip_if is refused on a step that opens a document: %1").arg(complete));
    }
    l = loadV(QString(), R"({"skip_if": ["g"], "steps": [{"id": "one", "kind": "read", "title": "T", "text": "x"},
                             {"id": "two", "kind": "predict", "title": "T", "text": "x", "complete": "prediction.explained",
                              "predict": {"question": "q", "value": "total_energy", "answer": "decrease"}}]})", &d);
    u.check(!l.valid() && says(d, "skip_if", "prediction"), "a group with a prediction cannot be skipped");
    auto on = [&](const char *workspace) {
        return loadV(QString(), QString(R"({"steps": [{"id": "one", "kind": "read", "title": "T", "text": "x"},
                     {"id": "two", "kind": "read", "title": "T", "text": "x", "workspace": "%1"}]})").arg(workspace), &d).onDesign();
    };
    u.check(on("Design") && !on("Evolve") && !loadV(QString(), read, &d).onDesign(), "own means the design when Design is the first workspace named");

    for (const int version : {1, 2}) {
        const QString step = version == 1 ? R"({"title": "T", "text": "x", "complete": "continue"})" : read;
        const QString needs = "needs format_version 3";
        l = loadV(QString(), step, &d, version);
        u.check(l.valid() && l.formatVersion == version && l.category.isEmpty() && l.minutes == 0 && l.skills.isEmpty()
                    && l.offerOn.isEmpty() && l.runsOn == QStringList{"practice"} && l.steps[0].skill.isEmpty()
                    && l.steps[0].skips.isEmpty(), QString("a version %1 file is unchanged").arg(version));
        for (const auto &f : version3LessonFields()) {
            l = loadV("\"" + f + "\": 1,", step, &d, version);
            u.check(!l.valid() && says(d, f, needs), QString("a version %1 file cannot use %2").arg(version).arg(f));
        }
        for (const auto &f : version3StepFields()) {
            QString withField = step;
            withField.insert(1, "\"" + f + "\": [\"a\"], ");
            l = loadV(QString(), withField, &d, version);
            u.check(!l.valid() && says(d, f, needs), QString("a version %1 step cannot use %2").arg(version).arg(f));
        }
        l = loadV(QString(), R"({"skip_if": ["g"], "steps": [)" + step + "]}", &d, version);
        u.check(!l.valid() && says(d, "skip_if", needs), QString("a version %1 group cannot use skip_if").arg(version));
    }

    struct Wrong { const char *root, *field, *message; };
    for (const Wrong &w : {Wrong{R"("category": "toy",)", "category", "unknown value"},
                           Wrong{R"("group": "",)", "group", "non-empty string"},
                           Wrong{R"("icon": 3,)", "icon", "non-empty string"},
                           Wrong{R"("level": "expert",)", "level", "unknown value"},
                           Wrong{R"("minutes": 0,)", "minutes", "1 to 120"},
                           Wrong{R"("minutes": 121,)", "minutes", "1 to 120"},
                           Wrong{R"("minutes": 2.5,)", "minutes", "1 to 120"},
                           Wrong{R"("minutes": "5",)", "minutes", "1 to 120"},
                           Wrong{R"("skills": "a",)", "skills", "non-empty list"},
                           Wrong{R"("tools": [],)", "tools", "non-empty list"},
                           Wrong{R"("problems": [""],)", "problems[0]", "non-empty string"},
                           Wrong{R"("prerequisites": [1],)", "prerequisites[0]", "non-empty string"},
                           Wrong{R"("runs_on": ["mine"],)", "runs_on[0]", "unknown value"},
                           Wrong{R"("category": "fix", "offer_on": {},)", "offer_on", "non-empty list"},
                           Wrong{R"("category": "fix", "offer_on": [1],)", "offer_on[0]", "must be"},
                           Wrong{R"("category": "fix", "offer_on": [{"source": "x", "match": "a"}],)", "offer_on[0].source", "unknown source"},
                           Wrong{R"("category": "fix", "offer_on": [{"source": "load-error"}],)", "offer_on[0].match", "is required"},
                           Wrong{R"("category": "fix", "offer_on": [{"source": "load-error", "match": "("}],)", "offer_on[0].match", "regular expression"},
                           Wrong{R"("category": "fix", "offer_on": [{"source": "load-error", "match": "a", "x": 1}],)", "offer_on[0].x", "unknown field"},
                           Wrong{R"("category": "tool", "offer_on": [{"source": "load-error", "match": "a"}],)", "offer_on", "category"}}) {
        l = loadV(w.root, read, &d);
        u.check(!l.valid() && says(d, w.field, w.message), QString("refused: %1").arg(w.root));
    }
    l = loadV(QString(), R"({"kind": "read", "title": "T", "text": "x", "skill": ""})", &d);
    u.check(!l.valid() && says(d, "skill", "must not be empty"), "an empty skill is refused");
    l = loadV(QString(), R"({"kind": "read", "title": "T", "text": "x", "skip_if": "a"})", &d);
    u.check(!l.valid() && says(d, "skip_if", "non-empty list"), "skip_if is a list");
    u.check(!d.isEmpty() && d[0].file.endsWith("lesson.json") && d[0].step == "s", "an error names the file and step");

    // "control:ID": any control of the help catalog, here one of the test's own.
    QHash<QString, Help::Entry> entries;
    auto entry = [&](const QString &id, const QString &workspace, const QString &act) {
        Help::Entry e;
        e.id = id; e.object = id; e.workspace = workspace; e.title = id; e.act = act;
        entries.insert(id, e);
    };
    entry("t.list", "evolve", "select");
    entry("t.press", "evolve", "trigger");
    entry("t.panel", "evolve", QString());
    entry("t.any", "global", "set");
    entry("t.design", "design", "toggle");
    const ControlLookup own = [&](const QString &id) -> const Help::Entry * {
        const auto it = entries.constFind(id);
        return it == entries.constEnd() ? nullptr : &*it;
    };
    auto control = [&](const QString &target, const QString &complete, const QString &workspace = "Evolve", int version = 3) {
        MemoryFiles f;
        f.map["/l/lesson.json"] = text(QString(), QString(R"({%1 "title": "T", "text": "x", %2 "target": "%3", "complete": "%4"})")
            .arg(version > 1 ? QString(R"("kind": "%1",)").arg(complete == "continue" ? "read" : "action") : QString(),
                 workspace.isEmpty() ? QString() : QString(R"("workspace": "%1",)").arg(workspace), target, complete), version);
        return load("/l/lesson.json", &d, f.reader(), own);
    };
    u.check(controlTarget("control:t.list") == "t.list" && controlTarget("evolve.run").isEmpty(), "a control target names its catalog id");
    u.check(findEvent("target.changed") && findEvent("target.changed")->needsTarget, "target.changed needs a target");
    u.check(control("control:t.list", "target.changed").valid() && d.isEmpty(), "a list completes on target.changed");
    u.check(control("control:t.press", "target.activated").valid() && d.isEmpty(), "a command completes on target.activated");
    u.check(control("control:t.any", "target.changed", "Design").valid() && control("control:t.any", "target.changed", QString()).valid(),
            "a global control is accepted in any workspace");
    u.check(control("evolve.runCount", "target.changed").valid(), "a named target may complete on target.changed");
    struct WrongControl { const char *target, *complete, *workspace; int version; const char *field, *message; };
    for (const WrongControl &w : {WrongControl{"control:t.none", "continue", "Evolve", 3, "target", "unknown control"},
                                  WrongControl{"control:", "continue", "Evolve", 3, "target", "needs a catalog id"},
                                  WrongControl{"control:t.design", "continue", "Evolve", 3, "target", "is in Design, not Evolve"},
                                  WrongControl{"control:t.design", "continue", "", 3, "target", "set the step's workspace"},
                                  WrongControl{"control:t.list", "continue", "Evolve", 2, "target", "needs format_version 3"},
                                  WrongControl{"control:t.list", "continue", "Evolve", 1, "target", "needs format_version 3"},
                                  WrongControl{"control:t.list", "target.activated", "Evolve", 3, "complete", "not a button"},
                                  WrongControl{"control:t.press", "target.changed", "Evolve", 3, "complete", "holds no value"},
                                  WrongControl{"control:t.panel", "target.changed", "Evolve", 3, "complete", "holds no value"},
                                  WrongControl{"editor.line:3", "target.changed", "Editor", 3, "complete", "holds no value"}}) {
        l = control(w.target, w.complete, w.workspace, w.version);
        u.check(!l.valid() && says(d, w.field, w.message), QString("refused: %1 with %2, version %3").arg(w.target, w.complete).arg(w.version));
    }
    l = loadV(QString(), R"({"kind": "tour", "workspace": "Evolve", "title": "T", "text": "x",
        "stops": [{"target": "control:evolve.runCount", "title": "Count", "text": "x", "annotations": [{"target": "control:evolve.nope", "label": "L"}]}]})", &d);
    u.check(!l.valid() && d.size() == 1 && says(d, "stops[0].annotations[0].target", "unknown control"),
            "without a lookup the help catalog answers, for stops and annotations too");
}

UNIT_SUITE(tutorialFormat2)
{
    u.check(FormatVersion >= 2, "this build reads format version 2");
    // Each bundled lesson's declared kinds are the ones a version 1 file would infer.
    const QStringList bundled = {":/tutorials/evolve-first-run.json", ":/tutorials/design-tour.json",
                                 ":/tutorials/editor-first-datafile.json", ":/tutorials/tube-first-step.json",
                                 ":/tutorials/evolve-predict.json", ":/tutorials/editor-repair.json",
                                 ":/tutorials/evolve-transfer.json"};
    QStringList seen;
    for (const auto &path : bundled) {
        QList<Diagnostic> d;
        const auto l = load(path, &d);
        bool inferred = l.valid() && l.formatVersion == 3;
        for (const auto &s : l.steps) {
            inferred &= s.kind == inferKind(s) && stepKinds().contains(s.kind);
            if (!seen.contains(s.kind)) seen << s.kind;
        }
        u.check(inferred, "the lesson declares the kinds its steps imply: " + path);
    }
    seen.sort();
    u.check(seen == QStringList({"action", "blank", "challenge", "predict", "read", "repair"}),
            "the bundled lessons cover every version 1 kind: " + seen.join(", "));
    Step s;
    s.complete = "continue";
    u.check(inferKind(s) == "read", "continue infers read");
    s.complete = "engine.stepSucceeded";
    u.check(inferKind(s) == "action", "an outcome event infers action");

    // A good tour and quizzes.
    QList<Diagnostic> d;
    auto l = loadOne(R"({"kind": "tour", "workspace": "Design", "title": "Tour", "text": "Look.",
        "stops": [{"target": "design.browser", "title": "Browser", "text": "Features."},
                  {"target": "design.properties", "title": "Properties",
                   "annotations": [{"target": "design.ribbon", "label": "Ribbon"}]}]})", &d);
    u.check(l.valid() && l.formatVersion == 2 && l.steps[0].kind == "tour" && l.steps[0].stops.size() == 2
                && l.steps[0].complete == "tour.finished" && l.steps[0].stops[1].annotations.size() == 1,
            "a version 2 tour loads; complete defaults to tour.finished");
    l = loadOne(R"({"kind": "quiz", "title": "Q", "text": "Answer.", "card": {"placement": "inside-tr", "width": 380}, "scrim": "none",
        "quiz": {"type": "single", "question": "b?", "explanation": "b = 0.79206",
                 "choices": [{"text": "longer", "feedback": "The perimeter stays 2π."}, {"text": "shorter", "correct": true}]}})", &d);
    u.check(l.valid() && l.steps[0].quiz.type == "single" && l.steps[0].complete == "quiz.passed" && l.steps[0].card.width == 380
                && l.steps[0].card.placement == "inside-tr" && l.steps[0].scrim == "none" && l.steps[0].answerStep(),
            "a single-choice quiz with card hints and scrim loads");
    l = loadOne(R"({"kind": "quiz", "workspace": "Evolve", "title": "Click", "text": "Click the contact line.",
        "quiz": {"type": "hotspot", "question": "Where?", "target": "evolve.viewport",
                 "regions": [{"id": "contact-line", "correct": true}, {"id": "free-surface", "feedback": "That is the free surface."}]}})", &d);
    u.check(l.valid() && l.steps[0].quiz.regions.size() == 2 && l.steps[0].scrim == "block",
            "a hotspot quiz loads and blocks the scrim by default");
    l = loadOne(R"({"kind": "read", "title": "R", "text": "Read."})", &d);
    u.check(l.valid() && l.steps[0].complete == "continue", "a version 2 read step defaults to continue");
    // D-258 Task 17: the agent's hint ladder.
    l = loadOne(R"({"kind": "read", "title": "R", "text": "Read.", "agent_hints": ["Think of area.", "Count the faces."]})", &d);
    u.check(l.valid() && l.steps[0].agentHints == QStringList{"Think of area.", "Count the faces."} && l.steps[0].hints.isEmpty(),
            "a version 2 step loads agent_hints apart from its hints");

    // Each validation error.
    struct Case { const char *step, *field, *text, *name; int version; };
    const QList<Case> cases = {
        {R"({"title": "T", "text": "x", "complete": "continue", "kind": "read"})", "kind", "needs format_version 2", "a version 1 file using kind", 1},
        {R"({"title": "T", "text": "x", "complete": "continue", "scrim": "none"})", "scrim", "needs format_version 2", "a version 1 file using scrim", 1},
        {R"({"title": "T", "text": "x", "complete": "continue"})", "kind", "is required", "version 2 requires kind", 2},
        {R"({"kind": "lecture", "title": "T", "text": "x", "complete": "continue"})", "kind", "unknown kind", "an unknown kind", 2},
        {R"({"kind": "tour", "title": "T", "text": "x", "stops": []})", "stops", "at least one stop", "a tour with no stops", 2},
        {R"({"kind": "tour", "title": "T", "text": "x", "stops": [{"target": "nowhere", "title": "N"}]})", "stops[0].target", "unknown target", "a stop with an unknown target", 2},
        {R"({"kind": "tour", "workspace": "Evolve", "title": "T", "text": "x", "stops": [{"target": "design.browser", "title": "N"}]})", "stops[0].target", "is in Design", "a stop in another workspace", 2},
        {R"({"kind": "tour", "title": "T", "text": "x", "stops": [{"target": "workspace.bar"}]})", "stops[0].title", "is required", "a stop with no title", 2},
        {R"({"kind": "quiz", "title": "T", "text": "x"})", "quiz", "needs a quiz object", "a quiz step with no quiz", 2},
        {R"({"kind": "read", "title": "T", "text": "x", "quiz": {"type": "single", "question": "q", "choices": [{"text": "a", "correct": true}, {"text": "b"}]}})", "quiz", "only a quiz step", "a quiz on a read step", 2},
        {R"({"kind": "quiz", "title": "T", "text": "x", "quiz": {"type": "single", "question": "q", "choices": [{"text": "a", "correct": true}, {"text": "b", "correct": true}]}})", "quiz.choices", "exactly one correct", "single with two correct choices", 2},
        {R"({"kind": "quiz", "title": "T", "text": "x", "quiz": {"type": "multi", "question": "q", "choices": [{"text": "a"}, {"text": "b"}]}})", "quiz.choices", "at least one correct", "multi with none correct", 2},
        {R"({"kind": "quiz", "title": "T", "text": "x", "quiz": {"type": "numeric", "question": "q", "answer": 1}})", "quiz.tolerance", "greater than 0", "numeric without tolerance", 2},
        {R"({"kind": "quiz", "title": "T", "text": "x", "quiz": {"type": "numeric", "question": "q", "answer": 1, "tolerance": 0}})", "quiz.tolerance", "greater than 0", "numeric with tolerance 0", 2},
        {R"({"kind": "quiz", "title": "T", "text": "x", "quiz": {"type": "hotspot", "question": "q", "regions": [{"id": "wall", "correct": true}]}})", "quiz.target", "names the target", "hotspot without a target", 2},
        {R"({"kind": "quiz", "title": "T", "text": "x", "quiz": {"type": "hotspot", "question": "q", "target": "evolve.viewport", "regions": []}})", "quiz.regions", "at least one region", "hotspot without regions", 2},
        {R"({"kind": "quiz", "title": "T", "text": "x", "quiz": {"type": "hotspot", "question": "q", "target": "evolve.viewport", "regions": [{"id": "wall"}, {"id": "free-surface"}]}})", "quiz.regions", "exactly one correct region", "hotspot with no correct region", 2},
        {R"({"kind": "quiz", "title": "T", "text": "x", "quiz": {"type": "essay", "question": "q"}})", "quiz.type", "single, multi, numeric, hotspot or blank", "an unknown quiz type", 2},
        {R"({"kind": "read", "title": "T", "text": "x", "scrim": "fog"})", "scrim", "dim, block or none", "an unknown scrim", 2},
        {R"({"title": "T", "text": "x", "complete": "continue", "agent_hints": ["a"]})", "agent_hints", "needs format_version 2", "a version 1 file using agent_hints", 1},
        {R"({"kind": "read", "title": "T", "text": "x", "agent_hints": ["a", ""]})", "agent_hints", "non-empty strings", "an empty agent hint", 2},
        {R"({"kind": "read", "title": "T", "text": "x", "agent_hints": "a"})", "agent_hints", "non-empty strings", "agent_hints that is not a list", 2},
        {R"({"kind": "read", "title": "T", "text": "x", "card": {"placement": "middle"}})", "card.placement", "unknown placement", "an unknown card placement", 2},
        {R"({"kind": "read", "title": "T", "text": "x", "card": {"width": 600}})", "card.width", "300 to 420", "a card width out of range", 2},
        {R"({"kind": "read", "title": "T", "text": "x", "complete": "engine.stepSucceeded"})", "complete", "completes on \"continue\"", "a read step with an outcome event", 2},
        {R"({"kind": "action", "title": "T", "text": "x", "complete": "continue"})", "kind", "an action step completes on an outcome", "an action step on continue", 2},
        {R"({"kind": "tour", "title": "T", "text": "x", "complete": "continue", "stops": [{"target": "workspace.bar", "title": "B"}]})", "complete", "tour.finished", "a tour on continue", 2},
    };
    for (const auto &c : cases) {
        QList<Diagnostic> dd;
        const auto bad = loadOne(c.step, &dd, c.version);
        QStringList texts;
        for (const auto &x : dd) texts << x.field + ": " + x.message;
        u.check(!bad.valid() && says(dd, c.field, c.text), QString("refused: %1 (%2)").arg(c.name, texts.join("; ")));
    }

    // Each checker branch.
    QuizDef single;
    single.type = "single";
    single.explanation = "Right.";
    single.choices = {{"longer", "The perimeter stays 2π, so b shrinks.", false}, {"shorter", QString(), true}, {"stays 1", QString(), false}};
    auto r = checkQuiz(single, {}, QString(), QString());
    u.check(!r.correct && r.feedback.contains("Choose"), "single: no choice asks for one");
    r = checkQuiz(single, {0}, QString(), QString());
    u.check(!r.correct && r.feedback.contains("perimeter"), "single: a wrong choice gives its own feedback");
    r = checkQuiz(single, {2}, QString(), QString());
    u.check(!r.correct && r.feedback.contains("Try again"), "single: a wrong choice without feedback says try again");
    r = checkQuiz(single, {1}, QString(), QString());
    u.check(r.correct && r.feedback == "Right.", "single: the correct choice passes with the explanation");
    QuizDef multi = single;
    multi.type = "multi";
    multi.choices = {{"a", QString(), true}, {"b", "b is wrong.", false}, {"c", QString(), true}};
    u.check(!checkQuiz(multi, {}, QString(), QString()).correct, "multi: nothing chosen fails");
    r = checkQuiz(multi, {0, 1}, QString(), QString());
    u.check(!r.correct && r.feedback == "b is wrong.", "multi: a wrong choice explains itself");
    r = checkQuiz(multi, {0}, QString(), QString());
    u.check(!r.correct && r.feedback.contains("another answer"), "multi: a missing correct choice is named");
    u.check(checkQuiz(multi, {2, 0}, QString(), QString()).correct, "multi: every correct choice and no wrong one passes");
    QuizDef numeric;
    numeric.type = "numeric";
    numeric.answer = 0.9700707;
    numeric.tolerance = 1e-3;
    numeric.units = "m";
    numeric.valueFeedback = {{0.941, 0, "That is a·b; Lref is its square root."}, {0.99, 0.005, "Too large."}};
    r = checkQuiz(numeric, {}, "about one", QString());
    u.check(!r.correct && r.feedback == "Enter a number.", "numeric: text that is not a number");
    u.check(checkQuiz(numeric, {}, "0.97007", QString()).correct, "numeric: within tolerance passes");
    u.check(checkQuiz(numeric, {}, " 0.9705 m", QString()).correct, "numeric: units after the number are accepted");
    r = checkQuiz(numeric, {}, "0.9414", QString());
    u.check(!r.correct && r.feedback.contains("a·b"), "numeric: an expected wrong value gets its feedback");
    r = checkQuiz(numeric, {}, "0.993", QString());
    u.check(!r.correct && r.feedback == "Too large.", "numeric: feedback with its own tolerance");
    r = checkQuiz(numeric, {}, "0.5", QString());
    u.check(!r.correct && r.feedback.contains("0.5"), "numeric: another wrong value names it");
    QuizDef hot;
    hot.type = "hotspot";
    hot.explanation = "The contact line is on the wall.";
    hot.regions = {{"contact-line", QString(), true}, {"free-surface", "That is the free surface.", false}, {"wall", QString(), false}};
    u.check(checkQuiz(hot, {}, QString(), "contact-line").correct, "hotspot: the correct region passes");
    r = checkQuiz(hot, {}, QString(), "free-surface");
    u.check(!r.correct && r.feedback.contains("free surface"), "hotspot: a wrong region explains itself");
    r = checkQuiz(hot, {}, QString(), "wall");
    u.check(!r.correct && r.feedback.contains("not the right place"), "hotspot: a wrong region without feedback");
    r = checkQuiz(hot, {}, QString(), "none");
    u.check(!r.correct && r.feedback.contains("model"), "hotspot: a miss asks for a click on the model");
}

// ---- Tours and quizzes in the session (Task 9) ------------------------------
#include "tutorial/session.h"
#include <QJsonArray>

UNIT_SUITE(tutorialTourQuiz)
{
    MemoryFiles f;
    f.map["/l/lesson.json"] = R"({"format_version": 2, "id": "tq", "title": "TQ",
      "modules": ["tour", "quiz", "edit", "num"],
      "library": {
        "tour": {"kind": "tour", "workspace": "Design", "title": "Tour", "text": "Look.",
                 "stops": [{"target": "design.browser", "title": "Browser"}, {"target": "design.properties", "title": "Properties"},
                           {"target": "design.ribbon", "title": "Ribbon"}]},
        "quiz": {"kind": "quiz", "workspace": "Design", "title": "Q", "text": "Answer.",
                 "quiz": {"type": "single", "question": "b?", "choices": [{"text": "longer"}, {"text": "shorter", "correct": true}]}},
        "edit": {"kind": "read", "workspace": "Editor", "title": "Read", "text": "Read.", "hints": ["Look up."]},
        "num": {"kind": "quiz", "workspace": "Evolve", "title": "N", "text": "Lref.",
                "quiz": {"type": "numeric", "question": "Lref?", "answer": 0.97007, "tolerance": 0.001}}
      }})";
    QList<Diagnostic> d;
    const auto l = load("/l/lesson.json", &d, f.reader());
    u.check(l.valid(), "the tour and quiz lesson loads");
    if (!l.valid()) return;
    u.check(l.steps[1].solution == "shorter" && l.steps[3].solution == "0.97007", "Reveal answer shows the correct choice or value");
    Session s(l);
    s.start();
    u.check(s.stop() == 0 && !s.previousStop(), "a tour starts at its first stop; there is no stop before it");
    u.check(!s.event("tour.finished", s.token()) && s.current() == 0, "tour.finished before the last stop does not complete it");
    const auto token = s.token();
    u.check(s.nextStop() && s.stop() == 1 && s.nextStop() && s.stop() == 2 && !s.nextStop(), "Next moves stop by stop to the last");
    u.check(s.token() == token, "moving between stops keeps the step's token");
    u.check(s.previousStop() && s.stop() == 1 && s.nextStop(), "Back moves one stop");
    u.check(s.event("tour.finished", s.token()) && s.current() == 1 && s.stop() == 0, "the last stop's Next completes the tour");
    s.noteAttempt();
    s.noteAttempt();
    s.noteAttempt();
    u.check(s.help(1).attempts == 3 && s.assistance(1) == Assistance::Independent, "quiz attempts are counted, not as help");
    // The progress record keeps attempts and an older record without them restores 0.
    const auto record = s.progress();
    u.check(record.value("help").toObject().value("quiz").toObject().value("attempts").toInt() == 3, "progress keeps the attempts");
    Session back(l);
    back.restore(record);
    u.check(back.current() == 1 && back.help(1).attempts == 3 && back.completed(0), "a restore brings the attempts back");
    QJsonObject old = record;
    QJsonObject help = old.value("help").toObject();
    QJsonObject q = help.value("quiz").toObject();
    q.remove("attempts");
    help.insert("quiz", q);
    old.insert("help", help);
    Session older(l);
    older.restore(old);
    u.check(older.current() == 1 && older.help(1).attempts == 0, "an older record without attempts restores 0");
    u.check(s.event("quiz.passed", s.token()) && s.current() == 2, "quiz.passed completes the quiz");
    s.nextHint();
    s.continueStep();
    s.noteRetry();
    u.check(s.event("quiz.passed", s.token()) && s.state() == Session::State::Finished, "the numeric quiz completes the lesson");
    const auto recap = recapLines(s);
    u.check(recap.value(1).contains("Q — independently, 3 tries"), "the recap names a quiz's tries: " + recap.value(1));
    u.check(!recap.value(0).contains("tries"), "a tour has no tries in the recap");
    const QString by = workspaceRecap(s);
    u.check(by == QString::fromUtf8("Design 2/2 on your own · Editor 1/1, one hint · Evolve 1/1, one retry"),
            "the per-workspace recap: " + by);
    Session fresh(l);
    u.check(workspaceRecap(fresh).startsWith("Design 0/2"), "an unstarted lesson recaps 0 done per workspace");
}

// ---- Targets with a parameter (Task 10) -------------------------------------
UNIT_SUITE(tutorialParameterTargets)
{
    QString w, why;
    u.check(parameterisedTarget("design.parameter:AR", &w, &why) && w == "Design" && why.isEmpty() && targetParameter("design.parameter:AR") == "AR",
            "design.parameter:AR is a Design target with parameter AR");
    u.check(parameterisedTarget("evolve.inspector:Total energy", &w, &why) && w == "Evolve" && why.isEmpty()
                && targetParameter("evolve.inspector:Total energy") == "Total energy",
            "evolve.inspector:Total energy keeps its spaces");
    u.check(parameterisedTarget("editor.line:1700", &w, &why) && w == "Editor" && why.isEmpty() && targetParameter("editor.line:1700") == "1700",
            "editor.line:1700 is an Editor target");
    u.check(parameterisedTarget("editor.line:0", &w, &why) && why.contains("at least 1"), "editor.line:0 is malformed");
    u.check(parameterisedTarget("editor.line:x", &w, &why) && why.contains("line number"), "editor.line:x is malformed");
    u.check(parameterisedTarget("design.parameter:", &w, &why) && why.contains("needs a name"), "an empty parameter is malformed");
    u.check(!parameterisedTarget("evolve.viewport") && !parameterisedTarget("feature:Tube") && !parameterisedTarget("blank:th"),
            "catalog, feature and blank targets are not parameterised");
    u.check(findTarget("evolve.consoleInput") && findTarget("evolve.consoleInput")->objectName == "consoleInput",
            "evolve.consoleInput is in the catalog");
    QList<Diagnostic> d;
    auto l = loadOne(R"({"kind": "read", "workspace": "Design", "title": "AR", "text": "This field.", "target": "design.parameter:AR",
        "annotations": [{"target": "design.parameter:th", "label": "th"}]})", &d);
    u.check(l.valid(), "a version 2 step may target design.parameter:AR and tag design.parameter:th");
    l = loadOne(R"({"kind": "tour", "workspace": "Evolve", "title": "T", "text": "x",
        "stops": [{"target": "evolve.inspector:Total energy", "title": "E"}, {"target": "evolve.consoleInput", "title": "In"}]})", &d);
    u.check(l.valid(), "tour stops may use evolve.inspector:KEY and evolve.consoleInput");
    l = loadOne(R"({"kind": "quiz", "workspace": "Editor", "title": "L", "text": "x", "target": "editor.line:1700",
        "quiz": {"type": "single", "question": "q", "choices": [{"text": "a", "correct": true}, {"text": "b"}]}})", &d);
    u.check(l.valid() && l.steps[0].target == "editor.line:1700", "a quiz may be tagged on editor.line:1700");
    l = loadOne(R"({"title": "T", "text": "x", "complete": "continue", "target": "design.parameter:AR"})", &d, 1);
    u.check(!l.valid() && says(d, "target", "needs format_version 2"), "a version 1 file cannot use a parameterised target");
    l = loadOne(R"({"kind": "read", "workspace": "Evolve", "title": "T", "text": "x", "target": "design.parameter:AR"})", &d);
    u.check(!l.valid() && says(d, "target", "is in Design, not Evolve"), "a parameterised target in another workspace is refused");
    l = loadOne(R"({"kind": "action", "workspace": "Editor", "title": "T", "text": "x", "target": "editor.line:3", "complete": "target.activated"})", &d);
    u.check(!l.valid() && says(d, "complete", "cannot be activated"), "a line cannot be activated");
    l = loadOne(R"({"kind": "read", "workspace": "Editor", "title": "T", "text": "x", "target": "editor.line:0"})", &d);
    u.check(!l.valid() && says(d, "target", "at least 1"), "a malformed line target is refused");
}

// ---- Choice blanks and card blanks (Task 11) --------------------------------
UNIT_SUITE(tutorialCardBlanks)
{
    // A choice blank in an exercise: parsed, judged by its token check.
    QList<Diagnostic> d;
    MemoryFiles f;
    f.map["/l/t.fe"] = "gap_constant {{blank:gap}}\n";
    auto exerciseLesson = [&](const QString &blank, int version) {
        f.map["/l/lesson.json"] = QString(R"({"format_version": %1, "id": "c", "title": "C", "modules": ["s"], "library": {"s":
            {%2"workspace": "Editor", "title": "Gap", "text": "Choose.", "complete": "exercise.passed",
             "exercise": {"document": "t.fe", "blanks": [%3]}}}})")
                                      .arg(version).arg(version >= 2 ? R"("kind": "blank", )" : "").arg(blank).toUtf8();
        return load("/l/lesson.json", &d, f.reader());
    };
    auto l = exerciseLesson(R"({"id": "gap", "label": "gap_constant", "check": {"type": "token", "accept": ["1"]}, "choices": ["0", "1"],
        "feedback": [{"answer": "0", "text": "The straight contact-line edges cut across the curved wall."}]})", 2);
    u.check(l.valid() && l.steps[0].exercise.blanks[0].choices == QStringList({"0", "1"}), "a version 2 exercise blank may offer choices");
    QString m;
    const auto &gap = l.steps[0].exercise.blanks.value(0);
    u.check(judge(gap, "0", &m) == Verdict::Wrong && m.contains("curved wall") && judge(gap, "1", &m) == Verdict::Correct,
            "a choice blank is judged by its token check and feedback");
    l = exerciseLesson(R"({"id": "gap", "label": "g", "check": {"type": "token", "accept": ["1"]}, "choices": ["0", "1"]})", 1);
    u.check(!l.valid() && says(d, "exercise.blanks[0].choices", "needs format_version 2"), "a version 1 file cannot use choices");
    l = exerciseLesson(R"({"id": "gap", "label": "g", "check": {"type": "token", "accept": ["1"]}, "choices": ["0", "2"]})", 2);
    u.check(!l.valid() && says(d, "exercise.blanks[0].choices", "no choice is an accepted answer"), "choices without the answer are refused");
    l = exerciseLesson(R"({"id": "gap", "label": "g", "check": {"type": "token", "accept": ["1"]}, "choices": ["1"]})", 2);
    u.check(!l.valid() && says(d, "exercise.blanks[0].choices", "at least two"), "a single choice is refused");

    // A card blank quiz.
    l = loadOne(R"({"kind": "quiz", "title": "E*", "text": "Complete the formula.",
        "quiz": {"type": "blank", "question": "Scale the energy", "text": "E* = E / {{blank:len}}^2", "explanation": "Lref = sqrt(a b).",
                 "blanks": [{"id": "len", "label": "the length", "check": {"type": "token", "accept": ["Lref"], "case": "insensitive"},
                             "feedback": [{"answer": "a", "text": "a alone is not the length scale."}]}]}})", &d);
    u.check(l.valid() && l.steps[0].quiz.type == "blank" && l.steps[0].quiz.blanks.size() == 1
                && l.steps[0].solution.contains("Lref"),
            "a card blank quiz loads and its solution is the accepted answer");
    QStringList parts;
    QString why;
    u.check(splitCardText(l.steps[0].quiz, &parts, &why) && parts == QStringList({"E* = E / ", "len", "^2"}),
            "the text splits at its marker: " + parts.join(" | "));
    const auto &quiz = l.steps[0].quiz;
    int focus = -2;
    auto r = checkCardBlanks(quiz, {""}, &focus);
    u.check(!r.correct && r.feedback.contains("is empty") && focus == 0, "an empty card blank is reported first");
    r = checkCardBlanks(quiz, {"a"}, &focus);
    u.check(!r.correct && r.feedback.contains("not the length scale"), "a wrong card blank gets its feedback");
    r = checkCardBlanks(quiz, {"lref"}, &focus);
    u.check(r.correct && r.feedback.contains("sqrt") && focus == -1, "the right answer passes (case-insensitive)");
    // Errors.
    struct Case { const char *quiz, *field, *text, *name; };
    const QList<Case> cases = {
        {R"({"type": "blank", "question": "q", "text": "x {{blank:a}}", "blanks": [{"id": "b", "label": "B", "check": {"type": "integer", "accept": [1]}}]})",
         "quiz.text", "unknown blank", "a marker with no blank"},
        {R"({"type": "blank", "question": "q", "text": "x", "blanks": [{"id": "b", "label": "B", "check": {"type": "integer", "accept": [1]}}]})",
         "quiz.text", "has no {{blank:b}}", "a blank with no marker"},
        {R"({"type": "blank", "question": "q", "text": "{{blank:b}} {{blank:b}}", "blanks": [{"id": "b", "label": "B", "check": {"type": "integer", "accept": [1]}}]})",
         "quiz.text", "appears twice", "a repeated marker"},
        {R"({"type": "blank", "question": "q", "text": "{{blank:b}}", "blanks": [{"id": "b", "label": "B", "check": {"type": "engine"}}]})",
         "quiz.blanks", "no engine check", "an engine check in the card"},
        {R"({"type": "blank", "question": "q", "text": "{{blank:b}}"})", "quiz.blanks", "lists its blanks", "no blanks"},
        {R"({"type": "single", "question": "q", "text": "{{blank:b}}", "choices": [{"text": "a", "correct": true}, {"text": "b"}]})",
         "quiz.text", "only a card blank", "text on a single quiz"},
    };
    for (const auto &c : cases) {
        QList<Diagnostic> dd;
        const auto bad = loadOne(QString(R"({"kind": "quiz", "title": "T", "text": "x", "quiz": %1})").arg(c.quiz), &dd);
        QStringList texts;
        for (const auto &x : dd) texts << x.field + ": " + x.message;
        u.check(!bad.valid() && says(dd, c.field, c.text), QString("refused: %1 (%2)").arg(c.name, texts.join("; ")));
    }
}

// ---- Try definitions and the criteria evaluator (Task 12) -------------------
#include <QJsonDocument>

UNIT_SUITE(tutorialCriteria)
{
    const ValueSource none = [](const QString &) -> std::optional<QString> { return std::nullopt; };
    QHash<QString, QString> values = {{"a", "2"}, {"b", "3"}, {"x", "1.5"}, {"word", "abc"}};
    const ValueSource src = [&](const QString &p) -> std::optional<QString> {
        if (!values.contains(p)) return std::nullopt;
        return values.value(p);
    };
    QString e;
    auto val = [&](const QString &expr) { e.clear(); const auto v = evaluateExpression(expr, src, &e); return v ? *v : qQNaN(); };
    u.near(val("1 + 2 * 3"), 7, 1e-12, "* binds tighter than +");
    u.near(val("(1 + 2) * 3"), 9, 1e-12, "parentheses");
    u.near(val("2 ^ 3 ^ 2"), 512, 1e-9, "^ is right associative");
    u.near(val("-2 ^ 2"), -4, 1e-12, "unary minus applies after ^");
    u.near(val("8 / 4 / 2"), 1, 1e-12, "/ is left associative");
    u.near(val("sqrt(a * b) + 1e-3"), std::sqrt(6.0) + 1e-3, 1e-12, "sqrt, paths and exponent notation");
    u.near(val("a - -b"), 5, 1e-12, "a double minus");
    u.check(!evaluateExpression("1 +", src, &e) && e.contains("ends early"), "an incomplete expression: " + e);
    u.check(!evaluateExpression("(1 + 2", src, &e) && e.contains("missing )"), "an unclosed parenthesis: " + e);
    u.check(!evaluateExpression("cos(a)", src, &e) && e.contains("only sqrt"), "no other functions: " + e);
    u.check(!evaluateExpression("a / (b - 3)", src, &e) && e.contains("division by zero"), "division by zero: " + e);
    u.check(!evaluateExpression("missing * 2", src, &e) && e.contains("missing is not published"), "an absent path is named: " + e);
    u.check(!evaluateExpression("word + 1", src, &e) && e.contains("not a number"), "a non-number is named: " + e);
    u.check(!evaluateExpression("1 2", src, &e) && e.contains("unexpected"), "trailing input: " + e);
    u.check(validExpression("bodies[1].volume / (parameters[aa].value*parameters[bb].value)^1.5", &e)
                && expressionPaths("bodies[1].volume / (parameters[aa].value*parameters[bb].value)^1.5")
                       == QStringList({"bodies[1].volume", "parameters[aa].value", "parameters[bb].value"}),
            "the plan's V* expression is valid and reads three paths");
    u.check(!validExpression("", &e) && !validExpression("2 *", &e), "empty and incomplete expressions are invalid");

    // Published state: paths, design: paths, stale volumes.
    const auto state = QJsonDocument::fromJson(R"({"total_energy": "1.2345678901", "volumes_current": true,
        "bodies": [{"ordinal": 1, "volume": "0.44777"}],
        "parameters": [{"name": "aa", "value": "1.18809"}, {"name": "bb", "value": "0.79206"}]})").object();
    const ValueSource design = [](const QString &p) -> std::optional<QString> {
        if (p == "parameters.AR") return QString("1.5");
        if (p == "activeShape") return QString("End drop");
        return std::nullopt;
    };
    auto pub = publishedSource(state, design);
    auto why = publishedReason(state);
    Criterion vstar;
    vstar.label = "V* = 0.5";
    vstar.value = "bodies[1].volume / (parameters[aa].value*parameters[bb].value)^1.5";
    vstar.equals = 0.5;
    vstar.tolerance = 1e-3;
    vstar.wrong = "V* is {value}, the seed volume.";
    auto r = evaluate(vstar, pub, {}, why);
    u.check(r.state == CriterionResult::Fail && r.measured.startsWith("0.4905") && r.message == "V* is " + r.measured + ", the seed volume.",
            "the seed's V* fails and {value} names it: " + r.message);
    Criterion e1;
    e1.label = "E*";
    e1.value = "total_energy";
    e1.equals = 1.2345678901;
    e1.tolerance = 1e-12;
    u.check(evaluate(e1, pub, {}, why).state == CriterionResult::Pass, "a published value within tolerance passes");
    Criterion bound = e1;
    bound.below = 2;
    u.check(evaluate(bound, pub, {}, why).state == CriterionResult::Pass, "below a bound passes");
    bound.below.reset();
    bound.above = 2;
    u.check(evaluate(bound, pub, {}, why).state == CriterionResult::Fail, "above a bound fails when it is not");
    Criterion ar;
    ar.label = "AR";
    ar.value = "design:parameters.AR";
    ar.equals = 1.5;
    ar.tolerance = 1e-9;
    u.check(evaluate(ar, pub, {}, why).state == CriterionResult::Pass, "a design: path is read from the Design document");
    Criterion shape;
    shape.label = "shape";
    shape.value = "design:activeShape";
    shape.hasText = true;
    shape.text = "End drop";
    u.check(evaluate(shape, pub, {}, why).state == CriterionResult::Pass, "a text criterion compares the string");
    shape.text = "Plug";
    shape.wrong = "The active shape is {value}.";
    r = evaluate(shape, pub, {}, why);
    u.check(r.state == CriterionResult::Fail && r.message == "The active shape is End drop.", "a text mismatch names the value");
    Criterion th = ar;
    th.value = "design:parameters.th";
    r = evaluate(th, pub, {}, why);
    u.check(r.state == CriterionResult::CouldNotCheck && r.message.contains("Design document has no parameters.th"),
            "a missing design value could not be checked: " + r.message);
    QJsonObject stale = state;
    stale.insert("volumes_current", false);
    r = evaluate(vstar, publishedSource(stale, design), {}, publishedReason(stale));
    u.check(r.state == CriterionResult::CouldNotCheck && r.message.contains("not current"),
            "a volume the engine marks not current gives could not check, never a pass: " + r.message);
    r = evaluate(e1, publishedSource(QJsonObject(), design), {}, publishedReason(QJsonObject()));
    u.check(r.state == CriterionResult::CouldNotCheck && r.message.contains("no state"), "no published state: " + r.message);
    // Event criteria.
    Criterion solved;
    solved.label = "fluid_solve finished";
    solved.event = "engine.commandSucceeded";
    solved.command = "^\\s*fluid_solve\\b";
    u.check(evaluate(solved, none, {"engine.commandSucceeded\tg 10"}).state == CriterionResult::Fail,
            "another command does not satisfy the event criterion");
    r = evaluate(solved, none, {"engine.commandSucceeded\tg 10", "engine.commandSucceeded\tfluid_solve"});
    u.check(r.state == CriterionResult::Pass && r.measured == "fluid_solve", "the matching command passes");

    // Parsing and the lesson's checkpoints.
    MemoryFiles f;
    f.map["/l/seed.fe"] = "// seed\n";
    auto tryLesson = [&](const QString &tryJson, const QString &checkpoints) {
        f.map["/l/lesson.json"] = QString(R"({"format_version": 2, "id": "t", "title": "T", %1 "modules": ["s"],
            "library": {"s": {"kind": "try", "workspace": "Evolve", "title": "Solve", "text": "Solve it.", "try": %2}}})")
                                      .arg(checkpoints, tryJson).toUtf8();
        QList<Diagnostic> dd;
        auto l = load("/l/lesson.json", &dd, f.reader());
        return std::make_pair(l, dd);
    };
    auto [good, gd] = tryLesson(R"J({"goal": "Solve at V* = 0.5.", "checkpoint": "seed",
        "criteria": [{"label": "V* = 0.5", "value": "bodies[1].volume / (parameters[aa].value*parameters[bb].value)^1.5", "equals": 0.5, "tolerance": 1e-3},
                     {"label": "E*", "value": "total_energy / (parameters[aa].value*parameters[bb].value)", "equals": 0.2935, "tolerance": 2e-3,
                      "source": "research/jaron-2008/reports/problem5.html"},
                     {"label": "fluid_solve finished", "event": "engine.commandSucceeded", "command": "^\\s*fluid_solve\\b"}],
        "wrong": {"V* = 0.5": "V* is {value}, the seed volume."}})J", R"("checkpoints": {"seed": "seed.fe"},)");
    u.check(good.valid() && good.steps[0].kind == "try" && good.steps[0].complete == "try.passed" && good.steps[0].tryIt.criteria.size() == 3
                && good.checkpoints.value("seed") == "/l/seed.fe" && good.steps[0].tryIt.criteria[0].wrong.contains("{value}"),
            "the plan's try loads with its checkpoint; try-level wrong text reaches the criterion");
    struct Case { const char *tryJson, *checkpoints, *field, *text, *name; };
    const QList<Case> cases = {
        {R"({"goal": "g", "criteria": []})", "", "try.criteria", "at least one", "no criteria"},
        {R"({"criteria": [{"label": "a", "value": "1", "equals": 1, "tolerance": 0}]})", "", "try.goal", "is required", "no goal"},
        {R"({"goal": "g", "criteria": [{"label": "a"}]})", "", "try.criteria[0]", "names a value or an event", "a criterion with nothing"},
        {R"({"goal": "g", "criteria": [{"label": "a", "value": "1 +", "equals": 1, "tolerance": 0}]})", "", "try.criteria[0].value", "ends early", "a bad expression"},
        {R"({"goal": "g", "criteria": [{"label": "a", "value": "x"}]})", "", "try.criteria[0]", "equals and tolerance", "a value without equals"},
        {R"({"goal": "g", "criteria": [{"label": "a", "event": "engine.commandSucceeded", "value": "x"}]})", "", "try.criteria[0]", "not both", "event and value"},
        {R"({"goal": "g", "criteria": [{"label": "a", "value": "x", "equals": 1, "tolerance": 0}, {"label": "a", "value": "y", "equals": 1, "tolerance": 0}]})", "", "try.criteria[1].label", "duplicate", "duplicate labels"},
        {R"({"goal": "g", "checkpoint": "other", "criteria": [{"label": "a", "value": "x", "equals": 1, "tolerance": 0}]})", R"("checkpoints": {"seed": "seed.fe"},)", "try.checkpoint", "no checkpoint", "an undeclared checkpoint"},
        {R"({"goal": "g", "criteria": [{"label": "a", "value": "x", "equals": 1, "tolerance": 0}]})", R"("checkpoints": {"seed": "missing.fe"},)", "checkpoints.seed", "cannot read", "a missing checkpoint fixture"},
        {R"({"goal": "g", "criteria": [{"label": "a", "value": "x", "equals": 1, "tolerance": 0}], "wrong": {"b": "t"}})", "", "try.wrong", "no criterion labelled", "wrong text for no criterion"},
    };
    for (const auto &c : cases) {
        auto [bad, dd] = tryLesson(c.tryJson, c.checkpoints);
        QStringList texts;
        for (const auto &x : dd) texts << x.field + ": " + x.message;
        u.check(!bad.valid() && says(dd, c.field, c.text), QString("refused: %1 (%2)").arg(c.name, texts.join("; ")));
    }
    QList<Diagnostic> d1;
    f.map["/l/v1.json"] = R"({"format_version": 1, "id": "v", "title": "V", "checkpoints": {"seed": "seed.fe"}, "modules": ["s"],
        "library": {"s": {"title": "T", "text": "x", "complete": "continue"}}})";
    u.check(!load("/l/v1.json", &d1, f.reader()).valid() && says(d1, "checkpoints", "needs format_version 2"), "a version 1 lesson cannot declare checkpoints");
}

// ---- Design values (Task 13) --------------------------------------------------
#include "tutorial/designvalue.h"
#include "fluid/templates.h"

UNIT_SUITE(tutorialValues)
{
    const QHash<QString, QString> published = {{"total_energy", "5.23598775598298912"}, {"bodies[1].volume", "1"}, {"big", "1234567.8"},
                                               {"tiny", "0.00000012345"}, {"zero", "0"}, {"name", "wall <b>"}, {"half", "-0.5"}};
    QStringList asked;
    auto read = [&](const QString &path) -> std::optional<QString> {
        asked << path;
        return published.contains(path) ? std::optional<QString>(published.value(path)) : std::nullopt;
    };
    struct Case { const char *text, *shown; };
    for (const Case &c : {Case{"No value here, {value} neither.", "No value here, {value} neither."},
                          Case{"E = {value:total_energy}.", "E = 5.23598775598298912."},
                          Case{"{value: total_energy }", "5.23598775598298912"},
                          Case{"{value:total_energy|3}", "5.24"},
                          Case{"{value:total_energy | 1}", "5"},
                          Case{"{value:bodies[1].volume|3}", "1.00"},
                          Case{"{value:big|2}", "1200000"},
                          Case{"{value:tiny|3}", "1.23e-07"},
                          Case{"{value:zero|3}", "0"},
                          Case{"{value:half|2}", "-0.50"},
                          Case{"{value:2*bodies[1].volume}", "2"},
                          Case{"{value:total_energy/3|4}", "1.745"},
                          Case{"{value:name}", "wall <b>"},
                          Case{"{value:name|3}", "not available"},
                          Case{"{value:missing} and {value:zero}", "not available and 0"},
                          Case{"{value:1/zero|3}", "not available"},
                          Case{"{value:total_energy|0}", "not available"},
                          Case{"{value:}", "not available"},
                          Case{"open {value:total_energy", "open {value:total_energy"}}) {
        const QString shown = fillValues(c.text, read);
        u.check(shown == c.shown, QString("%1 shows as %2 (%3)").arg(c.text, c.shown, shown));
    }
    u.check(fillValues("{value:total_energy}", {}) == "not available", "without a source a value is not available");
    asked.clear();
    fillValues("plain", read);
    u.check(asked.isEmpty(), "text without a marker reads nothing");
    // A body volume that is not current is not shown.
    const QJsonObject stale{{"volumes_current", false}, {"bodies", QJsonArray{QJsonObject{{"id", 1}, {"volume", 2.5}}}}};
    u.check(fillValues("{value:bodies[1].volume}", publishedSource(stale, {})) == "not available", "a volume that is not current is not shown");

    // The loader checks every marker, in each field that takes one.
    auto loadStep = [&](const QString &step, int version, QList<Diagnostic> *d) {
        MemoryFiles f;
        f.map["/l/lesson.json"] = QString(R"({"format_version": %1, "id": "v", "title": "V", "modules": ["s"], "library": {"s": %2}})")
                                      .arg(version).arg(step).toUtf8();
        return load("/l/lesson.json", d, f.reader());
    };
    const QString reading = R"({"kind": "read", "title": "T", "text": "%1", "success": "%2"})";
    const QString tour = R"({"kind": "tour", "workspace": "Evolve", "title": "T", "text": "x", "stops": [{"target": "evolve.run", "title": "Run", "text": "%1"}]})";
    QList<Diagnostic> d;
    u.check(loadStep(reading.arg("{value:total_energy|4}", "{value:2*bodies[1].volume}"), 3, &d).valid() && d.isEmpty(), "good markers load");
    struct Wrong { QString step; int version; const char *field, *message; };
    for (const Wrong &w : {Wrong{reading.arg("{value:1+}", ""), 3, "text", "ends early"},
                           Wrong{reading.arg("x", "{value:sin(1)}"), 3, "success", "only sqrt"},
                           Wrong{QString(R"({"kind": "read", "title": "T", "text": "x", "feedback": "{value:}"})"), 3, "feedback", "empty"},
                           Wrong{tour.arg("{value:(1}"), 3, "stops[0].text", "missing )"},
                           Wrong{reading.arg("{value:a|0}", ""), 3, "text", "from 1 to 15"},
                           Wrong{reading.arg("{value:a|x}", ""), 3, "text", "from 1 to 15"},
                           Wrong{reading.arg("{value:a} {value:b", ""), 3, "text", "no closing"},
                           Wrong{reading.arg("{value:a}", ""), 2, "text", "needs format_version 3"}})
        u.check(!loadStep(w.step, w.version, &d).valid() && says(d, w.field, w.message),
                QString("refused in %1: %2 (%3)").arg(w.field, w.message, d.isEmpty() ? QString() : d[0].text()));
}

UNIT_SUITE(tutorialDesignValues)
{
    Fluid::FluidDesign swept;
    u.check(designValue(swept, "sweepSetup.body") == QString("none") && !designValue(swept, "sweepSetup.from"), "no sweep before one is configured");
    Fluid::Feature pool;
    pool.id = "pool";
    pool.name = "Pool";
    swept.features = {pool};
    swept.parameters = {{"angle", "theta", "90", true}, {"size", "radius", "1", false}};
    swept.sweep.body = "pool";
    swept.sweep.variable = "theta";
    swept.sweep.from = " 90";
    swept.regime.families = QStringList{"pool"};
    swept.regime.angles = "30:30:60";
    u.check(designValue(swept, "sweepSetup.body") == QString("Pool") && designValue(swept, "sweepSetup.variable") == QString("theta")
                && designValue(swept, "sweepSetup.from") == QString("90"), "the configured sweep is readable");
    u.check(designValue(swept, "runtime.theta") == QString("true") && designValue(swept, "runtime.radius") == QString("false")
                && !designValue(swept, "runtime.other"), "a runtime parameter is told from a fixed one");
    u.check(designValue(swept, "regimeSetup.shapes") == QString("Pool") && designValue(swept, "regimeSetup.angles") == QString("30, 60"),
            "the regime map's shapes and angles are readable");
    Fluid::FluidDesign drawing;
    Fluid::ReferenceBody ref;
    ref.id = "ref";
    ref.source.format = "step";
    ref.source.units = "mm";
    drawing.references << ref;
    Fluid::Feature wall;
    wall.role = Fluid::Role::Wall;
    wall.link.reference = ref.id;
    drawing.features << wall;
    u.check(designValue(drawing, "stepReferences") == QString("1") &&
            designValue(drawing, "convertedWalls") == QString("1"), "a STEP part and its linked wall count separately");
    drawing.references.clear();
    u.check(designValue(drawing, "convertedWalls") == QString("0"), "a missing reference cannot count as a conversion");
    drawing.features.clear();
    auto ring = Fluid::loadTemplate(":/tutorials/fixtures/ring.evfd", nullptr);
    u.check(ring && designValue(*ring, "liquid.Ring") == QString() &&
            designValue(*ring, "wallAngle.Tank.Water") == QString("45"), "the practice ring starts empty at 45 degrees");
    if (ring) {
        ring->features.first().role = Fluid::Role::Liquid;
        ring->angles.first().degrees = "2*30";
        u.check(designValue(*ring, "liquid.Ring") == QString("Water") &&
                designValue(*ring, "wallAngle.Tank.Water") == QString("60"), "read the assigned fluid and evaluated wall field");
    }
    drawing.gravity.enabled = true;
    drawing.gravity.magnitude = "5";
    u.check(designValue(drawing, "uniformGravity") == QString("5"), "the enabled uniform load is readable");
    drawing.gravity.enabled = false;
    drawing.acceleration.model = "gradient";
    u.check(!designValue(drawing, "uniformGravity") && designValue(drawing, "accelerationModel") == QString("gradient"),
            "gradient alone has no uniform load");
    Fluid::Sketch outline;
    outline.points = {{0, 0, 0}, {1, 2, 0}, {2, 1, 1}};
    const auto side = [](int i) {
        Fluid::SketchEntity edge{};
        edge.id = edge.a = i;
        edge.b = (i + 1) % 3;
        edge.kind = Fluid::EntityKind::Line;
        return edge;
    };
    outline.entities = {side(0), side(1)};
    drawing.sketches.append(outline);
    u.check(designValue(drawing, "closedProfiles") == QString("0") && designValue(drawing, "openChains") == QString("1"),
            "two sides leave a triangle open");
    drawing.sketches.first().entities.append(side(2));
    u.check(designValue(drawing, "closedProfiles") == QString("1") && designValue(drawing, "openChains") == QString("0"),
            "the closing edge makes one profile");
    drawing.sketches.first().entities.last().construction = true;
    u.check(designValue(drawing, "closedProfiles") == QString("0"), "a construction line cannot close the profile");

    QString why;
    auto design = Fluid::loadTemplate(":/tutorials/fixtures/elliptic-tube.fe", &why);
    u.check(design.has_value(), "the bundled tube fixture (template 17) reads as a design: " + why);
    if (!design) return;
    u.check(designValue(*design, "parameters.AR") == QString("2") && designValue(*design, "parameters.th") == QString("30"),
            "parameters.AR and parameters.th are the template's expressions, 2 and 30");
    u.check(!designValue(*design, "parameters.nope"), "an unknown parameter has no value");
    u.check(designValue(*design, "activeShape") == QString("End drop"), "End drop is the only unsuppressed starting shape");
    const auto paths = designPaths(*design);
    QStringList unread;
    for (const auto &path : paths) if (!designValue(*design, path)) unread << path;
    u.check(paths.contains("parameterValues.AR") && paths.contains("activeShape") && paths.contains("checks.errors") && paths.contains("features.Plug.suppressed")
                && unread.isEmpty() && designPaths({}).isEmpty(), "every listed path has a value: " + paths.join(", ") + "; not read: " + unread.join(", "));
    u.check(designValue(*design, "features.End drop.suppressed") == QString("false")
                && designValue(*design, "features.Plug.suppressed") == QString("true"),
            "features.NAME.suppressed reads the flag");
    u.check(!designValue(*design, "features.Nothing.suppressed") && !designValue(*design, "colour"), "unknown paths have no value");
    auto both = *design;
    for (auto &f : both.features)
        if (f.name == "Plug") f.suppressed = false;
    u.check(designValue(both, "activeShape") == QString(), "two active shapes give an empty active shape");
    auto edited = *design;
    for (auto &p : edited.parameters)
        if (p.name == "AR") p.expression = " 1.5 ";
    u.check(designValue(edited, "parameters.AR") == QString("1.5"), "an expression is read as typed, trimmed");
    // The criteria read design: paths through the same function.
    const ValueSource source = publishedSource(QJsonObject(), [&](const QString &path) { return designValue(edited, path); });
    Criterion ar;
    ar.label = "AR";
    ar.value = "design:parameters.AR";
    ar.equals = 1.5;
    ar.tolerance = 1e-12;
    u.check(evaluate(ar, source, {}).state == CriterionResult::Pass, "a design: criterion passes on the edited document");
    for (auto &p : edited.parameters)
        if (p.name == "AR") p.expression = "3/2";
    ar.value = "design:parameterValues.AR";
    u.check(designValue(edited, "parameters.AR") == QString("3/2"), "text comparisons can still read the typed expression");
    u.check(evaluate(ar, source, {}).state == CriterionResult::Pass, "a numeric Design criterion accepts an equivalent expression");
}

// ---- Try help in the session (Task 14) ----------------------------------------
UNIT_SUITE(tutorialTryHelp)
{
    MemoryFiles f;
    f.map["/l/seed.fe"] = "// seed\n";
    f.map["/l/lesson.json"] = R"({"format_version": 2, "id": "th", "title": "TH", "checkpoints": {"seed": "seed.fe"},
      "modules": ["t", "r"],
      "library": {
        "t": {"kind": "try", "workspace": "Evolve", "title": "Solve", "text": "Solve.", "solution": "fluid_solve",
              "try": {"goal": "g", "checkpoint": "seed", "criteria": [{"label": "E", "value": "total_energy", "below": 1}]}},
        "r": {"kind": "read", "title": "End", "text": "Done."}
      }})";
    QList<Diagnostic> d;
    const auto l = load("/l/lesson.json", &d, f.reader());
    u.check(l.valid(), "a try lesson with a checkpoint loads");
    if (!l.valid()) return;
    Session s(l);
    s.start();
    s.noteRetry();
    s.noteShown();
    u.check(s.help(0).shown && s.help(0).retries == 1 && s.assistance(0) == Assistance::Help, "Show me counts as help; Retry as a retry");
    const auto record = s.progress();
    Session back(l);
    back.restore(record);
    u.check(back.help(0).shown && back.help(0).retries == 1, "the progress record keeps Show me and the retry");
    u.check(s.event("try.passed", s.token()) && s.continueStep() && s.state() == Session::State::Finished, "try.passed completes the step");
    u.check(recapLines(s).value(0).contains("Solve — with help, after one retry"), "the recap marks the retried try: " + recapLines(s).value(0));
}

UNIT_SUITE(tutorialProblem5Resume)
{
    QList<Diagnostic> diagnostics;
    const auto lesson = load(":/tutorials/p5-elliptic/lesson.json", &diagnostics);
    const int exercise = lesson.indexOf("editor.blanks");
    u.check(lesson.valid() && exercise >= 0, "the bundled Problem 5 exercise loads");
    if (!lesson.valid() || exercise < 0) return;
    QJsonObject record{{"lesson", lesson.id}, {"step", "editor.blanks"}, {"content_version", lesson.contentVersion}};
    u.check(Session::resumeIndex(lesson, record) == exercise, "progress on the current content resumes at its step");
    record.insert("content_version", "34390655760d71b813f69cdafcdab5d00e47d8c288c1752e35115e06e8691549");
    u.check(Session::resumeIndex(lesson, record) == -1, "progress on an earlier revision starts the lesson again");
}

// FIX-482: every button of the footer is as wide as its label, in every step
// kind, and the primary action stays at the right edge of the last row.
UNIT_SUITE(tutorialCardFooter)
{
    struct Foot { const char *step; QStringList help; const char *primary; bool back; const char *restore; bool skip; };
    const QList<Foot> feet = {
        {"introduction", {}, "Start anyway", false, "", false},
        {"read", {"Another hint", "Manual", "Show solution"}, "Next", true, "", false},
        {"tour", {"Another hint", "Manual", "Show solution"}, "Next stop", true, "", false},
        {"quiz", {"Another hint", "Manual", "Reveal answer"}, "Check", true, "", false},
        {"blank", {"Another hint", "Manual", "Show solution"}, "Check answer", true, "", false},
        {"predict", {"Hint", "Reveal answer"}, "Record prediction", true, "", false},
        {"predict, after a hint", {"Another hint", "Manual", "Reveal answer"}, "Record prediction", true, "", false},
        {"predict, another choice", {"Predict again (fresh copy)", "Manual", "Reveal answer"}, "Run to compare", true, "", false},
        {"hotspot", {"Another hint", "Manual", "Reveal answer"}, "Click your answer", true, "", false},
        {"try", {"Another hint", "Show me", "Check again"}, "Retry from checkpoint", true, "", false},
        {"action", {"Another hint", "Manual", "Show solution"}, "Open a fresh practice copy", true, "", false},
        {"known step", {}, "Do it anyway", true, "", true},
        {"recap", {}, "Finish", true, "Undo the tutorial's changes", false},
        {"recap, own model", {}, "Back to Learn", true, "Put my model back", false}};
    for (const int width : {300, 360, 420}) {
        QWidget window;
        window.resize(900, 900);
        Card card(&window);
        card.setCardWidth(width);
        card.setTitle("A title");
        card.setText("What to do.");
        window.setAttribute(Qt::WA_DontShowOnScreen);
        window.show();
        for (const Foot &f : feet) {
            // First a step with one short help label, then this one (the reported order).
            card.setHelp({"Hint"});
            card.setPrimary("Next", true);
            card.setBack(true, true);
            card.show();
            card.fitHeight(876);
            card.adjustSize();
            card.setHelp(f.help);
            card.setPrimary(f.primary, true);
            card.setBack(f.back, true);
            card.setRestore(f.restore);
            card.setSkip(f.skip);
            card.fitHeight(876);
            card.adjustSize();
            QStringList bad;
            QList<QRect> at;
            QRect last;
            const QRect inside = card.rect().adjusted(1, 1, -1, -1);
            for (auto *b : card.findChildren<QPushButton *>()) {
                if (!b->isVisible()) continue;
                const QRect r(b->mapTo(&card, QPoint()), b->size());
                if (b->width() < b->sizeHint().width() || b->height() < b->sizeHint().height())
                    bad << QString("\"%1\" has %2x%3, needs %4x%5").arg(b->text()).arg(b->width()).arg(b->height()).arg(b->sizeHint().width()).arg(b->sizeHint().height());
                if (!inside.contains(r)) bad << "\"" + b->text() + "\" leaves the card";
                for (const QRect &o : at) if (o.intersects(r)) bad << "\"" + b->text() + "\" covers another";
                at << r;
                if (b == card.primaryButton()) last = r;
            }
            for (const QRect &o : at)
                if (last.right() < o.right() || last.bottom() < o.top()) bad << "the primary action is not last";
            u.check(bad.isEmpty() && at.size() == f.help.size() + 1 + f.back + f.skip + (*f.restore != 0),
                    QString("%1, %2 wide: %3").arg(f.step).arg(width).arg(bad.isEmpty() ? "every label is whole" : bad.join("; ")));
        }
    }
}
