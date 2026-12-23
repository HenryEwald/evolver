#include "limitsearch.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace Fluid::Limit {
namespace {
std::string number(double x)
{
    char text[40]; std::snprintf(text, sizeof text, "%.17g", x); return text;
}
std::string probeName(int index)
{
    return std::string(index < 10 ? "p0" : "p") + std::to_string(index);
}
Probe *probeFor(Search &s, const std::string &id)
{
    for (auto &p : s.probes) if (p.id == id) return &p;
    return nullptr;
}
bool open(const Probe &p) { return !p.sample.has_value(); }
void stop(Search &s, const std::string &state, const std::string &reason)
{
    if (s.state != "running") return;
    s.state = state; s.reason = reason;
}
// Plan "Search rules": endpoints first, then every accepted sample in
// parameter order before narrowing, including late or out-of-order ones.
void evaluate(Search &s)
{
    if (s.terminal()) return;
    const Probe *low = nullptr, *high = nullptr;
    for (const auto &p : s.probes) if (p.endpoint) (p.parameter == s.spec.lo ? low : high) = &p;
    if (!low || !high || !low->sample || !high->sample) return;
    const bool ol = *occurred(low->sample->side, s.spec.sense), oh = *occurred(high->sample->side, s.spec.sense);
    if (ol == oh) { stop(s, "not_bracketed", std::string("Both endpoints are ") + sideName(low->sample->side)); return; }
    if (ol && !oh) { stop(s, "wrong_sense", "Endpoints bracket the opposite event sense"); return; }
    std::vector<const Probe *> sampled;
    for (const auto &p : s.probes) if (p.sample) sampled.push_back(&p);
    std::sort(sampled.begin(), sampled.end(), [](const Probe *a, const Probe *b) { return a->parameter < b->parameter; });
    bool seen = false;
    for (std::size_t i = 0; i < sampled.size(); ++i) {
        const bool o = *occurred(sampled[i]->sample->side, s.spec.sense);
        if (i && sampled[i]->parameter == sampled[i - 1]->parameter && o != *occurred(sampled[i - 1]->sample->side, s.spec.sense)) {
            stop(s, "conflicting_duplicate", "Contradictory observations at parameter " + number(sampled[i]->parameter)); return;
        }
        if (o) seen = true;
        else if (seen) { stop(s, "non_monotone", "Event absent at " + number(sampled[i]->parameter) + " above an observed event"); return; }
    }
    if (std::any_of(s.probes.begin(), s.probes.end(), open)) return;   // narrow only on a settled round
    s.bracketed = true;
    // Monotone and ordered: the last absent sample and the first present one.
    for (const auto *p : sampled) {
        if (!*occurred(p->sample->side, s.spec.sense)) { s.lo = p->parameter; s.loRun = p->sample->runId; }
        else { s.hi = p->parameter; s.hiRun = p->sample->runId; break; }
    }
    if (s.hi - s.lo <= s.spec.width) { s.state = "done"; s.reason.clear(); }
}
std::string digest(const Sample &x)
{
    return std::string(sideName(x.side)) + "|" + x.runId + "|" + number(x.parameter) + "|" + (x.convergenceKnown ? (x.converged ? "c" : "n") : "u");
}
} // namespace

// ---------------------------------------------------------------- classify
Classification classify(double extreme, double plane, double tolerance)
{
    Classification c;
    if (!std::isfinite(extreme)) { c.reason = "Extreme unavailable or non-finite"; return c; }
    if (!std::isfinite(plane)) { c.reason = "Plane position non-finite"; return c; }
    if (!std::isfinite(tolerance) || tolerance < 0) { c.reason = "Measurement tolerance must be finite and nonnegative"; return c; }
    c.signedDistance = extreme - plane;
    if (c.signedDistance < -tolerance) c.side = Side::Below;
    else if (c.signedDistance > tolerance) c.side = Side::Above;
    else { c.side = Side::Indeterminate; c.reason = "Extreme lies inside the plane tolerance band"; }
    return c;
}
std::optional<bool> occurred(Side side, Sense sense)
{
    if (side == Side::Above) return sense == Sense::Rising;
    if (side == Side::Below) return sense == Sense::Falling;
    return std::nullopt;
}
const char *sideName(Side s)
{
    switch (s) { case Side::Below: return "below"; case Side::Above: return "above"; case Side::Indeterminate: return "indeterminate"; default: return "unknown"; }
}

