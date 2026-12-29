#pragma once
// Guided tutorials (planning/gui/tutorial-preview/tutorial-system-plan.md,
// milestone 2): the lesson file format, its loader and its validator.
//
// A lesson is versioned UTF-8 JSON. Its ordered `modules` list names steps or
// multi-step modules from the lesson's own `library`, or from another module
// file referenced relative to the declaring file ("shared/evolve.json#id").
// Loading expands every reference into an ordered list of step instances and
// validates it once against the target and event catalog, so the player never
// meets an unknown target or event mid-lesson. Every diagnostic names the
// file, the module, the step and the field.
//
// This is pure logic: no widget, no engine. Lesson metadata is declarative; a
// lesson starts engine activity only through an explicit learner operation.
#include "tutorial/exercise.h"
#include "tutorial/practice.h"
#include "tutorial/activity.h"
#include <QByteArray>
#include <QHash>
#include <QJsonObject>
#include <QList>
#include <QString>
#include <QStringList>
#include <functional>

namespace Help {
struct Entry;
const Entry *find(const QString &id);
}

namespace Tutorial {

// The newest format this build reads. Version 2 (D-251) is additive: every
// version 1 file still loads, and a version 1 file that uses a version 2
// field is refused with the field named. Version 3 (D-297) adds the Learn
// metadata the same way.
constexpr int FormatVersion = 3;

// D-297 Task 23: a skip_if and the steps it covers. Every step of a group has
// the group's scope under the same id; a step's own scope has the step's id.
struct SkipScope {
    QString id;
    QStringList skills;
};

struct Step {
    QString instanceId;   // unique in the lesson: the module path, e.g. "evolve.tour/step"
    QString moduleId;     // the library id the step came from
    QString source;       // the file that declared it
    QString workspace;    // "Evolve", "Editor", "Design" or empty (any)
    QString title, text;
    QString target;       // the primary target (catalog id), may be empty
    QString complete;     // catalog event id; "continue" for a reading step
    QStringList hints;    // progressive help, conceptual first
    QString solution;     // optional worked answer, shown on request
    QString success;      // optional explanation shown when the step completes
    bool requiresModel = false;   // an action step needs a loaded live model
    QList<Annotation> annotations;
    Exercise exercise;    // milestone 3: an Editor fill-in exercise (complete: "exercise.passed")
    // Milestone 5: independent practice and progressive help.
    PredictDef predict;       // "Predict, run, explain" (complete: "prediction.explained")
    ChallengeDef challenge;   // an independent challenge, no tags (complete: "challenge.completed")
    QString manual;           // a local manual page and anchor, "commands.htm#refine"
    QString manualLabel;      // the link's text; the page name when empty
    // Format version 2 (D-251): how the step is presented, a tour's stops, a
    // quiz, the card's placement hints and the scrim policy (dim, block,
    // none; empty for the player's default). A version 1 step's kind is
    // inferred from its fields.
    QString kind;
    QList<TourStop> stops;
    QuizDef quiz;
    CardHints card;
    QString scrim;
    TryDef tryIt;     // a try step's goal, criteria and checkpoint (kind "try")
    // D-258 Task 17: an optional hint ladder an attached agent should prefer
    // (tutorial_state returns it); never shown to the learner directly.
    QStringList agentHints;
    // Format version 3 (D-297): the skill completing this step shows, and the
    // skills that let the player offer to skip it (its groups' first).
    QString skill;
    QList<SkipScope> skips;   // outermost group first, the step's own last
    // An answer step's Show solution reveals the answer (recap "revealed").
    bool answerStep() const { return exercise.present() || predict.present() || quiz.present(); }
};

struct Diagnostic {
    QString file, module, step, field, message;
    QString text() const;
};

// Version 3: the error a fix guide answers.
struct OfferOn {
    QString source, match;   // one of offerSources(); a regular expression
};

struct Lesson {
    int formatVersion = 0;
    QString id, title, summary, objective, requires_, result;
    QString path;            // the lesson file
    QString contentVersion;  // SHA-256 over every file the lesson read
    QString practiceModel;   // optional datafile copied for the learner (absolute)
    QString practiceDesign;  // milestone 4: optional fluid design copied and opened in Design (absolute)
    QStringList practiceFiles;   // optional sample files copied beside the practice files (relative)
    // Format version 2: named fixtures a try step's Retry reopens a fresh copy
    // of, by name (absolute paths, checked like practice.model).
    QHash<QString, QString> checkpoints;
    // Format version 3 (D-297): Learn metadata, all optional.
    QString category, group, icon, level;
    int minutes = 0;         // 0: not stated
    QStringList skills, tools, problems, prerequisites;
    QStringList runsOn{QStringLiteral("practice")};
    QList<OfferOn> offerOn;
    QList<Step> steps;
    QStringList files;       // every file read, lesson first
    bool valid() const { return formatVersion >= 1 && formatVersion <= FormatVersion && !steps.isEmpty(); }
    int indexOf(const QString &instanceId) const;
    // D-297 Task 22: what `own` in runs_on means: the Design document for a
    // lesson with a practice design (or no practice file and Design as the first
    // workspace a step names), else the model in Evolve.
    bool onDesign() const;
};

// The stable names a lesson may use. The native player resolves each target
// to a widget or action presentation; the loader only checks the name.
struct TargetInfo {
    QString id, workspace, objectName, label, description;
    QString dock;   // a panel that builds the control only while shown (Show target opens it)
};
struct EventInfo {
    QString id, description;
    bool needsTarget = false;   // the event refers to the step's primary target
    QString needs;              // milestone 5: the step field it needs ("exercise", "predict", "challenge")
};
// Milestone 5: the checks an author can declare, for the catalog view and
// the schema.
struct CheckerInfo {
    QString id, where, description;
};
const QList<TargetInfo> &targets();
const QList<EventInfo> &events();
const QList<CheckerInfo> &checkers();
// The fields the loader accepts, for the schema (schema.cpp) and its test.
const QStringList &lessonFields();
const QStringList &moduleFileFields();
const QStringList &stepFields();
const QStringList &groupFields();
const QStringList &annotationFields();
const QStringList &placementNames();
const QStringList &workspaceNames();
// The version 2 step fields: a version 1 file that uses one is an error.
const QStringList &version2StepFields();
// Likewise the version 3 fields, which a version 1 or 2 file cannot use.
const QStringList &version3LessonFields();
const QStringList &version3StepFields();   // on a step; skip_if also on a group
// The values version 3 fields allow.
const QStringList &categoryNames();
const QStringList &levelNames();
const QStringList &runsOnNames();
const QStringList &offerSources();
const QStringList &offerOnFields();
constexpr int MaxLessonMinutes = 120;
// A version 1 step's kind, from its fields: exercise (blank or repair),
// predict, challenge, continue (read), anything else (action).
QString inferKind(const Step &);
// "commands.htm#refine" or "../gui/user-guide.html#tutorials": a page of the
// local manual (doc/) and an optional anchor.
bool validManualLink(const QString &);
const TargetInfo *findTarget(const QString &id);
// "blank:ID" names a blank of the step's own exercise; empty for any other target.
QString blankTarget(const QString &target);
// Milestone 4: "feature:NAME" names a feature of the open Design document,
// pinned where the Design view draws it; empty for any other target.
QString featureTarget(const QString &target);
// Format version 2 (D-251): targets with a parameter. "design.parameter:NAME"
// is the Properties field editing design parameter NAME, "evolve.inspector:KEY"
// the Inspector row KEY (its caption, a published parameter name or a row
// object name), "editor.line:N" line N of the lesson's practice document.
// True for any of these forms; `workspace` gets its workspace and `problem`
// says what is wrong with a malformed one.
bool parameterisedTarget(const QString &target, QString *workspace = nullptr, QString *problem = nullptr);
QString targetParameter(const QString &target);   // the part after the colon
// D-297: "control:ID" is any control of the help catalog (gui/help/controls.json),
// by its id; empty for any other target. Needs format version 3.
QString controlTarget(const QString &target);
// Looks a catalog id up for the loader; tests supply their own.
using ControlLookup = std::function<const Help::Entry *(const QString &id)>;
const EventInfo *findEvent(const QString &id);
bool knownWorkspace(const QString &);

// Reads a file for the loader. The default reads the file system (and Qt
// resources); tests substitute an in-memory map.
using FileReader = std::function<bool(const QString &path, QByteArray *bytes)>;
FileReader fileSystemReader();
// The file `relative` names in the file `declaring`.
QString resolvePath(const QString &declaring, const QString &relative);

Lesson load(const QString &path, QList<Diagnostic> *diagnostics,
            const FileReader &reader = fileSystemReader(), const ControlLookup &controls = Help::find);

// Splits the preview's "Label · text" tag shorthand.
Annotation tagAnnotation(const QString &tag, const QString &target);

} // namespace Tutorial
