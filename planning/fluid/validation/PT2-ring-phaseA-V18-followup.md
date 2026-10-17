# PT2 ring Phase A — mesh and stability follow-up, V18–V24

**Outcome, 2026-10-16:** V25 explained the Bo0.3 collapse (the ring is the
wrong seed there; the bubble wants to leave that window), and Phase A was
accepted by user decision on the V25c model with several seeds (D-205). See
[the V25 results](PT2-ring-phaseA-V25-results.md). This record stays as
failed history.

2026-10-15. **FAIL / NOT ACCEPTED.** Continues [Phase A](PT2-ring-phaseA.md).
The zero-thickness ring, vertical=z and CLI-only scope remain in force.
No numerical model, native executable, generator, GUI, bridge or protocol
source changed. No tolerance was loosened. No Phase B/C acceptance or commit.

## What this resolved

V18 maintenance can produce a good-quality Bo0/fill0.8 torus, but its first
600-step preparation fails. A separately recorded additional 70-step settling
call passes the energy/volume/mesh bounds at that one point. It is not a
replacement successful preparation or an accepted reference sweep.

Unfiltered short-edge deletion in V18 then loses the torus handle at Bo0.3:
Euler characteristic changes from 0 to 2 and one unused fluid vertex remains.
Zero degenerate facets in the final engine audit do **not** make that mesh
valid. V19 adds a common-neighbour filter before deletion and checks Euler
after every attempted deletion; V20 also maintains during the Bond ramp.
Both preserve closed genus-one topology, but neither fixes the collapsing
facets or reaches an acceptable equilibrium. Do not promote V18 maintenance
into the hand reference or generator.

Normal-mode Hessian probes find negative eigenvalues, but the bounded saddle
step finds no downhill move. Refined Ritz iteration does not fully converge.
Simple explicit transverse deformations raise area and fail volume accuracy.
There is therefore **no demonstrated admissible downhill mode and no proof
of physical instability**. Mesh degeneration alone cannot settle that question.

## Settings and reproduction

Settings were recorded before the corresponding runs:
[V18](PT2-ring-phaseA-V18-settings.md), [V19](PT2-ring-phaseA-V19-settings.md),
[V20](PT2-ring-phaseA-V20-settings.md), [V21](PT2-ring-phaseA-V21-settings.md),
[V22](PT2-ring-phaseA-V22-settings.md), [V23](PT2-ring-phaseA-V23-settings.md),
[V24](PT2-ring-phaseA-V24-settings.md). Every process has a 900-second budget.
Raw logs/dumps/JSON remain local under `.sdd/tank/phaseA-v18/`.

The [runner](PT2-ring-run.cjs) uses the existing native CLI, EVOLVERPATH=fe;doc,
command files ending in two q lines, hidden Windows subprocesses and a fixed
timeout. It refuses to replace an existing summary. Run from the repository
root, for example with a fresh label:

```powershell
node planning/fluid/validation/PT2-ring-run.cjs fresh-prepare planning/fluid/validation/PT2-ring-phaseA-V18-prepare.cmd fe/vanetank-zero-thickness.fe
```

Preparation creates `prepare.dmp`; V18-settle reads it and creates `settle.dmp`.
V18-bond, V19-bond, V20-bond and V21/V22-stability independently read settle.dmp.
V23-saddle, V23-refine and each V24 command independently read v22-stability.dmp.
Commands have fixed dump destinations: archive the entire raw directory before
replaying the chain, to preserve the earlier snapshots as well as summaries.

The initial V18 command parse failed because `quiet` is a reserved identifier;
it was renamed before any evolution. That failed launch is preserved locally
as prepare-syntax. V21 failed ERROR1606 because reload invalidates pressures;
V22 explicitly adds g1 and reports its effect. These are retained failures.

The CLI and model hashes differ from the historical V17 receipts. V17 numbers
are historical context; V18–V24 use one unchanged executable and source model.
Current inputs, commands and audit-script hashes are in
[receipts](PT2-ring-phaseA-V18-receipts.md).

