#pragma once
#include "toolregistry.h"
#include "../fluid/fluiddesign.h"
namespace Mcp {
struct SweepPlan {
    QStringList names; QVector<bool> runtime; QVector<QVector<double>> points;
    bool warm=false; QString command; int parallel=1; QJsonArray outputs;
};
bool closedColdSource(const Fluid::FluidDesign &,const SweepPlan &,int point,const QByteArray &model,const QString &commands);
std::optional<SweepPlan> planSweep(const Fluid::FluidDesign &,const QJsonObject &,int maximum,QString *error,const ToolContext &ctx={});
class SessionManager; class EnginePool; class JobManager;
void registerSweepTools(ToolRegistry &,SessionManager &,EnginePool &,JobManager &);
}
