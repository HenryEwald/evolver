// Guided tutorials, milestone 5: independent practice and author tools.
// Schema and catalog agreement, the prediction record and its judgement,
// challenge progress, repair recheck outcomes, recap classification, the
// manual help stage and the loader's validation of the new fields.
#include "unit.h"
#include "tutorial/lesson.h"
#include "tutorial/practice.h"
#include "tutorial/schema.h"
#include "tutorial/session.h"

#include <QDir>
#include <QFile>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSet>
#include <algorithm>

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

QStringList sorted(QStringList l)
{
    std::sort(l.begin(), l.end());
    return l;
}
QStringList keys(const QJsonObject &defs, const QString &def)
{
    return sorted(defs.value(def).toObject().value("properties").toObject().keys());
}
QStringList enumOf(const QJsonValue &v)
{
    QStringList l;
    for (const auto x : v.toObject().value("enum").toArray()) l << x.toString();
    return l;
}

QByteArray lesson(const QString &library, const QString &modules = "[\"s\"]", const QString &practice = QString())
{
    return QString(R"({"format_version": 1, "id": "t", "title": "T", %1"modules": %2, "library": {%3}})")
        .arg(practice.isEmpty() ? QString() : "\"practice\": " + practice + ", ", modules, library)
        .toUtf8();
}

const char predictStep[] = R"("s": {"workspace": "Evolve", "title": "P", "text": "t", "complete": "prediction.explained",
    "solution": "Down.", "predict": {"question": "Energy?", "tolerance": 1e-9, "explain": {"decrease": "Down."}, "discussion": "Think."}})";

} // namespace

