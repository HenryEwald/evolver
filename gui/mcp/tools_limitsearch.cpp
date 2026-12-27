#include "tools_limitsearch.h"
#include "tools_criticalfill.h"
#include "tools_core.h"
#include "tools_study.h"
#include "interactive.h"
#include "sessions.h"
#include "jobs.h"
#include "runstore.h"
#include "schema.h"
#include "../actions.h"
#include <QTemporaryDir>
#include "../fluid/bodyextent.h"
#include "../fluid/datafiledoc.h"
#include "../fluid/generator.h"
#include "../fluid/limitadapter.h"
#include <QCryptographicHash>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QTimer>
#include <QUrl>
#include <cmath>

namespace Mcp {
namespace {
using namespace Fluid;
namespace L = Fluid::Limit;
ToolResult failure(const QString &why)
{
    QJsonObject result{{"error", why}};
    if (why == "over_budget" || why.startsWith("budget:")) { result["needs_confirmation"] = true; result["kind"] = "over_budget"; }
    return {result, why, {}, true};
}
QString sha256(const QByteArray &bytes) { return QString::fromLatin1(QCryptographicHash::hash(bytes, QCryptographicHash::Sha256).toHex()); }
const char *axisName(int axis) { return axis == 0 ? "x" : axis == 1 ? "y" : "z"; }
const char *deliveryName(L::Delivery d)
{
    switch (d) { case L::Delivery::Accepted: return "accepted"; case L::Delivery::Duplicate: return "duplicate"; case L::Delivery::Stale: return "stale"; default: return "conflict"; }
}
const char *statusName(L::AttemptStatus s)
{
    switch (s) { case L::AttemptStatus::Reserved: return "reserved"; case L::AttemptStatus::Completed: return "completed"; case L::AttemptStatus::Failed: return "failed"; default: return "cancelled"; }
}
QJsonObject link(const QString &path, const QString &name) { return {{"type", "resource_link"}, {"uri", QUrl::fromLocalFile(path).toString()}, {"name", name}, {"mimeType", "application/json"}}; }

// Row key of the searched value. "gas_volume" already names the solved volume
// of a row, so every search other than signed Bo records its request as "value".
QString valueKey(const QString &parameter) { return parameter == "gas_volume" || parameter == "runtime_parameter" ? "value" : "bond"; }
// The three A2 adapters behind one probe path.
std::optional<FluidDesign> probeDesign(const LimitSearchRequest &r, double value, QString *why)
{
    if (r.gasVolume()) return withGasVolume(r.design, r.gasId, value, why);
    if (r.runtime) return withRuntimeParameter(r.design, *r.runtime, value, why);
    return withSignedBond(r.design, value, why);
}
QString verifyGenerated(const LimitSearchRequest &r, const GeneratedStudy &study, double value)
{
    if (r.gasVolume()) return study.bodyFeatures.value(r.body) == r.gasId ? verifyGeneratedVolume(study, r.body, value) : "Regenerated body " + r.body + " is not the searched gas";
    if (r.runtime) {
        const auto *f = r.design.feature(study.bodyFeatures.value(r.body));
        return f && (f->id == r.gas || f->name == r.gas) ? verifyGeneratedRuntime(study, *r.runtime, value) : "Regenerated body " + r.body + " is not the measured gas";
    }
    return {};
}
QString verifyApplied(const LimitSearchRequest &r, const GeneratedStudy &study, double value, const QJsonObject &state)
{
    if (r.gasVolume()) return verifyAppliedVolume(study, r.body, value, state);
    if (r.runtime) return verifyAppliedRuntime(study, *r.runtime, value, state);
    return verifyAppliedBond(study, state);
}
QJsonObject probeRecord(const LimitSearchRequest &r, const FluidDesign &copy, const GeneratedStudy &study, double value)
{
    if (r.gasVolume()) return gasVolumeRecord(copy, study, r.gasId, r.body, value);
    if (r.runtime) return runtimeRecord(copy, study, *r.runtime, value);
    return signedBondRecord(copy, study, value);
}
// Neighbouring volumes this close map to one sphere radius (cube root).
constexpr double kGasVolumeSpacing = 64 * std::numeric_limits<double>::epsilon();

// ------------------------------------------------------------------ driver
struct Driver : std::enable_shared_from_this<Driver> {
    QPointer<JobManager> manager; JobHandle &job; L::Search search; LimitProbeRunner runner;
    std::function<void(L::Search, QJsonArray, QString)> done; QJsonArray rows; int pending = 0; bool finished = false;
    LimitProgress recorded;
    explicit Driver(JobHandle &h) : job(h) {}
    void finish()
    {
        if (finished || !manager) return;
        finished = true; done(search, rows, search.state == "done" ? QString() : QString::fromStdString(search.reason));
    }
    void next()
    {
        if (!manager || finished) return;
        if (job.cancelled() && !search.terminal()) L::cancel(search);
        const auto batch = L::reserve(search);
        if (batch.empty()) { if (pending == 0) finish(); return; }
        pending += int(batch.size()); auto self = shared_from_this();
        for (const auto &request : batch) {
            auto once = std::make_shared<bool>(false);
            runner(request, [self, once, request](LimitProbeOutcome o) {
                if (*once || !self->manager || self->finished) return;   // repeated completion callback
                *once = true; --self->pending;
                auto row = o.row;
                row["probe"] = QString::fromStdString(request.probeId); row["attempt_id"] = QString::fromStdString(request.attemptId);
                row["attempt"] = request.attempt; row[valueKey(QString::fromStdString(self->search.spec.domain.name))] = exactDecimal(request.parameter); row["seconds"] = o.seconds;
                // Stop may arrive after publication while the private worker closes.
                // Invalidate reservations before delivery, including the last midpoint.
                if (self->job.cancelled() && !self->search.terminal()) L::cancel(self->search);
                if (self->search.ledger.cancelled()) {
                    self->search.ledger.chargeCancelled(request.attemptId, o.seconds);
                    o.retryable = false;
                }
                L::Delivery d;
                if (o.completed) {
                    auto s = o.sample; s.attemptId = request.attemptId; s.branch = self->search.spec.branch; s.specDigest = s.specDigest.empty() ? self->search.spec.specDigest : s.specDigest;
                    d = L::record(self->search, s, o.seconds);
                    row["side"] = L::sideName(s.side);
                } else {
                    d = L::recordFailure(self->search, request.attemptId, o.failure.toStdString(), o.retryable, o.seconds);
                    row["failure"] = o.failure; row["retryable"] = o.retryable;
                }
                row["delivery"] = deliveryName(d); row["search_state"] = QString::fromStdString(self->search.state);
                self->rows.append(row);
                if (self->recorded) {
                    const auto &s = self->search;
                    QJsonObject bounds;
                    if (s.bracketed) bounds = {{"lower", exactDecimal(s.lo)}, {"upper", exactDecimal(s.hi)}, {"width", exactDecimal(s.hi - s.lo)}};
                    self->recorded(self->rows, bounds);
                }
                if (!self->job.cancelled()) self->job.setProgress(self->rows.size(), 0, "Limit-search attempts recorded");
                QTimer::singleShot(0, self->manager.data(), [self] { self->next(); });
            });
        }
    }
};

// --------------------------------------------------------------- execution
struct Attempt {
    L::Request request; RunRecord record; double began = 0; QString lane, stage = "prepare"; QPointer<Workspace> w;
    std::unique_ptr<L::WorkerWatch> watch; QTimer *timer = nullptr; qint64 transcriptBytes = -1;
    double lastActivity = 0;
    std::shared_ptr<const GeneratedStudy> study; FluidDesign design; QByteArray model; QJsonObject state, row;
    std::function<void(LimitProbeOutcome)> done; bool finished = false;
};
struct Execution : std::enable_shared_from_this<Execution> {
    SessionManager &sessions; EnginePool &pool; JobManager &jobs; JobHandle &job; RunStore store;
    QPointer<SessionManager> owner; QPointer<JobManager> manager; LimitSearchRequest req; ToolContext ctx; QString root;
    QVector<std::shared_ptr<Attempt>> live; double savedSeconds = 0;
    // A5 family mode: the finished Search goes back to the family driver
    // instead of ending the job; baseSeconds carries earlier searches' charge.
    std::function<void(L::Search, QString, QString)> onEnd; double baseSeconds = 0;
    QJsonArray endRows;   // the published probe rows, read by onEnd (A3 span)
    struct Frozen { QString model, commands, engine; };
    QMap<QString, Frozen> first;   // B2: identity of each probe's first attempt
    Execution(SessionManager &s, EnginePool &p, JobManager &j, JobHandle &h) : sessions(s), pool(p), jobs(j), job(h), store(s.project), owner(&s), manager(&j) {}
    bool alive() const { return owner && manager; }
    std::vector<L::StagePolicy> stages() const
    {
        // A solve prints every iteration; preparation, measurement and
        // publication are short. Each stage has its own silence allowance.
        return {{"prepare", std::min(req.silenceSeconds, 300.0)}, {"load", std::min(req.silenceSeconds, 300.0)}, {"solve", req.silenceSeconds},
                {"measure", std::min(req.silenceSeconds, 120.0)}, {"publish", std::min(req.silenceSeconds, 120.0)}};
    }
    LimitProgress progress;
    QJsonArray recorded;
    QJsonObject interval;
    int completed = 0;
    void report(double now)
    {
        if (job.cancelled()) return;
        QStringList lines;
        for (const auto &a : live)
            lines << QString("%1  %2  %3/%4 s  last activity %5 s ago")
                .arg(QString::fromStdString(a->request.attemptId), a->stage)
                .arg(now - a->began, 0, 'f', 1).arg(req.hardSeconds).arg(now - a->lastActivity, 0, 'f', 1);
        double idle = live.isEmpty() ? 0 : now;
        for (const auto &a : live) idle = std::min(idle, now - a->lastActivity);
        job.setProgress(completed, 0, lines.join("\n"), idle);
        if (progress) {
            auto rows = recorded;
            for (const auto &a : live) {
                QJsonObject row{{"attempt_id", QString::fromStdString(a->request.attemptId)},
                    {"run_id", a->record.id}, {valueKey(req.parameter), exactDecimal(a->request.parameter)},
                    {"stage", a->stage}, {"seconds", now - a->began}, {"idle_s", now - a->lastActivity}};
                // A replacement shows its verified inputs as soon as the check passes.
                if (a->row.contains("retry_verified")) row["retry_verified"] = a->row["retry_verified"];
                rows.append(row);
            }
            progress(rows, interval);
        }
    }
    void enter(const std::shared_ptr<Attempt> &a, const QString &stage)
    {
        a->stage = stage;
        a->lastActivity = job.elapsedSeconds();
        a->watch->enter(stage.toStdString(), a->lastActivity);
        auto log = a->row.value("stage_log").toArray();
        log.append(QJsonObject{{"stage", stage}, {"elapsed_s", a->lastActivity - a->began}});
        a->row["stage_log"] = log;
        report(a->lastActivity);
    }
    void start()
    {
        std::weak_ptr<Execution> weak = shared_from_this();
        job.engineSeconds = [weak] {
            const auto self = weak.lock(); if (!self) return 0.0;
            double total = self->baseSeconds + self->savedSeconds; for (const auto &a : self->live) total += self->job.elapsedSeconds() - a->began; return total;
        };
        store.diskGb = sessions.policy.budget.diskGb; QString folder; root = store.create("limit_search", &folder);
        if (root.isEmpty()) { if (onEnd) onEnd({}, {}, "storage: " + store.error()); else job.fail(store.error(), failure(store.error()).structured); return; }
        // Durability: persist the frozen spec before any attempt is reserved.
        if (!store.writeArtifact(root, "spec.json", QJsonDocument(req.frozen).toJson())) { failPublication(store.error()); return; }
        auto self = shared_from_this();
        driveLimitSearch(jobs, job, L::start(req.spec), [self](const L::Request &r, auto done) { self->probe(r, done); },
                         [self](L::Search s, QJsonArray rows, QString why) { self->stop(s, rows, why); },
                         [self](QJsonArray rows, QJsonObject bounds) {
                             if (!self->progress) return;
                             self->recorded = rows;
                             self->interval = bounds;
                             self->report(self->job.elapsedSeconds());
                         });
    }
    void probe(const L::Request &r, std::function<void(LimitProbeOutcome)> done)
    {
        auto a = std::make_shared<Attempt>(); a->request = r; a->began = job.elapsedSeconds(); a->done = done;
        a->watch = std::make_unique<L::WorkerWatch>(a->began, req.hardSeconds, stages());
        live.append(a);
        enter(a, "prepare");
        QString why; const auto copy = probeDesign(req, r.parameter, &why);
        if (!copy) { finish(a, why, false); return; }
        a->design = *copy; a->study = std::make_shared<GeneratedStudy>(toolStudy(*copy, ctx));
        if (!a->study->errors.isEmpty()) { finish(a, "Generation failed: " + a->study->errors.join("; "), false); return; }
        const auto generated = verifyGenerated(req, *a->study, r.parameter);
        if (!generated.isEmpty()) { finish(a, generated, false); return; }
        QStringList problems; a->model = writeDesignFile(copy->userText, emitDatafile(*a->study), copy->hasGeometry() ? &*copy : nullptr, &problems);
        if (!problems.isEmpty() || a->model.isEmpty()) { finish(a, "Generation failed: " + problems.join("; "), false); return; }
        QString folder; a->record.id = store.create("limit_search_probe", &folder); a->record.kind = "limit_search_probe"; a->record.designSha256 = copy->sha256Hex();
        a->record.time = QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs); a->record.schedule = req.command; a->record.replay = "not_run";
        a->record.paramsJson = QString::fromUtf8(QJsonDocument(QJsonObject{{valueKey(req.parameter), exactDecimal(r.parameter)}, {"attempt_id", QString::fromStdString(r.attemptId)}, {"search", root}}).toJson(QJsonDocument::Compact));
        if (a->record.id.isEmpty()) { finish(a, "storage: " + store.error(), false); return; }
        const auto mapping = probeRecord(req, *copy, *a->study, r.parameter);
        const QByteArray commands = (req.command + ";\n" + settleCommand(*a->study, a->design, req.schedule) + "fluid_report();\nprintf \"EVOLVER_REPLAY_ENERGY %21.17g\\n\", total_energy;\n").toUtf8();
        if (!store.writeArtifact(a->record.id, "model.fe", a->model) || !store.writeArtifact(a->record.id, "run.cmd", commands)
            || !store.writeArtifact(a->record.id, "mapping.json", QJsonDocument(mapping).toJson())) { finish(a, "storage: " + store.error(), false); return; }
        if (job.cancelled()) { finish(a, "Stopped by user", false); return; }
        const QString probeId = QString::fromStdString(r.probeId);
        const Frozen frozen{store.artifactHash(a->record.id, "model.fe"), store.artifactHash(a->record.id, "run.cmd"), {}};
        if (r.attempt == 1) first.insert(probeId, frozen);
        else if (!verifyRetry(a, frozen, false)) return;
        auto *w = pool.acquire(&why);
        if (!w) { finish(a, why.startsWith("budget") ? "over_budget" : why, false); return; }
        a->w = w; a->lane = sessions.addWorkspace(w); a->transcriptBytes = QFileInfo(w->transcriptPath()).size();
        watch(a);
        auto self = shared_from_this(); enter(a, "load");
        awaitStudyReady(sessions, w, ctx, [self, a](QString why) {
            if (!self->alive() || a->finished) return;
            const QString path = self->store.artifactPath(a->record.id, "model.fe");
            if (!why.isEmpty() || !a->w || !a->w->replaceDesign(a->design, "Limit search probe", &why) || !a->w->loadModel(path, &why)) { self->fail(a, why.isEmpty() ? "Worker closed during load" : why); return; }
            awaitStudyReady(self->sessions, a->w, self->ctx, [self, a](QString why) {
                if (!self->alive() || a->finished) return;
                if (!why.isEmpty() || !a->w) { self->fail(a, why.isEmpty() ? "Worker closed during load" : why); return; }
                a->w->appliedStudy = a->study; a->w->appliedDesign = a->design; a->w->appliedGeneration = a->w->generation();
                a->record.engineBuild = a->w->engineBuild();
                const QString probeId = QString::fromStdString(a->request.probeId);
                QFile cmd(self->store.artifactPath(a->record.id, "run.cmd"));
                if (!cmd.open(QIODevice::ReadOnly)) { self->finish(a, "storage: " + cmd.errorString(), false); return; }
                const auto commands = cmd.readAll();
                const Frozen loaded{self->store.artifactHash(a->record.id, "model.fe"), sha256(commands), a->record.engineBuild};
                if (a->request.attempt == 1) {
                    auto &original = self->first[probeId];
                    if (loaded.model.isEmpty() || loaded.model != original.model || loaded.commands != original.commands) {
                        self->finish(a, "Recorded probe source or commands changed during load", false); return;
                    }
                    original.engine = loaded.engine;
                } else if (!self->verifyRetry(a, loaded, true)) return;
                self->enter(a, "solve");
                runWorkspaceCommand(self->sessions, a->lane, QString::fromUtf8(commands), self->ctx, [self, a](ToolResult r) {
                    if (!self->alive() || a->finished) return;
                    if (r.isError || !a->w) { self->fail(a, r.summary); return; }
                    self->measure(a);
                }, self->req.hardSeconds);
            });
        });
    }
    // B2: a replacement must load the same source closure and commands on the
    // same engine build, with time left; otherwise it fails without retry.
    bool verifyRetry(const std::shared_ptr<Attempt> &a, const Frozen &now, bool loaded)
    {
        const auto was = first.value(QString::fromStdString(a->request.probeId));
        L::RetryEvidence e; e.verdict = L::Verdict::Exited; e.cancelled = job.cancelled(); e.retriesUsed = 0; e.retriesAllowed = req.spec.retriesPerProbe;
        e.sourceClosure = was.model.toStdString(); e.retrySourceClosure = now.model.toStdString();
        e.commandsHash = was.commands.toStdString(); e.retryCommandsHash = now.commands.toStdString();
        e.engineBuild = loaded ? was.engine.toStdString() : "pending";
        e.retryEngineBuild = loaded ? now.engine.toStdString() : "pending";
        e.remainingSeconds = sessions.policy.budget.jobHours * 3600 - jobs.runtimeSeconds(); e.requiredSeconds = std::min(req.hardSeconds, e.remainingSeconds > 0 ? e.remainingSeconds : req.hardSeconds);
        const auto refusal = L::retryRefusal(e);
        if (refusal.empty()) {
            if (loaded) a->row["retry_verified"] = true;
            return true;
        }
        finish(a, "retry refused: " + QString::fromStdString(refusal), false); return false;
    }
    // B1: read-only liveness. Transcript growth is engine output; nothing is
    // submitted to the engine and the watch never extends the hard deadline.
    void watch(const std::shared_ptr<Attempt> &a)
    {
        a->timer = new QTimer(owner.data()); a->timer->setInterval(250);
        std::weak_ptr<Execution> weak = shared_from_this();
        QObject::connect(a->timer, &QTimer::timeout, a->timer, [weak, a] {
            const auto self = weak.lock(); if (!self || a->finished) return;
            const double now = self->job.elapsedSeconds();
            if (a->w) { const qint64 bytes = QFileInfo(a->w->transcriptPath()).size(); if (bytes != a->transcriptBytes) { a->transcriptBytes = bytes; a->lastActivity = now; a->watch->activity(now); } }
            self->report(now);
            if (self->job.cancelled()) a->watch->stop(now);
            else if (!a->w && a->stage != "prepare") a->watch->exited(now, -1);
            const auto v = a->watch->poll(now);
            if (v == L::Verdict::Live) return;
            if (a->w) a->w->cancel();
            self->finish(a, QString(L::verdictName(v)) + " during " + a->stage, L::retryableVerdict(v));
        });
        a->timer->start();
    }
    void measure(const std::shared_ptr<Attempt> &a)
    {
        enter(a, "measure"); auto self = shared_from_this(); auto w = a->w;
        w->queryNumericalState([self, a](QJsonObject state, QString why) {
            if (!self->alive() || a->finished) return;
            a->state = state;
            if (!why.isEmpty() || !a->w) { self->fail(a, why.isEmpty() ? "Worker closed" : why); return; }
            const QString applied = verifyApplied(self->req, *a->study, a->request.parameter, state);
            if (!applied.isEmpty()) { self->finish(a, applied, false); return; }
            const auto convergence = probeConvergence(state, *a->study, a->design, self->req.schedule);
            a->row["converged"] = convergence.value_or(false); a->row["convergence_known"] = convergence.has_value();
            a->row["convergence_criterion"] = probeCriterion(*a->study, a->design, self->req.schedule);
            a->row["energy"] = state.value("total_energy"); a->row["model_generation"] = QString::number(a->w->generation()); a->row["state_revision"] = QString::number(a->w->revision());
            for (const auto &v : state.value("bodies").toArray()) if (v.toObject().value("ordinal").toString() == self->req.body) a->row["gas_volume"] = v.toObject().value("volume");
            auto reader = std::make_shared<BodyExtentReader>(self->req.body, ExtentModel::fromState(state, a->w->capabilities(), a->w->generation(), a->w->revision(), self->req.lengthUnit));
            if (reader->failed()) { self->finish(a, reader->error(), false); return; }
            self->page(a, reader, "facet", 0);
        });
    }
    void page(const std::shared_ptr<Attempt> &a, std::shared_ptr<BodyExtentReader> reader, const QString &type, int offset)
    {
        if (!a->w) { fail(a, "Worker closed during measurement"); return; }
        auto self = shared_from_this();
        a->w->queryElements({{"type", type}, {"offset", QString::number(offset)}, {"limit", "200"}}, [self, a, reader, type, offset](QJsonObject page, QString why) {
            if (!self->alive() || a->finished) return;
            if (!why.isEmpty() || !a->w) { self->fail(a, why.isEmpty() ? "Worker closed during measurement" : why); return; }
            a->lastActivity = self->job.elapsedSeconds();
            a->watch->activity(a->lastActivity);
            const qint64 revision = a->w->revision();
            if (!(type == "facet" ? reader->facetPage(page, revision) : reader->vertexPage(page, revision))) { self->finish(a, reader->error(), false); return; }
            if (page.value("more").toBool()) {
                bool ok = false; const int next = page.value("next_offset").toString().toInt(&ok);
                if (!ok || next <= offset) { self->finish(a, "Nonadvancing element page", false); return; }
                self->page(a, reader, type, next); return;
            }
            if (type == "facet") { self->page(a, reader, "vertex", 0); return; }
            const auto extent = reader->finish();
            if (!extent) { self->finish(a, reader->error(), false); return; }
            const auto extreme = *extremeOf(*extent, self->req.axis, self->req.maximum);
            const auto c = L::classify(extreme.value, self->req.plane, self->req.tolerance);
            a->row["extreme"] = extreme.text; a->row["extreme_vertex"] = extreme.vertex; a->row["extent"] = extent->toJson();
            a->row["signed_distance"] = std::isfinite(c.signedDistance) ? QJsonValue(exactDecimal(c.signedDistance)) : QJsonValue(QJsonValue::Null);
            L::Sample s; s.runId = a->record.id.toStdString(); s.parameter = a->request.parameter; s.side = c.side; s.sideReason = c.reason.empty() ? std::string() : c.reason;
            s.convergenceKnown = a->row["convergence_known"].toBool(); s.converged = a->row["converged"].toBool(); s.specDigest = self->req.spec.specDigest;
            self->saveDump(a, s);
        });
    }
    void saveDump(const std::shared_ptr<Attempt> &a, L::Sample s)
    {
        enter(a, "dump");
        // Keep partial engine output separate from the budget-checked artifact.
        const auto target = store.artifactPath(a->record.id, "solved.dmp");
        QString why;
        if (target.isEmpty() || !sessions.policy.canWrite(target, &why)) {
            finish(a, "storage: " + (target.isEmpty() ? store.error() : why), false); return;
        }
        auto temp = std::make_shared<QTemporaryDir>(target + "-XXXXXX");
        if (!temp->isValid()) { finish(a, "storage: " + temp->errorString(), false); return; }
        const auto path = temp->filePath("state.dmp");
        if (!sessions.policy.canWrite(path, &why)) { finish(a, "storage: " + why, false); return; }
        auto self = shared_from_this();
        runWorkspaceCommand(sessions, a->lane, "dump " + Actions::quoteString(path) + "\n", ctx,
            [self, a, s, temp, path](ToolResult r) {
                if (!self->alive() || a->finished) return;
                if (r.isError || !a->w) {
                    self->fail(a, r.summary, "dump: "); return;
                }
                if (QFileInfo(path).size() <= 0) { self->finish(a, "storage: missing or empty dump", false); return; }
                if (!self->store.copyArtifact(a->record.id, "solved.dmp", path)) {
                    self->finish(a, "storage: " + self->store.error(), false); return;
                }
                temp->remove();
                self->publish(a, s);
            }, req.hardSeconds);
    }
    void publish(const std::shared_ptr<Attempt> &a, const L::Sample &s)
    {
        enter(a, "publish");
        a->row["run_id"] = a->record.id; a->row["side"] = L::sideName(s.side);
        const auto dumpHash = store.artifactHash(a->record.id, "solved.dmp");
        if (dumpHash.isEmpty()) { finish(a, "storage: " + store.error(), false); return; }
        a->row["provenance"] = QJsonObject{{"dump_sha256", dumpHash}, {"datafile_sha256", store.artifactHash(a->record.id, "model.fe")}, {"commands_sha256", store.artifactHash(a->record.id, "run.cmd")},
                                           {"design_sha256", a->design.sha256Hex()}, {"engine_build", a->record.engineBuild}, {"spec_sha256", QString::fromStdString(req.spec.specDigest)}};
        if (store.artifactHash(a->record.id, "model.fe") != sha256(a->model)) { finish(a, "Recorded probe source changed", false); return; }
        const double seconds = job.elapsedSeconds() - a->began;
        ToolResult output{a->row, {}, {}, false};
        const auto recorded = recordStudyRun(sessions, store, a->record, {}, a->w ? a->w->transcriptPath() : QString(), a->state, output, seconds);
        if (recorded.structured.value("run_id") != a->record.id) { finish(a, "storage: " + recorded.summary, false); return; }
        const auto transcriptHash = store.artifactHash(a->record.id, "transcript.txt");
        if (transcriptHash.isEmpty()) { finish(a, "storage: " + store.error(), false); return; }
        a->row["transcript_sha256"] = transcriptHash;
        LimitProbeOutcome o; o.completed = true; o.sample = s; o.seconds = seconds; o.row = a->row;
        complete(a, o);
    }
    QString settle(const QString &id, const QString &state, double seconds)
    {
        auto status = store.readJson(id, "status.json");
        if (!status) return store.error();
        if (status->value("id") != id || status->value("kind") != "evolver-mcp-run"
            || status->value("status") != "queued")
            return "Unexpected limit search status for " + id;
        (*status)["status"] = state;
        (*status)["elapsed_s"] = seconds;
        if (!store.writeArtifact(id, "status.json", QJsonDocument(*status).toJson(), true)) return store.error();
        return {};
    }
    void failPublication(QString why)
    {
        const auto error = settle(root, "failed", 0);
        if (!error.isEmpty()) why += "; " + error;
        if (onEnd) { onEnd({}, root, "storage: " + why); return; }
        job.fail(why, failure(why).structured);
    }
    // FIX-435: a worker that is gone ends the attempt as an exit in every stage,
    // so the retry policy applies while loading and measuring as it does in a
    // solve. A live worker that reports an error, such as a refused model, does not.
    void fail(const std::shared_ptr<Attempt> &a, const QString &why, const QString &label = {})
    {
        const bool lost = !a->w || a->w->error() == "Engine exited or failed";
        finish(a, (lost ? QString("worker_exit: ") : label) + why, lost);
    }
    void finish(const std::shared_ptr<Attempt> &a, const QString &why, bool retryable)
    {
        if (a->finished) return;
        // Command callbacks can arrive before the next watchdog tick.
        const double now = job.elapsedSeconds();
        if (job.cancelled()) a->watch->stop(now);
        else if (retryable) a->watch->exited(now, -1);
        const auto verdict = a->watch->poll(now);
        LimitProbeOutcome o; o.failure = why; o.seconds = now - a->began;
        o.retryable = retryable && !job.cancelled() && L::retryableVerdict(verdict);
        o.row = a->row; o.row["run_id"] = a->record.id; o.row["stage"] = a->stage;
        o.row["verdict"] = verdict == L::Verdict::Live ? "failed" : L::verdictName(verdict);
        // Preserve failed attempts as evidence without pretending they replay.
        if (!a->record.id.isEmpty()) {
            const auto id = a->record.id;
            const auto transcript = a->w ? a->w->transcriptPath() : QString();
            auto storageFailure = [&] {
                o.retryable = false;
                o.failure += "; storage: " + store.error();
            };
            if (!transcript.isEmpty() && QFileInfo::exists(transcript)) {
                if (!store.copyArtifact(id, "attempt-log.txt", transcript)) storageFailure();
                else {
                    const auto hash = store.artifactHash(id, "attempt-log.txt");
                    if (hash.isEmpty()) storageFailure();
                    else o.row["attempt_log_sha256"] = hash;
                }
            }
            auto failureRecord = o.row;
            failureRecord["error"] = o.failure;
            failureRecord["retryable"] = o.retryable;
            if (!store.writeArtifact(id, "failure.json", QJsonDocument(failureRecord).toJson())) storageFailure();
            const auto error = settle(id, job.cancelled() ? "cancelled" : "failed", o.seconds);
            if (!error.isEmpty()) {
                o.retryable = false;
                o.failure += "; storage: " + error;
            }
        }
        complete(a, o);
    }
    void complete(const std::shared_ptr<Attempt> &a, LimitProbeOutcome o)
    {
        if (a->finished) return;
        a->finished = true; if (a->timer) { a->timer->stop(); a->timer->deleteLater(); a->timer = nullptr; }
        savedSeconds += o.seconds; live.removeOne(a);
        auto deliver = [self = shared_from_this(), a, o] { ++self->completed; a->done(o); };
        // Cold attempts never keep their worker; a quarantined worker is closed too.
        if (!a->lane.isEmpty() && a->w) {
            auto w = a->w; const auto connection = QObject::connect(w.data(), &QObject::destroyed, owner.data(), deliver);
            if (!sessions.close(a->lane)) { QObject::disconnect(connection); deliver(); }
        }
        else deliver();
    }
    void stop(const L::Search &s, const QJsonArray &rows, const QString &why)
    {
        if (!alive()) return;
        auto result = limitSearchResult(s, rows, req); result["search_id"] = root; endRows = rows;
        if (!store.writeArtifact(root, "limit-search.json", QJsonDocument(result).toJson())) { failPublication(store.error()); return; }
        // Probe records carry the full charge, including failed replacements.
        const auto error = settle(root, s.state == "done" ? "ok" : s.state == "cancelled" ? "cancelled" : "failed", 0);
        if (onEnd) { onEnd(s, root, error.isEmpty() ? QString() : "storage: " + error); return; }
        if (!error.isEmpty()) { job.fail(error, failure(error).structured); return; }
        result["artifacts"] = QJsonArray{link(store.artifactPath(root, "limit-search.json"), "Limit search"), link(store.artifactPath(root, "spec.json"), "Frozen limit-search spec")};
        if (rows.size() > 20) { result["probes"] = QJsonArray{}; result["probes_in_file"] = true; }
        job.engineSeconds();
        if (s.state == "done") job.finish(result);
        else { auto details = failure(why).structured; for (auto it = details.begin(); it != details.end(); ++it) result[it.key()] = it.value(); job.fail(why.isEmpty() ? QString::fromStdString(s.state) : why, result); }
    }
};
} // namespace

