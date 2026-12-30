// Guided tutorials: Editor exercises, pure logic (see exercise.h).
#include "tutorial/exercise.h"

#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QRegularExpression>
#include <QSet>
#include <algorithm>
#include <cmath>

namespace Tutorial {

int Exercise::indexOf(const QString &blankId) const
{
    for (int i = 0; i < blanks.size(); ++i)
        if (blanks[i].id == blankId) return i;
    return -1;
}

const QStringList &exerciseFields() { static const QStringList l = {"document", "edits", "blanks", "engine", "explanation", "repair"}; return l; }
const QStringList &editFields() { static const QStringList l = {"find", "replace"}; return l; }
const QStringList &blankFields() { static const QStringList l = {"id", "label", "check", "feedback", "explanation", "solution", "choices"}; return l; }
const QStringList &checkFields() { static const QStringList l = {"type", "accept", "case", "whitespace"}; return l; }
const QStringList &feedbackFields() { static const QStringList l = {"answer", "text"}; return l; }
const QStringList &engineCheckFields() { static const QStringList l = {"value", "equals", "tolerance", "blank", "wrong"}; return l; }
const QStringList &repairFields() { static const QStringList l = {"problem", "explanation", "solved"}; return l; }
const QStringList &whitespaceRules() { static const QStringList l = {"trim", "collapse", "ignore", "exact"}; return l; }

namespace {

QSet<QString> keys(const QStringList &l) { return QSet<QString>(l.begin(), l.end()); }
const QSet<QString> exerciseKeys = keys(exerciseFields());
const QSet<QString> editKeys = keys(editFields());
const QSet<QString> blankKeys = keys(blankFields());
const QSet<QString> checkKeys = keys(checkFields());
const QSet<QString> feedbackKeys = keys(feedbackFields());
const QSet<QString> engineKeys = keys(engineCheckFields());
const QSet<QString> repairKeys = keys(repairFields());
const QSet<QString> whitespaceModes = keys(whitespaceRules());
const char marker[] = "{{blank:";

void unknown(const QJsonObject &o, const QSet<QString> &allowed, const QString &prefix,
             const std::function<void(const QString &, const QString &)> &error)
{
    for (auto it = o.begin(); it != o.end(); ++it)
        if (!allowed.contains(it.key())) error(prefix + it.key(), "unknown field");
}

bool isInteger(const QString &s)
{
    static const QRegularExpression re("^[+-]?[0-9]+$");
    return re.match(s).hasMatch();
}

// The engine's REAL spellings (protocol.md: "nan", "+inf", "-inf").
bool parseReal(const QString &s, double *v)
{
    if (s == "nan") { *v = std::nan(""); return true; }
    if (s == "+inf" || s == "inf") { *v = HUGE_VAL; return true; }
    if (s == "-inf") { *v = -HUGE_VAL; return true; }
    bool ok = false;
    *v = s.toDouble(&ok);
    return ok;
}

QString genericWrong()
{
    return "That is not the expected answer yet. Try again, or ask for a hint.";
}

} // namespace

QList<BlankDef> parseBlanks(const QJsonArray &blanks, const QString &prefix,
                            const std::function<void(const QString &field, const QString &message)> &error)
{
    static const QRegularExpression idPattern("^[A-Za-z][A-Za-z0-9_-]*$");
    QList<BlankDef> out;
    QSet<QString> ids;
    int n = 0;
    for (const auto item : blanks) {
        const QString field = QString("%1[%2]").arg(prefix).arg(n++);
        if (!item.isObject()) { error(field, "must be an object"); continue; }
        const auto b = item.toObject();
        unknown(b, blankKeys, field + ".", error);
        BlankDef d;
        d.id = b.value("id").toString();
        d.label = b.value("label").toString().trimmed();
        d.explanation = b.value("explanation").toString();
        d.solution = b.value("solution").toString();
        if (!idPattern.match(d.id).hasMatch()) error(field + ".id", "must start with a letter: letters, digits, '_' or '-'");
        else if (ids.contains(d.id)) error(field + ".id", "duplicate blank \"" + d.id + "\"");
        ids << d.id;
        if (d.label.isEmpty()) error(field + ".label", "is required");
        const auto c = b.value("check").toObject();
        if (!b.value("check").isObject()) error(field + ".check", "is required: {\"type\": \"integer\" | \"token\" | \"engine\", ...}");
        unknown(c, checkKeys, field + ".check.", error);
        d.check.type = c.value("type").toString();
        const QString caseRule = c.value("case").toString("sensitive");
        if (caseRule != "sensitive" && caseRule != "insensitive")
            error(field + ".check.case", "must be \"sensitive\" or \"insensitive\"");
        d.check.caseSensitive = caseRule != "insensitive";
        d.check.whitespace = c.value("whitespace").toString("trim");
        if (!whitespaceModes.contains(d.check.whitespace))
            error(field + ".check.whitespace", "must be \"trim\", \"collapse\", \"ignore\" or \"exact\"");
        const auto accept = c.value("accept");
        if (d.check.type == "integer" || d.check.type == "token") {
            if (!accept.isArray() || accept.toArray().isEmpty())
                error(field + ".check.accept", "must be a non-empty list of accepted answers");
            int k = 0;
            for (const auto a : accept.toArray()) {
                const QString f = QString("%1.check.accept[%2]").arg(field).arg(k++);
                if (d.check.type == "integer") {
                    if (a.isDouble() && a.toDouble() == std::floor(a.toDouble()) && std::abs(a.toDouble()) < 9.0e15)
                        d.check.accept << QString::number(qint64(a.toDouble()));
                    else if (a.isString() && isInteger(a.toString().trimmed())) d.check.accept << a.toString().trimmed();
                    else error(f, "must be an integer");
                } else if (a.isString() && !a.toString().isEmpty()) {
                    d.check.accept << a.toString();
                } else error(f, "must be a non-empty string");
            }
        } else if (d.check.type == "engine") {
            if (!accept.isUndefined()) error(field + ".check.accept", "an engine check takes its target from exercise.engine");
        } else {
            error(field + ".check.type", "unknown checker \"" + d.check.type + "\" (integer, token or engine)");
        }
        int k = 0;
        const auto feedback = b.value("feedback");
        if (!feedback.isUndefined() && !feedback.isArray()) error(field + ".feedback", "must be a list");
        for (const auto f : feedback.toArray()) {
            const QString ff = QString("%1.feedback[%2]").arg(field).arg(k++);
            const auto fo = f.toObject();
            if (!f.isObject()) { error(ff, "must be {\"answer\": ..., \"text\": ...}"); continue; }
            unknown(fo, feedbackKeys, ff + ".", error);
            AnswerFeedback a;
            a.answer = fo.value("answer").isDouble() ? QString::number(fo.value("answer").toDouble(), 'g', 17)
                                                     : fo.value("answer").toString();
            a.text = fo.value("text").toString();
            if (a.answer.isEmpty()) error(ff + ".answer", "is required");
            if (a.text.trimmed().isEmpty()) error(ff + ".text", "is required");
            d.feedback << a;
        }
        // Format version 2 (D-251): a choice blank offers its answers in a
        // drop-down; it is still judged by its integer or token check, and at
        // least one accepted answer must be among the choices.
        const auto choices = b.value("choices");
        if (!choices.isUndefined()) {
            if (!choices.isArray() || choices.toArray().size() < 2) error(field + ".choices", "must list at least two choices");
            for (const auto c : choices.toArray()) {
                if (!c.isString() || c.toString().trimmed().isEmpty()) error(field + ".choices", "each choice is a non-empty string");
                else if (d.choices.contains(c.toString())) error(field + ".choices", "duplicate choice \"" + c.toString() + "\"");
                else d.choices << c.toString();
            }
            if (d.check.type != "integer" && d.check.type != "token")
                error(field + ".choices", "a choice blank is judged by an integer or token check");
            else {
                bool offered = false;
                for (const auto &c : d.choices) {
                    QString m;
                    offered |= judge(d, c, &m) == Verdict::Correct;
                }
                if (!d.choices.isEmpty() && !offered) error(field + ".choices", "no choice is an accepted answer");
            }
        }
        out << d;
    }
    return out;
}

Exercise parseExercise(const QJsonObject &o, const QString &declaring,
                       const std::function<void(const QString &, const QString &)> &error)
{
    Exercise e;
    unknown(o, exerciseKeys, "exercise.", error);
    const QString document = o.value("document").toString();
    if (document.isEmpty()) error("exercise.document", "is required (a fixture template relative to the lesson, or \"detached\")");
    else if (document == QLatin1String("detached")) { e.document = document; e.fromDetached = true; }
    else if (QDir::isAbsolutePath(document) || document.startsWith(":/")) e.document = QDir::cleanPath(document);
    else e.document = QDir::cleanPath(QFileInfo(declaring).path() + "/" + document);
    e.explanation = o.value("explanation").toString();
    const auto edits = o.value("edits");
    if (!edits.isUndefined() && !edits.isArray()) error("exercise.edits", "must be a list of {\"find\": ..., \"replace\": ...}");
    int m = 0;
    for (const auto item : edits.toArray()) {
        const QString field = QString("exercise.edits[%1]").arg(m++);
        if (!item.isObject()) { error(field, "must be an object"); continue; }
        const auto eo = item.toObject();
        unknown(eo, editKeys, field + ".", error);
        TemplateEdit t{eo.value("find").toString(), eo.value("replace").toString()};
        if (t.find.isEmpty()) error(field + ".find", "is required (a regular expression that matches once)");
        else if (!QRegularExpression(t.find).isValid())
            error(field + ".find", "invalid regular expression: " + QRegularExpression(t.find).errorString());
        if (!eo.value("replace").isString()) error(field + ".replace", "must be a string");
        e.edits << t;
    }
    if (e.fromDetached && e.edits.isEmpty())
        error("exercise.edits", "a detached exercise needs at least one edit to place its blanks");
    // Milestone 5: a repair exercise has an authored fault and no blanks.
    const auto repair = o.value("repair");
    if (!repair.isUndefined()) {
        if (!repair.isObject()) error("exercise.repair", "must be {\"problem\": \"regular expression\", \"explanation\": ...}");
        const auto ro = repair.toObject();
        unknown(ro, repairKeys, "exercise.repair.", error);
        e.repair.problem = ro.value("problem").toString();
        e.repair.explanation = ro.value("explanation").toString();
        if (const QString solved = ro.value("solved").toString(); !solved.isEmpty())
            e.repair.solved = QDir::isAbsolutePath(solved) || solved.startsWith(":/")
                                  ? QDir::cleanPath(solved) : QDir::cleanPath(QFileInfo(declaring).path() + "/" + solved);
        else if (!ro.value("solved").isUndefined()) error("exercise.repair.solved", "must name the file without the fault");
        if (e.repair.problem.isEmpty())
            error("exercise.repair.problem", "is required: a regular expression for the Problems entry to offer");
        else if (!QRegularExpression(e.repair.problem).isValid())
            error("exercise.repair.problem", "invalid regular expression: " + QRegularExpression(e.repair.problem).errorString());
        if (e.fromDetached) error("exercise.repair", "a repair starts from a fixture with an authored fault, not from \"detached\"");
        if (o.contains("blanks")) error("exercise.blanks", "a repair exercise has no blanks; the learner edits the source freely");
    }
    const auto blanks = o.value("blanks");
    if (!e.repair.present() && repair.isUndefined() && (!blanks.isArray() || blanks.toArray().isEmpty()))
        error("exercise.blanks", "must be a non-empty list");
    e.blanks = parseBlanks(blanks.toArray(), "exercise.blanks", error);
    QSet<QString> ids;
    for (const auto &b : e.blanks) ids << b.id;
    const auto engine = o.value("engine");
    if (!engine.isUndefined() && !engine.isArray()) error("exercise.engine", "must be a list of engine checks");
    int n = 0;
    for (const auto item : engine.toArray()) {
        const QString field = QString("exercise.engine[%1]").arg(n++);
        if (!item.isObject()) { error(field, "must be an object"); continue; }
        const auto c = item.toObject();
        unknown(c, engineKeys, field + ".", error);
        EngineCheck k;
        k.value = c.value("value").toString();
        k.blank = c.value("blank").toString();
        k.wrong = c.value("wrong").toString();
        if (k.value.isEmpty()) error(field + ".value", "is required (a published state value, e.g. bodies[1].target_volume)");
        if (!c.value("equals").isDouble()) error(field + ".equals", "must be a number");
        k.equals = c.value("equals").toDouble();
        if (!c.value("tolerance").isDouble() || c.value("tolerance").toDouble() < 0)
            error(field + ".tolerance", "must be a number of at least 0 (absolute, in the value's units)");
        k.tolerance = c.value("tolerance").toDouble();
        if (!k.blank.isEmpty() && !ids.contains(k.blank)) error(field + ".blank", "no blank \"" + k.blank + "\"");
        e.engine << k;
    }
    for (const auto &b : e.blanks)
        if (b.check.type == "engine") {
            bool judged = false;
            for (const auto &k : e.engine) judged |= k.blank == b.id;
            if (!judged) error("exercise.blanks", "blank \"" + b.id + "\" uses the engine checker, but no exercise.engine entry names it");
        }
    return e;
}

bool applyEdits(const QByteArray &input, const QList<TemplateEdit> &edits, QByteArray *output, QString *why)
{
    QString text = QString::fromUtf8(input);
    int n = 0;
    for (const auto &e : edits) {
        ++n;
        const QRegularExpression re(e.find, QRegularExpression::MultilineOption);
        if (!re.isValid()) {
            if (why) *why = QString("edit %1: invalid regular expression").arg(n);
            return false;
        }
        auto it = re.globalMatch(text);
        QRegularExpressionMatch first;
        int count = 0;
        while (it.hasNext()) {
            const auto m = it.next();
            if (m.capturedLength() == 0) continue;
            if (count++ == 0) first = m;
        }
        if (count != 1) {
            if (why) *why = QString("edit %1: \"%2\" matches %3 times in the source, not once").arg(n).arg(e.find).arg(count);
            return false;
        }
        text.replace(first.capturedStart(), first.capturedLength(), e.replace);
    }
    *output = text.toUtf8();
    return true;
}

bool instantiate(const QByteArray &input, const Exercise &e, QByteArray *source, QList<BlankRange> *ranges, QString *why)
{
    source->clear();
    ranges->clear();
    QList<BlankRange> found;
    for (int i = 0; i < e.blanks.size(); ++i) found << BlankRange{-1, -1, false};
    const QByteArray open(marker);
    qsizetype at = 0;
    while (true) {
        const qsizetype m = input.indexOf(open, at);
        if (m < 0) { source->append(input.mid(at)); break; }
        source->append(input.mid(at, m - at));
        const qsizetype close = input.indexOf("}}", m + open.size());
        const qsizetype newline = input.indexOf('\n', m);
        if (close < 0 || (newline >= 0 && newline < close)) {
            if (why) *why = QString("an unclosed {{blank: marker at byte %1").arg(m);
            return false;
        }
        const QString id = QString::fromUtf8(input.mid(m + open.size(), close - m - open.size())).trimmed();
        const int index = e.indexOf(id);
        if (index < 0) {
            if (why) *why = "the template marks a blank \"" + id + "\" that the exercise does not define";
            return false;
        }
        if (found[index].begin >= 0) {
            if (why) *why = "the template marks blank \"" + id + "\" more than once";
            return false;
        }
        found[index] = BlankRange{source->size(), source->size(), false};
        at = close + 2;
    }
    for (int i = 0; i < found.size(); ++i)
        if (found[i].begin < 0) {
            if (why) *why = "the template has no {{blank:" + e.blanks[i].id + "}} marker";
            return false;
        }
    *ranges = found;
    return true;
}

void applyInsert(QList<BlankRange> &ranges, qint64 position, qint64 length)
{
    if (length <= 0) return;
    for (auto &r : ranges) {
        if (r.lost) continue;
        if (position < r.begin) { r.begin += length; r.end += length; }
        else if (position <= r.end) r.end += length;
    }
}

void applyDelete(QList<BlankRange> &ranges, qint64 position, qint64 length)
{
    if (length <= 0) return;
    const qint64 last = position + length;
    for (auto &r : ranges) {
        if (r.lost) continue;
        // The text on both sides of the blank is gone (a whole line, a block).
        if (position < r.begin && last >= r.end && last > r.begin) { r.lost = true; continue; }
        auto map = [&](qint64 x) { return x <= position ? x : x >= last ? x - length : position; };
        r.begin = map(r.begin);
        r.end = map(r.end);
    }
}

QString normalise(const AnswerCheck &c, const QString &answer)
{
    QString s = answer;
    if (c.whitespace == "trim") s = s.trimmed();
    else if (c.whitespace == "collapse") s = s.simplified();
    else if (c.whitespace == "ignore") s.remove(QRegularExpression("\\s+"));
    if (!c.caseSensitive) s = s.toLower();
    return s;
}

Verdict judge(const BlankDef &b, const QString &answer, QString *message)
{
    const QString s = normalise(b.check, answer);
    if (answer.trimmed().isEmpty()) {
        if (message) *message = b.label + " is empty.";
        return Verdict::Empty;
    }
    auto known = [&]() -> const AnswerFeedback * {
        for (const auto &f : b.feedback)
            if (normalise(b.check, f.answer) == s) return &f;
        return nullptr;
    };
    if (b.check.type == "integer") {
        const QString t = answer.trimmed();
        if (!isInteger(t)) {
            if (message) *message = b.label + " needs a whole number, such as 2 or 3.";
            return Verdict::Invalid;
        }
        const qint64 v = t.toLongLong();
        for (const auto &a : b.check.accept)
            if (a.toLongLong() == v) return Verdict::Correct;
        const auto *f = known();
        if (message) *message = f ? f->text : genericWrong();
        return Verdict::Wrong;
    }
    if (b.check.type == "token") {
        for (const auto &a : b.check.accept)
            if (normalise(b.check, a) == s) return Verdict::Correct;
        const auto *f = known();
        if (message) *message = f ? f->text : genericWrong();
        return Verdict::Wrong;
    }
    // Engine: a known wrong answer is explained at once; anything else is
    // judged by what the engine makes of it.
    if (const auto *f = known()) {
        if (message) *message = f->text;
        return Verdict::Wrong;
    }
    return Verdict::Engine;
}

CheckReport checkLocal(const Exercise &e, const QStringList &answers, const QList<BlankRange> &ranges)
{
    CheckReport r;
    QList<int> order;
    for (int i = 0; i < e.blanks.size(); ++i) order << i;
    std::stable_sort(order.begin(), order.end(), [&](int a, int b) {
        return ranges.value(a).begin < ranges.value(b).begin;
    });
    for (int i : order)
        if (ranges.value(i, BlankRange{0, 0, true}).lost) {
            r.outcome = CheckReport::Outcome::CouldNotCheck;
            r.message = "An edit removed the text around " + e.blanks[i].label +
                        ", so it can no longer be checked. Restore the exercise in a fresh copy; this document keeps your text.";
            return r;
        }
    int empty = 0, firstEmpty = -1, firstInvalid = -1, firstWrong = -1;
    QString invalidMessage, wrongMessage;
    for (int i : order) {
        QString message;
        const auto v = judge(e.blanks[i], answers.value(i), &message);
        if (v == Verdict::Empty) { ++empty; if (firstEmpty < 0) firstEmpty = i; }
        else if (v == Verdict::Invalid && firstInvalid < 0) { firstInvalid = i; invalidMessage = message; }
        else if (v == Verdict::Wrong && firstWrong < 0) { firstWrong = i; wrongMessage = message; }
    }
    // The earliest empty or invalid slot comes first; the attempt is kept.
    int first = -1;
    for (int i : order)
        if (i == firstEmpty || i == firstInvalid) { first = i; break; }
    if (first >= 0) {
        r.outcome = CheckReport::Outcome::Incomplete;
        r.focus = first;
        if (first == firstInvalid) r.message = invalidMessage;
        else if (empty > 1) r.message = QString("%1 blanks are empty. Start with %2.").arg(empty).arg(e.blanks[first].label);
        else r.message = e.blanks[first].label + " is empty. Fill it in, then check again.";
        return r;
    }
    if (firstWrong >= 0) {
        r.outcome = CheckReport::Outcome::TryAgain;
        r.focus = firstWrong;
        r.message = e.blanks[firstWrong].label + ": " + wrongMessage;
        return r;
    }
    r.outcome = e.needsEngine() ? CheckReport::Outcome::NeedsEngine : CheckReport::Outcome::Correct;
    return r;
}

CheckReport checkEngine(const Exercise &e, const EngineRun &run)
{
    CheckReport r;
    if (run.infrastructure) {
        r.outcome = CheckReport::Outcome::CouldNotCheck;
        r.message = "Could not check: " + (run.failure.isEmpty() ? QString("the disposable engine did not run") : run.failure) +
                    ". Your text is unchanged; check again.";
        return r;
    }
    if (!run.accepted) {
        r.outcome = CheckReport::Outcome::TryAgain;
        const QString why = run.firstError.isEmpty() ? run.failure : run.firstError;
        r.message = (e.repair.present() ? QString("The engine still rejects the practice copy") : QString("The engine did not accept the practice copy"))
                    + (why.isEmpty() ? QString(".") : ": " + why) + " Problems lists the same message.";
        return r;
    }
    for (const auto &k : e.engine) {
        const QString value = stateValue(run.state, k.value);
        const QString leaf = k.value.section('.', -1);
        if (value.isNull() || (leaf == "volume" && !run.state.value("volumes_current").toBool(true))) {
            r.outcome = CheckReport::Outcome::CouldNotCheck;
            r.message = "Could not check: the engine did not publish a current " + k.value + ".";
            return r;
        }
        double v = 0;
        if (!parseReal(value, &v)) {
            r.outcome = CheckReport::Outcome::CouldNotCheck;
            r.message = "Could not check: the engine published " + k.value + " = " + value + ", which is not a number.";
            return r;
        }
        if (!(std::abs(v - k.equals) <= k.tolerance)) {
            r.outcome = CheckReport::Outcome::TryAgain;
            r.focus = e.indexOf(k.blank);
            QString text = k.wrong.isEmpty()
                               ? QString("The engine reads %1 = %2; the exercise expects %3 (within %4).")
                                     .arg(k.value, value, QString::number(k.equals, 'g', 17), QString::number(k.tolerance, 'g', 6))
                               : k.wrong;
            text.replace("{value}", value);
            r.message = text;
            return r;
        }
    }
    r.outcome = CheckReport::Outcome::Correct;
    return r;
}

QString stateValue(const QJsonObject &values, const QString &path)
{
    static const QRegularExpression segment("^([A-Za-z_][A-Za-z0-9_]*)(?:\\[([^\\]]+)\\])?$");
    QJsonValue at(values);
    for (const auto &part : path.split('.')) {
        const auto m = segment.match(part);
        if (!m.hasMatch() || !at.isObject()) return QString();
        at = at.toObject().value(m.captured(1));
        if (m.capturedLength(2) > 0) {
            if (!at.isArray()) return QString();
            const QString key = m.captured(2).trimmed();
            QJsonValue chosen;
            for (const auto item : at.toArray()) {
                const auto o = item.toObject();
                if (o.value("ordinal").toVariant().toString() == key || o.value("id").toVariant().toString() == key
                    || o.value("name").toString() == key) {
                    chosen = item;
                    break;
                }
            }
            at = chosen;
        }
        if (at.isUndefined() || at.isNull()) return QString();
    }
    if (at.isString()) return at.toString();
    if (at.isDouble()) return QString::number(at.toDouble(), 'g', 17);
    if (at.isBool()) return at.toBool() ? "true" : "false";
    return QString();
}

} // namespace Tutorial
