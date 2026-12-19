#pragma once
// SE-FIT step 1a/1b: signed limit search for a geometric crossing
// (planning/gui/SE-FIT-PLAN.md A1, A2 signed-load path, B1, B2). One shared
// entry validates and freezes the spec for the desktop panel and MCP, and
// runs each probe as a cold private worker attempt; the live engine is never
// used. Volume and general runtime-parameter adapters are separate A2 work.
#include "toolregistry.h"
#include "../fluid/limitsearch.h"
#include "../fluid/fluiddesign.h"
namespace Mcp {
class JobManager; class JobHandle; class SessionManager; class EnginePool;

// The validated, frozen request. Every field is recorded in spec.json.
struct LimitSearchRequest {
    Fluid::FluidDesign design; QString gas, body, command, schedule, lengthUnit;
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

void findLimitSearch(ToolRegistry &, SessionManager &, EnginePool &, JobManager &, const QJsonObject &, ToolContext, ToolReply, LimitProgress progress = {});
void registerLimitSearchTools(ToolRegistry &, SessionManager &, EnginePool &, JobManager &);
}
