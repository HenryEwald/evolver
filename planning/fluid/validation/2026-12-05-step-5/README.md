# Plan 2026-12-05 step 5: evidence

Step 5 (R4, R10 and R11) of the
[design mesh implementation plan](../../2026-12-05-design-mesh-implementation-plan.md),
started at f553acb on `claude/wonderful-davinci-e9j1nm` and developed on
`claude/youthful-dirac-mqswgt`. It ran on Linux in a cloud container. The GUI
unit binary was a Qt 6.4.2 scratch build of `evolver-gui-unit`, with the five
local compatibility edits listed in
[`regen_driver.cpp`](../mesh-audit/regen_driver.cpp). Those edits are not in
the repository. The CLI was a GCC 13 headless `bin/evolver` (2.70a, no `src/`
change). The pinned Windows kit and the real-window routes were not available.
Exact numbers are in [checks.txt](checks.txt).

The previous session's drafts (`2026-12-05-step-5-draft/`) are replaced by this
directory. `mkwedge.py` and `evolve.cmd` moved here unchanged. The draft patch
is applied (5a). The draft's template-15 trace is corrected in 5b.

## 5a. Concus–Finn corner advisory (R11)

The draft patch is applied unchanged.

**Seam.** `wettedSeams(d, solids)` in `gui/fluid/junctionchecks.cpp` finds the
seams for each liquid.

* A seam is two planar liquid faces that:
  * each lie wholly on a planar wall face (`onConstraintFace`, within
    extent·1e-8);
  * lie on two different wall faces;
  * are not parallel;
  * share two loop points.
* The outward normals point away from the liquid centroid. The liquid-side
  opening is 2α = 180° − acos(n₁·n₂).
* margin = θ₁ + θ₂ + 2α − 180°.
* The precision is each angle's declared precision, summed (half a unit in the
  last typed digit, or 1e-12 relative for an expression), plus 1e-9.
* A seam is dropped when either face's wall has no declared angle for that
  liquid's fluid.
* Obstacles are removed before evaluation, and only `Role::Wall` solids are
  walls. So curved walls, smooth surfaces (spline, prism, revolved) and dry
  corners never form a seam.

**Rows.** `designChecks` reports two Info rows, deduplicated by message and
never a warning:

* `concus_finn` when margin < −precision;
* `concus_finn_marginal` when |margin| ≤ precision.

The user guide describes both after the material-junction paragraph.

**Validation it rests on (straight wedge).** The CLI runs were made in the
previous session with `mkwedge.py` and `evolve.cmd` (V ≈ π/2 at 2α = 90°,
π/3 at 60°). `zext` is the liquid's extent along the wedge edge.

| 2α | θ1/θ2 | margin | zext C75 → C80 | behaviour |
|---|---|---|---|---|
| 90° | 60/60 | +30° | 4.13776 → 4.13776 | bounded, converged (E 1.611821) |
| 90° | 50/50 | +10° | 6.30172 → 6.30176 | bounded |
| 90° | 45/45 | 0 | 13.2532 → 13.4765 | marginal: slow, steady growth, E → 0 |
| 90° | 60/30 | 0 | 13.1173 → 13.3439 | marginal, as 45/45 |
| 90° | 40/40 | −10° | 31.72 → 33.13 | wicks without bound |
| 90° | 30/30 | −30° | 57.65 → 60.87 | wicks without bound |
| 60° | 65/65 | +10° | 5.44619 → 5.44615 | bounded |
| 60° | 55/55 | −10° | 40.90 → 43.05 | wicks without bound |

This session reran two rows from scratch with the same scripts (checks.txt):
90° 60/60 and 90° 30/30.

The sign of the margin decides boundedness at both openings. Unequal angles
with the same sum behave like equal ones.

**Unit tests (`fluidConcusFinn`, 80 checks, all passed on the first run).**

* **Box tank corner.** A 1×1×1 liquid box sits in a bottom corner of a 2×2×2
  box tank. It has three 90° seams.
  * At 30° the margin is −30°, which gives one deduplicated `concus_finn`
    row. The row names the liquid, the tank and the margin, and targets the
    liquid feature.
  * At 60° there is no row.
  * At 45° the row is `concus_finn_marginal` (±1°). 44.9 gives −0.2, beyond
    ±0.1, so `concus_finn`.
  * A parameter angle is evaluated with its 1e-12 relative precision.
  * With no declared angle there is no seam and no row. An obstacle or
    suppressed tank gives no row.
* **Two plates.** A floor plate and a wall plate rotated 90° about y form one
  seam with two declared angles.
  * 60/30 is marginal, as on the wedge.
  * 60/20 is below the threshold, and 70/30 has a meniscus.
  * The declared precision sets the band: 45 + 44 is marginal within ±1, and
    45.0 + 44.0 is below the threshold beyond ±0.1.
  * One missing angle gives no row.
  * When the wall plate is an obstacle there is no row.
  * A liquid moved off the wall (a dry corner) has no seam.