// ----------------------------------------------------------------- ledger
AttemptRecord *AttemptLedger::mutableFind(const std::string &id)
{
    for (auto &a : attempts_) if (a.attemptId == id) return &a;
    return nullptr;
}
const AttemptRecord *AttemptLedger::find(const std::string &id) const
{
    for (const auto &a : attempts_) if (a.attemptId == id) return &a;
    return nullptr;
}
const AttemptRecord *AttemptLedger::accepted(const std::string &caseKey) const
{
    for (const auto &a : attempts_) if (a.caseKey == caseKey && a.status == AttemptStatus::Completed) return &a;
    return nullptr;
}
int AttemptLedger::attemptsFor(const std::string &caseKey) const
{
    return int(std::count_if(attempts_.begin(), attempts_.end(), [&](const AttemptRecord &a) { return a.caseKey == caseKey; }));
}
bool AttemptLedger::inFlight(const std::string &caseKey) const
{
    return std::any_of(attempts_.begin(), attempts_.end(), [&](const AttemptRecord &a) { return a.caseKey == caseKey && a.status == AttemptStatus::Reserved; });
}
bool AttemptLedger::anyInFlight() const
{
    return std::any_of(attempts_.begin(), attempts_.end(), [](const AttemptRecord &a) { return a.status == AttemptStatus::Reserved; });
}
bool AttemptLedger::canRetry(const std::string &caseKey) const
{
    if (cancelled_ || accepted(caseKey) || inFlight(caseKey) || int(attempts_.size()) >= maxAttempts) return false;
    const AttemptRecord *last = nullptr;
    for (const auto &a : attempts_) if (a.caseKey == caseKey) last = &a;
    return last && last->status == AttemptStatus::Failed && last->retryable && attemptsFor(caseKey) < 1 + retriesPerCase;
}
std::optional<std::string> AttemptLedger::reserve(const std::string &caseKey, std::string *why)
{
    const auto refuse = [why](const std::string &reason) { if (why) *why = reason; return std::optional<std::string>(); };
    if (cancelled_) return refuse("Stopped; no further launches");
    if (accepted(caseKey)) return refuse("Case already has an accepted result");
    if (inFlight(caseKey)) return refuse("An attempt for this case is already in flight");
    const int n = attemptsFor(caseKey);
    if (n > 0 && !canRetry(caseKey)) {
        const AttemptRecord *last = nullptr;
        for (const auto &a : attempts_) if (a.caseKey == caseKey) last = &a;
        if (!last->retryable) return refuse("Last attempt failed without retry eligibility: " + last->reason);
        if (n >= 1 + retriesPerCase) return refuse("Retry allowance used: " + last->reason);
    }
    if (int(attempts_.size()) >= maxAttempts) return refuse("Attempt budget exhausted");
    AttemptRecord a; a.caseKey = caseKey; a.number = n + 1; a.attemptId = caseKey + ".a" + std::to_string(n + 1);
    attempts_.push_back(a);
    return a.attemptId;
}
Delivery AttemptLedger::complete(const std::string &id, const std::string &resultDigest, double seconds)
{
    auto *a = mutableFind(id);
    if (!a) return Delivery::Stale;
    if (a->status == AttemptStatus::Completed) return a->resultDigest == resultDigest ? Delivery::Duplicate : Delivery::Conflict;
    if (a->status != AttemptStatus::Reserved) return Delivery::Stale;     // a failed or cancelled attempt never updates
    if (accepted(a->caseKey)) return Delivery::Conflict;
    a->status = AttemptStatus::Completed; a->resultDigest = resultDigest; a->chargedSeconds = seconds;
    return Delivery::Accepted;
}
Delivery AttemptLedger::fail(const std::string &id, const std::string &reason, bool retryable, double seconds)
{
    auto *a = mutableFind(id);
    if (!a) return Delivery::Stale;
    if (a->status == AttemptStatus::Failed) return a->reason == reason ? Delivery::Duplicate : Delivery::Stale;
    if (a->status != AttemptStatus::Reserved) return Delivery::Stale;
    a->status = AttemptStatus::Failed; a->reason = reason; a->retryable = retryable; a->chargedSeconds = seconds;
    return Delivery::Accepted;
}
void AttemptLedger::cancel()
{
    cancelled_ = true;
    for (auto &a : attempts_) if (a.status == AttemptStatus::Reserved) { a.status = AttemptStatus::Cancelled; a.reason = "Stopped by user"; }
}
void AttemptLedger::chargeCancelled(const std::string &id, double seconds)
{
    auto *a = mutableFind(id);
    if (a && a->status == AttemptStatus::Cancelled && a->chargedSeconds == 0)
        a->chargedSeconds = seconds;
}
double AttemptLedger::chargedSeconds() const
{
    double total = 0; for (const auto &a : attempts_) total += a.chargedSeconds; return total;
}

// ------------------------------------------------------------------ watch
WorkerWatch::WorkerWatch(double now, double hard, std::vector<StagePolicy> stages)
    : started_(now), deadline_(hard), lastActivity_(now), stages_(std::move(stages)) {}
