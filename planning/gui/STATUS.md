# Integrated GUI implementation status

Updated: 2026-10-11

## Current state

**Redesign: R7 approved; final branch check remains pending.**
The requested D-179 interaction additions are implemented: finished sketch
curves in the 3D viewport, direct planar solid-face sketch picking, and draggable
Extrude, Revolve and primitive dimension arrows. Current pinned units pass
92 suites/2904 checks; all nine affected real-window routes pass 1545/1545
checks with no retries. See [interaction evidence](validation/design-interaction/checks.txt)
and [captures](validation/design-interaction/captures/index.md).
The new route passes 110/110 at each requested factor 1/1.5/2; the matching
185-file package passes all manifest hashes and its 22/22 staged runtime gate.
Installer lifecycle checks remain NOT RUN because the existing-installation
guard stops the selftest before it changes the user's installation.
The current inventory has 114 routes; the full matrix has not been rerun after
these additions. Final R7 branch/release acceptance remains pending.

The approved R7 checkpoint's earlier pinned Windows binaries passed the exhaustive 113-route matrix:
113 PASS, 13538/13538 checks, every actual GUI exit 0, no FAIL/KNOWN/null
exits or retries. Original verified focus 27 plus fresh resumed complement 86
form the exact disjoint inventory; the interrupted complement is retained
as non-acceptance evidence. Final units pass 90 suites/2805 checks; protocol,
nine exact native numerical fixtures, native CLI smoke and coverage pass.
The latest staged package matches all 185 payload hashes and passes 22/22
real-window developer-machine checks. Install/uninstall and clean-machine
gates were NOT RUN because the user's per-user installation remains present.
See [R7 checkpoint evidence](../fluid/validation/R7.txt).

[Native R4-R6 capture packet](../fluid/validation/R7-captures/index.md) includes
unchanged originals and labelled composited counterparts at requested factors
1/1.5/2, actual DPR 1.5/2.25/3 on this Windows 150-percent display. DPR 1 was
NOT RUN. R6 shows actual Front, expanded Properties, pre-Apply authoring;
its status bar belongs to the previously applied engine model. Post-Solve
state/replay supplies results; capped catenoid/Constraint solves are unconverged.
R7 checkpoint and capture approval is recorded by the user's 2026-10-11 request.
Standard design-layout checks establish
window budgets independently of expanded role forms.

D-178 remains binding: Boundary and Auto/Level-set spline walls are experimental
and unaccepted; failed physics gates were not rerun or tuned. The pinned
Constraint comparison is already recorded and cited. The verifier owner-shutdown
correction is validated, but the original heap-corrupting writer is unidentified.
The old RawCopies 1/222 aggregate audit issue and Fillet extra-Tab/spec 6.8
sequence discrepancy remain deferred for final branch review. Earlier failed
attempts and the interrupted packet remain labelled and byte-preserved.
No release acceptance, merge, push or publishing is claimed. Next: review the
D-179 additions, then run the final R7 branch check on the resulting binary.

**Redesign history: R3 completed and approved.**
The Design workspace redesign (D-174,
[spec](../fluid/2026-10-06-design-workspace-redesign-design.md)) runs on
branch `design-redesign` in phases R1-R7. R1 added the ribbon, Browser overlay,
docks and Design launch; R2 added sketching on real input. R2 was approved
with the origin grid and viewport plane-picking change, now implemented.
R3 (Tasks 24-31) makes .fe datafiles the Design document: editable source,
locked generated blocks, synchronized viewport selection, Unlink, and explicit
saved-document Apply. Final evidence passes design-datafile 66/66,
design-layout 84/84 (scale 1.5 and 2 children) and design-start 10/10.
GUI and fresh CLI g 5 energies are both 5.1564315268777401, relative difference
0 at tolerance 1e-12. The captures in
`planning/fluid/validation/R3-captures/` await user review. After approval,
write the R4 plan in a new session. The full route batch, numerical comparison
and package rebuild run in R7 (RD-20). Details in
[R3 evidence](../fluid/validation/R3.txt), [R2 evidence](../fluid/validation/R2.txt)
and [R1 evidence](../fluid/validation/R1.txt).

**Post-release plans (D-142, D-143) complete.** The
[viewport design](../viewport/2026-10-04-modeling-viewport-design.md) and
[fluid modeler design](../fluid/2026-10-04-fluid-modeler-design.md) have
implementation plans beside them; sessions run in the order of
[MODELING_IMPLEMENTATION_PROMPTS.md](../../MODELING_IMPLEMENTATION_PROMPTS.md),
with per-phase summaries in `planning/viewport/validation/` and
`planning/fluid/validation/`. **Last completed: FM7. The viewport (VP1-VP7) and fluid modeler (FM1-FM7) plans are complete; no planned phase remains.**
FM7 adds twelve fluid templates authored through the Design workspace, a New
design from template chooser, the fluid-templates route (237/237: every
template generates, validates, solves and replays in the CLI to 1e-12;
template 9 matches fe/tankex.fe within 0.419 percent under one schedule,
D-173), the user guide fluid chapters, and the locally rebuilt package with
Qt6Svg (installer SHA-256 24d83846...e04e62a, selftest 17/17 in ASCII and
Unicode paths). The 107-route batch has zero FAIL with three recorded
retries; 913/913 unit checks, 24-numerical 9/9, protocol tests and the CLI
smoke pass. Details in [FM7 evidence](../fluid/validation/FM7.txt).
VP7 documents the viewport plan in gui/README.md, the user guide, CLAUDE.md and
gui/AGENTS.md. The full 106-route batch has zero FAIL and no retries; 833/833
unit checks, 24-numerical (9/9 at 17 digits), protocol ctest, mock and
real-engine tests and the CLI smoke pass. The package rebuild is deferred to
FM7. Details in [VP7 evidence](../viewport/validation/VP7.txt).
FM6 adds explicit generated reports, physical Results with units and CSV, wall
offsets, virtual work and stability through the shared dispatcher. All 833
checks across 42 unit suites pass; the real-window Results route passes 110/110
isolated and in the full 106-route batch, which has zero FAIL and no retries.
Contact-angle error is 0.566 degrees; area, pendant/inclined force, bridge force
and virtual-work errors are 0.1332%, 0.2549%/0.8672%, 0.02365% and 0.001116%,
respectively. The bridges at 0.8/1.2 pi r report Stable/Unstable. D-170 requires
an explicit restart without -p for Fluid stability because threaded CLI
Hessians produce a spurious negative mode. Initial failures, every number,
builds and CSV evidence are retained in [FM6 evidence](../fluid/validation/FM6.txt).
No engine or protocol change; the package refresh belongs to VP7.

VP6 replaces the fixture Model tree with a live tree built only from published
state (updated in place, sends nothing; double-click and item menus open the
owning panel), adds viewport context menus that pick like a left click and call
the Mesh, Model and Selection panels' own functions and refusals, and adds hover
pre-highlight through the same `pickAt` with a 400 ms tooltip. All 813 checks
across 39 unit suites pass; the real-window model-tree route passes 60/60
isolated and 61/61 in the full 105-route batch, which has zero FAIL (one
debugger retry, the VP3 intermittent, kept). Hover `pickAt` median on the
98304-facet fixture is 5.305 ms isolated and 6.187 ms in the batch (budget 8 ms),
so no bucket grid was added. No engine, bridge or protocol change; the package
refresh is left to VP7. Details in [VP6 evidence](../viewport/validation/VP6.txt).
FM5 adds typed sketches, an in-house analytic-Jacobian LM solver with rank and
freedom status, closed profiles and holes, exact extrude/revolve surfaces and
volumes, and the Sketch workspace with snapping, constraints, dimensions and
Design Undo. All 788 checks across 38 unit suites pass; the real-window sketch
route passes 78/78 and the full 104-route batch has zero FAIL and no retries.
The extruded drop relaxes to the spherical-cap reference within 0.001888 percent
(the gate is 0.5 percent), with exact agreement from an independent engine and
fresh CLI at tolerance 1e-12. The fresh native build and CLI smoke pass; engine
code and protocol are unchanged. D-166 preserves FM3 declared-line documents.
The matching package has 184/184 verified hashes, passes 22/22 installed GUI
checks and 14/14 install/uninstall checks on this developer machine; the Chinese
install path retains the documented ANSI CLI limitation; the Latin Unicode
path passes 17/17 checks including packaged CLI energy and manual lookup. Initial failures and
final checks, changed files and package provenance are in
[FM5 evidence](../fluid/validation/FM5.txt). The next task is VP6.

VP5 adds registry and toolbar icons, the shared-action viewport HUD, System/Dark/
Light preferences, icon dock captions, short tab labels with full-title tooltips,
and engine/status chips with an immediate execution indicator. The real-window
chrome route passes 193/193; layout at scales 1/1.5/2 has zero elided tabs,
and usability passes 68/68. All 709 unit checks and the full 103-route batch
pass, zero FAIL and no retries. Studio orbit measures 74.019/77.266 FPS on the
6144/98304-facet fixtures; state publication median is 9.41 ms. The matching
package has 184/184 verified hashes and passes 22/22 staged GUI checks.
Install/uninstall remains blocked by the existing per-user installation, which
was preserved. Initial registry and busy-indicator failures, packaging warnings,
measurements, changed files and hashes are retained in
[VP5 evidence](../viewport/validation/VP5.txt). No engine or protocol change.
FM4 implements tank fill, fully wetted corner constants, shared and nested
fluid interfaces, pair tensions, and fixed-volume/ideal-gas bubbles. Shared
interfaces reuse one mesh; reversed methods use explicit negated twins.
All 709 unit checks and the real-window multiphase route (71/71) pass. Tank
energy/pressure/height errors are 0.01346/0.00532/0.05091 percent; bubble
pressure errors are 0.01047/0.06165 percent. All 432 double-bubble angles are
119.424-120.790 degrees, its pressure/radius error is 0.01209 percent, and
three-phase wall residual is zero. The full 102-route batch has zero FAIL
and no retries. The matching package has 184/184 staged hashes and passes
22/22 GUI checks; install/uninstall is blocked by the preserved per-user
installation. Parser, solver, mesh and first-batch failures, stopping
tolerances, every gate number and package hashes are recorded in
[FM4 evidence](../fluid/validation/FM4.txt). No engine or sketch change.
VP4 Section plane is implemented: the View/HUD controls select an unused engine
plane, preview with fragment discards, and commit through Shell::dispatch.
All 672 unit checks and the real-window section route (48/48) pass, including
byte-identical snapshots and SHA-256 equality with an independent engine.
The full 101-route batch has zero FAIL and no retries. Studio orbit measures
213.959 FPS at 6144 facets and 303.830 FPS on the 98304-facet fixture (69904
published facets); state publication median is 12.38 ms. The matching package
has 184/184 staged hashes and passes 22/22 GUI checks. Install/uninstall remains
blocked by the existing per-user installation, which was preserved. Earlier
failures, the default occupied engine X plane, and all evidence are recorded in
[VP4 evidence](../viewport/validation/VP4.txt).
The VP3 affected routes pass: acceptance 48/48, usability 68/68, visual styles
115/115 and navigation 142/142. Constraint segments come from the engine;
Legacy probes remain unchanged. Final state arrival is 24.89 ms, below the
25.30 ms gate, and the kept-text gesture is 60.8 ms, below 100 ms. See
[VP3 closure evidence](../viewport/validation/VP3-closure.txt).
FM3 curved fields, pinned curves, Study and ghost walls are implemented.
All 658 unit checks pass; the strengthened native physics route passes
170/170, including actual gravity-rotation convergence. The final 100-route
matrix has no FAIL or retries. The matching package passes 22/22 GUI and
14/14 install/uninstall pre-checks, with all 184 installed hashes matching.
Earlier failures and the column example's missing density correction are recorded in
[FM3 evidence](../fluid/validation/FM3.txt). The developer-machine pre-check
does not replace D-140's clean-machine acceptance; the Unicode CLI limitation
remains explicit.
FM2 Design workspace passes 520 unit checks and the real-window Design gate
(56/56), including byte-identical Undo/Redo and `.evfd` round trips and unchanged
History. The final 98-route matrix has no FAIL, with one isolated element-reports
retry after an abnormal exit; the original attempt is preserved. Design commands,
camera and Undo stay GUI-local. The matching package passes 22/22 and all 184
payload hashes match; install/uninstall remains blocked by the existing install.
See [FM2 evidence](../fluid/validation/FM2.txt).
VP2 navigation and orientation pass 494 unit checks and the real-window
navigation gate (141/141). The final 97-route matrix passes with one isolated
acceptance retry; original failures are preserved. Orbit measures 240.393 FPS
at 6144 facets and 128.302 FPS on the 98304-facet model (69904 published display
facets). Isolated state arrival is 25.04 ms, +8.87 percent against phase 22.
The matching package passes 22/22 and all 184 payload hashes match; the
install/uninstall pre-check remains blocked by the existing per-user install.
See [VP2 evidence](../viewport/validation/VP2.txt).
FM1 document, fields, primitive mesher and planar-wall generator pass 145 unit
checks and the real-window fluid-core gate (102/102). Plane integrals meet
1e-9, both sessile and mound comparisons meet 0.5 percent, and all four CLI
replays agree exactly at 1e-12. The full 96-route batch passes with one
isolated performance retry; its first failure is preserved. See
[FM1 evidence](../fluid/validation/FM1.txt), including the fluid-library source
audit and the blocked existing-install package pre-check.
VP1 foundations pass the unit, Legacy presentation and full regression gates;
see [VP1 evidence](../viewport/validation/VP1.txt). The final 95-route batch
passes with two isolated retries; original failures are preserved.