* **60° corner of an equilateral triangular tube** (Extrude), the second
  wedge opening.
  * The opening measures 60° (to 1e-14).
  * 55° wicks, 65° is bounded and 60° is marginal.
* **Curved wall.** A liquid cylinder in a cylinder tank (flat floor, curved
  side) has no seam.
* **Templates.** None of the 17 shipped templates reports a row: 09 and 13
  are curved tanks, 16 and 17 smooth prisms, and 15 has a gas body
  and obstacle vanes.

**Full suite.** 331 suites as run, 11163 passed and 28 failed. That
includes the scratch-only `regen` suite (1 check). Without it: 330 suites,
11162 passed (11082 at f553acb + 80), 28 failed. The 28 are byte-identical to
the f553acb baseline: generatorGradient 14, fluidSiEmissionCompatibility 13
and fluidZeroVaneEquivalence 1, all Linux float format.

**Byte effect.** None. The checks read the design only, and no generated file
changes.

## 5b. Template 15 mesh repair and relax stop (R10): no schedule change

The scripts are in [`r10/`](r10/). Every run starts from the shipped template
15, or from `zv_collapse.dmp`, which is its state right after
`fluid_prepare(0.8)`. The runs use `bin/evolver -p1`.

**The draft's location was wrong.**

* Constraint 1 (the tank wall) is `global`. So `on_constraint 1` is true for
  every vertex: the draft's "1947 wall vertices" was every vertex.
* `hit_constraint 1` gives 37 wall vertices after prepare, and the sheet of
  facets lying on the wall has its smallest area at 1.4e-3.
* The collapsing facets are on the free surface:
  * all 35 facets below 1e-4 of the largest area after prepare, and 63 after
    150 more iterations;
  * none has a vertex on the wall, and 5–10 touch a vane line;
  * they lie in a thin ring at z = −0.003 to 0.006 and ρ = 0.186–0.218, just
    outside the vanes' inner edge (ρ = 0.15).
* There, 67 of the 105 vertices with |z| < 0.01 crowd into ρ < 0.25, at the
  surface's waist (smallest ρ 0.086).
* The slivers are flat triangles whose vertices lie nearly on one curve. For
  example, facet 3 has edges 2.6e-3, 8.7e-3 and 1.1e-2 with area 3.2e-7.

**Maintenance operations on `zv_collapse.dmp`** (`ops.sh`). Each operation
was measured after it ran and again after 100 further iterations with no
maintenance. The values after the operation are below. Before every operation:
χ 0, V 1.17279875233, E 5.70712503773, area ratio 2.1e6, edge ratio 4.6e3,
vane vertices 62/68, 3894 facets and 35 small facets.

| operation | χ | area ratio after / +100 | small facets +100 | notes |
|---|---|---|---|---|
| none | 0 | 2.1e6 / 1.1e6 | 17 | reference |
| `u` ×3 | 0 | 2.1e6 / 1.8e5 | 28 | only 3 edges switch |
| `V` ×3, `vertex_average`, `raw_vertex_average` | 0 | unchanged | 17 | no vertex moves (below) |
| `rawest_vertex_average` (±`u`) | 0 | 2.1e6 / 4.6e8–2.9e12 | 44–70 | V −0.9%, worse |
| guarded weed of short edges off the vanes (`wallweed`), ±averaging | 0 | 2.1e6 / 1.5e8 | 44 | 6 facets removed |
| `t 1e-4` (unrestricted) | 0 | 1.6e5 / 1.4e5 | 15 | removes a vane-1 vertex (62 → 61) |
| `w 1e-7` (unrestricted) | **1** | 2.0e5 / 1.5e7 | 61 | changes the topology |
| the shipped `fluid_meshmaint` | 0 | 2.1e6 / **1.1e12** | 85 | |

The "wall-only" selections were meant to act on the wall sheet, but because
`on_constraint 1` is global, they acted on every vertex off the vane planes.

Three findings:

* **`V` is a no-op on this model.** `veravg.c` averages a constrained vertex
  only along edges that carry all of its constraints. The global wall
  constraint is not in the edges' maps (`list` shows only the sector locks), so
  no vertex has two eligible edges.
* **`u` hardly flips.** Equiangulation also needs equal edge and facet
  constraint maps. The sliver ring is a line of nearly collinear vertices, and
  flipping cannot fix that.
* **No operation keeps the area ratio below 100.** The only ones that reach
  1e5 either change the vane membership (`t`) or the topology (`w`). After the
  shipped maintenance pass, the ratio 100 iterations later is worse than with
  no maintenance at all.

**Relax stop tests on the full `fluid_solve`** (`xsolve.tmpl`, an instrumented
copy of the generated `fluid_relax` with the same logic). The default ran
fluid_prepare(0.8), then relax 2000, then polish 1500 (normal motion), then
the audit.

| | relax (2000) | polish (1500, normal motion) | total |
|---|---|---|---|
| E at the end | 5.69511304026 | 5.63929591378 | 711 s |
| converged | 0 (cap) | 0 (cap) | |
| energy test at the end | passes (change 0) | fails (5.7e-6) | |
| mesh test | fails (area ratio ∞, a zero area) | fails (6.9e7) | |
| zero-scale `g 10` blocks, longest run | 17, 40 iterations | 0 | |

