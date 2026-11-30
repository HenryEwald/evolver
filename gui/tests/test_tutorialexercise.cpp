// Guided tutorials, milestone 3: Editor exercises. Template instantiation,
// blank range tracking (UTF-8 byte offsets), local checkers, the engine
// verdict and the lesson loader's exercise validation.
#include "unit.h"
#include "tutorial/exercise.h"
#include "tutorial/lesson.h"

#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>

using namespace Tutorial;

namespace {

Exercise twoBlanks()
{
    Exercise e;
    e.document = "/fixtures/t.fe";
    BlankDef dim;
    dim.id = "dim";
    dim.label = "Embedding dimension";
    dim.check.type = "integer";
    dim.check.accept = {"3"};
    dim.feedback = {{"2", "Two is the surface dimension."}};
    BlankDef vol;
    vol.id = "volume";
    vol.label = "Body volume";
    vol.check.type = "engine";
    vol.feedback = {{"0", "A volume of 0 collapses the cube."}};
    e.blanks = {dim, vol};
    EngineCheck k;
    k.value = "bodies[1].target_volume";
    k.equals = 1;
    k.tolerance = 1e-12;
    k.blank = "volume";
    k.wrong = "The engine reads {value}.";
    e.engine = {k};
    return e;
}

QString slice(const QByteArray &bytes, const BlankRange &r)
{
    return QString::fromUtf8(bytes.mid(r.begin, r.end - r.begin));
}

// Applies an edit to both the text and the ranges, as Scintilla reports it.
void insertAt(QByteArray &text, QList<BlankRange> &ranges, qint64 at, const QByteArray &what)
{
    text.insert(at, what);
    applyInsert(ranges, at, what.size());
}
void removeAt(QByteArray &text, QList<BlankRange> &ranges, qint64 at, qint64 length)
{
    text.remove(at, length);
    applyDelete(ranges, at, length);
}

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

} // namespace

UNIT_SUITE(tutorialExerciseTemplate)
{
    const auto e = twoBlanks();
    // A multi-byte character before the first blank: offsets are UTF-8 bytes.
    const QByteArray templ = QString("// cube — practice\nSPACE_DIMENSION {{blank:dim}}\nbody volume {{blank:volume}}\n").toUtf8();
    QByteArray source;
    QList<BlankRange> ranges;
    QString why;
    u.check(instantiate(templ, e, &source, &ranges, &why), "a template with both markers instantiates");
    u.check(!source.contains("{{") && source == QString("// cube — practice\nSPACE_DIMENSION \nbody volume \n").toUtf8(),
            "every marker is removed; the practice copy is plain source");
    const qint64 dimAt = source.indexOf("SPACE_DIMENSION ") + 16;
    u.check(ranges.size() == 2 && ranges[0].begin == dimAt && ranges[0].end == dimAt,
            QString("the first blank is an empty range at byte %1 (after a 3-byte dash)").arg(dimAt));
    u.check(ranges[1].begin == source.indexOf("volume ") + 7 && ranges[1].end == ranges[1].begin,
            "the second blank is an empty range after `volume `");
    u.check(QString::fromUtf8(source.left(dimAt)).size() < dimAt, "byte and character offsets differ in this test");

    u.check(!instantiate("SPACE_DIMENSION {{blank:dim}}\n", e, &source, &ranges, &why) && why.contains("volume"),
            "a missing marker is refused: " + why);
    u.check(!instantiate("{{blank:dim}} {{blank:dim}} {{blank:volume}}", e, &source, &ranges, &why) && why.contains("more than once"),
            "a repeated marker is refused: " + why);
    u.check(!instantiate("{{blank:dim}} {{blank:volume}} {{blank:other}}", e, &source, &ranges, &why) && why.contains("other"),
            "an unknown marker is refused: " + why);
    u.check(!instantiate("{{blank:dim}} {{blank:volume\n}}", e, &source, &ranges, &why) && why.contains("unclosed"),
            "an unclosed marker is refused: " + why);
}

