// Guided tutorials, lesson format version 2: tours, quizzes and card hints
// (see activity.h).
#include "tutorial/activity.h"

#include <QJsonArray>
#include <QRegularExpression>
#include <QSet>
#include <cmath>

namespace Tutorial {

const QStringList &stepKinds()
{
    static const QStringList l = {"read", "tour", "quiz", "blank", "action", "predict", "repair", "challenge", "recap"};
    return l;
}
const QStringList &quizTypes() { static const QStringList l = {"single", "multi", "numeric", "hotspot", "blank"}; return l; }
const QStringList &quizFields()
{
    static const QStringList l = {"type", "question", "choices", "answer", "tolerance", "units", "feedback",
                                  "explanation", "in", "target", "regions", "text", "blanks"};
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
        error("quiz.type", "must be single, multi, numeric, hotspot or blank");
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
    if (q.type == "blank") {
        q.text = o.value("text").toString();
        q.blanks = parseBlanks(o.value("blanks").toArray(), "quiz.blanks", error);
        if (!o.value("blanks").isArray() || q.blanks.isEmpty()) error("quiz.blanks", "a card blank quiz lists its blanks");
        for (const auto &b : q.blanks)
            if (b.check.type == "engine") error("quiz.blanks", "blank \"" + b.id + "\": a card blank has no engine check; use integer or token");
        QStringList parts;
        QString why;
        if (q.text.trimmed().isEmpty()) error("quiz.text", "a card blank quiz has text with {{blank:ID}} slots");
        else if (!splitCardText(q, &parts, &why)) error("quiz.text", why);
    } else {
        if (o.contains("text")) error("quiz.text", "only a card blank quiz has text with slots");
        if (o.contains("blanks")) error("quiz.blanks", "only a card blank quiz has blanks");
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

bool splitCardText(const QuizDef &q, QStringList *parts, QString *why)
{
    static const QRegularExpression marker("\\{\\{blank:([A-Za-z][A-Za-z0-9_-]*)\\}\\}");
    QStringList out, seen;
    int at = 0;
    for (auto it = marker.globalMatch(q.text); it.hasNext();) {
        const auto m = it.next();
        const QString id = m.captured(1);
        bool known = false;
        for (const auto &b : q.blanks) known |= b.id == id;
        if (!known) { if (why) *why = "unknown blank \"" + id + "\" in the text"; return false; }
        if (seen.contains(id)) { if (why) *why = "blank \"" + id + "\" appears twice in the text"; return false; }
        seen << id;
        out << q.text.mid(at, m.capturedStart() - at) << id;
        at = m.capturedEnd();
    }
    out << q.text.mid(at);
    if (out.last().contains("{{")) { if (why) *why = "a marker in the text is not closed"; return false; }
    for (const auto &b : q.blanks)
        if (!seen.contains(b.id)) { if (why) *why = "blank \"" + b.id + "\" has no {{blank:" + b.id + "}} in the text"; return false; }
    if (parts) *parts = out;
    return true;
}

QuizResult checkCardBlanks(const QuizDef &q, const QStringList &answers, int *focus)
{
    QuizResult r;
    if (focus) *focus = -1;
    // The slots in text order.
    QStringList parts;
    splitCardText(q, &parts, nullptr);
    QList<int> order;
    for (int k = 1; k < parts.size(); k += 2)
        for (int i = 0; i < q.blanks.size(); ++i)
            if (q.blanks[i].id == parts[k]) order << i;
    for (int pass = 0; pass < 2; ++pass)
        for (int i : order) {
            QString message;
            const Verdict v = judge(q.blanks[i], answers.value(i), &message);
            const bool first = v == Verdict::Empty || v == Verdict::Invalid;
            if ((pass == 0 && first) || (pass == 1 && v == Verdict::Wrong)) {
                if (focus) *focus = i;
                r.feedback = message;
                return r;
            }
        }
    r.correct = true;
    r.feedback = q.explanation;
    return r;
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
