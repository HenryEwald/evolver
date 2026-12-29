#pragma once
// Guided tutorials, milestone 5 (tutorial-system-plan.md, "Teaching
// activities"): independent practice. Pure logic, no widget and no engine.
//
// - Predict, run, explain: a step records the learner's prediction of how a
//   published value changes, observes the run the learner sends, and compares
//   the published values before and after it. The engine stays the numerical
//   authority (D-003): both values are the decimal strings of state snapshots,
//   never a `print` or `recalc` the tutorial sent.
// - Independent challenge: a step lists the operations to observe, in order,
//   with no target outline and no tags; each successful operation the learner
//   sends advances it.
// - Recap: each step is classed as done independently, with a hint, with the
//   manual, with the solution or with the answer revealed.
#include <QHash>
#include <QJsonObject>
#include <QList>
#include <QString>
#include <QStringList>
#include <functional>

namespace Tutorial {

using ErrorFn = std::function<void(const QString &field, const QString &message)>;

// ---- Predict, run, explain -------------------------------------------------

// The directions a prediction may name.
const QStringList &directions();          // "decrease", "increase", "unchanged"
QString directionText(const QString &);   // "decreases", "increases", "stays the same"

struct PredictDef {
    QString value = "total_energy";   // a published state value (stateValue path)
    QString label;                    // how the dock names it, e.g. "Total energy"
    QString question;                 // asked above the choices
    QStringList choices;              // directions offered, in order
    double tolerance = 0;             // |after - before| <= tolerance counts as unchanged
    int digits = 0;                   // or half a unit in this significant digit of the value before
    QString run;                      // the observed operation: an engine.* event
    QHash<QString, QString> explain;  // by observed direction: why it moved that way
    QString discussion;               // shown after a wrong prediction, before the retry
    // A run changes the model, so a retry normally starts again from a fresh
    // practice copy ("fresh", the learner's explicit Predict again); "same"
    // keeps the current model, for a step whose result does not depend on it.
    QString retry = "fresh";
    bool present() const { return !run.isEmpty(); }
};

// Parses a step's "predict" object.
PredictDef parsePredict(const QJsonObject &, const ErrorFn &error);

struct PredictionResult {
    enum class Outcome { Correct, Wrong, CouldNotRead } outcome = Outcome::CouldNotRead;
    QString observed;                 // the direction the values show
    double delta = 0;                 // after - before
    QString message;                  // the comparison and explanation for the dock
};

// Compares the published values from before and after the learner's run
// with the learner's prediction. `before` and `after` are the engine's own
// strings (protocol.md REAL format); null when the value was not published.
PredictionResult judgePrediction(const PredictDef &, const QString &predicted,
                                 const QString &before, const QString &after);

// ---- Independent challenge -------------------------------------------------

struct ChallengeOp {
    QString event;        // model.loaded, engine.refineSucceeded, engine.stepSucceeded, engine.runSucceeded, engine.commandSucceeded
    int iterations = 0;   // for Step and Run: iterations to accumulate (0: one operation)
    QString label;        // "Load a fresh cube"
};

struct ChallengeDef {
    QList<ChallengeOp> operations;
    bool present() const { return !operations.isEmpty(); }
};

// What the card calls an operation that has no label of its own.
QString challengeLabel(const QString &event, int iterations);
ChallengeDef parseChallenge(const QJsonObject &, const ErrorFn &error);

struct ChallengeProgress {
    int done = 0;          // operations completed, in order
    int iterations = 0;    // accumulated towards operations[done]
};

// One successful operation the learner sent.
struct Observed {
    QString event;         // the most specific event of the command (see classifyCommand)
    int iterations = 0;    // for Step and Run
};

// Advances `progress` with one observed operation and returns a note for the
// dock (empty when nothing changed). A model load restarts the sequence; a
// required operation out of order (a second refine) resets it with the
// reason; an operation the challenge does not name is ignored.
QString advanceChallenge(const ChallengeDef &, ChallengeProgress &, const Observed &);
bool challengeDone(const ChallengeDef &, const ChallengeProgress &);

// The operation a successful command was: model.loaded, engine.refineSucceeded,
// engine.stepSucceeded, engine.runSucceeded or engine.commandSucceeded, with
// its iteration count. `origin` is the dispatch origin ("Step", "Run",
// "Refine", "console", ...).
Observed classifyCommand(const QString &origin, const QString &command);

// Toolbar, menu and keyboard equivalents of Step and Run count, as does the
// console's own spelling of the same registry command (actions.cpp evolve.go).
bool isStepCommand(const QString &origin, const QString &command);
bool isRunCommand(const QString &origin, const QString &command);
bool isLoadCommand(const QString &origin, const QString &command);
// The outcomes a finished command counts as in a try step, each "event\tcommand".
QStringList outcomesOf(const QString &command);

// ---- Recap -----------------------------------------------------------------

// The help a learner used on one step.
struct StepHelp {
    int hints = 0;
    bool manual = false;     // opened the step's manual link
    bool solution = false;   // Show solution / Reveal answer
    int retries = 0;         // wrong predictions or failed checks before success
    bool legacy = false;     // restored from a record that only said "assisted"
    int attempts = 0;        // format version 2: quiz answers checked (not help)
    bool shown = false;      // format version 2: Show me (rings the control, types the command)
};

enum class Assistance { Independent, Hint, Manual, Solution, Revealed, Help };

// The strongest help used. On an answer step (an exercise or a prediction),
// Show solution reveals the answer, so it is Revealed rather than Solution.
Assistance classify(const StepHelp &, bool answerStep);
QString assistanceText(Assistance);   // "independently", "with a hint", ...

} // namespace Tutorial