void driveLimitSearch(JobManager &manager, JobHandle &job, L::Search search, LimitProbeRunner runner, std::function<void(L::Search, QJsonArray, QString)> done, LimitProgress recorded)
{
    auto d = std::make_shared<Driver>(job); d->recorded = std::move(recorded); d->manager = &manager; d->search = std::move(search); d->runner = std::move(runner); d->done = std::move(done); d->next();
}

QJsonObject limitSearchResult(const L::Search &s, const QJsonArray &rows, const LimitSearchRequest &req)
{
    QJsonArray attempts;
    for (const auto &a : s.ledger.attempts())
        attempts.append(QJsonObject{{"probe", QString::fromStdString(a.caseKey)}, {"attempt_id", QString::fromStdString(a.attemptId)}, {"attempt", a.number},
                                    {"status", statusName(a.status)}, {"reason", QString::fromStdString(a.reason)}, {"retryable", a.retryable}, {"charged_s", a.chargedSeconds}});
    QJsonObject result{{"state", QString::fromStdString(s.state)}, {"reason", QString::fromStdString(s.reason)}, {"qualified", s.state == "done"},
        {"event", "geometric_crossing"}, {"parameter", req.parameter}, {"sense", req.spec.sense == L::Sense::Rising ? "rising" : "falling"},
        {"event_definition", QString("model-frame %1 %2 of body %3 minus plane %4; strictly beyond +/-%5 counts, inside the band is indeterminate")
                                 .arg(req.maximum ? "maximum" : "minimum", axisName(req.axis), req.body, exactDecimal(req.plane), exactDecimal(req.tolerance))},
        {"width_target", exactDecimal(req.spec.width)}, {"attempts", attempts}, {"probes", rows}, {"spec", req.frozen}, {"spec_sha256", QString::fromStdString(req.spec.specDigest)},
        {"units", QJsonObject{{valueKey(req.parameter), req.gasVolume() ? QString("L0^3") : req.runtime ? req.runtime->unit : QString("1")}, {"extreme", req.lengthUnit}, {"plane", req.lengthUnit}, {"tolerance", req.lengthUnit}}},
        // Separate questions: a geometric event, solver stopping and mesh/Hessian evidence.
        {"solver_convergence", "per probe: converged and convergence_known; not mesh convergence"},
        {"mesh_resolution", "not_evaluated (SE-FIT C1)"}, {"hessian", "not_evaluated (SE-FIT C4)"}};
    if (s.bracketed) {
        const QJsonObject bracket{{"lower", exactDecimal(s.lo)}, {"upper", exactDecimal(s.hi)}, {"width", exactDecimal(s.hi - s.lo)},
                                  {"lower_run", QString::fromStdString(s.loRun)}, {"upper_run", QString::fromStdString(s.hiRun)}};
        result[s.state == "done" ? "bracket" : "last_supported"] = bracket;   // runs link only for a qualified pair
    }
    return result;
}