* **Stopping on a zero scale would save nothing.** The audit's rule was "stop
  after 100 iterations at scale 0". It never fires here, because maintenance
  every 100 iterations restarts the step; the longest zero run is 40. The
  draft's run time saving (about 150 s per fill point) is not reproduced.
* **Accepting the energy test alone would be wrong.** It first passes at
  iteration 160, at E 5.70469459424 with an area ratio of 7e12. That is a
  stall at scale 0, not an equilibrium:
  * the polish ends 1.1% lower;
  * the normal-motion polish itself first passes the energy test at
    iteration 940 (E 5.64219301936) and keeps falling after it.
* **The default result is not at equilibrium.** With normal motion for the
  whole relax (cap 6000, `xsolve3`), E keeps falling: 5.6304 at iteration 1000,
  5.6167 at 2000, 5.5761 at 4000 and 5.57399905257 at 6000 (change 5e-9),
  in 956 s. That is 1.2% below the default's 5.6393. χ stays 0 and the volume
  error is 3e-11. But the seam audit then reports:
  * 18 free vertices lying in a vane's window plane (`fluid_audit_wall`: the
    surface touches a vane outside the vane constraints), against 0 for the
    default;
  * 1 degenerate element;
  * an area ratio of 2.0e10.

  So the lower state is not a validated result either.

**Decision.** The zero-vane schedule (D-206, D-207, D-225) is unchanged.
None of the candidates passes:

* topology-preserving maintenance;
* a zero-scale stall stop;
* separating the energy test from the mesh test;
* a normal-motion relax.

The next steps for R10, recorded in the plan:

* Repair the sliver ring where it forms. The seed or `fluid_setfill` crowds
  vertices onto one curve at the waist.
* Make `V` effective by putting the global wall constraint in the edge maps,
  or by averaging with `rawest_vertex_average` followed by projection.
* Decide by a physics gate (a D-205/D-206 hand reference at fill 0.8) whether
  the vane-touching 5.574 state or the 5.639 state is correct, before any
  schedule change.

## 5c. Accuracy-driven seeding: volume-matched lens seed (R4), not adopted

The test case is the template 10 lens seed, which starts 0.47% (V1) and 0.32%
(V2) below its target volumes. The candidate is
[`r4-volume-match.patch`](r4-volume-match.patch).

**The candidate.** After the mesh is mapped onto the lens, it computes each
body's meshed volume. The divergence form is taken about the floor centre:
the floor carries no facets and lies in the plane z = z0, so it adds nothing.
The lens volumes are then rescaled by target/meshed and solved again, until
the meshed volumes match to 1e-9 (at most four passes).

**Volume matching works.** The engine measures the matched seed at
V1 0.348265589181 and V2 0.348265589169, against a target of 0.348265589169
for both. So the C++ meshed volume agrees with the engine to 1e-11.

**Results.** Both seeds converge in 1 step. Reference values: E 1.98932801033,
P1 2.54610047561, P2 1.53653314307, floor r 0.78320, ring r 0.69938,
ring z 0.11620 (`lens-solve.cmd`, `bin/evolver -p1`).

| seed, level | final E − ref | P1 rel. | P2 rel. | floor r | ring r | ring z | time* |
|---|---|---|---|---|---|---|---|
| lens (shipped), R1 | +2.522e-4 | +3.8e-4 | +8.7e-4 | 0.783148 | 0.699639 | 0.116407 | 9.3 s |
| lens (shipped), R2 | +5.503e-5 | +1.4e-4 | +2.5e-4 | 0.783072 | 0.699330 | 0.116393 | 42.6 s |
| matched, R1 | +2.515e-4 | −6.1e-4 | +5.0e-4 | 0.783516 | 0.699614 | 0.116627 | 8.2 s |
| matched, R2 | +5.558e-5 | −7.3e-4 | +9.4e-6 | 0.783422 | 0.699301 | 0.116617 | 39.1 s |

\* The machine was shared with other runs, so the times are only indicative.

* The energy error is the same to within 1%.
* Against the reference at R2, matching makes three observables worse:
  * the floor radius error goes from −1.3e-4 to +2.2e-4;
  * the ring height error goes from +1.9e-4 to +4.1e-4;
  * the P1 error goes from +1.4e-4 to −7.3e-4.
* Only P2 improves.
* The difference between the two seeds' final states, 3.5e-4 in floor radius,
  is larger than the R1 → R2 change in either. So the one-step convergence
  test stops while the geometry still depends on the seed at about 3e-4.
  That matters for R2/R6 (observable-based stopping) more than it does for
  seeding.

**Decision.** Not adopted. Template 10 bytes are unchanged, and the code was
reverted.

R4's other parts depend on an observable-based stopping rule, which this
result shows is needed first:

* starting cylinder, cap, revolve and solder seeds at their target volumes;
* refining to an accuracy request with a two-level Richardson estimate.
