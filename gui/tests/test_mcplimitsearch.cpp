#include "unit.h"
#include "mcp/tools_limitsearch.h"
#include "mcp/jobs.h"
#include "mcp/runstore.h"
#include "mcp/sessions.h"
#include "fluid/limitadapter.h"
#include <QDir>
#include <QEventLoop>
#include <QRegularExpression>
#include <QTemporaryDir>
#include <QTimer>

// SE-FIT 1a/1b job layer: the shared driver with fake asynchronous probes,
// the frozen spec shared by panel and MCP, and the result shape.
namespace {
using namespace Mcp;
namespace L = Fluid::Limit;
struct Run { QString state; L::Search search; QJsonArray rows, intervals; int calls = 0; bool terminal = false; double total = -1; };
using Script = std::function<void(const L::Request &, int call, std::function<void(LimitProbeOutcome)>, JobManager &, const QString &job)>;
Run drive(L::Spec spec, Script script)
{
    JobManager jobs; QEventLoop loop; Run run; QString id;
    id = jobs.start("test", {}, [&](JobHandle &job) {
        driveLimitSearch(jobs, job, L::start(spec), [&](const L::Request &r, auto done) { script(r, run.calls++, done, jobs, id); },
                         [&](L::Search s, QJsonArray rows, QString) { run.search = s; run.rows = rows; run.state = QString::fromStdString(s.state); job.finish({}); loop.quit(); },
                         [&](QJsonArray rows, QJsonObject bounds) {
                             bounds["count"] = rows.size();
                             run.intervals.append(bounds);
                         });
    });
    QTimer::singleShot(5000, &loop, &QEventLoop::quit); loop.exec();
    const auto status = jobs.status(id); run.terminal = status && jobTerminal(status->state);
    if (status) run.total = status->total;
    return run;
}
LimitProbeOutcome observed(const L::Request &r, double threshold)
{
    LimitProbeOutcome o; o.completed = true; o.sample.runId = "run-" + r.attemptId; o.sample.parameter = r.parameter;
    o.sample.side = r.parameter >= threshold ? L::Side::Above : L::Side::Below; o.sample.convergenceKnown = o.sample.converged = true; return o;
}
L::Spec tSpec() { L::Spec s; s.domain = L::Domain::signedBond(); s.lo = 0; s.hi = 1; s.width = 0.001; s.specDigest = "spec-T"; s.maxAttempts = 32; return s; }
Fluid::FluidDesign bubble()
{
    using namespace Fluid;
    auto d = FluidDesign::empty(); d.units.system = "dimensionless"; d.fluids[0].density = "1"; d.fluids[1].density = "0"; d.fluids[1].tension = "1";
    d.gravity.enabled = true; d.gravity.bond = "0"; d.gravity.direction = {"0", "0", "-1"}; d.acceleration.model = "both"; d.acceleration.omega = "2";
    d.mesh.targetLength = "0.4"; d.study.refinements = 1; d.study.iterations = 2000; d.study.tolerance = "1e-7"; d.study.convergenceIterations = 5000;
    Feature tank; tank.id = "tank"; tank.name = "Tank"; tank.kind = FeatureKind::DomedTank; tank.role = Role::Wall; tank.dims = {{"radius", "1"}, {"length", "0"}, {"low_aspect", "1"}, {"high_aspect", "1"}, {"wall", "0"}};
    Feature gas; gas.id = "gas"; gas.name = "Gas"; gas.kind = FeatureKind::Sphere; gas.role = Role::Gas; gas.fluid = d.fluids[1].id; gas.dims = {{"radius", "0.4"}};
    d.features = {tank, gas}; return d;
}
}

