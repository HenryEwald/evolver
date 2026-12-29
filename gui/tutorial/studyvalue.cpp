// Guided tutorials: results of the Study, Sequence and Stability panels for try-it
// criteria and live values (see designvalue.h). It reads what the panels hold
// and starts nothing.
#include "tutorial/designvalue.h"
#include "criticalpanel.h"
#include "export/sequencepanel.h"
#include "fluid/limitsearchpanel.h"
#include "shell.h"
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonObject>

namespace Tutorial {

namespace {

std::optional<QString> limitValue(Shell &shell, const QString &what)
{
    QJsonObject r = limitSearchEvidence(shell);
    if (r.value("spec").toObject().value("design_sha256").toString() != shell.design.sha256Hex()) r = {};
    const bool crossing = r.value("qualified").toBool();
    if (what == "result") return QString(r.isEmpty() ? "none" : crossing ? "crossing" : "unresolved");
    if (r.isEmpty()) return std::nullopt;
    if (what == "parameter") return r.value("spec").toObject().value("parameter").toObject().value("name").toString("signed_bond");
    if (crossing && (what == "lower" || what == "upper" || what == "width")) return r.value("bracket").toObject().value(what).toString();
    return std::nullopt;
}

std::optional<QString> familyValue(Shell &shell, const QString &what)
{
    limitSearchEvidence(shell);   // takes over a job that has just ended
    const QJsonObject record = limitFamilyRecord(shell), r = record.value("result").toObject();
    if (what == "result") {
        if (record.value("running").toBool()) return QString("running");
        return r.value("job_state").toString("none");
    }
    if (r.value("job_state").toString().isEmpty()) return std::nullopt;   // no family has ended
    const auto rows = r.value("rows").toArray();
    if (what == "cases") return QString::number(rows.size());
    const QString status = what == "bracketed" ? "done" : what == "unresolved" ? "unresolved" : "";
    if (status.isEmpty()) return std::nullopt;
    int count = 0;
    for (const auto &row : rows) count += row.toObject().value("status").toString() == status;
    return QString::number(count);
}

std::optional<QString> sequenceValue(Shell &shell, const QString &what)
{
    const auto *c = SequenceController::of(&shell);
    const auto &frames = c->listing().frames;
    const int at = c->playback().current;
    const bool any = at >= 0 && at < frames.size();
    if (what == "folder") return c->folder().isEmpty() ? QString("none") : QFileInfo(c->folder()).fileName();
    if (what == "file") return any ? frames[at].name : QString("none");
    if (what == "state") return any ? QString(Sequence::stateLabel(frames[at].state)) : QString("none");
    if (what == "frames") return QString::number(frames.size());
    if (what == "missing") return QString::number(c->listing().missing);
    if (what == "curvature") {
        const auto *k = c->curvatureOf(c->shownFrame());
        if (k && k->problem.isEmpty()) return QString::number(k->mean, 'g', 17);
    }
    return std::nullopt;
}

} // namespace

std::optional<QString> studyValue(Shell &shell, const QString &path)
{
    const QString what = path.section('.', 1);
    if (path.startsWith(QLatin1String("limitSearch."))) return limitValue(shell, what);
    if (path.startsWith(QLatin1String("limitFamily."))) return familyValue(shell, what);
    if (path.startsWith(QLatin1String("sequence."))) return sequenceValue(shell, what);
    if (path.startsWith(QLatin1String("stability."))) return Critical::panelValue(shell, what);
    return std::nullopt;
}

} // namespace Tutorial
