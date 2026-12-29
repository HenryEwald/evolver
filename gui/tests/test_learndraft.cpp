// D-297 Task 37: the document behind the tutorial maker.
#include "unit.h"
#include "learn/draft.h"
#include "learn/index.h"

#include <QJsonArray>
#include <QJsonDocument>

using Learn::Draft;

namespace {

QString problems(const Draft &d)
{
    QStringList lines;
    for (const auto &p : d.check()) lines << p.text();
    return lines.join(" | ");
}

QJsonValue json(const char *text)
{
    return QJsonDocument::fromJson(QByteArray("[") + text + "]").array().at(0);
}

struct Field {
    const char *path, *value;   // JSON
};
struct Kind {
    const char *kind;
    QList<Field> fields;   // what the author must give besides title and text
};

const QList<Kind> kinds = {
    {"read", {}},
    {"recap", {}},
    {"tour", {{"stops[0].target", "\"workspace.bar\""}, {"stops[0].title", "\"Workspaces\""}}},
    {"action", {{"target", "\"evolve.step\""}, {"complete", "\"engine.stepSucceeded\""}}},
    {"quiz", {{"quiz.question", "\"Which?\""}, {"quiz.choices[0].text", "\"This\""},
              {"quiz.choices[0].correct", "true"}, {"quiz.choices[1].text", "\"That\""}}},
    {"predict", {{"predict.question", "\"What happens to the energy?\""}, {"predict.explain.decrease", "\"It goes down.\""},
                 {"predict.discussion", "\"Think of the gradient.\""}}},
    {"blank", {{"exercise.document", "\"blank.fe\""},
               {"exercise.blanks[0]", "{\"id\": \"dim\", \"label\": \"Dimension\", \"check\": {\"type\": \"integer\", \"accept\": [3]}}"}}},
    {"repair", {{"exercise.document", "\"faulty.fe\""}, {"exercise.repair.problem", "\"undefined vertex\""}}},
    {"try", {{"try.goal", "\"Lower the energy.\""}, {"try.criteria[0].label", "\"Energy\""},
             {"try.criteria[0].value", "\"total_energy\""}, {"try.criteria[0].below", "5"}}},
    {"challenge", {{"challenge.operations[0].event", "\"engine.refineSucceeded\""}}},
};

Tutorial::FileReader memory(const QMap<QString, QByteArray> &files)
{
    return [files](const QString &path, QByteArray *bytes) {
        if (!files.contains(path)) return false;
        *bytes = files.value(path);
        return true;
    };
}

} // namespace