QJsonObject limitSearchSchema()
{
    return objectSchema({{"design", prop("object", "Full dimensionless design document")}, {"gas", prop("string", "Gas feature ID or unique name")},
        {"parameter", enumProp({"signed_bond", "gas_volume", "runtime_parameter"}, "Searched parameter, default signed_bond; gas_volume regenerates the gas sphere")},
        {"runtime", prop("object", "{name, unit, domain: [lo,hi]} of a design parameter marked runtime; units " + runtimeUnits().join(", "))},
        {"axis", enumProp({"x", "y", "z"}, "Model-frame axis")}, {"extreme", enumProp({"max", "min"}, "Body extreme, default max")},
        {"plane", prop("number", "Plane position on the axis, model length")}, {"tolerance", prop("number", "Nonnegative plane band, model length; default 0")},
        {"sense", enumProp({"rising", "falling"}, "Event side as the parameter increases, default rising")}, {"bracket", prop("array", "[lo,hi] signed Bond numbers, positive volumes (L0^3) or runtime values")},
        {"width", prop("number", "Positive width target")}, {"schedule", prop("string", "Generated command or zero-argument procedure")},
        {"require_convergence", prop("boolean", "Default true")}, {"max_attempts", prop("integer", "Attempt budget including failures, default 16")},
        {"retries", prop("integer", "0 or 1 verified replacement per probe, default 0")}, {"silence_s", prop("number", "Solve-stage silence limit, default 600")},
        {"attempt_s", prop("number", "Hard per-attempt limit, default 3600")}},
        {"design", "gas", "axis", "plane", "bracket", "width"});
}