**Phase 24 audit is complete for the selected release matrix.** Cards
[24a](sessions/24a.md) and [24b](sessions/24b.md) are closed: the legacy
Windows verbose heap traversal and heavy console insertion are fixed.
Three isolated native Qt/NVIDIA runs pass output-settings 197/197 and
usability 68/68; output gaps are 71.91/73.25/65.09 ms (target under 100).
The [final 94-route matrix](validation/24-native/regressions-complete.txt)
passes every route without retries or expected failures. Original failed
attempts remain archived. No additional scope reduction is approved.

Nine fresh p1 CLI/bridge numerical fixtures match exactly at 17 digits,
including every ambient coordinate and zero consistency counts. Protocol,
CTest 2/2, CLI smoke and V01 1277/1277 pass. The offline guide and
terminal reference are written and included by the package staging script.
The round-trip verifier now accounts for preserved CRLF, and a measured
new-block separator defect is fixed in the program patcher; LF and CRLF
validation and final affected-route evidence are recorded with the audit.
Coverage remains operational 196/196 and visual 80/80 on the fresh final tally.
The matching candidate installer passes Unicode 14/14, ASCII 17/17 including
CLI, and installed GUI 22/22 in both paths. All 183 manifest hashes match.
Local links, HTML anchors and whitespace checks pass.
**No checklist blockers remain before the final build.** Distribution has
not been published; the matching candidate is in `build-package-24-fixed`.
[Release checklist](release-checklist.md), [session 24](sessions/24.md).

Phase 23 remains accepted as complete by D-140. The developer-machine
installation evidence is preserved; an independent clean machine is untested.

Previous acceptance and prerequisite checks:

**Phase 23 is accepted as complete by the user (D-140, 2026-10-04).**
The user explicitly accepted the submitted developer-machine install result
as a pass and waived the separate clean-machine run. The evidence remains
labelled as a developer-machine pre-check: install 14/14, GUI 22/22,
matching installer SHA-256; CLI skipped in the non-ANSI path. The earlier
spaces-only pre-check passed 17/17 including CLI. No clean-machine result
is claimed. All-users install and non-ASCII profile remain untested.

**Next: phase 24, release audit and user guide.** Run the complete selected
acceptance matrix, publish coverage/exclusions and limitations, write
common-task tutorials and the terminal-to-GUI reference, and finalize the
release checklist. Phase 24 is not complete. The install criterion uses the
explicit D-140 acceptance; other gates are unchanged.

Previous prerequisite checks (superseded by D-140):

The phase-24 request checked its prerequisites on 2026-10-04. **Phase 24
has not started**: phase 23 still lacks its clean-machine gate. Current
real-engine protocol checks (47 groups), CTest 2/2, CLI smoke, V01 1277/1277
and V14 coverage 196/196 operational and 80/80 visual pass. These are
prerequisite checks, not the release matrix. The generated coverage reports
now point here for release certification.
[Session 24](sessions/24.md), [evidence](validation/24-prerequisite/summary.txt).
Next remains the phase-23 clean-machine run, followed by phase 24.

The subsequently added [install results](validation/23/clean-machine/evolver-package-selftest/checks.txt)
pass 14/14 (GUI 22/22) and match the installer hash, but explicitly identify
themselves as a developer-machine pre-check: CMake on PATH, `C:\Qt` and two
WSL distributions. They do not close phase 23. Phase 24 remains pending.

