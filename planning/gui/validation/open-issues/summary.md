# Open issues relay: summary (2027-01-01)

**Integration follow-up.** The counts and decisions below describe the relay
at handoff. [Integration checks](integration/checks.txt) record the resolutions
of FIX-515, FIX-739, FIX-741 and FIX-747 through FIX-749 on top of Beta 1.4.

Branch `claude/open-issues`. Not merged and not pushed. Baseline: `build-baseline/` (ae5874ac), record in
[baseline/checks.txt](baseline/checks.txt).

## Entries per state

The 25 groups hold 215 entries: 168 at the start and 47 found during the work (FIX-700 to 746).

| State | Entries |
|---|---|
| Verified | 211 |
| Invalid (FIX-467) | 1 |
| Blocked, decision of the user (FIX-515, 739, 741) | 3 |
| Duplicate | 0 |

Left open, new from the closing checks: FIX-747, 748 and 749.

## Decisions needed

- **FIX-515**: should a named `gravity_method` instance use the body densities, as the inline form does?
  (A, recommended) yes, as the manual says; existing files with a named instance then change their energy (no
  sample in `fe/` has one). (B) keep density 1 and document the exception.
- **FIX-739**: `uniform_knot_energy` on a part of the vertices depends on their numbers. Recommended: refuse a
  quantity that does not cover whole curves, with an error. Other choice: define a partial energy.
- **FIX-741**: a drop that grows into a sharp corner has no vertex on it and does not settle. (1, recommended)
  Checks warns about a Drop, Blob or Bridge that starts beside a sharp corner. (2) A choice that puts the shape in
  a given corner. (3) The solve stops when a contact edge crosses a corner.

## Left open

- **FIX-747**: the model editor does not hold an attribute with a function. The engine reads it since FIX-473, and
  the editor no longer says that it does not.
- **FIX-748**: route `platform-toggles` failed twice after `debug off` and passed the next 11 runs. Cause not known.
- **FIX-749**: route `early-fixes` fails 14 checks (Browser check boxes, Tank and Gas icons), on the baseline too.

## Numbers that changed, and why

Details and exact values are in the `checks.txt` of each group folder here.

Numbers of `fe/` samples and lessons that change although the input was already accepted:

| Where | Before | Now | Why |
|---|---|---|---|
| 11 of 32 samples after `g 5; r; g 5` (addload_example, catbody, crystal, cube, phelanc, simplex3, slidestr, tankex, vanetank, vanetank-ring, vanetank-zero-thickness) | | 21 others give the same digits | FIX-518 to 521: one residual scale and the same instance sums in every pass, so the step path differs |
| `cube.fe`, `g 5; r; g 5` energy | 4.9074906159670109 | 4.907498402414987 | the same; route `startup` renewed |
| `cube.fe`, `g 10; r; g 10` energy | 4.9046537626605211 | 4.904653762656122 | the same |
| Hessian lessons, final energy | 3.8909154084669 | 3.89091753519153 | FIX-743: the same; with `hessian_normal` on, the end depends on the path |
| `crystal.fe`, `total_area` | 3.4176 | 5.5351 | FIX-575: Euclidean area, not the Wulff energy |
| `vanetank-ring.fe` energy | | last digits | FIX-727: area of very thin facets |
| Parity of catbody6, simplex3, tankex5, sleeve, dbubble, vane, tube against the baseline | | energy differs by up to 1.7e-4 relative | FIX-518 to 521 only (checked by builds before and after that commit) |

Values that were wrong and are now right (each was compared with an exact value, differences or a second method):

| Group folder | What changed |
|---|---|
| residuals, current-values | residual scales; a published value that is old is marked stale (D-304); `recalc` renews info_only quantities |
| gravity, integrals, lagrange, functions | gravity and general integrals (reversed elements, 4D, vertex attributes), Lagrange model values, `sinh`/`cosh`/`acosh` range and small arguments |
| elastic | SVK and neo-Hookean energies with mixed declarations, reversed facets and small displacements |
| metrics, strings, symmetry, torus-pairs | metric and Klein measures, string curvature (right angle 2.33333 or NaN, now 4.66667), forces and Hessians across symmetry wraps, torus pair energies (5.23598775598, now 2.61799387799) |
| knots | knot energies that depended on declaration order or vertex numbers (tetrahedron, power 4: 46.765, exact 20.25) |
| wulff, popping, phases | Wulff area and energy with normals down, popping results, phase boundary tensions |
| design | Tube walls hold free liquids, contact lines keep a vertex on each corner, pinned edges stay |

Speed (6eebc4b8, `bench.ps1` alone, one thread, 28 models): geometric mean 1.013 CPU and 1.012 wall against the
baseline; all within 5 percent but simplex3 (1.07 CPU, a model whose results change).

## Closing checks

Built from scratch, the relay's build trees deleted first. All five programs in `bin/` match the builds. Fixes made
by the closing checks: the `moments_get` warning and its conformance check, the editor's message for a function
attribute, and the expectations of routes `startup` and `ide-port-attributes`.

| Check | Result |
|---|---|
| CLI smoke, threaded Hessian, `test_real_engine.py` | pass |
| Unit suites | 514 suites, 18857 passed, 0 failed |
| `scripts/*-check.py` with `method-check` and the channel fixtures | all pass |
| `determinism.ps1 -Values -Threads 1,2,3,4,8,16` | identical on all models |
| `gate.ps1 -Level phase` | 39 of 40; parity differs on the seven models above |
| MCP conformance | 11 groups pass |
| `consistency.ps1`, `layout.ps1` | pass; `consistency.ps1` warns "Unassigned" for 28 closed entries |
| GUI routes, all but `channel-physics`, on separate desktops | pass, except those below |
| `channel-physics`, the 24 groups with a baseline result | all pass |

Route failures that remain:

- `early-fixes` 53 of 67 (FIX-749), on the baseline too.
- `agent-drive` 41 of 42, `agent-overlay` 85 of 86, `ui-real-input` 23 of 24: each the one check that reads the
  cursor, which a separate desktop does not have; on the baseline too.
- `camera-commands`, `memory-diagnostics`, `navigation` failed with eight windows at once and passed alone.

The six route failures of the baseline record (`tutorial-p5`, `fluid-sweep`, `sketch-tools`, `tutorial-coach`,
`control-help`, `agent-drive`) are gone except the cursor check of `agent-drive`.

## Not run

- `channel-physics` groups circle-20-add1, circle-20-add2, circle-40-add1, circle-60-add1, ellipse-30,
  sleeve-oracle, stability-plug, gap-plug, gap-plug-g0, gap-plug-g1, gap-sleeve, gap-sleeve-g0, gap-sleeve-g1,
  limit-20, limit-40: each needs more than 45 minutes (1 to 10 hours) and has no baseline result.
- Checks that need the user's desktop (real mouse and keyboard input): they would take the cursor.
- The STEP part of the CAD lesson: the worktree does not build `evolver-cadimport.exe`; the walk logs SKIP.
- `bench.ps1` on the final commit: no numerical source changed after the engine record.
- Installer packaging: the executables changed, so the recorded package hashes no longer hold.
