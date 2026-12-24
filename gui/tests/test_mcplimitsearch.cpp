#include "fluid/limitprediction.h"
#include "fluid/limitfamilytable.h"
#include "fluid/limitfamilyplot.h"
#include "unit.h"
#include "mcp/tools_limitsearch.h"
#include "mcp/jobs.h"
#include "mcp/runstore.h"
#include "mcp/sessions.h"
#include "fluid/limitadapter.h"
#include <QCryptographicHash>
#include <QDir>
#include <QEventLoop>
#include <QFileInfo>
#include <QJsonDocument>
#include <QUrl>
#include <QRegularExpression>
#include <QSet>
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

    // SE-FIT A2.1: signed Bo stays byte-identical. Both digests were recorded
    // before the parameter argument existed (design hash replaced: new IDs per run).
    const auto digest = [](const QJsonObject &o) { return QString::fromLatin1(QCryptographicHash::hash(QJsonDocument(o).toJson(QJsonDocument::Compact), QCryptographicHash::Sha256).toHex()); };
    auto named = args; named["parameter"] = "signed_bond"; const auto explicitBond = parseLimitSearch(named, &why);
    u.check(parsed && explicitBond && explicitBond->frozen == parsed->frozen && explicitBond->spec.specDigest == parsed->spec.specDigest, "A2.1: naming signed_bond changes nothing");
    if (parsed) {
        auto fixed = *parsed; fixed.frozen["design_sha256"] = "D"; fixed.spec.specDigest = "S";
        u.check(digest(fixed.frozen) == "a6373862994f59858b37ccb6e269ac4ebd106f28e6b1e32f1968a2dc38bf9e70", "A2.1: signed Bo frozen spec is byte-identical to the recorded one");
        // The two endpoint probes run together and may finish in either order.
        // The recorded digest has the upper endpoint (p01) first.
        auto rows = t.rows;
        if (rows[0].toObject()["probe"] == "p00") { const auto lower = rows.takeAt(0); rows.insert(1, lower); }
        u.check(digest(limitSearchResult(t.search, rows, fixed)) == "63238e44daedff7dd7b8ee06f964fbca3dd7dbe1a98156c3c39f08b3a710be94", "A2.1: signed Bo rows and result are byte-identical to the recorded ones");
    }
    // Gas volume through the same entry.
    auto volumeArgs = args; volumeArgs["parameter"] = "gas_volume"; volumeArgs["bracket"] = QJsonArray{0.2, 0.35}; volumeArgs["width"] = 0.01;
    const auto volume = parseLimitSearch(volumeArgs, &why);
    u.check(volume && volume->gasVolume() && volume->gasId == "gas" && volume->body == "1" && volume->spec.domain.name == "gas_volume", "volume: bubble fixture parses: " + why);
    if (volume) {
        const auto p = volume->frozen.value("parameter").toObject();
        u.check(p["name"] == "gas_volume" && p["domain"] == "finite positive reals" && p["unit"] == "L0^3" && p["gas_feature"] == "gas"
                && p["lower"].toString().toDouble() == 0.2 && p["upper"].toString().toDouble() == 0.35, "volume: name, domain, unit, feature and exact bounds frozen");
        auto byId = volumeArgs; byId["gas"] = "gas"; const auto same = parseLimitSearch(byId, &why);
        u.check(same && same->gasId == volume->gasId && same->body == volume->body, "volume: gas accepted by feature ID or name");
        const auto reloaded = QJsonDocument::fromJson(QJsonDocument(volume->frozen).toJson()).object();
        u.check(digest(reloaded).toStdString() == volume->spec.specDigest, "volume: frozen spec reloads to the same digest");
        // The job driver over volumes: V rising, tolerance band, contradictions.
        auto s = volume->spec; s.width = 1e-6; s.maxAttempts = 64;
        const auto later = [](std::function<LimitProbeOutcome(const L::Request &, int)> f) -> Script {
            return [f](const L::Request &r, int call, auto done, JobManager &jobs, const QString &) { QTimer::singleShot(1, &jobs, [f, r, call, done] { const auto o = f(r, call); done(o); done(o); }); };
        };
        const auto found = drive(s, later([](const L::Request &r, int) { return observed(r, 0.268); }));
        const auto result = limitSearchResult(found.search, found.rows, *volume);
        const auto bracket = result["bracket"].toObject(); const auto row = found.rows.first().toObject();
        u.check(found.state == "done" && found.rows.size() == found.calls && found.search.lo < 0.268 && found.search.hi >= 0.268 && found.search.hi - found.search.lo <= 1e-6, "volume: bracket found, duplicate callbacks ignored");
        u.check(result["parameter"] == "gas_volume" && result["units"].toObject()["value"] == "L0^3" && !result["units"].toObject().contains("bond"), "volume: result names the parameter and its unit");
        u.check(row.contains("value") && !row.contains("bond") && !row.contains("gas_volume"), "volume: requested value kept apart from the solved gas_volume");
        const auto back = QJsonDocument::fromJson(QJsonDocument(result).toJson()).object()["bracket"].toObject();
        u.check(back["lower"].toString().toDouble() == found.search.lo && back["upper"].toString().toDouble() == found.search.hi
                && !bracket["lower_run"].toString().isEmpty() && !bracket["upper_run"].toString().isEmpty() && bracket["lower_run"] != bracket["upper_run"], "volume: full-precision reload and both run links");
        auto down = s; down.sense = L::Sense::Falling;
        const auto flip = [](LimitProbeOutcome o) { o.sample.side = o.sample.side == L::Side::Above ? L::Side::Below : L::Side::Above; return o; };
        const auto falling = drive(down, later([flip](const L::Request &r, int) { return flip(observed(r, 0.268)); }));
        u.check(falling.state == "done" && falling.search.lo == found.search.lo && falling.search.hi == found.search.hi, "volume: falling sense finds the same bracket");
        u.check(drive(s, later([flip](const L::Request &r, int) { return flip(observed(r, 0.268)); })).state == "wrong_sense", "volume: reversed sense refused");
        const auto equal = drive(s, later([](const L::Request &r, int) { return observed(r, 1); }));
        u.check(equal.state == "not_bracketed" && equal.calls == 2 && !limitSearchResult(equal.search, equal.rows, *volume).contains("bracket"), "volume: equal endpoint sides give no bracket");
        const auto band = drive(s, later([](const L::Request &r, int call) { auto o = observed(r, 0.268); if (call == 2) o.sample.side = L::Side::Indeterminate; return o; }));
        u.check(band.state == "indeterminate" && band.search.lo == 0.2 && band.search.hi == 0.35, "volume: tolerance band stops without moving a bound");
        const auto unconverged = drive(s, later([](const L::Request &r, int call) { auto o = observed(r, 0.268); if (call == 2) o.sample.convergenceKnown = false; return o; }));
        u.check(unconverged.state == "convergence_missing" && unconverged.search.hi == 0.35, "volume: missing convergence stops the search");
        // Batched interior probes return out of order: the later one is contradictory.
        auto wide = s; wide.perRound = 3; std::vector<std::function<void()>> held;
        const auto contradictory = drive(wide, [&held](const L::Request &r, int call, auto done, JobManager &jobs, const QString &) {
            auto o = observed(r, 0.268); if (call >= 2) o.sample.side = call == 2 ? L::Side::Above : L::Side::Below;
            if (call < 2) { QTimer::singleShot(1, &jobs, [o, done] { done(o); }); return; }
            held.push_back([o, done] { done(o); });
            if (held.size() == 3) QTimer::singleShot(1, &jobs, [&held] { for (auto it = held.rbegin(); it != held.rend(); ++it) (*it)(); });
        });
        u.check(contradictory.state == "non_monotone" && contradictory.search.lo == 0.2 && contradictory.search.hi == 0.35, "volume: contradictory out-of-order evidence never narrows: " + contradictory.state);
        auto fine = s; fine.lo = 0.25; fine.hi = std::nextafter(std::nextafter(0.25, 1), 1); fine.width = 1e-20;
        const auto exhausted = drive(fine, later([fine](const L::Request &r, int) { return observed(r, fine.hi); }));
        u.check(exhausted.state == "precision_exhausted", "volume: exhausted precision reported: " + exhausted.state);
    }
    const auto volumeRefused = [&](std::function<void(QJsonObject &)> edit, const QString &text) {
        auto copy = volumeArgs; edit(copy); QString reason; const bool ok = !parseLimitSearch(copy, &reason) && reason.contains(text, Qt::CaseInsensitive);
        if (!ok) u.check(false, "unexpected volume reason: " + reason);
        return ok;
    };
    u.check(volumeRefused([](QJsonObject &a) { a["bracket"] = QJsonArray{0, 0.3}; }, "domain") && volumeRefused([](QJsonObject &a) { a["bracket"] = QJsonArray{-0.1, 0.3}; }, "domain"), "volume: zero and negative bounds refused");
    u.check(volumeRefused([](QJsonObject &a) { a["width"] = 1e-16; }, "spacing"), "volume: width below the radius resolution refused");
    u.check(volumeRefused([](QJsonObject &a) { a["bracket"] = QJsonArray{0.2, 40}; }, "upper volume"), "volume: a bubble larger than the tank is refused before launch");
    u.check(volumeRefused([](QJsonObject &a) { a["gas"] = "Tank"; }, "missing gas") && volumeRefused([](QJsonObject &a) { a["parameter"] = "mass"; }, "parameter"), "volume: non-gas feature and unknown parameter refused");
    auto boxed = design; for (auto &f : boxed.features) if (f.id == "gas") { f.kind = Fluid::FeatureKind::Box; f.dims = {{"width", "0.4"}, {"depth", "0.4"}, {"height", "0.4"}}; }
    u.check(volumeRefused([&](QJsonObject &a) { a["design"] = boxed.toJson(); }, "sphere"), "volume: a gas body that is not a sphere is refused");
    u.check(!limitFamilySchema()["properties"].toObject().contains("parameter"), "volume: family search stays signed Bo only");

    // SE-FIT A2.2: an explicitly writable runtime parameter through the same entry.
    // It drives the load here, so its domain is signed.
    auto writable = design; writable.parameters = {{"load", "Load_bo", "0.25", true}, {"fixed", "fixed_bo", "0.25", false}}; writable.gravity.bond = "Load_bo";
    auto runtimeArgs = args; runtimeArgs["design"] = writable.toJson(); runtimeArgs["parameter"] = "runtime_parameter";
    runtimeArgs["runtime"] = QJsonObject{{"name", "load_bo"}, {"unit", "1"}, {"domain", QJsonArray{-2, 2}}};
    const auto runtime = parseLimitSearch(runtimeArgs, &why);
    u.check(runtime && runtime->runtime && runtime->runtime->name == "Load_bo" && runtime->body == "1" && runtime->spec.domain.name == "runtime_parameter" && runtime->spec.domain.lo == -2 && runtime->spec.domain.hi == 2,
            "runtime: declared parameter parses: " + why);
    if (runtime) {
        const auto p = runtime->frozen.value("parameter").toObject();
        u.check(p["name"] == "runtime_parameter" && p["runtime_parameter"] == "Load_bo" && p["unit"] == "1" && p["legal_lower"] == "-2" && p["legal_upper"] == "2" && p["lower"] == "-1" && p["upper"] == "1",
                "runtime: name, unit, legal domain and exact bounds frozen");
        const auto reloaded = QJsonDocument::fromJson(QJsonDocument(runtime->frozen).toJson()).object();
        u.check(digest(reloaded).toStdString() == runtime->spec.specDigest, "runtime: frozen spec reloads to the same digest");
        auto wider = runtimeArgs; wider["runtime"] = QJsonObject{{"name", "load_bo"}, {"unit", "1"}, {"domain", QJsonArray{-3, 2}}};
        const auto other = parseLimitSearch(wider, &why);
        u.check(other && other->spec.specDigest != runtime->spec.specDigest, "runtime: digest covers the declared domain");
        auto s = runtime->spec; s.width = 1e-6; s.maxAttempts = 64;
        const auto later = [](std::function<LimitProbeOutcome(const L::Request &, int)> f) -> Script {
            return [f](const L::Request &r, int call, auto done, JobManager &jobs, const QString &) { QTimer::singleShot(1, &jobs, [f, r, call, done] { const auto o = f(r, call); done(o); done(o); }); };
        };
        const auto flip = [](LimitProbeOutcome o) { o.sample.side = o.sample.side == L::Side::Above ? L::Side::Below : L::Side::Above; return o; };
        for (double root : {-0.375, 0.375}) {   // both signs, both senses, exact reload and links
            const auto sign = root < 0 ? QString("runtime negative: ") : QString("runtime positive: ");
            const auto found = drive(s, later([root](const L::Request &r, int) { return observed(r, root); }));
            u.check(found.state == "done" && found.rows.size() == found.calls && found.search.lo < root && found.search.hi >= root && found.search.hi - found.search.lo <= 1e-6, sign + "bracket found, duplicate callbacks ignored");
            const auto result = QJsonDocument::fromJson(QJsonDocument(limitSearchResult(found.search, found.rows, *runtime)).toJson()).object(); const auto back = result["bracket"].toObject();
            u.check(back["lower"].toString().toDouble() == found.search.lo && back["upper"].toString().toDouble() == found.search.hi && !back["lower_run"].toString().isEmpty() && !back["upper_run"].toString().isEmpty()
                        && back["lower_run"] != back["upper_run"], sign + "full-precision reload and both run links");
            u.check(result["parameter"] == "runtime_parameter" && result["units"].toObject()["value"] == "1" && found.rows.first().toObject().contains("value") && !found.rows.first().toObject().contains("bond"), sign + "result names the parameter kind and declared unit");
            auto down = s; down.sense = L::Sense::Falling;
            const auto falling = drive(down, later([root, flip](const L::Request &r, int) { return flip(observed(r, root)); }));
            u.check(falling.state == "done" && falling.search.lo == found.search.lo && falling.search.hi == found.search.hi, sign + "falling sense finds the same bracket");
        }
        u.check(drive(s, later([flip](const L::Request &r, int) { return flip(observed(r, 0.375)); })).state == "wrong_sense", "runtime: reversed sense refused");
        const auto equal = drive(s, later([](const L::Request &r, int) { return observed(r, 5); }));
        u.check(equal.state == "not_bracketed" && equal.calls == 2 && !limitSearchResult(equal.search, equal.rows, *runtime).contains("bracket"), "runtime: equal endpoint sides give no bracket");
        const auto band = drive(s, later([](const L::Request &r, int call) { auto o = observed(r, 0.375); if (call == 2) o.sample.side = L::Side::Indeterminate; return o; }));
        u.check(band.state == "indeterminate" && band.search.lo == -1 && band.search.hi == 1, "runtime: tolerance band stops without moving a bound");
        const auto unconverged = drive(s, later([](const L::Request &r, int call) { auto o = observed(r, 0.375); if (call == 2) o.sample.convergenceKnown = false; return o; }));
        u.check(unconverged.state == "convergence_missing" && unconverged.search.lo == -1 && unconverged.search.hi == 1, "runtime: missing convergence stops the search");
        auto wide = s; wide.perRound = 3; std::vector<std::function<void()>> held;
        const auto contradictory = drive(wide, [&held](const L::Request &r, int call, auto done, JobManager &jobs, const QString &) {
            auto o = observed(r, 0.375); if (call >= 2) o.sample.side = call == 2 ? L::Side::Above : L::Side::Below;
            if (call < 2) { QTimer::singleShot(1, &jobs, [o, done] { done(o); }); return; }
            held.push_back([o, done] { done(o); });
            if (held.size() == 3) QTimer::singleShot(1, &jobs, [&held] { for (auto it = held.rbegin(); it != held.rend(); ++it) (*it)(); });
        });
        u.check(contradictory.state == "non_monotone" && contradictory.search.lo == -1 && contradictory.search.hi == 1, "runtime: contradictory out-of-order evidence never narrows: " + contradictory.state);
        auto fine = s; fine.lo = 0.25; fine.hi = std::nextafter(std::nextafter(0.25, 1), 1); fine.width = 1e-20;
        const auto exhausted = drive(fine, later([fine](const L::Request &r, int) { return observed(r, fine.hi); }));
        u.check(exhausted.state == "precision_exhausted", "runtime: exhausted precision reported: " + exhausted.state);
    }
    const auto runtimeRefused = [&](std::function<void(QJsonObject &)> edit, const QString &text) {
        auto copy = runtimeArgs; edit(copy); QString reason; const bool ok = !parseLimitSearch(copy, &reason) && reason.contains(text, Qt::CaseInsensitive);
        if (!ok) u.check(false, "unexpected runtime reason: " + reason);
        return ok;
    };
    u.check(runtimeRefused([](QJsonObject &a) { a["bracket"] = QJsonArray{-1, 2.5}; }, "domain"), "runtime: bracket beyond the declared domain refused");
    u.check(runtimeRefused([](QJsonObject &a) { a.remove("runtime"); }, "runtime is required") && runtimeRefused([](QJsonObject &a) { a["parameter"] = "signed_bond"; }, "refused otherwise"), "runtime: declaration required exactly with its parameter kind");
    u.check(runtimeRefused([](QJsonObject &a) { a["runtime"] = QJsonObject{{"name", "fixed_bo"}, {"unit", "1"}, {"domain", QJsonArray{-2, 2}}}; }, "not marked runtime"), "runtime: ordinary design parameter refused");
    auto sized = writable; for (auto &f : sized.features) if (f.id == "gas") f.dims["radius"] = "0.4+Load_bo";
    u.check(runtimeRefused([&](QJsonObject &a) { a["design"] = sized.toJson(); a["bracket"] = QJsonArray{0, 1.5}; }, "upper value"), "runtime: geometry that no longer fits is refused before launch");
    u.check(!limitFamilySchema()["properties"].toObject().contains("runtime"), "runtime: family search stays signed Bo only");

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
    // A volume search reaches the launcher with its regenerated geometry recorded.
    policy.budget.diskGb = 1;
    tool->handler(volumeArgs, {}, [&](ToolResult v) { r = v; });
    JobRecord volumeJob;
    jobs.wait(r.structured["id"].toString(), 5000, [&](JobRecord record) { volumeJob = record; loop.quit(); });
    if (volumeJob.id.isEmpty()) loop.exec();
    const auto volumeRow = volumeJob.result["probes"].toArray().first().toObject();
    const auto mapped = RunStore(tmp.path()).readJson(volumeRow["run_id"].toString(), "mapping.json");
    u.check(volumeJob.state == "failed" && volumeRow["value"].toString().toDouble() == 0.2 && mapped && mapped->value("gas_volume") == volumeRow["value"]
            && std::abs(mapped->value("generated_target").toString().toDouble() - 0.2) <= 0.2e-14 && !mapped->value("radius").toString().isEmpty(),
            "volume: probe record keeps the requested volume, radius and generated target");
    tool->handler(runtimeArgs, {}, [&](ToolResult v) { r = v; });
    JobRecord runtimeJob;
    jobs.wait(r.structured["id"].toString(), 5000, [&](JobRecord record) { runtimeJob = record; loop.quit(); });
    if (runtimeJob.id.isEmpty()) loop.exec();
    const auto runtimeRow = runtimeJob.result["probes"].toArray().first().toObject();
    const auto written = RunStore(tmp.path()).readJson(runtimeRow["run_id"].toString(), "mapping.json");
    u.check(runtimeJob.state == "failed" && runtimeRow["value"] == "-1" && written && written->value("value") == "-1" && written->value("runtime_parameter") == "Load_bo" && written->value("unit") == "1",
            "runtime: probe record keeps the parameter, value and unit");
}

