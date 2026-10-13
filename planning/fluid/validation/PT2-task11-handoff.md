# P11 handoff: physics gate remains open

Resume [Task 11](../2026-10-11-propellant-tank-plan.md), not Task 12.
The original controller handoff is `.sdd/tank/task-11-root-handoff.md`;
the ignored ledger is `.sdd/tank/progress.md`. This document preserves the
important state outside that ignored directory.

The P11 production additions are the optional volume-matched Sphere cube
seed (`seedmesh.*`), disconnected planar obstacle profile selection
(`obstacleprofiles.*`), and one constraint per equal-thickness physical
coplanar union. D-193 records the concrete reasons. Independent production
source review found no defect. Existing SI template emission remains covered
by its frozen compatibility checks. Do not change `src/`, the engine bridge,
protocol v1, or the original `fe/vanetank.fe` to make these gates pass.

Eight V3 CLI runs have finished. The first two gates pass. The paired tank
gate fails: generated/reference/replay Bo0 and reference Bo0.3 exceeded
their 1800-second process limits; completed Bo0.3 observations fail
containment and reference centroid/energy bounds. See [PT2.txt](PT2.txt)
for compact numbers. A successful replay of completed rows cannot make an
incomplete or invalid physical model acceptable.

Keep the original acceptance bounds: sphere area relative .002, containment
minimum -1e-9, reference energy relative .005, centroid coordinate .01 RD,
replay relative 1e-12. The original and extended iteration settings and
failed attempts remain under `.sdd/tank/task-11/`. Never overwrite these
with a passing label. V3 uses four global refinements before loading,
ten-step fills/loads, a 40000-facet budget, and a 6000-step relaxation cap.

The current gate parser validates expected fill/Bond identities, convergence
and residuals, and compares every available matched row independently.
Missing later reference rows must not suppress earlier mismatches or replay
checks. Hash-verified V3 receipts are reusable after gate-only changes;
changes to the emitted model or commands require fresh CLI execution.

Diagnostic work stays under `.sdd/tank/task-11/diagnostics/`. Repeated `u`
operations in the V3 Bo0 fill-.5 tail switch hundreds of edges and raise
energy again every 20 steps. Investigate a common mesh-maintenance and final
relaxation schedule before increasing run time. Also distinguish the solver's
1e-8 constraint tolerance from the gate's stricter 1e-9 containment bound.
Generated and reference cube coordinates/oriented triangles agree, but edge
allocation/order and the volume-content formulation differ. Five short
preparation probes isolate the neutral centroid drift to `symmetric_content`:
default reference z=.1270054870, symmetric reference z=.1301367614,
generated z=.1301370430. Quadrature and edge relabelling have negligible
effects in that preparation. Four 120-second schedule probes time out;
pure-gradient/CG tails descend but do not converge. Their short preparations
are unequal, so they do not demonstrate a matched correction. Freeze changed settings before
executing both models; keep failed settings and observations.

The final production GUI SHA256 is
`AA54D1199D09C6D91B8F54CDD076821177780AF03A1C15DB87D0C0C78B34F5A8`.
The compact real-window checks in `planning/gui/validation/pt2-task11/`
belong to that binary: fluid-results 163/163 and design-interaction 110/110
at each Qt factor 1/1.5/2. [Captures](../../gui/validation/pt2-task11/captures/index.md)
have actual DPR 1.5/2.25/3. Physics and user checkpoint approval remain open.
Packaging and the full regression matrix belong to Task 17.

Build with the pinned Qt/MinGW kit in `build-21-gui`, and TDM-GCC in
`build-native`. Run the fast `fluidTankPhysicsGate` suite separately
from the opt-in real-CLI suite. To reparse the existing V3 evidence, set
`EVOLVER_TANK_PHYSICS_RUN=1`, `EVOLVER_TANK_PHYSICS_REUSE_LOGS=1`, and
`EVOLVER_TANK_PHYSICS_ROOT` to the repository, then run
`build-21-gui/gui/bin/evolver-gui-unit.exe fluidTankPhysics` from the root.
The expected result is currently a failing exit, with each failure reported.

The plan and hand reference were user-supplied untracked inputs when this
task started; do not stage them or unrelated `task-53` evidence. Keep raw CLI
transcripts and captures untracked. Update this handoff, the compact PT2
evidence and `planning/gui/STATUS.md` together when the gate state changes.
