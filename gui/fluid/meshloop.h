#pragma once
// SE-FIT C3 (planning/gui/SE-FIT-PLAN.md): the coupled mesh loop. One cycle
// relaxes, measures both tests of C1 on that final state and then either stops
// or changes the mesh once (cleanup of C2, or one uniform refinement). A change
// withdraws every earlier result, so a run ends only on a relaxed measurement.
// This file holds the bounds and the decision; the case is in gui/mcp/meshloop.cpp.
//
// Outcomes: "complete" needs both tests on the same final state. "incomplete"
// names what ended the run: oscillation, facet_cap, iteration_budget,
// cycle_budget, time_budget or energy. Stop is "cancelled".
#include "meshcleanup.h"
#include "meshtarget.h"

namespace Fluid {
struct LoopLimits {
    int cycles = 6;          // relaxations with a measurement
    int steps = 5000;        // g steps over the whole run
    int cleanups = 0;        // cleanup passes; 0: no cleanup
    int trials = 20;         // trials in one cleanup pass
    QString problem(const MeshTarget &, const CleanupRule &) const;   // empty when valid; growth is bounded by the facet cap
};
struct LoopState {
    int cycle = 0, stepsUsed = 0, cleanupsUsed = 0;
    int defects = 0;                   // short edges and poor triangles; 0 without cleanup
    bool cleanedLast = false;          // the last change was a cleanup
    bool cleanupSpent = false;         // cleanup changed nothing on this mesh
    bool alternating = false;          // the energy switches between two values
    int period = 0;                    // cycles back to the same relaxed mesh; 0: new
};
enum class LoopAction { Stop, Clean, Refine };
struct LoopDecision { LoopAction action = LoopAction::Stop; QString outcome, cause, reason; };
LoopDecision decideMeshLoop(const MeshTarget &, const MeshMeasure &, const MeshVerdict &, const LoopLimits &, const LoopState &);

// Relaxes with single steps until |energy change| <= tolerance, the limit, or
// kAlternations successive steps that return to the energy of two steps before
// while each step still changes it by more than the tolerance. Then lists C1's
// measurement and, when given, C2's whole mesh, all from the same final state.
constexpr int kAlternations = 10;
QString meshLoopCommand(const QString &wallCondition, double tolerance, int maxSteps, const CleanModel *clean);
struct LoopReading { MeshMeasure measure; double energy = NAN; bool alternating = false; std::optional<CleanMesh> mesh; };
std::optional<LoopReading> parseMeshLoop(const QString &text, const CleanModel *clean, QString *why);
// The same connectivity, with every vertex within 1e-3 of the longest free edge
// and the energy within 10 tolerances or 1e-6 of its value. Element order, not
// numbers, is compared, because a restored checkpoint is renumbered.
bool sameRelaxedMesh(const CleanMesh &, const CleanMesh &, double longestEdge, double tolerance);
}