UNIT_SUITE(mcpLimitSearch)
{
    // Fixture T through the asynchronous job driver, delivered on a later turn.
    auto t = drive(tSpec(), [](const L::Request &r, int, auto done, JobManager &jobs, const QString &) {
        QTimer::singleShot(1, &jobs, [r, done] { done(observed(r, 0.375)); });
    });
    u.check(t.terminal && t.state == "done" && t.search.lo == 0.3740234375 && t.search.hi == 0.375 && t.rows.size() == 12 && t.calls == 12, "job T: exact bracket from 12 asynchronous cold probes");
    u.check(t.total == 0, "job T: adaptive attempt cap is never the progress denominator");
    u.check(t.rows.first().toObject().value("delivery") == "accepted" && t.rows.first().toObject().value("bond").toString().size() > 0, "job T: every attempt row retained with exact Bo");
    // A repeated completion callback is ignored.
    auto twice = drive(tSpec(), [](const L::Request &r, int, auto done, JobManager &jobs, const QString &) {
        QTimer::singleShot(1, &jobs, [r, done] { done(observed(r, 0.375)); done(observed(r, 0.375)); });
    });
    u.check(twice.state == "done" && twice.rows.size() == 12, "job: repeated completion callback ignored");
    u.check(twice.intervals.size() == 12 && !twice.intervals.first().toObject().contains("lower")
            && twice.intervals.last().toObject()["upper"] == "0.375", "live bounds wait for both sides and ignore repeated delivery");
    // 1a: a failed attempt ends the search and cannot move a bound.
    auto failed = drive(tSpec(), [](const L::Request &r, int call, auto done, JobManager &jobs, const QString &) {
        QTimer::singleShot(1, &jobs, [r, call, done] { if (call == 2) { LimitProbeOutcome o; o.failure = "worker_exit"; o.retryable = true; done(o); } else done(observed(r, 0.375)); });
    });
    u.check(failed.state == "attempt_failed" && failed.search.lo == 0 && failed.search.hi == 1 && failed.rows.size() == 3 && failed.rows[2].toObject().value("failure") == "worker_exit", "job 1a: failed attempt retained, bounds unchanged, no retry");
    // 1b: one verified replacement under the same probe.
    auto spec = tSpec(); spec.retriesPerProbe = 1;
    auto retried = drive(spec, [](const L::Request &r, int call, auto done, JobManager &jobs, const QString &) {
        QTimer::singleShot(1, &jobs, [r, call, done] { if (call == 3) { LimitProbeOutcome o; o.failure = "silent_timeout during solve"; o.retryable = true; done(o); } else done(observed(r, 0.375)); });
    });
    u.check(retried.state == "done" && retried.rows.size() == 13 && retried.calls == 13 && retried.search.ledger.attemptsFor(retried.rows[3].toObject().value("probe").toString().toStdString()) == 2,
            "job 1b: exactly one replacement attempt, then the same bracket");
    u.check(retried.search.lo == 0.3740234375 && retried.search.hi == 0.375, "job 1b: retry does not change the bracket");
    const auto beforeExit = retried.intervals.at(2).toObject(), exit = retried.intervals.at(3).toObject();
    const auto replacement = retried.intervals.at(4).toObject();
    u.check(exit["count"] == 4 && beforeExit["lower"] == exit["lower"] && beforeExit["upper"] == exit["upper"]
            && exit["width"] == "0.5" && replacement["count"] == 5 && replacement["width"] == "0.25",
            "live retry shows failure without narrowing until replacement accepted");
    // Stop wins over a pending retry; the launched attempt is still awaited.
    auto stopped = drive(spec, [](const L::Request &r, int call, auto done, JobManager &jobs, const QString &job) {
        QTimer::singleShot(1, &jobs, [r, call, done, &jobs, job] {
            if (call == 2) { jobs.cancel(job); LimitProbeOutcome o; o.failure = "worker_exit"; o.retryable = true; done(o); } else done(observed(r, 0.375));
        });
    });
    u.check(stopped.state == "cancelled" && stopped.calls == 3 && stopped.rows.size() == 3, "job: Stop prevents the pending retry and further launches");
    auto late = drive(spec, [](const L::Request &r, int call, auto done, JobManager &jobs, const QString &job) {
        QTimer::singleShot(1, &jobs, [r, call, done, &jobs, job] {
            if (call == 2) {
                LimitProbeOutcome lost; lost.failure = "worker_exit"; lost.retryable = true;
                done(lost);
                return;
            }
            auto result = observed(r, 0.375);
            if (r.attempt == 2) {
                jobs.cancel(job);
                result.seconds = 4.25;
                done(result);
            }
            done(result);
        });
    });
    u.check(late.state == "cancelled" && late.calls == 4 && late.rows.size() == 4
            && late.search.lo == 0 && late.search.hi == 1 && late.rows.last().toObject()["delivery"] == "stale"
            && late.search.ledger.chargedSeconds() == 4.25, "job 1b: Stop rejects late replacement twice, charges once and preserves bounds");
    auto denied = drive(spec, [](const L::Request &r, int call, auto done, JobManager &jobs, const QString &) {
        QTimer::singleShot(1, &jobs, [r, call, done] {
            if (call == 2) {
                LimitProbeOutcome lost; lost.failure = "storage: write denied"; done(lost);
            }
            done(observed(r, 0.375));
        });
    });
    u.check(denied.state == "attempt_failed" && denied.calls == 3 && denied.rows.size() == 3
            && denied.search.lo == 0 && denied.search.hi == 1, "job 1b: no retry or late success after storage failure");

    // Shared frozen spec for panel and MCP.
    const auto design = bubble();
    QJsonObject args{{"design", design.toJson()}, {"gas", "Gas"}, {"axis", "z"}, {"plane", 0.4}, {"tolerance", 0.001}, {"bracket", QJsonArray{-1, 1}}, {"width", 0.0625}};
    QString why; const auto parsed = parseLimitSearch(args, &why);
    u.check(parsed && parsed->body == "1" && parsed->command == "fluid_solve" && parsed->spec.lo == -1 && parsed->spec.hi == 1, "spec: bubble fixture parses: " + why);
    if (parsed) {
        u.check(QRegularExpression("^[0-9a-f]{64}$").match(QString::fromStdString(parsed->spec.specDigest)).hasMatch() && parsed->frozen.value("design_sha256") == design.sha256Hex(), "spec: SHA-256 digest of the frozen record");
        const auto again = parseLimitSearch(args, &why);
        auto moved = args; moved["plane"] = 0.41; const auto other = parseLimitSearch(moved, &why);
        u.check(again && other && again->spec.specDigest == parsed->spec.specDigest && other->spec.specDigest != parsed->spec.specDigest, "spec: digest stable and sensitive to the plane");
        u.check(parsed->frozen.value("observable").toObject().value("frame") == "model" && parsed->frozen.value("parameter").toObject().value("lower") == "-1", "spec: model frame and signed bounds recorded");
    }
    const auto refused = [&](std::function<void(QJsonObject &)> edit, const QString &text) {
        auto copy = args; edit(copy); QString reason; const bool ok = !parseLimitSearch(copy, &reason) && reason.contains(text, Qt::CaseInsensitive);
        if (!ok) u.check(false, "unexpected reason: " + reason);
        return ok;
    };
    u.check(refused([](QJsonObject &a) { a["bracket"] = QJsonArray{1, -1}; }, "lower bound") && refused([](QJsonObject &a) { a["bracket"] = QJsonArray{0.5}; }, "two numbers")
            && refused([](QJsonObject &a) { a["width"] = 0; }, "width"), "spec: unordered range and nonpositive width refused");
    u.check(refused([](QJsonObject &a) { a["gas"] = "Nothing"; }, "missing gas"), "spec: missing body refused");
    u.check(refused([](QJsonObject &a) { a["tolerance"] = -1; }, "tolerance") && refused([](QJsonObject &a) { a["silence_s"] = 10; a["attempt_s"] = 5; }, "worker limits"), "spec: negative tolerance and inverted worker limits refused");
    u.check(refused([](QJsonObject &a) { a["retries"] = 2; }, "retry") && refused([](QJsonObject &a) { a["retries"] = 0.5; }, "retries"), "spec: retry allowance bounded");
    auto si = design; si.units.system = "si";
    u.check(refused([&](QJsonObject &a) { a["design"] = si.toJson(); }, "dimensionless"), "spec: SI design refused");
    auto gradient = design; gradient.acceleration.model = "gradient";
    u.check(refused([&](QJsonObject &a) { a["design"] = gradient.toJson(); }, "uniform"), "spec: gradient-only acceleration refused");
    u.check(refused([](QJsonObject &a) { a["schedule"] = "no_such_schedule"; }, "schedule"), "spec: unknown schedule refused");

    // Result shape: run links only for a qualified pair.
    if (parsed) {
        const auto done = limitSearchResult(t.search, t.rows, *parsed);
        u.check(done.value("qualified").toBool() && done.value("bracket").toObject().value("lower") == "0.3740234375" && done.value("bracket").toObject().value("upper") == "0.375"
                    && !done.value("bracket").toObject().value("lower_run").toString().isEmpty() && !done.contains("last_supported"), "result: qualified bracket with both run links");
        u.check(done.value("mesh_resolution").toString().startsWith("not_evaluated") && done.value("hessian").toString().startsWith("not_evaluated") && done.value("attempts").toArray().size() == 12,
                "result: separate mesh and Hessian fields, every attempt listed");
        const auto gap = limitSearchResult(failed.search, failed.rows, *parsed);
        u.check(!gap.value("qualified").toBool() && !gap.contains("bracket") && gap.value("last_supported").toObject().value("lower") == "0" && gap.value("reason").toString().contains("worker_exit"),
                "result: unresolved outcome keeps last supported interval and reason");
    }

    // Registration, schema and budget refusal before engines start.
    QTemporaryDir tmp; Policy policy; policy.addRoot(tmp.path(), true); EnginePool pool(policy, []() -> HeadlessWorkspace * { return nullptr; });
    SessionManager sessions(pool, policy, tmp.path()); JobManager jobs; ToolRegistry tools; registerLimitSearchTools(tools, sessions, pool, jobs);
    const auto *tool = tools.find("limit_search_find");
    u.check(tool && tool->toolset == "jobs" && tool->destructive, "registered in jobs toolset as destructive");
    if (!tool) return;
    auto registered = tool->inputSchema; auto properties = registered.value("properties").toObject(); properties.remove("plan_id"); registered["properties"] = properties;
    u.check(registered == limitSearchSchema(), "panel and MCP share one schema");
    ToolResult r; policy.budget.engines = 0; tool->handler(args, {}, [&](ToolResult v) { r = v; });
    u.check(r.isError && r.structured.value("needs_confirmation").toBool(), "engine budget asks before launching");
    policy.budget.engines = 4; auto many = args; many["max_attempts"] = 100000; tool->handler(many, {}, [&](ToolResult v) { r = v; });
    u.check(r.isError && r.structured.value("needs_confirmation").toBool(), "attempt budget above project points asks before launching");
    tool->handler(QJsonObject{{"design", QJsonObject{}}, {"gas", "Gas"}, {"axis", "z"}, {"plane", 0}, {"bracket", QJsonArray{-1, 1}}, {"width", 0.1}}, {}, [&](ToolResult v) { r = v; });
    u.check(r.isError && !r.structured.contains("id"), "invalid document fails before scheduling engines");
    // Exercise the real RunStore refusal before a worker can be reserved.
    policy.budget.diskGb = 0;
    args["retries"] = 1;
    tool->handler(args, {}, [&](ToolResult v) { r = v; });
    const auto id = r.structured["id"].toString();
    QEventLoop loop;
    JobRecord blocked;
    jobs.wait(id, 5000, [&](JobRecord record) { blocked = record; loop.quit(); });
    if (blocked.id.isEmpty() && !id.isEmpty()) loop.exec();
    u.check(!id.isEmpty() && blocked.state == "failed" && blocked.result["error"] == "over_budget"
            && blocked.progress == 0 && !blocked.result.contains("bracket"),
            "job 1b: disk quota denies initial status write before any attempt despite retry allowance");

    // Allow the parent status but deny the larger frozen spec.
    policy.budget.diskGb = 512.0 / (1024 * 1024 * 1024);
    tool->handler(args, {}, [&](ToolResult v) { r = v; });
    const auto quotaId = r.structured["id"].toString();
    JobRecord quota;
    jobs.wait(quotaId, 5000, [&](JobRecord record) { quota = record; loop.quit(); });
    if (quota.id.isEmpty() && !quotaId.isEmpty()) loop.exec();
    const QDir runs(tmp.filePath("runs"));
    int settled = 0;
    for (const auto &dir : runs.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        if (!runs.exists(dir + "/status.json")) continue;
        const auto status = RunStore(tmp.path()).readJson(dir, "status.json");
        if (status && status->value("status") == "failed" && status->value("run_kind") == "limit_search"
            && status->value("elapsed_s").toDouble(-1) == 0 && !runs.exists(dir + "/spec.json")) ++settled;
    }
    u.check(quota.state == "failed" && quota.result["error"] == "over_budget" && settled == 1,
            "FIX-178: denied frozen spec leaves one settled parent and no retry");

    // FIX-178. The null launcher fails after creating real probe records.
    policy.budget.diskGb = 1;
    tool->handler(args, {}, [&](ToolResult v) { r = v; });
    const auto launchId = r.structured["id"].toString();
    JobRecord failedLaunch;
    jobs.wait(launchId, 5000, [&](JobRecord record) { failedLaunch = record; loop.quit(); });
    if (failedLaunch.id.isEmpty() && !launchId.isEmpty()) loop.exec();
    const auto result = failedLaunch.result;
    const auto probes = result["probes"].toArray();
    RunStore reopened(tmp.path());
    const auto parent = reopened.readJson(result["search_id"].toString(), "status.json");
    u.check(failedLaunch.state == "failed" && !probes.isEmpty() && parent
            && parent->value("status") == "failed" && parent->value("elapsed_s").toDouble(-1) == 0,
            "FIX-178: failed search parent settles before shutdown with no duplicate charge");
    double total = 0;
    for (const auto &value : probes) {
        const auto row = value.toObject();
        const auto status = reopened.readJson(row["run_id"].toString(), "status.json");
        u.check(status && status->value("status") == "failed" && status->value("elapsed_s") == row["seconds"]
                && row["failure"].toString().contains("Engine launch failed") && !row["retryable"].toBool(),
                "FIX-178: failed launch records measured duration and cannot retry");
        total += row["seconds"].toDouble();
    }
    u.near(reopened.recordedSeconds(), total, 1e-12, "FIX-178: reopened project charges only attempts");
}