UNIT_SUITE(tutorialSchema)
{
    const auto s = schema();
    const auto defs = s.value("$defs").toObject();
    u.check(keys(defs, "step") == sorted(stepFields()), "the schema's step properties are exactly the loader's step fields");
    u.check(keys(defs, "lessonFile") == sorted(lessonFields()), "lesson file properties match the loader");
    u.check(keys(defs, "moduleFile") == sorted(moduleFileFields()), "module file properties match the loader");
    u.check(keys(defs, "group") == sorted(groupFields()), "module group properties match the loader");
    u.check(keys(defs, "annotation") == sorted(annotationFields()), "annotation properties match the loader");
    u.check(keys(defs, "exercise") == sorted(exerciseFields()), "exercise properties match parseExercise");
    u.check(keys(defs, "blank") == sorted(blankFields()) && keys(defs, "check") == sorted(checkFields())
                && keys(defs, "feedback") == sorted(feedbackFields()) && keys(defs, "engineCheck") == sorted(engineCheckFields())
                && keys(defs, "edit") == sorted(editFields()) && keys(defs, "repair") == sorted(repairFields()),
            "blank, check, feedback, engine check, edit and repair properties match parseExercise");
    QStringList targetIds, eventIds, checkerIds;
    for (const auto &t : targets()) targetIds << t.id;
    for (const auto &e : events()) eventIds << e.id;
    for (const auto &c : checkers()) checkerIds << c.id;
    const auto targetAny = defs.value("target").toObject().value("anyOf").toArray();
    u.check(!targetAny.isEmpty() && enumOf(targetAny.at(0)) == targetIds, "the schema's target enum is the catalog, in order");
    u.check(enumOf(defs.value("event")) == eventIds, "the schema's event enum is the catalog, in order");
    u.check(enumOf(defs.value("annotation").toObject().value("properties").toObject().value("placement")) == placementNames(),
            "placements agree");
    u.check(enumOf(defs.value("step").toObject().value("properties").toObject().value("workspace")) == workspaceNames(),
            "workspaces agree");
    bool typed = true;
    for (const auto &t : enumOf(defs.value("check").toObject().value("properties").toObject().value("type"))) typed &= checkerIds.contains(t);
    u.check(typed && checkerIds.contains("repair") && checkerIds.contains("prediction") && checkerIds.contains("challenge"),
            "every blank checker type, repair, prediction and challenge are in the checker catalog");
    for (const auto &e : events())
        if (!e.needs.isEmpty())
            u.check(stepFields().contains(e.needs), "event " + e.id + " needs a step field the loader knows: " + e.needs);

    // The shipped file is the generated one. Set EVOLVER_WRITE_TUTORIAL_SCHEMA to a
    // path to regenerate it (gui/tutorials/tutorial.schema.json).
    const QString write = qEnvironmentVariable("EVOLVER_WRITE_TUTORIAL_SCHEMA");
    if (!write.isEmpty()) {
        QFile out(write);
        u.check(out.open(QIODevice::WriteOnly) && out.write(schemaBytes()) == schemaBytes().size(), "wrote the schema to " + write);
    }
    QFile shipped(":/tutorials/tutorial.schema.json");
    // A Windows checkout may have CRLF line ends (core.autocrlf); compare the text.
    QByteArray bytes = shipped.open(QIODevice::ReadOnly) ? shipped.readAll() : QByteArray();
    bytes.replace("\r\n", "\n");
    u.check(!bytes.isEmpty() && bytes == schemaBytes(),
            "gui/tutorials/tutorial.schema.json is the schema generated from the catalog (regenerate with EVOLVER_WRITE_TUTORIAL_SCHEMA)");
    // The author guide's catalog listing is the same catalog
    // (EVOLVER_WRITE_TUTORIAL_CATALOG writes the listing to paste between the markers).
    if (!qEnvironmentVariable("EVOLVER_WRITE_TUTORIAL_CATALOG").isEmpty()) {
        QFile out(qEnvironmentVariable("EVOLVER_WRITE_TUTORIAL_CATALOG"));
        if (out.open(QIODevice::WriteOnly)) out.write(catalogText().toUtf8());
    }
    QFile guide(":/tutorials/README.md");
    QString text = guide.open(QIODevice::ReadOnly) ? QString::fromUtf8(guide.readAll()) : QString();
    text.replace("\r\n", "\n");
    const int a = text.indexOf("<!-- catalog:begin -->"), b = text.indexOf("<!-- catalog:end -->");
    QString listed = a >= 0 && b > a ? text.mid(a, b - a) : QString();
    listed = listed.section("```text\n", 1).section("```", 0, 0);
    u.check(!listed.isEmpty() && listed == catalogText(), "the author guide's catalog listing is generated from the same catalog");
}

UNIT_SUITE(tutorialBundledPractice)
{
    for (const QString name : {"evolve-predict", "editor-repair", "evolve-transfer", "evolve-first-run", "design-tour",
                               "editor-first-datafile", "tube-first-step"}) {
        QList<Diagnostic> d;
        const auto l = load(":/tutorials/" + name + ".json", &d);
        QStringList lines;
        for (const auto &x : d) lines << x.text();
        u.check(l.valid() && d.isEmpty(), "bundled lesson " + name + " validates" + (lines.isEmpty() ? QString() : ": " + lines.join("; ")));
    }
    const auto p = load(":/tutorials/evolve-predict.json", nullptr);
    u.check(p.valid() && p.steps.size() >= 3 && p.steps[1].predict.present() && p.steps[1].requiresModel
                && p.steps[1].manual == "single.htm#g" && p.steps[1].answerStep(),
            "the prediction lesson's run step has a prediction, needs a model and has a manual stage");
    const auto r = load(":/tutorials/editor-repair.json", nullptr);
    int repair = -1;
    for (int i = 0; i < r.steps.size(); ++i) if (r.steps[i].exercise.repair.present()) repair = i;
    u.check(repair >= 0 && r.steps[repair].exercise.blanks.isEmpty() && r.steps[repair].exercise.needsEngine(),
            "the repair lesson's exercise has no blanks and is judged by the engine");
    const auto t = load(":/tutorials/evolve-transfer.json", nullptr);
    u.check(t.valid() && t.steps.last().challenge.operations.size() == 3 && t.steps.last().target.isEmpty()
                && t.steps.last().annotations.isEmpty(),
            "the transfer lesson ends with a three-operation challenge with no target or tags");
}