double WorkerWatch::silenceFor(const std::string &stage) const
{
    for (const auto &p : stages_) if (p.stage == stage) return p.silenceSeconds;
    return stages_.empty() ? 60 : stages_.front().silenceSeconds;
}
void WorkerWatch::settle(Verdict v, double now)
{
    if (verdict_ != Verdict::Live) return;
    verdict_ = v; terminalAt_ = now;
}
void WorkerWatch::enter(const std::string &stage, double now)
{
    if (poll(now) != Verdict::Live) return;
    stage_ = stage; lastActivity_ = now;
}
void WorkerWatch::activity(double now)
{
    if (poll(now) != Verdict::Live) return;
    lastActivity_ = now;
}
void WorkerWatch::exited(double now, int code)
{
    if (poll(now) != Verdict::Live) return;
    exitCode_ = code; settle(Verdict::Exited, now);
}
void WorkerWatch::stop(double now)
{
    if (poll(now) != Verdict::Live) return;
    settle(Verdict::Stopped, now);
}
Verdict WorkerWatch::poll(double now)
{
    if (verdict_ != Verdict::Live) return verdict_;
    // Output never extends the hard deadline; equality triggers.
    if (now - started_ >= deadline_) settle(Verdict::HardDeadline, started_ + deadline_);
    else if (now - lastActivity_ >= silenceFor(stage_)) settle(Verdict::SilentTimeout, lastActivity_ + silenceFor(stage_));
    return verdict_;
}
const char *verdictName(Verdict v)
{
    switch (v) {
    case Verdict::SilentTimeout: return "silent_timeout"; case Verdict::HardDeadline: return "hard_deadline";
    case Verdict::Exited: return "worker_exit"; case Verdict::Stopped: return "stopped"; default: return "live";
    }
}
bool retryableVerdict(Verdict v) { return v == Verdict::SilentTimeout || v == Verdict::Exited; }
std::string retryRefusal(const RetryEvidence &e)
{
    if (e.cancelled || e.verdict == Verdict::Stopped) return "Stopped by user; never retried";
    if (e.storageLost) return "Run storage lost; preserve evidence before further work";
    if (e.invalidInput) return "Invalid inputs are never retried";
    if (e.verdict == Verdict::HardDeadline) return "Hard deadline reached; budget expired";
    if (!retryableVerdict(e.verdict)) return "Attempt did not end in a retryable worker failure";
    if (e.retriesUsed >= e.retriesAllowed) return "Retry allowance already used";
    const auto same = [](const std::string &a, const std::string &b) { return !a.empty() && a == b; };
    if (!same(e.sourceClosure, e.retrySourceClosure)) return "Source closure changed or unverified";
    if (!same(e.engineBuild, e.retryEngineBuild)) return "Engine build changed or unverified";
    if (!same(e.commandsHash, e.retryCommandsHash)) return "Commands or schedule changed or unverified";
    if (e.predecessor != e.retryPredecessor) return "Accepted predecessor changed";
    if (!(e.remainingSeconds > 0) || e.requiredSeconds > e.remainingSeconds) return "Remaining time budget insufficient";
    return {};
}

