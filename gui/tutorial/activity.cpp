// Guided tutorials, lesson format version 2: tours, quizzes and card hints
// (see activity.h).
#include "tutorial/activity.h"

#include <QJsonArray>
#include <QRegularExpression>
#include <QJsonObject>
#include <QSet>
#include <cmath>

namespace Tutorial {

const QStringList &stepKinds()
{
    static const QStringList l = {"read", "tour", "quiz", "blank", "action", "try", "predict", "repair", "challenge", "recap"};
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

// ---- Try it yourself -------------------------------------------------------

const QStringList &tryFields() { static const QStringList l = {"goal", "criteria", "checkpoint", "wrong"}; return l; }
const QStringList &criterionFields()
{
    static const QStringList l = {"label", "value", "text", "equals", "tolerance", "below", "above", "event", "command", "source", "wrong"};
    return l;
}

namespace {
// Recursive descent over: expr = term (('+'|'-') term)*;
// term = unary (('*'|'/') unary)*; unary = '-' unary | power;
// power = primary ('^' unary)?; primary = number | path | sqrt(expr) | (expr).
struct Parser {
    QString s;
    int i = 0;
    const ValueSource *source = nullptr;
    const MissingReason *why = nullptr;
    QString error;
    QStringList paths;
    bool syntaxOnly = false;

    void skip() { while (i < s.size() && s[i].isSpace()) ++i; }
    bool eat(QChar c) { skip(); if (i < s.size() && s[i] == c) { ++i; return true; } return false; }
    bool fail(const QString &m) { if (error.isEmpty()) error = m; return false; }

    bool expr(double *v)
    {
        if (!term(v)) return false;
        for (;;) {
            if (eat('+')) { double r; if (!term(&r)) return false; *v += r; }
            else if (eat('-')) { double r; if (!term(&r)) return false; *v -= r; }
            else return true;
        }
    }
    bool term(double *v)
    {
        if (!unary(v)) return false;
        for (;;) {
            if (eat('*')) { double r; if (!unary(&r)) return false; *v *= r; }
            else if (eat('/')) {
                double r;
                if (!unary(&r)) return false;
                if (r == 0 && !syntaxOnly) return fail("division by zero");
                *v = syntaxOnly ? 1 : *v / r;
            } else return true;
        }
    }
    bool unary(double *v)
    {
        if (eat('-')) { if (!unary(v)) return false; *v = -*v; return true; }
        return power(v);
    }
    bool power(double *v)
    {
        if (!primary(v)) return false;
        if (eat('^')) {
            double e;
            if (!unary(&e)) return false;   // right associative: a^b^c = a^(b^c)
            *v = syntaxOnly ? 1 : std::pow(*v, e);
        }
        return true;
    }
    bool primary(double *v)
    {
        skip();
        if (i >= s.size()) return fail("the expression ends early");
        if (eat('(')) {
            if (!expr(v)) return false;
            if (!eat(')')) return fail(QString("missing ) at %1").arg(i + 1));
            return true;
        }
        const QChar c = s[i];
        if (c.isDigit() || c == '.') {
            const int start = i;
            while (i < s.size() && (s[i].isDigit() || s[i] == '.')) ++i;
            if (i < s.size() && (s[i] == 'e' || s[i] == 'E')) {
                int j = i + 1;
                if (j < s.size() && (s[j] == '+' || s[j] == '-')) ++j;
                if (j < s.size() && s[j].isDigit()) { i = j; while (i < s.size() && s[i].isDigit()) ++i; }
            }
            bool ok = false;
            *v = s.mid(start, i - start).toDouble(&ok);
            return ok ? true : fail("\"" + s.mid(start, i - start) + "\" is not a number");
        }
        if (c.isLetter() || c == '_') {
            const int start = i;
            while (i < s.size()) {
                const QChar d = s[i];
                if (d.isLetterOrNumber() || d == '_' || d == '.' || d == ':') { ++i; continue; }
                if (d == '[') {
                    const int close = s.indexOf(']', i);
                    if (close < 0) return fail("missing ] in a value path");
                    i = close + 1;
                    continue;
                }
                break;
            }
            const QString name = s.mid(start, i - start);
            if (name == "sqrt") {
                if (!eat('(')) return fail("sqrt needs (");
                if (!expr(v)) return false;
                if (!eat(')')) return fail("missing ) after sqrt");
                if (*v < 0 && !syntaxOnly) return fail("sqrt of a negative value");
                *v = syntaxOnly ? 1 : std::sqrt(*v);
                return true;
            }
            skip();
            if (i < s.size() && s[i] == '(') return fail("unknown function " + name + "; only sqrt is allowed");
            paths << name;
            if (syntaxOnly) { *v = 1; return true; }
            const auto text = (*source)(name);
            if (!text) {
                const QString reason = why && *why ? (*why)(name) : QString();
                return fail(reason.isEmpty() ? name + " is not published" : reason);
            }
            bool ok = false;
            *v = text->trimmed().toDouble(&ok);
            return ok ? true : fail(name + " is \"" + *text + "\", not a number");
        }
        return fail(QString("unexpected \"%1\" at %2").arg(c).arg(i + 1));
    }
};

QString formatted(double v)
{
    return QString::number(v, 'g', 10);
}
} // namespace

std::optional<double> evaluateExpression(const QString &expr, const ValueSource &source, QString *error, const MissingReason &why)
{
    Parser p;
    p.s = expr;
    p.source = &source;
    p.why = &why;
    double v = 0;
    bool ok = p.expr(&v);
    p.skip();
    if (ok && p.i < p.s.size()) ok = p.fail(QString("unexpected \"%1\" at %2").arg(p.s[p.i]).arg(p.i + 1));
    if (ok && !std::isfinite(v)) ok = p.fail("the value is not finite");
    if (!ok) {
        if (error) *error = p.error;
        return std::nullopt;
    }
    return v;
}

bool validExpression(const QString &expr, QString *error)
{
    Parser p;
    p.s = expr;
    p.syntaxOnly = true;
    double v = 0;
    bool ok = !expr.trimmed().isEmpty() && p.expr(&v);
    if (expr.trimmed().isEmpty()) p.fail("the expression is empty");
    p.skip();
    if (ok && p.i < p.s.size()) ok = p.fail(QString("unexpected \"%1\" at %2").arg(p.s[p.i]).arg(p.i + 1));
    if (!ok && error) *error = p.error;
    return ok;
}

QStringList expressionPaths(const QString &expr)
{
    Parser p;
    p.s = expr;
    p.syntaxOnly = true;
    double v = 0;
    p.expr(&v);
    return p.paths;
}

QString designMissing(const QString &path)
{
    const QString name = path.mid(7);
    if (name.startsWith(QLatin1String("limitSearch.")) || name.startsWith(QLatin1String("limitFamily.")))
        return "no finished search gives " + name.section('.', 1);
    if (name.startsWith(QLatin1String("sequence."))) return "the shown frame gives no " + name.section('.', 1);
    if (name.startsWith(QLatin1String("report."))) return QString("Results holds no such force of this design as it is now");
    return "the Design document has no " + name;
}

ValueSource publishedSource(const QJsonObject &state, const ValueSource &design)
{
    return [state, design](const QString &path) -> std::optional<QString> {
        if (path.startsWith(QLatin1String("design:"))) return design ? design(path.mid(7)) : std::nullopt;
        // A body volume the engine reports as not current is not a measurement.
        if (path.startsWith(QLatin1String("bodies[")) && path.endsWith(QLatin1String(".volume"))
            && !state.value("volumes_current").toBool(true))
            return std::nullopt;
        const QString v = stateValue(state, path);
        if (v.isNull()) return std::nullopt;
        return v;
    };
}

MissingReason publishedReason(const QJsonObject &state)
{
    return [state](const QString &path) {
        if (path.startsWith(QLatin1String("design:"))) return designMissing(path);
        if (state.isEmpty()) return QString("the engine has published no state yet");
        if (path.startsWith(QLatin1String("bodies[")) && path.endsWith(QLatin1String(".volume"))
            && !state.value("volumes_current").toBool(true))
            return path + " is not current (the engine has not recomputed the volumes)";
        return path + " is not published";
    };
}

CriterionResult evaluate(const Criterion &c, const ValueSource &source, const QStringList &seenEvents, const MissingReason &why)
{
    CriterionResult r;
    auto failWith = [&](const QString &measured) {
        r.state = CriterionResult::Fail;
        r.measured = measured;
        QString w = c.wrong;
        r.message = w.isEmpty() ? QString() : w.replace("{value}", measured);
        return r;
    };
    if (!c.event.isEmpty()) {
        const QRegularExpression command(c.command);
        for (const auto &seen : seenEvents) {
            const QString event = seen.section('\t', 0, 0), sent = seen.section('\t', 1);
            if (event == c.event && (c.command.isEmpty() || command.match(sent).hasMatch())) {
                r.state = CriterionResult::Pass;
                r.measured = sent.isEmpty() ? event : sent;
                return r;
            }
        }
        failWith(QString("not seen"));
        if (r.message.isEmpty()) r.message = "No matching command has finished during this step.";
        return r;
    }
    if (c.hasText) {
        const auto v = source(c.value);
        if (!v) {
            r.message = "Could not check: " + (why ? why(c.value) : c.value + " is not available");
            return r;
        }
        if (v->trimmed() == c.text.trimmed()) {
            r.state = CriterionResult::Pass;
            r.measured = v->trimmed();
            return r;
        }
        return failWith(v->trimmed().isEmpty() ? QString("(none)") : v->trimmed());
    }
    QString error;
    const auto v = evaluateExpression(c.value, source, &error, why);
    if (!v) {
        r.message = "Could not check: " + error;
        return r;
    }
    const QString measured = formatted(*v);
    bool ok = true;
    if (c.below) ok &= *v < *c.below;
    if (c.above) ok &= *v > *c.above;
    if (!c.below && !c.above) ok = std::fabs(*v - c.equals) <= c.tolerance;
    if (ok) {
        r.state = CriterionResult::Pass;
        r.measured = measured;
        return r;
    }
    return failWith(measured);
}

// ---- Live values in text (D-297 Task 5) -------------------------------------

namespace {
const QLatin1String valueMarker("{value:");

// The marker's inside, split at its bar. False when the digits are not 1 to 15.
bool splitMarker(const QString &inside, QString *expr, int *digits)
{
    const int bar = inside.indexOf('|');
    *expr = (bar < 0 ? inside : inside.left(bar)).trimmed();
    *digits = 0;
    if (bar < 0) return true;
    static const QRegularExpression whole("^[0-9]{1,2}$");
    const QString text = inside.mid(bar + 1).trimmed();
    *digits = text.toInt();
    return whole.match(text).hasMatch() && *digits >= 1 && *digits <= 15;
}

QString significant(double v, int digits)
{
    if (v == 0) return "0";
    const QString e = QString::number(v, 'e', digits - 1);
    const int power = e.mid(e.indexOf('e') + 1).toInt();
    // Plain notation at the sizes people read, with the zeros that count.
    return power >= -5 && power < 15 ? QString::number(e.toDouble(), 'f', qMax(0, digits - 1 - power)) : e;
}

QString valueText(const QString &inside, const ValueSource &read)
{
    QString expr;
    int digits = 0;
    if (splitMarker(inside, &expr, &digits)) {
        if (digits == 0 && expressionPaths(expr) == QStringList{expr}) {
            const auto text = read ? read(expr) : std::nullopt;
            if (text && !text->trimmed().isEmpty()) return text->trimmed();
        } else if (const auto v = read ? evaluateExpression(expr, read, nullptr) : std::nullopt) {
            return digits > 0 ? significant(*v, digits) : formatted(*v);
        }
    }
    return "not available";
}
} // namespace

bool hasValues(const QString &text)
{
    return text.contains(valueMarker);
}

QString fillValues(const QString &text, const std::function<std::optional<QString>(const QString &path)> &read)
{
    QString out;
    int from = 0;
    for (;;) {
        const int open = text.indexOf(valueMarker, from);
        const int close = open < 0 ? -1 : text.indexOf('}', open);
        if (close < 0) return out + text.mid(from);
        const int start = open + valueMarker.size();
        out += text.mid(from, open - from) + valueText(text.mid(start, close - start), read);
        from = close + 1;
    }
}

bool validValues(const QString &text, QString *error)
{
    for (int open = text.indexOf(valueMarker); open >= 0; open = text.indexOf(valueMarker, open + 1)) {
        const int close = text.indexOf('}', open), start = open + valueMarker.size();
        QString expr, why;
        int digits = 0;
        if (close < 0) why = "a {value: marker has no closing }";
        else if (!splitMarker(text.mid(start, close - start), &expr, &digits)) why = "the digits after | must be a whole number from 1 to 15";
        else if (validExpression(expr, &why)) continue;
        if (error) *error = close < 0 ? why : text.mid(open, close - open + 1) + ": " + why;
        return false;
    }
    return true;
}

TryDef parseTry(const QJsonObject &o, const ErrorFn &error)
{
    TryDef t;
    unknownKeys(o, tryFields(), "try.", error);
    t.goal = o.value("goal").toString();
    if (t.goal.trimmed().isEmpty()) error("try.goal", "is required");
    t.checkpoint = o.value("checkpoint").toString();
    // "wrong" at the try level maps a criterion's label to its text (as in
    // the plan's example); a criterion's own "wrong" wins.
    const auto wrongByLabel = o.value("wrong").toObject();
    if (o.contains("wrong") && !o.value("wrong").isObject()) error("try.wrong", "must be an object of label to text");
    const auto criteria = o.value("criteria");
    if (!criteria.isArray() || criteria.toArray().isEmpty()) error("try.criteria", "a try step lists at least one criterion");
    int n = 0;
    QSet<QString> labels;
    for (const auto item : criteria.toArray()) {
        const QString field = QString("try.criteria[%1]").arg(n++);
        if (!item.isObject()) { error(field, "must be an object"); continue; }
        const auto co = item.toObject();
        unknownKeys(co, criterionFields(), field + ".", error);
        Criterion c;
        c.label = co.value("label").toString();
        c.value = co.value("value").toString();
        c.hasText = co.contains("text");
        c.text = co.value("text").toString();
        c.event = co.value("event").toString();
        c.command = co.value("command").toString();
        c.source = co.value("source").toString();
        c.wrong = co.value("wrong").toString(wrongByLabel.value(c.label).toString());
        if (c.label.trimmed().isEmpty()) error(field + ".label", "is required");
        else if (labels.contains(c.label)) error(field + ".label", "duplicate label \"" + c.label + "\"");
        labels << c.label;
        if (co.contains("below")) c.below = co.value("below").toDouble();
        if (co.contains("above")) c.above = co.value("above").toDouble();
        for (const char *k : {"equals", "tolerance", "below", "above"})
            if (co.contains(k) && !co.value(k).isDouble()) error(field + "." + k, "must be a number");
        c.equals = co.value("equals").toDouble();
        c.tolerance = co.value("tolerance").toDouble(0);
        if (!c.event.isEmpty()) {
            if (!c.value.isEmpty() || c.hasText) error(field, "a criterion is an event or a value, not both");
            if (!c.command.isEmpty() && !QRegularExpression(c.command).isValid())
                error(field + ".command", "invalid regular expression: " + QRegularExpression(c.command).errorString());
        } else if (c.value.isEmpty()) {
            error(field, "a criterion names a value or an event");
        } else if (c.hasText) {
            if (!c.value.startsWith(QLatin1String("design:")) && !QRegularExpression("^[A-Za-z_][A-Za-z0-9_.\\[\\]]*$").match(c.value).hasMatch())
                error(field + ".value", "a text criterion reads one value path");
        } else {
            QString why;
            if (!validExpression(c.value, &why)) error(field + ".value", why);
            const bool bound = co.contains("below") || co.contains("above");
            if (!bound && !co.contains("equals")) error(field, "a value criterion has equals and tolerance, below or above, or text");
            if (!bound && co.contains("equals") && (!co.value("tolerance").isDouble() || c.tolerance < 0))
                error(field + ".tolerance", "must be a number of at least 0");
        }
        t.criteria << c;
    }
    for (auto it = wrongByLabel.begin(); it != wrongByLabel.end(); ++it)
        if (!labels.contains(it.key())) error("try.wrong", "no criterion labelled \"" + it.key() + "\"");
    return t;
}

} // namespace Tutorial
