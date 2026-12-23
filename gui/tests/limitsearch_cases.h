#pragma once
// SE-FIT 1a/1b pure checks shared by evolver-gui-unit (test_limitsearch.cpp)
// and the Qt-free harness (portable/limitsearch_check.cpp). Fixtures T and R
// are defined in planning/gui/SE-FIT-PLAN.md "Fixtures for the first milestone".
#include "fluid/limitsearch.h"
#include <cmath>
#include <functional>
#include <string>

namespace LimitCases {
using namespace Fluid::Limit;
using Oracle = std::function<Side(double)>;

inline Spec unitSpec()
{
    Spec s; s.domain = {"unit", 0, 1}; s.lo = 0; s.hi = 1; s.width = 0.001; s.specDigest = "spec-T"; return s;
}
inline Sample sampleFor(const Search &s, const Request &r, Side side, bool converged = true)
{
    Sample x; x.attemptId = r.attemptId; x.runId = "run-" + r.attemptId; x.branch = s.spec.branch; x.specDigest = s.spec.specDigest;
    x.parameter = r.parameter; x.side = side; x.convergenceKnown = true; x.converged = converged; return x;
}
// Deliver each round in reverse order to exercise out-of-order completion.
inline int drive(Search &s, const Oracle &oracle, int limit = 200)
{
    int requests = 0;
    while (!s.terminal() && limit-- > 0) {
        const auto batch = reserve(s);
        if (batch.empty()) break;
        requests += int(batch.size());
        for (auto it = batch.rbegin(); it != batch.rend(); ++it) record(s, sampleFor(s, *it, oracle(it->parameter)));
    }
    return requests;
}
inline Side booleanAbove(double x, double threshold) { return x >= threshold ? Side::Above : Side::Below; }

template <class Check>
void run(Check check)
{
    // ---- Fixture T: Boolean oracle x >= 0.375 on [0,1], width 0.001.
    {
        auto s = start(unitSpec());
        const int n = drive(s, [](double x) { return booleanAbove(x, 0.375); });
        check(s.state == "done" && n == 12 && s.probes.size() == 12, "T: 2 endpoints plus 10 interior probes");
        check(s.lo == 0.3740234375 && s.hi == 0.375, "T: exact bracket [0.3740234375, 0.375]");
        check(s.hi - s.lo == 0.0009765625 && s.hi - s.lo <= s.spec.width, "T: width 0.0009765625 within target");
        check(s.lo < 0.375 && 0.375 <= s.hi, "T: bracket contains the threshold");
        check(!s.loRun.empty() && !s.hiRun.empty() && s.loRun != s.hiRun, "T: two distinct run IDs");
        const Probe *low = nullptr, *high = nullptr;
        for (const auto &p : s.probes) { if (p.parameter == s.lo) low = &p; if (p.parameter == s.hi) high = &p; }
        check(low && high && low->sample->side == Side::Below && high->sample->side == Side::Above, "T: opposite truth values at the bounds");
        check(s.ledger.attempts().size() == 12 && s.ledger.chargedSeconds() == 0, "T: every attempt retained");
        bool ordered = true;
        for (std::size_t i = 2; i < s.probes.size(); ++i) ordered = ordered && s.probes[i].round == int(i) - 1;
        check(ordered, "T: deterministic one-midpoint schedule");
        auto again = start(unitSpec()); drive(again, [](double x) { return booleanAbove(x, 0.375); });
        bool same = again.probes.size() == s.probes.size();
        for (std::size_t i = 0; same && i < s.probes.size(); ++i) same = again.probes[i].parameter == s.probes[i].parameter && again.probes[i].id == s.probes[i].id;
        check(same, "T: probe order reproducible");
    }
    // ---- Signed domain across zero; the fill domain must reject it.
    {
        Spec spec; spec.domain = Domain::signedBond(); spec.lo = -2; spec.hi = 1; spec.width = 1e-3; spec.specDigest = "spec-neg";
        auto s = start(spec);
        drive(s, [](double x) { return booleanAbove(x, -0.7); });
        check(s.state == "done" && s.lo < -0.7 && -0.7 <= s.hi && s.hi < 0 && s.width() <= 1e-3, "signed: negative threshold bracketed across zero");
        Spec fill = spec; fill.domain = Domain::fraction();
        auto bad = start(fill);
        check(bad.state == "invalid_spec" && bad.reason.find("fraction") != std::string::npos && reserve(bad).empty(), "signed: fraction domain rejects negative bound before launch");
        Spec zero = spec; zero.lo = -1; zero.hi = 1;
        auto z = start(zero); drive(z, [](double x) { return booleanAbove(x, 0); });
        check(z.state == "done" && z.lo < 0 && z.hi == 0, "signed: threshold exactly at zero reaches the upper probe");
    }
    // ---- Polarity.
    {
        auto spec = unitSpec(); spec.sense = Sense::Falling;
        auto s = start(spec); drive(s, [](double x) { return x >= 0.375 ? Side::Below : Side::Above; });
        check(s.state == "done" && s.lo == 0.3740234375 && s.hi == 0.375, "falling: reversed sense yields the same bracket");
        auto w = start(unitSpec()); drive(w, [](double x) { return x >= 0.375 ? Side::Below : Side::Above; });
        check(w.state == "wrong_sense" && !w.bracketed && w.probes.size() == 2, "rising spec with falling event reports wrong_sense");
        auto e = start(unitSpec()); drive(e, [](double) { return Side::Below; });
        check(e.state == "not_bracketed" && !e.bracketed && e.lo == 0 && e.hi == 1, "equal endpoints report not_bracketed");
    }
    // ---- Contradictory out-of-order batch (perRound 3).
    {
        auto spec = unitSpec(); spec.perRound = 3;
        auto s = start(spec);
        auto ends = reserve(s);
        record(s, sampleFor(s, ends[1], Side::Above)); record(s, sampleFor(s, ends[0], Side::Below));
        auto round = reserve(s);
        check(round.size() == 3 && round[0].parameter == 0.25 && round[1].parameter == 0.5 && round[2].parameter == 0.75, "batch: three ordered interior probes");
        record(s, sampleFor(s, round[2], Side::Above));
        record(s, sampleFor(s, round[0], Side::Above));
        check(s.state == "running", "batch: consistent partial round waits");
        record(s, sampleFor(s, round[1], Side::Below));
        check(s.state == "non_monotone" && s.lo == 0 && s.hi == 1, "batch: late contradictory sample stops without narrowing");
        int completed = 0; for (const auto &a : s.ledger.attempts()) completed += a.status == AttemptStatus::Completed;
        check(completed == 5 && reserve(s).empty(), "batch: all evidence retained and no further probes");
    }
    // ---- Event classification band.
    {
        check(classify(0.5, 1, 0.25).side == Side::Below && classify(1.5, 1, 0.25).side == Side::Above, "classify: strictly outside the band");
        check(classify(0.75, 1, 0.25).side == Side::Indeterminate && classify(1.25, 1, 0.25).side == Side::Indeterminate, "classify: band edges are indeterminate");
        check(classify(1, 1, 0).side == Side::Indeterminate, "classify: equality at zero tolerance is indeterminate");
        check(classify(NAN, 1, 0).side == Side::Unknown && classify(1, 1, -1).side == Side::Unknown && !classify(1, INFINITY, 0).reason.empty(), "classify: non-finite or negative tolerance unknown with reason");
        check(classify(-3, -2, 0.5).signedDistance == -1, "classify: signed distance retained");
        check(occurred(Side::Above, Sense::Rising) == true && occurred(Side::Below, Sense::Falling) == true && !occurred(Side::Indeterminate, Sense::Rising), "classify: normalized polarity");
    }
    // ---- Indeterminate, unknown and convergence stops keep the last support.
    {
        auto s = start(unitSpec()); auto ends = reserve(s);
        record(s, sampleFor(s, ends[0], Side::Below)); record(s, sampleFor(s, ends[1], Side::Above));
        auto mid = reserve(s); record(s, sampleFor(s, mid[0], Side::Indeterminate));
        check(s.state == "indeterminate" && s.bracketed && s.lo == 0 && s.hi == 1 && !s.loRun.empty(), "indeterminate: stop with last supported interval");
        auto c = start(unitSpec()); ends = reserve(c);
        auto unconverged = sampleFor(c, ends[0], Side::Below); unconverged.convergenceKnown = false;
        record(c, unconverged);
        check(c.state == "convergence_missing" && c.reason.find("no convergence evidence") != std::string::npos, "convergence: missing evidence stops");
        auto spec = unitSpec(); spec.requireConvergence = false;
        auto r = start(spec); drive(r, [](double x) { return booleanAbove(x, 0.375); });
        check(r.state == "done", "convergence: optional when the spec does not require it");
        auto k = start(unitSpec()); ends = reserve(k);
        auto unknown = sampleFor(k, ends[0], Side::Unknown); unknown.sideReason = "Body missing";
        record(k, unknown);
        check(k.state == "unknown_observation" && k.reason.find("Body missing") != std::string::npos, "unknown: reason preserved");
    }
    // ---- Duplicate, late, stale and mismatched callbacks.
    {
        auto s = start(unitSpec()); auto ends = reserve(s);
        const auto x = sampleFor(s, ends[0], Side::Below);
        check(record(s, x) == Delivery::Accepted && record(s, x) == Delivery::Duplicate && s.state == "running", "callbacks: exact duplicate ignored");
        Sample ghost = x; ghost.attemptId = "p09.a1";
        check(record(s, ghost) == Delivery::Stale && s.state == "running", "callbacks: unknown attempt ignored");
        auto changed = x; changed.side = Side::Above;
        check(record(s, changed) == Delivery::Conflict && s.state == "conflicting_duplicate", "callbacks: conflicting duplicate stops");
        auto m = start(unitSpec()); ends = reserve(m);
        auto wrong = sampleFor(m, ends[0], Side::Below); wrong.branch = "warm-1";
        check(record(m, wrong) == Delivery::Conflict && m.state == "invalid_sample", "callbacks: mismatched branch rejected");
        auto p = start(unitSpec()); ends = reserve(p);
        auto shifted = sampleFor(p, ends[0], Side::Below); shifted.parameter = 1e-9;
        check(record(p, shifted) == Delivery::Conflict && p.state == "invalid_sample", "callbacks: applied parameter must equal requested");
    }
    // ---- Precision and budgets.
    {
        Spec spec = unitSpec(); spec.domain = Domain::signedBond(); spec.lo = 1; spec.hi = std::nextafter(1.0, 2.0); spec.width = 1e-300;
        auto s = start(spec); drive(s, [](double x) { return booleanAbove(x, 1.0000000000000002); });
        check(s.state == "precision_exhausted" && s.bracketed && s.probes.size() == 2, "precision: unrepresentable midpoint stops explicitly");
        auto b = unitSpec(); b.maxAttempts = 5;
        auto t = start(b); drive(t, [](double x) { return booleanAbove(x, 0.375); });
        check(t.state == "budget_exhausted" && t.ledger.attempts().size() == 5 && t.lo == 0.25 && t.hi == 0.375, "budget: exhausted attempts keep last supported bracket");
        auto e = start(unitSpec()); reserve(e); exhaust(e, "Total time budget spent");
        check(e.state == "budget_exhausted" && e.reason == "Total time budget spent" && reserve(e).empty(), "budget: time exhaustion stops launches");
    }
    // ---- Failed attempts: 1a never updates a bound, 1b allows one retry.
    {
        auto s = start(unitSpec()); auto ends = reserve(s);
        record(s, sampleFor(s, ends[0], Side::Below)); record(s, sampleFor(s, ends[1], Side::Above));
        auto mid = reserve(s);
        recordFailure(s, mid[0].attemptId, "worker_exit", true);
        check(s.state == "attempt_failed" && s.lo == 0 && s.hi == 1 && reserve(s).empty(), "1a: failed attempt ends search, bounds unchanged");
        check(record(s, sampleFor(s, mid[0], Side::Above)) == Delivery::Stale && s.hi == 1, "1a: late completion of failed attempt cannot update");

        auto spec = unitSpec(); spec.retriesPerProbe = 1;
        auto r = start(spec); ends = reserve(r);
        record(r, sampleFor(r, ends[0], Side::Below)); record(r, sampleFor(r, ends[1], Side::Above));
        mid = reserve(r); recordFailure(r, mid[0].attemptId, "worker_exit", true);
        const auto retry = reserve(r);
        check(r.state == "running" && retry.size() == 1 && retry[0].probeId == mid[0].probeId && retry[0].attemptId == mid[0].probeId + ".a2" && retry[0].attempt == 2 && retry[0].parameter == 0.5, "1b: one replacement attempt under the same probe");
        record(r, sampleFor(r, retry[0], Side::Above));
        drive(r, [](double x) { return booleanAbove(x, 0.375); });
        check(r.state == "done" && r.ledger.attempts().size() == 13 && r.ledger.attemptsFor(mid[0].probeId) == 2, "1b: retry completes the search with 13 attempts");

        auto twice = start(spec); ends = reserve(twice);
        recordFailure(twice, ends[0].attemptId, "silent_timeout", true);
        const auto second = reserve(twice);
        check(second.size() == 1 && second[0].attempt == 2, "1b: endpoint retry issued alone");
        recordFailure(twice, second[0].attemptId, "silent_timeout", true);
        check(twice.state == "attempt_failed" && reserve(twice).empty(), "1b: second failure is final");

        auto fatal = start(spec); ends = reserve(fatal);
        recordFailure(fatal, ends[0].attemptId, "invalid input", false);
        check(fatal.state == "attempt_failed" && fatal.ledger.attempts().size() == 2, "1b: non-retryable failure never retried");

        auto stop = start(spec); ends = reserve(stop);
        recordFailure(stop, ends[0].attemptId, "worker_exit", true);
        cancel(stop);
        check(stop.state == "cancelled" && reserve(stop).empty() && stop.ledger.attempts().size() == 2, "1b: Stop wins over a pending retry");
        check(stop.ledger.attempts()[1].status == AttemptStatus::Cancelled && record(stop, sampleFor(stop, ends[1], Side::Above)) == Delivery::Stale, "1b: in-flight attempt cancelled, late result ignored");
    }
    // ---- Invalid specifications.
    {
        auto bad = [](std::function<void(Spec &)> f) { auto s = unitSpec(); f(s); return start(s).state == "invalid_spec"; };
        check(bad([](Spec &s) { s.hi = NAN; }) && bad([](Spec &s) { s.lo = s.hi; }) && bad([](Spec &s) { s.lo = 0.9; s.hi = 0.1; }), "spec: nonfinite or unordered bounds");
        check(bad([](Spec &s) { s.width = 0; }) && bad([](Spec &s) { s.width = -1; }) && bad([](Spec &s) { s.perRound = 0; }), "spec: width and round size");
        check(bad([](Spec &s) { s.specDigest.clear(); }) && bad([](Spec &s) { s.branch.clear(); }) && bad([](Spec &s) { s.retriesPerProbe = 2; }) && bad([](Spec &s) { s.maxAttempts = 1; }), "spec: identity, retry and budget");
        check(bad([](Spec &s) { s.domain = Domain::signedBond(); s.lo = -1e308; s.hi = 1e308; }), "spec: unrepresentable span rejected");
    }
    // ---- B1 worker watch with a fake clock.
    {
        WorkerWatch w(0, 100, {{"prepare", 30}, {"solve", 10}, {"cleanup", 5}});
        w.enter("solve", 0);
        check(w.poll(9.5) == Verdict::Live && w.poll(10) == Verdict::SilentTimeout && w.terminalAt() == 10, "B1: silence times out at the stage limit");
        w.activity(11); w.exited(12, 1);
        check(w.poll(50) == Verdict::SilentTimeout && w.lastActivity() == 0, "B1: times out once; later events ignored");
        WorkerWatch slow(0, 100, {{"solve", 10}});
        slow.enter("solve", 0);
        for (double t = 5; t <= 95; t += 5) slow.activity(t);
        check(slow.poll(99) == Verdict::Live, "B1: slow active work remains live within budget");
        WorkerWatch chatty(0, 100, {{"solve", 10}});
        chatty.enter("solve", 0);
        for (double t = 1; t < 100; t += 1) chatty.activity(t);
        check(chatty.poll(100) == Verdict::HardDeadline && chatty.terminalAt() == 100, "B1: frequent output cannot extend hard deadline");
        for (const char *stage : {"prepare", "solve", "cleanup"}) {
            WorkerWatch s(0, 100, {{"prepare", 30}, {"solve", 10}, {"cleanup", 5}});
            s.enter(stage, 1); s.stop(2);
            RetryEvidence e; e.verdict = s.verdict();
            check(s.verdict() == Verdict::Stopped && !retryRefusal(e).empty() && !retryableVerdict(s.verdict()), std::string("B1: Stop during ") + stage + " never retries");
        }
        WorkerWatch crash(0, 100, {{"solve", 10}});
        crash.exited(3, -1073741819);
        check(crash.verdict() == Verdict::Exited && crash.exitCode() == -1073741819 && retryableVerdict(crash.verdict()), "B1: worker exit recorded and retryable");
        WorkerWatch late(0, 100, {{"prepare", 30}});
        late.exited(31, 0);
        check(late.verdict() == Verdict::SilentTimeout, "B1: exit after silent deadline keeps the first verdict");
    }
    // ---- B2 retry verification.
    {
        RetryEvidence e; e.verdict = Verdict::Exited; e.retriesAllowed = 1;
        e.sourceClosure = e.retrySourceClosure = "src"; e.engineBuild = e.retryEngineBuild = "eng"; e.commandsHash = e.retryCommandsHash = "cmd";
        e.remainingSeconds = 100; e.requiredSeconds = 20;
        check(retryRefusal(e).empty(), "B2: verified retry allowed");
        auto with = [&](std::function<void(RetryEvidence &)> f) { auto c = e; f(c); return retryRefusal(c); };
        check(!with([](RetryEvidence &c) { c.cancelled = true; }).empty() && !with([](RetryEvidence &c) { c.storageLost = true; }).empty() && !with([](RetryEvidence &c) { c.invalidInput = true; }).empty(), "B2: Stop, storage loss and invalid input refuse");
        check(!with([](RetryEvidence &c) { c.verdict = Verdict::HardDeadline; }).empty() && !with([](RetryEvidence &c) { c.retriesUsed = 1; }).empty(), "B2: expired budget and spent allowance refuse");
        check(!with([](RetryEvidence &c) { c.retrySourceClosure = "src2"; }).empty() && !with([](RetryEvidence &c) { c.retryEngineBuild = "eng2"; }).empty() && !with([](RetryEvidence &c) { c.retryCommandsHash = ""; }).empty() && !with([](RetryEvidence &c) { c.retryPredecessor = "p"; }).empty(), "B2: changed input blocks reuse");
        check(!with([](RetryEvidence &c) { c.requiredSeconds = 101; }).empty() && !with([](RetryEvidence &c) { c.remainingSeconds = 0; }).empty(), "B2: insufficient remaining time refuses");
    }
    // ---- Fixture R on the attempt owner: five cases, exit at case 3 attempt 1.
    {
        AttemptLedger l; l.retriesPerCase = 1;
        for (int c = 1; c <= 5; ++c) {
            const std::string key = "case" + std::to_string(c);
            auto id = l.reserve(key);
            if (c == 3) { l.fail(*id, verdictName(Verdict::Exited), true, 4); id = l.reserve(key); }
            l.complete(*id, "digest-" + key, 10);
        }
        int accepted = 0; for (int c = 1; c <= 5; ++c) accepted += l.accepted("case" + std::to_string(c)) != nullptr;
        check(accepted == 5 && l.attempts().size() == 6 && l.attemptsFor("case3") == 2, "R: five rows, six attempts, two for case 3");
        check(l.chargedSeconds() == 54, "R: failed attempt time charged");
        check(l.complete("case3.a2", "digest-case3", 10) == Delivery::Duplicate && l.complete("case3.a1", "x", 1) == Delivery::Stale, "R: repeated completion and late failed-attempt output ignored");
        check(!l.reserve("case3") && !l.reserve("case1"), "R: at most one accepted result per case");
        AttemptLedger denied; denied.retriesPerCase = 1;
        auto id = denied.reserve("case3"); denied.fail(*id, "storage: write denied", false, 1);
        std::string why;
        check(!denied.reserve("case3", &why) && why.find("write denied") != std::string::npos, "R: storage failure is not retried");
        AttemptLedger stopped; stopped.retriesPerCase = 1;
        id = stopped.reserve("case3"); stopped.fail(*id, "worker_exit", true, 1);
        stopped.cancel();
        check(!stopped.canRetry("case3") && !stopped.reserve("case3") && stopped.attempts().size() == 1, "R: Stop at the restart boundary prevents the retry");
        AttemptLedger silence; silence.retriesPerCase = 1;
        WorkerWatch quiet(0, 100, {{"solve", 10}}); quiet.enter("solve", 0);
        const auto verdict = quiet.poll(10);
        id = silence.reserve("case3"); silence.fail(*id, verdictName(verdict), retryableVerdict(verdict), 10);
        check(silence.canRetry("case3") && silence.reserve("case3").value_or("") == "case3.a2", "R: silent worker earns one replacement");
    }
    // ---- A3: span = max - min across consecutive accepted states.
    {
        auto st = [](const char *id, double lo, double hi, const char *branch = "fwd", const char *geometry = "tank") {
            SpanState s; s.id = id; s.min = lo; s.max = hi; s.branch = branch; s.geometry = geometry; return s;
        };
        SpanThresholds ten; ten.relative = 0.1; ten.absolute = 2; ten.floor = 1e-3;
        check(validate(ten).empty(), "A3: thresholds with a positive floor are valid");
        auto steps = spanSteps({st("a", 2, 10), st("b", 5, 13)}, ten);
        auto at = [&steps](std::size_t i) { return i < steps.size() ? steps[i] : SpanStep{}; };
        check(steps.size() == 1 && at(0).change == 0 && at(0).relativeChange == 0 && !at(0).flagged() && at(0).breakReason.empty(),
              "A3: rigid translation leaves the span unchanged and unflagged");
        steps = spanSteps({st("a", 0, 8), st("b", 0, 9.2)}, ten);
        check(steps.size() == 1 && at(0).relativeFlag && !at(0).absoluteFlag && std::fabs(at(0).relativeChange - 0.15) < 1e-12,
              "A3: expansion 8 to 9.2 triggers the 10% threshold only");
        check(at(0).fromId == "a" && at(0).toId == "b" && at(0).previousSpan == 8 && at(0).span == 9.2,
              "A3: step keeps both raw spans and both state IDs");
        SpanThresholds edge; edge.relative = 0.25; edge.absolute = 2; edge.floor = 1;
        steps = spanSteps({st("a", 0, 8), st("b", 0, 10), st("c", 0, 8), st("d", 0, 9.9375)}, edge);
        check(steps.size() == 3 && at(0).relativeChange == 0.25 && at(0).relativeFlag && at(0).absoluteFlag,
              "A3: equality at both exact boundaries is triggered");
        check(at(1).change == -2 && at(1).absoluteFlag && !at(1).relativeFlag,
              "A3: contraction uses |change| and the previous span as denominator");
        check(!at(2).flagged() && at(2).relativeChange == 0.2421875, "A3: just below both boundaries stays unflagged");
        SpanThresholds zero; zero.relative = 0.25; zero.floor = 1;
        steps = spanSteps({st("a", 3, 3), st("b", 4, 4), st("c", 4, 4.5)}, zero);
        check(steps.size() == 2 && at(0).change == 0 && !at(0).flagged() && at(1).relativeChange == 0.5 && at(1).relativeFlag,
              "A3: zero span is unflagged; the floor replaces a zero previous span");
        auto failed = st("b", 0, 9); failed.solved = false;
        steps = spanSteps({st("a", 0, 8), failed, st("c", 0, 9.2)}, ten);
        check(steps.size() == 2 && at(0).breakReason == "failed solve" && at(1).breakReason == "failed solve" && !at(0).flagged() && !at(1).flagged(),
              "A3: a failed solve breaks continuity on both sides");
        steps = spanSteps({st("a", 0, 8), st("b", 0, 9.2, "rev"), st("c", 0, 12, "rev", "box")}, ten);
        check(steps.size() == 2 && at(0).breakReason == "new branch" && at(1).breakReason == "geometry changed" && !at(0).flagged()
              && at(0).previousSpan == 8 && at(0).span == 9.2,
              "A3: new branch or geometry breaks continuity and keeps raw spans");
        steps = spanSteps({st("a", 0, 8), st("b", std::nan(""), 9)}, ten);
        check(steps.size() == 1 && at(0).breakReason == "missing extreme", "A3: missing extreme breaks continuity");
        SpanThresholds bad = ten; bad.floor = 0;
        check(!validate(bad).empty() && spanSteps({st("a", 0, 8), st("b", 0, 9.2)}, bad).empty(), "A3: zero floor rejected");
        bad = ten; bad.relative = -0.1;
        check(!validate(bad).empty(), "A3: negative threshold rejected");
        bad = ten; bad.absolute = std::nan("");
        check(!validate(bad).empty(), "A3: non-finite threshold rejected");
        SpanThresholds none; none.floor = 1;
        steps = spanSteps({st("a", 0, 8), st("b", 0, 100)}, none);
        check(validate(none).empty() && steps.size() == 1 && !at(0).flagged() && at(0).change == 92, "A3: disabled thresholds never flag");
    }
    // ---- A4: predicted windows against identical cold inputs.
    {
        WindowPolicy policy; policy.domain = {"unit", 0, 1}; policy.lo = 0; policy.hi = 1; policy.margin = 1; policy.minPad = 0.01;
        check(validate(policy).empty(), "A4: window policy valid");
        // Solve one case: plan, then search windows until done or unresolved.
        auto solve = [&](const std::string &key, const std::optional<QualifiedInterval> &prev, double threshold, int &probes, bool affordable = true) {
            auto w = planWindow(policy, key, "fwd", "cold-0", prev);
            for (int guard = 0; w.state == "search" && guard < 8; ++guard) {
                Spec spec = unitSpec(); spec.lo = w.lo; spec.hi = w.hi;
                auto s = start(spec);
                probes += drive(s, [threshold](double x) { return booleanAbove(x, threshold); });
                afterSearch(w, s, affordable);
                if (w.state == "done") { w.lo = s.lo; w.hi = s.hi; }
            }
            return w;
        };
        auto interval = [](const WindowPlan &w) {
            QualifiedInterval q; q.caseKey = w.caseKey; q.trace = w.trace; q.branch = w.branch; q.lo = w.lo; q.hi = w.hi;
            q.loRun = "run-lo-" + w.caseKey; q.hiRun = "run-hi-" + w.caseKey; return q;
        };
        int coldProbes = 0, warmProbes = 0; bool overlap = true, allDone = true, firstCold = false;
        std::optional<QualifiedInterval> prev;
        for (int k = 0; k <= 6; ++k) {
            const double t = 0.3 + 0.004 * k; const auto key = std::to_string(15 * k);
            const auto cold = solve(key, std::nullopt, t, coldProbes);
            const auto warm = solve(key, prev, t, warmProbes);
            if (k == 0) firstCold = warm.cold && warm.decisions.size() == 2 && warm.decisions[0].step == WindowStep::Cold;
            allDone = allDone && cold.state == "done" && warm.state == "done" && (k == 0 || !warm.cold);
            overlap = overlap && std::max(cold.lo, warm.lo) <= std::min(cold.hi, warm.hi);
            prev = interval(warm);
        }
        check(firstCold, "A4: first case without a qualified interval starts cold with a recorded reason");
        check(allDone && overlap, "A4: smooth family qualifies every case and warm intervals overlap the cold ones");
        check(warmProbes < coldProbes, "A4: smooth family uses fewer total probes including endpoint verification (" + std::to_string(warmProbes) + " < " + std::to_string(coldProbes) + ")");
        // Discontinuity: the event jumps from 0.32 to 0.7.
        QualifiedInterval q; q.caseKey = "60"; q.trace = "fwd"; q.branch = "cold-0"; q.lo = 0.3193359375; q.hi = 0.3203125; q.loRun = "a"; q.hiRun = "b";
        int jumpProbes = 0;
        auto jump = solve("75", q, 0.7, jumpProbes);
        bool widenedThenFallback = jump.decisions.size() == 5 && jump.decisions[0].step == WindowStep::Predicted
            && jump.decisions[1].step == WindowStep::Widened && jump.decisions[2].step == WindowStep::Widened
            && jump.decisions[3].step == WindowStep::Fallback && jump.decisions[4].step == WindowStep::Accepted;
        check(widenedThenFallback && jump.cold && jump.state == "done" && jump.lo < 0.7 && jump.hi >= 0.7,
              "A4: discontinuity widens twice upward, then falls back visibly to a cold search");
        check(jump.decisions.size() > 3 && jump.decisions[1].hi > jump.decisions[0].hi && jump.decisions[2].hi > jump.decisions[1].hi
              && jump.decisions[3].lo == 0 && jump.decisions[3].hi == 1, "A4: every window decision is recorded with its bounds");
        int poorProbes = 0;
        auto poor = solve("75", q, 0.7, poorProbes, false);
        check(poor.state == "unresolved" && !poor.cold && poor.decisions.back().step == WindowStep::Unresolved,
              "A4: no cold fallback without remaining budget; the case stays unresolved");
        int downProbes = 0;
        auto down = solve("75", q, 0.305, downProbes);
        check(down.state == "done" && !down.cold && down.decisions.size() == 3 && down.decisions[1].step == WindowStep::Widened
              && down.decisions[1].lo < down.decisions[0].lo, "A4: event below the window widens downward without a cold restart");
        auto other = q; other.trace = "rev";
        auto w = planWindow(policy, "75", "fwd", "cold-0", other);
        check(w.cold && w.decisions.size() == 1 && w.decisions[0].step == WindowStep::Cold, "A4: an interval from the reverse trace is never inherited");
        other = q; other.branch = "cold-1";
        check(planWindow(policy, "75", "fwd", "cold-0", other).cold, "A4: a branch change forces a cold window");
        other = q; other.hiRun.clear();
        check(planWindow(policy, "75", "fwd", "cold-0", other).cold, "A4: an interval without both runs (failed evidence) is never inherited");
        w = planWindow(policy, "75", "fwd", "cold-0", q);
        check(!w.cold && w.lo == q.lo - 0.01 && w.hi == q.hi + 0.01 && w.pad == 0.01, "A4: predicted window pads the previous interval by the minimum pad");
        QualifiedInterval edge = q; edge.lo = 0.001; edge.hi = 0.002;
        w = planWindow(policy, "75", "fwd", "cold-0", edge);
        check(w.lo == 0 && w.hi == 0.012, "A4: predicted window is clamped to the family limits");
        WindowPolicy bad = policy; bad.minPad = 0;
        check(!validate(bad).empty() && planWindow(bad, "75", "fwd", "cold-0", q).state == "unresolved", "A4: zero minimum pad rejected");
        bad = policy; bad.hi = 2;
        check(!validate(bad).empty(), "A4: family limits outside the legal domain rejected");
        bad = policy; bad.widenFactor = 1;
        check(!validate(bad).empty(), "A4: widening factor must exceed 1");
    }
    // ---- A5: family schedule, CSV records and gap-broken segments.
    {
        FamilySpec f; f.geometry = "tank"; f.forward = f.reverse = true;
        for (int a = 0; a <= 90; a += 15) f.angles.push_back(a);
        const auto cases = schedule(f);
        int cold = 0; bool keysUnique = true, order = cases.size() == 14;
        for (std::size_t i = 0; i < cases.size(); ++i) {
            cold += cases[i].coldStart;
            for (std::size_t j = 0; j < i; ++j) keysUnique = keysUnique && cases[i].key != cases[j].key;
        }
        if (order) order = cases[0].angle == 0 && cases[6].angle == 90 && cases[7].angle == 90 && cases[13].angle == 0
                           && cases[7].trace == Trace::Reverse && cases[7].coldStart && cases[0].coldStart && cases[7].key == "tank|reverse|90";
        check(validate(f).empty() && order && keysUnique && cold == 2, "A5: 0-90 deg in 15 deg steps, both directions: 14 trace positions, two cold starts");
        FamilySpec bad = f; bad.angles = {0, 30, 30};
        check(!validate(bad).empty() && schedule(bad).empty(), "A5: repeated angle rejected");
        bad = f; bad.forward = bad.reverse = false;
        check(!validate(bad).empty(), "A5: no direction rejected");
        bad = f; bad.angles = {0, std::nan("")};
        check(!validate(bad).empty(), "A5: non-finite angle rejected");
        auto row = [](const char *trace, double angle, double lo, double hi, const char *status, const char *branch = "cold-0") {
            FamilyRow r; r.geometry = "tank"; r.angle = angle; r.trace = trace; r.branch = branch; r.event = "max Z rising through 12 mm";
            r.parameter = "signed_bond"; r.parameterUnit = "1"; r.lo = lo; r.hi = hi; r.status = status;
            if (std::isfinite(lo)) { r.loRun = std::string("lo-") + trace + std::to_string(int(angle)); r.hiRun = std::string("hi-") + trace + std::to_string(int(angle)); }
            r.attempts = {std::string(trace) + "-" + std::to_string(int(angle)) + ".a1"}; return r;
        };
        const double nan = std::nan("");
        std::vector<FamilyRow> rows = {row("forward", 0, 0.1 + 0.2, 0.30048828125, "done"), row("forward", 15, 0.31, 0.3109765625, "done"),
                                       row("forward", 30, nan, nan, "unresolved"), row("forward", 45, 0.33, 0.331, "done"),
                                       row("forward", 60, 0.34, 0.341, "done", "cold-1"), row("reverse", 90, 0.36, 0.361, "done"),
                                       row("reverse", 60, 0.34, 0.341, "done"), row("reverse", 45, 0.33, 0.331, "done")};
        rows[2].reason = "Upper probe failed twice, \"worker exit\"\ncode 1"; rows[2].attempts = {"forward-30.a1", "forward-30.a2"};
        std::string error;
        const auto back = parseFamilyCsv(familyCsv(rows), error);
        bool same = error.empty() && back.size() == rows.size();
        for (std::size_t i = 0; same && i < rows.size(); ++i) {
            const auto &a = rows[i], &b = back[i];
            auto eq = [](double x, double y) { return x == y || (std::isnan(x) && std::isnan(y)); };
            same = a.geometry == b.geometry && a.angle == b.angle && a.angleUnit == b.angleUnit && a.trace == b.trace && a.branch == b.branch
                   && a.event == b.event && a.parameter == b.parameter && a.parameterUnit == b.parameterUnit && eq(a.lo, b.lo) && eq(a.hi, b.hi)
                   && a.loRun == b.loRun && a.hiRun == b.hiRun && a.status == b.status && a.reason == b.reason && a.attempts == b.attempts;
        }
        check(same, "A5: every interval, unresolved row, reason and attempt list reconstructs from CSV alone");
        check(same && back[0].lo == 0.30000000000000004 && std::isnan(back[2].lo) && back[2].attempts.size() == 2,
              "A5: full precision kept; a gap stays empty, never zero");
        const auto fwd = familySegments(back, "tank", "forward");
        check(fwd.size() == 3 && fwd[0].size() == 2 && fwd[1].size() == 1 && fwd[1][0].angle == 45 && fwd[2][0].branch == "cold-1",
              "A5: forward trace breaks at the missing middle case and at the new branch");
        const auto rev = familySegments(back, "tank", "reverse");
        check(rev.size() == 1 && rev[0].size() == 3 && rev[0][0].angle == 90 && rev[0][2].angle == 45, "A5: reverse trace is separate and in descending order");
        check(back.size() == 8 && back[4].lo == back[6].lo && back[4].trace != back[6].trace && rev.size() == 1 && rev[0].size() == 3 && rev[0][1].angle == 60,
              "A5: coincident traces keep both rows (no averaging)");
        parseFamilyCsv("geometry,angle\r\ntank,0\r\n", error);
        check(!error.empty(), "A5: wrong header rejected");
        auto text = familyCsv({rows[0]}); text += "tank,15\r\n";
        parseFamilyCsv(text, error);
        check(!error.empty(), "A5: ragged row rejected");
        text = familyCsv({rows[0]}); text.replace(text.find("0.30000000000000004"), 19, "0.3x");
        parseFamilyCsv(text, error);
        check(!error.empty(), "A5: bad number rejected");
    }
    // ---- A5 family run with a fake runner: window searches per trace.
    {
        WindowPolicy policy; policy.domain = {"unit", 0, 1}; policy.lo = 0; policy.hi = 1; policy.margin = 1; policy.minPad = 0.01;
        FamilySpec f; f.geometry = "tank"; f.forward = f.reverse = true;
        for (int a = 0; a <= 90; a += 15) f.angles.push_back(a);
        using Threshold = std::function<double(double)>;
        // Runs every ready job (later trace first) until the family ends; returns the job order.
        auto runFamily = [](FamilyRun &r, const Threshold &threshold, bool coldAffordable, std::size_t stopAfter = 1000) {
            std::vector<std::string> order;
            while (!r.terminal()) {
                const auto jobs = readyJobs(r);
                if (jobs.empty()) break;
                for (auto it = jobs.rbegin(); it != jobs.rend(); ++it) {
                    if (order.size() >= stopAfter) return order;
                    order.push_back(it->caseKey);
                    Spec spec = unitSpec(); spec.lo = it->lo; spec.hi = it->hi; spec.branch = it->branch;
                    auto s = start(spec);
                    const double angle = r.cases[it->index].scheduled.angle;
                    drive(s, [&](double x) { return booleanAbove(x, threshold(angle)); });
                    finishJob(r, *it, s, coldAffordable);
                }
            }
            return order;
        };
        auto contains = [](const FamilyCaseState &c, double t) { return c.status == "done" && c.plan.lo < t && t <= c.plan.hi; };
        const Threshold smooth = [](double a) { return 0.3 + 0.0002 * a; };   // steps inside the pad
        auto predicted = startFamily(f, policy, true, "geometric_crossing", "signed_bond", "1");
        auto cold = startFamily(f, policy, false, "geometric_crossing", "signed_bond", "1");
        const auto first = readyJobs(predicted);
        check(first.size() == 2 && first[0].caseKey == "tank|forward|0" && first[1].caseKey == "tank|reverse|90" && first[0].cold && first[1].cold
                  && readyJobs(predicted).empty(),
              "A5 run: both traces start cold at their first angle; a running trace offers no second job");
        for (const auto &j : first) finishJob(predicted, j, [&] { Spec sp = unitSpec(); sp.branch = j.branch; auto s = start(sp);
            drive(s, [&](double x) { return booleanAbove(x, smooth(predicted.cases[j.index].scheduled.angle)); }); return s; }(), true);
        const auto order = runFamily(predicted, smooth, true);
        runFamily(cold, smooth, false);
        int pProbes = 0, cProbes = 0, colds = 0; bool allDone = predicted.state == "done" && cold.state == "done", overlap = true, ordered = true;
        for (std::size_t i = 0; i < predicted.cases.size() && i < cold.cases.size(); ++i) {
            const auto &p = predicted.cases[i], &c = cold.cases[i]; const double t = smooth(p.scheduled.angle);
            pProbes += p.probes; cProbes += c.probes; colds += p.plan.cold;
            allDone = allDone && contains(p, t) && contains(c, t) && p.searches == 1;
            overlap = overlap && p.plan.lo < c.plan.hi && c.plan.lo < p.plan.hi;
        }
        for (std::size_t i = 1; i < order.size(); ++i) {
            const auto a = order[i - 1], b = order[i];
            if (a.rfind("tank|forward|", 0) == 0 && b.rfind("tank|forward|", 0) == 0) ordered = ordered && std::stod(a.substr(13)) < std::stod(b.substr(13));
        }
        check(allDone && predicted.cases.size() == 14 && colds == 2, "A5 run: smooth family qualifies all 14 cases with exactly two cold starts");
        check(pProbes > 0 && pProbes < cProbes && overlap, "A5 run: prediction uses fewer total probes than identical cold inputs and the intervals overlap");
        check(order.size() == 12 && ordered, "A5 run: each trace runs its cases in schedule order");
        // Discontinuity at 45 deg: the predicted window widens, then falls back cold on a new branch.
        const Threshold jump = [](double a) { return a < 45 ? 0.3 : 0.8; };
        auto d = startFamily(f, policy, true, "geometric_crossing", "signed_bond", "1");
        runFamily(d, jump, true);
        const FamilyCaseState *c45 = nullptr, *c60 = nullptr;
        for (const auto &c : d.cases) { if (c.scheduled.key == "tank|forward|45") c45 = &c; if (c.scheduled.key == "tank|forward|60") c60 = &c; }
        bool widened = false, fellBack = false;
        if (c45) for (const auto &x : c45->plan.decisions) { widened = widened || x.step == WindowStep::Widened; fellBack = fellBack || x.step == WindowStep::Fallback; }
        check(c45 && widened && fellBack && contains(*c45, 0.8) && c45->plan.branch == "cold-1" && c45->searches == 4,
              "A5 run: a discontinuity widens twice, then falls back to a visible cold search on branch cold-1");
        check(c60 && !c60->plan.cold && c60->plan.branch == "cold-1" && contains(*c60, 0.8), "A5 run: the next case predicts from the fallback branch");
        const auto drows = familyRows(d);
        const auto dseg = familySegments(drows, "tank", "forward");
        check(dseg.size() == 2 && dseg[0].size() == 3 && dseg[1].size() == 4, "A5 run: the forward plot breaks where the branch changes");
        // No budget for a fallback: the case stays unresolved with its reason and attempts.
        auto u = startFamily(f, policy, true, "geometric_crossing", "signed_bond", "1");
        runFamily(u, jump, false);
        std::string error; const auto urows = parseFamilyCsv(familyCsv(familyRows(u)), error);
        bool kept = false;
        for (const auto &row : urows)
            if (row.trace == "forward" && row.angle == 45)
                kept = row.status == "unresolved" && std::isnan(row.lo) && std::isnan(row.hi) && row.reason.find("budget") != std::string::npos && !row.attempts.empty();
        check(error.empty() && urows.size() == 14 && kept, "A5 run: an unaffordable fallback leaves an unresolved row with reason and attempts in CSV");
        // Cancel mid-run: every case keeps a row; a late result is ignored.
        auto x = startFamily(f, policy, true, "geometric_crossing", "signed_bond", "1");
        runFamily(x, smooth, true, 5);
        const auto late = readyJobs(x);
        stopFamily(x, "cancelled", "Stopped by user");
        bool rows14 = familyRows(x).size() == 14; int cancelled = 0;
        for (const auto &c : x.cases) cancelled += c.status == "cancelled";
        if (!late.empty()) { auto s = start(unitSpec()); drive(s, [](double v) { return booleanAbove(v, 0.3); }); finishJob(x, late[0], s, true); }
        bool ignored = true;
        for (const auto &c : x.cases) ignored = ignored && c.status != "pending";
        check(x.state == "cancelled" && rows14 && cancelled >= 7 && ignored && readyJobs(x).empty(), "A5 run: cancel keeps every row as a gap and ignores late results");
        // A refused launch is unresolved; invalid inputs never start.
        auto g = startFamily(f, policy, true, "geometric_crossing", "signed_bond", "1");
        const auto j0 = readyJobs(g);
        if (!j0.empty()) failJob(g, j0[0], "Launch refused: no private engine");
        check(!j0.empty() && g.cases[j0[0].index].status == "unresolved" && g.cases[j0[0].index].endReason == "Launch refused: no private engine",
              "A5 run: a refused launch leaves the case unresolved with the reason");
        // B3: a middle gap stays; the next case is cold on a new branch and the other trace is untouched.
        for (const bool stop : {false, true}) {
            auto b = startFamily(f, policy, true, "geometric_crossing", "signed_bond", "1"); b.stopOnFailure = stop;
            while (!b.terminal()) {
                const auto jobs = readyJobs(b); if (jobs.empty()) break;
                for (const auto &j : jobs) {
                    if (j.caseKey == "tank|forward|45") { failJob(b, j, "Engine error: malformed"); continue; }
                    Spec spec = unitSpec(); spec.lo = j.lo; spec.hi = j.hi; spec.branch = j.branch; auto s = start(spec);
                    drive(s, [&](double v) { return booleanAbove(v, smooth(b.cases[j.index].scheduled.angle)); });
                    finishJob(b, j, s, true);
                }
            }
            const auto brows = familyRows(b); int doneRows = 0, stoppedRows = 0; bool reverseWhole = true;
            for (const auto &row : brows) {
                doneRows += row.status == "done"; stoppedRows += row.status == "stopped";
                if (row.trace == "reverse") reverseWhole = reverseWhole && row.status == "done" && row.branch == "cold-0";
            }
            const auto &gap = b.cases[3], &after = b.cases[4], &later = b.cases[5];
            check(gap.status == "unresolved" && std::isnan(brows[3].lo) && std::isnan(brows[3].hi) && brows[3].reason == "Engine error: malformed", "B3: the failed case keeps its gap and reason");
            if (stop) check(b.state == "failed" && b.reason.find("tank|forward|45") != std::string::npos && stoppedRows > 0 && after.status == "stopped" && readyJobs(b).empty(), "B3 stop: the family ends at the first gap and starts nothing else");
            else check(b.state == "done" && doneRows == 13 && reverseWhole && after.plan.branch == "cold-1" && after.plan.cold && after.plan.decisions.front().sourceCase == "tank|forward|45"
                           && !later.plan.cold && later.plan.branch == "cold-1" && familySegments(brows, "tank", "forward").size() == 2, "B3 skip: later cases run on a new cold branch that names the gap; reverse is untouched");
        }
        auto branch = startFamily(f, policy, true, "geometric_crossing", "signed_bond", "1"); branch.firstBranch = 3; branch.parentCase = "tank|forward|0";
        const auto b0 = readyJobs(branch);
        check(!b0.empty() && b0[0].branch == "cold-3" && b0[0].cold && branch.cases[0].plan.decisions.front().sourceCase == "tank|forward|0", "B3: an explicit branch starts cold on its own label");
        WindowPolicy badPolicy = policy; badPolicy.minPad = 0;
        FamilySpec badFamily = f; badFamily.angles.push_back(0);
        check(startFamily(f, badPolicy, true, "e", "p", "1").state == "invalid" && startFamily(badFamily, policy, true, "e", "p", "1").state == "invalid"
                  && readyJobs(g).size() <= 2,
              "A5 run: an invalid policy or schedule never starts");
    }
}
} // namespace LimitCases
