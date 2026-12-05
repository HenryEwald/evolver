# Plan 2026-12-05 steps 1 and 2: evidence

Implementation of steps 1 (corner wetted area and energy) and 2 (solve
outcome in Results) of the
[design mesh implementation plan](../../2026-12-05-design-mesh-implementation-plan.md),
started at 3752cdc2 on `claude/sleepy-mendel-tq3jau`. The run was on Linux
(cloud container): Qt 6.4 scratch build of `evolver-gui-unit`. A local
copy got compatibility edits; the repository has none. The CLI was GCC
`bin/evolver` (headless, ignored by git). No pinned Windows kit was
available. Raw logs and build trees stay outside the repository.

## What changed

* **Corner seams.** A fully wetted, fixed rim shared by two wetted faces
  now adds its signed area to `wetted_area_*` and −σ cos θ · A to
  `wetting_*` through the quantity `volconst`. Each face and liquid counts
  it once. The rim is integrated as a circular arc whenever the seam is a
  circle: cylinder or cone cut normal to its axis, or sphere cut by a
  plane. A planar contact whose loops come out negative is reversed, so
  the sign carries through revolved (reversed) sketches and holes. If
  either side moves or wets only partly (offset, boundary, free face), the
  seam keeps the old reference-constant treatment. Results then flags it
  as *unresolved*.
* **Runtime parameters.** The engine evaluates `volconst` only at load. To
  keep it current, the generator emits `procedure fluid_corner_update` and
  attaches it with `on_assign_call` to every tension and angle parameter
  it uses. Editing θ or σ, whether at the prompt, through the GUI or in a
  sweep, re-weights the corner term. `dump` writes the procedure and the
  hooks.
* **Older datafiles.** A datafile without the new `fluid_report corners`
  line predates the fix. Results adds the corner wetting back as a
  reference constant, as before, and warns that the wetted area excludes
  the corner.
* **Solve record.** The generated `fluid_solve` publishes
  `gui_converge_reason/iterations/limit/tolerance/change/start/scale0/scale/energy/window`
  around its final convergence loop (standard loop or the 10-step window
  loop). Results shows a *Solve outcome* row with one of these kinds:
  limit, limit with collapsed step, tolerance, slow stall, collapsed,
  stopped, nonfinite, incomplete, not run, or unknown for older files. It
  also shows iteration, limit, change, tolerance, energy and step-scale
  rows. Other new rows: maximum relative volume residual, angle spread per
  wall, and, for multi-body studies, triple-junction height
  (count/mean/min/max). If the model changes after the solve, Results says
  so. Solver defaults are unchanged (step 3).
* **Interfaces.** MCP `results_get` gains `solve` and `volume_residual`,
  and the catalog goes to 1.34.0. Docs updated: user guide,
  `gui/README.md`, `doc/agent/fluid-statics.md`.

## Step 1 gate: template 09 (tank ring)

The seed was regenerated with the new generator. Energies are on
identical coordinates (seed, before any `g`). A0 is
`wetted_area_Water_Tank_0`, V is the ring volume.

| Case | A0 old → new | E old → new | ΔE | expected |
| --- | --- | --- | --- | --- |
| 45° | −1.568193583884 → 1.573399069706 | 1.998089576579 → −0.223351892500 | −2.221441469079 | −π/√2 = −2.221441469079 |
| 60° (runtime `theta_Water_Tank := 60`) | same | 1.673306051144 → 0.102509724349 | −1.570796326795 | −π/2 |
| 90° (runtime) | same | 0.889209259202 → 0.889209259202 | 0 | 0 (area still changes) |
| 45°, tension 2 (runtime) | same | — | −4.442882938158 | −2π/√2 |

* ΔV = 0 in every case (V = 0.416204605151).
* **Runtime changes** go through `on_assign_call`. A value set after
  load gives the same energy as a file generated at that angle.
* **Dump/reload at 60°.** E is −0.0398053886815219 before and
  −0.0398053886815259 after; A0 is identical. The hook survives the
  reload: setting 90° afterwards still changes E.
* **Independent closure.** On identical coordinates, A0 − (π + shoelace of
  the contact loop on the cap) = −2.9e−15 on the seed. After the solve,
  A0 = 2.161448559566 agrees with the closure to 1e−12. A truly closed
  cap mesh (`closeWettedFaces`) cannot run `fluid_solve` (ERROR 3005,
  singular constraint matrix). Its seed cap area, 1.570102, differs only
  by the rim-polygon deficit, 0.00139.
* **Unit suite `fluidCornerWetting`** (35 pass) covers:
  * 45°, 60° and 90° with a reversed revolved loop: area +π, wetting
    constant −cos θ · π, no reference constant left;
  * the `volconst` text and the update procedure and hooks;
  * a dry rim (no area, no update);
  * an isolated disk drop (zero offset).
