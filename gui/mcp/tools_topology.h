#pragma once
#include "toolregistry.h"
#include "../fluid/topology.h"
namespace Fluid { class FluidDesign; }
namespace Mcp {
class Workspace; class SessionManager;
using TopologyReply=std::function<void(Fluid::TopologyInput,QString)>;
// Asynchronous boundary-consistent acquisition. gas is a feature ID/name (or
// empty for the only gas). Coordinates and barriers are in engine model units.
void acquireTopologyInput(Workspace &,const Fluid::FluidDesign &,const QString &gas,
                          int voxels,ToolContext,TopologyReply,int timeoutMs=8000);
void registerTopologyTools(ToolRegistry &,SessionManager &);
}
