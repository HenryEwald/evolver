#pragma once
// SE-FIT step 1a/1b: signed limit search for a geometric crossing
// (planning/gui/SE-FIT-PLAN.md A1, A2 signed-load path, B1, B2). One shared
// entry validates and freezes the spec for the desktop panel and MCP, and
// runs each probe as a cold private worker attempt; the live engine is never
// used. The search parameter is signed Bo (default), a positive gas volume or a
// design parameter marked runtime with a declared unit and legal domain.
#include "toolregistry.h"
#include "../fluid/limitsearch.h"
#include "../fluid/fluiddesign.h"
#include "../fluid/limitadapter.h"
#include "policy.h"
#include <QMap>
#include <QPair>
#include <optional>
namespace Mcp {
class JobManager; class JobHandle; class SessionManager; class EnginePool;

// The validated, frozen request. Every field is recorded in spec.json.
struct LimitSearchRequest {
    Fluid::FluidDesign design; QString gas, body, command, schedule, lengthUnit;
    // "signed_bond", "gas_volume" or "runtime_parameter". gasId is the feature
    // whose volume is varied; runtime is set only for a runtime parameter.
    QString parameter = "signed_bond", gasId;
    std::optional<Fluid::RuntimeParameter> runtime;
    bool gasVolume() const { return parameter == "gas_volume"; }
    int axis = 2; bool maximum = true; double plane = 0, tolerance = 0;
    double silenceSeconds = 600, hardSeconds = 3600;
    Fluid::Limit::Spec spec;
    QJsonObject frozen;   // canonical spec record; its SHA-256 is spec.specDigest
};
QJsonObject limitSearchSchema();
// Shared validation for the panel and MCP: domain, polarity, units, body,
// schedule, budgets and worker limits are checked before any engine starts.
std::optional<LimitSearchRequest> parseLimitSearch(const QJsonObject &, QString *why);

// One finished attempt. A failed attempt never carries a sample.
struct LimitProbeOutcome {
    bool completed = false; Fluid::Limit::Sample sample;
    QString failure; bool retryable = false; double seconds = 0;
    QJsonObject row;      // evidence row: run id, extremes, energy, mapping, stage
};
using LimitProbeRunner = std::function<void(const Fluid::Limit::Request &, std::function<void(LimitProbeOutcome)>)>;
// Drives the pure search: reserves deterministic attempts, delivers each
// outcome exactly once, ignores stale and repeated callbacks, lets Stop win
// over a pending retry and waits for every launched attempt before finishing.
using LimitProgress = std::function<void(QJsonArray, QJsonObject)>;
void driveLimitSearch(JobManager &, JobHandle &, Fluid::Limit::Search, LimitProbeRunner,
                      std::function<void(Fluid::Limit::Search, QJsonArray, QString)> done, LimitProgress recorded = {});
// Compact result shared by the job and its reload: ordered bounds, both run
// links only for a qualified pair, separate convergence fields, every attempt.
QJsonObject limitSearchResult(const Fluid::Limit::Search &, const QJsonArray &rows, const LimitSearchRequest &);

// SE-FIT A5 family job (planning/gui/SE-FIT-PLAN.md A4, A5): one geometry,
// an ordered orientation list and independent forward/reverse traces. Each
// case rotates the authored gravity direction (withOrientation) and runs one
// limit Search per A4 window through the same cold private-worker path.
struct LimitFamilyRequest {
    QJsonObject args;                 // limit_search_find arguments; bracket = outer family limits
    QJsonObject source;               // the arguments as given
    LimitSearchRequest first;         // parsed at the first angle (validation and units)
    Fluid::Limit::FamilySpec family; Fluid::Limit::WindowPolicy window; bool predict = true;
    int rotationAxis = 1; double totalSeconds = 3600;
    // A3: optional span-change flags (span_absolute, span_relative, span_floor).
    std::optional<Fluid::Limit::SpanThresholds> span;
    bool stopOnFailure = false;       // B3: on_failure stop; skip keeps gaps and continues
    int firstBranch = 0; QJsonObject parent;   // B3: explicit cold branch of a recorded gap
    QJsonObject frozen; QString digest;
};
// A3: the accepted lower run's extremes on the search axis, keyed by run ID.
using LimitSpanExtents = QMap<QString, QPair<double, double>>;
// Reads min/max on the axis (0..2) from the probe row with this run ID.
std::optional<QPair<double, double>> limitRowExtent(const QJsonArray &rows, const QString &runId, int axis);
QJsonObject limitFamilySchema();
std::optional<LimitFamilyRequest> parseLimitFamily(const QJsonObject &, QString *why);
// The window search of one case: oriented design, window bracket, trace branch.
std::optional<LimitSearchRequest> familyCaseRequest(const LimitFamilyRequest &, const Fluid::Limit::FamilyJob &, double angle, QString *why);
// Runs one window Search and reports it with a stable reference (search run
// ID). A non-empty failure means the Search could not run or publish; the
// case is then unresolved with that reason.
using LimitWindowDone = std::function<void(Fluid::Limit::Search, QString searchRef, QString failure)>;
using LimitWindowRunner = std::function<void(const Fluid::Limit::FamilyJob &, const LimitSearchRequest &, LimitWindowDone)>;
// Runs ready windows one at a time until the family ends. affordable() answers
// "may another search start" (total time); Stop on the job cancels the family
// and the case in flight keeps its own cancelled Search. Each callback is
// accepted once; done runs once after the last search returned.
void driveLimitFamily(JobManager &, JobHandle &, Fluid::Limit::FamilyRun, const LimitFamilyRequest &, LimitWindowRunner,
                      std::function<bool()> affordable, std::function<void(Fluid::Limit::FamilyRun)> done);
// The searched event in words, "Gas max z rising through 0.8 L0 +/- 0.0001",
// from the frozen spec. family.csv records it after "geometric_crossing: ", so
// a row still names its plane and sense without the JSON record.
QString limitFamilyEvent(const LimitFamilyRequest &);
Fluid::Limit::FamilyRun startLimitFamily(const LimitFamilyRequest &);
// Ordered rows (one per scheduled case, gaps keep empty bounds), every window
// decision and attempt reference, the frozen family spec and its digest.
// With extents, done rows carry their lower-run span and, when thresholds
// are set, the A3 span step from the previous case on the same trace.
QJsonObject limitFamilyResult(const Fluid::Limit::FamilyRun &, const LimitFamilyRequest &, const LimitSpanExtents &extents = {});

// Screen 04: the budget answer shared by limit_family_find and the panel.
// Empty when the family may start; otherwise the reason (the tool replies over_budget).
QString limitFamilyBudgetRefusal(const LimitFamilyRequest &, const Budget &, double usedSeconds);
// Screen 04 preview: what Run family would schedule (independent trace
// positions and cold starts) or the refusal shown before any engine starts.
struct LimitFamilyPreview { bool ok = false; QString refusal; int positions = 0, coldStarts = 0, forward = 0, reverse = 0; QString digest; };
LimitFamilyPreview previewLimitFamily(const QJsonObject &args, const Budget &, double usedSeconds);

// B3: the family that reruns a recorded gap, and the unfinished cases after it
// on its trace, cold on a new branch. Empty with the reason when the record,
// its request or its digest does not allow it.
std::optional<LimitFamilyRequest> branchedLimitFamily(const QJsonObject &request, const QJsonObject &record, const QString &caseKey, QString *why);
void branchLimitFamily(SessionManager &, EnginePool &, JobManager &, const QString &familyId, const QString &caseKey, ToolContext, ToolReply);
void findLimitFamily(ToolRegistry &, SessionManager &, EnginePool &, JobManager &, const QJsonObject &, ToolContext, ToolReply);
void findLimitSearch(ToolRegistry &, SessionManager &, EnginePool &, JobManager &, const QJsonObject &, ToolContext, ToolReply, LimitProgress progress = {});
void registerLimitSearchTools(ToolRegistry &, SessionManager &, EnginePool &, JobManager &);
}