UNIT_SUITE(tutorialExerciseRanges)
{
    const auto e = twoBlanks();
    QByteArray text;
    QList<BlankRange> r;
    QString why;
    instantiate(QString("é {{blank:dim}}\nv {{blank:volume}}\n").toUtf8(), e, &text, &r, &why);
    const auto first = r;
    // Typing into an empty slot fills it.
    insertAt(text, r, r[0].begin, "3");
    u.check(slice(text, r[0]) == "3" && slice(text, r[1]).isEmpty(), "typing into an empty blank fills it; the later blank shifts");
    u.check(r[1].begin == first[1].begin + 1, "the later blank moved by the inserted bytes");
    // Typing at either edge widens the blank; text before it shifts it.
    insertAt(text, r, r[0].end, "0");
    insertAt(text, r, r[0].begin, " ");
    u.check(slice(text, r[0]) == " 30", "typing at either edge of a blank widens it");
    insertAt(text, r, 0, "ü");
    u.check(slice(text, r[0]) == " 30" && r[0].begin == first[0].begin + 2, "a two-byte insertion before a blank shifts it by two bytes");
    // Replacing a selection: delete, then insert, as Scintilla reports it.
    removeAt(text, r, r[0].begin, r[0].end - r[0].begin);
    u.check(r[0].begin == r[0].end && !r[0].lost, "deleting the whole answer leaves an empty blank, not a lost one");
    insertAt(text, r, r[0].begin, "2");
    u.check(slice(text, r[0]) == "2", "a replaced selection becomes the new answer");
    // Undo of the insertion is a deletion inside the blank.
    removeAt(text, r, r[0].begin, 1);
    insertAt(text, r, r[0].begin, "3");
    u.check(slice(text, r[0]) == "3", "Undo and retyping keep the blank in step");
    // A deletion ending at the blank's start only shifts it.
    const qint64 before = r[0].begin;
    removeAt(text, r, before - 1, 1);
    u.check(!r[0].lost && r[0].begin == before - 1 && slice(text, r[0]) == "3", "a deletion that ends at a blank shifts it");
    // Deleting the whole line loses that blank only.
    const qint64 lineStart = text.lastIndexOf('\n', r[1].begin - 1) + 1;
    const qint64 lineEnd = text.indexOf('\n', r[1].begin) + 1;
    insertAt(text, r, r[1].begin, "1");
    removeAt(text, r, lineStart, lineEnd - lineStart);
    u.check(r[1].lost && !r[0].lost && slice(text, r[0]) == "3", "deleting the line around a blank loses it; the other survives");
    // An empty blank inside a deleted span is lost too.
    QList<BlankRange> empty = {BlankRange{5, 5, false}};
    applyDelete(empty, 4, 2);
    u.check(empty[0].lost, "a deletion across an empty blank loses it");
    empty = {BlankRange{5, 5, false}};
    applyDelete(empty, 5, 2);
    u.check(!empty[0].lost && empty[0].begin == 5, "a deletion that starts at an empty blank keeps it");
    // A lost blank stays lost through a later insertion (Undo of the delete).
    applyInsert(r, lineStart, lineEnd - lineStart);
    u.check(r[1].lost, "re-inserting the text does not silently restore a lost blank");
}

UNIT_SUITE(tutorialExerciseJudge)
{
    const auto e = twoBlanks();
    QString m;
    u.check(judge(e.blanks[0], "3", &m) == Verdict::Correct, "3 is the embedding dimension");
    u.check(judge(e.blanks[0], "  3 ", &m) == Verdict::Correct, "the integer checker ignores surrounding whitespace");
    u.check(judge(e.blanks[0], "+3", &m) == Verdict::Correct, "a signed integer is read as its value");
    u.check(judge(e.blanks[0], "", &m) == Verdict::Empty && m.contains("empty"), "an empty blank is reported as empty");
    u.check(judge(e.blanks[0], "three", &m) == Verdict::Invalid && m.contains("whole number"), "a word is not an integer");
    u.check(judge(e.blanks[0], "3.0", &m) == Verdict::Invalid, "3.0 is not an integer for an integer blank");
    u.check(judge(e.blanks[0], "2", &m) == Verdict::Wrong && m.contains("surface dimension"),
            "2 gets the authored explanation of surface and embedding dimension");
    u.check(judge(e.blanks[0], "4", &m) == Verdict::Wrong && m.contains("Try again"), "another wrong integer gets the generic reply");
    u.check(judge(e.blanks[1], "2/2", &m) == Verdict::Engine, "an engine blank defers to the engine");
    u.check(judge(e.blanks[1], " 0 ", &m) == Verdict::Wrong && m.contains("collapses"), "a known wrong engine answer is explained at once");

    BlankDef token;
    token.label = "Keyword";
    token.check.type = "token";
    token.check.accept = {"SPACE_DIMENSION"};
    token.check.caseSensitive = false;
    u.check(judge(token, "space_dimension", &m) == Verdict::Correct, "a case-insensitive token accepts any case");
    token.check.caseSensitive = true;
    u.check(judge(token, "space_dimension", &m) == Verdict::Wrong, "a case-sensitive token does not");
    token.check.accept = {"g 10"};
    token.check.whitespace = "collapse";
    u.check(judge(token, "  g    10 ", &m) == Verdict::Correct, "collapse treats runs of spaces as one");
    token.check.whitespace = "ignore";
    u.check(judge(token, "g10", &m) == Verdict::Correct, "ignore removes all whitespace");
    token.check.whitespace = "exact";
    u.check(judge(token, "g 10 ", &m) == Verdict::Wrong && judge(token, "g 10", &m) == Verdict::Correct,
            "exact keeps every space");
    token.check.accept = {"go", "g"};
    token.check.whitespace = "trim";
    u.check(judge(token, "g", &m) == Verdict::Correct && judge(token, "go", &m) == Verdict::Correct,
            "accepted alternatives all pass");
}

