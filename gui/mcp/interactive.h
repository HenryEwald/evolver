#pragma once
#include "toolregistry.h"
#include "../fluid/generator.h"
namespace Mcp {
class SessionManager;
ToolHandler interactiveGeneration(ToolHandler,SessionManager &,const QString &tool);
Fluid::GeneratedStudy toolStudy(const Fluid::FluidDesign &,const ToolContext &);
QString editPreparationKey(const Fluid::FluidDesign &,const QJsonObject &args);
}