std::optional<LimitSearchRequest> parseLimitSearch(const QJsonObject &a, QString *why)
{
    const auto refuse = [why](const QString &reason) { if (why) *why = reason; return std::optional<LimitSearchRequest>(); };
    QString error; if (!validateArgs(limitSearchSchema(), a, &error)) return refuse(error);
    auto design = FluidDesign::fromJson(a.value("design").toObject(), &error); if (!design) return refuse(error);
    LimitSearchRequest r; r.design = *design; r.gas = a.value("gas").toString();
    r.axis = a.value("axis").toString() == "x" ? 0 : a.value("axis").toString() == "y" ? 1 : 2; r.maximum = a.value("extreme").toString("max") == "max";
    r.plane = a.value("plane").toDouble(NAN); r.tolerance = a.value("tolerance").toDouble(0);
    if (!std::isfinite(r.plane)) return refuse("Plane must be finite");
    if (!std::isfinite(r.tolerance) || r.tolerance < 0) return refuse("Plane tolerance must be finite and nonnegative");
    const auto b = a.value("bracket").toArray();
    if (b.size() != 2 || !b[0].isDouble() || !b[1].isDouble()) return refuse("Bracket must be two numbers");
    r.parameter = a.value("parameter").toString("signed_bond");
    auto &s = r.spec; s.domain = r.gasVolume() ? L::Domain::gasVolume() : L::Domain::signedBond(); s.lo = b[0].toDouble(); s.hi = b[1].toDouble(); s.width = a.value("width").toDouble(NAN);
    s.sense = a.value("sense").toString("rising") == "falling" ? L::Sense::Falling : L::Sense::Rising; s.perRound = 1; s.branch = "cold-0";
    s.requireConvergence = a.value("require_convergence").toBool(true);
    s.maxAttempts = a.value("max_attempts").toInt(16); s.retriesPerProbe = a.value("retries").toInt(0);
    if ((a.contains("max_attempts") && a.value("max_attempts").toDouble() != s.maxAttempts) || (a.contains("retries") && a.value("retries").toDouble() != s.retriesPerProbe)) return refuse("Integer budgets required");
    r.silenceSeconds = a.value("silence_s").toDouble(600); r.hardSeconds = a.value("attempt_s").toDouble(3600);
    if (!std::isfinite(r.silenceSeconds) || r.silenceSeconds <= 0 || !std::isfinite(r.hardSeconds) || r.hardSeconds <= 0 || r.silenceSeconds > r.hardSeconds) return refuse("Worker limits must be positive with silence_s <= attempt_s");
    if (a.contains("runtime") != (r.parameter == "runtime_parameter")) return refuse("runtime is required with parameter runtime_parameter and refused otherwise");
    if (a.contains("runtime")) {
        r.runtime = runtimeParameter(*design, a.value("runtime").toObject(), &error); if (!r.runtime) return refuse(error);
        s.domain = L::Domain::runtime(r.runtime->lo, r.runtime->hi);
    }
    s.specDigest = "pending";
    const auto invalid = L::validate(s); if (!invalid.empty()) return refuse(QString::fromStdString(invalid));
    if (r.gasVolume()) {
        if (s.width < kGasVolumeSpacing * s.hi) return refuse("Width is below the resolvable gas volume spacing");
        // The varied feature is resolved first: the probe geometry depends on it.
        for (const auto &f : design->features) if (f.role == Role::Gas && !f.suppressed && (f.id == r.gas || f.name == r.gas)) { if (!r.gasId.isEmpty()) return refuse("Ambiguous gas"); r.gasId = f.id; }
        if (r.gasId.isEmpty()) return refuse("Missing gas body: " + r.gas);
    }
    const auto probe = probeDesign(r, s.lo, &error); if (!probe) return refuse(error);
    const auto study = generate(*probe);
    if (!study.errors.isEmpty()) return refuse("Generation failed: " + study.errors.join("; "));
    const Feature *gas = nullptr;
    for (auto it = study.bodyFeatures.begin(); it != study.bodyFeatures.end(); ++it) {
        const auto *f = design->feature(it.value());
        if (f && f->role == Role::Gas && !f->suppressed && (f->id == r.gas || f->name == r.gas)) { if (gas) return refuse("Ambiguous gas"); gas = f; r.body = it.key(); }
    }
    if (!gas) return refuse("Missing gas body: " + r.gas);
    if (r.gasVolume() || r.runtime) {
        const auto lower = verifyGenerated(r, study, s.lo); if (!lower.isEmpty()) return refuse(lower);
        // A bubble that no longer fits is refused before any engine starts.
        const auto last = probeDesign(r, s.hi, &error); if (!last) return refuse(error);
        const auto largest = generate(*last);
        if (!largest.errors.isEmpty()) return refuse(QString("Generation failed at the upper %1: ").arg(r.gasVolume() ? "volume" : "value") + largest.errors.join("; "));
        const auto upper = verifyGenerated(r, largest, s.hi); if (!upper.isEmpty()) return refuse(upper);
    }
    r.schedule = a.value("schedule").toString("fluid_solve");
    const auto *v = study.program.variableNamed(r.schedule);
    if (v && v->role == "command") r.command = r.schedule;
    else if (v && v->role == "procedure") { const auto *definition = study.program.definitionOf(v->authorId); if (definition && definition->parameters.isEmpty()) r.command = r.schedule + "()"; }
    if (r.command.isEmpty()) return refuse("Unknown or parameterized generated schedule");
    r.lengthUnit = "L0";   // dimensionless model frame (D-186); L0 recorded below
    r.frozen = {{"schema_version", 1}, {"kind", "evolver-limit-search"}, {"design_sha256", design->sha256Hex()}, {"gas", r.gas}, {"body", r.body},
        {"observable", QJsonObject{{"frame", "model"}, {"axis", axisName(r.axis)}, {"extreme", r.maximum ? "max" : "min"}, {"units", r.lengthUnit}, {"L0", exactDecimal(study.scales.L0)}}},
        {"plane", exactDecimal(r.plane)}, {"tolerance", exactDecimal(r.tolerance)}, {"sense", s.sense == L::Sense::Rising ? "rising" : "falling"},
        {"parameter", QJsonObject{{"name", "signed_bond"}, {"domain", "finite reals"}, {"lower", exactDecimal(s.lo)}, {"upper", exactDecimal(s.hi)}, {"width", exactDecimal(s.width)}}},
        {"schedule", r.schedule}, {"command", r.command}, {"require_convergence", s.requireConvergence}, {"start", "cold"}, {"branch", QString::fromStdString(s.branch)},
        {"per_round", s.perRound}, {"max_attempts", s.maxAttempts}, {"retries", s.retriesPerProbe}, {"silence_s", r.silenceSeconds}, {"attempt_s", r.hardSeconds},
        {"event", "geometric_crossing"}};
    if (r.gasVolume()) r.frozen["parameter"] = QJsonObject{{"name", r.parameter}, {"domain", "finite positive reals"}, {"unit", "L0^3"}, {"gas_feature", r.gasId},
        {"lower", exactDecimal(s.lo)}, {"upper", exactDecimal(s.hi)}, {"width", exactDecimal(s.width)}};
    if (r.runtime) r.frozen["parameter"] = QJsonObject{{"name", r.parameter}, {"runtime_parameter", r.runtime->name}, {"unit", r.runtime->unit}, {"domain", "declared finite interval"},
        {"legal_lower", exactDecimal(r.runtime->lo)}, {"legal_upper", exactDecimal(r.runtime->hi)},
        {"lower", exactDecimal(s.lo)}, {"upper", exactDecimal(s.hi)}, {"width", exactDecimal(s.width)}};
    s.specDigest = sha256(QJsonDocument(r.frozen).toJson(QJsonDocument::Compact)).toStdString();
    return r;
}