UNIT_SUITE(tutorialExerciseCheck)
{
    const auto e = twoBlanks();
    QList<BlankRange> r = {BlankRange{10, 10, false}, BlankRange{40, 40, false}};
    using O = CheckReport::Outcome;
    auto c = checkLocal(e, {"", ""}, r);
    u.check(c.outcome == O::Incomplete && c.focus == 0 && c.message.contains("2 blanks"), "both empty: the earliest is selected");
    c = checkLocal(e, {"3", ""}, r);
    u.check(c.outcome == O::Incomplete && c.focus == 1 && c.message.contains("Body volume"), "one empty blank is named");
    // Document order, not lesson order, decides which comes first.
    QList<BlankRange> swapped = {BlankRange{40, 40, false}, BlankRange{10, 10, false}};
    c = checkLocal(e, {"", ""}, swapped);
    u.check(c.focus == 1, "the earliest blank in the document is selected first");
    c = checkLocal(e, {"x", "1"}, r);
    u.check(c.outcome == O::Incomplete && c.focus == 0 && c.message.contains("whole number"), "an invalid slot is reported before checking");
    c = checkLocal(e, {"2", "1"}, r);
    u.check(c.outcome == O::TryAgain && c.focus == 0 && c.message.contains("surface dimension"), "a wrong answer: try again, with its explanation");
    c = checkLocal(e, {"3", "1"}, r);
    u.check(c.outcome == O::NeedsEngine, "local answers right: the engine stage follows");
    auto lost = r;
    lost[1].lost = true;
    c = checkLocal(e, {"3", ""}, lost);
    u.check(c.outcome == O::CouldNotCheck && c.message.contains("Restore"), "a lost blank cannot be checked and offers a restore");
    Exercise local = e;
    local.blanks.removeLast();
    local.engine.clear();
    c = checkLocal(local, {"3"}, {r[0]});
    u.check(c.outcome == O::Correct, "an exercise without engine checks passes locally");

    // The engine stage.
    const auto state = QJsonDocument::fromJson(R"({"model_present": true, "volumes_current": true,
        "space_dimension": "3", "counts": {"facets": "12"},
        "bodies": [{"id": "268435457", "ordinal": "1", "target_volume": "1", "volume": "1"}],
        "parameters": [{"name": "radius", "value": "0.5"}]})").object();
    u.check(stateValue(state, "space_dimension") == "3", "a top-level value is read as published");
    u.check(stateValue(state, "counts.facets") == "12", "a nested value is read");
    u.check(stateValue(state, "bodies[1].target_volume") == "1", "a body is found by its ordinal");
    u.check(stateValue(state, "parameters[radius].value") == "0.5", "a parameter is found by name");
    u.check(stateValue(state, "bodies[2].target_volume").isNull() && stateValue(state, "nothing").isNull(),
            "an absent value is null");
    EngineRun run;
    run.accepted = true;
    run.state = state;
    c = checkEngine(e, run);
    u.check(c.outcome == O::Correct, "target volume 1 within 1e-12 passes");
    auto two = state;
    auto bodies = two.value("bodies").toArray();
    auto body = bodies[0].toObject();
    body["target_volume"] = "2";
    bodies[0] = body;
    two["bodies"] = bodies;
    run.state = two;
    c = checkEngine(e, run);
    u.check(c.outcome == O::TryAgain && c.focus == 1 && c.message == "The engine reads 2.", "a different engine value: try again on that blank");
    run.state = QJsonObject{{"model_present", true}};
    c = checkEngine(e, run);
    u.check(c.outcome == O::CouldNotCheck, "an unpublished value: could not check");
    EngineRun rejected;
    rejected.firstError = "line 4: Bad SPACE_DIMENSION";
    c = checkEngine(e, rejected);
    u.check(c.outcome == O::TryAgain && c.message.contains("Bad SPACE_DIMENSION"), "an engine that rejects the source: try again, with its message");
    EngineRun broken;
    broken.infrastructure = true;
    broken.failure = "Disposable engine validation timed out after 60 seconds";
    c = checkEngine(e, broken);
    u.check(c.outcome == O::CouldNotCheck && c.message.contains("timed out"), "a timeout: could not check");
    Exercise volume = e;
    volume.engine[0].value = "bodies[1].volume";
    run.state = state;
    run.state["volumes_current"] = false;
    c = checkEngine(volume, run);
    u.check(c.outcome == O::CouldNotCheck, "a stale body volume is not compared");
}

