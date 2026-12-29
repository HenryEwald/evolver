// D-297 Task 46: the checks of a tutorial being made.
#include "learn/advice.h"

#include "learn/draft.h"
#include "learn/exercisemake.h"
#include "tutorial/exercise.h"
#include "tutorial/lesson.h"

#include <QCryptographicHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSet>

namespace Learn {
namespace {

QString capital(QString text)
{
    if (!text.isEmpty()) text[0] = text[0].toUpper();
    return text;
}

QString plain(const Tutorial::Diagnostic &d)
{
    static const QRegularExpression unknown("^unknown (?:target|control) (\".*\")$");
    const QString what = d.field.isEmpty() ? QString("The tutorial") : fieldLabel(d.field);
    if (d.message.startsWith("cannot read ")) return "The file " + d.message.mid(12) + " is missing.";
    if (d.message == "is required" || d.message == "must not be empty" || d.message.startsWith("must be a non-empty"))
        return what + " is not filled in.";
    if (const auto m = unknown.match(d.message); m.hasMatch()) return what + ": this program has no control " + m.captured(1) + ".";
    const QString end = d.message.endsWith('.') ? "" : ".";
    if (d.field == "kind") return capital(d.message) + end;
    if (d.message.startsWith("is ")) return what + " " + d.message + end;
    return what + ": " + d.message + end;
}

// The document of an exercise with its edits made.
QByteArray templateOf(const Draft &draft, const QJsonObject &exercise)
{
    QByteArray bytes = draft.files().value(exercise.value("document").toString());
    bytes.replace("\r\n", "\n");
    QList<Tutorial::TemplateEdit> edits;
    for (const auto v : exercise.value("edits").toArray())
        edits << Tutorial::TemplateEdit{v.toObject().value("find").toString(), v.toObject().value("replace").toString()};
    QByteArray out;
    QString why;
    return edits.isEmpty() ? bytes : Tutorial::applyEdits(bytes, edits, &out, &why) ? out : QByteArray();
}

} // namespace

QString fieldLabel(const QString &field)
{
    static const QRegularExpression item("^(.*?)\\[(\\d+)\\]$");
    QStringList parts;
    for (QString part : field.split('.', Qt::SkipEmptyParts)) {
        const auto m = item.match(part);
        if (m.hasMatch()) part = m.captured(1);
        if (part == "complete") part = "\"Done when\"";
        else if (part == "target") part = "control";
        part.replace('_', ' ');
        if (m.hasMatch()) {
            if (part == "criteria") part = "goal";
            else if (part.endsWith('s')) part.chop(1);
            part += " " + QString::number(m.captured(2).toInt() + 1);
        }
        parts << part;
    }
    return capital(parts.join(", "));
}

QByteArray exerciseKey(const Draft &draft, int step)
{
    const auto exercise = draft.step(step).value("exercise").toObject();
    QCryptographicHash hash(QCryptographicHash::Sha256);
    hash.addData(QJsonDocument(exercise).toJson(QJsonDocument::Compact));
    for (const auto &name : {exercise.value("document").toString(), exercise.value("repair").toObject().value("solved").toString(),
                             draft.lesson().value("practice").toObject().value("model").toString()})
        hash.addData(draft.files().value(name) + '\0');
    return hash.result();
}

QList<Problem> advise(const Draft &draft, const AdviceApp &app)
{
    QList<Problem> list;
    QSet<QString> reported;   // "step|field"
    for (const auto &d : draft.check()) {
        list << Problem{d.step, d.field, plain(d), true};
        reported << d.step + '|' + d.field;
    }
    const auto advice = [&](const QString &step, const QString &field, const QString &text) {
        if (!reported.contains(step + '|' + field)) list << Problem{step, field, text, false};
    };

    bool decided = false, recap = false;
    QSet<QString> unpublished;
    for (int i = 0; i < draft.stepCount(); ++i) {
        const auto step = draft.step(i);
        const QString id = draft.stepId(i), kind = step.value("kind").toString();
        recap |= kind == "recap";
        for (const auto key : {"try", "challenge", "predict", "quiz", "exercise"}) decided |= step.contains(key);

        const QString text = step.value("text").toString();
        if (text.trimmed().isEmpty()) advice(id, "text", "The step has no text.");
        else if (text.size() > LongText)
            advice(id, "text", QString("The text is long (%1 characters; keep it under %2).").arg(text.size()).arg(LongText));

        if (step.value("recorded").toBool()) advice(id, "text", "Edit this text: it is as Record wrote it.");

        const auto control = [&](const QString &target, const QString &field) {
            if (!app.found || (Tutorial::controlTarget(target).isEmpty() && !Tutorial::findTarget(target)) || app.found(target)) return;
            advice(id, field, "The control \"" + target + "\" cannot be found in the app now. Open its panel or dialog and check again.");
        };
        control(step.value("target").toString(), "target");
        for (const auto key : {"stops", "annotations"}) {
            const auto items = step.value(key).toArray();
            for (int n = 0; n < items.size(); ++n)
                control(items[n].toObject().value("target").toString(), QString("%1[%2].target").arg(key).arg(n));
        }

        const auto value = [&](const QString &path, const QString &field, bool expression) {
            if (!app.published || path.trimmed().isEmpty() || unpublished.contains(path)) return;
            QString why;
            if (expression ? Tutorial::evaluateExpression(path, app.published, &why).has_value() : app.published(path).has_value()) return;
            unpublished << path;
            advice(id, field, "The value " + path + " is not published now. Load the practice file and check again.");
        };
        const auto criteria = step.value("try").toObject().value("criteria").toArray();
        for (int n = 0; n < criteria.size(); ++n) {
            const auto c = criteria[n].toObject();
            value(c.value("value").toString(), QString("try.criteria[%1].value").arg(n), !c.contains("text"));
        }
        value(step.value("predict").toObject().value("value").toString(), "predict.value", false);

        const auto exercise = step.value("exercise").toObject();
        const auto blanks = exercise.value("blanks").toArray();
        if (const QByteArray templ = blanks.isEmpty() ? QByteArray() : templateOf(draft, exercise); !templ.isEmpty()) {
            const auto parsed = Tutorial::parseExercise(exercise, "/lesson.json", [](const QString &, const QString &) {});
            QList<Tutorial::BlankRange> ranges;
            filledIn(templ, blanks, true, &ranges);
            QStringList answers;
            for (const auto v : blanks) answers << solutionOf(v.toObject());
            const auto report = Tutorial::checkLocal(parsed, answers, ranges);
            using Outcome = Tutorial::CheckReport::Outcome;
            if (parsed.blanks.size() == blanks.size() && (report.outcome == Outcome::Incomplete || report.outcome == Outcome::TryAgain))
                list << Problem{id, QString("exercise.blanks[%1].solution").arg(qMax(0, report.focus)), "The solution does not pass. " + report.message, true};
        }
        if (const QString why = app.failed && !exercise.isEmpty() ? app.failed(id) : QString(); !why.isEmpty())
            list << Problem{id, "exercise", "The solution did not pass the last check. " + why, true};
    }

    if (draft.stepCount() && !decided)
        advice({}, "modules", "No step is decided by the learner's own result. Add a Try, challenge, question or exercise.");
    if (draft.stepCount() && !recap) advice({}, "modules", "There is no recap. End with a recap step that names what to do next.");
    const int minutes = draft.lesson().value("minutes").toInt();
    if (draft.stepCount() > LongSteps || minutes > LongMinutes)
        list << Problem{QString(), "modules", "The tutorial is long. Consider two shorter ones.", false};
    return list;
}

} // namespace Learn