// ----------------------------------------------------------------- search
std::string validate(const Spec &s)
{
    if (!(s.domain.lo < s.domain.hi)) return "Parameter domain is empty";
    if (!std::isfinite(s.lo) || !std::isfinite(s.hi)) return "Bounds must be finite";
    if (!(s.lo < s.hi)) return "Lower bound must be below upper bound";
    if (!std::isfinite(s.hi - s.lo)) return "Bound span is not representable";
    if (!s.domain.contains(s.lo) || !s.domain.contains(s.hi)) return "Bounds lie outside the legal " + s.domain.name + " domain [" + number(s.domain.lo) + ", " + number(s.domain.hi) + "]";
    if (!std::isfinite(s.width) || !(s.width > 0)) return "Parameter width target must be finite and positive";
    if (s.perRound < 1 || s.perRound > 16) return "Interior probes per round must be 1..16";
    if (s.maxAttempts < 2) return "Attempt budget must cover both endpoints";
    if (s.retriesPerProbe < 0 || s.retriesPerProbe > 1) return "At most one verified retry per probe";
    if (s.branch.empty()) return "Branch identity required";
    if (s.specDigest.empty()) return "Frozen specification digest required";
    return {};
}
Search start(const Spec &spec)
{
    Search s; s.spec = spec; s.lo = spec.lo; s.hi = spec.hi;
    s.ledger.retriesPerCase = spec.retriesPerProbe; s.ledger.maxAttempts = spec.maxAttempts;
    const auto why = validate(spec);
    if (!why.empty()) { s.state = "invalid_spec"; s.reason = why; }
    return s;
}
std::vector<Request> reserve(Search &s)
{
    std::vector<Request> out;
    if (s.terminal() || s.ledger.cancelled()) return out;
    if (s.probes.empty()) {
        s.probes.push_back({probeName(0), s.spec.lo, 0, true, {}});
        s.probes.push_back({probeName(1), s.spec.hi, 0, true, {}});
    } else if (std::none_of(s.probes.begin(), s.probes.end(), open)) {
        // A settled, still-running search needs a new deterministic round.
        const int k = s.spec.perRound; std::vector<double> points;
        for (int i = 1; i <= k; ++i) points.push_back(k == 1 ? s.lo + (s.hi - s.lo) / 2 : s.lo + (s.hi - s.lo) * i / (k + 1));
        for (std::size_t i = 0; i < points.size(); ++i)
            if (!(points[i] > s.lo && points[i] < s.hi) || (i && !(points[i] > points[i - 1]))) {
                stop(s, "precision_exhausted", "No representable interior point between " + number(s.lo) + " and " + number(s.hi)); return out;
            }
        ++s.round;
        for (double x : points) s.probes.push_back({probeName(int(s.probes.size())), x, s.round, false, {}});
    }
    for (auto &p : s.probes) {
        if (!open(p) || s.ledger.inFlight(p.id)) continue;
        std::string why; const auto id = s.ledger.reserve(p.id, &why);
        if (!id) {
            stop(s, s.ledger.attemptsFor(p.id) ? "attempt_failed" : "budget_exhausted", "Probe " + p.id + ": " + why);
            return out;
        }
        out.push_back({p.id, *id, p.parameter, s.ledger.find(*id)->number});
    }
    return out;
}
Delivery record(Search &s, const Sample &x, double seconds)
{
    const auto *a = s.ledger.find(x.attemptId);
    if (!a) return Delivery::Stale;
    auto *p = probeFor(s, a->caseKey);
    if (a->status == AttemptStatus::Reserved && (x.branch != s.spec.branch || x.specDigest != s.spec.specDigest || x.parameter != p->parameter)) {
        s.ledger.fail(x.attemptId, "Sample does not match the frozen branch, specification or applied parameter", false, seconds);
        stop(s, "invalid_sample", "Probe " + p->id + " returned a sample for another branch, specification or parameter");
        return Delivery::Conflict;
    }
    const auto delivery = s.ledger.complete(x.attemptId, digest(x), seconds);
    if (delivery == Delivery::Conflict) stop(s, "conflicting_duplicate", "Probe " + p->id + " delivered two different results");
    if (delivery != Delivery::Accepted) return delivery;
    p->sample = x;
    if (s.terminal()) return delivery;   // evidence is retained after a stop
    if (x.side == Side::Unknown) { stop(s, "unknown_observation", "Probe " + p->id + ": " + (x.sideReason.empty() ? "no measurement" : x.sideReason)); return delivery; }
    if (x.side == Side::Indeterminate) { stop(s, "indeterminate", "Probe " + p->id + " extreme lies inside the tolerance band"); return delivery; }
    if (s.spec.requireConvergence && !(x.convergenceKnown && x.converged))
        { stop(s, "convergence_missing", "Probe " + p->id + (x.convergenceKnown ? " did not converge" : " has no convergence evidence")); return delivery; }
    evaluate(s);
    return delivery;
}
Delivery recordFailure(Search &s, const std::string &id, const std::string &reason, bool retryable, double seconds)
{
    const auto delivery = s.ledger.fail(id, reason, retryable, seconds);
    if (delivery != Delivery::Accepted || s.terminal()) return delivery;
    const auto *a = s.ledger.find(id);
    if (!s.ledger.canRetry(a->caseKey)) {
        const bool budget = retryable && a->number < 1 + s.ledger.retriesPerCase && int(s.ledger.attempts().size()) >= s.ledger.maxAttempts;
        stop(s, budget ? "budget_exhausted" : "attempt_failed", "Probe " + a->caseKey + " attempt " + std::to_string(a->number) + ": " + reason);
    }
    return delivery;
}
void cancel(Search &s)
{
    s.ledger.cancel();
    stop(s, "cancelled", "Stopped by user");
}
void exhaust(Search &s, const std::string &reason) { stop(s, "budget_exhausted", reason); }

// ------------------------------------------------- A3 family span changes
std::string validate(const SpanThresholds &t)
{
    if (!std::isfinite(t.floor) || t.floor <= 0) return "span floor must be positive and finite";
    if (t.absolute && (!std::isfinite(*t.absolute) || *t.absolute <= 0)) return "absolute span threshold must be positive and finite";
    if (t.relative && (!std::isfinite(*t.relative) || *t.relative <= 0)) return "relative span threshold must be positive and finite";
    return {};
}
static std::string spanBreak(const SpanState &a, const SpanState &b)
{
    if (!a.solved || !b.solved) return "failed solve";
    if (!std::isfinite(a.min) || !std::isfinite(a.max) || !std::isfinite(b.min) || !std::isfinite(b.max)) return "missing extreme";
    if (a.min > a.max || b.min > b.max) return "inverted extremes";
    if (a.geometry != b.geometry) return "geometry changed";
    if (a.branch != b.branch) return "new branch";
    return {};
}
std::vector<SpanStep> spanSteps(const std::vector<SpanState> &states, const SpanThresholds &t)
{
    std::vector<SpanStep> steps;
    if (!validate(t).empty()) return steps;
    for (std::size_t i = 1; i < states.size(); ++i) {
        const auto &a = states[i - 1], &b = states[i];
        SpanStep s; s.fromId = a.id; s.toId = b.id;
        s.previousSpan = a.span(); s.span = b.span(); s.change = s.span - s.previousSpan;
        s.breakReason = spanBreak(a, b);
        if (s.breakReason.empty()) {
            const double magnitude = std::fabs(s.change);
            s.relativeChange = magnitude / std::max(std::fabs(s.previousSpan), t.floor);
            s.absoluteFlag = t.absolute && magnitude >= *t.absolute;
            s.relativeFlag = t.relative && s.relativeChange >= *t.relative;
        }
        steps.push_back(s);
    }
    return steps;
}

