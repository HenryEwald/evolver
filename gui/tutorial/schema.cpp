// Guided tutorials, milestone 5: the lesson schema and catalog listing,
// generated from the loader's catalog and field lists (see schema.h).
#include "tutorial/schema.h"
#include "tutorial/lesson.h"
#include "tutorial/practice.h"
#include "tutorial/activity.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QStringList>

namespace Tutorial {

namespace {

QJsonArray array(const QStringList &l)
{
    QJsonArray a;
    for (const auto &s : l) a << s;
    return a;
}
QJsonObject ref(const QString &def) { return {{"$ref", "#/$defs/" + def}}; }
QJsonObject text(const QString &description) { return {{"type", "string"}, {"description", description}}; }
QJsonObject nonEmpty(const QString &description) { return {{"type", "string"}, {"minLength", 1}, {"description", description}}; }
QJsonObject object(const QJsonObject &properties, const QStringList &required, const QString &description)
{
    QJsonObject o{{"type", "object"}, {"properties", properties}, {"additionalProperties", false}};
    if (!required.isEmpty()) o.insert("required", array(required));
    if (!description.isEmpty()) o.insert("description", description);
    return o;
}
QJsonObject listOf(const QJsonObject &items, const QString &description, int min = 0)
{
    QJsonObject o{{"type", "array"}, {"items", items}, {"description", description}};
    if (min > 0) o.insert("minItems", min);
    return o;
}

QStringList targetIds()
{
    QStringList l;
    for (const auto &t : targets()) l << t.id;
    return l;
}
QStringList eventIds()
{
    QStringList l;
    for (const auto &e : events()) l << e.id;
    return l;
}

} // namespace

QJsonObject schema()
{
    QJsonObject defs;
    QJsonArray versions;
    for (int v = 1; v <= FormatVersion; ++v) versions << v;
    defs.insert("formatVersion", QJsonObject{{"enum", versions},
                                             {"description", "The formats this build reads; version 2 adds kind, stops, quiz, card and scrim, "
                                                            "version 3 the Learn metadata."}});
    defs.insert("target", QJsonObject{
        {"description", "A catalog target (Help > Tutorials > Author catalog), \"blank:ID\" for a blank of the step's "
                        "exercise, \"feature:NAME\" for a feature of the open design, or \"control:ID\" for a "
                        "control of the help catalog."},
        {"anyOf", QJsonArray{QJsonObject{{"enum", array(targetIds())}},
                             QJsonObject{{"type", "string"}, {"pattern", "^blank:[A-Za-z][A-Za-z0-9_-]*$"}},
                             QJsonObject{{"type", "string"}, {"pattern", "^feature:.+$"}},
                             // Format version 2: targets with a parameter.
                             QJsonObject{{"type", "string"}, {"pattern", "^design\\.parameter:.+$"}},
                             QJsonObject{{"type", "string"}, {"pattern", "^evolve\\.inspector:.+$"}},
                             QJsonObject{{"type", "string"}, {"pattern", "^editor\\.line:[1-9][0-9]*$"}},
                             // Format version 3: any control of the help catalog.
                             QJsonObject{{"type", "string"}, {"pattern", "^control:.+$"}}}}});
    defs.insert("event", QJsonObject{{"enum", array(eventIds())}, {"description", "The outcome that completes the step."}});
    defs.insert("moduleRef", QJsonObject{{"type", "string"}, {"pattern", "^([^#]+#)?[^#]+$"},
                                         {"description", "A module of this file's library, or \"file.json#module\" relative to this file."}});
    defs.insert("annotation", object({{"target", ref("target")},
                                      {"label", nonEmpty("A few words shown on the tag.")},
                                      {"text", text("One or two sentences, on the tag and in the dock.")},
                                      {"placement", QJsonObject{{"enum", array(placementNames())}}}},
                                     {"label"}, "A tag attached to a target; the step's target when target is omitted."));
    defs.insert("check", object({{"type", QJsonObject{{"enum", QJsonArray{"integer", "token", "engine"}}}},
                                 {"accept", QJsonObject{{"type", "array"}, {"minItems", 1},
                                                        {"items", QJsonObject{{"type", QJsonArray{"string", "integer"}}}}}},
                                 {"case", QJsonObject{{"enum", QJsonArray{"sensitive", "insensitive"}}}},
                                 {"whitespace", QJsonObject{{"enum", array(whitespaceRules())}}}},
                                {"type"}, "How a blank's answer is judged."));
    defs.insert("feedback", object({{"answer", QJsonObject{{"type", QJsonArray{"string", "number"}}}},
                                    {"text", nonEmpty("Why that answer is not right.")}},
                                   {"answer", "text"}, "An explanation for an expected wrong answer."));
    defs.insert("blank", object({{"id", QJsonObject{{"type", "string"}, {"pattern", "^[A-Za-z][A-Za-z0-9_-]*$"}}},
                                 {"label", nonEmpty("Names the blank in the dock and in messages.")},
                                 {"check", ref("check")},
                                 {"feedback", listOf(ref("feedback"), "Explanations for expected wrong answers.")},
                                 {"explanation", text("Shown when the exercise passes.")},
                                 {"solution", text("The worked answer behind Show solution.")},
                                 {"choices", QJsonObject{{"type", "array"}, {"minItems", 2}, {"uniqueItems", true},
                                                         {"items", QJsonObject{{"type", "string"}, {"minLength", 1}}},
                                                         {"description", "Format version 2: offered in a drop-down in the slot; "
                                                                         "judged by the integer or token check."}}}},
                                {"id", "label", "check"}, "One {{blank:ID}} slot of the template."));
    defs.insert("engineCheck", object({{"value", nonEmpty("A published state value: total_energy, counts.facets, bodies[1].target_volume.")},
                                       {"equals", QJsonObject{{"type", "number"}}},
                                       {"tolerance", QJsonObject{{"type", "number"}, {"minimum", 0}}},
                                       {"blank", text("The blank this check judges.")},
                                       {"wrong", text("Shown when the value differs; {value} is the engine's string.")}},
                                      {"value", "equals", "tolerance"}, "A behavioural check in the disposable engine."));
    defs.insert("edit", object({{"find", nonEmpty("A regular expression, matched per line, that must match once.")},
                                {"replace", text("The replacement; may carry {{blank:ID}} markers.")}},
                               {"find", "replace"}, "One edit that turns a source into a template."));
    defs.insert("repair", object({{"problem", nonEmpty("A regular expression for the Problems entry to offer (case-insensitive).")},
                                  {"explanation", text("Shown once the repaired copy loads.")},
                                  {"solved", nonEmpty("The file without the fault, relative to this file. The maker checks with it; the learner never sees it.")}},
                                 {"problem"}, "Diagnose and repair: the fixture has an authored fault and no blanks."));
    defs.insert("exercise", object({{"document", nonEmpty("A fixture template relative to this file, or \"detached\".")},
                                    {"edits", listOf(ref("edit"), "Applied to the template before its markers are read.")},
                                    {"blanks", listOf(ref("blank"), "The template's blanks, in lesson order.", 1)},
                                    {"engine", listOf(ref("engineCheck"), "Checks in a disposable engine.")},
                                    {"explanation", text("Shown when the exercise passes.")},
                                    {"repair", ref("repair")}},
                                   {"document"}, "An Editor exercise in a learner-owned practice copy."));
    defs.insert("predict", object({{"value", text("The published value to compare; default total_energy.")},
                                   {"label", text("How the dock names the value.")},
                                   {"question", nonEmpty("Asked above the choices.")},
                                   {"choices", QJsonObject{{"type", "array"}, {"minItems", 2}, {"uniqueItems", true},
                                                           {"items", QJsonObject{{"enum", array(directions())}}}}},
                                   {"tolerance", QJsonObject{{"type", "number"}, {"minimum", 0}}},
                                   {"digits", QJsonObject{{"type", "integer"}, {"minimum", 1}, {"maximum", 15}}},
                                   {"run", QJsonObject{{"enum", QJsonArray{"engine.runSucceeded", "engine.stepSucceeded", "engine.commandSucceeded"}}}},
                                   {"explain", QJsonObject{{"type", "object"}, {"minProperties", 1}, {"additionalProperties", false},
                                                           {"properties", QJsonObject{{"decrease", text("")}, {"increase", text("")}, {"unchanged", text("")}}}}},
                                   {"discussion", nonEmpty("Shown after a wrong prediction, before the retry.")},
                                   {"retry", QJsonObject{{"enum", QJsonArray{"fresh", "same"}},
                                                         {"description", "fresh (default): Predict again reopens a fresh practice copy; same: keeps the model."}}}},
                                  {"question", "explain", "discussion"}, "Predict, run, explain."));
    defs.insert("challengeOp", QJsonObject{
        {"anyOf", QJsonArray{QJsonObject{{"enum", QJsonArray{"model.loaded", "engine.refineSucceeded", "engine.stepSucceeded",
                                                              "engine.runSucceeded", "engine.commandSucceeded"}}},
                             object({{"event", QJsonObject{{"enum", QJsonArray{"model.loaded", "engine.refineSucceeded", "engine.stepSucceeded",
                                                                                "engine.runSucceeded", "engine.commandSucceeded"}}}},
                                     {"iterations", QJsonObject{{"type", "integer"}, {"minimum", 1}}},
                                     {"label", text("How the dock names the operation.")}},
                                    {"event"}, QString())}}});
    defs.insert("challenge", object({{"operations", listOf(ref("challengeOp"), "Observed in order during the step.", 1)}},
                                    {"operations"}, "An independent challenge: no outline, no tags."));
    defs.insert("manual", QJsonObject{
        {"description", "A local manual page in doc/ and an anchor, offered after the hints."},
        {"anyOf", QJsonArray{QJsonObject{{"type", "string"}, {"pattern", "^(\\.\\./gui/)?[A-Za-z0-9_][A-Za-z0-9_.-]*\\.html?(#[^#]+)?$"}},
                             object({{"page", QJsonObject{{"type", "string"}}}, {"label", text("The link's text.")}}, {"page"}, QString())}}});
    // Format version 2 (D-251).
    defs.insert("tourStop", object({{"target", ref("target")},
                                    {"title", nonEmpty("The stop's heading.")},
                                    {"text", text("One or two sentences about the target. Takes {value:...}, as a step's text does.")},
                                    {"annotations", listOf(ref("annotation"), "Tags on other targets at this stop.")}},
                                   {"target", "title"}, "One stop of a guided tour."));
    defs.insert("quizChoice", object({{"text", nonEmpty("The choice as shown.")},
                                      {"correct", QJsonObject{{"type", "boolean"}}},
                                      {"feedback", text("Why this choice is not right (shown on a wrong answer).")}},
                                     {"text"}, "A choice of a single or multi quiz."));
    defs.insert("quizRegion", object({{"id", QJsonObject{{"description", "A region of the hotspot target."},
                                                         {"anyOf", QJsonArray{QJsonObject{{"enum", array(hotspotRegionNames())}},
                                                                              QJsonObject{{"type", "string"}, {"pattern", "^feature:.+$"}}}}}},
                                      {"correct", QJsonObject{{"type", "boolean"}}},
                                      {"feedback", text("Shown when the learner clicks this region and it is not the answer.")}},
                                     {"id"}, "A region of a hotspot quiz."));
    defs.insert("quizFeedback", object({{"value", QJsonObject{{"type", "number"}}},
                                        {"tolerance", QJsonObject{{"type", "number"}, {"minimum", 0}}},
                                        {"text", nonEmpty("Why that value is not right.")}},
                                       {"value", "text"}, "An expected wrong value of a numeric quiz."));
    defs.insert("quiz", object({{"type", QJsonObject{{"enum", array(quizTypes())}}},
                                {"question", nonEmpty("Asked in the card.")},
                                {"choices", listOf(ref("quizChoice"), "single and multi: the choices.", 2)},
                                {"answer", QJsonObject{{"type", "number"}, {"description", "numeric: the answer."}}},
                                {"tolerance", QJsonObject{{"type", "number"}, {"exclusiveMinimum", 0}}},
                                {"units", text("numeric: shown after the field.")},
                                {"feedback", listOf(ref("quizFeedback"), "numeric: explanations for expected wrong values.")},
                                {"explanation", text("Shown with Correct.")},
                                {"in", QJsonObject{{"enum", QJsonArray{"card", "tag"}}}},
                                {"target", ref("target")},
                                {"regions", listOf(ref("quizRegion"), "hotspot: the regions, exactly one correct.", 1)},
                                {"text", text("blank: a sentence or formula with {{blank:ID}} slots.")},
                                {"blanks", listOf(ref("blank"), "blank: the slots, judged by integer or token checks.", 1)}},
                               {"type", "question"}, "A quiz in the coach card."));
    defs.insert("criterion", object({{"label", nonEmpty("Names the criterion in the card.")},
                                     {"value", text("An expression over published values (+ - * / ^, sqrt, parentheses), "
                                                    "or a design: path with text.")},
                                     {"text", text("The expected text of a string value.")},
                                     {"equals", QJsonObject{{"type", "number"}}},
                                     {"tolerance", QJsonObject{{"type", "number"}, {"minimum", 0}}},
                                     {"below", QJsonObject{{"type", "number"}}},
                                     {"above", QJsonObject{{"type", "number"}}},
                                     {"event", ref("event")},
                                     {"command", text("A regular expression the command must match (event criteria).")},
                                     {"source", text("Where the reference value comes from.")},
                                     {"wrong", text("Shown when it fails; {value} is the measured value.")}},
                                    {"label"}, "One thing a try step checks."));
    defs.insert("try", object({{"goal", nonEmpty("What the learner does.")},
                               {"criteria", listOf(ref("criterion"), "Checked on Check my result.", 1)},
                               {"checkpoint", text("A lesson checkpoint Retry reopens a fresh copy of.")},
                               {"wrong", QJsonObject{{"type", "object"}, {"additionalProperties", QJsonObject{{"type", "string"}}},
                                                     {"description", "Criterion label to the text shown when it fails."}}}},
                              {"goal", "criteria"}, "Try it yourself: a goal and the criteria that measure it."));
    defs.insert("card", object({{"placement", QJsonObject{{"enum", array(cardPlacementNames())}}},
                                {"width", QJsonObject{{"type", "integer"}, {"minimum", 300}, {"maximum", 420}}}},
                               {}, "Hints for the coach card."));
    QJsonObject step{
        {"id", text("The step's id inside its module.")},
        {"kind", QJsonObject{{"enum", array(stepKinds())}, {"description", "Format version 2: how the step is presented (required there)."}}},
        {"stops", listOf(ref("tourStop"), "Format version 2, tour: the stops.", 1)},
        {"quiz", ref("quiz")},
        {"card", ref("card")},
        {"scrim", QJsonObject{{"enum", array(scrimNames())}, {"description", "Format version 2: dim (default), block or none."}}},
        {"try", ref("try")},
        {"agent_hints", QJsonObject{{"type", "array"}, {"items", QJsonObject{{"type", "string"}, {"minLength", 1}}},
                                    {"description", "Format version 2: a hint ladder an attached agent should prefer, "
                                                    "conceptual first. The learner never sees it directly."}}},
        {"workspace", QJsonObject{{"enum", array(workspaceNames())}}},
        {"title", nonEmpty("The step's heading.")},
        {"text", nonEmpty("One instruction. Version 3: {value:EXPRESSION} or {value:EXPRESSION|DIGITS} shows a published value.")},
        {"target", ref("target")},
        {"complete", ref("event")},
        {"tag", text("Shorthand for one annotation on the target: \"Label · text\".")},
        {"annotations", listOf(ref("annotation"), "Tags on catalog targets.")},
        {"hints", QJsonObject{{"anyOf", QJsonArray{QJsonObject{{"type", "string"}},
                                                   QJsonObject{{"type", "array"}, {"items", QJsonObject{{"type", "string"}, {"minLength", 1}}}}}}}},
        {"hint", QJsonObject{{"anyOf", QJsonArray{QJsonObject{{"type", "string"}},
                                                  QJsonObject{{"type", "array"}, {"items", QJsonObject{{"type", "string"}, {"minLength", 1}}}}}},
                             {"description", "Same as hints."}}},
        {"solution", text("The worked answer behind Show solution.")},
        {"success", text("Shown after the step completes. Takes {value:...}, as text does.")},
        {"feedback", text("Same as success.")},
        {"requires", QJsonObject{{"const", "model"}}},
        {"exercise", ref("exercise")},
        {"manual", ref("manual")},
        {"predict", ref("predict")},
        {"challenge", ref("challenge")},
        {"skill", nonEmpty("Format version 3: the skill that completing this step shows.")},
        {"skip_if", listOf(nonEmpty("A skill id."), "Format version 3: when the learner knows all of these, "
                                                    "the player offers to skip.", 1)},
        {"recorded", QJsonObject{{"type", "boolean"}, {"description", "Format version 3: the maker's recorder wrote the text and nobody has edited it yet."}}}};
    // complete is required in version 1; in version 2 a read, tour, quiz or recap step implies it.
    defs.insert("step", object(step, {"title", "text"}, "One instruction and the event that completes it."));
    defs.insert("group", object({{"title", text("The module's name.")},
                                 {"steps", listOf(QJsonObject{{"anyOf", QJsonArray{ref("moduleRef"), ref("step")}}},
                                                  "Inline steps (each with an id) and module references, in order.", 1)},
                                 {"skip_if", listOf(nonEmpty("A skill id."), "Format version 3: skip_if for the whole module.", 1)}},
                                {"steps"}, "A module of several steps."));
    defs.insert("library", QJsonObject{{"type", "object"},
                                       {"additionalProperties", QJsonObject{{"oneOf", QJsonArray{ref("step"), ref("group")}}}},
                                       {"description", "Steps and modules by id."}});
    defs.insert("offerOn", object({{"source", QJsonObject{{"enum", array(offerSources())}}},
                                   {"match", nonEmpty("A regular expression the reported message must match.")}},
                                  {"source", "match"}, "An error a fix guide answers."));
    const auto names = [](const QString &item, const QString &description) {
        return listOf(nonEmpty(item), description, 1);
    };
    defs.insert("lessonFile", object({{"format_version", ref("formatVersion")},
                                      {"kind", QJsonObject{{"const", "evolver-tutorial"}}},
                                      {"id", QJsonObject{{"type", "string"}, {"pattern", "^[A-Za-z0-9][A-Za-z0-9._-]*$"},
                                                         {"description", "Saved progress is stored under this id."}}},
                                      {"title", nonEmpty("Shown in the dock and the Help menu.")},
                                      {"summary", text("One sentence.")},
                                      {"objective", text("What the learner can do afterwards.")},
                                      {"requires", text("What starting the lesson does.")},
                                      {"result", text("What the learner has at the end.")},
                                      {"practice", object({{"model", text("A datafile copied for the learner and opened in the live session.")},
                                                           {"design", text("A fluid design copied for the learner and opened in Design.")},
                                                           {"files", listOf(QJsonObject{{"type", "string"}}, "Sample files copied beside them, inside this file's folder.")}},
                                                          {}, "Practice fixtures, relative to this file.")},
                                      {"modules", listOf(ref("moduleRef"), "The lesson's modules, in order.", 1)},
                                      {"checkpoints", QJsonObject{{"type", "object"}, {"additionalProperties", QJsonObject{{"type", "string"}}},
                                                                  {"description", "Format version 2: name to fixture, relative to this file."}}},
                                      {"library", ref("library")},
                                      {"category", QJsonObject{{"enum", array(categoryNames())}, {"description", "Format version 3."}}},
                                      {"group", nonEmpty("Format version 3: the section heading on its page.")},
                                      {"icon", nonEmpty("Format version 3: a Theme::icon name.")},
                                      {"level", QJsonObject{{"enum", array(levelNames())}, {"description", "Format version 3."}}},
                                      {"minutes", QJsonObject{{"type", "integer"}, {"minimum", 1}, {"maximum", MaxLessonMinutes},
                                                              {"description", "Format version 3."}}},
                                      {"skills", names("A skill id.", "Format version 3: the skills taught.")},
                                      {"tools", names("A help catalog id.", "Format version 3: the controls it teaches.")},
                                      {"problems", names("A lesson id.", "Format version 3: problem tutorials it prepares for.")},
                                      {"prerequisites", names("A lesson id.", "Format version 3: lessons to take first.")},
                                      {"runs_on", listOf(QJsonObject{{"enum", array(runsOnNames())}},
                                                         "Format version 3: what it can work on; [\"practice\"] by default.", 1)},
                                      {"offer_on", listOf(ref("offerOn"), "Format version 3, category fix: when to offer it.", 1)}},
                                     {"format_version", "id", "title", "modules"}, "A lesson file."));
    defs.insert("moduleFile", object({{"format_version", ref("formatVersion")},
                                      {"kind", QJsonObject{{"const", "evolver-tutorial-modules"}}},
                                      {"library", ref("library")}},
                                     {"format_version", "kind", "library"}, "A file of shared modules."));
    return {{"$schema", "https://json-schema.org/draft/2020-12/schema"},
            {"$id", "tutorial.schema.json"},
            {"title", "Surface Evolver guided tutorial, format_version 1 to 3"},
            {"description", "Generated from gui/tutorial/lesson.cpp (the target, event and checker catalog). "
                            "The loader also checks files, module references, cycles and blank markers."},
            {"oneOf", QJsonArray{ref("lessonFile"), ref("moduleFile")}},
            {"$defs", defs}};
}

QByteArray schemaBytes()
{
    return QJsonDocument(schema()).toJson(QJsonDocument::Indented);
}

QString catalogText()
{
    QStringList lines;
    lines << "Targets (id | workspace | control | label | description)";
    for (const auto &t : targets())
        lines << QString("  %1 | %2 | %3 | %4 | %5%6").arg(t.id, t.workspace.isEmpty() ? QString("any") : t.workspace, t.objectName,
                                                         t.label, t.description, t.dock.isEmpty() ? QString() : " (in " + t.dock + ")");
    lines << "  blank:ID | Editor | a blank of the step's exercise" << "  feature:NAME | Design | a feature of the open design";
    lines << "  design.parameter:NAME | Design | the Properties field of design parameter NAME (version 2)"
          << "  evolve.inspector:KEY | Evolve | the Inspector row KEY: a caption, a parameter or a row name (version 2)"
          << "  editor.line:N | Editor | line N of the lesson's practice document (version 2)"
          << "  control:ID | the entry's own | any control of the help catalog, gui/help/controls.json (version 3)";
    lines << "Hotspot regions of evolve.viewport (quiz.regions[].id)";
    lines << "  contact-line | an edge on a constraint (CONSTRAINT_EDGE), or a free-surface rim edge (valence 1 or on a boundary, not fixed)"
          << "  free-surface | a facet of the model, not a constraint surface"
          << "  wall | a constraint surface the display draws, or a fixed edge";
    lines << "Events (id | description)";
    for (const auto &e : events())
        lines << QString("  %1 | %2%3").arg(e.id, e.description,
                                            e.needsTarget ? QString(" Needs target.") : e.needs.isEmpty() ? QString() : " Needs " + e.needs + ".");
    lines << "Checkers (id | field | description)";
    for (const auto &c : checkers()) lines << QString("  %1 | %2 | %3").arg(c.id, c.where, c.description);
    return lines.join('\n') + '\n';
}

} // namespace Tutorial