// SE-FIT A5 family job: parse, per-case request, and the one-at-a-time driver
// with a fake window runner that resolves each Search without an engine.
namespace {
struct FamilyOutcome { L::FamilyRun run; QStringList order; int calls = 0; bool terminal = false; };
// threshold(angle) places the event; fail(angle) refuses that case's search.
FamilyOutcome driveFamily(const LimitFamilyRequest &req, std::function<double(double)> threshold, std::function<bool(double)> fail = {},
                          std::function<bool(int)> affordable = {}, int cancelAt = -1, bool repeat = false)
{
    JobManager jobs; QEventLoop loop; FamilyOutcome out; QString id;
    const auto run = startLimitFamily(req);
    id = jobs.start("test", {}, [&](JobHandle &job) {
        driveLimitFamily(jobs, job, run, req, [&](const L::FamilyJob &j, const LimitSearchRequest &c, LimitWindowDone done) {
            const double angle = req.family.angles[std::size_t(j.index) % req.family.angles.size()];
            const int call = out.calls++;
            out.order << QString::fromStdString(j.caseKey + "@" + j.branch + (j.cold ? ":cold" : ":warm"));
            if (call == cancelAt) jobs.cancel(id);
            QTimer::singleShot(1, &jobs, [&, c, angle, done, call] {
                if (fail && fail(angle)) { done({}, {}, "Engine launch failed"); return; }
                auto s = L::start(c.spec);
                if (cancelAt == call) L::cancel(s);
                for (auto batch = L::reserve(s); !batch.empty(); batch = L::reserve(s))
                    for (const auto &r : batch) {
                        L::Sample x; x.attemptId = r.attemptId; x.runId = "run-" + std::to_string(call) + "-" + r.attemptId; x.parameter = r.parameter; x.branch = c.spec.branch; x.specDigest = c.spec.specDigest;
                        x.side = r.parameter >= threshold(angle) ? L::Side::Above : L::Side::Below; x.convergenceKnown = x.converged = true;
                        L::record(s, x, 1);
                    }
                done(s, QString("search-%1").arg(call), {});
                if (repeat) done(s, QString("again-%1").arg(call), {});
            });
        }, [&] { return !affordable || affordable(out.calls); },
        [&](L::FamilyRun r) { out.run = r; job.finish({}); loop.quit(); });
    });
    QTimer::singleShot(10000, &loop, &QEventLoop::quit); loop.exec();
    const auto status = jobs.status(id); out.terminal = status && jobTerminal(status->state);
    return out;
}
QJsonObject familyArgs()
{
    return {{"design", bubble().toJson()}, {"gas", "Gas"}, {"axis", "z"}, {"plane", 0.1}, {"bracket", QJsonArray{-1, 1}}, {"width", 0.01},
            {"angles", QJsonArray{0, 10, 20}}, {"traces", "both"}, {"geometry", "bubble"}};
}
const QJsonObject *rowAt(const QJsonArray &rows, int i, QJsonObject &holder) { holder = i < rows.size() ? rows[i].toObject() : QJsonObject{}; return &holder; }
}