// ------------------------------------------------ A4 predicted search window
std::string validate(const WindowPolicy &p)
{
    if (!std::isfinite(p.lo) || !std::isfinite(p.hi) || !(p.lo < p.hi)) return "Family limits must be finite and ordered";
    if (!p.domain.contains(p.lo) || !p.domain.contains(p.hi)) return "Family limits lie outside the legal " + p.domain.name + " domain";
    if (!std::isfinite(p.margin) || p.margin < 0) return "Window margin must be finite and nonnegative";
    if (!std::isfinite(p.minPad) || !(p.minPad > 0)) return "Minimum window pad must be finite and positive";
    if (!std::isfinite(p.widenFactor) || !(p.widenFactor > 1)) return "Widening factor must exceed 1";
    if (p.maxWidenings < 0 || p.maxWidenings > 16) return "Widenings must be 0..16";
    return {};
}
const char *windowStepName(WindowStep s)
{
    switch (s) {
    case WindowStep::Cold: return "cold";
    case WindowStep::Predicted: return "predicted";
    case WindowStep::Widened: return "widened";
    case WindowStep::Fallback: return "fallback";
    case WindowStep::Accepted: return "accepted";
    case WindowStep::Unresolved: return "unresolved";
    }
    return "unknown";
}
static void decide(WindowPlan &w, WindowStep step, const std::string &reason)
{
    w.decisions.push_back({step, w.lo, w.hi, reason});
}
static void goCold(WindowPlan &w, WindowStep step, const std::string &reason)
{
    w.lo = w.policy.lo; w.hi = w.policy.hi; w.cold = true; w.state = "search";
    decide(w, step, reason);
}
WindowPlan planWindow(const WindowPolicy &policy, const std::string &caseKey, const std::string &trace, const std::string &branch,
                      const std::optional<QualifiedInterval> &previous)
{
    WindowPlan w; w.policy = policy; w.caseKey = caseKey; w.trace = trace; w.branch = branch;
    const auto why = validate(policy);
    if (!why.empty()) { w.state = "unresolved"; decide(w, WindowStep::Unresolved, why); return w; }
    if (!previous) { goCold(w, WindowStep::Cold, "No qualified interval on trace " + trace); return w; }
    if (previous->trace != trace) { goCold(w, WindowStep::Cold, "Previous interval belongs to trace " + previous->trace); return w; }
    if (previous->branch != branch) { goCold(w, WindowStep::Cold, "Branch changed from " + previous->branch); return w; }
    if (!std::isfinite(previous->lo) || !std::isfinite(previous->hi) || !(previous->lo < previous->hi) || previous->loRun.empty() || previous->hiRun.empty()) {
        goCold(w, WindowStep::Cold, "Previous interval " + previous->caseKey + " is not qualified"); return w;
    }
    w.pad = std::max(policy.margin * (previous->hi - previous->lo), policy.minPad);
    w.lo = std::max(previous->lo - w.pad, policy.lo); w.hi = std::min(previous->hi + w.pad, policy.hi);
    decide(w, WindowStep::Predicted, "From " + previous->caseKey + " [" + number(previous->lo) + ", " + number(previous->hi) + "] padded by " + number(w.pad));
    w.decisions.back().sourceCase = previous->caseKey;
    return w;
}
void afterSearch(WindowPlan &w, const Search &s, bool coldAffordable)
{
    if (w.state != "search") return;
    if (s.state == "done") { w.lo = s.lo; w.hi = s.hi; w.state = "done"; decide(w, WindowStep::Accepted, "Bracket qualified"); return; }
    auto fallback = [&](const std::string &reason) {
        if (w.cold) { w.state = "unresolved"; decide(w, WindowStep::Unresolved, "Cold search ended " + s.state + ": " + s.reason); }
        else if (!coldAffordable) { w.state = "unresolved"; decide(w, WindowStep::Unresolved, reason + "; remaining budget cannot cover a cold search"); }
        else goCold(w, WindowStep::Fallback, reason);
    };
    if (s.state != "not_bracketed") { fallback("Window search ended " + s.state + ": " + s.reason); return; }
    std::optional<Side> side;
    for (const auto &p : s.probes) if (p.endpoint && p.sample) side = p.sample->side;
    const auto occ = side ? occurred(*side, s.spec.sense) : std::nullopt;
    if (!occ) { fallback("Endpoint side unavailable"); return; }
    if (w.cold) { fallback("Outer bracket not bracketed"); return; }
    if (w.widenings >= w.policy.maxWidenings) { fallback("Widening limit " + std::to_string(w.policy.maxWidenings) + " reached"); return; }
    // Event absent at both endpoints: it lies above the window; present: below.
    const bool up = !*occ;
    if ((up && w.hi >= w.policy.hi) || (!up && w.lo <= w.policy.lo)) { fallback(std::string("Window reached the ") + (up ? "upper" : "lower") + " limit without a bracket"); return; }
    w.pad *= w.policy.widenFactor; ++w.widenings;
    if (up) w.hi = std::min(w.hi + w.pad, w.policy.hi); else w.lo = std::max(w.lo - w.pad, w.policy.lo);
    decide(w, WindowStep::Widened, std::string("Both endpoints ") + sideName(*side) + "; widened " + (up ? "upward" : "downward") + " by " + number(w.pad));
}

