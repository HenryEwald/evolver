# P11 restart: corrected homework vane geometry (D-198)

**Superseded, 2026-10-16 (D-205/D-206):** the vanes are modelled with zero
thickness and the reference is `fe/vanetank-zero-thickness.fe` with the seeds
W1–W4. The geometry below (D-198) still holds; the off-axis box seed, the
0.02-thick plates and the reference numbers in this file are history. Start
from [the ring handoff](PT2-ring-handoff.md) and
[the V25 results](PT2-ring-phaseA-V25-results.md).

Written 2026-10-14. Read this before any further PT2/Task 11 work. It
supersedes the "next steps" in `PT2-task11-handoff.md`; that file and
`PT2.txt` stay as history.

## What changed

The AAE518 Homework 3 vanes meet **on the tank axis** (an X seen from above).
Until 2026-10-14 `fe/vanetank.fe`, the plan's vane outline (Tasks 5, 6, 15)
and every GUI test built from it used vanes attached to the **cylinder wall**
(a strip with |r| >= 0.85). Every P11 number recorded before 2026-10-14
(V3 to V13, the loaded continuations, all diagnostics) is for that wrong
tank. Keep it as history; do not use it as evidence for the corrected tank.

Corrected geometry (RD = 1, z is the tank axis, cylinder |z| <= ZC = 0.6,
2:1 elliptic domes of height 0.5, apexes at z = +-1.1):