UNIT_SUITE(tutorialExerciseLesson)
{
    QList<Diagnostic> d;
    const auto lesson = load(":/tutorials/editor-first-datafile.json", &d);
    u.check(lesson.valid() && d.isEmpty(), "the bundled Editor lesson validates");
    const Step *s = lesson.steps.isEmpty() ? nullptr : &lesson.steps[0];
    u.check(s && s->exercise.present() && s->exercise.blanks.size() == 2 && s->workspace == "Editor"
                && s->complete == "exercise.passed",
            "its first step is an Editor exercise with two blanks");
    u.check(s && s->solution == "Embedding dimension: 3; Body volume: 1", "Show solution lists each blank's worked answer");
    u.check(s && s->exercise.engine.size() == 1 && s->exercise.engine[0].value == "bodies[1].target_volume",
            "the volume is checked from the engine's published target volume");
    u.check(lesson.files.contains(":/tutorials/fixtures/cube-exercise.fe"),
            "the template is part of the lesson's content version");

    Files f;
    const QByteArray templ = "SPACE_DIMENSION {{blank:dim}}\n";
    f.map["/l/t.fe"] = templ;
    auto lessonWith = [](const QByteArray &step) {
        return QByteArray(R"({"format_version": 1, "id": "x", "title": "X", "modules": ["a"], "library": {"a": )")
               + step + "}}";
    };
    const QByteArray good = R"({"title": "T", "text": "t", "complete": "exercise.passed", "target": "blank:dim",
        "exercise": {"document": "t.fe", "blanks": [{"id": "dim", "label": "Dim", "check": {"type": "integer", "accept": [3]}}]}})";
    f.map["/l/x.json"] = lessonWith(good);
    auto l = load("/l/x.json", &d, f.reader());
    u.check(l.valid() && l.steps[0].workspace == "Editor", "a minimal exercise validates and is placed in the Editor");

    QByteArray bad = good;
    bad.replace("exercise.passed", "continue");
    f.map["/l/x.json"] = lessonWith(bad);
    load("/l/x.json", &d, f.reader());
    u.check(mentions(d, "complete", "exercise.passed"), "an exercise must complete on exercise.passed");
    bad = good;
    bad.replace("blank:dim", "blank:other");
    f.map["/l/x.json"] = lessonWith(bad);
    load("/l/x.json", &d, f.reader());
    u.check(mentions(d, "target", "no blank \"other\""), "a blank target must name one of the step's blanks");
    bad = good;
    bad.replace("\"integer\"", "\"regex\"");
    f.map["/l/x.json"] = lessonWith(bad);
    load("/l/x.json", &d, f.reader());
    u.check(mentions(d, "exercise.blanks[0].check.type", "unknown checker"), "an unknown checker is named with its field");
    bad = good;
    bad.replace("\"integer\", \"accept\": [3]", "\"engine\"");
    f.map["/l/x.json"] = lessonWith(bad);
    load("/l/x.json", &d, f.reader());
    u.check(mentions(d, "exercise.blanks", "no exercise.engine entry"), "an engine blank needs an engine check");
    bad = good;
    bad.replace("[3]", "[2.5]");
    f.map["/l/x.json"] = lessonWith(bad);
    load("/l/x.json", &d, f.reader());
    u.check(mentions(d, "exercise.blanks[0].check.accept[0]", "integer"), "a non-integer accepted answer is refused");
    f.map["/l/t.fe"] = "SPACE_DIMENSION 3\n";
    f.map["/l/x.json"] = lessonWith(good);
    load("/l/x.json", &d, f.reader());
    u.check(mentions(d, "exercise.document", "no {{blank:dim}} marker"), "a template without the blank's marker is refused");
    f.map.remove("/l/t.fe");
    load("/l/x.json", &d, f.reader());
    u.check(mentions(d, "exercise.document", "cannot read"), "a missing template is named");
    f.map["/l/t.fe"] = templ;
    bad = good;
    bad.replace("\"exercise\": {", "\"exercise\": {\"answer\": 3, ");
    f.map["/l/x.json"] = lessonWith(bad);
    load("/l/x.json", &d, f.reader());
    u.check(mentions(d, "exercise.answer", "unknown field"), "an unknown exercise field is an error");
    const QByteArray noExercise = R"({"title": "T", "text": "t", "complete": "exercise.passed"})";
    f.map["/l/x.json"] = lessonWith(noExercise);
    load("/l/x.json", &d, f.reader());
    u.check(mentions(d, "complete", "needs an exercise"), "exercise.passed without an exercise is refused");
}