UNIT_SUITE(tutorialPrediction)
{
    PredictDef p;
    p.label = "Total energy";
    p.tolerance = 1e-9;
    p.run = "engine.runSucceeded";
    p.explain = {{"decrease", "It relaxes."}, {"unchanged", "Nothing moved."}};
    p.discussion = "Think about the gradient.";
    auto r = judgePrediction(p, "decrease", "6", "5.11249312772740");
    u.check(r.outcome == PredictionResult::Outcome::Correct && r.observed == "decrease", "a fall predicted as decrease is correct");
    u.check(r.message.contains("was 6") && r.message.contains("5.11249312772740") && r.message.contains("It relaxes."),
            "the message quotes the engine's own strings and the explanation: " + r.message);
    u.near(r.delta, 5.1124931277274 - 6, 1e-12, "delta is after minus before");
    r = judgePrediction(p, "increase", "6", "5.1");
    u.check(r.outcome == PredictionResult::Outcome::Wrong && r.message.contains("Think about the gradient.")
                && !r.message.contains("It relaxes."),
            "a wrong prediction gives the discussion, not the answer's explanation");
    r = judgePrediction(p, "unchanged", "5.1124931277274", "5.1124931277274");
    u.check(r.outcome == PredictionResult::Outcome::Correct && r.observed == "unchanged" && r.message.contains("Nothing moved."),
            "equal values are unchanged");
    r = judgePrediction(p, "unchanged", "1", "1.0000000005");
    u.check(r.observed == "unchanged", "a change within the tolerance is unchanged");
    r = judgePrediction(p, "unchanged", "1", "1.000001");
    u.check(r.observed == "increase" && r.outcome == PredictionResult::Outcome::Wrong, "a change beyond the tolerance is not");
    PredictDef four = p;
    four.tolerance = 0;
    four.digits = 4;
    u.check(judgePrediction(four, "unchanged", "3.8841", "3.8837").observed == "unchanged" && judgePrediction(four, "decrease", "3.8841", "3.8835").observed == "decrease"
                && judgePrediction(four, "decrease", "-0.00038841", "-0.00038847").observed == "decrease" && judgePrediction(four, "unchanged", "38841", "38837").observed == "unchanged",
            "digits count a change beside the size of the value");
    u.check(judgePrediction(p, "decrease", QString(), "5").outcome == PredictionResult::Outcome::CouldNotRead,
            "an unpublished before value cannot be compared");
    u.check(judgePrediction(p, "decrease", "6", "nan").outcome == PredictionResult::Outcome::CouldNotRead,
            "a non-finite engine value cannot be compared");

    QStringList errs;
    auto error = [&](const QString &f, const QString &m) { errs << f + ": " + m; };
    auto parsed = parsePredict(QJsonDocument::fromJson(R"({"question": "Q", "explain": {"decrease": "d"}, "discussion": "x"})").object(), error);
    u.check(errs.isEmpty() && parsed.choices == directions() && parsed.run == "engine.runSucceeded" && parsed.value == "total_energy",
            "defaults: every direction, a Run, total energy");
    errs.clear();
    parsePredict(QJsonDocument::fromJson(R"({"question": "Q", "choices": ["down"], "run": "engine.refineSucceeded",
        "explain": {"sideways": "?"}, "tolerance": -1, "extra": 1})").object(), error);
    const QString all = errs.join("\n");
    u.check(all.contains("predict.choices") && all.contains("predict.run") && all.contains("predict.explain.sideways")
                && all.contains("predict.tolerance") && all.contains("predict.discussion") && all.contains("predict.extra"),
            "bad choices, run, direction, tolerance, a missing discussion and an unknown field are each named:\n" + all);
}

