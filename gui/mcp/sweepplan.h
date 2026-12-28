#pragma once
#include "toolregistry.h"
#include "../fluid/fluiddesign.h"
namespace Mcp {
struct SweepPlan {
    QStringList names; QVector<bool> runtime; QVector<QVector<double>> points;
    bool warm=false; QString command; int parallel=0; // most cases at once, 0 when not given
    QJsonArray outputs;
    // One label per case. A warm chain ends where the trace changes.
    QStringList traces; bool skip=false;
    // Set for an explicit cold branch: the failed sweep and case it continues.
    QString branch="cold-0"; QJsonObject parent;
    bool labelled() const { return traces.contains("reverse") || !parent.isEmpty(); }
};
bool sweepContinues(const SweepPlan &,int point); // starts from the solved case before it
QVector<int> sweepChains(const SweepPlan &); // first case of each chain that can run on its own
int sweepLanes(int requested,int chains,int freeEngines,double balance); // cases to run at once
// -pN of one case: the processors shared among the engines that run, at most 8 (D-296).
int sweepThreads(int processors,int engines);
bool closedColdSource(const Fluid::FluidDesign &,const SweepPlan &,int point,const QByteArray &model,const QString &commands);
std::optional<SweepPlan> planSweep(const Fluid::FluidDesign &,const QJsonObject &,int maximum,QString *error,const ToolContext &ctx={});
class SessionManager; class EnginePool; class JobManager;
// Reruns a failed case, and the rest of its warm trace, from a cold start.
void branchSweep(ToolRegistry &,SessionManager &,EnginePool &,JobManager &,const QString &sweepId,int point,ToolContext,ToolReply);
void registerSweepTools(ToolRegistry &,SessionManager &,EnginePool &,JobManager &);
}
