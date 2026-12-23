# Handoff: zero-thickness vane workflow plan (2026-10-16)

**Continuation:** the planning work described below has now been written as
[Tasks 1-22](../2026-10-16-zero-thickness-vanes-plan.md) and
[execution prompts](../zero-vanes-prompts.md); D-207-D-209 and continuation links
are recorded. Read [the probe receipt](../../validation/ZV-plan-probe.md) for the
new CLI rerun: exit 0 with E 5.5805880189 and liquid z -0.0020125008, both
within the requested tolerances, but mesh/convergence validity checks fail.
The original state below is preserved as the source of the plan. No generator
or UI implementation, temporary build edits or commits were made in this pass.

## Where things stand

- **Phase A accepted** (D-205, D-206). Evidence docs updated this session:
  `planning/fluid/validation/PT2-ring-phaseA-V25-results.md` (new), DECISIONS
  D-205/D-206, STATUS top entry, plan banner, handoff, V25 settings outcome,
  V16/V17, V18-V24 and geometry-restart pointers. Nothing committed.
- **User chose the recommended workflow** ("go with the recommended"): Option A
  (vane outline sketched in the vane plane, Obstacle role with Thickness "Zero
  (vane)", generator derives sector locks and windows) plus Option C's seed map
  as the seed control (no separate Split command, no Browser > Seeds group).
  Mockup page: https://claude.ai/artifact/U7e2z9RhJtWCrEtfAjkEYG
- **User then asked:** flesh out the implementation plan so models like Codex
  GPT-6.1 Sol at medium effort can implement it; check context/tool limits; be
  specific about visuals. **The plan file is NOT written yet.** That is the next task.

## Verified drafts in this folder (not compiled into the build)

These compiled against `build-21-gui` and passed (61 checks), then were moved
here so the working tree stays clean. Transcribe them into the plan as Tier A code.

| File | Becomes | Verified |
|---|---|---|
| `vaneset.h/.cpp` | `gui/fluid/` | radial vanes, window rectangle derivation, constraint names/formulas equal the hand file (`zv_lock_1..4`=ypos,xpos,xneg,yneg; `zv_plane_1/2`=yzero,xzero; `zv_win_1..4`=xpv,ypv,xnv,ynv; `zv_height`=vz) |
| `seamseed.h/.cpp` | `gui/fluid/` | sector split of an annulus profile, centre-fanned faces, per-element tags; W4 equals the hand seed exactly (32/96/64, every vertex/edge/triangle tag); W3/W2/W1 counts 38/108/72, 30/84/56, 22/60/40; presets match PT2-ring-seeds.cjs |
| `seamprogram.h/.cpp` | `gui/fluid/` | generated Evolver procedures (V25c schedule), FLUID_SEAM_AUDIT parser, row-state classifier; text imports as typed Program blocks with zero opaque blocks |
| `test_zerovanes.cpp` | `gui/tests/` | suites `fluidVaneSet` (20), `fluidSeamSeed` (25), `fluidSeamProgram` (16) |
| `zz_seamemit.cpp` | throwaway probe | writes a full zero-vane datafile from the units (no generator); produced `probe-W2.fe` |
| `probe-W2.fe`, `load.cmd`, `row.cmd`, `row-W2.log` | evidence | probe loads in `build-native/bin/evolver.exe` and the procedures run. `row.cmd` (W2, Bo 0, fill 0.8: `fluid_prepare(0.8); fluid_relax(2000); fluid_polish(1500)`, 5m51s): **E 5.580588 vs V25c 5.58068 (0.002%), liquid z -0.0020125 vs -0.0020, x/y -0.0919 vs -0.0919: physics matches.** But the audit is **not valid**: edge spread 4689, area spread 6370, not converged (polish hit its 1500 cap), 4620 facets; V25c's W2 row converged in 170 steps with spreads 5.2/9.8. Investigate before the plan freezes Task 9 (compare cap faces and meshmaint behaviour with the V25c W2 seed from `PT2-ring-seeds.cjs`; check which elements are tiny, e.g. `histogram(edge, length)` after the run). |

To rebuild the drafts: copy the four source pairs into `gui/fluid`, the test into
`gui/tests`, add one temporary line to `gui/CMakeLists.txt`
`target_sources(evolver-gui-unit PRIVATE fluid/vaneset.cpp fluid/seamseed.cpp fluid/seamprogram.cpp tests/test_zerovanes.cpp)`,
build `evolver-gui-unit` (Qt 6.8.3 / GCC 13.1 PATH, see gui/README.md), run suites by name.

## First job next session

Find why the probe's W2 mesh degenerates (spreads 4689/6370) while V25c's W2
stayed at 5.2/9.8 with the same physics, and fix it in `seamseed.cpp` or
`seamprogram.cpp` (re-run the three unit suites afterwards). Then write the plan.

## Facts found this session (put them in the plan)

- **Codex limits:** GPT-6.1 Sol in Codex: 500K default context (max ~1M), 128K
  output; default `tool_output_token_limit` 12,000 tokens per tool call. Rules:
  filter build output (errors/warnings, last 40 lines), run unit suites by name,
  read files by line range, keep route checks.txt compact, briefs <= ~600 lines
  of code to read. Medium effort needs complete code for pure logic and exact UI specs.
- **Program importer:** `u 3`, `V 3`, `g <variable>` import as opaque (refused by
  `appendProcedures`); use `u; u; u;`, `V; V; V;`, `for (gg := 1; gg <= steps; gg += 1) { g 1; };`.
  Everything else in the hand file (define arrays, foreach, delete edge, normal_motion, printf, sum) is typed.
- Evolver `permload`/`load` exist, but seed sweeps should use disposable engines
  (model on `gui/authoring/validation.cpp` DisposableValidation, 141 lines) so the
  user's applied model is never reloaded.
- `FLUID_SWEEP` parser needs exactly 14 fields; add a separate
  `FLUID_SEAM_AUDIT` line (19 fields) printed after each row; crossings column
  carries `fluid_audit_failures`.
- Model constraint labels may be identifiers (`zv_lock_1`); tank stays label `1`.
- Mesh preview already colours equality-constrained edges teal (contactLines), so seams show.
- `freebody.cpp` obstacle loop lines 331-437: zero-thickness branch goes after the
  finite check (line ~380): move the copy-count/axis parsing (lines 396-418) up,
  then record `zeroPlates/zeroFeatures/zeroAxisPoints/zeroAxisDirections/zeroCounts`
  in `FreeBodyConstraints` and `continue` (no plate constraint).
- Extrude extent: in `profiles.cpp` line 447 replace `e.length(f.distance)` with a
  helper that reads `dims["extent"]` (distance|volume|fill) and `dims["extent_value"]`;
  fill uses domed-tank volume pi R^2 (L + 2/3 R (low+high)); gas volume = (1-fill) V_tank.
  Command dialog: add Choice field `extent`, relabel `distance` by extent, rebuild rows
  on change (as `axis_source` does in `commanddialog.cpp:134-141`).
- Generator: new `zerovanegen.h/.cpp` with `zeroVaneDesign`, `zeroVaneLayout`,
  `generateZeroVanes`; dispatch in `generateEffective` (generator.cpp ~line 954)
  instead of generateBodies/canonical/obstacleHooks/integrateSweep; call
  `addBodyMoments` inside; `GeneratedStudy::SeamInfo seam` for Results. v1 limits:
  dimensionless, one Gas Extrude annulus, one DomedTank, one zero obstacle,
  copies >= 2, rectangular window, no plate obstacles mixed.
- Document keys (dims, written only when non-default): obstacle `thickness=zero`;
  gas `extent`, `extent_value`, `seed_state` ("keep=1101;open=1100"),
  `seed_variants` (lines "name|state|0/1"); `SweepSettings.pushSteps` (JSON
  `push_steps`, default 30).
- Visual tokens (gui/theme.cpp dark): window #1b1e24, panel #22262e, raised
  #2b3039, border #3a404b, text #e6e9ef, muted #a3abb8, accent #4c9aff,
  selection #ffd21a, warning #f5a524, error #f05252, edgeConstraint (seams)
  #39c5bb; obstacle #ffb454 alpha 0.4; fluid #4b9cdb alpha 0.55; finish green #3ecf8e.
- Plan format: see memory `plans-for-codex-sdd` and
  `git show ff183f0c:DESIGN_REDESIGN_PROMPTS.md` (pruned prompts model) plus
  `planning/fluid/archive/2026-10-06-design-workspace-redesign-plan.md` header.

## Planned task list (write as `planning/fluid/archive/2026-10-16-zero-thickness-vanes-plan.md`)

ZV1 (model, CLI evidence): 1 records D-207 (workflow), D-208 (disposable-engine
seed sweeps, FLUID_SEAM_AUDIT), D-209 (typed program text, display arrays);
2 VaneSet (A); 3 seam seed (A); 4 seam program (A); 5 freebody zero branch (B);
6 extrude extent geometry (B); 7 zero-vane generator (C, or B if verified code is
written first); 8 hand-equivalence generator test (B); 9 CLI gate script
(node, `ZV1.txt`) vs V25c rows W2 Bo0/Bo0.3 f0.80 and W4 Bo0 f0.20 -> checkpoint.
ZV2 (Design UI): 10 Obstacle Thickness + Derived constraints block; 11 Extrude
Extent field; 12 Design scene (clipped vanes, teal windows, seed preview with
amber caps); 13 seed map widget (C); 14 Gas Properties seed map/presets/variants;
15 route `--verify-fluid-vanes` + captures 1/1.5/2 + pixel checks -> checkpoint.
ZV3 (sweeps): 16 SweepRow seed/state + audit parsing + CSV + band from valid rows;
17 pushSteps + Starting shapes; 18 seed sweep runner (C); 19 Results table/plot;
20 template 15 + user guide; 21 route extension -> checkpoint.
ZV4: 22 coverage, regression list, full batch, numerics, package, STATUS.
Also write `planning/fluid/archive/zero-vanes-prompts.md` (controller/implementer/reviewer
prompts adapted from the pruned DESIGN_REDESIGN_PROMPTS.md, with the Codex limits).

## Working-tree notes

User's own uncommitted work (D-204 live geometry etc.) is in the tree; do not
commit or revert it. Before implementation, the user commits or stashes it and a
branch `zero-vanes` is created.