UNIT_SUITE(tutorialChallenge)
{
    QStringList errs;
    auto error = [&](const QString &f, const QString &m) { errs << f + ": " + m; };
    const auto c = parseChallenge(QJsonDocument::fromJson(R"({"operations": ["model.loaded", "engine.refineSucceeded",
        {"event": "engine.runSucceeded", "iterations": 10, "label": "Run ten"}]})").object(), error);
    u.check(errs.isEmpty() && c.operations.size() == 3 && c.operations[1].label == "Refine the mesh"
                && c.operations[2].iterations == 10, "operations parse with default labels");
    ChallengeProgress p;
    auto obs = [](const QString &e, int n = 0) { return Observed{e, n}; };
    u.check(!advanceChallenge(c, p, obs("engine.refineSucceeded")).isEmpty() && p.done == 0,
            "a refine before the fresh load is out of order and leaves the challenge at the start");
    advanceChallenge(c, p, obs("model.loaded"));
    u.check(p.done == 1, "a load completes the first operation");
    advanceChallenge(c, p, obs("engine.commandSucceeded"));
    u.check(p.done == 1, "an unrelated command (print, a view change) is ignored");
    advanceChallenge(c, p, obs("engine.refineSucceeded"));
    u.check(p.done == 2, "one refine completes the second");
    const QString twice = advanceChallenge(c, p, obs("engine.refineSucceeded"));
    u.check(p.done == 0 && twice.contains("out of order"), "a second refine breaks the sequence with the reason: " + twice);
    advanceChallenge(c, p, obs("model.loaded"));
    advanceChallenge(c, p, obs("engine.refineSucceeded"));
    const QString part = advanceChallenge(c, p, obs("engine.runSucceeded", 5));
    u.check(p.done == 2 && p.iterations == 5 && part.contains("5 of 10"), "iterations accumulate: " + part);
    advanceChallenge(c, p, obs("engine.stepSucceeded", 1));
    advanceChallenge(c, p, obs("engine.runSucceeded", 4));
    u.check(challengeDone(c, p), "Run 5 + Step + Run 4 reaches ten iterations and completes the challenge");
    ChallengeProgress q{2, 3};
    advanceChallenge(c, q, obs("model.loaded"));
    u.check(q.done == 1 && q.iterations == 0, "a load restarts a challenge in progress");

    u.check(classifyCommand("Refine", "'r'").event == "engine.refineSucceeded" && classifyCommand("console", "r").event == "engine.refineSucceeded"
                && classifyCommand("console", "refine").event == "engine.refineSucceeded",
            "Refine, r and refine are refines");
    const auto run = classifyCommand("Run", "go 10");
    u.check(run.event == "engine.runSucceeded" && run.iterations == 10, "Run go 10 is a run of ten");
    u.check(classifyCommand("Step", "go 1").event == "engine.stepSucceeded" && classifyCommand("console", "g").iterations == 1,
            "Step and a bare g are one iteration");
    u.check(classifyCommand("console", "g 25").iterations == 25 && classifyCommand("console", "g 25").event == "engine.runSucceeded",
            "g 25 typed in the console counts 25 iterations");
    u.check(classifyCommand("console", "refine edges where length > 0.3").event == "engine.commandSucceeded",
            "a partial refine is not a whole-mesh refine");
    u.check(classifyCommand("console", "load \"cube.fe\"").event == "model.loaded", "load is a model load");

    // FIX-491: every kind of step takes the console's spelling of a run.
    struct Typed { const char *origin, *command; bool step, run; };
    for (const Typed &t : {Typed{"Console", "g 5", false, true}, {"Console", " g 5 ; ", false, true}, {"Console", "go 5", false, true}, {"Console", "'g' 5", false, true},
                           {"Console", "g", true, false}, {"Console", "g 1", true, false}, {"Console", "go 1", true, false}, {"Console", "'g'", true, false},
                           {"Step", "go 1", true, false}, {"Run", "go 10", false, true}, {"Run", "go 1", true, true},
                           // None of these iterates, or not only that: no lesson may take them for a run.
                           {"Console", "g 0", false, false}, {"Console", "go 0", false, false}, {"Console", "G 5", false, false}, {"Console", "G 0", false, false},
                           {"Console", "g := 5", false, false}, {"Console", "gogo", false, false}, {"Console", "gg 5", false, false}, {"Console", "g5x", false, false},
                           {"Console", "print 5", false, false}, {"Console", "r", false, false}, {"Console", "{ g 5 }", false, false},
                           {"Console", "m 5", false, false}, {"Console", "load \"g 5\"", false, false}})
        u.check(isStepCommand(t.origin, t.command) == t.step && isRunCommand(t.origin, t.command) == t.run,
                QString("%1 from %2: step %3, run %4").arg(t.command, t.origin).arg(t.step).arg(t.run));
    u.check(outcomesOf("g 5") == QStringList({"engine.commandSucceeded\tg 5", "engine.runSucceeded\tg 5"}), "a Try step counts g 5: " + outcomesOf("g 5").join(", "));
    u.check(outcomesOf("g") == QStringList({"engine.commandSucceeded\tg", "engine.stepSucceeded\tg"}), "and g as a step: " + outcomesOf("g").join(", "));
    u.check(classifyCommand("console", "g 0").event == "engine.commandSucceeded", "g 0 iterates nothing, for a challenge too");

    errs.clear();
    parseChallenge(QJsonDocument::fromJson(R"({"operations": [{"event": "engine.refineSucceeded", "iterations": 3}, "design.x", 4]})").object(), error);
    const QString all = errs.join("\n");
    u.check(all.contains("operations[0].iterations") && all.contains("operations[1].event") && all.contains("operations[2]"),
            "iterations on a refine, an unknown event and a non-object are each named:\n" + all);
}

