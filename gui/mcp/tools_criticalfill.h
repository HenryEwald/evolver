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
QJsonObject criticalFillSchema();
// Shared asynchronous entry point for the desktop panel and the MCP adapter.
void findCriticalFill(ToolRegistry &,SessionManager &,EnginePool &,JobManager &,
                      const QJsonObject &,ToolContext,ToolReply);
void registerCriticalFillTools(ToolRegistry &,SessionManager &,EnginePool &,JobManager &);
}
