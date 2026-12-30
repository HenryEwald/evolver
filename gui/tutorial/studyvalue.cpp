// Guided tutorials: results of the Study, Results, Sequence and Stability panels for try-it
// criteria and live values (see designvalue.h). It reads what the panels hold
// and starts nothing.
#include "tutorial/designvalue.h"
#include "agentdock.h"
#include "assist/chatqueue.h"
#include "automation.h"
#include "criticalpanel.h"
#include "export/sequencepanel.h"
#include "engine.h"
#include "fluid/limitsearchpanel.h"
#include "fluid/regime.h"
#include "fluid/regimepanel.h"
#include "fluid/regimesetup.h"
#include "fluid/regimeview.h"
#include "fluid/results.h"
#include "researchpanel.h"
#include "shell.h"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <cmath>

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

QString rowName(QString quantity)
{
    static const QRegularExpression between("[^A-Za-z0-9]+");
    return quantity.replace(between, "_");
}

std::optional<QString> sweepValue(Shell &shell, const QString &what)
{
    const auto &rows = shell.fluidSweepRows;
    const bool current = shell.engine && shell.fluidSweepHash == shell.design.sha256Hex()
                         && shell.fluidSweepSession == shell.engine->session
                         && shell.fluidSweepGeneration == shell.engine->stateGeneration;
    const bool any = current && (shell.fluidSweepActive || !rows.isEmpty());
    if (what == "result")
        return QString(!any ? "none" : shell.fluidSweepActive ? "running"
                       : shell.fluidSweepStatus.startsWith("Sweep finished") ? "done" : "stopped");
    if (!any) return std::nullopt;
    if (what == "rows") return QString::number(rows.size());
    const QString end = what.section('.', 0, 0), column = what.section('.', 1);
    if (rows.isEmpty() || (end != "first" && end != "last")) return std::nullopt;
    const auto &row = end == "first" ? rows.first() : rows.last();
    const double v = column == "value" ? row.value : column == "energy" ? row.energy : column == "liquidZ" ? row.liquidCentroid.z
                     : column == "gasZ" ? row.gasCentroid.z : NAN;
    return std::isfinite(v) ? std::optional<QString>(QString::number(v, 'g', 17)) : std::nullopt;
}