**Phase 23 (Packaging and clean-machine install) is in progress** (D-139).
The installer is built, but its clean-machine gate has **not** run. The gate
needs a Windows machine without developer tools.
`packaging/windows/stage.ps1` builds a per-user Inno Setup 6.7.3 installer
(19.8 MB, 182 files with SHA-256 manifest). It holds the GUI and its
Qt/MinGW runtime, the engine, the CLI, the samples, the manual and license
notices. An installed GUI resolves its engine, samples and manual from its
install directory without EVOLVERPATH. It works in Documents\Surface
Evolver when started from its install directory. A build tree is
unchanged. `selftest.ps1` installs, runs `--verify-package` (22 checks) and
the CLI, then uninstalls. On this developer machine (pre-check, not the
gate), it passes **14/14** in a path with spaces and non-ASCII characters
and **17/17** in a path with spaces only. Save/reload under a non-ASCII
file name keeps the energy. Uninstall keeps the user's files.
Known limitation: the legacy CLI cannot run from an install path outside
the ANSI code page. The 94-route batch has 0 FAIL (display, acceptance
and internals passed on retry; roundtrip retains 11 known). Protocol,
CTest 2/2, smoke, V01 1277/1277, V14 196/196 and 80/80 pass.
[Summary](validation/23-native/summary.txt).
**Next: run `packaging/windows/selftest.ps1` on a clean machine
([steps](sessions/23.md#clean-machine-run-the-gate)), record it and close
phase 23; then phase 24.** Stopped before the clean-machine run.

Previous session results:

**Phase 22 (Usability and performance) is complete** (D-137/D-138).
D-137 names the hardware, the fixtures (cube.fe at 24, 6144 and 98304
facets) and the section 6 targets. The real gate
[`--verify-usability`](validation/22/usability/checks.txt) passes **68/68**
in three runs on NVIDIA:
- Keyboard-only journeys pass (action search, F10, F5, Shift+F5, Ctrl+R,
  Ctrl+L), and every toolbar operation and menu has a key.
- DPI and layout pass at scale factors 1, 1.5 and 2.
- Stop is handled in under 5 ms.
- The event-loop gap stays at or under 78 ms during a long solve and heavy
  output.
- Small-model state arrives within 27 ms.
- Orbit runs at 74 frames/s or more on 6144 facets.
Cancellation, CLI against bridge timing and memory are
[reported](validation/22/usability/measurements.txt). Three measured issues
were fixed: the bridge geometry byte budget (a 24k-facet autodisplay had
killed the engine), console output layout (603 ms down to 76 ms), and
elided dock tabs. The 94-route batch has 0 FAIL. Protocol 47 groups, CTest
2/2, V01 1277/1277, V14 196/196 and 80/80, smoke and diff check pass.
Validation: [summary](validation/22-native/summary.txt).
**Next: phase 23 (Packaging and clean-machine install).** Stopped at the
user's request after phase 22. Phase 23 needs a clean Windows machine
without developer tools.

Previous session results:

**Phase 21 is complete.** Card [21ba](sessions/21ba.md) closes
`analysis.metis` and `parallel.mpi` (D-136), after
[21az](sessions/21az.md) closed `toggle.platform_debug` (D-135). Operational
coverage is **196/196** (0 partial, 0 not started, 2 reviewed exclusions)
and visual authoring **80/80**; no continuation card is open
([coordinator gate](sessions/21.md)). This build has no METIS and is not
the MPI build: those controls are visible and disabled with the published
reasons, and the typed commands confirm them. parallel_exec, task_exec 0
and mpi_task work on task 0. Real-engine gates:
[21az](validation/21az/platform-toggles/checks.txt) **144/144** and
[21ba](validation/21ba/optional-builds/checks.txt) **58/58** on NVIDIA. The
93-route batch has 0 FAIL (roundtrip retains 11 known). V01 1277/1277, V14,
protocol 47 groups, CTest 2/2, smoke and diff check pass.
Validation: [21az](validation/21az-native/summary.txt),
[21ba](validation/21ba-native/summary.txt).
**Next: phase 22 (Usability and performance).**

Previous session results:

Card [21ay](sessions/21ay.md) closes `debug.memory` and
`analysis.profiling` (D-134) without an exclusion. Advanced Analysis >
Memory and profiling diagnostics has nine forms. renumber_all and
reorder_storage refuse captures made before them. The build facts (no cycle
timers, no PROF_EVALS, no MEMSTRINGS) are published capabilities.
The exposed off-desktop [real-engine gate](validation/21ay/memory-diagnostics/checks.txt)
passes **109/109** on NVIDIA. Operational **193/196**, visual **80/80**. The
91-route batch has 0 FAIL. V01 1280/1280, V14, protocol 47 groups, CTest
2/2, smoke and diff check pass.
Validation: [summary](validation/21ay-native/summary.txt).
**Next: 21az.** Stopped before platform and developer toggles.

Previous session results:

Card [21ax](sessions/21ax.md) closes `debug.interpreter` (D-133), after
[21aw](sessions/21aw.md) closed `toggle.output` and `program.execute`
(D-132). Program dock > Debugging sets a breakpoint on a block's line of the
last Run, hits it with Call procedure, answers the Debug prompt (Step,
Continue, Abort) and publishes live/inactive breakpoints. exprint and alice
are forms. whereami (crash) and the single unset (grammar) are accurately
unavailable. Advanced Analysis has the console output switches, warning
messages, exec, exec sprintf and the subcommand prompt.
Real-engine gates: [21aw](validation/21aw/output-settings/checks.txt)
**197/197** and [21ax](validation/21ax/debugger/checks.txt) **91/91** on
NVIDIA. Operational **191/196**, visual **80/80**. The 90-route batch has 0
FAIL (roundtrip retains 11 known). V01 1282/1282, current-tally V14, protocol
47 groups, CTest 2/2, smoke and diff check pass.
Validation: [21aw](validation/21aw-native/summary.txt),
[21ax](validation/21ax-native/summary.txt).
**Next: 21ay.** Stopped before memory and profiling diagnostics.

Previous session results:

Card [21av](sessions/21av.md) closes `toggle.numeric` and
`analysis.extrapolation` (D-131). Evolution > Numeric settings and
extrapolation has estimate, post_project, normal_motion and old_area forms
with published `numeric_settings`. Extrapolate energy (letter e alias) and
utest (simplex) are registry forms. check_increase, effective_area and
metric_conversion alias demonstrated forms. approx_curv on and stability_test
crash this engine (mobility matrix), so approx_curv offers only off and
stability_test is unavailable; both crashes are demonstrated.
The exposed off-desktop [real-engine gate](validation/21av/numeric-settings/checks.txt)
passes **218/218** on NVIDIA. Operational **188/196**, visual **80/80**. The
88-route batch has 0 FAIL (roundtrip retains 11 known). V01 1285/1285,
current-tally V14, protocol 47 groups, CTest 2/2, smoke and diff check pass.
Validation: [summary](validation/21av-native/summary.txt).
**Next: 21aw.** Stopped before console output settings and exec.

Previous session results:

Card [21au](sessions/21au.md) closes `toggle.flow_models` (D-130).
Evolution > Flow models has nine registry forms with exact on/off previews,
local manuals, and the engine's published flags and coefficients
(`flow_settings`, additive v1). deturck and homothety answer their prompt
through the prompt plan. sobolev_mode is accurately unavailable: its
evaluator never sets the Sobolev flag.
The exposed off-desktop [real-engine gate](validation/21au/flow-models/checks.txt)
passes **268/268** on NVIDIA, with parity against an independent p1 engine and
a fresh p1 CLI after g 10. pinning showed no observable effect on any sample;
this is recorded as a note. Operational **186/196**, visual **80/80**. The
87-route batch has 0 FAIL (roundtrip retains 11 known). V01 1287/1287,
current-tally V14, protocol 47 groups, CTest 2/2, smoke and diff check pass.
Validation: [summary](validation/21au-native/summary.txt).
**Next: 21av.** Stopped before numeric settings and extrapolation.

Previous session results:

Card [21at](sessions/21at.md) closes `analysis.hessian`, `toggle.solver`,
`toggle.hessian_modes` and `analysis.metric_flows` (D-129). Advanced Analysis
has saddle, lanczos, sobolev and eleven named hessian_menu forms. The menu
forms answer only their planned prompts and exit the menu. Y, U and G alias
the explicit forms. Measured engine defects are accurately unavailable, with
published reasons: dirichlet (1839/1837), metric conversion with a metric
(g never returns), the metric_convert spelling (1329), blas_flag (2472),
menu F (crash) and squared_gradient with hessian_normal (crash).
The exposed off-desktop [real-engine gate](validation/21at/second-order/checks.txt)
passes **344/344** on NVIDIA. Stdout, energies, settings and coordinates
equal an independent p1 engine and a fresh p1 CLI on the refined cube.
Operational **185/196**, visual **80/80**. The 86-route batch has 0 FAIL;
roundtrip retains 11 known CRLF checks. V01 1288/1288, current-tally V14,
protocol 47 groups, CTest 2/2, native builds, smoke, links and diff check pass.
Validation: [summary](validation/21at-native/summary.txt).
**Next: 21au.** Stopped before evolution flow models.

Previous session results:

Card [21as](sessions/21as.md) closes `toggle.curvature` (D-128).
Advanced Analysis has eight named curvature settings with exact on/off previews,
local manuals and engine-published flags and applicability. Irrelevant controls
are hidden. boundary_curvature also applies to the configured named
sq_mean_curvature family. div_normal_curvature is accurately unavailable:
its force is not implemented (1646/1761), with a published explanation and real
engine recovery demonstrated. Coupled edge-formula and effective-area effects
are preserved. No numerical method or parser change; state fields are additive v1.
The exposed off-desktop [real-engine gate](validation/21as/curvature-settings/checks.txt)
passes **403/403** on NVIDIA. Control/independent p1 engine/fresh CLI owner state,
energies, residuals and coordinates match exactly through g 5, including
constrained boundary and converted named-method cases.
Operational **181/196**, visual **80/80**. The 85-route batch has zero final
FAIL: roundtrip retains 11 known CRLF checks; internals, quantity-tools and
info-queries pass on isolated retry with first failures retained. Acceptance
48/48 at 64.1 ms; V01 1292/1292, current-tally V14, protocol 47 groups,
CTest 2/2, native builds, CLI smoke, local links and diff checks pass.
Validation and retained initial attempts: [summary](validation/21as-native/summary.txt).
**Next: 21at.** Stopped before second-order and metric flows.

Previous session results:

Card [21ar](sessions/21ar.md) closes `analysis.geometry_queries` (D-127).
Analysis forms, Advanced Analysis > Geometry queries and Selection expose
explicit confirmed-element reads of all eight attributes, with exact previews,
printed digits and local manuals. All spellings alias demonstrated Expression
builder nodes; its catalog now includes string vertex dihedral. midv requires
a quadratic edge; dihedral requires a soap-film edge or string vertex.
Stale, forged and wrong-type captures are refused and later revisions clear
results. No engine/protocol/numerical change. The exposed off-desktop
[real-engine gate](validation/21ar/geometry-queries/checks.txt) passes **330/330**
on NVIDIA. Twenty-four readings match same-engine typed prints, an independent
p1 engine and fresh p1 CLI exactly, including quadratic/Lagrange control points,
soap-film/string dihedral and configured non-star curvature.
Operational **180/196**, visual **80/80**. The 84-route batch retains
roundtrip's 11 known CRLF failures and a references failure resolved by the
representation validator. All eight final affected routes pass; acceptance
48/48 at 92.9 ms. V01 1293/1293, current-tally V14, protocol 47 groups,
CTest 2/2, native GUI build, CLI smoke, local links and diff checks pass.
Validation and retained fixture failures: [summary](validation/21ar-native/summary.txt).
**Next: 21as.** Stopped before curvature energy settings.

Previous session results:

Card [21aq](sessions/21aq.md) closes `analysis.info_queries` (D-126).
Advanced Analysis > Information and matching Analysis forms expose history,
procedure names, datafilename, date_and_time, topinfo, bottominfo and named
quantity totals. Selection and Information offer explicit captured length,
area, valence and oid reads with exact printed digits; signed oid retains the
confirmed orientation. Expression-only spellings alias demonstrated builder
nodes, and procedures uses the existing List procedures action. Reads are
explicit; later revisions clear inspector results. No engine/protocol or
numerical change. The exposed off-desktop [real-engine gate](validation/21aq-info-queries/checks.txt)
passes **291/291** on NVIDIA, with same-engine typed reports, independent p1
and fresh CLI parity, signed-ID and stale/forged/wrong-type capture checks.
History preserves every earlier byte while adding its new read; date/time
matches within a clock second and advances across rollover.
Operational **179/196**, visual **80/80**. All 82 earlier routes pass or retain
roundtrip's 11 known CRLF failures; acceptance passes after an isolated retry.
The batch used the pre-fix signed-ID validator for the new route; the final
rebuilt gate and six affected routes pass with zero unresolved failures.
Acceptance **48/48**, 90.4 ms; V01 **1294/1294**, current-tally V14, protocol
47 groups, CTest 2/2, native builds, CLI smoke, local links and diff checks pass.
Validation and retained failures: [summary](validation/21aq-native/summary.txt).
**Next: 21ar.** Stopped before geometry queries.

Previous session results:

Card [21ap1](sessions/21ap1.md) closes `analysis.energy_force` and parent
[21ap](sessions/21ap.md) (D-125). Analysis has built-in i information and E
stored-force dumps with a filename reply plan. Analysis and Selection have
explicit mean_curvature and vertexnormal reads using confirmed vertex
captures, exact command previews and printed digits in the inspector.
They run through the interpreter; automatic state refresh remains inert.
Results clear on a later revision, and recoverable errors retire pending
files/results. Forms own their immutable metadata. Additive v1 capabilities
explain no simplex curvature implementation and E's component output only in
space dimensions 2/3; energy aliases the 21p quantity-role authoring keyword.
The exposed off-desktop [real-engine gate](validation/21ap1-energy-force/checks.txt)
passes **167/167** on NVIDIA. Same-engine i/E reports and inspector digits
match exactly; eleven force/attribute reports also equal an independent p1
engine and a fresh CLI. Constrained, periodic and four-space normal samples,
stale/forged captures and zero special-normal recovery are demonstrated.
Operational **178/196**, visual **80/80**. All 82 regression routes have zero
unresolved failures: internals passes on retry after the known memory_used
timeout; roundtrip retains 11 known CRLF failures. Acceptance 48/48 at
72.1 ms, V01 **1295/1295**, V14 current tally, protocol 47 groups, CTest 2/2,
CLI smoke and diff checks pass. Final targeted actions/selection and gate pass.
Validation: [summary](validation/21ap1-native/summary.txt).
**Next: 21aq.** Stopped before information queries.

Previous session results:

Card [21ap](sessions/21ap.md) closes `analysis.element_lists` (D-124).
Analysis > List attributes and List procedures have exact previews and their
own local manual sections. Existing List elements accepts a generator or
Use selection from the confirmed browser. show and showq are aliases of the
demonstrated View controls (21ah, 21ao). The exposed off-desktop
[real-engine gate](validation/21ap-element-reports/checks.txt) passes
**187/187** on NVIDIA: reports equal typed commands in the same engine,
an independent p1 engine and fresh CLI byte for byte, including user
attributes and procedures, empty matches and a confirmed selection.
No engine/protocol/numerical change. All 81 regression routes have zero
unexpected failures; roundtrip retains 11 known CRLF checks. Acceptance
48/48 at 89.2 ms, V01 1296/1296, V14 current tally, protocol 47 groups,
CTest 2/2, CLI smoke and diff checks pass. Operational **177/196**, visual
**80/80**. Under the card's one-family bound, energy/force inspection moves
to [21ap1](sessions/21ap1.md); parent 21ap remains open.
Validation: [summary](validation/21ap-native/summary.txt).
**Next: 21ap1.** Stopped before energy/force inspection.

Previous session results:

Card [21ao](sessions/21ao.md) closes `analysis.quantities` and
`model.quantity_conversion` (D-123). Seven registry actions, each with its
own local manual anchor: Analysis > Report quantities (Q), List quantity
declaration, List method instance declaration, List elements on quantity and
on method instance; Model > Convert to named quantities; View > Publish
display (showq). The listing and query forms show the published quantity or
instance, including its global, ignore_constraints and ignore_fixed options;
unknown quantity names are refused. The convert form shows the new additive
state field `everything_quantities` (protocol v1 unchanged; engine rebuilt)
and is disabled once converted. everything_quantities is classified as the
datafile keyword and read-only variable; ignore_constraints and ignore_fixed
as method-instance declaration options (ERROR 3988 alone); the declaration
words as aliases of the 21p/21d authoring rows. The exposed off-desktop
[real-engine gate](validation/21ao-quantity-tools/checks.txt) passes
**161/161** on NVIDIA: each control and the typed command print the same
report in two p1 engines, and Q after the control's conversion equals the -q
startup conversion and the everything_quantities keyword byte for byte.
Fresh-CLI parity is exact and the consistency count is zero. Operational
**176/196**, visual **80/80**. The 80-route batch has zero failures
(acceptance passed on its automatic retry). Roundtrip retains 11 known CRLF
checks. Protocol 47 groups, CTest 2/2, V01 **1294/1294**, current-tally V14
and CLI smoke pass. Details: [summary](validation/21ao-native/summary.txt).
**Next: 21ap.** Stopped before element reports and energy.

Previous session results:

Card [21an](sessions/21an.md) closes `model.orientation_and_wrap` (D-122).
Nine Model forms, each with its own local manual anchor: Reverse orientation,
Wrap vertex, Set facet front body and back body, and set/clear forms for the
bare, hit_partner, no_refine, noncontent and nodisplay flags. A form whose
operand is a confirmed selection capture shows that element's current value
from the published state. For this, element pages gain optional additive
fields: the flags, edge and facet `orientation` and an edge's torus `wrap`
(protocol v1 unchanged; engine rebuilt). Only published bodies are sent, because
a missing body or 0 silently changes the facet. Wrap takes only a captured
vertex, as torus period shifts or a group element code. `no_display` is the
synonym of nodisplay; `self` is an expression word (ERROR 2400 elsewhere).
doc/elements.htm gains a hit_partner section. The exposed off-desktop
[real-engine gate](validation/21an-element-orientation/checks.txt) passes
**306/306** on NVIDIA: ten complete-list/energy reports and eleven read-backs
on cube and twointor match an independent p1 engine and a fresh CLI byte for
byte, with zero consistency counts. Reversing a facet keeps the body volume,
as the manual states; the gate checks the facet changing sides. Operational
**174/196**, visual **80/80**. The 79-route batch has zero failures after a
registry template fix (first batch: actions 69/70, retained). Roundtrip
retains 11 known CRLF checks. Protocol 47 groups, CTest 2/2, V01
**1296/1296**, current-tally V14 and CLI smoke pass.
Details: [summary](validation/21an-native/summary.txt).
**Next: 21ao.** Stopped before quantity tools.

Previous session results:

Card [21am2](sessions/21am2.md) closes `model.create_elements` (D-121) and
parent [21am](sessions/21am.md). Model > Create vertex, Create edge, Create
facet and Create body each have their own local manual anchor
(`commands.htm#new_vertex`, `#new_edge`, `#new_facet`, `#new_body`) and send
`print new_...`, so the engine reports the new ID. Coordinates must match the
published space dimension. Edge endpoints and facet loops are typed IDs or
confirmed captures (two vertices; 3-6 oriented edges); repeated captures are
refused. Simplex facets take exactly surface dimension + 1 typed vertex IDs,
linear model only. The exposed off-desktop
[real-engine gate](validation/21am2-element-creation/checks.txt) passes
**219/219** on NVIDIA: both p1 engines and a fresh CLI print the same new IDs
in order, seven complete-list/energy reports on cube and simplex3 match byte
for byte, and consistency counts are zero. Engine refusals of a missing
vertex (ERROR 2010) and a broken loop (ERROR 2012) change nothing; stale,
forged and unconfirmed captures are refused. Operational **173/196**, visual
**80/80**. The 78-route batch has zero failures; roundtrip retains 11 known
CRLF checks. V01 **1297/1297**, current-tally V14 and CLI smoke pass.
Details: [summary](validation/21am2-native/summary.txt).
**Next: 21an.** Stopped before element orientation and wrap.

Previous session results:

Card [21am1](sessions/21am1.md) closes `model.attributes` (D-120). Model >
Set element attribute, Unset element attribute and Define element attribute
each have their own local manual anchor (`commands.htm#set`, `#unset`,
`#define`) and exact preview. Set and unset take the whole model by type or a
confirmed selection capture, plus the shared 21al2 where choices; pairs the
engine does not set or unset are refused per element type. An indexed extra
attribute with a where clause is a measured CLI segmentation fault, so the
form sends the manual's `set gen where cond name[i] value` order. The exposed
off-desktop [real-engine gate](validation/21am1-attributes/checks.txt) passes
**231/231** on NVIDIA: eight complete-list/energy reports and fifteen `print`
read-backs match an independent p1 engine and fresh CLI byte for byte, with a
declared vector attribute, an unset fixed flag, an empty match and stale,
forged and unconfirmed capture refusals. Operational **172/196**, visual
**80/80**. The first 77-route batch failed internals 17/18 on the
intermittent CLI `memory_used` timeout (21al, 21al1); internals passes 18/18
alone, and a second full batch has zero failures. Roundtrip retains 11 known
CRLF checks. Acceptance missed the kept-text 100 ms target (116-125 ms) only
while a concurrent batch ran; alone it passes 48/48 at 73.2 ms. V01, current-tally V14 and CLI smoke
pass. Details: [summary](validation/21am1-native/summary.txt). Parent 21am
stays open for [21am2](sessions/21am2.md).
**Next: 21am2.** Stopped before runtime element creation.

Previous session results:

Card [21am](sessions/21am.md) closes `model.order` alone (D-119). Model >
Convert to linear model, Convert to quadratic model, Convert to Lagrange order
(1..20) and Pick model type through M (built-in `'M'` plus a one-digit prompt
reply) join the existing enum form, each with its own local manual anchor and
exact preview. Only `lagrange n` is offered on simplex; the others follow the
published `model_order_change` capability. The exposed off-desktop
[real-engine gate](validation/21am-model-order/checks.txt) passes **329/329**
on NVIDIA: 21 reports on cube, mound and simplex3 match an independent p1
engine and fresh CLI byte for byte, including form quadratic and lagrange 2
against typed conversions. Consistency counts are zero, except the legacy
check's one count per facet at Lagrange order >= 3, equal in both engines.
Operational **171/196**, visual **80/80**. The 76-route batch has zero
unexpected failures; roundtrip retains 11 known CRLF checks. Actions 70/70,
acceptance 48/48, V01 **1299/1299**, current-tally V14 and CLI smoke pass.
Retained initial gate failures: [summary](validation/21am-native/summary.txt).
`model.attributes` moves to [21am1](sessions/21am1.md), `model.create_elements`
to [21am2](sessions/21am2.md); parent 21am stays open.
**Next: 21am1.** Stopped before general attributes and element creation.

Previous session results:

Card [21al2](sessions/21al2.md) implements `mesh.delete_dissolve` (D-118) and
closes parent [21al](sessions/21al.md). Mesh > Delete elements matching and
Dissolve elements matching, also on the Mesh panel, build the where clause
from named choices: whole-model element type or a confirmed selection capture,
then no condition, an attribute comparison or constraint/boundary membership.
Exact previews and local manuals; typed generator forms stay. Pairs the engine
refuses or that end the CLI are explained before sending. The exposed
off-desktop [real-engine gate](validation/21al2-delete-dissolve/checks.txt)
passes **156/156** on NVIDIA: nine reports, including empty matches, match an
independent p1 engine and fresh CLI byte for byte with zero consistency counts.
Stale, forged and wrong-type captures are refused. Operational **170/196**,
visual **80/80**. V01 **1294/1294**, current-tally V14 and CLI smoke pass.
The 75-route batch first failed actions 69/70 on the new forms' template
schema; after the fix actions, the gate, mesh and acceptance pass. Internals
passed in that batch; roundtrip retains 11 known CRLF checks. Details and
retained failure: [summary](validation/21al2-native/summary.txt).
**Next: 21am.** Stopped before element creation and attributes.

Previous session results:

Card [21al1](sessions/21al1.md) implements `mesh.merge_rebody` (D-117).
Five named Mesh controls capture confirmed typed oriented operands for merges
and reversal, plus explicit whole-model rebody, with exact previews and local
manuals. Forms and dispatcher refuse stale or changed operands, including a
second engine session with identical generation/revision numbers. The exposed
off-desktop [real-engine gate](validation/21al1-merge-rebody/checks.txt) passes
**185/185** on NVIDIA: ten reports match independent p1 engine and fresh CLI
energy and complete lists byte for byte. Actual merges and reversals, foam
viewport display and disconnected body splitting pass with zero consistency
counts. Operational **169/196**, visual **80/80**. V01 **1295/1295**, current-tally
V14, protocol 47 groups, CTest 2/2 and native smoke pass. Acceptance is 48/48
at 67.1 ms. The 74-route batch retains internals **17/18** after its isolated
retry: the existing native CLI memory_used probe times out. Every other route
passes or retains roundtrip's 11 known CRLF checks. Earlier-route validation
remains incomplete; no blocked validation is recorded as passing. Final
outcomes and retained harness/build failures: [summary](validation/21al1-native/summary.txt). Parent 21al remains
open for [21al2](sessions/21al2.md); phase 21 and full release remain open.
**Next: 21al2.** Stopped before implementing guided delete/dissolve predicates.

Previous session results:

Card [21al](sessions/21al.md) closes `mesh.torus_duplicate` alone (D-116).
Mesh > Duplicate torus cell exposes the period index with an exact built-in
command and matching engine prompt reply. Both form and dispatcher check the
published dimension. The exposed off-desktop
[real-engine gate](validation/21al-torus-duplicate/checks.txt) passes **137/137**
on NVIDIA: all three twointor periods and the 2D 100grain second period agree
exactly in independent p1 engines and fresh CLI on energy and complete lists.
Duplicated/evolved geometry reaches the viewport; consistency counts are zero.
Operational **168/196**, visual **80/80**. Parent 21al remains open; the other
families move to [21al1](sessions/21al1.md) and [21al2](sessions/21al2.md).
Validation and retained initial assertions: [summary](validation/21al-native/summary.txt).
V01 1296/1296, current-tally V14, protocol 47 groups, CTest 2/2 and native smoke
pass. The 73-route batch retains internals 17/18 after a CLI memory_used timeout
on isolated retry; all other routes pass or have roundtrip's 11 known CRLF checks.
The final isolated internals run also times out at 17/18; earlier-route validation
remains incomplete and is not recorded as passing.
The strengthened 137/137 gate runs after the harness-only refinement assertions.
**Next: 21al1.** Stopped before implementing merge/rebody or guided predicates.

Previous session results:

Card [21ak1](sessions/21ak1.md) closes `toggle.topology` and parent 21ak (D-115).
Nine named Evolution Topology controls and Evolve registry forms expose explicit
on/off, exact previews and local manuals. Engine-published state refreshes both
members of the coupled pop pairs. Refresh is inert; optional absence shows unknown.
The exposed off-desktop [real-engine gate](validation/21ak1-topology-toggles/checks.txt)
passes **770/770** on the NVIDIA GPU: 42 nonempty reports match two p1 engines
and fresh CLI digit for digit. Both octa configurations actually pop and evolve,
with zero engine consistency counts. Operational **167/196**, visual **80/80**.
The 72-route batch has zero unexpected failures; roundtrip retains 11 known
CRLF checks. Acceptance 48/48 at 81.2 ms, V01 1291/1291, current-tally V14,
protocol 47 groups, CTest 2/2, native smoke, links and diff checks pass.
Validation and retained initial evidence: [summary](validation/21ak1-native/summary.txt).
**Next: 21al.** Stopped before merge/rebody/scoped-delete implementation.

Previous session results:


Card [21ak](sessions/21ak.md) closes `evolve.autopop_chop` (D-114).
Four Evolve forms and Evolution Topology controls expose autopop, quartic,
autochop and its stored length, with published state, exact previews and
local manuals. Refinement's halved cutoff follows owner state; refresh is
inert. The measured setter `autochop := value` preserves the toggle; the
manual's rejected variable-assignment spelling is corrected.
The exposed off-desktop [real-engine gate](validation/21ak-topology-settings/checks.txt)
passes **275/275**: 16 nonempty cube/mound reports agree digit for digit
in two p1 engines and fresh CLI replay. Published body/residual, topology
and settings match exactly; ordinary/quartic evolution consistency counts
are zero. Operational **166/196**, visual **80/80**.
The 71-route batch has zero unexpected failures: internals passes on isolated
retry; roundtrip retains 11 known CRLF checks. Acceptance 48/48 at 89.7 ms,
V01 1292/1292, current-tally V14, protocol 47 groups, CTest 2/2, native smoke,
local paths and diff checks pass. Initial gate/build/contract failures are retained.
Validation and retained initial failures are in the
[summary](validation/21ak-native/summary.txt). Parent 21ak remains open
for its one remaining family, split to [21ak1](sessions/21ak1.md).
**Next: 21ak1.** Stopped before remaining topology toggles.

Previous session results:

Card [21aj2](sessions/21aj2.md) closes `evolve.optimize` (D-113) and parent
21aj. Named Evolution controls expose optimize (optimise alias), existing
Ritz, move, recalc, pause, notch and burchard with exact registry previews
and local manuals. Pause waits on the bridge prompt until an explicit reply;
recalc is never a poll. Burchard's count is bounded against integer overflow,
and its legacy Stop/recovery limitations are documented.
The exposed off-desktop [real-engine gate](validation/21aj2-optimization/checks.txt)
passes **230/230**: 22 nonempty cube/mound reports agree digit for digit in
two p1 engines and fresh CLI replay, including coordinates and published
body/residual and topology state. Operational **165/196**, visual **80/80**.
The final 70-route batch has zero unexpected failures: internals passes on
retry; roundtrip retains 11 known CRLF checks. Acceptance 48/48, V01 1290/1290,
current-tally V14, protocol 46 groups, CTest 2/2, native smoke, local paths
and diff checks pass. Initial registry mappings were repaired and validated.
All validation and retained failures are recorded in the
[summary](validation/21aj2-native/summary.txt). **Next: 21ak.**
Stopped before topology settings.

Previous session results:

Card [21aj1](sessions/21aj1.md) closes `evolve.gravity` (D-112). Four
Evolution dock and Evolve registry forms expose the constant with recalculation,
explicit on/off, built-in G's prompt and direct variable assignment, with local
manuals and exact previews. The gate repaired the existing invalid `set gravity`
action using assignment plus explicit recalc, proven equal to typed G value.
Direct assignment retains legacy stale energy. No engine or protocol changes.
The exposed off-desktop [real-engine gate](validation/21aj1-gravity/checks.txt)
passes **272/272**: cube/mound energies, gravity flag/constant, all coordinates
and fixed flags match digit for digit in two p1 engines and fresh CLI replay;
published body/residual and topology state match exactly.
Operational coverage is **164/196**, visual authoring **80/80**.
The 69-route batch retains one acceptance failure; the final isolated
acceptance passes **48/48 at 62.5 ms**, resolving it. Internals passes on retry;
other routes pass or have roundtrip's 11 known CRLF failures. V01 **1291/1291**,
current-tally V14, protocol **46 groups**, CTest **2/2**, native smoke, local
paths and `git diff --check` pass. Initial gate and acceptance failures remain
recorded with their corrections and successful reruns.
Builds, earlier-route outcomes and retained initial failures are recorded in the
[validation summary](validation/21aj1-native/summary.txt). Parent 21aj and phase 21
remain open. **Next: 21aj2.** Stopped before optimization/motion implementation.

Card [21aj](sessions/21aj.md) closes `evolve.jiggle` (D-111) within its
one-family scope. Named Evolution dock and Evolve menu forms run built-in j
and longj through matched engine prompts, with ordered reply previews,
blank defaults, random-wave seed and local manuals. Longj preserves the
engine's stale-energy behavior until evolution/recalc. The exposed off-desktop
[real-engine gate](validation/21aj-jiggle/checks.txt) passes **135/135**:
cube/mound energies and all coordinates agree digit for digit in two engines
at p1 and fresh CLI replay; body/residual and topology state also agree.
Operational coverage is **163/196**, visual authoring **80/80**.
The [final 68-route batch](validation/21aj-native/regressions-final.txt) has
zero unexpected failures; roundtrip retains 11 known CRLF checks. Acceptance
passes 48/48 on its isolated retry at 97.0 ms. V01 1292/1292, current-tally
V14, protocol 46 groups, CTest 2/2, native smoke and diff checks pass.
Initial gate and route failures remain in the validation summary.
Gravity moves to [21aj1](sessions/21aj1.md), then optimization/motion to
[21aj2](sessions/21aj2.md); parent 21aj and phase 21 remain open.
Builds, earlier routes and retained failures are in the
[summary](validation/21aj-native/summary.txt). **Next: 21aj1.** Stop here.

Previous session results:

The two requested continuations, [21ah2](sessions/21ah2.md) and
[21ai](sessions/21ai.md), are implemented (D-109, D-110). Parent 21ah is closed.
The Display dock adds accurately unavailable native close controls and parity,
published period/color arrays and a bounded color-swap form. Six rotations and
a navigation form match graphics letters; surface isolation zoom/Z is labeled
with its model-deletion effect and body limitation. Current owner view state
reconciles the viewport without redisplay and preserves local previews.
The [backend gate](validation/21ah2-display-backend/checks.txt) passes **67/67** and
[camera gate](validation/21ai-camera-commands/checks.txt) passes **180/180**, exposed
off desktop on the NVIDIA GPU against independent typed engines. Camera matrix differences
are **0** at a **1e-12** threshold. Coverage is **162/196** operational and
**80/80** visual. Validation and retained failures are in the
[summary](validation/21ai-native/summary.txt). Phase 21 and full release remain
open. **Next: 21aj.** Stopped before implementing it.

The final [affected routes](validation/21ai-native/affected-routes-final.txt)
pass all ten; acceptance is **48/48 at 63.0 ms**. Earlier routes pass in the
second 67-route batch or retain roundtrip's 11 known CRLF checks. That batch's
arrow-escape failure is retained and resolved by the final run. The first
batch retains workspace/shell assertions corrected for current owner view and
off-desktop placement, plus internals' timeout; final files, shell and internals
pass. Display-text's transient process exit and passing retry are retained.
V01 **1287/1287**, current-tally V14, protocol **46 groups**, CTest **2/2**,
native smoke and diff checks pass.

Card [21ah1](sessions/21ah1.md) closes `display.text` (**D-108**). The Display
dock adds engine-owned positioned captions and deletes them by published ID,
with multiline text, lower-left window coordinates, exact previews and local
manuals. Optional additive state fields publish complete entries with explicit
budget omissions and the remembered backend filename. The colorfile control
shows a measured unavailable capability: two real RGB map files give identical
indexed snapshots whose payload omits the file palette. No client palette or
annotation store is added. The exposed off-desktop
[real-window gate](validation/21ah1-display-text/checks.txt) passes **82/82**:
independent engine text/state and primitive hashes agree; actual pixels prove
placement, camera independence and deletion. Invalid IDs, recoverable errors,
publication limits, reload and NO_MODEL pass. Open delete forms refuse IDs
reused by a new model generation or engine session. Energy is exactly **6 -> 6**,
topology unchanged. Operational coverage is **159/196**, visual **80/80**.
The initial four gate failures are [retained](validation/21ah1-native/initial-gate-checks.txt)
with their launcher/crop/variable-count corrections. See the
[validation summary](validation/21ah1-native/summary.txt) for builds and earlier
routes. The final 65-route batch retains acceptance's **111.2 ms** retry miss;
a dedicated minimized run of the final build passes **48/48 at 87.5 ms**.
Other routes pass or have roundtrip's 11 known CRLF failures. V01 **1290/1290**,
current-tally V14, protocol **45 groups**, CTest **2/2**, smoke and diff checks
pass. The parent 21ah and phase 21 remain open. **Next: 21ah2.** Stopped
before implementing it.

Card [21ah](sessions/21ah.md) closes `display.open` (**D-107**) and splits its
remaining families into [21ah1](sessions/21ah1.md) (annotations/colorfile) and
[21ah2](sessions/21ah2.md) (close display/backend arrays). Five Display dock
controls open graphics, set show/show_expr predicates on edges or facets, and
restore engine defaults, with exact previews and local manuals. The
[real-window gate](validation/21ah-display-entry/checks.txt) passes **89/89**:
snapshot bytes/SHA-256 and primitive counts equal an independent typed engine;
all six shown-element reports equal the CLI. GPU triangle buffers omit hidden
facets and different predicates change rendered pixels. Bare show and s enter
graphics; q returns to main and publishes the capture. show_expr with
autodisplay off changes no snapshot. The initial gate's premature publication
wait is [retained](validation/21ah-native/initial-gate-checks.txt), corrected
without changing the engine's owner boundary. Operational coverage is
**158/196**, visual authoring **80/80**. V01 **1291/1291**, current-tally V14,
protocol harness **44 groups**, CTest **2/2** and CLI smoke pass. The parent
21ah, phase 21 and full release remain open. The
[64-route batch](validation/21ah-native/regressions.txt) retains acceptance's
**110.6 ms** retry failure (**146.4 ms** concurrently); a separate minimized
[acceptance gate](validation/21ah-acceptance/checks.txt) passes **48/48 at
81.7 ms**, with the same code and threshold. All other routes pass or retain
roundtrip's 11 known CRLF failures; source passes **27/27** in the short evidence
path. Builds and diff checks pass. [Summary](validation/21ah-native/summary.txt).
**Next: 21ah1.** Stopped before implementing it.

Card [21ag](sessions/21ag.md) is **closed** (D-105, D-106). Its next continuation
was the existing acceptance timing regression; that remainder is now resolved.
The final [real-engine acceptance gate](validation/21ag-timing-acceptance-final/checks.txt)
passes **48/48**, kept-text gesture **94.5 ms**; three isolated runs of the same
production importer measured **96.0 / 88.0 / 88.7 ms**, all 48/48. Importer
allocation/field/source-link work is reduced; complete read-back import,
expression/model validation and equality remain on both commits. New checks
cover every large-model link's token boundaries, tab-led LF/CRLF continuation
ownership and invalid numeric-looking expressions.

The final [exposed off-desktop external-I/O gate](validation/21ag-timing-external-io-final/checks.txt)
passes **50/50** against the real engine and independent typed engine, including
identical stdout/stderr and CRT statuses 0/7. Coverage stays **157/196**
operational, **80/80** visual; the three rows gain final-build evidence.

The [63-route batch](validation/21ag-timing-native/regressions.txt) retains two
FAILs: acceptance's isolated retry **102.1 ms** (concurrent **104.4 ms**) and
source **25/27** in the long evidence directory. Final dedicated acceptance
passes **48/48 at 94.5 ms**; [source in a short directory](validation/21ag-timing-native/source-short-path.txt)
passes **27/27**, as the earlier path-sensitive evidence recorded. All other
routes pass or have roundtrip's 11 known CRLF failures (its extra transient
failure passed on retry). Builds, V01 **1286/1286**, current-tally coverage,
44-group protocol harness, CTest **2/2**, CLI smoke and diff checks pass.
[Summary and retained failures](validation/21ag-timing-native/summary.txt).
Phase 21 and full release remain open. **Next: [21ah](sessions/21ah.md).**
Stopped before implementing it.

Card [21af](sessions/21af.md) closes command files and session logs (D-104).
The Files dock offers read, load, permload and addload with named scopes,
previews and local manual links. permload is unavailable with the engine's
published reason: bare and permanent-defined commands both refuse with 3364
in the bridge and CLI, confirming 21aa. load and addload match the independent
typed engine's counts and energy; addload skips the incoming read section.
Transcript and keystroke Start/Stop controls show the engine's own active flags
and remembered UTF-8 paths. The separate F parsed-command log has its own
control and flag; its files equal typed F without output. Its manual now
correctly says replacement; the control refuses existing filenames.
The [real-window gate](validation/21af-session-files/checks.txt) passes 70/70:
transcripts equal the typed session, keystroke logs equal byte for byte, and a
fresh CLI replays all ten energies digit for digit (final energy
4.9074902777848388). Five operational rows are now implemented:
**154/196**; visual authoring stays **80/80**. The
[62-route regression](validation/21af-native/regressions.txt) has no unresolved
failure: acceptance missed 100 ms on the full-run retry (106.2 ms), then passed
47/47 in a further isolated run (88.8 ms); roundtrip is KNOWN. V01 passes
1289/1289, current-tally coverage, the 43-group protocol harness, CTest 2/2,
native smoke and diff checks pass. Phase 21 remains open;
[21ag](sessions/21ag.md) is next in coordinator order.

Card [21ab3](sessions/21ab3.md) closes the kept-text gesture target.
The 5000-vertex vertex+edge gesture takes **89.6-93.4 ms** in three isolated
Release runs (249.1 ms at 21ab2), each [47/47 acceptance](validation/21ab3-acceptance/checks.txt).
Every patch still imports its complete text and compares the model; exact
bytes, Undo/Redo, LF/CRLF continuation ownership and invalid-coordinate
refusal pass. The source-only tally stays empty. The
[61-route regression](validation/21ab3-native/regressions.txt) has zero
unexpected failures: acceptance passed its isolated retry at 96.5 ms after
115.3 ms with four concurrent routes; roundtrip retains its 11 known CRLF
checks. V01 contracts pass 1294/1294, current-tally coverage and native smoke
pass, and `git diff --check` is clean. No inventory row changes: visual
authoring remains **80/80**, operational **149/196**. Phase 21 remains open;
[21af](sessions/21af.md) is next in coordinator order.

Card [21ab2](sessions/21ab2.md) reduced the 5000-vertex kept-text
vertex+edge gesture from 471.2 ms to 249.1 ms. Its under-100 ms target remains
open on [21ab3](sessions/21ab3.md). The
[real-engine acceptance gate](validation/21ab2-acceptance/checks.txt) passes
46/47, with that target as its only failure; the source-only tally is empty.
The [61-route regression](validation/21ab2-native/regressions.txt) has the
same single failure; all other routes pass or are recorded roundtrip KNOWN.
V01 contracts pass 1294/1294, current-tally coverage and native smoke pass.
Visual authoring remains **80/80** and operational coverage **149/196**.

Card [21ab1](sessions/21ab1.md) reduced the 5000-vertex kept-text
vertex+edge gesture from 1679-1685 ms to 471.2 ms, but its under-100 ms
target is still open. The [real-engine acceptance gate](validation/21ab1-acceptance/checks.txt)
fails 46/47 for that target alone; all other checks pass. The
[61-route regression](validation/21ab1-native/regressions.txt) has that
single failure (roundtrip's 11 CRLF checks are known); V01 passes 1294/1294,
native smoke passes and `git diff --check` is clean. The bounded remainder
was [21ab2](sessions/21ab2.md), now split to 21ab3. Visual authoring remains **80/80** and
operational coverage remains **149/196**.

Card [21ac4](sessions/21ac4.md) closes the built-in source-only audit.
The [real-engine acceptance gate](validation/21ac4-acceptance/checks.txt)
passes 47/47: all 25 datafiles and all 71 valid program sources import
without source-only regions, blocks or expression nodes. The two refused
programs match the CLI's error 2624. The source-only tally and V12 opaque
audit are empty; all 155 lexer catalog probes are typed. The
[grammar audit](validation/21ac4-native/audit.txt) maps all 26 families to
closed visual rows, fixtures, source references and reachable manual links.
`roundtrip.opaque` is `implemented_21ac4`, so visual authoring is **80/80**.
The [61-route regression](validation/21ac4-native/regressions.txt) has
zero unexpected failures (roundtrip KNOWN), V01 passes 1294/1294 and native
smoke passes. Phase 21 remains in progress: [21ab3](sessions/21ab3.md)
owns the remaining kept-text performance target and operational coverage is 149/196.

Card [21ac3](sessions/21ac3.md) types the transform command definitions. The
8 definitions without braces in fe/phelanc.fe's read section (`dodecs:= show
facet ff where ...`, `bunch := transform_expr "abc"`, `few := transforms off`,
...) are now command definitions that keep their names and spelling. Each
holds one typed `show`, `transform_expr` or `transforms` block and is
emitted on one line. The rules follow the
[measured engine rules](validation/21ac3-transforms/engine-rules.txt). `::=`
without braces (3988), a variable's name (2376) and a single letter (3660)
are refused. A `show` definition warns that it prompts unless autodisplay is
on. The Program dock builds each form with its measured effect and local
manual section. The [real-engine gate](validation/21ac3-transforms/checks.txt)
passes 24/24. Handwritten and generated definitions give the same transform
state and display predicate in separate engines and the CLI. Acceptance
passes 47/47, and the `roundtrip.opaque` tally falls from 8 to 0. The row
stays `partial_21ac` until the 21ac4 audit. The
[61-route regression](validation/21ac3-native/regressions.txt) has zero
failures (roundtrip KNOWN). V01 passes 1294/1294 and smoke passes. The engine
is unchanged.

Card [21ac2](sessions/21ac2.md) types the geometry command calls. The 17
occurrences of `wrap_vertex` and `edge_merge` in the 21ac audit are now
built-in call blocks. They keep their element path arguments, such as
`ee.vertex[2].id` and `wrap_inverse(ee.wrap)`. `vertex_merge` and
`facet_merge` share the grammar rule and are typed too. The checks follow
the [measured engine rules](validation/21ac2-geometry/engine-rules.txt).
Another argument count is the rule's syntax error. A literal vertex number
below 1 is refused, because the engine silently acts on vertex |v-1|+1. Silent
no-ops warn. The Program dock shows each command's argument roles, measured
effect and local manual section. The
[real-engine gate](validation/21ac2-geometry/checks.txt) passes 29/29.
Handwritten and generated text give the same topology, orientation, wraps and
energies in separate engines and the CLI. Acceptance passes 47/47, and the
`roundtrip.opaque` tally falls from 25 to 8 (21ac3's transform definitions).
The row stays `partial_21ac` until 21ac4. The
[60-route regression](validation/21ac2-native/regressions.txt) has zero
failures (roundtrip KNOWN). V01 passes 1294/1294 and smoke passes. The engine
is unchanged.

Card [21ac1](sessions/21ac1.md) types the runtime command forms. The 40
runtime-command occurrences of the 21ac audit (`g`, `U`, `r N`, `recalc`,
`quiet on/off`, and the bare `autodisplay`, `conj_grad`, `hessian_seek`,
`reorder_storage` and `clipped`) are now `Runtime` program blocks. The
Program dock shows each one's spelling, count or state, measured effect and
local manual section. Registry forms such as `g 5` stay operation blocks.
The [real-engine gate](validation/21ac1-runtime/checks.txt) passes 24/24.
Handwritten and generated text print the same values in a separate engine,
the active engine and the CLI. Acceptance passes 47/47, and the
`roundtrip.opaque` tally falls from 65 to 25. The row stays `partial_21ac`
until 21ac4. The [59-route regression](validation/21ac1-native/regressions.txt)
has no unexpected failure; the shell route passed when rerun alone. V01
passes 1294/1294 and smoke passes. The engine and CLI in `bin/` were rebuilt
from HEAD (`build-21-native`), because the 09-23 binaries predated 21ae.

Card [21ae](sessions/21ae.md) closes session close, exit, help and the
working directory (D-103). File > Close model sends `quit`; the engine
releases the model and waits at its file-name prompt. Typed q, x, quit,
exit and bye leave it in the same NO_MODEL state with identical published
values. File > Exit (now also the window's close button) asks before
unsaved Author, program or source text is lost. It then sends `quit` at the
main prompt and again at the file-name prompt; the engine exits 0 and no
process is left. Help > Command help shows the engine's own `help <topic>`
text next to the manual anchor for that topic. For chdir, quit and refine it
equals a typed `help <topic>`, and the overview equals a typed h. `whereami`
turned out to be a breakpoint stack trace, not a directory query, so the
engine now publishes `working_directory` as an optional additive v1 field.
Under the bridge, `chdir` takes UTF-8 names. File > Working directory shows
that directory and changes it with `chdir`, and a second engine given the
typed command agrees. `whereami` moves to card 21ax. The
[real-engine gate](validation/21ae-session/checks.txt) passes 77/77, and the
protocol harness passes 42 groups. Three `session.*` rows are now
`implemented`; operational coverage is **149/196**. The
[58-route regression](validation/21ae-native/regressions.txt) has zero
failures (roundtrip KNOWN); V01 passes 1294/1294; smoke passes.

Card [21ad](sessions/21ad.md) closes the startup options (D-102). A
Startup options dialog, reached from the workspace toolbar and the Files
dock, composes the engine option list with named controls: command file
(-f), exit on error (-x) and warning (-w), echo (-e), named quantities
(default, -a, -a-, -q), -i, -p and the developer flags -d, -m, -E, -l and
-Z. Each control states its measured effect and links to
`doc/general.htm`, which gains -a, -E, -l and -Z entries. Every flag was
measured under the bridge and none needs an engine change. -Z's pause
arrives as a console prompt, and the Files dock shows the engine process
id. The [real-engine gate](validation/21ad-startup/checks.txt) passes
169/169. For all 19 cases the GUI engine and the plain CLI print the same
stdout and stderr lines. -x and -w stop both at ERROR 1200 and WARNING
3455 with those exit codes. A saved workspace restores the profile and
the same transcript. Six `startup.*` rows are now `implemented`;
operational coverage is **146/196**. The
[57-route regression](validation/21ad-native/regressions.txt) has zero
failures (roundtrip KNOWN). V01 passes 1297/1297; smoke passes.

Card [21ac](sessions/21ac.md) implements `program.parallel` with typed
`parallel_exec` and `task_exec` blocks, a Program dock task field, capability
guidance and local manual links. Handwritten and generated command files
print the same two values in separate real engines; the non-MPI CLI reports
3169 for task 1. [Acceptance](validation/21ac-acceptance/checks.txt) passes
47/47 with no `program.parallel` source-only occurrence. Visual authoring is
**79/80**. The final audit found 65 `roundtrip.opaque` occurrences in three
families and split them into [21ac1](sessions/21ac1.md),
[21ac2](sessions/21ac2.md), [21ac3](sessions/21ac3.md), followed by the
[closing audit](sessions/21ac4.md). That row stays `partial_21ac`; full
release remains incomplete. The V12 roundtrip route retains 11 known CRLF
worktree failures, while its four parallel checks pass. V01 contracts and
native smoke pass.

Phase **21 - Coverage closure batches** is **in progress** (2026-09-26).
Card [21x-array-headers](sessions/21x-array-headers.md) closes the header
initializer remainder. Real and integer header arrays import as typed
declarations, and the Declarations dock creates nested and partial brace
initializers from an index grid. A value edit preserves unrelated source
bytes; Undo and Redo retain the AuthorId. The [real-engine gate](validation/21x-array-headers/checks.txt)
passes 27/27: handwritten and dock-generated files print identical values,
including omitted zeros, in separate engines. [Acceptance](validation/21x-array-headers-acceptance/checks.txt)
passes 47/47 with no `program.arrays` source-only entry. The row is
`implemented_21x_arrays`; visual authoring is **78/80**. V01 contracts pass
1303/1303 and native smoke passes.
The [56-route regression](validation/21x-array-headers-regressions.txt) has
zero unexpected failures; roundtrip retains its 11 known CRLF-worktree checks.
The source route passed in a short evidence directory after a longer path
made its nested-file readiness check fail.

Card [21ab](sessions/21ab.md) (authoring performance) meets both V14
targets. A one-block preserving patch on the largest valid sample program
(fe/wetfoam2.cmd) now takes a median of 39-41 ms (279 ms at 21aa). An Author
vertex+edge gesture takes 2.5 ms at 600 vertices (12.3 ms before) and
24-30 ms at 5000 vertices. The causes were quadratic label lookups in block
comparison, line counting in the model emitter, and a linear token search
per source link. The full re-read equality of every patch is unchanged.
[Acceptance](validation/21ab-acceptance/checks.txt) passes 47/47 in three
runs, and both targets are now pass conditions. A kept-text model gesture
(an opened `.fe`) still takes about 1.7 s at 5000 vertices; the new card
[21ab1](sessions/21ab1.md) owns it. No coverage row changes (visual **77/80**).
The [56-route regression](validation/21ab-regressions.txt) has zero
unexpected failures (roundtrip KNOWN on this CRLF worktree); V01 contracts
pass 1304/1304. Decision D-098.
Card [21aa](sessions/21aa.md) closes `program.files`, `program.exec` and
`program.action_blocks`. It adds file and system command blocks (read, load,
permload, addload, dump, logfile, system, chdir and the file exports), exec,
backquoted commands before an assigned value, redirection of any command,
whole-model list reports, the P graphics menu with its answers and the
subcommand prompt. Each has dock entry, its measured effect and a local manual
link. Its [real-engine gate](validation/21aa-files/checks.txt) passes 41/41.
Generated and handwritten programs print the same output and write the same
files in a temporary directory. A load block ends the program, and the model
origin follows as an Apply's does. [Acceptance](validation/21aa-acceptance/checks.txt)
passes 44/44 with no source-only row for the three rows. Visual coverage is
**77/80**. The [56-route regression](validation/21aa-regressions.txt) has
zero final failures; V01 contracts pass 1304/1304.
Card [21z](sessions/21z.md) closes `program.io` and `program.flow`:
errprintf and binary_printf blocks, output redirection of print and printf
(`>>`, `>>>`, `|`), a typed eprint operator, and abort and quit blocks whose
measured effect the Program dock states. Its [real-engine gate](validation/21z-output/checks.txt)
passes 35/35: generated and handwritten programs print the same standard
output and standard error, kept apart, and write identical files in a
temporary directory. [Acceptance](validation/21z-acceptance/checks.txt)
passes 44/44 with no `program.io` or `program.flow` source-only row. Visual
coverage is **74/80**. The [55-route regression](validation/21z-regressions.txt)
has zero final failures; V01 contracts pass 1298/1298.
Card [21y](sessions/21y.md) closes `program.procedures`, `program.functions`
and `program.macros`: typed prototype blocks, permanent `::=` command blocks,
the measured load lifetime rule and a visual choice for a published
zero-argument command or procedure. Its [real-engine gate](validation/21y-definitions/checks.txt)
passes 27/27; [acceptance](validation/21y-acceptance/checks.txt) passes 44/44
with zero source-only occurrences on these rows. Visual coverage is **72/80**.
The [53-route regression](validation/21y-regressions.txt) has zero final
failures; V01 contracts pass 1295/1295.
The remaining authoring syntax starts with **[21ac1](sessions/21ac1.md)**
(runtime command forms); [21ab1](sessions/21ab1.md) is a separate
kept-text gesture performance task.
**Full release remains incomplete.** Phase 22
is blocked on phase 21: five phase-22 requests found the prerequisite
unmet, took no phase-22 measurement, and ran cards 21b, 21c, 21d, 21e and
21j instead ([session 22](sessions/22.md)).

Card [21x-targets](sessions/21x-targets.md) types the named attribute
assignments: a quantity's target, modulus, tolerance or volconst, a method
instance's modulus and a variable's pdelta/pscale (`hooke.modulus := 0`).
They import as Assignment blocks with owner and attribute spelling kept.
The Program dock builds them with a Target picker whose attribute list
follows the owner's kind, and each choice has a working Manual link. The
author refuses wrong pairs and operators with the measured engine errors
3372, 3379, 3380, 3988 and 2380. The [real-engine gate](validation/21x-targets/checks.txt)
passes 21/21. Dock-built and handwritten programs print identical values in
the active engine and the CLI, and the published quantity state agrees. The
canonical knotty.fe read section sets the same moduli as the original.
knotty.fe and mylarcube.fe have 21 typed forms and no source-only one;
`roundtrip.opaque` fell from 88 to 67 in the
[acceptance tally](validation/21x-targets-acceptance/source-only-tally.csv)
(44/44). No row changes status (visual stays **69 of 80**). V01 contracts
pass 1295/1295 and the native smoke passes. The
[53-route regression](validation/21x-targets-regressions.txt) has zero
unexpected failures (roundtrip KNOWN).

Card [21x-arrays](sessions/21x-arrays.md) closes the read-section array
corpus gap: all 79 `program.arrays` source-only blocks are typed element
extra-attribute declarations; the four read-section constraint declarations
are typed too. The [real-engine gate](validation/21x-arrays/checks.txt) passes
18/18: handwritten and generated array programs both print `array 4 6`
and `array sum 6 9`,
Undo keeps the declaration AuthorId, and engine refusals for a partial
2-D print index, string-array assignment and element-typed arrays are
recorded. [Acceptance](validation/21x-arrays-acceptance/checks.txt) passes
44/44 with neither `program.arrays` nor `data.constraints` source-only.
The engine accepts a header array initializer, but there is no typed header
authoring form; [21x-array-headers](sessions/21x-array-headers.md) owns that
remainder. The row stays `partial_21x_arrays` and visual authoring stays
**69 of 80**. V01 contracts pass 1295/1295 and the native smoke passes.
The [52-route regression](validation/21x-arrays-regressions.txt) has zero
unexpected failures (roundtrip KNOWN); the
[affected routes rerun](validation/21x-arrays-targeted-rerun.txt) passes on
the final build.

Card [21x](sessions/21x.md) closes `program.variables` (`implemented_21x`).
The Program dock and importer type permanent `::=`, scalar real/integer/string
`define`, and comma-separated local declarations with individually bound
names; a local may hold text before it holds a number. The variable Manual
links reach the local HTML manual. The [real-engine gate](validation/21x-variables/checks.txt)
passes 15/15: generated and handwritten programs print identical values and
the permanent value survives `load`. [Acceptance](validation/21x-acceptance/checks.txt)
passes 44/44 and has no `program.variables` source-only row (66 before).
At that checkpoint arrays still had 79 source-only blocks and were
`partial_21x`; the 21x-arrays result above supersedes that count. V01
contracts pass 1295/1295. The
[full regression run](validation/21x-regressions.txt) passed 50 of 51 routes;
its only unexpected failure was a V12 assertion expecting the new typed
variable forms to remain opaque. That assertion was updated and the
[targeted rerun](validation/21x-roundtrip-rerun.txt) is KNOWN with zero
unexpected failures. Visual authoring is **69 of 80**; operational coverage
is **140 of 196**.

Card [21w](sessions/21w.md) closes `program.element_ops` (`implemented_21w`).
Every `set_attrib`, `setattrib` and `unsetattrib` keyword of
`src/command.yac` is a block choice, with measured element rules for set,
unset and `name.attr := value`. User extra attributes are set and assigned
by name with their indexes (`set vertex newx[2] 0`, `vv.newx[1] := x`).
A set, unset or element operation can act on the enclosing element itself
(`set ff color red`, `fix ff`). Valued unset (`unset vv constraint 1`),
quantity and method instance membership, and fix/unfix of a named quantity
or parameter are typed. So are the pops, raw averages, t1_edgeswap and
show_expr operations. `new_vertex`, `new_edge`, `new_facet` and `new_body`
are typed Expression nodes. Measured: set of axial_point/tetra_point/
triple_point is ERROR 1235 on every element type, set of an indexed extra
attribute with a where clause ends the CLI, and `show element_gen` enters
the graphics prompt. The author refuses all three with the reason. The
[real-engine gate](validation/21w-elementops/checks.txt)
(`--verify-element-ops`) passes 28/28. The author accepts exactly what the
CLI accepts on all 550 measured lines. 19 sample programs keep their bytes
and read in the CLI like the handwritten files. A program built with dock
widgets prints the same lines as a handwritten file in real engines and
the CLI. [Acceptance](validation/21w-acceptance/checks.txt) passes 44/44
with no `program.element_ops` tally row (242 before). The whole-model
`list topinfo`-style reports are labelled `program.action_blocks` (cards
21ap, 21aq, 21aa). V01 contracts pass 1295/1295, `git diff --check` is
clean and the native smoke check passes. The
[50-route regression](validation/21w-regressions.txt) has zero unexpected
failures (roundtrip KNOWN). Visual authoring is **68 of 80**.

Card [21v](sessions/21v.md) closes `program.selectors` and `expr.aggregate`

(`implemented_21v`). The Program dock enters facetedge generators and
subelement paths such as `edge[e].vertex[2].edge` and `ff.vertex[k].facet`
in a steps table, for foreach, set, element operations and attribute
assignment, plus `histogram`/`loghistogram` element operations. The
Expression dock builds aggregates over one element's subelements
(`sum(ff.edges, ...)`, `max(edge[1].vertex[2].facet, ...)`). Both docks
link to the local manual. The where-predicate membership tests
(`on_constraint`, `hit_constraint`, `on_boundary`, `on_quantity`,
`on_method_instance`) are typed too. They were the last corpus region under
this row. The ten sample programs V14 found refused now import, keep their
bytes and read back. In the CLI they define the same commands, which the
engine reprints identically (up to canonical braces). A program built with
dock widgets prints the same 66 result lines as a handwritten file in real
engines and the CLI. Measured: the subelement pairs 1214-1217 (allowed by
V10) are refused, the simplex limits 1402-1408 apply with a simplex target,
and a facetedge `on_quantity` crashes the CLI (refused). The
[real-engine gate](validation/21v-selectors/checks.txt)
(`--verify-selectors`) passes 31/31, and
[acceptance](validation/21v-acceptance/checks.txt) passes 44/44 with no
tally row for either row. V01 contracts pass 1295/1295, `git diff --check`
is clean and the native smoke check passes. The
[49-route regression](validation/21v-regressions.txt) has zero unexpected
failures (roundtrip KNOWN). Visual authoring is **67 of 80**.

Card [21u](sessions/21u.md) closes `data.metric`, `data.view` and
`data.display_defaults` (`implemented_21u`). A new Model settings group
enters a metric grid of formula cells or a conformal factor, `klein_metric`,
the view matrix, display origin, clip and slice planes in cells, and
`interp_bdry_param` and the zoom vertex and radius, each with a local manual
link. The [real-engine gate](validation/21u-metricview/checks.txt)
(`--verify-metric-view`) passes 39/39. `fe/metric.fe` and `fe/quadm.fe`
import as typed grids with no source-only region, and generated text
prints the same `%.17g` energies and METRIC dump as the handwritten files.
Dock edits of kept text (one cell, a new grid, a switch to
`conformal_metric`) equal hand-edited copies byte for byte. The entered
view values read back unchanged from the CLI and from a real engine's
state and geometry snapshots. Measured: `klein_metric` overrides a metric
(refused together), a Klein vertex outside the unit ball is error 2087,
and `high_boundary`/`high_constraint` are SYNTAX ERROR 1106 (refused with
guidance: they are derived read-only numbers).
[Acceptance](validation/21u-acceptance/checks.txt) passes 44/44; the tally
loses `data.metric` (5) and two `roundtrip.opaque` lines. V01 contracts
pass 1295/1295, `git diff --check` is clean and the native smoke check
passes. The [48-route regression](validation/21u-regressions.txt) has zero
unexpected failures (roundtrip KNOWN). Visual authoring is **65 of 80**.

Cards [21t1](sessions/21t1.md) and [21t2](sessions/21t2.md) close
`data.torus` (`implemented_21t1`) and `data.symmetry` (`implemented_21t2`).
The Model settings dock chooses the startup torus display (raw cells,
clipped, connected). The engine has these only as commands, so the mode is
written as the first read-section line, and a kept read program stays
byte-identical. The [21t1 gate](validation/21t1-display/checks.txt) passes
52/52. For each mode, the dock-generated `fe/twointor.fe` and a handwritten
copy publish the same display mode, facet counts (72/136/144), toggles and
`%.17g` energies in real engines. Imported direct `view_transforms` and
generators can now be edited in kept text: color, swap, values and count. The
[21t2 gate](validation/21t2-transforms/checks.txt) passes 27/27: the
dock-edited text equals a hand-edited copy byte for byte, and the CLI dumps,
`transform_count` and energies match.
Measured: `color black`/`color blue` share the engine's `SAME_COLOR`/
`SWAP_COLORS` slots and now warn. `double_axial_point` is not an engine
keyword (warning 2105, no flag); it stays exact text with guidance to use
`axial_point`. [Acceptance](validation/21t2-acceptance/checks.txt) passes
44/44 with neither row in the source-only tally; V01 contracts pass
1288/1288. The [47-route regression](validation/21t2-regressions.txt) has zero
unexpected failures (roundtrip KNOWN). The native smoke check passes. Visual
authoring is **62 of 80**.

Card [21t](sessions/21t.md) closes the V14 corpus gap for periodic and
symmetry models. A typed homogeneous matrix editor imports and emits all six
generators in `fe/phelanc.fe`; a vertex `axial_point` and numeric torus wraps
are editable. The [real-engine gate](validation/21t-periodic/checks.txt)
passes 79/79: `phelanc.fe` and `fe/twointor.fe` match generated source on
counts, periods and all 22 printed values through evolution, with phelanc's
original read program kept for its body-target setting. The
[acceptance corpus](validation/21t-acceptance/checks.txt) passes 44/44 and
has no `data.torus` or `data.symmetry` source-only tally row. Both coverage
rows remain `partial_21t`: the display modes and direct-transform/
double-axial cases have smaller [21t1](sessions/21t1.md) and
[21t2](sessions/21t2.md) cards. The [45-route regression](validation/21t-regressions.txt)
has zero unexpected failures (roundtrip KNOWN), and V01 contracts pass
1282/1282. The native engine smoke check passes. Visual authoring stays
**60 of 80**.

Card [21s](sessions/21s.md) closes `data.model_order` for Lagrange
edge and triangular facet point lists. Widget-built order-2 and order-3
films and an order-3 string match handwritten real-engine counts and
load/`g 5` energies within 1e-9. An engine dump after `lagrange 2`
imports 36 edges and 24 facets with no model-order source region.
Kept linear text inserts its generated interpolation vertices when the
order changes. The [real-engine gate](validation/21s-models/checks.txt)
passes 86/86, and [acceptance](validation/21s-acceptance/checks.txt)
passes 44/44 with no `data.model_order` tally entry. The full regression
run has 45 routes, zero unexpected failures (roundtrip has 11 known checks);
V01 contracts pass 1282/1282 and the native smoke check passes.
Visual authoring is **60 of 80**.

Cards [21q](sessions/21q.md) through [21q4](sessions/21q4.md) close
`data.legacy_energies` (**D-096 to D-100**). Gravity, Wulff, curvature and
conducting/insulating knot declarations have typed Model settings controls;
generated and handwritten sources match in the native engine. Obsolete
`surface_energy` is refused by the engine (1702), and bare `knot_energy`
belongs to the Quantities method editor; both receive explicit diagnostics
and guidance. The complete gate passes 55/55, acceptance 44/44, and this
row has zero source-only corpus regions. Regressions: 45 routes, 0 unexpected
FAIL (roundtrip KNOWN); V01 contracts 1281/1281; native smoke passes.
Visual authoring is **59 of 80**. See the [21r gate](validation/21r-physical/checks.txt).

Card [21r](sessions/21r.md) closes `data.physical_settings` and
`data.identity_metadata` (**D-101**). The Model settings dock now edits
physical scalars and switches and an N×N mobility tensor; it displays
imported header identity values and contextual metadata as read-only labels.
`SPRING_CONSTANT` in tankex imports as the canonical gap constant, and a
preserving edit keeps its original spelling. The native gate passes 30/30;
the patched and handwritten tankex both read back 0.75 and load at energy
2.1215339059327389. Acceptance passes 44/44, with zero corpus source-only
regions for either row. The full regression result is in
[21r-native/regressions.txt](validation/21r-native/regressions.txt).

Card [21p](sessions/21p.md) is closed (**D-095**). A compound quantity
(`function`, from the Expression builder under a new Quantity function
check context), a quantity's starting `lagrange_multiplier`, a method
instance's `element_modulus`, the three default method names and
`hessian_special_normal_vector` are typed fields, set with the Quantities
dock and the Model settings dock's Default methods and special normal
group. The method catalog gains generated gradient and Hessian columns
(14 rows have no gradient: info_only only, else error 1578), and the knot,
curvature and elastic families (74 methods) carry measured requirements
(2-D facets, the linear model, the elastic facet attributes, ackerman's
dimension). The rules are measured on the CLI (47 probes). Gate
`--verify-quantity-methods` 20/20: the browser equals basic_gen_methods[]
row by row; every family method in a soap-film cube, a string loop, without
its attributes and after `M 2` is refused by the author exactly where the
CLI refuses it (233/233); the compound and default-method fixtures built
with the widgets print and evolve like the handwritten files, and Apply
agrees. fe/mylarcube.fe without its define lines is now refused on open
(the engine refuses it too); the 21m route was adapted. Visual authoring
**56 of 80**, operational **140 of 196**. Regressions: 45 routes, 0 FAIL
(roundtrip KNOWN). `src/` and protocol v1 are unchanged. See [validation
summary](validation/21p-native/summary.txt).

### Closed phase-21 cards

| Card | Family | Decision | Gate | Visual authoring after |
| --- | --- | --- | --- | --- |
| [V13a](sessions/V13a.md) | Histogram form expression scope | D-078 | `--verify-analysis` 40/40 | 19 of 80 |
| [21a](sessions/21a.md) | Author model open, save, text/visual sync | D-079 | `--verify-model-text` 63/63 | 21 of 80 |
| [21b](sessions/21b.md) | Authoring identity and runtime binding | D-080 | `--verify-binding` 25/25 | 23 of 80 |
| [21c](sessions/21c.md) | Datafile lexical round trip, patch ownership | D-081 | `--verify-lexical` 55/55 | 28 of 80 |
| [21d](sessions/21d.md) | Datafile spelling aliases | D-082 | `--verify-aliases` 54/54 | 31 of 80 |
| [21e](sessions/21e.md) | Datafile macros, startup file references | D-083 | `--verify-macros` 49/49 | 33 of 80 |
| [21f](sessions/21f.md) | Internal variables, constants, named colors | D-084 | `--verify-internals` 18/18 | 36 of 80 |
| [21g](sessions/21g.md) | Matrix and special expression functions | D-085 | `--verify-special` 19/19 | 38 of 80 |
| [21h](sessions/21h.md) | String expressions | D-086 | `--verify-strings` 17/17 | 39 of 80 |
| [21i](sessions/21i.md) | Quantity values, attribute references | D-087 | `--verify-references` 21/21 | 41 of 80 |
| [21j](sessions/21j.md) | Constraint and boundary integrands | D-089 | `--verify-integrands` 32/32 | 43 of 80 |
| [21k](sessions/21k.md) | Element values and orientation preview | D-090 | `--verify-element-values` 27/27 | 47 of 80 |
| [21l](sessions/21l.md) | Element flags and qualifiers | D-091 | `--verify-element-flags` 19/19 | 48 of 80 |
| [21m](sessions/21m.md) | Extra attribute declarations | D-092 | `--verify-attributes` 20/20 | 49 of 80 |
| [21n](sessions/21n.md) | Parameters, tolerances and warning controls | D-093 | `--verify-tolerances` 17/17 | 52 of 80 |
| [21o](sessions/21o.md) | Evolution settings in datafiles | D-094 | `--verify-evolution-settings` 16/16 | 53 of 80 |
| [21p](sessions/21p.md) | Named quantity and method closure | D-095 | `--verify-quantity-methods` 20/20 | 56 of 80 |
| [21q](sessions/21q.md) | Gravity declaration | D-096 | `--verify-legacy-energies` 25/25 | 56 of 80 |
| [21q1](sessions/21q1.md) to [21q4](sessions/21q4.md) | Wulff, curvature and knot energies; obsolete declaration diagnosis | D-097 to D-100 | `--verify-legacy-energies` 55/55 | 57 of 80 |
| [21r](sessions/21r.md) | Physical settings and identity metadata | D-101 | `--verify-physical-settings` 30/30 | 59 of 80 |
| [21t1](sessions/21t1.md) | Torus startup display modes | - | `--verify-torus-display` 52/52 | 61 of 80 |
| [21t2](sessions/21t2.md) | View transform edits, color slots, double_axial_point | - | `--verify-view-transforms` 27/27 | 62 of 80 |
| [21u](sessions/21u.md) | Metric, view and display defaults | - | `--verify-metric-view` 39/39 | 65 of 80 |
| [21v](sessions/21v.md) | Selectors and aggregates | - | `--verify-selectors` 31/31 | 67 of 80 |
| [21w](sessions/21w.md) | Element mutations | - | `--verify-element-ops` 28/28 | 68 of 80 |
| [21x](sessions/21x.md) | Variables; arrays split to 21x-arrays | - | `--verify-variables` 15/15 | 69 of 80 |
| [21x-arrays](sessions/21x-arrays.md) | Read-section arrays; header initializer split | - | `--verify-arrays` 18/18 | 69 of 80 |
| [21x-array-headers](sessions/21x-array-headers.md) | Header real/integer arrays and partial initializers | - | `--verify-arrays` 27/27 | 78 of 80 |
| [21y](sessions/21y.md) | Definitions and command macros | - | `--verify-definitions` 27/27 | 72 of 80 |
| [21z](sessions/21z.md) | Output and flow control | - | `--verify-output` 35/35 | 74 of 80 |

Operational coverage stayed at **140 of 196** through these cards; the
operational card 21ad raised it to **146 of 196**. The
full closing paragraph of each card, the coordinator session and every
earlier phase (01 to 20, V01 to V14) are in
[STATUS-history.md](STATUS-history.md); read it only when a card names one of
them as background.

### Regressions for a phase-21 card

Run [validation/regressions.ps1](validation/regressions.ps1) (every route in
[validation/regression-routes.txt](validation/regression-routes.txt), four at
a time, about 90 s). Raw route evidence stays untracked under
`build-21-gui/regressions/`. Commit only the one-line-per-route result with
`-Summary planning/gui/validation/<card>-native/regressions.txt`, plus the
card's own gate directory. See the procedure in [session 21](sessions/21.md).

## Exact next task

Implement VP7 (Release refresh) using the viewport plan and its prompt in
[MODELING_IMPLEMENTATION_PROMPTS.md](../../MODELING_IMPLEMENTATION_PROMPTS.md).
The matching current installer is under `build-package-fm5-final/`, with
build provenance and hashes in the FM5 evidence. Public publishing has not
been requested. Preserve the historical release distribution and D-140's
installation acceptance and platform limits.
