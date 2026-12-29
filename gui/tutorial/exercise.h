#pragma once
// Guided tutorials, milestone 3 (tutorial-system-plan.md, "Editor exercise
// design"): fill-in-the-code exercises in an ordinary Editor practice copy.
//
// A fixture template marks each blank with `{{blank:ID}}`. Instantiating the
// template removes every marker, so the practice copy is plain Evolver source
// with an empty slot at each blank; the slot's byte range (UTF-8, as
// Scintilla counts) is tracked outside the text. Prompts, answer keys and
// feedback live in the lesson, never in the source.
//
// Checking is two-stage. Local checks judge vocabulary: an integer or an
// accepted spelling, with each checker's own whitespace and case rule. Engine
// checks judge behaviour: the exercise's text is loaded in a disposable
// engine (Authoring::DisposableValidation, the Editor's preview route) and a
// published state value is compared with a target and a stated tolerance.
// The engine stays the numerical authority (D-003); this file only compares
// the decimal string the engine published.
//
// This is pure logic: no widget, no engine.
#include <QByteArray>
#include <QJsonArray>
#include <QJsonObject>
#include <QList>
#include <QString>
#include <QStringList>
#include <functional>

namespace Tutorial {

struct AnswerCheck {
    QString type;            // "integer", "token" or "engine"
    QStringList accept;      // integer: accepted integers; token: accepted spellings
    bool caseSensitive = true;
    QString whitespace = "trim";   // "trim", "collapse", "ignore" or "exact"
};

struct AnswerFeedback {
    QString answer;          // compared after the check's normalisation
    QString text;
};

struct BlankDef {
    QString id, label;
    AnswerCheck check;
    QList<AnswerFeedback> feedback;   // explanations for expected wrong answers
    QString explanation;              // shown once the exercise passes
    QString solution;                 // the worked answer behind Show solution
    QStringList choices;              // format version 2: offered in a drop-down in the slot
};

// A behavioural check on the disposable engine's published state.
struct EngineCheck {
    QString value;           // a path into state values, e.g. "bodies[1].target_volume"
    double equals = 0;
    double tolerance = 0;    // absolute, in the value's own units
    QString blank;           // the blank this check judges (focus on failure); may be empty
    QString wrong;           // shown when the value differs; "{value}" is the engine's string
};

// Milestone 4: one literal edit that turns source into a template. `find` is a
// multi-line regular expression that must match exactly once; the match is
// replaced by `replace`, which may carry `{{blank:ID}}` markers.
struct TemplateEdit {
    QString find, replace;
};

// Milestone 5: "Diagnose and repair". The practice copy is the fixture as it
// is, with an authored fault; the learner edits freely, and the check loads
// the text in the disposable engine. `problem` is a regular expression that
// picks the relevant Problems entry to offer (the Editor's own list).
struct RepairDef {
    QString problem;         // matched against Problems messages, case-insensitive
    QString explanation;     // shown once the repaired copy loads
    QString solved;          // the file without the fault, for the maker's check; the learner never sees it
    bool present() const { return !problem.isEmpty(); }
};

struct Exercise {
    QString document;        // the template, absolute (or a Qt resource); "detached" for fromDetached
    bool fromDetached = false;   // milestone 4: the template is the source an earlier Detach opened
    QList<TemplateEdit> edits;   // applied to the template text before its markers are read
    QList<BlankDef> blanks;  // in lesson order
    QList<EngineCheck> engine;
    QString explanation;     // shown once the exercise passes
    RepairDef repair;        // milestone 5: a repair exercise has no blanks
    bool present() const { return !document.isEmpty(); }
    int indexOf(const QString &blankId) const;
    bool needsEngine() const { return !engine.isEmpty() || repair.present(); }
};

// Parses a list of blank definitions (an exercise's, or a card blank quiz's
// in format version 2); `prefix` names the list in messages.
QList<BlankDef> parseBlanks(const QJsonArray &blanks, const QString &prefix,
                            const std::function<void(const QString &field, const QString &message)> &error);

// The fields parseExercise accepts, for the schema and its test.
const QStringList &exerciseFields();
const QStringList &blankFields();
const QStringList &checkFields();
const QStringList &feedbackFields();
const QStringList &engineCheckFields();
const QStringList &editFields();
const QStringList &repairFields();
const QStringList &whitespaceRules();

// Parses a step's "exercise" object; `error(field, message)` reports problems
// and the template is resolved relative to `declaring`.
Exercise parseExercise(const QJsonObject &, const QString &declaring,
                       const std::function<void(const QString &field, const QString &message)> &error);

// Applies `edits` in order. False (with `why`) when a pattern is invalid or
// does not match exactly once, so a changed source is refused, not guessed at.
bool applyEdits(const QByteArray &input, const QList<TemplateEdit> &edits, QByteArray *output, QString *why);

// A blank's place in a practice copy, in UTF-8 bytes of the whole document.
struct BlankRange {
    qint64 begin = 0, end = 0;
    bool lost = false;       // an edit removed the text around it
};

// Removes every `{{blank:ID}}` marker. `ranges` follows `exercise.blanks`;
// false (with `why`) when a marker is unknown, missing, repeated or unclosed.
bool instantiate(const QByteArray &templateUtf8, const Exercise &, QByteArray *source,
                 QList<BlankRange> *ranges, QString *why);

// Keeps the ranges in step with one document change (Scintilla's
// SC_MOD_INSERTTEXT or SC_MOD_DELETETEXT at `position`, `length` bytes).
// An insertion at a blank's edge or inside it widens the blank, so typing
// into an empty slot fills it. A deletion that removes the text on both sides
// of a blank loses it; the blank cannot be checked until it is restored.
void applyInsert(QList<BlankRange> &, qint64 position, qint64 length);
void applyDelete(QList<BlankRange> &, qint64 position, qint64 length);

enum class Verdict { Empty, Invalid, Wrong, Correct, Engine };

// The local judgement of one answer. `message` is the feedback to show.
Verdict judge(const BlankDef &, const QString &answer, QString *message);
QString normalise(const AnswerCheck &, const QString &answer);

struct CheckReport {
    enum class Outcome { Incomplete, TryAgain, NeedsEngine, Correct, CouldNotCheck };
    Outcome outcome = Outcome::CouldNotCheck;
    int focus = -1;          // index into exercise.blanks to select, or -1
    QString message;
};

// The first stage: lost, empty or invalid blanks first (the earliest in the
// document), then wrong answers, then the engine stage when it has checks.
CheckReport checkLocal(const Exercise &, const QStringList &answers, const QList<BlankRange> &ranges);

// The second stage, from a disposable engine's outcome. `infrastructure` is
// true when the check could not run (no engine, a timeout), as opposed to
// the engine rejecting the learner's source.
struct EngineRun {
    bool accepted = false, infrastructure = false;
    QString failure, firstError;
    QJsonObject state;
};
CheckReport checkEngine(const Exercise &, const EngineRun &);

// Reads a published value: "space_dimension", "counts.facets",
// "bodies[1].target_volume" (the list entry whose ordinal, id or name is 1),
// "parameters[radius].value". Null QString when absent.
QString stateValue(const QJsonObject &values, const QString &path);

} // namespace Tutorial
