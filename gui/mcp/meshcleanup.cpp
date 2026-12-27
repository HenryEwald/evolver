#include "meshcleanup.h"
#include "sessions.h"
#include "tools_core.h"
#include "../actions.h"
#include "../atomicwrite.h"
#include <QCryptographicHash>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QJsonDocument>
#include <QPointer>
#include <QTimer>
#include <QUrl>
#include <QUuid>
namespace Mcp {
namespace {
using namespace Fluid;
constexpr int kBatch = 200, kListedTrials = 40;
constexpr double kRestoreSeconds = 120;
QString digest(const QString &path)
{
    QFile file(path); QCryptographicHash hash(QCryptographicHash::Sha256);
    return file.open(QIODevice::ReadOnly) && file.size() > 0 && hash.addData(&file) ? QString::fromLatin1(hash.result().toHex()) : QString();
}
struct Checkpoint { QString path, sha256; CleanMesh mesh; };
class CleanupCase : public std::enable_shared_from_this<CleanupCase> {
public:
    using Next = std::function<void(const QString &)>;   // empty: succeeded
    SessionManager &sessions; QPointer<SessionManager> owner; QPointer<Workspace> w; QString session; CleanupRule rule; int maxTrials; double timeout; ToolContext ctx; ToolReply reply;
    CleanModel model; QString folder; QElapsedTimer clock; qint64 generation = 0, revision = 0;
    Checkpoint first, saved; QSet<int> rejected[2]; int limit[2] = {kBatch, kBatch}, turn = 0, trials = 0, accepted = 0, restores = 0; QJsonArray rows;
    CleanupCase(SessionManager &s, QString id, CleanupRule r, int n, double t, ToolContext c, ToolReply done)
        : sessions(s), owner(&s), w(s.find(id)), session(std::move(id)), rule(r), maxTrials(n), timeout(t), ctx(std::move(c)), reply(std::move(done)) {}
    void refuse(const QString &why) { reply({{{"error", why}}, why, {}, true}); }
    void start()
    {
        if (const auto why = rule.problem(); !why.isEmpty()) { refuse(why); return; }
        if (!w) { refuse("Unknown session"); return; }
        if (w->busy()) { refuse("busy"); return; }
        clock.start(); auto self = shared_from_this();
        w->queryNumericalState([self](QJsonObject state, QString why) {
            if (!why.isEmpty()) { self->refuse(why); return; }
            const auto m = cleanModel(state, &why);
            if (!m) { self->refuse(why); return; }
            self->model = *m; self->prepare();
        });
    }
    void prepare()
    {
        if (!w || !owner) { refuse("Session closed"); return; }
        folder = QDir(sessions.project).filePath("runs/mesh-cleanup-" + QUuid::createUuid().toString(QUuid::Id128).left(12)); QString why;
        if (!sessions.policy.canWrite(folder + "/cleanup.json", &why) || QFileInfo::exists(folder) || !QDir().mkpath(folder)) { refuse(why.isEmpty() ? "Cannot create the checkpoint folder" : why); return; }
        generation = w->generation(); revision = w->revision(); auto self = shared_from_this();
        list(false, [self](std::optional<CleanMesh> mesh, const QString &why) {
            if (why == "changed") { self->foreign(); return; }
            if (!mesh) { self->finish(self->ctx.cancelled() ? "cancelled" : "error", self->ctx.cancelled() ? "stopped" : "listing", why); return; }
            self->first.mesh = *mesh;
            if (const auto bad = cleanToleranceProblem(*mesh, *mesh, self->rule); !bad.isEmpty()) { self->finish("error", "tolerance", bad + " before cleanup. Relax the model first"); return; }
            self->checkpoint(*mesh, [self](const QString &why) {
                if (why == "changed") { self->foreign(); return; }
                if (!why.isEmpty()) { self->finish(self->ctx.cancelled() ? "cancelled" : "error", self->ctx.cancelled() ? "stopped" : "checkpoint", why); return; }
                self->first = self->saved; self->step();
            });
        });
    }
    // Restoring must finish after Stop or a spent budget, so it ignores both.
    void command(const QString &text, bool restoring, Next next)
    {
        if (!owner || !w) { next("Session closed"); return; }
        if (w->generation() != generation || w->revision() != revision) { next("changed"); return; }
        auto context = ctx; if (restoring) { context.cancelled = [] { return false; }; context.undo = true; }
        // A command longer than the whole project allowance is refused (FIX-260).
        const double left = restoring ? std::min(kRestoreSeconds, sessions.policy.budget.jobHours * 3600) : std::max(0.1, timeout - clock.elapsed() / 1000.0); auto self = shared_from_this();
        runWorkspaceCommand(sessions, session, text, context, [self, next](const ToolResult &r) {
            if (self->w) { self->generation = self->w->generation(); self->revision = self->w->revision(); }
            next(r.isError ? r.summary.isEmpty() ? QString("The engine command failed") : r.summary : QString());
        }, left, "mesh_cleanup");
    }
    void list(bool restoring, std::function<void(std::optional<CleanMesh>, const QString &)> done)
    {
        const auto path = QDir(folder).filePath("listing.txt"); QFile::remove(path); auto self = shared_from_this();
        command(cleanListCommand(model) + " >>> " + Actions::quoteString(path), restoring, [self, path, done](const QString &failed) {
            QFile file(path); QByteArray text; if (file.open(QIODevice::ReadOnly)) { text = file.readAll(); file.close(); }
            QFile::remove(path);
            if (!failed.isEmpty()) { done(std::nullopt, failed); return; }
            QString why; auto mesh = parseCleanMesh(QString::fromUtf8(text), self->model, &why); done(mesh, why);
        });
    }
    void checkpoint(const CleanMesh &mesh, Next next)
    {
        const auto path = QDir(folder).filePath(QString("checkpoint-%1.dmp").arg(accepted)); auto self = shared_from_this();
        if (QFileInfo::exists(path)) { next("The checkpoint file already exists"); return; }
        command("dump " + Actions::quoteString(path), false, [self, path, mesh, next](const QString &failed) {
            const auto sha = failed.isEmpty() ? digest(path) : QString();
            if (sha.isEmpty()) { next(failed.isEmpty() ? "The checkpoint was not written" : failed); return; }
            self->saved = {path, sha, mesh}; next({});
        });
    }
    void step()
    {
        if (ctx.cancelled()) { finish("cancelled", "stopped", "The cleanup was stopped"); return; }
        const char *done = accepted ? "improved" : "unchanged";
        if (clock.elapsed() >= timeout * 1000) { finish(done, "timeout", "The time limit was reached"); return; }
        // The operations take turns after a rejection, so one cannot use up the trials.
        const auto pick = [this] { return cleanupCandidates(saved.mesh, rule, CleanupOp(turn), rejected[turn], limit[turn]); };
        auto edges = pick();
        if (edges.isEmpty()) { turn = 1 - turn; edges = pick(); }
        const auto op = CleanupOp(turn);
        if (edges.isEmpty()) {
            const bool clean = cleanupMetric(saved.mesh, rule).total() == 0;
            finish(done, clean ? "clean" : "no_candidates", clean ? "No short edges or poor triangles are left" : "The defects left have no eligible edge, or their trials were rejected"); return;
        }
        if (trials >= maxTrials) { finish(done, "trial_limit", "The trial limit was reached"); return; }
        ++trials; ctx.progress(trials, 0, QString("Trial %1").arg(trials)); auto self = shared_from_this();
        command(cleanupCommand(saved.mesh, op, edges) + model.invalidate, false, [self, op, edges](const QString &failed) {
            if (failed == "changed") { self->foreign(); return; }
            if (!failed.isEmpty() || self->ctx.cancelled()) { self->abandon(op, edges, failed); return; }
            self->list(false, [self, op, edges](std::optional<CleanMesh> mesh, const QString &why) {
                if (why == "changed") { self->foreign(); return; }
                if (!mesh || self->ctx.cancelled()) { self->abandon(op, edges, why); return; }
                self->judge(op, edges, *mesh);
            });
        });
    }
    void judge(CleanupOp op, const QVector<int> &edges, const CleanMesh &mesh)
    {
        auto self = shared_from_this();
        if (unchangedMesh(saved.mesh, mesh, first.mesh, rule)) { row(op, edges, "no_change", "engine", "The engine declined the operation", nullptr); skip(edges); step(); return; }
        const auto verdict = judgeCleanup(saved.mesh, mesh, first.mesh, rule);
        if (!verdict.accepted) {
            restore([self, op, edges, verdict, mesh](const QString &why) {
                self->row(op, edges, restoreResult(why), verdict.cause, verdict.reason, &mesh);
                if (!why.isEmpty()) { self->halt(why); return; }
                self->skip(edges); self->step();
            });
            return;
        }
        ++accepted;
        checkpoint(mesh, [self, op, edges, verdict, mesh](const QString &why) {
            if (why == "changed") { self->foreign(); return; }
            // Without its own checkpoint the new state cannot be kept.
            if (!why.isEmpty()) { --self->accepted; self->abandon(op, edges, why); return; }
            self->row(op, edges, "accepted", {}, verdict.reason, &mesh);
            for (int k = 0; k < 2; ++k) { self->rejected[k].clear(); self->limit[k] = std::min(kBatch, 2 * self->limit[k]); }
            self->step();
        });
    }
    // A rejected batch is retried in halves; a single rejected edge is left out.
    // Positions stay valid because a verified restore keeps the element order.
    void skip(const QVector<int> &edges)
    {
        if (edges.size() > 1) limit[turn] = int(edges.size()) / 2; else rejected[turn].insert(edges[0]);
        turn = 1 - turn;
    }
    void abandon(CleanupOp op, const QVector<int> &edges, const QString &why)
    {
        const bool stopped = ctx.cancelled(); const auto reason = stopped ? QString("The cleanup was stopped") : why; auto self = shared_from_this();
        restore([self, op, edges, stopped, reason](const QString &bad) {
            self->row(op, edges, restoreResult(bad), stopped ? "stopped" : "engine_error", reason, nullptr);
            if (!bad.isEmpty()) self->halt(bad); else self->finish(stopped ? "cancelled" : "error", stopped ? "stopped" : "engine_error", reason);
        });
    }
    static QString restoreResult(const QString &why) { return why.isEmpty() ? "restored" : why == "changed" ? "not_restored" : "restore_failed"; }
    void restore(Next next)
    {
        if (!owner || !w) { next("The session closed"); return; }
        if (w->generation() != generation || w->revision() != revision) { next("changed"); return; }
        if (digest(saved.path) != saved.sha256) { next("The checkpoint file changed or is missing"); return; }
        load(next);
    }
    void load(Next next)
    {
        auto self = shared_from_this(); auto wait = std::make_shared<QElapsedTimer>(); wait->start();
        QPointer<QTimer> timer = new QTimer(&sessions); timer->setInterval(20); auto submitted = std::make_shared<bool>(false);
        const auto stop = [timer] { if (timer) { timer->stop(); timer->deleteLater(); } };
        QObject::connect(timer.data(), &QTimer::timeout, timer.data(), [self, wait, submitted, stop, next] {
            if (!self->w || !self->owner) { stop(); next("The session closed"); return; }
            if (wait->elapsed() > kRestoreSeconds * 1000) { stop(); next("The checkpoint did not load in time"); return; }
            if (self->w->busy()) return;
            if (!*submitted) {
                // A command that ran since the trial must not be overwritten (FIX-258).
                if (self->w->generation() != self->generation || self->w->revision() != self->revision) { stop(); next("changed"); return; }
                QString why;
                if (!self->w->loadModel(self->saved.path, &why)) { if (why == "busy") return; stop(); next("The checkpoint did not load: " + why); return; }
                *submitted = true; return;
            }
            stop();
            if (const auto why = self->w->error(); !why.isEmpty()) { next("The checkpoint did not load: " + why); return; }
            if (self->w->generation() == self->generation) { next("The engine did not load the checkpoint"); return; }
            self->generation = self->w->generation(); self->revision = self->w->revision();
            self->list(true, [self, next](std::optional<CleanMesh> mesh, const QString &why) {
                if (why == "changed") { next(why); return; }
                if (!mesh) { next("The restored model could not be read: " + why); return; }
                if (const auto bad = restoreProblem(self->saved.mesh, *mesh); !bad.isEmpty()) { next(bad); return; }
                ++self->restores; followBodies(self->first.mesh, self->saved.mesh, *mesh); self->saved.mesh = *mesh; next({});   // element numbers after the reload
            });
        });
        timer->start();
    }
    void row(CleanupOp op, const QVector<int> &edges, const QString &result, const QString &cause, const QString &reason, const CleanMesh *mesh)
    {
        QJsonObject o{{"trial", trials}, {"operation", op == CleanupOp::Collapse ? "collapse" : "swap"}, {"edges", edges.size()}, {"result", result}, {"cause", cause}, {"reason", reason}};
        if (mesh) o["measured"] = cleanupMetricJson(*mesh, first.mesh, rule);
        rows.append(o);
    }
    void foreign() { finish("halted", "model_changed", "Another command changed the model during cleanup. It was not restored"); }
    void halt(const QString &why) { if (why == "changed") foreign(); else finish("halted", "restore_failed", why + ". The model may hold a rejected trial. Load the checkpoint file"); }
    void finish(const QString &outcome, const QString &cause, const QString &reason)
    {
        const bool bad = outcome == "error" || outcome == "halted"; const auto exact = [](double x) { return QString::number(x, 'g', 17); };
        const auto file = [](const Checkpoint &c) { return c.path.isEmpty() ? QJsonValue(QJsonValue::Null) : QJsonValue(QJsonObject{{"file", QUrl::fromLocalFile(c.path).toString()}, {"sha256", c.sha256}}); };
        const QJsonValue none(QJsonValue::Null);
        QJsonObject o{{"outcome", outcome}, {"cause", cause}, {"reason", reason + "."}, {"trials_run", trials}, {"accepted", accepted}, {"restores_verified", restores},
            {"rule", QJsonObject{{"short_edge", std::isnan(rule.shortEdge) ? none : QJsonValue(exact(rule.shortEdge))}, {"poor_angle_deg", std::isnan(rule.poorAngle) ? none : QJsonValue(exact(rule.poorAngle))},
                {"collapse", rule.collapse}, {"swap", rule.swap}, {"volume_tolerance", exact(rule.volumeTolerance)}, {"constraint_tolerance", exact(rule.constraintTolerance)}}},
            {"before", first.mesh.facets.isEmpty() ? none : QJsonValue(cleanupMetricJson(first.mesh, first.mesh, rule))},
            {"after", first.path.isEmpty() || outcome == "halted" ? none : QJsonValue(cleanupMetricJson(saved.mesh, first.mesh, rule))},
            {"original_checkpoint", file(first)}, {"current_checkpoint", file(saved)}, {"relaxation_required", accepted > 0 || outcome == "halted"}, {"trials", rows}};
        if (w) { o["model_generation"] = QString::number(w->generation()); o["state_revision"] = QString::number(w->revision()); }
        const auto record = QDir(folder).filePath("cleanup.json"); QString lost;
        const bool written = AtomicWrite::replaceTogether({{record, QJsonDocument(o).toJson()}}, false, &lost);
        o["record"] = written ? QJsonValue(QUrl::fromLocalFile(record).toString()) : none;
        // Without the file this reply is the only trial history, so it stays whole (FIX-328).
        if (!written) o["record_error"] = lost;
        else if (rows.size() > kListedTrials) { auto last = rows; while (last.size() > kListedTrials) last.removeFirst(); o["trials"] = last; }
        if (bad) o["error"] = reason;
        reply({o, outcome + ": " + reason + "." + (written ? QString() : "\nThe cleanup record was not saved. trials lists every trial."), {}, bad});
    }
};
}
void runMeshCleanup(SessionManager &sessions, const QString &session, const CleanupRule &rule, int maxTrials, double timeout, ToolContext ctx, ToolReply reply)
{
    std::make_shared<CleanupCase>(sessions, session, rule, maxTrials, timeout, std::move(ctx), std::move(reply))->start();
}
}