UNIT_SUITE(mcpLimitFamilyPrediction)
{
    QJsonObject family{{"case","a"}, {"trace","forward"}, {"angle","10"},
                       {"family_sha256","digest"}, {"search",1}, {"window","predicted"}};
    const QJsonObject bounds{{"lower","0"}, {"upper","1"}, {"step","predicted"}};
    QJsonObject row{{"case","a"}, {"trace","forward"}, {"angle","10"}, {"branch","cold-1"},
                    {"decisions",QJsonArray{bounds, QJsonObject{{"step","fallback"}}}},
                    {"attempts",QJsonArray{"first/l","first/h","first/m","cold/h"}}};
    auto probe = [](QString id, QString bond, QString side) {
        return QJsonObject{{"attempt_id",id}, {"run_id",id}, {"bond",bond}, {"side",side},
                           {"delivery","accepted"}, {"converged",true}, {"convergence_known",true}};
    };
    const auto low = probe("l","0.0","below"), high = probe("h","1","above");
    QJsonArray probes{low, high, probe("m","0.5","indeterminate")};
    QJsonObject search{{"search_id","first"}, {"state","indeterminate"},
                       {"attempts",QJsonArray{QJsonObject{{"attempt_id","l"},{"status","completed"}},
                                              QJsonObject{{"attempt_id","h"},{"status","completed"}}}}};
    auto lookup = [&] {
        search["spec"] = QJsonObject{{"family",family}, {"parameter",bounds}, {"branch","cold-0"}};
        search["probes"] = probes;
        return Fluid::initialPredictionSides("digest", row, search);
    };
    const auto pair = lookup();
    u.check(pair && pair->lower == "below" && pair->upper == "above", "prediction survives indeterminate midpoint");
    probes[1] = probe("h","1","below");
    const auto both = lookup();
    u.check(both && both->lower == "below" && both->upper == "below", "both below from original endpoints");
    family["search"] = 2;
    u.check(!lookup(), "reject later search");
    family["search"] = 1;
    family["family_sha256"] = "other";
    u.check(!lookup(), "reject foreign family");
    family["family_sha256"] = "digest";
    search["search_id"] = "cold";
    u.check(!lookup(), "reject reused attempt in cold search");
    search["search_id"] = "first";
    probes[1] = probe("h","1","indeterminate");
    u.check(!lookup(), "unknown endpoint");
    probes.removeAt(1);
    u.check(!lookup(), "missing upper");
    probes.append(high);
    probes.append(high);
    u.check(!lookup(), "ambiguous upper");
}

