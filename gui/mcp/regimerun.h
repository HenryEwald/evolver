#pragma once
#include "existence.h"
#include "../fluid/regime.h"
namespace Mcp {
struct RegimeJob { QString geometry, family; double theta = 0; QVector<double> seeds; bool split = false; };
struct RegimeOutcome { QVector<Fluid::RegimePoint> points; QVector<Fluid::RegimeBoundary> boundaries; QJsonArray failures; bool complete = true; int finished = 0; };
// geometry values x families x angles, in that order.
QVector<RegimeJob> regimeJobs(const Fluid::RegimeSettings &, QString *why);
double regimeEstimate(const Fluid::RegimeSettings &, int jobs, QString *why);
// One finished existence job into table rows. Accepted points only.
void addExistenceResult(const RegimeJob &, const QJsonObject &result, RegimeOutcome *);
// (current V*, accepted points). The job message reads "<label> V* <v> points <n>"
// while a job runs and "<label> done points <p> boundaries <b>" when it ends,
// with <label> = "<geometry> <family> theta <t>" (Fluid::regimeProgressUpdate).
using RegimeProgress = std::function<void(double,int)>;
using RegimeStep = std::function<std::function<void()>(const RegimeJob &, RegimeProgress, std::function<void(QJsonObject, QString)>)>;
// partial (D-243): called with the outcome so far each time a job ends, before the next starts.
void driveRegimeMap(JobManager &, JobHandle &, QVector<RegimeJob>, int engines, RegimeStep, std::function<void(RegimeOutcome)>,
                   std::function<void(const RegimeOutcome &)> partial = {});
bool writeRegimeExistence(SessionManager &, const QString &folder, const Fluid::FluidDesign &, const Fluid::RegimeSettings &, const RegimeOutcome &, QString *why);
// Adds derived branches and writes the winners; no engine runs.
bool regimeEnergyStage(SessionManager &, const QString &folder, const Fluid::FluidDesign &, const Fluid::RegimeSettings &, QJsonObject *summary, QString *why);
QJsonObject regimeSummary(const QVector<Fluid::RegimePoint> &, const QVector<Fluid::RegimeBoundary> &, const QString &folder, const QStringList &tables);
QJsonObject regimeMapSchema();
// args: design (JSON); settings (RegimeSettings JSON, default the design's regime block);
// engines (default the budget's); output (project-relative folder, default runs/regime-<time>);
// existence (finished existence folder, for the energy stage)
void runRegimeMap(ToolRegistry &, SessionManager &, EnginePool &, JobManager &,
                  const QJsonObject &args, ToolContext, std::function<void(ToolResult)>);
// S4 (D-239): the first answer to a regime-map request, returned before the
// call ends. Refused and NeedsConfirmation start nothing; Queued names the
// started existence job; Completed is a finished energy stage (no engine runs).
// runRegimeMap passes `result` to its reply unchanged.
struct RegimeStart {
    enum Kind { Refused, NeedsConfirmation, Queued, Completed };
    Kind kind = Refused; ToolResult result; QString job;
};
RegimeStart startRegimeMap(ToolRegistry &, SessionManager &, EnginePool &, JobManager &,
                           const QJsonObject &args, ToolContext);
}
