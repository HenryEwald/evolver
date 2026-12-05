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
