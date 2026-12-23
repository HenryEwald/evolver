#pragma once
// SE-FIT step 1a/1b pure core (planning/gui/SE-FIT-PLAN.md, "Search rules",
// "Durability", A2, B1, B2). Standard C++17 only, with no Qt types, so the
// same logic is checked by evolver-gui-unit and by the isolated harness
// gui/tests/portable/limitsearch_check.cpp. The legacy Critical fill planner
// (criticalfill.h) is deliberately untouched: its [0,1] fill domain and the
// job's endpoint inversion keep their original semantics.
#include <limits>
#include <optional>
#include <string>
#include <vector>

namespace Fluid::Limit {

// ---------------------------------------------------------------- domains
// The legal parameter domain belongs to the adapter, never to the search.
struct Domain {
    std::string name;
    double lo = -std::numeric_limits<double>::infinity();
    double hi = std::numeric_limits<double>::infinity();
    static Domain signedBond() { return {"signed_bond", -std::numeric_limits<double>::infinity(), std::numeric_limits<double>::infinity()}; }
    // Volumes start at the smallest normal double: zero and subnormals are not a bubble.
    static Domain gasVolume() { return {"gas_volume", std::numeric_limits<double>::min(), std::numeric_limits<double>::infinity()}; }
    // The caller declares the legal domain of a runtime parameter.
    static Domain runtime(double lo, double hi) { return {"runtime_parameter", lo, hi}; }
    static Domain fraction() { return {"fraction", 0, 1}; }
    bool contains(double x) const { return x == x && x >= lo && x <= hi && x > -std::numeric_limits<double>::infinity() && x < std::numeric_limits<double>::infinity(); }
};

// ------------------------------------------------------- event classification
// Geometric side of a measured model-frame extreme relative to a plane.
enum class Side { Unknown, Below, Above, Indeterminate };
// Rising: the observable increases through the plane as the parameter grows,
// so the event "occurs" on the Above side. Falling reverses that.
enum class Sense { Rising, Falling };
struct Classification { Side side = Side::Unknown; double signedDistance = std::numeric_limits<double>::quiet_NaN(); std::string reason; };
// Compare extreme - plane with +/- the nonnegative tolerance. Strictly below
// the band is Below, strictly above is Above; inside the band, equality
// included, is Indeterminate. Non-finite input is Unknown with a reason.
Classification classify(double extreme, double plane, double tolerance);
// Normalized polarity: has the event occurred on this side for this sense?
std::optional<bool> occurred(Side side, Sense sense);
const char *sideName(Side);

// ------------------------------------------------------------ attempt owner
// One owner for attempts of independent cases (probes now, grid cases later).
// Never overwrites an attempt; at most one accepted result per case.
enum class AttemptStatus { Reserved, Completed, Failed, Cancelled };
struct AttemptRecord {
    std::string caseKey, attemptId; int number = 1;
    AttemptStatus status = AttemptStatus::Reserved;
    std::string reason, resultDigest; bool retryable = false; double chargedSeconds = 0;
};
enum class Delivery { Accepted, Duplicate, Stale, Conflict };
class AttemptLedger {
public:
    int retriesPerCase = 0;          // 1b: one verified replacement at most
    int maxAttempts = 1000000;       // total attempt budget, failed attempts included
    // Reserve a new attempt for a case before launch. Refuses (empty, why) when
    // cancelled, the case is accepted or still in flight, its last failure was
    // not retryable, its retries are spent or the attempt budget is exhausted.
    std::optional<std::string> reserve(const std::string &caseKey, std::string *why = nullptr);
    Delivery complete(const std::string &attemptId, const std::string &digest, double seconds);
    Delivery fail(const std::string &attemptId, const std::string &reason, bool retryable, double seconds);
    // Cancellation wins over a pending retry and prevents further launches.
    void cancel();
    void chargeCancelled(const std::string &attemptId, double seconds);
    bool cancelled() const { return cancelled_; }
    bool canRetry(const std::string &caseKey) const;
    bool inFlight(const std::string &caseKey) const;
    bool anyInFlight() const;
    const AttemptRecord *find(const std::string &attemptId) const;
    const AttemptRecord *accepted(const std::string &caseKey) const;
    int attemptsFor(const std::string &caseKey) const;
    const std::vector<AttemptRecord> &attempts() const { return attempts_; }
    double chargedSeconds() const;
private:
    AttemptRecord *mutableFind(const std::string &attemptId);
    std::vector<AttemptRecord> attempts_; bool cancelled_ = false;
};

// ------------------------------------------------------- B1 worker watch
// Stage-aware liveness for one private worker attempt. Pure: the caller feeds
// a monotonic clock and observed activity; nothing here polls the engine.
enum class Verdict { Live, SilentTimeout, HardDeadline, Exited, Stopped };
struct StagePolicy { std::string stage; double silenceSeconds = 60; };
class WorkerWatch {
public:
    WorkerWatch(double now, double hardDeadlineSeconds, std::vector<StagePolicy> stages);
    void enter(const std::string &stage, double now);   // stage change counts as activity
    void activity(double now);                           // meaningful worker progress
    void exited(double now, int code);
    void stop(double now);                               // user Stop
    Verdict poll(double now);                            // first terminal verdict wins
    Verdict verdict() const { return verdict_; }
    const std::string &stage() const { return stage_; }
    double lastActivity() const { return lastActivity_; }
    double elapsed(double now) const { return now - started_; }
    int exitCode() const { return exitCode_; }
    double terminalAt() const { return terminalAt_; }
private:
    double silenceFor(const std::string &stage) const;
    void settle(Verdict v, double now);
    double started_, deadline_, lastActivity_, terminalAt_ = -1; std::vector<StagePolicy> stages_;
    std::string stage_ = "prepare"; Verdict verdict_ = Verdict::Live; int exitCode_ = 0;
};
const char *verdictName(Verdict);
// B2: only an unexplained worker loss may earn one replacement worker.
bool retryableVerdict(Verdict);
struct RetryEvidence {
    Verdict verdict = Verdict::Live; bool cancelled = false, storageLost = false, invalidInput = false;
    std::string sourceClosure, engineBuild, commandsHash, predecessor;          // frozen at reservation
    std::string retrySourceClosure, retryEngineBuild, retryCommandsHash, retryPredecessor; // re-verified
    double remainingSeconds = 0, requiredSeconds = 0; int retriesUsed = 0, retriesAllowed = 1;
};
// Empty when one replacement is allowed, otherwise the explicit refusal.
std::string retryRefusal(const RetryEvidence &);

// -------------------------------------------------------- A2 signed search
struct Spec {
    Domain domain; double lo = 0, hi = 1, width = 0.001;
    Sense sense = Sense::Rising; int perRound = 1;
    std::string branch = "cold-0", specDigest;
    bool requireConvergence = true; int maxAttempts = 64, retriesPerProbe = 0;
};
// Empty when valid; otherwise the reason the search must not launch.
std::string validate(const Spec &);
struct Request { std::string probeId, attemptId; double parameter = 0; int attempt = 1; };
struct Sample {
    std::string attemptId, runId, branch, specDigest;
    double parameter = 0; Side side = Side::Unknown; std::string sideReason;
    bool convergenceKnown = false, converged = false;
};
struct Probe { std::string id; double parameter = 0; int round = 0; bool endpoint = false; std::optional<Sample> sample; };
struct Search {
    Spec spec; std::string state = "running", reason;
    double lo = 0, hi = 0; std::string loRun, hiRun;   // last supported bracket
    bool bracketed = false;                             // both endpoints usable and opposite
    std::vector<Probe> probes; AttemptLedger ledger; int round = 0;
    bool terminal() const { return state != "running"; }
    double width() const { return hi - lo; }
};
Search start(const Spec &);
// Reserve the next deterministic attempts. Endpoints first (both), then
// perRound interior points per round, each only after the previous round
// settled. A failed retryable attempt is re-issued under the same probe ID.
std::vector<Request> reserve(Search &);
// Returns the delivery class. Stale (unknown attempt) callbacks are ignored;
// an exact duplicate is ignored; anything else that conflicts stops the search.
Delivery record(Search &, const Sample &, double seconds = 0);
Delivery recordFailure(Search &, const std::string &attemptId, const std::string &reason, bool retryable, double seconds = 0);
void cancel(Search &);
void exhaust(Search &, const std::string &reason);   // e.g. total time budget

// ------------------------------------------------- A3 family span changes
// One accepted state of a family series: the engine extremes of the observed
// body along the search axis, in model units, with its continuity keys.
struct SpanState {
    std::string id, geometry, branch;   // accepted run/state ID and case keys
    bool solved = true;                 // false: failed solve, breaks continuity
    double min = std::numeric_limits<double>::quiet_NaN();
    double max = std::numeric_limits<double>::quiet_NaN();
    double span() const { return max - min; }
};
// Each threshold is enabled when set. Absolute is in model units; relative is
// a fraction of max(|previous span|, floor). Reaching a threshold flags it.
struct SpanThresholds {
    std::optional<double> absolute, relative;
    double floor = 0;                   // must be positive and finite
};
// Empty when valid; otherwise the reason the thresholds cannot be applied.
std::string validate(const SpanThresholds &);
// One comparison between consecutive states. Raw spans and the signed change
// are kept even when continuity breaks; flags are set only for a valid pair.
struct SpanStep {
    std::string fromId, toId;
    double previousSpan = std::numeric_limits<double>::quiet_NaN();
    double span = std::numeric_limits<double>::quiet_NaN();
    double change = std::numeric_limits<double>::quiet_NaN();          // span - previousSpan
    double relativeChange = std::numeric_limits<double>::quiet_NaN();  // |change| / max(|previousSpan|, floor)
    bool absoluteFlag = false, relativeFlag = false;
    std::string breakReason;            // non-empty: continuity broken, no flags
    bool flagged() const { return absoluteFlag || relativeFlag; }
};
// One step per consecutive pair, in series order. Returns no steps when the
// thresholds are invalid (check validate() first).
std::vector<SpanStep> spanSteps(const std::vector<SpanState> &, const SpanThresholds &);

// ------------------------------------------------ A4 predicted search window
// The last qualified bracket on a trace (a Search that ended "done").
struct QualifiedInterval {
    std::string caseKey, trace, branch, loRun, hiRun;
    double lo = std::numeric_limits<double>::quiet_NaN(), hi = std::numeric_limits<double>::quiet_NaN();
};
// Limits are the outer cold bracket of the family and must lie in the domain.
// The first window pads the previous interval by max(margin * width, minPad);
// each widening multiplies the pad by widenFactor on the side the event lies.
struct WindowPolicy {
    Domain domain; double lo = 0, hi = 1;
    double margin = 1, minPad = 0, widenFactor = 2; int maxWidenings = 2;
};
std::string validate(const WindowPolicy &);
enum class WindowStep { Cold, Predicted, Widened, Fallback, Accepted, Unresolved };
const char *windowStepName(WindowStep);
struct WindowDecision { WindowStep step; double lo, hi; std::string reason, sourceCase = {}; };
// One case on one trace. state: "search" (run a Search over [lo, hi]),
// "done" (qualified interval found) or "unresolved". cold is true once the
// window is the full outer bracket; a prediction never authorizes a warm state.
struct WindowPlan {
    WindowPolicy policy; std::string caseKey, trace, branch, state = "search";
    double lo = 0, hi = 0, pad = 0; int widenings = 0; bool cold = false;
    std::vector<WindowDecision> decisions;
};
// Predict from the previous qualified interval of the same trace and branch,
// else start cold over the outer bracket with the recorded reason.
WindowPlan planWindow(const WindowPolicy &, const std::string &caseKey, const std::string &trace, const std::string &branch,
                      const std::optional<QualifiedInterval> &previous);
// Decide after the Search over the current window terminated. A bracketed
// "done" search is accepted. Both endpoints on one side widen toward the event
// within the limits; anything else, or exhausted widening, falls back to a
// fresh cold search when coldAffordable, else the case stays unresolved.
void afterSearch(WindowPlan &, const Search &finished, bool coldAffordable);

// ------------------------------------------- A5 family schedule and records
// One geometry, an ordered angle list, and independent forward (ascending)
// and reverse (descending) traces. Each trace starts cold at its first angle.
enum class Trace { Forward, Reverse };
const char *traceName(Trace);
struct FamilySpec {
    std::string geometry, angleUnit = "deg"; std::vector<double> angles;
    bool forward = true, reverse = false;
};
std::string validate(const FamilySpec &);
// key is "<geometry>|<trace>|<angle>", stable regardless of completion order.
struct FamilyCase { std::string key, geometry; double angle = 0; Trace trace = Trace::Forward; int position = 0; bool coldStart = false; };
std::vector<FamilyCase> schedule(const FamilySpec &);
// One exported row: an interval, an unresolved case or a gap. Bounds stay NaN
// (empty in CSV) when no qualified interval exists; never a fabricated zero.
struct FamilyRow {
    std::string geometry; double angle = 0; std::string angleUnit = "deg", trace, branch, event, parameter, parameterUnit;
    double lo = std::numeric_limits<double>::quiet_NaN(), hi = std::numeric_limits<double>::quiet_NaN();
    std::string loRun, hiRun, status, reason; std::vector<std::string> attempts;
};
// RFC 4180 CSV with a fixed header; numbers at %.17g so reload is exact.
std::string familyCsv(const std::vector<FamilyRow> &);
// Empty error on success. Rejects a wrong header, ragged rows and bad numbers.
std::vector<FamilyRow> parseFamilyCsv(const std::string &text, std::string &error);
// Plot segments of one geometry and trace in trace order: runs of "done" rows
// on one branch. Any other row, or a branch change, breaks the segment.
std::vector<std::vector<FamilyRow>> familySegments(const std::vector<FamilyRow> &, const std::string &geometry, const std::string &trace);

// --------------------------------------------- A5 family run orchestration
// Runs the schedule one case at a time per trace (traces are independent and
// may run concurrently). Each case plans an A4 window (predicted from the last
// qualified interval of its own trace and branch, or cold), runs one Search per
// window and records every decision. Each trace starts on branch "cold-0"; a
// cold fallback opens branch "cold-<n>" on that trace. Rows keep schedule order.
// B3: an unresolved case stays a gap. The next case on its trace starts cold on
// a new branch, or, with stopOnFailure, the family ends there.
struct FamilyCaseState {
    FamilyCase scheduled; WindowPlan plan; bool inFlight = false;
    int searches = 0, probes = 0;                 // Search runs and probes charged, all windows
    std::vector<std::string> attempts;            // every attempt ID in launch order
    std::string loRun, hiRun, endReason;          // accepted bracket runs; reason for a non-done end
    std::string status = "pending";               // pending, done, unresolved, cancelled
};
struct FamilyRun {
    FamilySpec family; WindowPolicy window; bool predict = true;
    std::string event, parameter, parameterUnit;
    bool stopOnFailure = false;
    int firstBranch = 0; std::string parentCase;  // B3: explicit cold branch of an earlier family's gap
    std::vector<FamilyCaseState> cases; std::string state = "running", reason;
    bool terminal() const { return state != "running"; }
};
// One Search the caller must run: copy its template Spec and set lo, hi, branch.
struct FamilyJob { std::size_t index = 0; std::string caseKey, trace, branch; double lo = 0, hi = 0; bool cold = false; int search = 0; };
// Refuses (state "invalid", reason) an invalid schedule or window policy.
FamilyRun startFamily(const FamilySpec &, const WindowPolicy &, bool predict, const std::string &event,
                      const std::string &parameter, const std::string &parameterUnit);
// The next window per trace that is not already running, in schedule order.
std::vector<FamilyJob> readyJobs(FamilyRun &);
// Record a terminated Search for the job's case. coldAffordable is the
// caller's budget answer for a fallback; attempt references are
// "<searchRef>/<attemptId>" (default "s<search>"). Ignores a job not in flight.
void finishJob(FamilyRun &, const FamilyJob &, const Search &, bool coldAffordable, const std::string &searchRef = {});
// Record a job that could not run at all (launch refused); the case is unresolved.
void failJob(FamilyRun &, const FamilyJob &, const std::string &reason);
// Cancel or exhaust: every unfinished case keeps a row with this status and reason.
void stopFamily(FamilyRun &, const std::string &status, const std::string &reason);
// One row per scheduled case, in schedule order; gaps keep empty bounds.
std::vector<FamilyRow> familyRows(const FamilyRun &);

} // namespace Fluid::Limit