UNIT_SUITE(tutorialRepair)
{
    Exercise e;
    e.document = "/f/cube-repair.fe";
    e.repair.problem = "vertex 9 is not defined";
    EngineCheck k;
    k.value = "counts.edges";
    k.equals = 12;
    e.engine = {k};
    const auto local = checkLocal(e, {}, {});
    u.check(local.outcome == CheckReport::Outcome::NeedsEngine, "a repair always goes to the disposable engine");
    EngineRun run;
    run.accepted = false;
    run.firstError = "line 26: Edge 12: vertex 9 is not defined.";
    auto r = checkEngine(e, run);
    u.check(r.outcome == CheckReport::Outcome::TryAgain && r.message.contains("still rejects") && r.message.contains("vertex 9"),
            "an unrepaired copy is try again with the engine's message: " + r.message);
    run = EngineRun{};
    run.infrastructure = true;
    run.failure = "timed out";
    u.check(checkEngine(e, run).outcome == CheckReport::Outcome::CouldNotCheck, "a timeout could not check");
    run = EngineRun{};
    run.accepted = true;
    run.state = QJsonDocument::fromJson(R"({"counts": {"edges": "11"}})").object();
    r = checkEngine(e, run);
    u.check(r.outcome == CheckReport::Outcome::TryAgain, "a copy that loads with the wrong shape (an edge deleted) is try again");
    run.state = QJsonDocument::fromJson(R"({"counts": {"edges": "12"}})").object();
    u.check(checkEngine(e, run).outcome == CheckReport::Outcome::Correct, "a repaired copy that loads with 12 edges is correct");
    e.engine.clear();
    run.state = QJsonObject();
    u.check(checkEngine(e, run).outcome == CheckReport::Outcome::Correct, "with no engine checks, loading without error is enough");

    Files f;
    f.map["/l/fixtures/broken.fe"] = "vertices\n1 0 0 0\nedges\n1 1 2\n";
    f.map["/l/l.json"] = lesson(R"("s": {"title": "R", "text": "t", "complete": "exercise.passed",
        "exercise": {"document": "fixtures/broken.fe", "repair": {"problem": "vertex 2"}}})");
    QList<Diagnostic> d;
    auto l = load("/l/l.json", &d, f.reader());
    u.check(l.valid() && l.steps[0].workspace == "Editor" && l.steps[0].exercise.repair.present(), "a repair step validates without blanks");
    f.map["/l/l.json"] = lesson(R"("s": {"title": "R", "text": "t", "complete": "exercise.passed",
        "exercise": {"document": "fixtures/broken.fe", "repair": {"problem": "(", "x": 1},
                     "blanks": [{"id": "a", "label": "A", "check": {"type": "integer", "accept": [1]}}]}})");
    load("/l/l.json", &d, f.reader());
    u.check(mentions(d, "exercise.repair.problem", "invalid regular expression") && mentions(d, "exercise.repair.x", "unknown field")
                && mentions(d, "exercise.blanks", "no blanks"),
            "an invalid pattern, an unknown field and blanks in a repair are each named");
}

