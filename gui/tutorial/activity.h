#pragma once
// Guided tutorials, lesson format version 2 (overlay-coach-plan.md section 3,
// D-251): the activities a step can hold besides the milestone 3-5 ones, a
// guided tour and a quiz, and the card and scrim hints. Pure logic: parsing
// and the quiz checker, no widget and no engine.
#include "tutorial/practice.h"
#include "tutorial/exercise.h"
#include <QJsonObject>
#include <QList>
#include <QString>
#include <QStringList>
#include <functional>
#include <optional>

namespace Tutorial {

// A short explanation attached to a highlighted target.
struct Annotation {
    QString target;     // catalog target id
    QString label;      // a few words, shown on the tag
    QString text;       // one or two sentences, shown on the tag and in the dock
    QString placement;  // "auto" (default), "right", "left", "above", "below"
};

// The kinds a step is presented as. Version 2 steps name one; version 1
// steps get one inferred from their fields (inferKind in lesson.h).
const QStringList &stepKinds();   // read, tour, quiz, blank, action, try, predict, repair, challenge, recap

struct TourStop {
    QString target, title, text;
    QList<Annotation> annotations;
};

struct QuizChoice {
    QString text, feedback;
    bool correct = false;
};
struct QuizRegion {   // hotspot
    QString id, feedback;
    bool correct = false;
};
struct QuizValueFeedback {   // numeric: an expected wrong value and why
    double near = 0, tolerance = 0;
    QString text;
};
struct QuizDef {
    QString type;          // single | multi | numeric | hotspot | blank
    QString question, explanation, units, in = "card";
    QList<QuizChoice> choices;
    double answer = 0, tolerance = 0;
    QList<QuizValueFeedback> valueFeedback;
    QString hotspotTarget;   // the target the regions belong to
    QList<QuizRegion> regions;
    // blank: a sentence or formula with {{blank:ID}} slots, shown in the card
    // with an inline field per slot and judged by the blanks' own checks.
    QString text;
    QList<BlankDef> blanks;
    bool present() const { return !type.isEmpty(); }
};
const QStringList &quizTypes();
const QStringList &quizFields();
const QStringList &quizChoiceFields();
const QStringList &quizRegionFields();
const QStringList &quizFeedbackFields();
const QStringList &tourStopFields();
const QStringList &cardFields();
const QStringList &scrimNames();          // dim, block, none
const QStringList &cardPlacementNames();  // auto, right, below, left, above, inside-tr
const QStringList &hotspotRegionNames();  // contact-line, free-surface, wall

struct CardHints {
    QString placement = "auto";
    int width = 0;   // dp; 0 is the card's default (360)
};

// Parsers. Target ids are checked by the loader, which knows the catalog.
QuizDef parseQuiz(const QJsonObject &, const ErrorFn &error);
CardHints parseCard(const QJsonObject &, const ErrorFn &error);

struct QuizResult {
    bool correct = false;
    QString feedback;   // the explanation when correct, else why not
};
// `chosen` are choice indices (single, multi), `numeric` the learner's text
// (numeric) and `region` the region id a hotspot click hit ("none" for a
// miss).
QuizResult checkQuiz(const QuizDef &, const QList<int> &chosen, const QString &numeric, const QString &region);
// A card blank quiz: empty and invalid answers first, then wrong ones, in
// the order of the slots; `focus` gets the slot to select.
QuizResult checkCardBlanks(const QuizDef &, const QStringList &answers, int *focus = nullptr);
// The text split at its markers: text, blank id, text, blank id, ..., text.
// False (with `why`) when a marker is unknown, repeated, missing or unclosed.
bool splitCardText(const QuizDef &, QStringList *parts, QString *why);

// ---- Try it yourself (overlay-coach-plan.md section 2; Task 12) -----------

// One thing a try step checks. A value criterion reads `value`, an expression
// over published values (protocol v1 state), and compares it with `equals`
// within `tolerance`, or with a bound (`below`, `above`); with `text` it
// compares a string value (a Design document value) instead. An event
// criterion passes when the outcome `event` was seen during the step, for a
// command matching `command` when given. `wrong` is shown when it fails,
// with {value} replaced by the measured value.
struct Criterion {
    QString label;
    QString value;          // expression over value paths, or a design: path
    QString text;           // for string criteria: the expected text
    double equals = 0, tolerance = 0;
    std::optional<double> below, above;   // bounds instead of equals
    QString event, command; // event criterion: an outcome seen during the step, command regex
    QString source, wrong;  // reference note; wrong text with {value}
    bool numeric() const { return !value.isEmpty() && text.isEmpty() && !hasText; }
    bool hasText = false;   // "text" was given (it may be empty)
};
struct TryDef {
    QString goal;
    QList<Criterion> criteria;
    QString checkpoint;     // a lesson checkpoint name; Retry reopens a fresh copy of it
    bool present() const { return !criteria.isEmpty(); }
};
struct CriterionResult {
    enum State { Pass, Fail, CouldNotCheck } state = CouldNotCheck;
    QString measured, message;
};
// Reads one value path: "total_energy", "bodies[1].volume",
// "parameters[aa].value", "design:parameters.AR". Empty optional when the
// value is not published (or not current); `why` then explains it.
using ValueSource = std::function<std::optional<QString>(const QString &path)>;
using MissingReason = std::function<QString(const QString &path)>;
// Each seen outcome is "event\tcommand" (the command the learner sent).
CriterionResult evaluate(const Criterion &, const ValueSource &, const QStringList &seenEvents,
                         const MissingReason &why = {});
// The expression grammar: numbers, value paths, + - * / ^ (right
// associative), unary minus, parentheses and sqrt(...). Nothing else: the
// result is display arithmetic on the engine's own numbers (D-003).
std::optional<double> evaluateExpression(const QString &expr, const ValueSource &, QString *error,
                                         const MissingReason &why = {});
// Syntax only (the loader): every path is answered with 1.
bool validExpression(const QString &expr, QString *error);
QStringList expressionPaths(const QString &expr);   // the value paths it reads
// A published-state source: "design:" paths go to `design`; a body volume
// the state marks not current (volumes_current false) is not available.
ValueSource publishedSource(const QJsonObject &state, const ValueSource &design);
MissingReason publishedReason(const QJsonObject &state);
QString designMissing(const QString &path);   // why a design: path has no value

// D-297 Task 5: live values in lesson text. {value:EXPRESSION} shows a value
// when the text is drawn: the engine's own text for a single path, the result
// for an expression. {value:EXPRESSION|DIGITS} rounds to that many significant
// digits (1 to 15). A value that cannot be read becomes "not available".
QString fillValues(const QString &text, const std::function<std::optional<QString>(const QString &path)> &read);
bool hasValues(const QString &text);
bool validValues(const QString &text, QString *error);   // the loader's check of every marker

TryDef parseTry(const QJsonObject &, const ErrorFn &error);
const QStringList &tryFields();
const QStringList &criterionFields();

} // namespace Tutorial
