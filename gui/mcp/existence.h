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
struct ExistencePlan { Fluid::ContinuationSettings settings; QVector<int> directions; QVector<double> seeds; int maximum = 200; std::function<void(double,int)> progress; };
// The runner owns engine work and cleanup; the driver owns the branches.
void driveExistence(JobManager &, JobHandle &, ExistencePlan, ExistenceRunner,
                    std::function<void(QJsonObject, QString)> done);
// R-67: points after the seed are solved cold; the warm source is the state the
// branch continues from, used only to check that the cold solve stayed on it.
QString existenceWarmSource(const ExistenceAttempt &, const QString &lastDump);
bool existenceKeepCold(const QString &warmSignature, const QString &coldSignature);
// F-S2B: on one branch dE/dV is the body pressure, so a cold solve that stayed on
// the warm source's branch has E - E_w close to the trapezoid (P_w + P)/2 (V - V_w).
// The residual, and whether it is within a quarter of that predicted change; a
// residual above it means the cold solve landed on another state with the same
// signature. Non-finite values (no record, no pressure) keep the cold solve.
double existenceEnergyResidual(double vWarm, double eWarm, double pWarm, double v, double e, double p);
bool existenceEnergyContinuous(double vWarm, double eWarm, double pWarm, double v, double e, double p);
// Why a cold point reruns warm: "signature", "energy", "terminal:<cause>" (a cold
// point may end the branch only after the warm relax agrees), or empty to keep it.
QString existenceFallbackReason(bool sameSignature, bool continuous, const QString &terminalCause);
class RunStore;
bool freezeExistenceWarmStart(RunStore &,const QString &run,const QString &source,const QString &coldCommands,QString *why);
// Only the family among FluidShapes, geometry overrides, runtime cc_theta on the host.
std::optional<Fluid::FluidDesign> existenceDesign(const Fluid::FluidDesign &, const QJsonObject &args, QString *why);
// args: design (JSON), family (FluidShape id), theta (degrees), geometry ({name: value}),
// v0 ([V*...] tried in order), v_min, v_max, step, min_step, directions ("both"|"up"|"down"),
// thresholds ({proximity, wall}), schedule ("fluid_solve"), normalized (bool: V* when report scales exist)
QJsonObject existenceSchema();
struct ExistenceJob { Fluid::FluidDesign design; ExistencePlan plan; QJsonObject spec; QString schedule = "fluid_solve"; Fluid::Id family; double proximity = 0.5, wall = 0.25; bool normalized = false, split = false; QStringList disabledEvents; QByteArray seedDatafile; };
// One family at one angle on its own pooled engine, under a job the caller owns.
// The full result, rows included, reaches done; the return value cancels the engine.
std::function<void()> runExistenceJob(ToolRegistry &, SessionManager &, EnginePool &, JobManager &, JobHandle &,
                                      ExistenceJob, ToolContext, std::function<void(QJsonObject, QString)> done);
void findExistence(ToolRegistry &, SessionManager &, EnginePool &, JobManager &,
                   const QJsonObject &args, ToolContext, std::function<void(ToolResult)>);
}