## Numerical probes

All rows have fill0.8. B/M/D = engine violating vertices / unassigned vertices /
facets with area<=1e-12. Steps are final relax calls, excluding preparation and
Bond ramps. Relative volume bound remains1e-7; spread bounds remain10/100.

| Probe | Bo | Final steps / energy stop | Facets | Energy | Liquid z | B/M/D | Edge / area spread | Rel.volume error |
|---|---:|---|---:|---:|---:|---|---|---:|
| V18 preparation | 0 | 600 / no | 3824 | 6.29521899078 | 3.94134450e-11 | 0/0/0 | 5.51903 / 7.34361 | 4.18759803e-6 |
| V18 separate settling | 0 | 70 / yes | 3824 | 6.29515739906 | 2.09838147e-10 | 0/0/0 | 6.98373 / 9.15981 | 7.25550784e-11 |
| V18 Bond ramp + relax | 0.3 | 600 / no | 3312 | 5.42697212716 | -0.0214314373 | 0/0/0 | 59.0945 / 2435.58 | 2.55616686e-6 |
| V19 link-filtered deletion | 0.3 | 600 / no | 3860 | 5.48987092856 | -0.00372315070 | 0/0/14 | 7.61650740e8 / infinite | 0 |
| V20 maintenance during ramp | 0.3 | 600 / no | 3778 | 5.50018892614 | -0.00337960306 | 0/0/12 | 2.31333897e9 / infinite | 0 |

No row above accepts Phase A. V18 settling's transverse liquid coordinates
are below4e-11/3e-10 RD. The Bo0.3 buoyancy sign is correct in all three probes.
Their liquid centroids are failed-mesh observations, not equilibrium ranges.

## Independent mesh audit

The [audit](PT2-ring-audit.cjs) reconstructs directed triangle loops, edge uses,
vertex links, connectivity, Euler characteristic, signed volume, constraint
memberships, convex sectors and strict vane-plane crossings from dump data.
It also rejects isolated fluid vertices and unused fluid edges. It treats
seam equality/window memberships as implying the appropriate sector locks.
Cross-product areas are independent of Evolver's area calculation. This is
not a general triangle self-intersection detector or an equilibrium test.

| Snapshot | Used fluid V/E/F | Euler | Isolated vertices | Topology/tags/constraints/crossings | Independent edge / area spread |
|---|---|---:|---:|---|---|
| Load | 32/96/64 | 0 | 0 | pass | 4.24264 / 5.75929 |
| V18 prepare | 1912/5736/3824 | 0 | 0 | pass | 5.51903 / 7.34361 |
| V18 settle | 1912/5736/3824 | 0 | 0 | pass | 6.98373 / 9.15981 |
| V18 bond | 1658/4968/3312 | **2** | **1** | **fail** | 59.0945 / 2435.58 |
| V19 bond | 1930/5790/3860 | 0 | 0 | pass | 7.61650759e8 / 3.10698871e9 |
| V20 bond | 1889/5667/3778 | 0 | 0 | pass | 2.31332246e9 / 1.35587067e10 |

V19 and V20 have engine D=14/12; the independent cross-product audit of the
serialized coordinates counts0/5 below1e-12. This near-collinear numerical
discrepancy is unresolved and cannot waive either failure: both area spreads
exceed100 by many orders. Engine values remain the acceptance authority.

All V19/V20 Euler trace samples remain0, including each ramp substep and each
attempted deletion. V19 skips702 candidates under its link filter; V20 skips667.
The common-neighbour test is a guard, not a substitute for the complete audit.

Both collapsed regions are in the -y sectors. V19's quadrant gas volumes,
computed by oriented tetrahedral sums, are0.576162749,0.576047380,
0.0103395518,0.0103115771 (Q1 through Q4). V20's are0.574047478,
0.574397776,0.0123884756,0.0120275278. Plane closure terms vanish because
the quadrant planes pass through the origin. This locates the thinning;
it does not prove that the torus must physically pinch off.

