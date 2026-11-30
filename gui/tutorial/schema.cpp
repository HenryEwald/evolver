// Guided tutorials, milestone 5: the lesson schema and catalog listing,
// generated from the loader's catalog and field lists (see schema.h).
#include "tutorial/schema.h"
#include "tutorial/lesson.h"
#include "tutorial/practice.h"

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
    defs.insert("formatVersion", QJsonObject{{"const", FormatVersion}, {"description", "The format this build reads."}});
    defs.insert("target", QJsonObject{
        {"description", "A catalog target (Help > Tutorials > Author catalog), \"blank:ID\" for a blank of the step's "
                        "exercise, or \"feature:NAME\" for a feature of the open design."},
        {"anyOf", QJsonArray{QJsonObject{{"enum", array(targetIds())}},
                             QJsonObject{{"type", "string"}, {"pattern", "^blank:[A-Za-z][A-Za-z0-9_-]*$"}},
                             QJsonObject{{"type", "string"}, {"pattern", "^feature:.+$"}}}}});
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
                                 {"solution", text("The worked answer behind Show solution.")}},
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
                                  {"explanation", text("Shown once the repaired copy loads.")}},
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
    QJsonObject step{
        {"id", text("The step's id inside its module.")},
        {"workspace", QJsonObject{{"enum", array(workspaceNames())}}},
        {"title", nonEmpty("The step's heading.")},
        {"text", nonEmpty("One instruction.")},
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
        {"success", text("Shown after the step completes.")},
        {"feedback", text("Same as success.")},
        {"requires", QJsonObject{{"const", "model"}}},
        {"exercise", ref("exercise")},
        {"manual", ref("manual")},
        {"predict", ref("predict")},
        {"challenge", ref("challenge")}};
    defs.insert("step", object(step, {"title", "text", "complete"}, "One instruction and the event that completes it."));
    defs.insert("group", object({{"title", text("The module's name.")},
                                 {"steps", listOf(QJsonObject{{"anyOf", QJsonArray{ref("moduleRef"), ref("step")}}},
                                                  "Inline steps (each with an id) and module references, in order.", 1)}},
                                {"steps"}, "A module of several steps."));
    defs.insert("library", QJsonObject{{"type", "object"},
                                       {"additionalProperties", QJsonObject{{"oneOf", QJsonArray{ref("step"), ref("group")}}}},
                                       {"description", "Steps and modules by id."}});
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
                                                           {"design", text("A fluid design copied for the learner and opened in Design.")}},
                                                          {}, "Practice fixtures, relative to this file.")},
                                      {"modules", listOf(ref("moduleRef"), "The lesson's modules, in order.", 1)},
                                      {"library", ref("library")}},
                                     {"format_version", "id", "title", "modules"}, "A lesson file."));
    defs.insert("moduleFile", object({{"format_version", ref("formatVersion")},
                                      {"kind", QJsonObject{{"const", "evolver-tutorial-modules"}}},
                                      {"library", ref("library")}},
                                     {"format_version", "kind", "library"}, "A file of shared modules."));
    return {{"$schema", "https://json-schema.org/draft/2020-12/schema"},
            {"$id", "tutorial.schema.json"},
            {"title", "Surface Evolver guided tutorial, format_version 1"},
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
    lines << "Events (id | description)";
    for (const auto &e : events())
        lines << QString("  %1 | %2%3").arg(e.id, e.description,
                                            e.needsTarget ? QString(" Needs target.") : e.needs.isEmpty() ? QString() : " Needs " + e.needs + ".");
    lines << "Checkers (id | field | description)";
    for (const auto &c : checkers()) lines << QString("  %1 | %2 | %3").arg(c.id, c.where, c.description);
    return lines.join('\n') + '\n';
}

} // namespace Tutorial