// ------------------------------------------------------- A5 family request
namespace {
const QStringList familyOnly{"geometry", "angles", "rotation_axis", "traces", "predict", "margin", "min_pad", "widen_factor", "max_widenings", "total_s", "span_absolute", "span_relative", "span_floor", "on_failure"};
QJsonArray exactArray(const std::vector<double> &values) { QJsonArray out; for (double v : values) out.append(exactDecimal(v)); return out; }
QJsonValue exactOrNull(double v) { return std::isfinite(v) ? QJsonValue(exactDecimal(v)) : QJsonValue(QJsonValue::Null); }
}

QJsonObject limitFamilySchema()
{
    auto schema = limitSearchSchema(); auto p = schema.value("properties").toObject();
    p.remove("parameter"); p.remove("runtime");   // a family varies signed Bo only
    // Terser inherited descriptions keep the listed tool within the catalog byte budget; the guide has the detail.
    const auto terse = [&p](const QString &k, const QString &d) { auto o = p.value(k).toObject(); o["description"] = d; p[k] = o; };
    terse("design", "Design"); terse("axis", "Axis"); terse("extreme", "Default max"); terse("width", "Bond width"); terse("gas", "Gas"); terse("plane", "Plane"); terse("tolerance", "Default 0");
    terse("sense", "Default rising"); terse("schedule", "Command"); terse("max_attempts", "Default 16");
    terse("retries", "0 or 1"); terse("silence_s", "Default 600"); terse("attempt_s", "Default 3600");
    p["bracket"] = prop("array", "[lo,hi] Bo");
    p["geometry"] = prop("string", "Default design");
    p["angles"] = prop("array", "Increasing degrees");
    p["rotation_axis"] = enumProp({"x", "y", "z"}, "Default y");
    p["traces"] = enumProp({"forward", "reverse", "both"}, "Default forward");
    p["predict"] = prop("boolean", "Default true");
    p["margin"] = prop("number", "Default 1");
    p["min_pad"] = prop("number", "Default width");
    p["widen_factor"] = prop("number", "Default 2");
    p["max_widenings"] = prop("integer", "Default 2");
    p["total_s"] = prop("number", "Default 3600");
    p["span_absolute"] = prop("number", "Abs flag, L0");
    p["span_relative"] = prop("number", "Rel flag");
    p["span_floor"] = prop("number", "Rel floor, L0");
    p["on_failure"] = enumProp({"skip", "stop"}, "Default skip");
    schema["properties"] = p;
    auto required = schema.value("required").toArray(); required.append("angles"); schema["required"] = required;
    return schema;
}