* **`fluidContainers`** now expects the floor corner area π/L0² in the
  engine. `fluidResultsCorners` (7 pass) covers the current and older
  files, malformed `corners` lines and the unresolved warning.
* **Sweeps.** Template 09 has gravity, so its sweeps stay refused under the
  existing `gravityConstants` policy. The sweep path for corner designs
  could not run there. Parameter edits use the same `on_assign_call` path
  a sweep would use.

## Step 2 gate: CLI solve records (regenerated templates, `fluid_solve`)

| Template | reason | steps | change / tol | start → end E | scale0 → scale | Results kind |
| --- | --- | --- | --- | --- | --- | --- |
| 09 tank ring 45° | 2 limit | 2000 / 2000 | 1.045e−6 / 1e−7 | −0.535887 → −0.579096094944 | 0.103122 → 7.71e−4 | limit |
| 10 two-layer default | 1 tolerance | 1592 / 2000 | 9.98e−8 / 1e−7 | 2.268953224 → 2.260836606664 | 0.0189 → 1.92e−5 | **slow** |
| 17 tube 30° | 2 limit | 2000 / 2000 | 1.056e−4 / 1e−7 | −2.774595 → −3.683644874024 | 7.35e−4 → 1.75e−4 | limit |
| 17 tube 75° (`th := 75; recalc`) | 1 tolerance | 1328 / 2000 | 9.93e−8 / 1e−7 | 57.983003 → 57.969437655315 | 1.94e−3 → 1.47e−5 | slow |

* **09.** E = −0.579096094944 matches the audit's 1.642341 − π/√2, the
  pre-fix energy shifted by the corner term.
* **10.** E = 2.26083660666 and the junction line reads
  `count 152 mean 0.30072806721845363` (min 0.292938, max 0.307786). This
  matches the audit's slow stop (E = 2.26084, ring z = 0.30073). Results
  reports it as *slow* and warns: "a stall test, not an equilibrium
  certificate". The refined reference (z = 0.11625) stays a step-3 matter.
  Both bodies have V = target = 0.348265589169383.
* **17 at 30°.** E = −3.683644874024 matches the audit's cycle-0 value
  −3.683645. V = 0.2.
* **17 at 75°.** E = 57.969437655315 matches the audit's cycle-0 value
  57.969438. Mean angle 74.28° (spread 72.76–75.24°); closure check
  3.141592653590. The zero step scale the audit reports came after 100
  extra `g 200; V; u` cycles, outside `fluid_solve`. Results would then
  show the stored record plus "the model changed after this solve". The
  *collapsed* kind (scale ≤ 1e−4 · scale0) is tested synthetically.

`fluidSolveOutcome` (14 pass) encodes these four records, the synthetic
collapse cases, older files (unknown), not run, stopped and nonfinite. It
also covers parsing of the published `gui_converge_*` parameters, the
Solve outcome row and the merged warning. `fluidSolveRecord` (10 pass)
checks where the record is placed and its text for the standard and
window loops.

Deferred to later steps:
* The second-order angle estimator (R7); only the angle spread was added.
* A rejected-Newton stop reason. It needs the step-3 high-order path.

## Gates run

See `checks.txt` for the commands and counts.

## Not run / blocked here

* **Native Windows gates.** The pinned kit (Qt 6.8.3 + MinGW 13.1.0,
  TDM-GCC 10.3) is not in this container. These were not run:
  * real-window `--verify-*` routes;
  * `regressions.ps1`;
  * native builds.
  No Windows executable in `bin/` was rebuilt or copied. The ones there
  predate this change.
* **Template bytes and SHA256 baselines.** Every generated datafile changes:
  every one gains the solve record, cornered designs gain the corner
  terms, and multi-body studies gain the junction report. The frozen
  emission tests (`generatorGradient` exact template SHA256,
  `fluidSiEmissionCompatibility`) now compare after
  `gui/tests/legacyemission.h` removes exactly those additions. A
  pre-change build (3752cdc, same Linux toolchain) was compared against the
  stripped output:
  * All 17 templates are byte-identical when author IDs are normalized,
    except 09.
  * In 09, the body content constant changes in rounding only:
    `volconst −1.7300370026006519e−17` becomes `1.4867064014698866e−17`.
    The corner content is now integrated along the true arc.
  * With raw test author IDs, 01–08 and 14–17 are identical. 09–13
    consume deterministic test IDs in a different order, because the
    corner and record blocks allocate them.
  * On Linux, the failure set of these two suites is the same as before
    the change, except for these hashes and the 09 SI fixture.

  The following must be re-authored on the pinned kit:
  * the Windows SHA256 baselines for 09–13 (`generatorGradient`);
  * the 09 SI fixture;
  * the committed `gui/fluid/templates/*.fe` bytes, so the shipped
    templates carry the new blocks.

  Until then, a template datafile run without regeneration behaves as an
  older file: Results shows the outcome as *unknown* and keeps the old
  corner reference constant, with a warning. Applying the design
  regenerates it with the new blocks.
