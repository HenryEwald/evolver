#pragma once
#include "jobs.h"
#include "sessions.h"
#include "enginepool.h"
#include "toolregistry.h"
#include "../fluid/continuation.h"
namespace Mcp {
struct ExistenceAttempt { double v = 0; QString restore; int direction = 0, index = 0; bool seed = false; };
// outcome, results row, error; a nonempty error counts as solve_failed.
using ExistenceReply = std::function<void(Fluid::StepOutcome, QJsonObject, QString)>;
using ExistenceRunner = std::function<void(const ExistenceAttempt &, ExistenceReply)>;
struct ExistencePlan { Fluid::ContinuationSettings settings; QVector<int> directions; QVector<double> seeds; int maximum = 200; };
// The runner owns engine work and cleanup; the driver owns the branches.
void driveExistence(JobManager &, JobHandle &, ExistencePlan, ExistenceRunner,
                    std::function<void(QJsonObject, QString)> done);
// Only the family among FluidShapes, geometry overrides, runtime cc_theta on the host.
std::optional<Fluid::FluidDesign> existenceDesign(const Fluid::FluidDesign &, const QJsonObject &args, QString *why);
// args: design (JSON), family (FluidShape id), theta (degrees), geometry ({name: value}),
// v0 ([V*...] tried in order), v_min, v_max, step, min_step, directions ("both"|"up"|"down"),
// thresholds ({proximity, wall}), schedule ("fluid_solve"), normalized (bool: V* when report scales exist)
QJsonObject existenceSchema();
void findExistence(ToolRegistry &, SessionManager &, EnginePool &, JobManager &,
                   const QJsonObject &args, ToolContext, std::function<void(ToolResult)>);
}
