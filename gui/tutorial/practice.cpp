// Guided tutorials, milestone 5: prediction, challenge and recap logic (see practice.h).
#include "tutorial/practice.h"

#include <QJsonArray>
#include <QRegularExpression>
#include <QSet>
#include <cmath>

namespace Tutorial {

namespace {

void unknownKeys(const QJsonObject &o, const QSet<QString> &allowed, const QString &prefix, const ErrorFn &error)
{
    for (auto it = o.begin(); it != o.end(); ++it)
        if (!allowed.contains(it.key())) error(prefix + it.key(), "unknown field");
}

// The engine's REAL spellings (protocol.md); "nan" and infinities are not
// comparable, so they make the prediction unreadable.
bool finiteReal(const QString &s, double *v)
{
    bool ok = false;
    *v = s.trimmed().toDouble(&ok);
    return ok && std::isfinite(*v);
}

const QStringList observedEvents = {"engine.stepSucceeded", "engine.runSucceeded", "engine.commandSucceeded"};
const QStringList challengeEvents = {"model.loaded", "engine.refineSucceeded", "engine.stepSucceeded",
                                     "engine.runSucceeded", "engine.commandSucceeded"};

bool iterating(const QString &event)
{
    return event == "engine.stepSucceeded" || event == "engine.runSucceeded";
}

} // namespace

const QStringList &directions()
{
    static const QStringList list = {"decrease", "increase", "unchanged"};
    return list;
}

QString directionText(const QString &d)
{
    if (d == "decrease") return "decreases";
    if (d == "increase") return "increases";
    if (d == "unchanged") return "stays the same";
    return d;
}

PredictDef parsePredict(const QJsonObject &o, const ErrorFn &error)
{
    PredictDef p;
    unknownKeys(o, {"value", "label", "question", "choices", "tolerance", "digits", "run", "explain", "discussion", "retry"}, "predict.", error);
    p.value = o.value("value").toString("total_energy");
    if (p.value.trimmed().isEmpty()) error("predict.value", "must name a published state value, e.g. total_energy");
    p.label = o.value("label").toString(p.value == "total_energy" ? QString("Total energy") : p.value);
    p.question = o.value("question").toString();
    if (p.question.trimmed().isEmpty()) error("predict.question", "is required");
    const auto choices = o.value("choices");
    if (choices.isUndefined()) p.choices = directions();
    else if (!choices.isArray() || choices.toArray().size() < 2)
        error("predict.choices", "must list at least two of \"decrease\", \"increase\" and \"unchanged\"");
    int n = 0;
    for (const auto c : choices.toArray()) {
        const QString field = QString("predict.choices[%1]").arg(n++);
        if (!directions().contains(c.toString())) error(field, "unknown direction \"" + c.toString() + "\" (decrease, increase or unchanged)");
        else if (p.choices.contains(c.toString())) error(field, "duplicate direction \"" + c.toString() + "\"");
        else p.choices << c.toString();
    }
    const auto tol = o.value("tolerance");
    if (!tol.isUndefined() && (!tol.isDouble() || tol.toDouble() < 0))
        error("predict.tolerance", "must be a number of at least 0 (absolute, in the value's units)");
    p.tolerance = tol.toDouble(0);
    const auto digits = o.value("digits");
    p.digits = digits.toInt(0);
    if (!digits.isUndefined() && (!digits.isDouble() || digits.toDouble() != p.digits || p.digits < 1 || p.digits > 15))
        error("predict.digits", "must be a whole number from 1 to 15 (significant digits)");
    else if (p.digits && !tol.isUndefined()) error("predict.digits", "use either digits or tolerance");
    p.run = o.value("run").toString("engine.runSucceeded");
    if (!observedEvents.contains(p.run))
        error("predict.run", "must be engine.runSucceeded, engine.stepSucceeded or engine.commandSucceeded");
    const auto explain = o.value("explain");
    if (!explain.isObject()) error("predict.explain", "is required: an explanation for each direction the run can show");
    const auto eo = explain.toObject();
    for (auto it = eo.begin(); it != eo.end(); ++it) {
        if (!directions().contains(it.key())) error("predict.explain." + it.key(), "unknown direction");
        else if (!it.value().isString() || it.value().toString().trimmed().isEmpty())
            error("predict.explain." + it.key(), "must be a non-empty string");
        else p.explain.insert(it.key(), it.value().toString());
    }
    if (explain.isObject() && p.explain.isEmpty()) error("predict.explain", "must explain at least one direction");
    p.retry = o.value("retry").toString("fresh");
    if (p.retry != "fresh" && p.retry != "same") error("predict.retry", "must be \"fresh\" or \"same\"");
    p.discussion = o.value("discussion").toString();
    if (p.discussion.trimmed().isEmpty()) error("predict.discussion", "is required: what to think about after a wrong prediction");
    return p;
}

PredictionResult judgePrediction(const PredictDef &p, const QString &predicted, const QString &before, const QString &after)
{
    PredictionResult r;
    double b = 0, a = 0;
    if (before.isNull() || after.isNull() || !finiteReal(before, &b) || !finiteReal(after, &a)) {
        r.message = "Could not compare: the engine did not publish a numeric " + p.label + " both before and after the run ("
                    + (before.isNull() ? QString("none") : before) + ", " + (after.isNull() ? QString("none") : after)
                    + "). Your prediction is kept; run again.";
        return r;
    }
    r.delta = a - b;
    // Digits follow the size of the value, so they also fit a learner's own model.
    const double tolerance = p.digits && b != 0 ? 0.5 * std::pow(10.0, std::floor(std::log10(std::abs(b))) - p.digits + 1) : p.tolerance;
    r.observed = std::abs(r.delta) <= tolerance ? "unchanged" : r.delta < 0 ? "decrease" : "increase";
    const QString change = r.observed == "unchanged"
                               ? QString("it stayed the same")
                               : QString("it %1 by %2").arg(r.observed == "decrease" ? "decreased" : "increased")
                                     .arg(QString::number(std::abs(r.delta), 'g', 6));
    QString text = QString("Before the run %1 was %2; after it, %3: %4. You predicted it %5.")
                       .arg(p.label, before, after, change, directionText(predicted));
    if (predicted == r.observed) {
        r.outcome = PredictionResult::Outcome::Correct;
        text += " That matches.";
        if (p.explain.contains(r.observed)) text += " " + p.explain.value(r.observed);
    } else {
        r.outcome = PredictionResult::Outcome::Wrong;
        text += " That does not match. " + p.discussion;
    }
    r.message = text;
    return r;
}

QString challengeLabel(const QString &event, int iterations)
{
    if (event == "model.loaded") return "Load the model";
    if (event == "engine.refineSucceeded") return "Refine the mesh";
    if (iterations > 0) return QString("Run %1 iterations").arg(iterations);
    if (event == "engine.stepSucceeded") return "Take one step";
    if (event == "engine.runSucceeded") return "Run";
    return "Send a command";
}

ChallengeDef parseChallenge(const QJsonObject &o, const ErrorFn &error)
{
    ChallengeDef c;
    unknownKeys(o, {"operations"}, "challenge.", error);
    const auto ops = o.value("operations");
    if (!ops.isArray() || ops.toArray().isEmpty()) {
        error("challenge.operations", "must be a non-empty list of operations to observe");
        return c;
    }
    int n = 0;
    for (const auto item : ops.toArray()) {
        const QString field = QString("challenge.operations[%1]").arg(n++);
        ChallengeOp op;
        if (item.isString()) op.event = item.toString();
        else if (item.isObject()) {
            const auto io = item.toObject();
            unknownKeys(io, {"event", "iterations", "label"}, field + ".", error);
            op.event = io.value("event").toString();
            op.label = io.value("label").toString();
            const auto it = io.value("iterations");
            if (!it.isUndefined()) {
                if (!it.isDouble() || it.toDouble() < 1 || it.toDouble() != std::floor(it.toDouble()))
                    error(field + ".iterations", "must be a whole number of at least 1");
                else if (!iterating(op.event))
                    error(field + ".iterations", "only engine.stepSucceeded and engine.runSucceeded count iterations");
                op.iterations = it.toInt();
            }
        } else {
            error(field, "must be an event name or {\"event\": ..., \"iterations\": ..., \"label\": ...}");
            continue;
        }
        if (!challengeEvents.contains(op.event))
            error(field + ".event", "unknown challenge operation \"" + op.event
                                        + "\" (model.loaded, engine.refineSucceeded, engine.stepSucceeded, engine.runSucceeded or engine.commandSucceeded)");
        if (op.label.isEmpty()) op.label = challengeLabel(op.event, op.iterations);
        c.operations << op;
    }
    return c;
}

bool challengeDone(const ChallengeDef &c, const ChallengeProgress &p)
{
    return c.present() && p.done >= c.operations.size();
}

QString advanceChallenge(const ChallengeDef &c, ChallengeProgress &p, const Observed &o)
{
    if (!c.present() || challengeDone(c, p)) return QString();
    const auto &ops = c.operations;
    auto next = [&] { return p.done < ops.size() ? "Next: " + ops[p.done].label + "." : QString("All done."); };
    // A model load starts the sequence afresh.
    if (o.event == "model.loaded") {
        const bool first = ops[0].event == "model.loaded";
        const bool moved = p.done != (first ? 1 : 0) || p.iterations != 0;
        p = {first ? 1 : 0, 0};
        return first ? "A fresh model is loaded. " + next()
                     : (moved ? "A model load starts the challenge again. " + next() : QString());
    }
    const auto &want = ops[p.done];
    if (want.iterations > 0 && iterating(want.event) && iterating(o.event)) {
        p.iterations += qMax(1, o.iterations);
        if (p.iterations < want.iterations)
            return QString("%1 of %2 iterations. ").arg(p.iterations).arg(want.iterations) + next();
        p = {p.done + 1, 0};
        return want.label + ": done. " + next();
    }
    if (o.event == want.event) {
        p = {p.done + 1, 0};
        return want.label + ": done. " + next();
    }
    // A required operation out of order (a second refine) breaks the sequence.
    for (const auto &op : ops)
        if (op.event == o.event || (iterating(op.event) && iterating(o.event) && op.iterations > 0)) {
            QStringList all;
            for (const auto &k : ops) all << k.label;
            p = {0, 0};
            return "That operation came out of order. The challenge asks for, in order: " + all.join("; ")
                   + ". Start again with: " + ops[0].label + ".";
        }
    return QString();
}

Observed classifyCommand(const QString &origin, const QString &command)
{
    static const QRegularExpression go("^\\s*(?:go|'g'|g)(?:\\s+([0-9]+))?\\s*;?\\s*$");
    static const QRegularExpression refine("^\\s*(?:'r'|r|refine)\\s*;?\\s*$");
    Observed o;
    if (origin.contains("startup prompt") || command.trimmed().startsWith("load ")) { o.event = "model.loaded"; return o; }
    if (origin == "Refine" || refine.match(command).hasMatch()) { o.event = "engine.refineSucceeded"; return o; }
    const auto m = go.match(command);
    if (origin == "Step" || origin == "Run" || m.hasMatch()) {
        const int n = m.hasMatch() && m.capturedLength(1) > 0 ? m.captured(1).toInt() : 1;
        o.iterations = qMax(1, n);
        o.event = origin == "Step" || o.iterations == 1 ? "engine.stepSucceeded" : "engine.runSucceeded";
        return o;
    }
    o.event = "engine.commandSucceeded";
    return o;
}

bool isStepCommand(const QString &origin, const QString &command)
{
    static const QRegularExpression one("^\\s*(go\\s+1|'g'(\\s+1)?)\\s*;?\\s*$");
    return origin == "Step" || one.match(command).hasMatch();
}
bool isRunCommand(const QString &origin, const QString &command)
{
    static const QRegularExpression many("^\\s*(go|'g')\\s+([0-9]+)\\s*;?\\s*$");
    const auto m = many.match(command);
    return origin == "Run" || (m.hasMatch() && m.captured(2).toInt() > 1);
}
bool isLoadCommand(const QString &origin, const QString &command)
{
    return origin.contains("startup prompt") || command.trimmed().startsWith("load ");
}

QStringList outcomesOf(const QString &command)
{
    QStringList list{"engine.commandSucceeded\t" + command};
    if (isStepCommand(QString(), command)) list << "engine.stepSucceeded\t" + command;
    if (isRunCommand(QString(), command)) list << "engine.runSucceeded\t" + command;
    if (isLoadCommand(QString(), command)) list << "model.loaded\t" + command;
    if (classifyCommand(QString(), command).event == "engine.refineSucceeded") list << "engine.refineSucceeded\t" + command;
    return list;
}

Assistance classify(const StepHelp &h, bool answerStep)
{
    if (h.solution) return answerStep ? Assistance::Revealed : Assistance::Solution;
    if (h.manual) return Assistance::Manual;
    if (h.hints > 0) return Assistance::Hint;
    if (h.legacy || h.shown) return Assistance::Help;
    return Assistance::Independent;
}

QString assistanceText(Assistance a)
{
    switch (a) {
    case Assistance::Independent: return "independently";
    case Assistance::Hint: return "with a hint";
    case Assistance::Manual: return "with the manual";
    case Assistance::Solution: return "with the solution";
    case Assistance::Revealed: return "with the answer revealed";
    case Assistance::Help: return "with help";
    }
    return QString();
}

} // namespace Tutorial