UNIT_SUITE(learnDraft)
{
    // Each kind, alone and then all in one lesson.
    Draft all;
    all.setLessonField("title", "All kinds");
    u.check(problems(all).contains("modules"), "an empty tutorial has a problem to report");
    all.addFile("blank.fe", "SPACE_DIMENSION {{blank:dim}}\n");
    all.addFile("faulty.fe", "edges\n1 1 9\n");
    QSet<QString> seen;
    for (const auto &k : kinds) {
        const QString kind = k.kind;
        seen << kind;
        Draft one;
        one.setLessonField("title", "One");
        for (const auto &f : all.files().keys()) one.addFile(f, all.files().value(f));
        for (Draft *d : {&one, &all}) {
            const int at = d->addStep(kind);
            u.check(at == d->stepCount() - 1 && d->step(at).value("kind") == kind, "add " + kind);
            bool set = d->setField(at, "title", "A title") && d->setField(at, "text", "Some text.");
            const auto unfinished = d->check();
            for (const auto &p : unfinished) set &= d->stepIndex(p.step) == at && !p.field.isEmpty();
            u.check(set && unfinished.isEmpty() == k.fields.isEmpty(), kind + ": check names the step and field still needed");
            for (const auto &f : k.fields) set &= d->setField(at, f.path, json(f.value));
            u.check(set && d->check().isEmpty(), kind + " is valid once its fields are set: " + problems(*d));
        }
    }
    u.check(seen == QSet<QString>(Tutorial::stepKinds().begin(), Tutorial::stepKinds().end()), "all ten kinds");
    u.check(all.addStep("nonsense") == -1, "an unknown kind adds nothing");

    // Every change can be undone and done again.
    const auto end = all.lesson();
    const auto endFiles = all.files();
    all.undoStack()->setIndex(0);
    u.check(all.stepCount() == 0 && all.files().isEmpty() && all.lesson() == Draft().lesson(), "undo returns to the start");
    all.undoStack()->setIndex(all.undoStack()->count());
    u.check(all.lesson() == end && all.files() == endFiles, "redo returns to the end");

    // Order, copies and ids.
    {
        Draft d;
        d.addStep("read");
        d.addStep("read");
        d.addStep("quiz", 0);
        const auto ids = [&] { QStringList l; for (int i = 0; i < d.stepCount(); ++i) l << d.stepId(i); return l; };
        u.check(ids() == QStringList({"quiz", "read", "read-2"}), "ids are unique and `at` is the place");
        u.check(d.moveStep(0, 2) == 2 && ids() == QStringList({"read", "read-2", "quiz"}), "move down");
        u.check(d.moveStep(2, 1) == 1 && ids() == QStringList({"read", "quiz", "read-2"}), "move up");
        d.setField(2, "title", "Copied");
        u.check(d.duplicateStep(2) == 3 && d.stepId(3) == "read-3" && d.step(3) == d.step(2), "duplicate");
        d.setField(3, "title", "Changed");
        u.check(d.step(2).value("title") == "Copied", "a copy is independent");
        const int count = d.undoStack()->count();
        u.check(d.moveStep(1, 1) == -1 && d.moveStep(0, 9) == -1 && !d.removeStep(9) && d.duplicateStep(-1) == -1
                    && !d.setField(9, "title", "x") && d.undoStack()->count() == count, "what does nothing leaves no undo step");
        u.check(d.removeStep(1) && d.stepIndex("quiz") == -1 && !d.lesson().value("library").toObject().contains("quiz"), "remove");
        d.undoStack()->undo();
        u.check(d.stepIndex("quiz") == 1 && d.step(1).value("kind") == "quiz", "undo brings the step back in place");
    }

    // Typing.
    {
        Draft d;
        d.addStep("read");
        d.addStep("read");
        auto *undo = d.undoStack();
        const int start = undo->count();
        for (const char *t : {"D", "Dr", "Dro", "Drop"}) d.setField(0, "title", t);
        u.check(undo->count() == start + 1, "typing in one field is one undo step");
        d.setField(1, "title", "B");
        d.setField(0, "title", "Drops");
        u.check(undo->count() == start + 3, "another step's field ends it");
        d.setLessonField("title", "L");
        d.setLessonField("title", "Le");
        u.check(undo->count() == start + 4, "typing in a lesson field merges");
        d.setField(0, "text", "a");
        d.setField(0, "text", "");
        u.check(undo->count() == start + 4, "typing taken back leaves no undo step");
        d.setField(0, "hints[0]", "one");
        d.setField(0, "hints[1]", "two");
        const int items = undo->count();
        d.setField(0, "hints[0]", QJsonValue::Undefined);
        d.setField(0, "hints[0]", QJsonValue::Undefined);
        u.check(undo->count() == items + 2 && d.step(0).value("hints").toArray().isEmpty(), "list items are removed one by one");
        undo->undo();
        u.check(d.step(0).value("hints").toArray() == QJsonArray{"two"}, "and come back one by one");
    }

    // Paths.
    {
        Draft d;
        d.addStep("read");
        const auto before = d.step(0);
        for (const char *bad : {"", ".", "title.", "a..b", "[0]", "hints[2]", "title.sub", "title[0]", "hints[x]", "a]"})
            u.check(!d.setField(0, bad, "x") && d.step(0) == before, QString("refused path \"%1\"").arg(bad));
        u.check(!d.setField(0, "card.width", QJsonValue::Undefined) && d.step(0) == before, "removing nothing makes nothing");
        u.check(d.setField(0, "card.width", 400) && d.setField(0, "card.width", QJsonValue::Undefined)
                    && !d.step(0).value("card").toObject().contains("width"), "undefined removes a field");
        for (const char *fixed : {"modules", "library.read.title", "format_version", "kind"})
            u.check(!d.setLessonField(fixed, "x"), QString("refused lesson field %1").arg(fixed));
        u.check(d.setLessonField("practice.model", "cube.fe"), "a nested lesson field");
        u.check(problems(d).contains("cannot read cube.fe"), "a missing file is named as the author wrote it: " + problems(d));
        for (const char *bad : {"", "/a.fe", "C:/a.fe", "C:\\a.fe", "../a.fe", "x/../../a.fe", "..\\a.fe", ":/a.fe", "lesson.json", "Lesson.JSON"})
            u.check(!d.addFile(bad, "x"), QString("refused file \"%1\"").arg(bad));
        u.check(d.addFile("cube.fe", "x") && !d.addFile("cube.fe", "x") && !problems(d).contains("cannot read"), "a file is added once");
        d.setLessonField("practice.model", ":/tutorials/fixtures/cube.fe");
        u.check(problems(d).contains("cannot read"), "check reads the draft's own files only");
    }

    // Every bundled tutorial. The flat steps play the same as the modules did.
    const auto &entries = Learn::bundled().entries();
    u.check(!entries.isEmpty(), "bundled tutorials found");
    for (const auto &e : entries) {
        Draft d;
        QString why;
        const bool read = d.fromLesson(e.path, &why);
        u.check(read && d.check().isEmpty(), e.id + " copies without a problem: " + why + problems(d));
        bool flat = d.undoStack()->count() == 0 && d.lesson().value("id") == e.id;
        for (const auto &m : d.lesson().value("modules").toArray()) {
            const auto step = d.lesson().value("library").toObject().value(m.toString()).toObject();
            flat &= !m.toString().contains('#') && !step.isEmpty() && !step.contains("steps");
        }
        const auto original = Tutorial::load(e.path, nullptr);
        auto files = d.files();
        files.insert("lesson.json", d.toJson());
        const auto copy = Tutorial::load("lesson.json", nullptr, memory(files));
        bool same = original.steps.size() == copy.steps.size() && copy.steps.size() == d.stepCount();
        for (int i = 0; same && i < copy.steps.size(); ++i) {
            const auto &a = original.steps[i], &b = copy.steps[i];
            same = a.instanceId == b.instanceId && a.kind == b.kind && a.title == b.title && a.text == b.text
                   && a.target == b.target && a.complete == b.complete && a.workspace == b.workspace && a.hints == b.hints
                   && a.solution == b.solution && a.success == b.success && a.requiresModel == b.requiresModel
                   && a.annotations.size() == b.annotations.size() && a.skips.isEmpty() == b.skips.isEmpty();
        }
        same &= original.practiceModel.isEmpty() == copy.practiceModel.isEmpty()
                && original.practiceDesign.isEmpty() == copy.practiceDesign.isEmpty()
                && original.practiceFiles == copy.practiceFiles && original.checkpoints.size() == copy.checkpoints.size();
        u.check(flat && same, e.id + " is flat and has the same steps");
        Draft again;
        u.check(again.fromLesson("lesson.json", nullptr, memory(files)) && again.lesson() == d.lesson() && again.files() == d.files(),
                e.id + " is unchanged by a save and load");
    }

    // Modules in other files, files from elsewhere, and fields from the future.
    {
        QMap<QString, QByteArray> disk{
            {"C:/a/one/lesson.json",
             R"({"format_version": 2, "id": "one", "title": "One", "x_lesson": {"deep": [1, null]},
                 "practice": {"model": "../shared/cube.fe"}, "checkpoints": {"start": "cube.fe", "gone": "gone.fe"},
                 "modules": ["../shared/m.json#g", "solo", "solo"],
                 "library": {"solo": {"kind": "read", "title": "S", "text": "S", "x_step": 7}, "spare": {"kind": "read"}}})"},
            {"C:/a/one/cube.fe", "inside"},
            {"C:/a/shared/cube.fe", "outside"},
            {"C:/a/shared/m.json",
             R"({"format_version": 3, "kind": "evolver-tutorial-modules", "library": {
                 "g": {"title": "G", "skip_if": ["s"], "steps": [
                    {"id": "r", "kind": "repair", "title": "R", "text": "R", "exercise": {"document": "cube.fe", "x_ex": 1}}, "other",
                    {"kind": "read", "title": "T", "text": "T", "skip_if": ["own"]}]},
                 "other": {"kind": "read", "title": "O", "text": "O"}}})"}};
        Draft d;
        QString why;
        u.check(d.fromLesson("C:/a/one/lesson.json", &why, memory(disk)), "an unfinished lesson loads " + why);
        QStringList ids;
        for (int i = 0; i < d.stepCount(); ++i) ids << d.stepId(i);
        u.check(ids == QStringList({"g/r", "g/other", "g/3", "solo", "solo~2"}), "steps are named as the loader names them: " + ids.join(' '));
        const auto l = d.lesson();
        u.check(l.value("x_lesson") == json("{\"deep\": [1, null]}") && d.step(4).value("x_step") == 7
                    && d.step(0).value("exercise").toObject().value("x_ex") == 1, "unknown fields are kept");
        u.check(l.value("library").toObject().contains("spare"), "an unused module is kept");
        u.check(d.step(1).value("skip_if") == QJsonArray{"s"} && d.step(2).value("skip_if") == QJsonArray{"own"}, "a group's skip_if moves to its steps");
        const QString model = l.value("practice").toObject().value("model").toString();
        const QString start = l.value("checkpoints").toObject().value("start").toString();
        u.check(d.files().value(model) == "outside" && d.files().value(start) == "inside" && d.files().size() == 2
                    && d.step(0).value("exercise").toObject().value("document") == model, "files of the same name stay apart");
        u.check(problems(d).contains("cannot read gone.fe") && problems(d).contains("unknown field"), "check reports what is missing or unknown");

        // What cannot be read leaves the draft as it was.
        const auto refuse = [&](const QByteArray &text, const QString &expected) {
            QString reason;
            const bool ok = d.fromLesson("C:/bad.json", &reason, memory({{"C:/bad.json", text}}));
            u.check(!ok && reason.contains(expected) && d.lesson() == l, "refused: " + reason);
        };
        refuse("{", "invalid JSON");
        refuse("[]", "not a JSON object");
        refuse(R"({"format_version": 99})", "format versions");
        refuse(R"({"format_version": 3, "kind": "evolver-tutorial-modules"})", "not a tutorial");
        refuse(R"({"format_version": 3, "modules": ["a"]})", "no module \"a\"");
        refuse(R"({"format_version": 3, "modules": ["b.json#a"]})", "cannot read C:/b.json");
        refuse(R"({"format_version": 3, "modules": ["a"], "library": {"a": {"steps": ["a"]}}})", "refers to itself");
        refuse(R"({"format_version": 3, "modules": [1]})", "module reference");
        QString reason;
        u.check(!d.fromLesson("C:/none.json", &reason, memory({})) && reason.contains("cannot read"), "refused: " + reason);
    }
}