| Piece | Region in a vane's (r, z) half-plane |
| --- | --- |
| Cylinder | axial strip 0 <= r <= WV = 0.15; free edge at r = 0.15; does not touch the wall |
| Outflow dome (bottom) | whole sector z <= -0.6, axis to wall |
| Vent dome (top) | whole sector z >= ZVT = 0.95 (top 30% of the dome height), axis to wall |
| Strip in the lower vent dome | continues from z = 0.6 up to ZST = ZVT = 0.95, joining the cap (reading of the handout's side view) |

Confirmed by the user on 2026-10-14: the strip is continuous (`ZST = ZVT`),
completely straight, with perpendicular cap connections. Both the off-axis
bubble and the centred ring must be used for Part B/C. Coarse preview nubs
must be removed; they are not part of the vane outline.

Outline for an obstacle sketch on one half-plane, extended past the wall
(8 corners, counter-clockwise in (r, z)):

`(0,-1.2) (1.2,-1.2) (1.2,-0.6) (0.15,-0.6) (0.15,0.95) (1.2,0.95) (1.2,1.2) (0,1.2)`

With `ZST = ZC` it becomes two profiles: the lower piece
`(0,-1.2) (1.2,-1.2) (1.2,-0.6) (0.15,-0.6) (0.15,0.6) (0,0.6)` and the cap
`(0,0.95) (1.2,0.95) (1.2,1.2) (0,1.2)`.

## Approved reference state (`3d2cbedd`, 2026-10-14)

- Constraints 2 and 3, `vanef` and `vane_depth` use the axial-strip region.
- Constraints 2 and 3 use `abs(x)` (`abs(y)`) inside the region and
  `sqrt(x^2 + d^2)` outside. `sqrt` has a zero derivative at 0
  (`src/eval_all.c`), so a vertex placed exactly on a mid-plane (a refined
  midpoint, or an average of neighbours on both faces) could never be
  projected out; `abs` takes its + branch at 0. This is the hand-file
  counterpart of D-194.
- Seed: the box 0.1 <= x, y <= 0.6, -0.5 <= z <= 0.8 (12 triangles, volume
  0.325, so `FILL` starts at 0.94458). A centred cube would be pierced by the
  axial strip. The seed must lie off both vane planes: a symmetric seed put
  refined vertices exactly on x = 0 and exhausted FMAX in 90 seconds.
- `gomesh` is 4 global refinements (3072 facets) with `u` but **no `V`**:
  vertex averaging across a plate creates mid-plane vertices.
- `fe/vanetank-ring.fe`: same model with a centred torus seed (square
  annulus round the post, turned 0.1 rad). Experimental: stalls near area
  5.677 at fill 0.8 with zero-area facets and reaches FMAX in `gomesh`.

Both files load with `-w` and no warnings.

## Reference numbers on the corrected tank (2026-10-14, native CLI)

Script: `gomesh`; `setfill(0.8); relax(600)`; [`setbond(0.3)`]; then
`setfill(0.5); relax(600)` and `setfill(0.3); relax(600)`, with
`vanecheck(); report()` after each. Not converged where the step count is
600 (the cap).

| Run | Fill | Steps | Facets | Area | Energy | Gas centroid (x, y, z) |
| --- | --- | --- | --- | --- | --- | --- |
| Bo 0 | 0.8 | 600 | 7520 | 5.606790 | 5.606790 | 0.3753, 0.3756, 0.1496 |
| Bo 0 | 0.5 | 600 | 15398 | 11.956152 | 11.956152 | 0.2213, 0.2121, 0.1205 |
| Bo 0 | 0.3 | 600 | 18658 | 16.406746 | 16.406746 | 0.0878, 0.0675, 0.1104 |
| Bo 0.3 (+y) | 0.8 | 140 | 7398 | 5.607366 | 5.474045 | 0.3743, 0.3789, 0.1497 |
| Bo 0.3 (+y) | 0.5 | 600 | 15604 | 11.951016 | 11.739007 | 0.1932, 0.2410, 0.1280 |
| Bo 0.3 (+y) | 0.3 | 600 | 18658 | 16.393110 | 16.283559 | 0.0694, 0.0890, 0.1020 |

Every row: 0 vane crossings, every vertex within 1e-8 of the vane and tank
constraints, about 12.5 minutes per Bond number. The earlier run with `V` and the
`sqrt`-only formula converged Bo 0 fill 0.5 (580 steps, area 11.978) and
fill 0.3 (170 steps, 16.504), so removing `V` slows convergence.

Vanes off (same model with `VEPS := -10; VNEAR := -100; recalc`): Bo 0 areas
5.3806 (free sphere), 9.9112 and 12.4035 at fills 0.8, 0.5 and 0.3. The vanes
raise the area by 4%, 21% and 32%. The old wall-strip P11 energies at fill 0.5,
Bo 0.3 (about 9.95) match the vanes-off value (9.950), so the old vanes barely
acted.

## Restart correction inventory (implemented)

| File | Correction |
| --- | --- |
| `planning/fluid/2026-10-11-propellant-tank-plan.md` | Done 2026-10-14: outline, Task 6 values, Task 11 seed note, Task 15 template |
| `gui/tests/test_convexpieces.cpp:48` | homework outline corners |
| `gui/tests/test_obstacle.cpp` (lines 14, 39, 117, 128-130) | outline, closed-form reference, expected values from plan Task 6 |
| `gui/tests/test_obstacleunion.cpp:116` | wall-strip piece |
| `gui/tests/test_seedmesh.cpp` (`vaneProfiles`, `compareHandSeed`) | outline; the hand seed is now the S0/S1/SZ0/SZ1 box, not the `H0`/`Z0` cube |
| `gui/tests/test_tankphysics.cpp` (lines 118-170, 320-322, design builder) | generated design outline and seed; independent `pt11_*` checker formulas |
| `gui/fluid/seedmesh.cpp` (`seed_mesh=cube`, D-193) | off-axis volume-matched box plus centred ring matching both hand files |
| `gui/verify_tankreference.cpp` | valid (12 initial facets, 48 after one refine, >= 3072 after `gomesh`); fresh route passes |
| `gui/user-guide.html` | Done 2026-10-14: "cube" seed wording |

## Ordered restart status

1. Confirmed 2026-10-14: continuous straight strip (`ZST = ZVT`) and both
   off-axis and centred-ring starts for Part B/C.
2. Both reference files committed in `3d2cbedd`.
3. Listed GUI tests and generated box/ring seeds updated; pinned builds,
   affected units and real-window routes pass.
4. P11 settings re-frozen as V14, then V15 after the coarse-preparation
   crossing failure. Fresh V15 gates rerun; both topology audits FAIL as
   detailed below. No final acceptance bound was relaxed.
5. Remaining work: transition projection and convergence on the corrected
   geometry, including the ring's preparation cost. Keep the frozen failed
   histories; use a new settings version for changed schedules. Task 12 is
   unstarted and PT2 acceptance is not claimed.

## Replicating the reference runs (PowerShell, repository root)

```powershell
$env:EVOLVERPATH = "$PWD\fe;$PWD\doc"
.\build-native\bin\evolver.exe fe\vanetank.fe
```

Part B: `gomesh`, `csvheader`, `sweep(0.80,0.20,0.05)`. Part C in a fresh
session: `gomesh`, `setbond(0.3)`, `sweep(0.80,0.20,0.05)`. Exit with `q`
twice. A command file run with `-f file.cmd` must end with two `q` lines.

## Restart execution (2026-10-14)

The user confirmed continuous straight vanes and both seed topologies.
The two reference files are committed in `3d2cbedd`; unrelated staged work
was preserved. D-199 records explicit generated box/ring seeds and the
engine-only preview sampling correction. Fresh validation is recorded
under `planning/gui/validation/pt2-geometry-restart/`; older evidence remains
historical. V14's coarse pre-refinement motion aborted on deep crossings.
V15 refines the clear initial seed before relaxation; all acceptance bounds
remain fixed. Neither topology is accepted merely by approving its use.

Ring display note: its smaller automatic sampling box reaches the existing
32768-triangle preview budget at resolution 32. A fresh real-engine import
retains all 64 model facets; resolution 28 gives 31572 preview triangles without
truncation. The preview reports truncation explicitly. This sampling limit does
not alter the numerical mesh or relax any P11 physics bound.

## Completed restart gates

Pinned builds, 5181 unit checks, 1216 native obstacle probes, protocol tests,
ten final-build real-window routes (911/911) and the 22/22 staged package gate
pass; all 187 payload hashes match. The preview joins are straight within the
frozen .004 display bound (measured maximum .001953). Installer lifecycle
stopped at the existing-installation guard; no clean-machine result.

V15 physics remains unaccepted: box audit 15 failures, ring audit 27 failures.
Free sphere and Bo5 pass. Box Bo0 comparisons and replay agree within the
unchanged bounds, but WARNING1055 and fill.8 convergence fail. Bo.3 generated
has one completed row before timeout; completed reference/replay have fatal
warnings and replay fill.5 remains unconverged. All six ring histories time
out; generated/replay Bo0 have matching, unconverged fill.8 rows. Twenty-two
available rows, frozen settings and model/command/log/CLI hashes are in the
compact restart evidence. Next work is transition projection and convergence
on this geometry, with both topologies; Task12 remains unstarted.