UNIT_SUITE(tutorialRecap)
{
    StepHelp h;
    u.check(classify(h, false) == Assistance::Independent, "no help is independent");
    h.retries = 2;
    u.check(classify(h, true) == Assistance::Independent, "retries alone are still independent");
    h.hints = 1;
    u.check(classify(h, false) == Assistance::Hint, "a hint");
    h.manual = true;
    u.check(classify(h, false) == Assistance::Manual, "the manual outranks a hint");
    h.solution = true;
    u.check(classify(h, false) == Assistance::Solution && classify(h, true) == Assistance::Revealed,
            "the solution; on an answer step it is a revealed answer");
    u.check(classify(StepHelp{0, false, false, 0, true}, false) == Assistance::Help, "a legacy record is 'with help'");

    Files f;
    f.map["/r/l.json"] = lesson(QString(R"("a": {"title": "A", "text": "t", "complete": "continue", "hints": ["h"], "manual": "commands.htm#refine"},
        "b": {"title": "B", "text": "t", "complete": "continue", "solution": "s"}, %1,
        "c": {"title": "C", "text": "t", "complete": "continue"})").arg(predictStep), R"(["a", "b", "s", "c"])");
    QList<Diagnostic> d;
    const auto l = load("/r/l.json", &d, f.reader());
    QStringList lines;
    for (const auto &x : d) lines << x.text();
    u.check(l.valid(), "a lesson with a manual stage and a prediction loads" + (lines.isEmpty() ? QString() : ": " + lines.join("; ")));
    Session s(l);
    s.start();
    u.check(s.nextHint() && s.openManual() && s.manualShown() && s.help(0).manual && s.help(0).hints == 1, "hint then manual on step A");
    s.continueStep();
    u.check(s.revealSolution(), "solution on step B");
    s.continueStep();
    s.noteRetry();
    u.check(s.revealSolution() && s.assistance(2) == Assistance::Revealed, "a prediction's revealed answer is classed revealed");
    u.check(s.event("prediction.explained", s.token()), "the prediction step completes on its event");
    s.continueStep();
    u.check(s.state() == Session::State::Finished, "the lesson finishes");
    const auto recap = recapLines(s);
    u.check(recap.size() == 5 && recap[0].contains("A — with the manual") && recap[1].contains("B — with the solution")
                && recap[2].contains("with the answer revealed, after one retry") && recap[3].contains("C — independently"),
            "the recap names each step's help: " + recap.join(" | "));
    u.check(recap.last().startsWith("1 of 4 steps done independently") && recap.last().contains("1 with the manual"),
            "the summary counts independent and assisted steps: " + recap.last());

    // The progress record keeps the detail and stays readable as before.
    Session mid(l);
    mid.start();
    mid.nextHint();
    mid.openManual();
    mid.continueStep();
    const auto record = mid.progress();
    u.check(record.value("assisted").toArray().contains(QJsonValue("a")) && record.value("help").toObject().value("a").toObject().value("manual").toBool(),
            "progress keeps the assisted list and adds the help detail");
    Session back(l);
    back.restore(record);
    u.check(back.current() == 1 && back.assistance(0) == Assistance::Manual, "a restore brings back the help detail");
    QJsonObject legacy = record;
    legacy.remove("help");
    Session old(l);
    old.restore(legacy);
    u.check(old.assisted(0) && old.assistance(0) == Assistance::Help, "a milestone-4 record (assisted only) restores as 'with help'");
}

UNIT_SUITE(tutorialPracticeLesson)
{
    Files f;
    QList<Diagnostic> d;
    f.map["/p/l.json"] = lesson(predictStep);
    auto l = load("/p/l.json", &d, f.reader());
    u.check(l.valid() && l.steps[0].requiresModel && l.steps[0].predict.present(), "a prediction step validates and needs a model");
    f.map["/p/l.json"] = lesson(R"("s": {"workspace": "Design", "title": "P", "text": "t", "complete": "engine.runSucceeded",
        "predict": {"question": "Q", "explain": {"decrease": "d"}, "discussion": "x"}})");
    load("/p/l.json", &d, f.reader());
    u.check(mentions(d, "complete", "prediction.explained") && mentions(d, "workspace", "Evolve"),
            "a prediction must complete on prediction.explained, in Evolve");
    f.map["/p/l.json"] = lesson(R"("s": {"title": "P", "text": "t", "complete": "prediction.explained"})");
    load("/p/l.json", &d, f.reader());
    u.check(mentions(d, "complete", "needs a \"predict\""), "prediction.explained without a prediction is refused");
    f.map["/p/l.json"] = lesson(R"("s": {"title": "C", "text": "t", "complete": "challenge.completed", "target": "evolve.run",
        "tag": "Run · x", "challenge": {"operations": ["engine.runSucceeded"]}})");
    load("/p/l.json", &d, f.reader());
    u.check(mentions(d, "target", "hides its controls") && mentions(d, "tag", "hides its controls"),
            "a challenge with a target or a tag is refused: it is done without labels");
    f.map["/p/l.json"] = lesson(R"("s": {"title": "C", "text": "t", "complete": "challenge.completed"})");
    load("/p/l.json", &d, f.reader());
    u.check(mentions(d, "complete", "needs a \"challenge\""), "challenge.completed without a challenge is refused");
    f.map["/p/l.json"] = lesson(R"("s": {"title": "M", "text": "t", "complete": "continue", "manual": "http://example.com/x"})");
    load("/p/l.json", &d, f.reader());
    u.check(mentions(d, "manual", "not a manual page"), "a manual link outside the local manual is refused");
    u.check(validManualLink("commands.htm#refine") && validManualLink("model.htm#symmetry groups")
                && validManualLink("../gui/user-guide.html#tutorials") && validManualLink("single.htm")
                && !validManualLink("../../etc/passwd") && !validManualLink("https://x.htm"),
            "manual links: doc pages with anchors and the GUI guide, nothing else");
    f.map["/p/l.json"] = lesson(R"("s": {"title": "M", "text": "t", "complete": "continue", "manual": {"page": "single.htm#r", "label": "Refine"}})");
    l = load("/p/l.json", &d, f.reader());
    u.check(l.valid() && l.steps[0].manual == "single.htm#r" && l.steps[0].manualLabel == "Refine", "a manual object with a label");
    u.check(findEvent("engine.refineSucceeded") && findTarget("evolve.refine") && findTarget("editor.problems"),
            "the catalog has the refine event and the Refine and Problems targets");
}
