// D-297 Task 46: the Check tab's list.
#include "unit.h"
#include "learn/advice.h"
#include "learn/draft.h"
#include "learn/index.h"

#include <QJsonArray>
#include <QJsonObject>

using namespace Learn;

UNIT_SUITE(learnDraftAdvice)
{
    const auto find = [](const QList<Problem> &list, const QString &part) -> const Problem * {
        for (const auto &p : list) if (p.text.contains(part)) return &p;
        return nullptr;
    };
    u.check(fieldLabel("quiz.choices[1].text") == "Quiz, choice 2, text" && fieldLabel("try.criteria[0].value") == "Try, goal 1, value"
                && fieldLabel("complete") == "\"Done when\"", "a field is named in words");

    Draft draft;
    draft.addStep("read");
    auto list = advise(draft);
    const auto *title = find(list, "Title is not filled in.");
    u.check(title && title->blocks && title->field == "title" && title->step.isEmpty(), "a format error blocks and names its field");
    const auto *decided = find(list, "learner's own result"), *recap = find(list, "no recap");
    u.check(decided && !decided->blocks && recap && !recap->blocks, "no deciding step and no recap are advice");

    draft.setField(0, "text", QString(LongText + 1, 'a'));
    draft.setField(0, "target", "evolve.refine");
    list = advise(draft);
    const auto *longText = find(list, "text is long");
    u.check(longText && !longText->blocks && longText->step == draft.stepId(0) && longText->field == "text", "long text");
    u.check(!find(list, "cannot be found"), "controls are not checked without the app");
    AdviceApp app;
    app.found = [](const QString &) { return false; };
    list = advise(draft, app);
    const auto *control = find(list, "cannot be found");
    u.check(control && !control->blocks && control->field == "target", "a control the app does not have");

    draft.setField(0, "target", "control:no.such.control");
    const auto *unknown = find(advise(draft), "no control");
    u.check(!unknown || unknown->blocks, "an unknown control is an error");

    const int t = draft.addStep("try");
    draft.setField(t, "try.criteria", QJsonArray{QJsonObject{{"label", "Area"}, {"value", "total_area"}, {"equals", 1}},
                                                  QJsonObject{{"label", "Energy"}, {"value", "total_energy"}, {"equals", 1}}});
    app = {};
    app.published = [](const QString &path) { return path == "total_energy" ? std::optional<QString>("1") : std::nullopt; };
    list = advise(draft, app);
    const auto *value = find(list, "total_area is not published");
    u.check(value && !value->blocks && value->field == "try.criteria[0].value" && !find(list, "total_energy is not"), "values not published now");
    u.check(!find(list, "learner's own result"), "a try decides");

    app = {};
    app.failed = [](const QString &) { return QString("It does not load."); };
    const int e = draft.addStep("blank");
    u.check(e >= 0, "a blank step");
    draft.addFile("a-blanks.fe", "// {{blank:gap1}}\n");
    draft.setField(e, "exercise.document", "a-blanks.fe");
    draft.setField(e, "exercise.blanks", QJsonArray{QJsonObject{{"id", "gap1"}, {"label", "Blank 1"}, {"solution", "2"},
                                                               {"check", QJsonObject{{"type", "integer"}, {"accept", QJsonArray{3}}}}}});
    list = advise(draft, app);
    const auto *solution = find(list, "solution does not pass"), *engine = find(list, "did not pass the last check");
    u.check(engine && engine->blocks, "a failed engine check blocks");
    u.check(solution && solution->blocks && solution->field == "exercise.blanks[0].solution", "a solution its own check refuses");
    const QByteArray key = exerciseKey(draft, e);
    draft.addFile("a-blanks.fe", "// changed {{blank:gap1}}\n");
    u.check(key != exerciseKey(draft, e), "a changed file makes a result old");

    for (int i = 0; i < LongSteps; ++i) draft.addStep("recap");
    list = advise(draft);
    const auto *many = find(list, "tutorial is long");
    u.check(many && !many->blocks && !find(list, "no recap"), "long tutorial");

    // Nothing the bundled tutorials do is an error.
    QStringList wrong;
    for (const auto &e : bundled().entries()) {
        Draft made;
        if (!made.fromLesson(e.path)) { wrong << e.id; continue; }
        for (const auto &p : advise(made))
            if (p.blocks) wrong << e.id + ": " + p.text;
    }
    u.check(bundled().entries().size() > 20 && wrong.isEmpty(), "the bundled tutorials have no error " + wrong.mid(0, 8).join(" / "));
}