QByteArray mapFile(const QString &folder, const QString &name)
{
    QFile file(QDir(folder).filePath(name));
    return !folder.isEmpty() && file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

std::optional<QString> regimeValue(Shell &shell, const QString &what)
{
    if (regimeMapRunning(shell)) return what == "result" ? std::optional<QString>("running") : std::nullopt;
    const QString folder = shell.property("regimeResultsFolder").toString();
    const auto about = QJsonDocument::fromJson(mapFile(folder, "points.csv.json")).object();
    const bool any = about.value("design_sha256").toString() == Fluid::regimeRunDesign(shell.design).sha256Hex();
    if (what == "result")
        return QString(!any ? "none" : !about.value("complete").toBool() ? "partial"
                       : QFileInfo::exists(folder + "/winners.csv") ? "energy" : "existence");
    if (!any) return std::nullopt;
    const auto points = Fluid::regimePointsFromCsv(mapFile(folder, "points.csv"));
    if (what == "points") return QString::number(points.size());
    const auto name = [&](const QString &id) { const auto *f = shell.design.feature(id); return f ? f->name : id; };
    if (what == "cells" || what == "winners") {
        const auto winners = Fluid::regimeWinnersFromCsv(mapFile(folder, "winners.csv"));
        if (what == "cells") return QString::number(winners.size());
        QStringList names;
        for (const auto &w : winners) if (!names.contains(name(w.family))) names << name(w.family);
        names.sort();
        return names.isEmpty() ? QString("none") : names.join(", ");
    }
    const auto boundaries = Fluid::regimeBoundariesFromCsv(mapFile(folder, "boundaries.csv"));
    for (const auto &row : Fluid::regimeExistenceRows(points, boundaries, {})) {
        const QString at = "." + name(row.family).replace(QChar(32), QChar(95)) + "." + QString::number(row.theta);
        if (what == "lowCause" + at) return row.lowCause;
        if (what == "highCause" + at) return row.highCause;
        if (row.exists && what == "low" + at) return QString::number(row.vLow, 'g', 17);
        if (row.exists && what == "high" + at) return QString::number(row.vHigh, 'g', 17);
    }
    return std::nullopt;
}

// The report is reset with every change of the design or the engine, so what is held is current.
std::optional<QString> reportValue(Shell &shell, const QString &what)
{
    const auto &r = shell.fluidResults;
    if (r && shell.fluidResultsSource && what.startsWith(QLatin1String("row."))) {
        for (const auto &row : Fluid::resultRows(*r, shell.fluidResultsSource->units)) {
            bool number = false;
            row.value.toDouble(&number);
            if (number && rowName(row.quantity) == what.mid(4)) return row.value;
        }
        return std::nullopt;
    }
    if (what == "state") return QString(r ? "current" : "none");
    if (!r || !(r->sigma0 * r->L0 > 0)) return std::nullopt;
    const double unit = r->sigma0 * r->L0;   // the panel's force in units of tension times length
    const QString name = what.section('.', 1);
    double force = NAN;
    if (what.startsWith(QLatin1String("force."))) {
        for (const auto &w : r->walls)
            if (QString(w.name).replace(QChar(32), QChar(95)).startsWith(name + "_/_")) force = w.normalForce;
    } else if (what.startsWith(QLatin1String("workForce."))) {
        force = r->virtualForces.value(name, NAN);
    }
    return std::isfinite(force) ? std::optional<QString>(QString::number(force / unit, 'g', 17)) : std::nullopt;
}

std::optional<QString> agentValue(Shell &shell, const QString &what)
{
    const QString client = shell.automation ? shell.automation->client() : QString();
    if (what == "state") return QString(client.isEmpty() ? "none" : "attached");
    if (what == "client") return client.isEmpty() ? QString("none") : client;
    if (what == "project") return client.isEmpty() ? QString("none") : QFileInfo(shell.automation->log().project).fileName();
    if (what == "level") return assistConsent(shell);
    if (what == "messages" || what == "replies") {
        int count = 0;
        if (shell.chat)
            for (const auto &m : shell.chat->messages()) count += m.author == (what == "replies" ? "agent" : "user") && m.final;
        return QString::number(count);
    }
    return std::nullopt;
}

std::optional<QString> researchValue(Shell &shell, const QString &what)
{
    const auto *panel = static_cast<ResearchPanel *>(shell.findChild<QWidget *>("researchPanel"));
    const bool any = panel && panel->project;
    if (what == "project") return any ? QFileInfo(panel->directory()).fileName() : QString("none");
    if (!any) return std::nullopt;
    if (what == "selected") return panel->selectedTarget();
    if (what == "report") {
        const QDir root(panel->directory());
        const QFileInfo report(root.filePath("reports/replication.md")), manifest(root.filePath("research.json"));
        return QString(!report.exists() ? "none" : report.lastModified() < manifest.lastModified() ? "outdated" : "current");
    }
    const QString id = what.section('.', 1);
    for (const auto &t : panel->project->targets) {
        if (t.id != id) continue;
        if (what.startsWith(QLatin1String("status."))) return t.status;
        if (what.startsWith(QLatin1String("review."))) return QString(t.review.isEmpty() ? "open" : "approved");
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
    if (path.startsWith(QLatin1String("report."))) return reportValue(shell, what);
    if (path.startsWith(QLatin1String("sweep."))) return sweepValue(shell, what);
    if (path.startsWith(QLatin1String("regimeMap."))) return regimeValue(shell, what);
    if (path.startsWith(QLatin1String("agent."))) return agentValue(shell, what);
    if (path.startsWith(QLatin1String("research."))) return researchValue(shell, what);
    return std::nullopt;
}

QStringList studyPaths(Shell &shell)
{
    QStringList list;
    // The first of each group says whether the panel holds anything.
    const auto add = [&](const QString &group, const QStringList &names) {
        for (const auto &name : names) {
            const auto v = studyValue(shell, group + name);
            if (v && !v->isEmpty() && *v != "none") list << group + name;
            else if (name == names[0]) return;
        }
    };
    QStringList report{"state"};
    if (const auto &r = shell.fluidResults) {
        for (const auto &w : r->walls)
            if (const QString name = "force." + w.name.section(" / ", 0, 0).replace(QChar(32), QChar(95)); !report.contains(name)) report << name;
        for (const auto &offset : r->virtualForces.keys()) report << "workForce." + offset;
    }
    add("report.", report);
    add("stability.", {"verdict", "negative", "lowest", "newton", "mode", "surface", "perturb", "plusEnergy", "minusEnergy"});
    add("limitSearch.", {"result", "parameter", "lower", "upper", "width"});
    add("limitFamily.", {"result", "cases", "bracketed", "unresolved"});
    add("sweep.", {"result", "rows", "first.value", "first.energy", "first.liquidZ", "first.gasZ", "last.value", "last.energy", "last.liquidZ", "last.gasZ"});
    add("regimeMap.", {"result", "points", "cells", "winners"});
    add("sequence.", {"folder", "file", "state", "frames", "missing", "curvature"});
    add("agent.", {"state", "client", "project", "level", "messages", "replies"});
    add("research.", {"project", "selected", "report"});
    return list;
}

} // namespace Tutorial
