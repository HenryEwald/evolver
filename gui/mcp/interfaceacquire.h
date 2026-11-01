#pragma once
#include "workspace.h"
#include "../fluid/interface.h"
#include "../fluid/generator.h"
namespace Mcp {
using InterfaceReply = std::function<void(Fluid::InterfaceInput, QString why)>;
// Pages the facets of the body that `feature` generated, then its vertices,
// at the current generation and revision; coordinates are model units, and
// the profile is the host prism scaled by 1/L0. Fails (why) when the state
// moves, the body is missing, cancellation is requested, or timeoutMs passes.
void acquireInterface(Workspace &, const Fluid::FluidDesign &, const Fluid::GeneratedStudy &,
                      const Fluid::Id &feature, std::function<bool()> cancelled,
                      InterfaceReply, int timeoutMs = 8000);
}