UNIT_SUITE(limitTracePair)
{
    QJsonObject f{{"geometry","fixture"}, {"angle","30"}, {"trace","forward"}, {"branch","f"},
                  {"status","done"}, {"lower","12.00"}, {"upper","13"}};
    auto r = f;
    r["trace"] = "reverse"; r["branch"] = "r"; r["angle"] = "30.0";
    r["lower"] = "16"; r["upper"] = "17";
    QJsonArray rows;
    for (int i = 0; i < 14; ++i) rows.append(QJsonObject{});
    rows[2] = f; rows[11] = r;
    for (int selected : {2, 11}) {
        const auto pair = Fluid::selectedTracePair(rows, selected);
        u.check(pair && pair->forward == f && pair->reverse == r && pair->disjoint
                && pair->oppositeRow == (selected == 2 ? 11 : 2),
                "both selections preserve ordered source rows and separated bounds");
    }
    u.check(!Fluid::selectedTracePair(rows, -1) && !Fluid::selectedTracePair(rows, 14)
            && !Fluid::selectedTracePair(rows, 0), "no pair without a valid selection");
    auto duplicate = rows;
    r["branch"] = "other";
    duplicate.append(r);
    u.check(!Fluid::selectedTracePair(duplicate, 2), "ambiguous reverse branch");
    r["status"] = "failed"; duplicate[14] = r;
    u.check(!Fluid::selectedTracePair(duplicate, 11), "duplicates count before gap filtering");
    int opposite = -1;
    auto gap = rows;
    gap[11] = r;
    u.check(!Fluid::selectedTracePair(gap, 2, &opposite) && opposite == 11
            && !Fluid::selectedTracePair(gap, 11, &opposite) && opposite == 2,
            "a gap identifies the other row without an interval verdict");
    u.check(!Fluid::selectedTracePair(duplicate, 2, &opposite) && opposite == -1,
            "ambiguous gap clears the other row");
    auto changed = [&](QString key, QString value) {
        auto copy = rows;
        auto reverse = copy.at(11).toObject();
        reverse[key] = value; copy[11] = reverse;
        return Fluid::selectedTracePair(copy, 2);
    };
    u.check(!changed("geometry","other") && !changed("angle","nan") && !changed("angle","31")
            && !changed("status","failed") && !changed("branch","") && !changed("lower","18"),
            "reject mismatches, gaps and invalid bounds");
    for (QString key : {"event", "parameter", "angle_unit", "parameter_unit"}) {
        f[key] = "one"; rows[2] = f;
        u.check(!changed(key, "two"), "reject conflicting " + key);
        f.remove(key); rows[2] = f;
    }
    const auto touching = changed("lower","13");
    auto same = f; same["trace"] = "reverse"; rows[11] = same;
    const auto coincident = Fluid::selectedTracePair(rows, 11);
    u.check(touching && !touching->disjoint && coincident && !coincident->disjoint,
            "touching and coincident pairs remain comparable even with equal branch labels");
}