std::optional<LimitFamilyRequest> parseLimitFamily(const QJsonObject &a, QString *why)
{
    const auto refuse = [why](const QString &reason) { if (why) *why = reason; return std::optional<LimitFamilyRequest>(); };
    QString error; if (!validateArgs(limitFamilySchema(), a, &error)) return refuse(error);
    LimitFamilyRequest r; r.source = a; r.args = a; for (const auto &k : familyOnly) r.args.remove(k);
    auto &f = r.family; f.geometry = a.value("geometry").toString("design").toStdString();
    for (const auto &v : a.value("angles").toArray()) { if (!v.isDouble()) return refuse("Angles must be numbers"); f.angles.push_back(v.toDouble()); }
    const auto traces = a.value("traces").toString("forward"); f.forward = traces != "reverse"; f.reverse = traces != "forward";
    r.rotationAxis = a.value("rotation_axis").toString("y") == "x" ? 0 : a.value("rotation_axis").toString("y") == "y" ? 1 : 2;
    r.predict = a.value("predict").toBool(true); r.stopOnFailure = a.value("on_failure").toString() == "stop";
    const auto invalid = L::validate(f); if (!invalid.empty()) return refuse(QString::fromStdString(invalid));
    // Every orientation must apply before any engine starts.
    const auto design = FluidDesign::fromJson(a.value("design").toObject(), &error); if (!design) return refuse(error);
    for (double angle : f.angles) if (!withOrientation(*design, r.rotationAxis, angle, &error)) return refuse(error);
    auto first = r.args; first["design"] = withOrientation(*design, r.rotationAxis, f.angles.front(), &error)->toJson();
    auto parsed = parseLimitSearch(first, &error); if (!parsed) return refuse(error);
    r.first = *parsed;
    auto &w = r.window; w.domain = L::Domain::signedBond(); w.lo = parsed->spec.lo; w.hi = parsed->spec.hi;
    w.margin = a.value("margin").toDouble(w.margin); w.minPad = a.value("min_pad").toDouble(parsed->spec.width);
    w.widenFactor = a.value("widen_factor").toDouble(w.widenFactor); w.maxWidenings = a.value("max_widenings").toInt(w.maxWidenings);
    if (a.contains("max_widenings") && a.value("max_widenings").toDouble() != w.maxWidenings) return refuse("Integer budgets required");
    const auto window = L::validate(w); if (!window.empty()) return refuse(QString::fromStdString(window));
    r.totalSeconds = a.value("total_s").toDouble(3600);
    if (!std::isfinite(r.totalSeconds) || r.totalSeconds <= 0) return refuse("total_s must be positive");
    // A3: thresholds are optional; a relative threshold needs its floor.
    QJsonObject span;
    if (a.contains("span_absolute") || a.contains("span_relative") || a.contains("span_floor")) {
        if (a.contains("span_relative") && !a.contains("span_floor")) return refuse("span_floor is required with span_relative");
        L::SpanThresholds t;
        if (a.contains("span_absolute")) { t.absolute = a.value("span_absolute").toDouble(); span["absolute"] = exactDecimal(*t.absolute); }
        if (a.contains("span_relative")) { t.relative = a.value("span_relative").toDouble(); span["relative"] = exactDecimal(*t.relative); }
        t.floor = a.contains("span_floor") ? a.value("span_floor").toDouble() : 1;
        if (a.contains("span_floor")) span["floor"] = exactDecimal(t.floor);
        const auto invalid = L::validate(t); if (!invalid.empty()) return refuse(QString::fromStdString(invalid));
        r.span = t;
    }
    auto search = parsed->frozen; search.remove("design_sha256"); search.remove("branch"); search.remove("start");
    r.frozen = {{"schema_version", 1}, {"kind", "evolver-limit-family"}, {"design_sha256", design->sha256Hex()}, {"search", search},
        {"geometry", QString::fromStdString(f.geometry)}, {"angles", exactArray(f.angles)}, {"angle_unit", "deg"},
        {"orientation", QJsonObject{{"rotation_axis", axisName(r.rotationAxis)}, {"rule", "authored gravity direction rotated right-handed about the axis; Bo unchanged"}}},
        {"traces", traces}, {"predict", r.predict}, {"total_s", r.totalSeconds},
        {"window", QJsonObject{{"lower", exactDecimal(w.lo)}, {"upper", exactDecimal(w.hi)}, {"margin", exactDecimal(w.margin)}, {"min_pad", exactDecimal(w.minPad)},
                               {"widen_factor", exactDecimal(w.widenFactor)}, {"max_widenings", w.maxWidenings}}}};
    if (r.span) r.frozen["span"] = span;
    if (r.stopOnFailure) r.frozen["on_failure"] = "stop";
    r.digest = sha256(QJsonDocument(r.frozen).toJson(QJsonDocument::Compact));
    return r;
}

std::optional<LimitSearchRequest> familyCaseRequest(const LimitFamilyRequest &r, const L::FamilyJob &job, double angle, QString *why)
{
    QString error;
    const auto design = FluidDesign::fromJson(r.args.value("design").toObject(), &error);
    const auto oriented = design ? withOrientation(*design, r.rotationAxis, angle, &error) : std::nullopt;
    if (!oriented) { if (why) *why = error; return std::nullopt; }
    auto args = r.args; args["design"] = oriented->toJson(); args["bracket"] = QJsonArray{job.lo, job.hi};
    auto c = parseLimitSearch(args, why); if (!c) return c;
    c->spec.branch = job.branch;
    c->frozen["branch"] = QString::fromStdString(job.branch);
    c->frozen["family"] = QJsonObject{{"family_sha256", r.digest}, {"case", QString::fromStdString(job.caseKey)}, {"trace", QString::fromStdString(job.trace)},
        {"angle", exactDecimal(angle)}, {"angle_unit", "deg"}, {"rotation_axis", axisName(r.rotationAxis)}, {"search", job.search},
        {"window", job.cold ? "cold" : "predicted"}};
    c->spec.specDigest = sha256(QJsonDocument(c->frozen).toJson(QJsonDocument::Compact)).toStdString();
    return c;
}

namespace {
struct FamilyDriver : std::enable_shared_from_this<FamilyDriver> {
    QPointer<JobManager> manager; JobHandle &job; L::FamilyRun run; LimitFamilyRequest req; LimitWindowRunner runner;
    std::function<bool()> affordable; std::function<void(L::FamilyRun)> done;
    std::vector<L::FamilyJob> queue; bool busy = false, finished = false;
    explicit FamilyDriver(JobHandle &h) : job(h) {}
    void later() { auto self = shared_from_this(); QTimer::singleShot(0, manager.data(), [self] { self->next(); }); }
    void progress()
    {
        if (job.cancelled()) return;
        int ended = 0; for (const auto &c : run.cases) ended += c.status != "pending";
        // Cases are counted; each case is an adaptive search, so no time estimate.
        job.holdProgress(ended, double(run.cases.size()), QString("%1 of %2 family cases ended").arg(ended).arg(run.cases.size()));
    }
    void next()
    {
        if (!manager || finished || busy) return;
        if (!run.terminal() && job.cancelled()) L::stopFamily(run, "cancelled", "Stopped by user");
        if (!run.terminal() && queue.empty()) queue = L::readyJobs(run);
        if (!run.terminal() && queue.empty()) L::stopFamily(run, "failed", "No runnable family case");
        if (run.terminal()) { finished = true; progress(); done(run); return; }
        if (!affordable()) { L::stopFamily(run, "exhausted", "Family time limit reached before the next search"); later(); return; }
        const auto j = queue.front(); queue.erase(queue.begin());
        QString why; const auto c = familyCaseRequest(req, j, run.cases[j.index].scheduled.angle, &why);
        if (!c) { L::failJob(run, j, why.toStdString()); progress(); later(); return; }
        busy = true; auto self = shared_from_this(); auto once = std::make_shared<bool>(false);
        runner(j, *c, [self, j, once](L::Search s, QString ref, QString failure) {
            if (*once || !self->manager || self->finished) return;   // repeated or late callback
            *once = true; self->busy = false;
            if (self->job.cancelled()) self->run.stopOnFailure = false;   // Stop by the user is not a failure
            if (!failure.isEmpty()) L::failJob(self->run, j, failure.toStdString());
            else L::finishJob(self->run, j, s, !self->job.cancelled() && self->affordable(), ref.toStdString());
            // Stop during the last open case leaves nothing for next() to cancel.
            if (self->job.cancelled() && self->run.state == "done" && self->run.cases[j.index].status != "done") {
                self->run.state = "cancelled"; self->run.reason = "Stopped by user";
            }
            self->progress(); self->later();
        });
    }
};
}

void driveLimitFamily(JobManager &manager, JobHandle &job, L::FamilyRun run, const LimitFamilyRequest &req, LimitWindowRunner runner,
                      std::function<bool()> affordable, std::function<void(L::FamilyRun)> done)
{
    auto d = std::make_shared<FamilyDriver>(job); d->manager = &manager; d->run = std::move(run); d->req = req;
    d->runner = std::move(runner); d->affordable = std::move(affordable); d->done = std::move(done); d->next();
}

std::optional<QPair<double, double>> limitRowExtent(const QJsonArray &rows, const QString &runId, int axis)
{
    if (runId.isEmpty() || axis < 0 || axis > 2) return std::nullopt;
    const QString key = axisName(axis);
    for (const auto &v : rows) {
        const auto row = v.toObject(); if (row.value("run_id").toString() != runId) continue;
        const auto extent = row.value("extent").toObject(); bool a = false, b = false;
        const double lo = extent.value("min").toObject().value(key).toString().toDouble(&a), hi = extent.value("max").toObject().value(key).toString().toDouble(&b);
        if (a && b && std::isfinite(lo) && std::isfinite(hi)) return QPair<double, double>{lo, hi};
    }
    return std::nullopt;
}

QString limitFamilyEvent(const LimitFamilyRequest &req)
{
    const auto spec = req.frozen.value("search").toObject(), observable = spec.value("observable").toObject();
    const auto shortest = [&](const char *key) { return QString::number(spec.value(key).toString().toDouble(), 'g', QLocale::FloatingPointShortest); };
    return QStringList{spec.value("gas").toString(), observable.value("extreme").toString(), observable.value("axis").toString(),
                       spec.value("sense").toString(), "through", shortest("plane"), observable.value("units").toString(), "+/-", shortest("tolerance")}.join(' ');
}