// ------------------------------------------- A5 family schedule and records
const char *traceName(Trace t) { return t == Trace::Forward ? "forward" : "reverse"; }
std::string validate(const FamilySpec &f)
{
    if (f.geometry.empty() || f.geometry.find('|') != std::string::npos) return "Geometry key required (no '|')";
    if (f.angleUnit.empty()) return "Angle unit required";
    if (f.angles.empty()) return "At least one angle required";
    for (std::size_t i = 0; i < f.angles.size(); ++i) {
        if (!std::isfinite(f.angles[i])) return "Angles must be finite";
        if (i && !(f.angles[i] > f.angles[i - 1])) return "Angles must be strictly increasing";
    }
    if (!f.forward && !f.reverse) return "Choose at least one trace direction";
    return {};
}
std::vector<FamilyCase> schedule(const FamilySpec &f)
{
    std::vector<FamilyCase> out;
    if (!validate(f).empty()) return out;
    auto add = [&](Trace t, double angle, int position) {
        FamilyCase c; c.geometry = f.geometry; c.angle = angle; c.trace = t; c.position = position; c.coldStart = position == 0;
        c.key = f.geometry + "|" + traceName(t) + "|" + number(angle); out.push_back(c);
    };
    if (f.forward) for (std::size_t i = 0; i < f.angles.size(); ++i) add(Trace::Forward, f.angles[i], int(i));
    if (f.reverse) for (std::size_t i = 0; i < f.angles.size(); ++i) add(Trace::Reverse, f.angles[f.angles.size() - 1 - i], int(i));
    return out;
}
static const char *const familyHeader =
    "geometry,angle,angle_unit,trace,branch,event,parameter,parameter_unit,lower,upper,lower_run,upper_run,status,reason,attempts";