UNIT_SUITE(mcpLimitFamily)
{
    QString why; const auto req = parseLimitFamily(familyArgs(), &why);
    u.check(req.has_value(), "family: valid request parses (" + why + ")");
    if (!req) return;
    u.check(req->family.angles.size() == 3 && req->family.forward && req->family.reverse && req->rotationAxis == 1 && req->window.lo == -1 && req->window.hi == 1
                && !req->args.contains("angles") && !req->digest.isEmpty(), "family: traces, axis default y, outer bracket, family keys split off");

    // Per-case request: window bracket, trace branch, rotated gravity, own digest.
    L::FamilyJob j0{0, "bubble|forward|0", "forward", "cold-0", -1, 1, true, 1}, j1{1, "bubble|forward|10", "forward", "cold-2", -0.25, 0.5, false, 1};
    const auto c0 = familyCaseRequest(*req, j0, 0, &why), c1 = familyCaseRequest(*req, j1, 90, &why);
    u.check(c0 && c1 && c1->spec.lo == -0.25 && c1->spec.hi == 0.5 && c1->spec.branch == "cold-2" && c1->frozen.value("branch") == "cold-2"
                && c1->frozen.value("family").toObject().value("angle") == "90" && c1->frozen.value("family").toObject().value("family_sha256") == req->digest,
            "family case: window bracket, branch and case keys frozen");
    u.check(c0 && c1 && c0->spec.specDigest != c1->spec.specDigest && c1->design.gravity.direction.x == "-1" && c1->design.gravity.direction.z == "0",
            "family case: 90 deg about y turns -z gravity to -x with its own digest");

    // Smooth family: both traces, first case cold, later cases predicted, one search at a time.
    auto smooth = driveFamily(*req, [](double a) { return 0.1 + a / 1000; });
    using Table = Fluid::LimitFamilyTable;
    Table model;
    auto cell = [&](int row, Table::Column col) { return model.index(row, col).data().toString(); };
    auto result = limitFamilyResult(smooth.run, *req); auto rows = result.value("rows").toArray(); QJsonObject h;
    auto decision = [&](int row, int index) {
        return rows.at(row).toObject().value("decisions").toArray().at(index).toObject();
    };
    u.check(!decision(0, 0).contains("source_case") && !decision(3, 0).contains("source_case"), "family cold starts have no prediction source");
    for (int i : {1, 2, 4, 5})
        u.check(decision(i, 0).value("source_case").isString() && decision(i, 0).value("source_case") == rows.at(i - 1).toObject().value("case"),
                "family prediction links the qualified case on its own trace");
    int done = 0; for (const auto &v : rows) done += v.toObject().value("status") == "done";
    u.check(smooth.terminal && smooth.run.state == "done" && rows.size() == 6 && done == 6, "family run: six qualified rows over two traces");
    u.check(smooth.order.size() == 6 && smooth.order.value(0) == "bubble|forward|0@cold-0:cold" && smooth.order.value(1) == "bubble|reverse|20@cold-0:cold"
                && smooth.order.value(2) == "bubble|forward|10@cold-0:warm", "family run: traces alternate, each starts cold then predicts");
    model.setRows(rows);
    u.check(model.rowCount() == 6 && cell(0, Table::Angle) == cell(5, Table::Angle)
            && cell(0, Table::Trace) == "forward" && cell(5, Table::Trace) == "reverse"
            && cell(0, Table::Lower) == rows.first().toObject()["lower"].toString()
            && cell(5, Table::Upper) == rows.last().toObject()["upper"].toString()
            && model.index(5, Table::Trace).data(Qt::UserRole).toJsonObject() == rows.last().toObject(),
            "family table: separate trace positions, exact bounds and full evidence");
    rowAt(rows, 1, h);
    u.check(h.value("decisions").toArray().first().toObject().value("step") == "predicted" && h.value("lower").toString().toDouble() <= 0.11
                && h.value("upper").toString().toDouble() >= 0.11 && h.value("attempts").toArray().first().toString().startsWith("search-"),
            "family row: predicted window brackets the event; attempts carry the search reference");

    // A jump outside the predicted window with no widening opens a new cold branch.
    auto args = familyArgs(); args["traces"] = "forward"; args["max_widenings"] = 0;
    const auto jumpReq = parseLimitFamily(args, &why);
    auto jump = jumpReq ? driveFamily(*jumpReq, [](double a) { return a >= 20 ? 0.8 : 0.1; }) : FamilyOutcome{};
    rows = jumpReq ? limitFamilyResult(jump.run, *jumpReq).value("rows").toArray() : QJsonArray{}; rowAt(rows, 2, h);
    u.check(decision(2, 0).value("source_case") == "bubble|forward|10" && decision(2, 1).value("step") == "fallback"
            && !decision(2, 1).contains("source_case"), "family fallback preserves source only on original prediction");
    QStringList steps; for (const auto &d : h.value("decisions").toArray()) steps << d.toObject().value("step").toString();
    u.check(jump.run.state == "done" && h.value("status") == "done" && h.value("branch") == "cold-1" && steps.contains("fallback") && h.value("searches").toInt() == 2,
            "family fallback: jump forces a cold search on branch cold-1 (" + steps.join(",") + ")");

    const auto restart = Fluid::familyPlot(rows);
    u.check(restart.size() == 3 && restart[2].bounds && restart[2].previousRow == -1,
            "family plot: fallback starts a new segment");

    // B3: an explicit branch reruns a recorded gap and what follows it, and refuses anything else.
    {
        auto stopArgs = familyArgs(); stopArgs["on_failure"] = "stop"; stopArgs["traces"] = "reverse";
        const auto stopReq = parseLimitFamily(stopArgs, &why);
        const auto stopped = stopReq ? driveFamily(*stopReq, [](double) { return 0.1; }, [](double a) { return a == 0; }) : FamilyOutcome{};   // the fake maps index 0 to angle 0
        auto record = stopReq ? limitFamilyResult(stopped.run, *stopReq) : QJsonObject{}; record["family_id"] = "parent-run";
        const QJsonObject request{{"arguments", stopArgs}, {"branch", 0}, {"parent", QJsonObject{}}};
        u.check(stopped.run.state == "failed" && stopped.calls == 1 && record.value("on_failure") == "stop"
                    && record.value("rows").toArray().at(2).toObject().value("status") == "stopped", "branch: stop leaves later cases unrun");
        const auto next = branchedLimitFamily(request, record, "bubble|reverse|10", &why);
        u.check(next && next->family.angles == std::vector<double>({0, 10}) && !next->family.forward && next->firstBranch == 1
                    && next->parent.value("family_id") == "parent-run" && next->parent.value("case") == "bubble|reverse|10" && next->digest != stopReq->digest,
                "branch: the case and the rest of its trace, with parentage in the digest (" + why + ")");
        if (next) {
            const auto again = driveFamily(*next, [](double) { return 0.1; });
            auto child = limitFamilyResult(again.run, *next); child["family_id"] = "child-run";
            u.check(again.run.state == "done" && again.order.value(0) == "bubble|reverse|10@cold-1:cold" && child.value("parent").toObject() == next->parent, "branch: runs cold first and publishes its parent");
            u.check(!branchedLimitFamily({{"arguments", next->source}, {"branch", 1}, {"parent", next->parent}}, child, "bubble|reverse|10", &why) && why.contains("unresolved"), "branch: a qualified case is refused");
        }
        u.check(!branchedLimitFamily(request, record, "bubble|forward|0", &why) && why.contains("No such"), "branch: unknown case refused");
        auto altered = request; auto changed = stopArgs; changed["plane"] = 0.2; altered["arguments"] = changed;
        u.check(!branchedLimitFamily(altered, record, "bubble|reverse|10", &why) && why.contains("digest"), "branch: changed request refused");
        const auto cancelled = driveFamily(*stopReq, [](double) { return 0.1; }, {}, {}, 0);
        u.check(cancelled.run.state == "cancelled" && cancelled.calls == 1, "branch: Stop during a stop-policy family cancels the queue, not fails it");
    }

    // A case whose search cannot run stays as a gap with its reason; the trace continues cold.
    auto gap = driveFamily(*req, [](double) { return 0.1; }, [](double a) { return a == 10; });
    rows = limitFamilyResult(gap.run, *req).value("rows").toArray(); rowAt(rows, 1, h);
    model.setRows(rows);
    u.check(cell(1, Table::Status) == "unresolved" && cell(1, Table::Lower).isEmpty()
            && cell(1, Table::Upper).isEmpty() && cell(1, Table::Reason).contains("Engine launch failed")
            && cell(2, Table::Status) == "done", "family table: explicit gap without substituted bounds");
    // The failure fixture rejects both directions. Keep the smooth reverse trace.
    const auto smoothRows = limitFamilyResult(smooth.run, *req).value("rows").toArray();
    auto oneGap = rows;
    for (int i = 3; i < rows.size() && i < smoothRows.size(); ++i) oneGap[i] = smoothRows.at(i);
    const auto broken = Fluid::familyPlot(oneGap);
    u.check(broken.size() == 6 && !broken[1].bounds && broken[1].angle == 10 && broken[2].bounds
            && broken[2].previousRow == -1 && broken[5].previousRow == 4,
            "family plot: middle gap breaks only forward");
    QJsonObject after; rowAt(rows, 2, after);
    u.check(gap.run.state == "done" && h.value("status") == "unresolved" && h.value("lower").isNull() && h.value("reason").toString().contains("Engine launch failed")
                && after.value("status") == "done", "family gap: failed case keeps empty bounds and reason; later case still runs");
    const auto csv = L::familyCsv(L::familyRows(gap.run)); std::string error; const auto back = L::parseFamilyCsv(csv, error);
    u.check(error.empty() && back.size() == 6 && std::isnan(back[1].lo) && back[1].status == "unresolved", "family gap: CSV keeps the gap empty and reloads");

    // Reconstruct from CSV alone. Compare against the scheduled cases, independently of familyRows.
    if (gap.run.cases.size() == 6 && smooth.run.cases.size() == 6) {
        auto mixed = gap.run;
        for (int i = 3; i < 6; ++i) mixed.cases[i] = smooth.run.cases[i];
        const auto exported = L::familyCsv(L::familyRows(mixed));
        const auto restored = L::parseFamilyCsv(exported, error);
        bool metadata = error.empty() && restored.size() == 6;
        bool intervals = metadata, missing = metadata;
        for (int i = 0; i < 6 && restored.size() == 6; ++i) {
            const auto &r = restored[i];
            const auto &c = mixed.cases[i];
            metadata &= r.geometry == "bubble" && r.angle == c.scheduled.angle && r.angleUnit == mixed.family.angleUnit
                && r.trace == (i < 3 ? "forward" : "reverse") && r.branch == c.plan.branch
                && r.event == mixed.event && r.parameter == mixed.parameter && r.parameterUnit == mixed.parameterUnit
                && r.attempts == c.attempts;
            if (i == 1)
                missing &= r.status == "unresolved" && !r.reason.empty() && r.reason == c.endReason
                    && std::isnan(r.lo) && std::isnan(r.hi) && r.loRun.empty() && r.hiRun.empty();
            else
                intervals &= r.status == "done" && r.reason.empty() && r.lo == c.plan.lo && r.hi == c.plan.hi
                    && !r.loRun.empty() && r.loRun == c.loRun && !r.hiRun.empty() && r.hiRun == c.hiRun;
        }
        bool event = !restored.empty();
        for (const auto &r : restored) event &= r.event == "geometric_crossing: Gas max z rising through 0.1 L0 +/- " + QString::number(req->first.tolerance).toStdString();
        u.check(event && limitFamilyResult(mixed, *req).value("event_definition") == limitFamilyEvent(*req),
                "family CSV: each row names the observed extreme, sense, plane and tolerance (" + (restored.empty() ? QString() : QString::fromStdString(restored[0].event)) + ")");
        u.check(metadata, "family CSV: schedule, directions, branches, event, units and attempt references");
        u.check(intervals, "family CSV: exact intervals and both run IDs including reverse opposite the gap");
        u.check(missing, "family CSV: forward gap retains reason without endpoints or run IDs");
    } else u.check(false, "family CSV: expected two three-case traces");

    // Stop during the first search cancels the family; no further search starts.
    auto stop = driveFamily(*req, [](double) { return 0.1; }, {}, {}, 0);
    int cancelled = 0; for (const auto &c : stop.run.cases) cancelled += c.status == "cancelled";
    u.check(stop.terminal && stop.run.state == "cancelled" && stop.calls == 1 && cancelled == 5, "family stop: one search, five cases cancelled");
    auto last = driveFamily(*req, [](double) { return 0.1; }, {}, {}, 5);
    u.check(last.terminal && last.run.state == "cancelled" && last.calls == 6 && last.run.cases.back().status != "done",
            "family stop: stopping the last open case is not recorded as done");

    // Time limit: no search starts once affordable() is false.
    auto spent = driveFamily(*req, [](double) { return 0.1; }, {}, [](int calls) { return calls < 2; });
    int exhausted = 0; for (const auto &c : spent.run.cases) exhausted += c.status == "exhausted";
    u.check(spent.run.state == "exhausted" && spent.calls == 2 && exhausted == 4, "family budget: exhausted after two searches, rows kept");

    // A repeated completion callback is ignored.
    auto twice = driveFamily(*req, [](double) { return 0.1; }, {}, {}, -1, true);
    int searches = 0; for (const auto &c : twice.run.cases) searches += c.searches;
    u.check(twice.run.state == "done" && twice.calls == 6 && searches == 6, "family driver: repeated callback ignored");

    // Refusals before any engine starts.
    const auto refused = [&](std::function<void(QJsonObject &)> edit, const QString &needle) {
        auto a = familyArgs(); edit(a); QString w; const bool ok = !parseLimitFamily(a, &w) && w.contains(needle, Qt::CaseInsensitive);
        if (!ok) u.check(false, "refusal text: " + w); return ok; };
    u.check(refused([](QJsonObject &a) { a["angles"] = QJsonArray{10, 0}; }, "increasing"), "family spec: decreasing angles refused");
    u.check(refused([](QJsonObject &a) { a["angles"] = QJsonArray{}; }, "angle"), "family spec: empty angle list refused");
    u.check(refused([](QJsonObject &a) { a["max_widenings"] = 1.5; }, "max_widenings"), "family spec: fractional widenings refused");
    u.check(refused([](QJsonObject &a) { a["bogus"] = 1; }, "bogus"), "family spec: unknown argument refused");
    u.check(refused([](QJsonObject &a) { auto d = bubble(); d.gravity.direction = {"0", "0", "-g"}; a["design"] = d.toJson(); }, ""), "family spec: expression direction refused");
    // A3 span: thresholds parse and freeze; relative needs its floor; extents give rows a span and a step per trace.
    auto spanArgs = familyArgs(); spanArgs["span_absolute"] = 0.2; spanArgs["span_relative"] = 0.1; spanArgs["span_floor"] = 0.5;
    const auto spanReq = parseLimitFamily(spanArgs, &why);
    u.check(spanReq && spanReq->span && *spanReq->span->absolute == 0.2 && *spanReq->span->relative == 0.1 && spanReq->span->floor == 0.5
                && spanReq->frozen.value("span").toObject().size() == 3 && spanReq->frozen.value("span").toObject().value("absolute").toString().toDouble() == 0.2
                && spanReq->frozen.value("span").toObject().value("relative").toString().toDouble() == 0.1 && spanReq->frozen.value("span").toObject().value("floor") == "0.5" && spanReq->digest != req->digest,
            "family span: thresholds parse, freeze and change the digest (" + why + QJsonDocument(spanReq ? spanReq->frozen.value("span").toObject() : QJsonObject{}).toJson(QJsonDocument::Compact) + ")");
    u.check(!req->span && !req->frozen.contains("span"), "family span: no thresholds, no frozen span");
    u.check(refused([](QJsonObject &a) { a["span_relative"] = 0.1; }, "span_floor is required with span_relative"), "family span: relative without floor refused");
    u.check(refused([](QJsonObject &a) { a["span_absolute"] = -1; }, "absolute span threshold"), "family span: negative absolute threshold refused");
    const QJsonArray probeRows{QJsonObject{{"run_id", "r1"}, {"extent", QJsonObject{{"min", QJsonObject{{"x", "0"}, {"y", "1"}, {"z", "-0.25"}}}, {"max", QJsonObject{{"x", "0"}, {"y", "1"}, {"z", "0.5"}}}}}},
                               QJsonObject{{"run_id", "r2"}}};
    const auto ext = limitRowExtent(probeRows, "r1", 2);
    u.check(ext && ext->first == -0.25 && ext->second == 0.5 && !limitRowExtent(probeRows, "r2", 2) && !limitRowExtent(probeRows, "r3", 2) && !limitRowExtent(probeRows, "r1", 3),
            "family span: row extent read on the search axis; missing extent or run gives none");
    // Smooth family with a span jump at the forward 20 deg case: one flagged step, others quiet.
    const auto spanRun = driveFamily(*spanReq, [](double a) { return 0.1 + a / 1000; });
    auto spanRows = limitFamilyResult(spanRun.run, *spanReq).value("rows").toArray();
    bool bare = true; for (const auto &v : spanRows) bare = bare && !v.toObject().contains("span") && !v.toObject().contains("span_step");
    u.check(bare, "family span: no extents, no span fields");
    LimitSpanExtents extents; QSet<QString> loRuns;
    for (const auto &v : spanRows) {
        const auto o = v.toObject(); const auto run = o.value("lower_run").toString(); loRuns << run;
        extents[run] = {0, o.value("trace") == "forward" && o.value("angle") == "20" ? 1.5 : 1.0};
    }
    spanRows = limitFamilyResult(spanRun.run, *spanReq, extents).value("rows").toArray();
    model.setRows(spanRows);
    const auto plot = Fluid::familyPlot(spanRows);
    u.check(plot.size() == 6 && plot[2].angle == plot[3].angle && plot[2].previousRow == 1
            && plot[2].flagged && !plot[3].flagged && plot[3].previousRow == -1
            && plot[3].row == 3 && plot[3].caseKey == spanRows[3].toObject()["case"].toString()
            && plot[2].bounds && plot[2].bounds->lower == cell(2, Table::Lower).toDouble()
            && plot[2].bounds->upper == cell(2, Table::Upper).toDouble(),
            "family plot: coincident angles retain exact cases, intervals and flagged pair");
    u.check(cell(2, Table::Flags) == "absolute, relative" && cell(3, Table::Flags).isEmpty(),
            "family table: span flags stay on their own trace");
    model.setRows({});
    u.check(model.rowCount() == 0, "family table: reset clears previous results");
    int flagged = 0, quiet = 0, firsts = 0; QString jumpFlags;
    for (const auto &v : spanRows) {
        const auto o = v.toObject(); const auto step = o.value("span_step").toObject(); QStringList f;
        for (const auto &x : step.value("flags").toArray()) f << x.toString();
        if (!o.contains("span_step")) firsts += o.value("span").toObject().value("value") == "1"; else if (f.isEmpty()) quiet += step.value("change") == "0" && step.value("relative_change") == "0";
        else { ++flagged; jumpFlags = f.join(",") + " " + step.value("change").toString() + " " + step.value("relative_change").toString() + " " + o.value("angle").toString(); }
    }
    u.check(loRuns.size() == 6 && firsts == 2 && quiet == 3 && flagged == 1 && jumpFlags == "absolute,relative 0.5 0.5 20",
            QString("family span: first case per trace has no step, one jump flagged (%1 runs, %2 firsts, %3 quiet, %4 flagged: %5)").arg(loRuns.size()).arg(firsts).arg(quiet).arg(flagged).arg(jumpFlags));
    // A gap breaks continuity on its trace; a fallback opens a new branch.
    const auto spanGap = driveFamily(*spanReq, [](double) { return 0.1; }, [](double a) { return a == 10; });
    QJsonArray gapRows = limitFamilyResult(spanGap.run, *spanReq).value("rows").toArray(); LimitSpanExtents gapExtents;
    for (const auto &v : gapRows) if (v.toObject().value("status") == "done") gapExtents[v.toObject().value("lower_run").toString()] = {0, 1};
    gapRows = limitFamilyResult(spanGap.run, *spanReq, gapExtents).value("rows").toArray(); QStringList breaks;
    for (const auto &v : gapRows) { const auto b = v.toObject().value("span_step").toObject().value("break").toString(); if (!b.isEmpty()) breaks << b; }
    u.check(breaks.count("failed solve") == 4 && !gapRows[1].toObject().contains("span"), "family span: gap breaks the step into and out of it (" + breaks.join(",") + ")");
    auto spanJumpArgs = spanArgs; spanJumpArgs["traces"] = "forward"; spanJumpArgs["max_widenings"] = 0;
    const auto spanJumpReq = parseLimitFamily(spanJumpArgs, &why);
    const auto spanJump = spanJumpReq ? driveFamily(*spanJumpReq, [](double a) { return a >= 20 ? 0.8 : 0.1; }) : FamilyOutcome{};
    LimitSpanExtents jumpExtents; QJsonArray jumpRows = spanJumpReq ? limitFamilyResult(spanJump.run, *spanJumpReq).value("rows").toArray() : QJsonArray{};
    for (const auto &v : jumpRows) jumpExtents[v.toObject().value("lower_run").toString()] = {0, 3};
    jumpRows = spanJumpReq ? limitFamilyResult(spanJump.run, *spanJumpReq, jumpExtents).value("rows").toArray() : QJsonArray{};
    const auto newBranch = jumpRows.size() == 3 ? jumpRows[2].toObject().value("span_step").toObject() : QJsonObject{};
    u.check(newBranch.value("break") == "new branch" && newBranch.value("flags").toArray().isEmpty(), "family span: fallback to a new branch breaks the step without flags");

    // Screen 04 preview: 0-90 deg by 15 on both traces, refusals before any engine starts.
    {
        Budget budget; auto setup = familyArgs(); setup["angles"] = QJsonArray{0, 15, 30, 45, 60, 75, 90};
        const auto p = previewLimitFamily(setup, budget, 0);
        u.check(p.ok && p.refusal.isEmpty() && p.positions == 14 && p.forward == 7 && p.reverse == 7 && p.coldStarts == 2 && !p.digest.isEmpty(),
                "family preview: 7 angles both traces give 14 independent positions and two cold starts (" + p.refusal + ")");
        auto floorArgs = setup; floorArgs["span_relative"] = 0.1; floorArgs["span_floor"] = 0;
        const auto f = previewLimitFamily(floorArgs, budget, 0);
        u.check(!f.ok && f.refusal.contains("floor") && f.positions == 0, "family preview: invalid span floor refused with its reason");
        const auto spent = previewLimitFamily(setup, budget, budget.jobHours * 3600);
        u.check(!spent.ok && spent.refusal.contains("exhausted") && spent.positions == 0, "family preview: exhausted job-hour budget refused");
        auto longRun = setup; longRun["total_s"] = budget.jobHours * 3600 + 1;
        const auto over = previewLimitFamily(longRun, budget, 0);
        u.check(!over.ok && over.refusal.contains("Total time"), "family preview: total time above the budget refused");
        auto bad = setup; bad["angles"] = QJsonArray{5, 5};
        u.check(!previewLimitFamily(bad, budget, 0).ok, "family preview: invalid angles refused");
    }

    // Registration, schema and budget refusal before engines start.
    QTemporaryDir tmp; Policy policy; policy.addRoot(tmp.path(), true); EnginePool pool(policy, []() -> HeadlessWorkspace * { return nullptr; });
    SessionManager sessions(pool, policy, tmp.path()); JobManager jobs; ToolRegistry tools; registerLimitSearchTools(tools, sessions, pool, jobs);
    const auto *tool = tools.find("limit_family_find");
    u.check(tool && tool->toolset == "jobs" && tool->destructive, "family tool: registered in jobs toolset as destructive");
    if (!tool) return;
    auto registered = tool->inputSchema; auto properties = registered.value("properties").toObject(); properties.remove("plan_id"); registered["properties"] = properties;
    u.check(registered == limitFamilySchema(), "family tool: registered schema is the parser's schema");
    ToolResult r; policy.budget.engines = 0; tool->handler(familyArgs(), {}, [&](ToolResult v) { r = v; });
    u.check(r.isError && r.structured.value("needs_confirmation").toBool() && !r.structured.contains("id"), "family tool: engine budget asks before launching");
    policy.budget.engines = 4; auto longRun = familyArgs(); longRun["total_s"] = policy.budget.jobHours * 3600 + 1; tool->handler(longRun, {}, [&](ToolResult v) { r = v; });
    u.check(r.isError && r.structured.value("needs_confirmation").toBool(), "family tool: total_s above the job budget asks before launching");
    auto bad = familyArgs(); bad["angles"] = QJsonArray{5, 5}; tool->handler(bad, {}, [&](ToolResult v) { r = v; });
    u.check(r.isError && !r.structured.contains("id"), "family tool: invalid angles fail before scheduling engines");

    // Null launcher: every window fails to start, rows stay gaps and the family still settles with its files.
    auto nullArgs = familyArgs(); nullArgs["traces"] = "forward"; nullArgs["angles"] = QJsonArray{0, 10};
    tool->handler(nullArgs, {}, [&](ToolResult v) { r = v; });
    const auto id = r.structured["id"].toString(); QEventLoop loop; JobRecord settled;
    jobs.wait(id, 60000, [&](JobRecord record) { settled = record; loop.quit(); });
    if (settled.id.isEmpty() && !id.isEmpty()) loop.exec();
    const auto nullRows = settled.result.value("rows").toArray(); int gaps = 0;
    for (const auto &v : nullRows) gaps += v.toObject().value("status") == "unresolved" && v.toObject().value("lower").isNull() && !v.toObject().value("reason").toString().isEmpty();
    u.check(!id.isEmpty() && jobTerminal(settled.state) && nullRows.size() == 2 && gaps == 2,
            QString("family null launcher: two gap rows with reasons, job settles (%1, %2 rows, %3 gaps)").arg(settled.state).arg(nullRows.size()).arg(gaps));
    const auto csvUrl = settled.result.value("csv").toString();
    u.check(!csvUrl.isEmpty() && QFileInfo::exists(QUrl(csvUrl).toLocalFile()) && QFileInfo::exists(QFileInfo(QUrl(csvUrl).toLocalFile()).dir().filePath("family-spec.json")),
            "family null launcher: family.csv and family-spec.json written");
}