L::FamilyRun startLimitFamily(const LimitFamilyRequest &req)
{
    auto run = L::startFamily(req.family, req.window, req.predict, ("geometric_crossing: " + limitFamilyEvent(req)).toStdString(), "signed_bond", "1");
    run.stopOnFailure = req.stopOnFailure; run.firstBranch = req.firstBranch; run.parentCase = req.parent.value("case").toString().toStdString();
    return run;
}

QJsonObject limitFamilyResult(const L::FamilyRun &run, const LimitFamilyRequest &req, const LimitSpanExtents &extents)
{
    QJsonArray rows; const auto table = L::familyRows(run);
    // A3: one span series per trace in schedule order; each row's step compares it with the previous case on its trace.
    std::map<std::size_t, L::SpanStep> stepAt;
    if (req.span && !extents.isEmpty()) {
        std::map<std::string, std::vector<std::pair<std::size_t, L::SpanState>>> traces;
        for (std::size_t i = 0; i < table.size(); ++i) {
            const auto &t = table[i]; L::SpanState s; s.id = t.loRun.empty() ? t.trace + "#" + std::to_string(i) : t.loRun; s.geometry = t.geometry; s.branch = t.branch;
            const auto found = t.status == "done" ? extents.constFind(QString::fromStdString(t.loRun)) : extents.constEnd();
            s.solved = found != extents.constEnd(); if (s.solved) { s.min = found->first; s.max = found->second; }
            traces[t.trace].push_back({i, s});
        }
        for (const auto &[trace, series] : traces) {
            std::vector<L::SpanState> states; for (const auto &p : series) states.push_back(p.second);
            const auto steps = L::spanSteps(states, *req.span);
            for (std::size_t k = 0; k < steps.size(); ++k) stepAt[series[k + 1].first] = steps[k];
        }
    }
    for (std::size_t i = 0; i < table.size() && i < run.cases.size(); ++i) {
        const auto &t = table[i]; const auto &c = run.cases[i];
        QJsonArray attempts, decisions;
        for (const auto &a : t.attempts) attempts.append(QString::fromStdString(a));
        for (const auto &d : c.plan.decisions) {
            QJsonObject decision{{"step", L::windowStepName(d.step)}, {"lower", exactOrNull(d.lo)}, {"upper", exactOrNull(d.hi)}, {"reason", QString::fromStdString(d.reason)}};
            if (!d.sourceCase.empty()) decision["source_case"] = QString::fromStdString(d.sourceCase);
            decisions.append(decision);
        }
        QJsonObject row{{"case", QString::fromStdString(c.scheduled.key)}, {"geometry", QString::fromStdString(t.geometry)}, {"angle", exactDecimal(t.angle)},
            {"trace", QString::fromStdString(t.trace)}, {"branch", QString::fromStdString(t.branch)}, {"status", QString::fromStdString(t.status)},
            {"lower", exactOrNull(t.lo)}, {"upper", exactOrNull(t.hi)}, {"searches", c.searches}, {"probes", c.probes}, {"attempts", attempts}, {"decisions", decisions}};
        if (t.status == "done") { row["lower_run"] = QString::fromStdString(t.loRun); row["upper_run"] = QString::fromStdString(t.hiRun); }
        else row["reason"] = QString::fromStdString(t.reason);
        const auto extent = t.status == "done" ? extents.constFind(QString::fromStdString(t.loRun)) : extents.constEnd();
        if (extent != extents.constEnd())
            row["span"] = QJsonObject{{"run", QString::fromStdString(t.loRun)}, {"min", exactDecimal(extent->first)}, {"max", exactDecimal(extent->second)}, {"value", exactDecimal(extent->second - extent->first)}};
        if (const auto s = stepAt.find(i); s != stepAt.end()) {
            const auto &step = s->second; QJsonArray flags;
            if (step.absoluteFlag) flags.append("absolute");
            if (step.relativeFlag) flags.append("relative");
            QJsonObject o{{"from_run", QString::fromStdString(step.fromId)}, {"previous", exactOrNull(step.previousSpan)}, {"change", exactOrNull(step.change)}, {"flags", flags}};
            if (req.span->relative) o["relative_change"] = exactOrNull(step.relativeChange);
            if (!step.breakReason.empty()) o["break"] = QString::fromStdString(step.breakReason);
            row["span_step"] = o;
        }
        rows.append(row);
    }
    QJsonObject result{{"state", QString::fromStdString(run.state)}, {"reason", QString::fromStdString(run.reason)}, {"event", "geometric_crossing"}, {"event_definition", limitFamilyEvent(req)},
        {"parameter", QString::fromStdString(run.parameter)}, {"units", QJsonObject{{"angle", "deg"}, {"bond", "1"}}}, {"rows", rows},
        {"spec", req.frozen}, {"family_sha256", req.digest}, {"on_failure", req.stopOnFailure ? "stop" : "skip"},
        {"mesh_resolution", "not_evaluated (SE-FIT C1)"}, {"hessian", "not_evaluated (SE-FIT C4)"}};
    if (!req.parent.isEmpty()) result["parent"] = req.parent;
    return result;
}

namespace {
// The real family job: one "limit_family" run holds the frozen family spec,
// family.json and family.csv; each window is an ordinary limit_search run.
struct FamilyExecution : std::enable_shared_from_this<FamilyExecution> {
    SessionManager &sessions; EnginePool &pool; JobManager &jobs; JobHandle &job; RunStore store;
    LimitFamilyRequest req; ToolContext ctx; QString root; std::weak_ptr<Execution> current; double spent = 0;
    LimitSpanExtents extents;   // A3: accepted lower run -> axis extremes
    std::function<double()> familySeconds;
    FamilyExecution(SessionManager &s, EnginePool &p, JobManager &j, JobHandle &h) : sessions(s), pool(p), jobs(j), job(h), store(s.project) {}
    QString settle(const QString &state)
    {
        auto status = store.readJson(root, "status.json"); if (!status) return store.error();
        if (status->value("status") != "queued") return "Unexpected limit family status for " + root;
        (*status)["status"] = state; (*status)["elapsed_s"] = 0;
        return store.writeArtifact(root, "status.json", QJsonDocument(*status).toJson(), true) ? QString() : store.error();
    }
    bool affordable() const { return job.elapsedSeconds() < req.totalSeconds && jobs.runtimeSeconds() < sessions.policy.budget.jobHours * 3600; }
    void start()
    {
        std::weak_ptr<FamilyExecution> weak = shared_from_this();
        familySeconds = [weak] { const auto self = weak.lock(); return self ? self->spent : 0.0; };
        job.engineSeconds = familySeconds;   // each window's Execution adds its live attempts on top
        job.setCancelHandler([weak] {
            const auto self = weak.lock(); const auto e = self ? self->current.lock() : nullptr;
            if (e) for (const auto &attempt : e->live) if (attempt->w) attempt->w->cancel();
        });
        store.diskGb = sessions.policy.budget.diskGb; QString folder; root = store.create("limit_family", &folder);
        if (root.isEmpty()) { job.fail(store.error(), failure(store.error()).structured); return; }
        // The full arguments, so a gap can be restarted from this record alone.
        auto arguments = req.source; arguments.remove("plan_id");
        const QJsonObject request{{"arguments", arguments}, {"branch", req.firstBranch}, {"parent", req.parent}};
        if (!store.writeArtifact(root, "family-spec.json", QJsonDocument(req.frozen).toJson())
            || !store.writeArtifact(root, "family-request.json", QJsonDocument(request).toJson())) {
            QString why = store.error(); const auto e = settle("failed"); if (!e.isEmpty()) why += "; " + e;
            job.fail(why, failure(why).structured); return;
        }
        auto self = shared_from_this();
        driveLimitFamily(jobs, job, startLimitFamily(req), req,
            [self](const L::FamilyJob &, const LimitSearchRequest &c, LimitWindowDone done) {
                auto e = std::make_shared<Execution>(self->sessions, self->pool, self->jobs, self->job);
                e->req = c; e->ctx = self->ctx; e->baseSeconds = self->spent;
                std::weak_ptr<Execution> weakE = e;
                e->ctx.cancelled = [weakE] { const auto e = weakE.lock(); return !e || !e->alive() || e->job.cancelled(); };
                e->onEnd = [self, weakE, done](L::Search s, QString ref, QString why) {
                    if (const auto e = weakE.lock()) {
                        self->spent = e->baseSeconds + e->savedSeconds;
                        const auto lower = QString::fromStdString(s.loRun);
                        if (s.state == "done") if (const auto x = limitRowExtent(e->endRows, lower, e->req.axis)) self->extents[lower] = *x;
                    }
                    self->job.engineSeconds = self->familySeconds;
                    done(s, ref, why);
                };
                self->current = e; e->start();
            },
            [self] { return self->affordable(); }, [self](L::FamilyRun run) { self->end(run); });
    }
    void end(const L::FamilyRun &run)
    {
        auto result = limitFamilyResult(run, req, extents); result["family_id"] = root;
        const QByteArray csv = QByteArray::fromStdString(L::familyCsv(L::familyRows(run)));
        QString why;
        if (!store.writeArtifact(root, "family.json", QJsonDocument(result).toJson()) || !store.writeArtifact(root, "family.csv", csv)) why = "storage: " + store.error();
        const auto error = settle(why.isEmpty() && run.state == "done" ? "ok" : run.state == "cancelled" ? "cancelled" : "failed");
        if (!error.isEmpty()) why += (why.isEmpty() ? "" : "; ") + error;
        result["artifacts"] = QJsonArray{link(store.artifactPath(root, "family.json"), "Limit family"), link(store.artifactPath(root, "family-spec.json"), "Frozen family spec")};
        result["csv"] = QUrl::fromLocalFile(store.artifactPath(root, "family.csv")).toString();
        if (result.value("rows").toArray().size() > 20) { result["rows"] = QJsonArray{}; result["rows_in_file"] = true; }
        if (why.isEmpty() && run.state == "done") { job.finish(result); return; }
        if (why.isEmpty()) why = QString::fromStdString(run.reason.empty() ? run.state : run.reason);
        auto details = failure(why).structured; for (auto it = details.begin(); it != details.end(); ++it) result[it.key()] = it.value();
        job.fail(why, result);
    }
};
}