// Milestone 4: template edits, exercises built from a detached source, design
// feature targets and the cross-workspace event order.
UNIT_SUITE(tutorialExerciseEdits)
{
    QByteArray out;
    QString why;
    const QByteArray source = "soapfilm\nlinear\nparameter th = 30\n";
    u.check(applyEdits(source, {{"^linear$", "linear\nspace_dimension {{blank:dim}}"}}, &out, &why)
                && out == "soapfilm\nlinear\nspace_dimension {{blank:dim}}\nparameter th = 30\n",
            "an edit that matches once inserts its marker");
    u.check(!applyEdits(source, {{"^quadratic$", "x"}}, &out, &why) && why.contains("0 times"),
            "an edit that does not match is refused: " + why);
    u.check(!applyEdits("linear\nlinear\n", {{"^linear$", "x"}}, &out, &why) && why.contains("2 times"),
            "an edit that matches twice is refused: " + why);
    u.check(!applyEdits(source, {{"(", "x"}}, &out, &why), "an invalid pattern is refused");
    u.check(applyEdits(source, {}, &out, &why) && out == source, "no edits leave the source as it was");
    auto e = twoBlanks();
    e.blanks.removeLast();
    e.engine.clear();
    QByteArray edited, plain;
    QList<BlankRange> ranges;
    u.check(applyEdits(source, {{"^linear$", "linear\nspace_dimension {{blank:dim}}"}}, &edited, &why)
                && instantiate(edited, e, &plain, &ranges, &why) && plain == "soapfilm\nlinear\nspace_dimension \nparameter th = 30\n"
                && ranges.size() == 1 && ranges[0].begin == plain.indexOf("space_dimension ") + 16,
            "an edited source instantiates with its blank in place");
}

