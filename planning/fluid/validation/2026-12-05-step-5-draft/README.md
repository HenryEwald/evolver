# Plan 2026-12-05 step 5: unfinished drafts (not applied)

Step 5 has not started in application code. The previous session stopped after
step 4, as requested, and left these drafts. Nothing here is built into
the GUI. The next session reviews them and either applies them or replaces
them.

## Files

* `concus-finn.patch` adds an informational Concus–Finn advisory. It applies
  cleanly with `git apply` on top of step 4. It has no unit tests yet.
  * `WettedSeam` and `wettedSeams(d, solids)` are in `junctionchecks`.
    A seam is two planar liquid faces lying wholly on two non-parallel
    planar wall faces that share two loop points. Faces count as on a wall
    within extent·1e-8 (`onConstraintFace`). Outward normals point away from
    the liquid centroid.
  * opening = 180° − acos(n1·n2), and margin = θ1 + θ2 + opening − 180°.
  * A seam is skipped when either wall angle is not declared.
  * precision = the two angles' declared precisions, summed, plus 1e-9.
  * `designChecks` reports `concus_finn` (Info) when margin < −precision and
    `concus_finn_marginal` (Info) when |margin| ≤ precision. Messages are
    deduplicated, and obstacles are ignored.
  * Curved seams, smooth walls, dry corners and unidentified phase-wall pairs
    are excluded because only planar face pairs qualify.
* `mkwedge.py alpha theta1 [theta2]` writes a straight-wedge datafile.
  * The wedge edge is the z axis. The walls are y = 0 and azimuth 2α, both
    level-set constraints.
  * The contact energy on each wall is −cosθ times the wetted area.
  * The quantities `wet_a` and `wet_b` give the wetted area on each wall.
* `evolve.cmd` runs `r; r;` and then 80 cycles of `g 50; u; V; l 0.3; t 0.03`.
  It prints `C <cycle> E V zext rmax wetA wetB facets scale` every 5 cycles.
  `zext` is the liquid's extent along the wedge.
* `zv-trace.cmd` traces template 15. It runs `fluid_prepare(0.8)`, then a copy
  of `fluid_relax` instrumented with `mstat` (χ, V, E, area and edge
  extremes, contact counts) and `smallf` (facets below 1e-4 of the largest
  area, with each vertex's constraint membership). It dumps
  `zv_collapse.dmp` at the first area below 1e-8.

## Straight-wedge validation (CLI 2.70a, V ≈ π/2 at 2α = 90°, π/3 at 60°)

| 2α | θ1/θ2 | margin | zext at C75 → C80 | behaviour |
|---|---|---|---|---|
| 90° | 60/60 | +30° | 4.13776 → 4.13776 | bounded, converged (E 1.611821) |
| 90° | 50/50 | +10° | 6.30172 → 6.30176 | bounded, converged (E 0.6233719) |
| 90° | 45/45 | 0 | 13.2532 → 13.4765 | marginal: slow, steady growth, E → 0 |
| 90° | 60/30 | 0 | 13.1173 → 13.3439 | marginal, the same as 45/45 (wetA 4.58, wetB 7.95) |
| 90° | 40/40 | −10° | 31.72 → 33.13 | wicks without bound |
| 90° | 30/30 | −30° | 57.65 → 60.87 | wicks without bound |
| 60° | 65/65 | +10° | 5.44619 → 5.44615 | bounded |
| 60° | 55/55 | −10° | 40.90 → 43.05 | wicks without bound |

The sign of the margin decides boundedness on the straight wedge, at both
openings. Unequal angles with the same sum behave like equal ones. This is the
validation the plan asks for before the check is enabled. The patch reports
only planar seams, so curved seams stay excluded.

## Template 15 (R10) trace, first findings

* The mesh is already degenerate right after `fluid_prepare(0.8)`:
  * χ 0, V 1.17279875233, E 5.70712503773;
  * smallest area 1.6e-9, area ratio 2.1e6, edge ratio 4.6e3;
  * 1947 wall, 62 vane-1 and 68 vane-2 vertices, 3894 facets.
* Each `fluid_meshmaint` pass restores the ratios only for a while. Within
  100 iterations they return to an area ratio of 1e8–5e10 and an edge ratio of
  2e4–6e5.
* Each pass moves V by about −6e-5 (1.172861 → 1.172800) and removes 2–6
  facets and wall vertices. χ stays 0, and the vane counts never change.
* At iteration 400 the relaxation stopped with "Division by zero in mstat":
  a facet area reached exactly 0.
* Of 246 small-facet records, 212 have every vertex on the tank wall
  (constraint 1) and none on a vane plane. 34 touch a vane line. None has a
  fixed vertex or a valence-3 edge.
* So the collapse is on the tank-wall contact sheet, not at the vane–wall
  junction. The next step is to test topology-preserving maintenance (`u`,
  `V`, a restricted `t`/`w`) on `zv_collapse.dmp`, measuring χ, V, the ratios
  and contact membership after each operation, before any schedule change.