QString limitFamilyBudgetRefusal(const LimitFamilyRequest &r, const Budget &b, double usedSeconds)
{
    const double limit = b.jobHours * 3600;
    if (b.engines < 1) return "No private engines allowed by the project budget";
    if (r.first.spec.maxAttempts > b.sweepPoints) return QString("Attempts per search (%1) exceed the project budget of %2").arg(r.first.spec.maxAttempts).arg(b.sweepPoints);
    if (usedSeconds >= limit) return QString("Project job-hour budget exhausted (%1 h)").arg(b.jobHours);
    if (r.totalSeconds > limit) return QString("Total time %1 s exceeds the project budget of %2 s").arg(r.totalSeconds).arg(limit);
    if (r.first.hardSeconds > limit) return QString("Attempt limit %1 s exceeds the project budget of %2 s").arg(r.first.hardSeconds).arg(limit);
    return {};
}

LimitFamilyPreview previewLimitFamily(const QJsonObject &args, const Budget &b, double usedSeconds)
{
    LimitFamilyPreview p; const auto request = parseLimitFamily(args, &p.refusal);
    if (!request) return p;
    p.refusal = limitFamilyBudgetRefusal(*request, b, usedSeconds);
    if (!p.refusal.isEmpty()) return p;
    const auto run = startLimitFamily(*request);
    if (run.state == "invalid") { p.refusal = QString::fromStdString(run.reason); return p; }
    for (const auto &c : run.cases) {
        ++p.positions; p.coldStarts += c.scheduled.coldStart;
        (c.scheduled.trace == L::Trace::Forward ? p.forward : p.reverse) += 1;
    }
    p.ok = true; p.digest = request->digest; return p;
}

namespace {
void launchLimitFamily(SessionManager &sessions, EnginePool &pool, JobManager &jobs, const LimitFamilyRequest &request, ToolContext ctx, ToolReply reply)
{
    if (!limitFamilyBudgetRefusal(request, sessions.policy.budget, jobs.runtimeSeconds()).isEmpty()) { reply(failure("over_budget")); return; }
    const auto id = jobs.start("limit_family_find", {}, [&sessions, &pool, &jobs, request, ctx](JobHandle &h) {
        auto f = std::make_shared<FamilyExecution>(sessions, pool, jobs, h); f->req = request; f->ctx = ctx; f->start();
    });
    reply({jobJson(*jobs.status(id), true), request.parent.isEmpty() ? "Limit family queued" : "Cold branch queued", {}, false});
}
void setBranch(LimitFamilyRequest &r, int first, const QJsonObject &parent)
{
    if (parent.isEmpty()) return;
    r.firstBranch = first; r.parent = parent;
    r.frozen["branch"] = "cold-" + QString::number(first); r.frozen["parent"] = parent;
    r.digest = sha256(QJsonDocument(r.frozen).toJson(QJsonDocument::Compact));
}
}

std::optional<LimitFamilyRequest> branchedLimitFamily(const QJsonObject &request, const QJsonObject &record, const QString &caseKey, QString *why)
{
    const auto refuse = [why](const QString &reason) { if (why) *why = reason; return std::optional<LimitFamilyRequest>(); };
    auto original = parseLimitFamily(request.value("arguments").toObject(), why); if (!original) return original;
    setBranch(*original, request.value("branch").toInt(), request.value("parent").toObject());
    if (original->digest != record.value("family_sha256").toString()) return refuse("The recorded request does not match the family digest");
    const auto cases = L::schedule(original->family); const auto rows = record.value("rows").toArray();
    if (rows.size() != int(cases.size())) return refuse("The family record is incomplete");
    int at = -1; for (int i = 0; i < rows.size(); ++i) if (rows[i].toObject().value("case").toString() == caseKey && QString::fromStdString(cases[std::size_t(i)].key) == caseKey) at = i;
    if (at < 0) return refuse("No such case in the family");
    const auto status = [&](int i) { return rows[i].toObject().value("status").toString(); };
    if (status(at) != "unresolved" && status(at) != "stopped") return refuse("A cold branch starts at an unresolved case or one left by a stop");
    // Rerun this case and the unfinished ones directly after it on its trace.
    const auto trace = cases[std::size_t(at)].trace; QJsonArray angles; int next = 0;
    for (int i = 0; i < rows.size(); ++i) {
        if (cases[std::size_t(i)].trace != trace) continue;
        const auto branch = rows[i].toObject().value("branch").toString();
        if (branch.startsWith("cold-")) next = std::max(next, branch.mid(5).toInt() + 1);
    }
    for (int i = at; i < rows.size() && cases[std::size_t(i)].trace == trace && (status(i) == "unresolved" || status(i) == "stopped"); ++i) {
        if (trace == L::Trace::Forward) angles.append(cases[std::size_t(i)].angle); else angles.prepend(cases[std::size_t(i)].angle);
    }
    auto args = request.value("arguments").toObject(); args["angles"] = angles; args["traces"] = L::traceName(trace);
    auto out = parseLimitFamily(args, why); if (!out) return out;
    setBranch(*out, qMax(next, original->firstBranch + 1), {{"family_id", record.value("family_id")}, {"family_sha256", original->digest},
        {"case", caseKey}, {"branch", rows[at].toObject().value("branch")}, {"reason", rows[at].toObject().value("reason")}, {"attempts", rows[at].toObject().value("attempts")}});
    return out;
}

void branchLimitFamily(SessionManager &sessions, EnginePool &pool, JobManager &jobs, const QString &familyId, const QString &caseKey, ToolContext ctx, ToolReply reply)
{
    RunStore store(sessions.project); QString why;
    const auto request = store.readJson(familyId, "family-request.json"), record = store.readJson(familyId, "family.json");
    if (!record) { reply(failure("No finished family record: " + familyId)); return; }
    if (!request) { reply(failure("This family was recorded without its request; run it again")); return; }
    const auto branched = branchedLimitFamily(*request, *record, caseKey, &why);
    if (!branched) { reply(failure(why)); return; }
    launchLimitFamily(sessions, pool, jobs, *branched, ctx, reply);
}

void findLimitFamily(ToolRegistry &, SessionManager &sessions, EnginePool &pool, JobManager &jobs, const QJsonObject &a, ToolContext ctx, ToolReply reply)
{
    QString why; auto request = parseLimitFamily(a, &why);
    if (!request) { reply(failure(why)); return; }
    launchLimitFamily(sessions, pool, jobs, *request, ctx, reply);
}

void findLimitSearch(ToolRegistry &, SessionManager &sessions, EnginePool &pool, JobManager &jobs, const QJsonObject &a, ToolContext ctx, ToolReply reply, LimitProgress progress)
{
    QString why; auto request = parseLimitSearch(a, &why);
    if (!request) { reply(failure(why)); return; }
    const auto &b = sessions.policy.budget;
    if (b.engines < 1 || request->spec.maxAttempts > b.sweepPoints || request->hardSeconds > b.jobHours * 3600 || jobs.runtimeSeconds() >= b.jobHours * 3600) { reply(failure("over_budget")); return; }
    const auto id = jobs.start("limit_search_find", {}, [&sessions, &pool, &jobs, request, ctx, progress](JobHandle &h) {
        auto e = std::make_shared<Execution>(sessions, pool, jobs, h); e->progress = progress; e->req = *request; e->ctx = ctx;
        std::weak_ptr<Execution> weak = e; e->ctx.cancelled = [weak] { const auto e = weak.lock(); return !e || !e->alive() || e->job.cancelled(); };
        h.setCancelHandler([weak] { if (const auto e = weak.lock()) for (const auto &attempt : e->live) if (attempt->w) attempt->w->cancel(); });
        e->start();
    });
    reply({jobJson(*jobs.status(id), true), "Limit search queued", {}, false});
}

void registerLimitSearchTools(ToolRegistry &tools, SessionManager &sessions, EnginePool &pool, JobManager &jobs)
{
    ToolSpec t; t.name = "limit_search_find"; t.title = "Find limit"; t.toolset = "jobs"; t.destructive = true;
    t.description = "Bracket a signed Bond number, gas volume or runtime parameter where a gas body's model-frame extreme crosses a plane, with cold private probes. Every attempt is kept; unresolved outcomes keep their reason.";
    t.inputSchema = limitSearchSchema(); t.outputSchema = jobSchema();
    t.handler = [&tools, &sessions, &pool, &jobs](const QJsonObject &a, ToolContext ctx, ToolReply reply) { findLimitSearch(tools, sessions, pool, jobs, a, ctx, reply); };
    tools.add(t);
    ToolSpec f; f.name = "limit_family_find"; f.title = "Find limit family"; f.toolset = "jobs"; f.destructive = true;
    f.description = "Signed Bond limit per gravity angle; failures stay gaps.";
    f.inputSchema = limitFamilySchema(); f.outputSchema = jobSchema();
    f.handler = [&tools, &sessions, &pool, &jobs](const QJsonObject &a, ToolContext ctx, ToolReply reply) { findLimitFamily(tools, sessions, pool, jobs, a, ctx, reply); };
    tools.add(f);
}
}
