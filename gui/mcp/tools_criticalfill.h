#pragma once
#include "toolregistry.h"
#include "../fluid/criticalfill.h"
namespace Mcp {
class JobManager; class JobHandle; class SessionManager; class EnginePool;
using FillProbeRunner=std::function<void(double,int,std::function<void(QJsonObject,QString)>)>;
// The runner owns engine work/cleanup; the driver never fabricates a probe.
void driveCriticalFill(JobManager &,JobHandle &,Fluid::CriticalFillPlan,int maximum,
                       FillProbeRunner,std::function<void(Fluid::CriticalFillPlan,QJsonArray,QString)>);
// Certifies only the named generated schedule criterion, not mesh convergence.
std::optional<bool> criticalFillConvergence(const QJsonObject &state,const Fluid::FluidDesign &,const QString &schedule);
// FIX-184: a recorded probe is certified by a conjugate-gradient continuation, because a slow
// slide changes the energy by less than the tolerance in every plain step. None leaves the
// published evidence as it was (custom schedule, own flag, gap energy); Winding has no test.
enum class SettleCheck { None, Continue, Winding };
SettleCheck settleCheck(const Fluid::GeneratedStudy &,const Fluid::FluidDesign &,const QString &schedule);
// The commands to run after the schedule, each line short enough for the CLI; empty unless Continue.
QString settleCommand(const Fluid::GeneratedStudy &,const Fluid::FluidDesign &,const QString &schedule);
std::optional<bool> probeConvergence(const QJsonObject &state,const Fluid::GeneratedStudy &,const Fluid::FluidDesign &,const QString &schedule);
QString probeCriterion(const Fluid::GeneratedStudy &,const Fluid::FluidDesign &,const QString &schedule);
QJsonObject criticalFillSchema();
// S4 (D-239): the first answer to a critical-fill request. Refused starts
// nothing; Queued names the started job. On an interactive host the design
// is generated on a thread first, so the answer may arrive after the call
// returns, on the GUI thread. The continuation owns what it captures: a
// caller guards its own lifetime (QPointer) and never captures a stack frame.
struct CriticalFillStart {
    enum Kind { Refused, Queued };
    Kind kind=Refused; ToolResult result; QString job;
};
void startCriticalFill(ToolRegistry &,SessionManager &,EnginePool &,JobManager &,
                       const QJsonObject &,ToolContext,std::function<void(CriticalFillStart)>);
// The MCP adapter: passes the typed start's result to its reply unchanged.
void findCriticalFill(ToolRegistry &,SessionManager &,EnginePool &,JobManager &,
                      const QJsonObject &,ToolContext,ToolReply);
void registerCriticalFillTools(ToolRegistry &,SessionManager &,EnginePool &,JobManager &);
}