static std::string csvField(const std::string &v)
{
    if (v.find_first_of(",\"\r\n") == std::string::npos) return v;
    std::string q = "\"";
    for (char c : v) { if (c == '"') q += '"'; q += c; }
    return q + "\"";
}
static std::string csvNumber(double x) { return std::isfinite(x) ? number(x) : std::string(); }
std::string familyCsv(const std::vector<FamilyRow> &rows)
{
    std::string out = std::string(familyHeader) + "\r\n";
    for (const auto &r : rows) {
        std::string attempts;
        for (const auto &a : r.attempts) attempts += (attempts.empty() ? "" : ";") + a;
        const std::string fields[] = {r.geometry, csvNumber(r.angle), r.angleUnit, r.trace, r.branch, r.event, r.parameter, r.parameterUnit,
                                      csvNumber(r.lo), csvNumber(r.hi), r.loRun, r.hiRun, r.status, r.reason, attempts};
        bool first = true;
        for (const auto &f : fields) { out += (first ? "" : ",") + csvField(f); first = false; }
        out += "\r\n";
    }
    return out;
}
static bool csvRecords(const std::string &text, std::vector<std::vector<std::string>> &records)
{
    std::vector<std::string> record; std::string field; bool quoted = false, any = false;
    for (std::size_t i = 0; i < text.size(); ++i) {
        const char c = text[i];
        if (quoted) {
            if (c != '"') field += c;
            else if (i + 1 < text.size() && text[i + 1] == '"') { field += '"'; ++i; }
            else quoted = false;
        } else if (c == '"') { if (!field.empty()) return false; quoted = true; any = true; }
        else if (c == ',') { record.push_back(field); field.clear(); any = true; }
        else if (c == '\r' || c == '\n') {
            if (c == '\r' && i + 1 < text.size() && text[i + 1] == '\n') ++i;
            if (any || !field.empty()) { record.push_back(field); records.push_back(record); }
            record.clear(); field.clear(); any = false;
        } else { field += c; any = true; }
    }
    if (quoted) return false;
    if (any || !field.empty()) { record.push_back(field); records.push_back(record); }
    return true;
}
static bool csvParse(const std::string &v, double &x, bool optional)
{
    if (v.empty()) { x = std::numeric_limits<double>::quiet_NaN(); return optional; }
    char *end = nullptr; x = std::strtod(v.c_str(), &end);
    return end && *end == 0 && std::isfinite(x);
}
std::vector<FamilyRow> parseFamilyCsv(const std::string &text, std::string &error)
{
    std::vector<FamilyRow> rows; std::vector<std::vector<std::string>> records; error.clear();
    if (!csvRecords(text, records)) { error = "Unterminated quoted field"; return {}; }
    std::vector<std::vector<std::string>> header;
    if (records.empty() || !csvRecords(familyHeader, header) || records[0] != header[0]) { error = "Unexpected family CSV header"; return {}; }
    for (std::size_t i = 1; i < records.size(); ++i) {
        const auto &f = records[i];
        if (f.size() != header[0].size()) { error = "Row " + std::to_string(i) + " has " + std::to_string(f.size()) + " fields"; return {}; }
        FamilyRow r; r.geometry = f[0]; r.angleUnit = f[2]; r.trace = f[3]; r.branch = f[4]; r.event = f[5]; r.parameter = f[6]; r.parameterUnit = f[7];
        r.loRun = f[10]; r.hiRun = f[11]; r.status = f[12]; r.reason = f[13];
        if (!csvParse(f[1], r.angle, false) || !csvParse(f[8], r.lo, true) || !csvParse(f[9], r.hi, true)) { error = "Row " + std::to_string(i) + " has a bad number"; return {}; }
        for (std::size_t a = 0, b; a < f[14].size(); a = b + 1) {
            b = f[14].find(';', a); if (b == std::string::npos) b = f[14].size();
            r.attempts.push_back(f[14].substr(a, b - a));
        }
        rows.push_back(r);
    }
    return rows;
}
std::vector<std::vector<FamilyRow>> familySegments(const std::vector<FamilyRow> &rows, const std::string &geometry, const std::string &trace)
{
    std::vector<FamilyRow> ordered;
    for (const auto &r : rows) if (r.geometry == geometry && r.trace == trace) ordered.push_back(r);
    const bool reverse = trace == traceName(Trace::Reverse);
    std::stable_sort(ordered.begin(), ordered.end(), [reverse](const FamilyRow &a, const FamilyRow &b) { return reverse ? a.angle > b.angle : a.angle < b.angle; });
    std::vector<std::vector<FamilyRow>> out; std::vector<FamilyRow> run;
    for (const auto &r : ordered) {
        const bool usable = r.status == "done" && std::isfinite(r.lo) && std::isfinite(r.hi);
        if (!usable || (!run.empty() && run.back().branch != r.branch)) { if (!run.empty()) out.push_back(run); run.clear(); }
        if (usable) run.push_back(r);
    }
    if (!run.empty()) out.push_back(run);
    return out;
}

