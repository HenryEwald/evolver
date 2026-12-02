// Guided tutorials, lesson format version 2: tours, quizzes and card hints
// (see activity.h).
#include "tutorial/activity.h"

#include <QJsonArray>
#include <QSet>
#include <cmath>

namespace Tutorial {

const QStringList &stepKinds()
{
    static const QStringList l = {"read", "tour", "quiz", "blank", "action", "predict", "repair", "challenge", "recap"};
    return l;
}
const QStringList &quizTypes() { static const QStringList l = {"single", "multi", "numeric", "hotspot"}; return l; }
const QStringList &quizFields()
{
    static const QStringList l = {"type", "question", "choices", "answer", "tolerance", "units", "feedback",
                                  "explanation", "in", "target", "regions"};
    return l;
}
const QStringList &quizChoiceFields() { static const QStringList l = {"text", "correct", "feedback"}; return l; }
const QStringList &quizRegionFields() { static const QStringList l = {"id", "correct", "feedback"}; return l; }
const QStringList &quizFeedbackFields() { static const QStringList l = {"value", "tolerance", "text"}; return l; }
const QStringList &tourStopFields() { static const QStringList l = {"target", "title", "text", "annotations"}; return l; }
const QStringList &cardFields() { static const QStringList l = {"placement", "width"}; return l; }
const QStringList &scrimNames() { static const QStringList l = {"dim", "block", "none"}; return l; }
const QStringList &cardPlacementNames()
{
    static const QStringList l = {"auto", "right", "below", "left", "above", "inside-tr"};
    return l;
}
const QStringList &hotspotRegionNames() { static const QStringList l = {"contact-line", "free-surface", "wall"}; return l; }

namespace {
void unknownKeys(const QJsonObject &o, const QStringList &allowed, const QString &prefix, const ErrorFn &error)
{
    for (auto it = o.begin(); it != o.end(); ++it)
        if (!allowed.contains(it.key())) error(prefix + it.key(), "unknown field");
}
} // namespace

QuizDef parseQuiz(const QJsonObject &o, const ErrorFn &error)
{
    QuizDef q;
    unknownKeys(o, quizFields(), "quiz.", error);
    q.type = o.value("type").toString();
    if (!quizTypes().contains(q.type)) {
        error("quiz.type", "must be single, multi, numeric or hotspot");
        if (q.type.isEmpty()) q.type = "single";   // keep a present() quiz so the step's other checks still run
    }
    q.question = o.value("question").toString();
    if (q.question.trimmed().isEmpty()) error("quiz.question", "is required");
    q.explanation = o.value("explanation").toString();
    q.units = o.value("units").toString();
    q.in = o.value("in").toString("card");
    if (q.in != "card" && q.in != "tag") error("quiz.in", "must be \"card\" or \"tag\"");
    if (q.type == "single" || q.type == "multi") {
        const auto choices = o.value("choices");
        if (!choices.isArray() || choices.toArray().size() < 2) error("quiz.choices", "must list at least two choices");
        int n = 0, correct = 0;
        for (const auto c : choices.toArray()) {
            const QString field = QString("quiz.choices[%1]").arg(n++);
            if (!c.isObject()) { error(field, "must be an object"); continue; }
            const auto co = c.toObject();
            unknownKeys(co, quizChoiceFields(), field + ".", error);
            QuizChoice choice;
            choice.text = co.value("text").toString();
            choice.feedback = co.value("feedback").toString();
            choice.correct = co.value("correct").toBool(false);
            if (choice.text.trimmed().isEmpty()) error(field + ".text", "is required");
            correct += choice.correct;
            q.choices << choice;
        }
        if (q.type == "single" && correct != 1) error("quiz.choices", "a single-choice quiz has exactly one correct choice");
        if (q.type == "multi" && correct < 1) error("quiz.choices", "a multiple-choice quiz has at least one correct choice");
    } else if (o.contains("choices")) {
        error("quiz.choices", "only single and multi quizzes have choices");
    }
    if (q.type == "numeric") {
        const auto answer = o.value("answer"), tol = o.value("tolerance");
        if (!answer.isDouble()) error("quiz.answer", "a numeric quiz needs a number");
        if (!tol.isDouble() || !(tol.toDouble() > 0)) error("quiz.tolerance", "a numeric quiz needs a tolerance greater than 0");
        q.answer = answer.toDouble();
        q.tolerance = tol.toDouble();
        int n = 0;
        const auto feedback = o.value("feedback");
        if (!feedback.isUndefined() && !feedback.isArray()) error("quiz.feedback", "must be a list");
        for (const auto f : feedback.toArray()) {
            const QString field = QString("quiz.feedback[%1]").arg(n++);
            if (!f.isObject()) { error(field, "must be an object"); continue; }
            const auto fo = f.toObject();
            unknownKeys(fo, quizFeedbackFields(), field + ".", error);
            QuizValueFeedback v;
            if (!fo.value("value").isDouble()) error(field + ".value", "must be a number");
            v.near = fo.value("value").toDouble();
            v.tolerance = fo.value("tolerance").toDouble(0);
            if (v.tolerance < 0) error(field + ".tolerance", "must be at least 0");
            v.text = fo.value("text").toString();
            if (v.text.trimmed().isEmpty()) error(field + ".text", "is required");
            q.valueFeedback << v;
        }
    } else {
        for (const char *k : {"answer", "tolerance", "units"})
            if (o.contains(k)) error(QString("quiz.") + k, "only a numeric quiz has an answer, tolerance and units");
        if (o.contains("feedback")) error("quiz.feedback", "only a numeric quiz has value feedback; give each choice or region its own");
    }
    if (q.type == "hotspot") {
        q.hotspotTarget = o.value("target").toString();
        if (q.hotspotTarget.isEmpty()) error("quiz.target", "a hotspot quiz names the target its regions belong to");
        const auto regions = o.value("regions");
        if (!regions.isArray() || regions.toArray().isEmpty()) error("quiz.regions", "a hotspot quiz lists at least one region");
        int n = 0, correct = 0;
        QSet<QString> seen;
        for (const auto r : regions.toArray()) {
            const QString field = QString("quiz.regions[%1]").arg(n++);
            if (!r.isObject()) { error(field, "must be an object"); continue; }
            const auto ro = r.toObject();
            unknownKeys(ro, quizRegionFields(), field + ".", error);
            QuizRegion region;
            region.id = ro.value("id").toString();
            region.feedback = ro.value("feedback").toString();
            region.correct = ro.value("correct").toBool(false);
            if (region.id.isEmpty()) error(field + ".id", "is required");
            else if (seen.contains(region.id)) error(field + ".id", "duplicate region \"" + region.id + "\"");
            seen << region.id;
            correct += region.correct;
            q.regions << region;
        }
        if (!q.regions.isEmpty() && correct != 1) error("quiz.regions", "a hotspot quiz has exactly one correct region");
    } else {
        if (o.contains("target")) error("quiz.target", "only a hotspot quiz names a target");
        if (o.contains("regions")) error("quiz.regions", "only a hotspot quiz has regions");
    }
    return q;
}

CardHints parseCard(const QJsonObject &o, const ErrorFn &error)
{
    CardHints c;
    unknownKeys(o, cardFields(), "card.", error);
    c.placement = o.value("placement").toString("auto");
    if (!cardPlacementNames().contains(c.placement))
        error("card.placement", "unknown placement \"" + c.placement + "\" (auto, right, below, left, above or inside-tr)");
    const auto w = o.value("width");
    if (!w.isUndefined()) {
        if (!w.isDouble() || w.toDouble() < 300 || w.toDouble() > 420) error("card.width", "must be a width from 300 to 420");
        else c.width = w.toInt();
    }
    return c;
}

QuizResult checkQuiz(const QuizDef &q, const QList<int> &chosen, const QString &numeric, const QString &region)
{
    QuizResult r;
    auto right = [&] {
        r.correct = true;
        r.feedback = q.explanation;
        return r;
    };
    if (q.type == "single") {
        if (chosen.size() != 1 || chosen[0] < 0 || chosen[0] >= q.choices.size()) {
            r.feedback = "Choose an answer first.";
            return r;
        }
        const auto &c = q.choices[chosen[0]];
        if (c.correct) return right();
        r.feedback = c.feedback.isEmpty() ? QString("That is not it. Try again.") : c.feedback;
        return r;
    }
    if (q.type == "multi") {
        if (chosen.isEmpty()) {
            r.feedback = "Choose at least one answer.";
            return r;
        }
        // The first chosen wrong answer explains itself; otherwise one is missing.
        for (int i : chosen)
            if (i >= 0 && i < q.choices.size() && !q.choices[i].correct) {
                r.feedback = q.choices[i].feedback.isEmpty() ? "\"" + q.choices[i].text + "\" is not right." : q.choices[i].feedback;
                return r;
            }
        for (int i = 0; i < q.choices.size(); ++i)
            if (q.choices[i].correct && !chosen.contains(i)) {
                r.feedback = "Those are right, but another answer is right too.";
                return r;
            }
        return right();
    }
    if (q.type == "numeric") {
        QString text = numeric.trimmed();
        if (!q.units.isEmpty() && text.endsWith(q.units)) text.chop(q.units.size());
        bool ok = false;
        const double x = text.trimmed().toDouble(&ok);
        if (!ok || !std::isfinite(x)) {
            r.feedback = "Enter a number.";
            return r;
        }
        if (std::fabs(x - q.answer) <= q.tolerance) return right();
        // The expected wrong value nearest the learner's, within its tolerance.
        const QuizValueFeedback *best = nullptr;
        for (const auto &v : q.valueFeedback) {
            const double tol = v.tolerance > 0 ? v.tolerance : q.tolerance;
            const double d = std::fabs(x - v.near);
            if (d <= tol && (!best || d < std::fabs(x - best->near))) best = &v;
        }
        r.feedback = best ? best->text : QString("%1 is not it yet. Try again.").arg(text.trimmed());
        return r;
    }
    if (q.type == "hotspot") {
        for (const auto &reg : q.regions)
            if (reg.id == region) {
                if (reg.correct) return right();
                r.feedback = reg.feedback.isEmpty() ? QString("That is not the right place. Try again.") : reg.feedback;
                return r;
            }
        r.feedback = region.isEmpty() || region == "none" ? QString("Click on the model itself.")
                                                          : QString("That is not the right place. Try again.");
        return r;
    }
    r.feedback = "This quiz cannot be checked.";
    return r;
}

} // namespace Tutorial