## Stability and explicit deformations

V22's g1 changes energy6.29515739906 ->6.29515633182 and restores relative
volume residual7.2555e-11 ->1.8932e-16. The probes themselves leave the
reported energy, area, centroids and topology unchanged.

| Probe | Result | Interpretation |
|---|---|---|
| V21 first eigenprobe | ERROR1606, pressures invalid | no stability result |
| V22 eigenprobe at -1e-6,0,+1e-6 | each4 negative /0 equal /1907 positive relative to shift | coarse normal-mode negative directions |
| V22 ritz(-0.01,6) | -0.0400330518536,-0.0240916987111,-0.0124673216673,-0.0124673206597,+0.0049875923790,+0.0049875971785 | 50 iterations; last change3.57403e-12 |
| V23 saddle0.05 after g1 | reported lowest -0.00570700330429; stepsize0 | **no downhill deformation obtained** |
| V23 refined eigenprobe0 |18 negative /0 equal /7629 positive | refined surface only partially settled |
| V23 refined ritz(-0.0025,6) | first pair -0.00223578876427,-0.00223578876408 | **1000-iteration limit**, last change4.1456673e-5; remaining values unconverged |

V23 saddle leaves energy at6.29515570962511 while reported area changes by
2.632495e-8. Its stale energy/area discrepancy and zero step do not support a
downhill claim. The probes use hessian_normal and metric_conversion off;
eigenvalue magnitudes are mesh dependent. Active one-sided constraints and
the incomplete stationary solve also limit a physical stability conclusion.
No symmetry or per-quadrant volume conditions were added to suppress a mode.

V24 independently tests y -> y+delta*y^2 without g or remeshing, from V22's
snapshot. Baseline area=6.29515633182052. All four increase area and fail the
physical volume bound after projection; none is a valid downhill example.

| Delta | Area after projection | Rel.volume error | Edge / area spread |
|---:|---:|---:|---|
| -0.02 | 6.29586768512 | 5.11428800e-6 | 6.98993 /9.28946 |
| -0.01 | 6.29547888578 | 2.55714394e-6 | 6.98875 /9.22670 |
| +0.01 | 6.29547888631 | 2.55711901e-6 | 6.98897 /9.22698 |
| +0.02 | 6.29586768618 | 5.11423813e-6 | 6.99015 /9.28975 |

Snapshot relax_iters/converged/change values printed in V21–V24 are inherited
from the earlier settling call. These diagnostics do not run relax and must
not be reported as newly converged rows.

## Checks and next work

- CLI smoke passes: cube energy6 ->4.90465376266204. No native rebuild needed.
- Independent audit run on13 snapshots:12 retain topology/tags/constraints;
  V18 bond fails. Ten pass independent mesh quality; all three Bond0.3
  snapshots fail. This does not validate volume or equilibrium convergence.
- Five intentionally damaged local dumps are rejected: reversed facet,
  missing sector tag, missing seam window, wrong-side vertex, isolated vertex.
- Node syntax checks pass for both scripts. All new Evolver command files
  end in two q lines. Link, whitespace and final diff checks are recorded
  with the receipts.
- NOT RUN: full new20–80% sweeps, new axial explorations, GUI orientation
  captures, generator changes, Phase B/C, Task15/16 or packaging. The single
  fill0.8/Bo0.3 prerequisite still fails; full sweeps would not establish a
  reference. Existing V16/V17 failures remain preserved.

Next: validate a **feasible, volume-preserving mode** with explicit projected
coordinates and freshly recalculated energy, compare independent +/- steps
from one saved state, and check the active one-sided constraints. Resolve the
zero-step saddle/area discrepancy before interpreting its output. If no
downhill mode is established, test topology-preserving mesh redistribution
around the -y window contact without deleting a noncontractible cycle.
Every changed schedule gets a new settings version. Keep the original bounds;
do not add symmetry, centroid pinning or quadrant-volume conditions to force
a ring. Repeat a fresh preparation before any eventual sweep acceptance.