// --------------------------------------------- A5 family run orchestration
FamilyRun startFamily(const FamilySpec &f, const WindowPolicy &policy, bool predict, const std::string &event,
                      const std::string &parameter, const std::string &parameterUnit)
{
    FamilyRun r; r.family = f; r.window = policy; r.predict = predict; r.event = event; r.parameter = parameter; r.parameterUnit = parameterUnit;
    auto why = validate(f);
    if (why.empty()) why = validate(policy);
    if (!why.empty()) { r.state = "invalid"; r.reason = why; return r; }
    for (const auto &c : schedule(f)) { FamilyCaseState s; s.scheduled = c; r.cases.push_back(s); }
    return r;
}
static bool caseOpen(const FamilyCaseState &c) { return c.status == "pending"; }
// Every fallback, gap or explicit restart opens the next branch of its trace.
static std::string nextBranch(const FamilyRun &r, Trace t)
{
    int n = r.firstBranch;
    for (const auto &c : r.cases)
        if (c.scheduled.trace == t && c.plan.branch.rfind("cold-", 0) == 0) n = std::max(n, std::atoi(c.plan.branch.c_str() + 5) + 1);
    return "cold-" + std::to_string(n);
}
static void stopAfterGap(FamilyRun &r, const FamilyCaseState &c)
{
    if (r.stopOnFailure && c.status == "unresolved") stopFamily(r, "failed", "Stopped after " + c.scheduled.key + ": " + c.endReason);
}
static void settleIfComplete(FamilyRun &r)
{
    if (r.terminal()) return;
    int done = 0, unresolved = 0;
    for (const auto &c : r.cases) { if (caseOpen(c)) return; done += c.status == "done"; unresolved += c.status != "done"; }
    r.state = "done"; r.reason = std::to_string(done) + " qualified, " + std::to_string(unresolved) + " unresolved";
}
std::vector<FamilyJob> readyJobs(FamilyRun &r)
{
    std::vector<FamilyJob> out;
    if (r.terminal()) return out;
    for (const Trace t : {Trace::Forward, Trace::Reverse}) {
        std::optional<QualifiedInterval> previous; std::string branch = "cold-" + std::to_string(r.firstBranch), gap = r.parentCase;
        for (std::size_t i = 0; i < r.cases.size(); ++i) {
            auto &c = r.cases[i];
            if (c.scheduled.trace != t) continue;
            if (!caseOpen(c)) {
                if (!c.plan.branch.empty()) branch = c.plan.branch;
                if (c.status == "done" && r.predict)
                    previous = QualifiedInterval{c.scheduled.key, traceName(t), c.plan.branch, c.loRun, c.hiRun, c.plan.lo, c.plan.hi};
                gap.clear();
                if (c.status != "done") { previous.reset(); gap = c.scheduled.key; branch = nextBranch(r, t); }
                continue;
            }
            if (c.inFlight) break;
            if (c.plan.caseKey.empty()) {
                c.plan = planWindow(r.window, c.scheduled.key, traceName(t), branch, previous);
                if (!r.predict && !c.plan.decisions.empty()) c.plan.decisions.back().reason = "Prediction off: independent cold search";
                if (!gap.empty() && !c.plan.decisions.empty() && c.plan.state == "search") {
                    c.plan.decisions.back().reason = "New cold branch after the gap at " + gap;
                    c.plan.decisions.back().sourceCase = gap;
                }
            }
            if (c.plan.state != "search") { c.status = "unresolved"; c.endReason = c.plan.decisions.empty() ? "unresolved" : c.plan.decisions.back().reason; previous.reset(); gap = c.scheduled.key; branch = nextBranch(r, t); continue; }
            c.inFlight = true;
            out.push_back({i, c.scheduled.key, traceName(t), c.plan.branch, c.plan.lo, c.plan.hi, c.plan.cold, c.searches + 1});
            break;
        }
    }
    settleIfComplete(r);
    return out;
}
void finishJob(FamilyRun &r, const FamilyJob &job, const Search &s, bool coldAffordable, const std::string &searchRef)
{
    if (job.index >= r.cases.size()) return;
    auto &c = r.cases[job.index];
    if (!c.inFlight || c.scheduled.key != job.caseKey || c.searches + 1 != job.search) return;
    c.inFlight = false; ++c.searches;
    for (const auto &a : s.ledger.attempts()) { ++c.probes; c.attempts.push_back((searchRef.empty() ? "s" + std::to_string(job.search) : searchRef) + "/" + a.attemptId); }
    afterSearch(c.plan, s, coldAffordable && !r.terminal());
    if (c.plan.state == "search" && c.plan.decisions.back().step == WindowStep::Fallback) {
        c.plan.branch = nextBranch(r, c.scheduled.trace);
    }
    if (c.plan.state == "done") { c.status = "done"; c.loRun = s.loRun; c.hiRun = s.hiRun; }
    else if (c.plan.state == "unresolved") { c.status = "unresolved"; c.endReason = c.plan.decisions.back().reason; }
    settleIfComplete(r);
    stopAfterGap(r, c);
}
void failJob(FamilyRun &r, const FamilyJob &job, const std::string &reason)
{
    if (job.index >= r.cases.size()) return;
    auto &c = r.cases[job.index];
    if (!c.inFlight || c.scheduled.key != job.caseKey) return;
    c.inFlight = false; c.status = "unresolved"; c.endReason = reason;
    c.plan.decisions.push_back({WindowStep::Unresolved, c.plan.lo, c.plan.hi, reason});
    settleIfComplete(r);
    stopAfterGap(r, c);
}
void stopFamily(FamilyRun &r, const std::string &status, const std::string &reason)
{
    if (r.terminal()) return;
    // A policy stop is not a failure of the cases it leaves behind.
    for (auto &c : r.cases) if (caseOpen(c)) { c.status = status == "failed" && r.stopOnFailure ? "stopped" : status; c.endReason = reason; c.inFlight = false; }
    r.state = status; r.reason = reason;
}
std::vector<FamilyRow> familyRows(const FamilyRun &r)
{
    std::vector<FamilyRow> out;
    for (const auto &c : r.cases) {
        FamilyRow row; row.geometry = c.scheduled.geometry; row.angle = c.scheduled.angle; row.angleUnit = r.family.angleUnit;
        row.trace = traceName(c.scheduled.trace); row.branch = c.plan.branch; row.event = r.event; row.parameter = r.parameter;
        row.parameterUnit = r.parameterUnit; row.status = c.status; row.attempts = c.attempts;
        if (c.status == "done") { row.lo = c.plan.lo; row.hi = c.plan.hi; row.loRun = c.loRun; row.hiRun = c.hiRun; }
        else row.reason = c.endReason;
        out.push_back(row);
    }
    return out;
}

} // namespace Fluid::Limit