UNIT_SUITE(tutorialTubeLesson)
{
    QList<Diagnostic> d;
    const auto lesson = load(":/tutorials/tube-first-step.json", &d);
    QStringList lines;
    for (const auto &x : d) lines << x.text();
    u.check(lesson.valid() && d.isEmpty(), "the bundled tube lesson validates " + lines.join("; "));
    u.check(lesson.steps.size() == 5 && lesson.practiceDesign.endsWith("fixtures/elliptic-tube.fe") && lesson.practiceModel.isEmpty(),
            "five steps with a practice design and no practice model");
    if (lesson.steps.size() == 5) {
        u.check(lesson.steps[0].annotations.size() == 2 && lesson.steps[0].annotations[0].target == "feature:End drop"
                    && featureTarget(lesson.steps[0].annotations[1].target) == "Tube",
                "the first step pins two design features");
        u.check(lesson.steps[1].complete == "design.detachedDocumentOpened" && lesson.steps[1].target == "design.detach",
                "the second step completes on a matched Detach");
        u.check(lesson.steps[2].exercise.fromDetached && lesson.steps[2].exercise.edits.size() == 1 && lesson.steps[2].workspace == "Editor",
                "the third step's exercise is built from the detached source in the Editor");
        u.check(lesson.steps[3].complete == "evolve.appliedPracticeShown" && lesson.steps[4].complete == "engine.stepSucceeded"
                    && lesson.steps[4].requiresModel,
                "Apply of the checked copy, then one Step on the live model");
    }
    u.check(findTarget("design.detach") && findTarget("design.detach")->objectName == "designStudy_detach",
            "the catalog names the production Detach button");

    Files f;
    f.map["/l/d.fe"] = "// evolver-fluid-design\n";
    auto lessonText = [](const QByteArray &practice, const QByteArray &steps) {
        return QByteArray(R"({"format_version": 1, "id": "t", "title": "T", )") + practice + R"("modules": [)" + steps + R"(], "library": {
          "look": {"workspace": "Design", "title": "Look", "text": "t", "target": "design.viewport", "complete": "continue",
                   "annotations": [{"target": "feature:Tube", "label": "Wall"}]},
          "lookEvolve": {"workspace": "Evolve", "title": "Look", "text": "t", "target": "evolve.viewport", "complete": "continue",
                   "annotations": [{"target": "feature:Tube", "label": "Wall"}]},
          "detach": {"workspace": "Design", "title": "D", "text": "t", "target": "design.detach", "complete": "design.detachedDocumentOpened"},
          "fill": {"title": "F", "text": "t", "complete": "exercise.passed",
                   "exercise": {"document": "detached", "edits": [{"find": "^linear$", "replace": "linear\nspace_dimension {{blank:dim}}"}],
                                "blanks": [{"id": "dim", "label": "D", "check": {"type": "integer", "accept": [3]}}]}},
          "apply": {"workspace": "Editor", "title": "A", "text": "t", "target": "editor.applyOpenEvolve", "complete": "evolve.appliedPracticeShown"}
        }})";
    };
    f.map["/l/x.json"] = lessonText(R"("practice": {"design": "d.fe"}, )", R"("look", "detach", "fill", "apply")");
    auto ok = load("/l/x.json", &d, f.reader());
    lines.clear();
    for (const auto &x : d) lines << x.text();
    u.check(ok.valid() && d.isEmpty(), "design, detach, detached exercise and matched Apply validate in order " + lines.join("; "));
    f.map["/l/x.json"] = lessonText(R"("practice": {"design": "d.fe"}, )", R"("fill", "detach", "apply")");
    load("/l/x.json", &d, f.reader());
    u.check(mentions(d, "exercise.document", "earlier step"), "a detached exercise before Detach is refused");
    f.map["/l/x.json"] = lessonText(R"("practice": {"design": "d.fe"}, )", R"("apply", "detach", "fill")");
    load("/l/x.json", &d, f.reader());
    u.check(mentions(d, "complete", "earlier exercise"), "Apply of the checked copy before any exercise is refused");
    f.map["/l/x.json"] = lessonText(QByteArray(), R"("detach")");
    load("/l/x.json", &d, f.reader());
    u.check(mentions(d, "complete", "practice.design"), "Detach without a practice design is refused");
    f.map["/l/x.json"] = lessonText(R"("practice": {"design": "d.fe"}, )", R"("lookEvolve")");
    load("/l/x.json", &d, f.reader());
    u.check(mentions(d, "annotations[0].target", "shown in Design"), "a feature pin outside Design is refused");
    f.map["/l/e.fe"] = "plain datafile\n";
    f.map["/l/x.json"] = lessonText(R"("practice": {"design": "e.fe"}, )", R"("look")");
    load("/l/x.json", &d, f.reader());
    u.check(mentions(d, "practice.design", "no fluid design"), "a practice design must hold a design");
    QByteArray noEdits = lessonText(R"("practice": {"design": "d.fe"}, )", R"("detach", "fill")");
    noEdits.replace(R"("edits": [{"find": "^linear$", "replace": "linear\nspace_dimension {{blank:dim}}"}],)", "");
    f.map["/l/x.json"] = noEdits;
    load("/l/x.json", &d, f.reader());
    u.check(mentions(d, "exercise.edits", "at least one edit"), "a detached exercise needs an edit to place its blanks");
    QByteArray noMarker = lessonText(R"("practice": {"design": "d.fe"}, )", R"("detach", "fill")");
    noMarker.replace("space_dimension {{blank:dim}}", "space_dimension 3");
    f.map["/l/x.json"] = noMarker;
    load("/l/x.json", &d, f.reader());
    u.check(mentions(d, "exercise.edits", "no {{blank:dim}} marker"), "the edits must carry every blank's marker");
}
