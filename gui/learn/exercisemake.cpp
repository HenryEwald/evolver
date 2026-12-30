// D-297 Task 43 (see exercisemake.h).
#include "learn/exercisemake.h"

#include "learn/draft.h"
#include "learn/stepchoices.h"

#include <QFileInfo>
#include <QRegularExpression>
#include <algorithm>

namespace Learn {

using Tutorial::BlankRange;

QString solutionOf(const QJsonObject &blank)
{
    if (const QString s = blank.value("solution").toString(); !s.isEmpty()) return s;
    return blank.value("check").toObject().value("accept").toArray().at(0).toVariant().toString();
}

QByteArray filledIn(const QByteArray &templ, const QJsonArray &blanks, bool solved, QList<BlankRange> *ranges)
{
    static const QByteArray open("{{blank:");
    QHash<QString, int> index;
    for (int i = 0; i < blanks.size(); ++i) index.insert(blanks[i].toObject().value("id").toString(), i);
    QList<BlankRange> found(blanks.size(), BlankRange{0, 0, true});
    QByteArray out;
    qsizetype at = 0;
    for (qsizetype m; (m = templ.indexOf(open, at)) >= 0;) {
        out += templ.mid(at, m - at);
        const auto close = templ.indexOf("}}", m);
        const int i = close < 0 ? -1 : index.value(QString::fromUtf8(templ.mid(m + open.size(), close - m - open.size())).trimmed(), -1);
        if (i < 0) {   // no blank of the step: the loader says what is wrong with it
            out += open;
            at = m + open.size();
            continue;
        }
        const auto begin = out.size();
        if (solved) out += solutionOf(blanks[i].toObject()).toUtf8();
        found[i] = BlankRange{begin, out.size(), false};
        at = close + 2;
    }
    out += templ.mid(at);
    if (ranges) *ranges = found;
    return out;
}

QByteArray markedUp(const QByteArray &text, const QJsonArray &blanks, const QList<BlankRange> &ranges)
{
    QList<int> order;
    for (int i = 0; i < blanks.size() && i < ranges.size(); ++i)
        if (!ranges[i].lost) order << i;
    std::stable_sort(order.begin(), order.end(), [&](int a, int b) { return ranges[a].begin < ranges[b].begin; });
    QByteArray out;
    qint64 at = 0;
    for (int i : std::as_const(order)) {
        out += text.mid(at, ranges[i].begin - at);
        out += "{{blank:" + blanks[i].toObject().value("id").toString().toUtf8() + "}}";
        at = ranges[i].end;
    }
    return out + text.mid(at);
}

QString freeName(const Draft &draft, const QString &name, const QByteArray &bytes)
{
    const QFileInfo info(name);
    const QString folder = info.path() == "." ? QString() : info.path() + "/";
    const QString suffix = info.suffix().isEmpty() ? QString() : "." + info.suffix();
    const auto taken = [&](const QString &n) {   // Windows takes names in any case as one
        for (auto it = draft.files().cbegin(); it != draft.files().cend(); ++it)
            if (!it.key().compare(n, Qt::CaseInsensitive) && (it.key() != n || *it != bytes)) return true;
        return false;
    };
    QString free = name;
    for (int n = 2; taken(free); ++n)
        free = folder + info.completeBaseName() + "-" + QString::number(n) + suffix;
    return free;
}

bool usedElsewhere(const Draft &draft, int step, const QString &file)
{
    const auto practice = draft.lesson().value("practice").toObject();
    for (const auto &v : practice)
        if (v.toString() == file || v.toArray().contains(file)) return true;
    for (int i = 0; i < draft.stepCount(); ++i) {
        const auto e = draft.step(i).value("exercise").toObject();
        if (i != step && e.value("document").toString() == file) return true;
        if (e.value("repair").toObject().value("solved").toString() == file) return true;
    }
    return false;
}

QString problemPattern(const QString &message)
{
    static const QRegularExpression special("([\\\\^$.|?*+()\\[\\]{}])");
    return message.trimmed().replace(special, "\\\\1");
}

MadeCheck compareRuns(const Tutorial::Exercise &e, const QStringList &answers, const QList<BlankRange> &ranges,
                      const Tutorial::EngineRun &solved, const Tutorial::EngineRun &start)
{
    using O = Tutorial::CheckReport::Outcome;
    const bool repair = e.repair.present();
    if (!repair) {
        const auto local = Tutorial::checkLocal(e, answers, ranges);
        if (local.outcome == O::TryAgain || local.outcome == O::Incomplete)
            return {false, "Your own answer is not accepted. " + local.message};
        if (local.outcome == O::CouldNotCheck) return {false, local.message};
    }
    for (const auto *run : {&solved, &start})
        if (run->infrastructure) return {false, "Could not check: " + (run->failure.isEmpty() ? QString("the engine did not run") : run->failure) + "."};
    if (!solved.accepted) {
        const QString why = solved.firstError.isEmpty() ? solved.failure : solved.firstError;
        return {false, QString(repair ? "The engine does not load the repaired file: " : "The engine does not load the file with your answers: ") + why};
    }
    if (const auto r = Tutorial::checkEngine(e, solved); r.outcome != O::Correct)
        return {false, QString(repair ? "The repaired file does not pass. " : "Your answers do not pass. ") + r.message};
    if (start.accepted && !e.engine.isEmpty() && Tutorial::checkEngine(e, start).outcome == O::Correct)
        return {false, repair ? "The faulty file passes too, so there is nothing to repair. Add a fault that the engine or a value below notices."
                              : "The file passes with the blanks empty too. Choose a value that the answers change."};
    if (start.accepted && e.engine.isEmpty()) {
        if (repair) return {false, "The engine loads the faulty file without an error, so there is nothing to repair. "
                                   "Add a fault that stops it, or a value that the engine must read."};
        const auto a = loadedChoices(solved.state), b = loadedChoices(start.state);
        const bool same = std::equal(a.begin(), a.end(), b.begin(), b.end(),
                                     [](const auto &x, const auto &y) { return x.path == y.path && x.value == y.value; });
        if (same) return {false, "The engine loads the file with the blanks empty too, and reads the same values. Choose text that the engine needs."};
    }
    const QString stop = start.firstError.isEmpty() ? start.failure : start.firstError;
    const QString says = start.accepted ? QString("the engine reads other values") : "the engine stops: " + stop;
    return {true, repair ? "The repaired file passes. With the fault " + says : "Your answers pass. With the blanks empty " + says};
}

} // namespace Learn
