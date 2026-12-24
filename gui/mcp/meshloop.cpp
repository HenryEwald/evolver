#include "meshloop.h"
#include "meshcleanup.h"
#include "sessions.h"
#include "tools_core.h"
#include "../actions.h"
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QJsonDocument>
#include <QPointer>
#include <QUrl>
#include <QUuid>
namespace Mcp {
namespace {
using namespace Fluid;
class LoopCase : public std::enable_shared_from_this<LoopCase> {
public:
    using Next = std::function<void(const ToolResult &)>;
    SessionManager &sessions; QPointer<SessionManager> owner; QPointer<Workspace> w; QString session; MeshLoopRequest q; ToolContext ctx; ToolReply reply;
    QString wall, reset, folder; CleanModel model; LoopState at; QElapsedTimer clock; qint64 generation = 0, revision = 0;
    // The measurement of the mesh in the engine now. Any change clears it.
    std::optional<LoopReading> current; MeshVerdict verdict; CleanupMetric metric;
    QVector<CleanMesh> earlier; QJsonArray rows, cleanups; QJsonValue recovery;
    LoopCase(SessionManager &s, QString id, MeshLoopRequest r, ToolContext c, ToolReply done)
        : sessions(s), owner(&s), w(s.find(id)), session(std::move(id)), q(std::move(r)), ctx(std::move(c)), reply(std::move(done)) {}
    bool cleaning() const { return q.limits.cleanups > 0; }
    double left() const { return q.timeout - clock.elapsed() / 1000.0; }
    void refuse(const QString &why) { reply({{{"error", why}}, why, {}, true}); }
    void start()
    {
        if (const auto why = q.limits.problem(q.target, q.rule); !why.isEmpty()) { refuse(why); return; }
        if (!w) { refuse("Unknown session"); return; }
        if (w->busy()) { refuse("busy"); return; }
        w->adoptHostApply();   // so a hand Apply in the window counts too
        if (cleaning() && w->appliedStudy && w->appliedGeneration == w->generation()) {
            refuse("Cleanup reloads checkpoints, which would cut the link between this session and its applied design. Dump the model and open the dump in another session, or set max_cleanups to 0"); return;
        }
        clock.start(); auto self = shared_from_this();
        w->queryNumericalState([self](QJsonObject state, QString why) {
            if (!why.isEmpty()) { self->refuse(why); return; }
            const auto free = meshWallCondition(state, &why); if (!free) { self->refuse(why); return; }
            self->wall = *free; self->reset = convergenceReset(state);
            if (self->cleaning()) { const auto m = cleanModel(state, &why); if (!m) { self->refuse(why); return; } self->model = *m; }
            self->prepare();
        });
    }
    void prepare()
    {
        if (!w || !owner) { refuse("Session closed"); return; }
        folder = QDir(sessions.project).filePath("runs/mesh-loop-" + QUuid::createUuid().toString(QUuid::Id128).left(12)); QString why;
        if (!sessions.policy.canWrite(folder + "/loop.json", &why) || QFileInfo::exists(folder) || !QDir().mkpath(folder)) { refuse(why.isEmpty() ? "Cannot create the run folder" : why); return; }
        generation = w->generation(); revision = w->revision(); auto self = shared_from_this(); const auto path = QDir(folder).filePath("start.dmp");
        command("dump " + Actions::quoteString(path), [self, path](const ToolResult &r) {
            if (!self->proceed(r)) return;
            if (QFileInfo(path).size() <= 0) { self->finish("error", "engine_error", "The starting mesh was not saved"); return; }
            self->relax();
        });
    }
    void command(const QString &text, Next next)
    {
        if (!owner || !w) { finish("error", "engine_error", "The session closed"); return; }
        if (w->generation() != generation || w->revision() != revision) { finish("error", "model_changed", "Another command changed the model during the run"); return; }
        auto self = shared_from_this();
        runWorkspaceCommand(sessions, session, text, ctx, [self, next](const ToolResult &r) {
            if (self->w) { self->generation = self->w->generation(); self->revision = self->w->revision(); }
            next(r);
        }, std::max(0.1, left()), "mesh_loop");
    }
    // Ends the run after a failed, stopped or timed-out command.
    bool proceed(const ToolResult &r)
    {
        if (ctx.cancelled()) finish("cancelled", "stopped", "The run was stopped");
        else if (r.structured.value("outcome") == QJsonValue("timeout")) finish("incomplete", "time_budget", "The time limit was reached");
        else if (r.isError) finish("error", "engine_error", r.summary.isEmpty() ? "The engine command failed" : r.summary);
        else return true;
        return false;
    }
    void relax()
    {
        if (ctx.cancelled()) { finish("cancelled", "stopped", "The run was stopped"); return; }
        if (left() <= 0) { finish("incomplete", "time_budget", "The time limit was reached"); return; }
        ++at.cycle; ctx.progress(at.cycle, 0, QString("Cycle %1 of at most %2: relaxing").arg(at.cycle).arg(q.limits.cycles));
        const auto path = QDir(folder).filePath("listing.txt"); QFile::remove(path); auto self = shared_from_this();
        command(meshLoopCommand(wall, q.tolerance, q.limits.steps - at.stepsUsed, cleaning() ? &model : nullptr) + " >>> " + Actions::quoteString(path), [self, path](const ToolResult &r) {
            QFile file(path); QByteArray text; if (file.open(QIODevice::ReadOnly)) { text = file.readAll(); file.close(); }
            QFile::remove(path);
            if (!self->proceed(r)) return;
            QString why; const auto read = parseMeshLoop(QString::fromUtf8(text), self->cleaning() ? &self->model : nullptr, &why);
            if (!read) { self->finish("error", "listing", why); return; }
            self->measured(*read);
        });
    }
    void measured(const LoopReading &read)
    {
        current = read; verdict = judgeMesh(q.target, read.measure); at.stepsUsed += read.measure.steps; at.alternating = read.alternating; at.period = 0; at.defects = 0;
        if (read.mesh) {
            metric = cleanupMetric(*read.mesh, q.rule); at.defects = metric.total();
            // An unchanged cleanup reloads the same mesh; that is not a cycle.
            if (!at.cleanupSpent) for (int i = int(earlier.size()) - 1; i >= 0 && !at.period; --i)
                if (sameRelaxedMesh(earlier[i], *read.mesh, read.measure.maxEdge, q.tolerance)) at.period = int(earlier.size()) - i;
            if (!at.cleanupSpent) earlier << *read.mesh;
        }
        const auto next = decideMeshLoop(q.target, read.measure, verdict, q.limits, at);
        auto row = results(); row["cycle"] = at.cycle; row["action"] = next.action == LoopAction::Refine ? "refine" : next.action == LoopAction::Clean ? "cleanup" : "none"; row["current"] = true;
        rows.append(row);
        if (next.action == LoopAction::Stop) finish(next.outcome, next.cause, next.reason);
        else if (next.action == LoopAction::Refine) refine(); else clean();
    }
    // The mesh is about to change: no earlier measurement describes it.
    void invalidate()
    {
        current.reset(); verdict = {};
        for (int i = 0; i < rows.size(); ++i) { auto row = rows[i].toObject(); row["current"] = false; rows[i] = row; }
    }
    void refine()
    {
        invalidate(); at.cleanedLast = at.cleanupSpent = false; auto self = shared_from_this();
        command("{ 'r'" + reset + " }", [self](const ToolResult &r) { if (self->proceed(r)) self->relax(); });
    }
    void clean()
    {
        invalidate(); ++at.cleanupsUsed; at.cleanedLast = true; auto self = shared_from_this(); auto context = ctx;
        const int cycle = at.cycle; context.progress = [self, cycle](double, double, const QString &text) { self->ctx.progress(cycle, 0, QString("Cycle %1 of at most %2: cleanup, ").arg(cycle).arg(self->q.limits.cycles) + text.toLower()); };
        runMeshCleanup(sessions, session, q.rule, q.limits.trials, std::max(0.1, left()), context, [self](const ToolResult &r) {
            if (self->w) { self->generation = self->w->generation(); self->revision = self->w->revision(); }
            const auto o = r.structured; const auto outcome = o.value("outcome").toString(); QJsonObject row{{"cycle", self->at.cycle}};
            for (const auto &key : {"outcome", "cause", "reason", "trials_run", "accepted", "restores_verified", "before", "after", "record", "original_checkpoint", "current_checkpoint"}) row[key] = o.value(key);
            // Without its record the cleanup reply is the only trial history (FIX-328).
            if (o.contains("record_error")) for (const auto &key : {"record_error", "trials"}) row[key] = o.value(key);
            if (outcome == "halted") self->recovery = o.value("current_checkpoint");
            self->cleanups.append(row);
            if (outcome == "cancelled") { self->finish("cancelled", "stopped", "The run was stopped during cleanup"); return; }
            if (outcome != "improved" && outcome != "unchanged") { self->finish("error", outcome == "halted" ? "cleanup_halted" : "cleanup", o.value("reason").toString(r.summary)); return; }
            self->at.cleanupSpent = outcome == "unchanged"; self->relax();
        });
    }
    QJsonObject results() const
    {
        auto o = meshTargetJson(q.target, current->measure, verdict); for (const auto &key : {"outcome", "cause", "reason"}) o.remove(key);
        o["energy_value"] = std::isfinite(current->energy) ? QJsonValue(QString::number(current->energy, 'g', 17)) : QJsonValue(QJsonValue::Null);
        if (current->mesh) o["mesh_quality"] = QJsonObject{{"short_edges", metric.shortEdges}, {"poor_triangles", metric.poorTriangles}, {"smallest_free_angle_deg", QString::number(metric.minAngle, 'g', 17)}, {"shortest_free_edge", QString::number(metric.shortestEdge, 'g', 17)}};
        o["model_generation"] = QString::number(generation); o["state_revision"] = QString::number(revision); return o;
    }
    void finish(QString outcome, QString cause, QString reason)
    {
        // Both tests must describe the mesh in the engine at the end.
        if (outcome == "complete" && (!current || !w || w->generation() != generation || w->revision() != revision)) { outcome = "error"; cause = "model_changed"; reason = "The model changed after its last measurement"; }
        if (cause == "model_changed") invalidate();
        const QJsonValue none(QJsonValue::Null); const auto start = QDir(folder).filePath("start.dmp"); if (reason.endsWith('.')) reason.chop(1);
        QJsonObject o{{"outcome", outcome}, {"cause", cause}, {"reason", reason + "."}, {"final", current ? QJsonValue(results()) : none},
            {"used", QJsonObject{{"cycles", at.cycle}, {"steps", at.stepsUsed}, {"cleanups", at.cleanupsUsed}}},
            {"limits", QJsonObject{{"cycles", q.limits.cycles}, {"steps", q.limits.steps}, {"cleanups", q.limits.cleanups}, {"cleanup_trials", q.limits.trials}, {"facets", q.target.facetCap}, {"seconds", q.timeout}}},
            {"cycles", rows}, {"cleanups", cleanups}, {"start_mesh", QFileInfo(start).size() > 0 ? QJsonValue(QUrl::fromLocalFile(start).toString()) : none}};
        if (cause == "oscillation") o["oscillation"] = QJsonObject{{"level", at.period ? "mesh" : "energy"}, {"kind", at.period && at.period != 2 ? "repeated_state" : "two_cycle"}, {"period", at.period ? at.period : 2}};
        // The last accepted state, which start_mesh can predate (FIX-259).
        if (recovery.isObject()) o["current_checkpoint"] = recovery;
        const auto record = QDir(folder).filePath("loop.json"); QFile out(record); const auto bytes = QJsonDocument(o).toJson();
        o["record"] = out.open(QIODevice::WriteOnly | QIODevice::NewOnly) && out.write(bytes) == bytes.size() && out.flush() ? QJsonValue(QUrl::fromLocalFile(record).toString()) : none;
        const bool bad = outcome == "error"; if (bad) o["error"] = reason;
        reply({o, outcome + ": " + reason + ".", {}, bad});
    }
};
}
void runMeshLoop(SessionManager &sessions, const QString &session, const MeshLoopRequest &request, ToolContext ctx, ToolReply reply)
{
    std::make_shared<LoopCase>(sessions, session, request, std::move(ctx), std::move(reply))->start();
}
}
