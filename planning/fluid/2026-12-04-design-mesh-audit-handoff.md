# Design workspace mesh and result audit — handoff

4 December 2026. Baseline `b292cba` on branch `claude/sleepy-mendel-tq3jau`.
Analysis only: no generator, engine or GUI source changed. A scratch Linux
build of the GUI unit target (Qt 6.4) drove the real generator for §6.
Scripts and command files are in
[`validation/mesh-audit/`](validation/mesh-audit/). Raw logs were left
untracked; rerun the scripts to regenerate them.

**Question.** What limits the Design page and its generator? How do its meshes
and results compare with a hand-optimized `.fe` file across fluid scenarios?
How should the generator change to produce efficient meshes and realistic
results?

**Short answer.** The generated *geometry and physics* are mostly sound. The
sphere-wall line integrals, guards and reports reproduce analytic answers once
they are fully converged. What costs accuracy and time is the **solve
schedule and the emitted energy terms**, not the mesh topology:

1. **The default schedule stops before equilibrium.** It runs a fixed
   plain-gradient schedule and then iterates "until one `g` changes energy
   by < 1e-7 (absolute), or 2000 steps". On fine meshes the step scale is so
   small that this criterion passes with the contact line still moving.
   - Sessile drop: the reported contact radius is 1.4 % short and the height
     2.1 % too tall. Pendant drop: both are off by about 2.2 %.
   - Drop on a sphere: the wetted area is 8 % too large after hitting the
     2000-step cap.
   - On the same mesh, two or three Hessian steps reach that mesh's own
     equilibrium. The footprint and height then agree with the reference,
     with energy within the 4e-5–3e-4 discretization error.
2. **Unused and general-purpose energy terms dominate the per-step cost.**
   - Gravity is emitted as a general `facet_vector_integral`. Wall gravity
     is emitted as large `edge_vector_integral` expressions, and a
     `tension_update` facet integral is always added. All of these are
     emitted even when gravity is off (`bond = 0`).
   - On identical meshes a step costs 2.9× (gravity on) to 5.7× (gravity
     off) what a hand file needs.
3. **The model stays linear, and the quadratic order the page offers does not
   run today.** A quadratic or lagrange body design fails at load with
   `ERROR 1038` (`symmetric_content` needs `convert_to_quantities`).
   - With one extra header line (`everything_quantities`, R0), the
     *generator's own* quadratic output with `refinements = 0`, a one-step
     converge and a Hessian polish reaches +1e-7 to +2.5e-5 energy error
     and wetted areas within 0.014 % in 0.8–7.3 s on seven templates (§6).
   - That is 45–2000× lower energy error in 1–41 % of the default time.
     Applying `M 2` to the unrefined seed at run time gave the same picture
     (§2).
4. **Raw-seed Hessian is not safe everywhere.** Quadratic + Hessian straight
   from the seed diverged on:
   - the solder column (pinned rings, seed volume 39 % off target);
   - the two-layer tank (two bodies);
   - the double bubble (shared interface);
   - the drop on a sphere (rotational neutral modes).

   Starting from the gradient-relaxed default state, the solder column polishes
   cleanly in quadratic and the drop on a sphere in linear and quadratic. The
   two-layer tank is far from equilibrium after its default solve (item 8). The quadratic double bubble stays indefinite even with its
   rigid motions pinned, while linear is fine (§6). `gap_energy` has no
   Hessian, and the generator's `gap_constant := 0` cannot switch it off;
   only the single-letter `k 0` can (§5).
5. **On a concave curved wall the linear energy is biased low.** In the
   spline tank (13) the linear default is 0.46 % *below* the axisymmetric
   reference, and Hessian steps push it further down. A lower linear energy
   is not a better answer there, so energy-only acceptance tests can certify
   the wrong state (§5).
6. **The default answer depends on the path.** Coefficients that differ only
   in the 17th digit (Linux versus Windows float formatting) change the
   converge step count and move the reported energy by 2.8e-4 (§1). On fine
   meshes the stop fires after a single step (§6).
7. **The reported contact angle is a first-order estimate.** A two-ring
   quadratic fit on the same linear meshes cuts its error from 0.6–1.6° to
   0.02–0.09° on planes and from 0.53° to 0.075° on spheres (§7).
8. **The worst case is a wrong shape, not a small error.** The two-layer
   template is an oil lens on a sessile water drop (its box walls never touch
   the liquid). An axisymmetric reference gives E = 1.98933. The default
   result is 2.26084 (**+13.6 %**), with a contact radius 20.6 % short and
   the triple ring at z = 0.30 instead of 0.12. The Hessian there is
   positive definite and the volumes are exact, so nothing in the result
   flags it (§8).
9. **The zero-vane template's relax loop cannot converge.** Its test needs
   facet-area and edge-length ratios of at most 100 and 10. The mesh
   collapses to an area ratio of 6.9e7 (some facets reach exactly zero area)
   and `fluid_meshmaint` never repairs it. Each fill point spends the full
   3 500-iteration budget (455 s) and reports unconverged (§9).
10. **A Hessian polish needs an energy guard, and the engine has one.** One
    or two `hessian_seek` steps clear the 2–6 negative directions left by a
    one-step converge on 05, 07 and 11 (not on 04). An inertia test (`eigenprobe 0`) is not enough: the
    quadratic double bubble reports index 0 and its Newton step still
    climbs. `check_increase on` makes `hessian` restore the coordinates of
    any step that raises the energy (`src/hessian.c:339`). R0 and a guarded
    polish (R2/R8) were prototyped in the generator (§10).

Implementation sequence and acceptance gates: [Design mesh implementation plan](2026-12-05-design-mesh-implementation-plan.md).

## How the comparison was run

- **Build.** Linux headless CLI (`cmake -DEVOLVER_HEADLESS=ON`, GCC 13,
  `bin/evolver`). The smoke check passed. This is not the Windows TDM-GCC build;
  only relative timings carry over.
- **Timing.** `clock` (CPU seconds) inside Evolver. Up to four runs shared a
  4-core container, so absolute wall times are ±20 %, but ratios measured in one
  process are reliable.
- **Template runs.** Each `gui/fluid/templates/NN-*.fe` was loaded as saved,
  running the generated `fluid_solve` and `fluid_report`
  ([`run_template.sh`](validation/mesh-audit/run_template.sh)).
- **Same mesh, converged.** `fluid_solve` was followed by `hessian_seek ×2`
  and `hessian ×3`
  ([`template-then-hessian.cmd`](validation/mesh-audit/template-then-hessian.cmd)).
  This separates **schedule error** (the template result minus this result)
  from **discretization error** (this result minus the reference).
- **Quadratic seed.** `M 2; g 10; hessian_seek; hessian ×3`, then one `r`
  plus Hessian, on the generated seed mesh
  ([`template-seed-quadratic.cmd`](validation/mesh-audit/template-seed-quadratic.cmd)).
- **Polish after the default solve**
  ([`template-then-quadratic-polish.cmd`](validation/mesh-audit/template-then-quadratic-polish.cmd)).
  `fluid_solve`, then linear
  `hessian_seek ×2`, then `M 2` with `hessian_seek ×2` and `hessian ×2`.
  This was run on the templates where the raw-seed Hessian failed.
- **Hand files.**
  - Coarse seeds: an 18-facet hexagonal cap
    ([`mkcap.py`](validation/mesh-audit/mkcap.py)) in classic `mound.fe`
    style, with native `gravity_constant`, body density, a constraint
    `energy:` wetting integrand and no guards.
  - Catenoid: `fe/cat.fe` with `RMAX=1`, `ZMAX=0.55`.
  - Sphere-bridge *transplant*: the generated header with identical physics
    expressions, on a 32-facet 3-ring mesh
    ([`mkbridge.py`](validation/mesh-audit/mkbridge.py)).
  - Each ladder runs `r; g 5; u; V; hessian ×2` per level
    ([`ladder-linear.cmd`](validation/mesh-audit/ladder-linear.cmd),
    [`ladder-quadratic.cmd`](validation/mesh-audit/ladder-quadratic.cmd)).
- **References.**
  - Sessile and pendant drops: axisymmetric Young–Laplace shooting, checked
    against the exact spherical cap at Bo = 0 to 1e-12
    ([`yl.py`](validation/mesh-audit/yl.py)).
  - Zero-g bridge between spheres: Delaunay shooting
    ([`bridge_ref.py`](validation/mesh-audit/bridge_ref.py)).
  - Catenoid, double bubble, concentric bubble-in-drop and the 90° drop on a
    sphere are closed form; formulas are in the commands below.
  - Where no reference exists, the converged quadratic value at two mesh
    levels is used and marked *q-ref*.

## Results

### 1. As-generated templates: schedule versus discretization error

Energies are dimensionless (tension 1). *Rel. err* is (E − ref)/ref.
*Hessian* means the same final mesh with `hessian_seek ×2` and `hessian ×3`
added.

| Template | Final facets | Default solve | Stop reason | Rel. err, default | Rel. err, + Hessian | Other observables, default vs reference |
| --- | ---: | ---: | --- | ---: | ---: | --- |
| 01 sessile, Bo 1, 60° | 17 920 | 7.8 s | ΔE < 1e-7 after 1 step | +2.0e-4 | +4.0e-5 | wet area −1.37 %, height +2.1 %, angle 59.63° |
| 02 pendant, Bo 1, 90° | 15 360 | 65.9 s | 500 steps | +2.5e-4 | +6.4e-5 | wet area +2.2 %, height −2.2 % |
| 03 inclined, pinned rim, 20° | 13 392 | 89.6 s | 880 steps | +1.6e-4 (q-ref) | +8.8e-5 | — |
| 04 drop on sphere, 90° | 4 480 | 111.9 s | **2000-step cap** | +1.6e-3 | +3.0e-4 linear; **+8.9e-10** after `M 2`, `hessian_seek` ×2, `hessian` ×2 (4 s) | wet area +8.2 %, pressure +0.48 %, angle 88.5°; quadratic polish gives P = 2.892914837 (closed form 2.89291483) |
| 05 plate bridge, Bo 1, 90° | 5 888 | 59.8 s | 1390 steps | +1.2e-4 | +9.8e-5 | bottom wet area −1.41 % → −0.04 % after Hessian; top +1.81 % → −0.02 %. Energy looked converged, the footprint was not |
| 06 rod bridge, Bo 1, 60° | 3 328 | 2.2 s | 35 steps | +1.12e-3 | +1.11e-3 | plate wet area −0.44 % (−0.14 % after Hessian); pressure −3.3 % after Hessian (small P, cancellation); angle 61.5° on the plate (target 60) even after Hessian: the facet-normal angle estimator has an O(h) bias |
| 07 sphere bridge, 0 g, 45° | 4 320 | 9.1 s | 12 steps | +9.5e-4 | +9.5e-4 | pressure +0.26 %, angle 45.6° |
| 08 solder column, pinned | 12 096 | 4.3 s | 1 step | −6.6e-5 (q-ref) | −6.6e-5; linear Hessian wanders ±1e-6 | seed volume 39 % above target; quadratic polish gives 0.3878361 |
| 09 tank ring | 3 528 | 128.8 s | **2000-step cap**, jammed (§11) | — | after one `V; u`, `g 100` descends 80× faster; then `k 0` and three guarded seeks lower E 1.0 % more, `hessian` is rejected at index 26, and `k 1`, `g 20` ends 2.0 % below the default (1.64234 → 1.60997) | angle on wall 3 spans 7.2–62.3° (target 45); the floor's wetted area reads **−0.980** (limitation 15) |
| 10 two-layer (oil lens on a water drop) | 12 488 | 167.8 s | 1592 steps | **+13.6 %** (lens reference, §8) | `hessian_seek` ×4: +10.9 %; Hessian positive definite at the default end | floor contact radius −20.6 %, triple ring at z = 0.30 (reference 0.12), water pressure −24 %; floor angle 64.85° (target 60) |
| 11 bubble in drop, 0 g | 28 368 | 37.7 s | 148 steps | +1.2e-4 | — | pressures within 0.06 % |
| 12 double bubble | 4 544 | 51.8 s | 1675 steps | +5.4e-4 | +5.3e-4 linear; **+7.9e-6** after `M 2` and `hessian_seek` ×2 (2 s); bare quadratic `hessian` diverges | pressures +0.12 %, +0.14 %; the error is in the triple-junction discretization, not the schedule |
| 13 spline tank | 2 880 | 72.9 s | 1387 steps | **−4.6e-3** (energy too *low*) | linear `hessian_seek` moves it further below, to −4.8e-3; quadratic route +7.1e-6 (§6) | wall wetted area −0.22 %, contact length −0.07 %, angle 61.0° (60.9–61.6) |
| 14 catenoid film | 8 320 | 5.8 s | 1184 steps | −1.2e-4 | — | — |
| 15 zero-vane tank, one fill | 3 746 | 455 s | relax and polish caps (2000 + 1500), unconverged | — | gap/zero-vane | its relax test cannot pass: facet-area ratio 6.9e7, edge ratio 4 380 (§9) |
| 16 flattened tube | 2 584 | 89.7 s | **2000-step cap** | — | after `k 0`: E −0.61 % (7.68555 → 7.63843), stable; with one `V; u` and `g 100` first, guarded seeks and `hessian` converge at index 0 to 7.62864 (−0.74 %) | angle mean 31.4°, 28.8–35.7° (target 30) → 30.7°, 27.7–35.5°; pressure −17.31 → −19.08 (10 %); height +2.9 %, wetted area +2.7 % |
| 17 elliptic tube | 2 192 | 79.3 s | **2000-step cap** | — | after `k 0`: `hessian_seek` lowers E 3 %, then `hessian` runs away (index 2) | angle mean 33.1°, 30.8–37.9° (target 30) |

Reading the table:

- **Schedule error.** In rows 01–04 the schedule error is 3–5× the
  discretization error. The geometric observables a user would read (footprint,
  height) are wrong at the percent level although the energy looks good to
  1e-4.
- **The default result depends on the path, not only on the design.**
  Regenerating template 13 on Linux changes some coefficients in the
  17th significant digit (float formatting differs from the Windows build
  that wrote the template). On the same engine the converge then stops after
  1 391 steps instead of 1 387, and the reported energy moves from
  −0.1699509 to −0.1699037 (2.8e-4 relative; wetted area 1e-4). A
  certified stop (R1) would remove this; the plateau stop amplifies 1e-16
  input noise to 1e-4 in the answer.
- **Mean contact angle is not a convergence check.** In row 01 the fold check
  passes and the spread is 0.2°, yet the mean is 0.37° off target. The
  reported "settled" state is a slow-mode plateau.
- **Rows 05–08, 11 and 14** are converged or nearly so; their error is
  discretization. Row 06 shows that linear meshes at default density still
  carry about 1e-3 energy error and a 1.5° angle bias on a strongly curved
  meniscus.
- **The reported mean angle has an O(h) bias.** `fluid_report` takes the angle
  from the free facet adjacent to the contact edge, so it measures a chord
  normal, not the tangent at the line. Converged row 06 still reads 61.5° for a
  60° condition. Use it as a mesh-resolution indicator, not as a physics
  residual, unless it is extrapolated or quadratic.

### 2. Same scenario, hand-optimized versus generated

| Scenario | File | Facets | Time | Rel. err (energy) | Observable |
| --- | --- | ---: | ---: | ---: | --- |
| Sessile, Bo 1, 60° | template, default | 17 920 | 7.8 s | +2.0e-4 | wet area −1.37 % |
|  | template seed, quadratic + Hessian | 1 080 | 0.8 s | +8.1e-7 | — |
|  | template seed, quadratic, one `r` | 4 320 | 2.9 s | +5.3e-8 | — |
|  | hand linear ladder (18 → 18 432) | 18 432 | 0.66 s total | +3.1e-5 | wet area +5e-5, height +8e-5 |
|  | hand quadratic | 288 | 0.04 s | +1.3e-6 | height ≈ 1e-7 |
|  | hand quadratic | 1 152 | 0.18 s | +9.0e-8 | — |
| Pendant, Bo 1, 90° | template, default | 15 360 | 65.9 s | +2.5e-4 | wet area +2.2 % |
|  | template seed, quadratic + Hessian | 928 | 0.9 s | +4.4e-8 | — |
|  | hand linear ladder | 18 432 | 0.56 s total | +3.5e-5 | wet area +6e-5 |
| Sphere bridge, 0 g, 45° | template, default | 4 320 | 9.1 s | +9.5e-4 | pressure +0.26 % |
|  | template seed, quadratic + Hessian | 972 | 1.3 s | +2.8e-6 | pressure +4e-5 |
|  | template seed, quadratic, one `r` | 3 888 | 4.2 s | +1.7e-7 | — |
|  | transplant, uniform linear | 8 192 | 2.6 s | +1.5e-3 | — |
|  | transplant, contact pre-refined each level | 16 384 | 1.6 s | +2.9e-4 | — |
|  | transplant, quadratic | 512 | 0.12 s | +7.5e-6 | pressure exact to 1e-7 |
|  | transplant, quadratic | 2 048 | 0.59 s | +4.8e-7 | — |
| Catenoid, ring 1, half-gap 0.55 | template, default | 8 320 | 5.8 s | −1.2e-4 | — |
|  | template seed, quadratic | 2 080 | 0.2 s | −2.2e-7 | — |
|  | hand `cat.fe` linear | 6 144 | 0.08 s | −1.2e-4 | Richardson 6.5116730 against exact 6.5116735 |
| Bubble in drop, 0 g | template, default | 28 368 | 37.7 s | +1.2e-4 | — |
|  | template seed, quadratic + Hessian | 7 092 | 5.0 s | +1.6e-8 | — |

The sphere-bridge transplant isolates mesh layout from physics. With *linear*
elements the generator's contact-line pre-refinement (`refine edge where
on_constraint`) does better than uniform refinement. Error on a curved wall is
dominated by contact-line chords, so the generated mesh is the more efficient
**linear** layout. Mesh layout is not the problem; element order and schedule
are.

### 2b. R1 prototype: the same generated file with a Hessian-certified linear schedule

[`r1-linear-certified.cmd`](validation/mesh-audit/r1-linear-certified.cmd)
replaces `fluid_solve` with this sequence and changes nothing else (same
seed, same energy terms, same contact pre-refinement):

1. `g 20; u; V; g 10; hessian_seek ×2; hessian`
2. `refine edge where on_constraint 1; r; g 5; u; hessian_seek; hessian ×2`
3. `r; g 5; hessian_seek; hessian ×2`

| Template | Default: facets, time, rel. err | R1: facets, time, rel. err |
| --- | --- | --- |
| 01 sessile | 17 920, 7.8 s, +2.0e-4 | 17 920, 4.3 s, +4.1e-5 (4 480 facets: 1.1 s, +1.6e-4) |
| 02 pendant | 15 360, 65.9 s, +2.5e-4 | 15 360, 3.9 s, +6.7e-5 |
| 04 drop on sphere | 4 480, 111.9 s, +1.6e-3 | 4 480, 1.9 s, +3.0e-4; 17 920, 6.0 s, +7.5e-5 |

R1 alone makes the default 2–60× faster and 3–20× more accurate, and leaves
only discretization error. The remaining per-step time is mostly the
general gravity integral (§3), so R1 and R3 together compound.

**R1 + R3 measured**
([`r1-plus-native-gravity.cmd`](validation/mesh-audit/r1-plus-native-gravity.cmd)).
The run unsets `gravity_Water`, `gravity_wall_*` and `tension_update_*`, then
sets body density 1 and `gravity_constant := 1` before the R1 schedule. The
final energies are identical to R1 to 10–12 digits.

- Pendant: 15 360 facets in **1.74 s**, against 3.9 s for R1 and 65.9 s for
  the default (38× faster, and 3.7× more accurate than the default).
- Sessile: 17 920 facets in 2.31 s, against 4.3 s and 7.8 s.

This substitution is valid here because gravity is along −z and each body
has one density. The generator would choose it automatically under R3.

### 3. Per-step cost of the emitted energy terms

Times are 20 `g` steps on the same mesh in one process
([`template-cost-probe.cmd`](validation/mesh-audit/template-cost-probe.cmd),
[`hand-cost-probe.cmd`](validation/mesh-audit/hand-cost-probe.cmd)). Each
column removes one term from the column to its left.

**Sessile drop, gravity on, hand mesh, 18 432 facets.** All variants give the
identical energy 0.916418536287.

| Gravity form | 20 steps | Relative |
| --- | ---: | ---: |
| native body `density` + `gravity_constant` | 0.83 s | 1.0× |
| `gravity_method` (compiled), modulus = bond | 1.06 s | 1.27× |
| `facet_vector_integral` with only `q3: bo*z^2/2` nonzero | 1.62 s | 1.94× |
| `facet_vector_integral` as generated (general `g` direction) | 2.45 s | 2.93× |
| generated gravity + `tension_update` facet integral | 2.70 s | 3.24× |

**Sphere bridge, gravity off (`bond = 0`), transplant mesh, 8 192 facets.**

| Emitted on elements | 20 steps |
| --- | ---: |
| everything as generated | 2.35 s |
| minus info-only wetted area and contact length on edges | 2.28 s |
| minus `gravity_wall` edge integrals (value 0) | 1.07 s |
| minus `tension_update` facet integral | 1.04 s |
| minus gravity facet integral (value 0) | **0.41 s** (5.7× faster) |

On the template mesh itself the sessile `g 20` went from 2.62 s to 0.78 s
when gravity was switched to the native form. The per-vertex, per-edge and
per-facet half-space **guard** constraints cost nothing measurable (< 1 %).

### 4. Seed-mesh quality ([`meshq.py`](validation/mesh-audit/meshq.py))

| Seed family | Templates | Min angle, 10th percentile | Facets < 20° | Max valence | Edge max/min |
| --- | --- | ---: | ---: | ---: | ---: |
| Cap/sphere "UV" rings with a pole fan | 01–04, 10–13 | 8–23° | 7–27 % | 12–45 | 5–12 |
| Revolved/extruded bands | 05–09, 14 | 36–44° | 0 % | 6–8 | 1.4–1.9 |
| Prism-wall fluid shapes | 16, 17 | 37–44° | 2–4 % | 7–8 | 5–6 |

`meshFaces` (`gui/fluid/mesher.cpp:139-149`) keeps the base-ring count on
every row of a sphere cap and closes it with a fan to the pole. The
longest-edge bisection pass (`:150-172`) then splits long edges but cannot
remove the pole slivers. Quadratic + Hessian tolerated these seeds well
(rows 01–03, 11). They hurt the plain-gradient path, where `u` and `V` must
clean them up during the run.

### 5. Where Hessian or quadratic polish fails, and why

| Template | What happened | Likely cause | Mitigation |
| --- | --- | --- | --- |
| 04 drop on sphere | raw-seed quadratic Hessian oscillated 4.33 ↔ 4.53 | seed far from equilibrium, plus three rotational neutral modes | linear Hessian after the gradient solve converged (row 04); use `hessian_seek` only near neutral modes, or pin rotation |
| 08 solder column | raw-seed quadratic diverged to 1e107 | seed volume 39 % off target; pinned boundary rings | after the default solve, quadratic polish converged (0.387836) |
| 10 two-layer | raw-seed quadratic diverged to NaN; after the default solve, linear `hessian_seek` still lowered E by 6e-4 relative and body 1's pressure moved 1.93 → 3.98; quadratic `hessian_seek` lowered E a further 1.6 %; bare `hessian` then diverged to 278. A second linear run: the first `hessian_seek` lowered E 2.25982 → 2.25944, the next reported index 2 and raised E to 2.845, bare `hessian` then diverged to 1.5e6 | **the default result is 13.6 % above equilibrium** (lens reference, §8). The Hessian at the default end is positive definite (`eigenprobe 0`: no negative directions); the index 2 appeared only after `hessian_seek` moved the state. There are no box-tank corner contacts: only the floor touches the liquid | the state needs a large rearrangement (oil flowing down around the water). Use more `hessian_seek` cycles with `u`/`V` between them, or seed the lens nearer the reference shape (§8) |
| 12 double bubble | raw-seed quadratic diverged; from the default state, quadratic `hessian_seek` reached 5.7250214 (+7.9e-6) but bare `hessian` then rose to 5.8324; generator-level quadratic (§6) reports index 4 → 2 → 1 and the same blow-up | shared interface and triple junction **under quadratic**. Pinning the six rigid motions does not remove the negative directions (index 4 → 3 → 54, §6), and the same coarse mesh in linear has a positive-definite Hessian | use the linear Hessian for designs with triple junctions, or `hessian_seek` only in quadratic; find out why the quadratic triple junction is indefinite (R8) |
| 09, 16, 17 | `ERROR 1571: Method gap_energy has no Hessian available`; with `gap_constant := 0` first, `ERROR 1604: Cannot do gap energy Hessian` | `gap_energy` (`src/`) lacks a Hessian. **Engine inconsistency:** the assignment `gap_constant := v` (`evalmore.c:654`) only sets `web.spring_constant`; the single-letter `k v` (`SET_GAP_CONSTANT_NODE`, `evalmore.c:450-456`) also sets the gap quantity's modulus and clears `web.convex_flag`, which `hessian.c:1651` tests | `k 0` unblocks Hessian: 16 polishes cleanly (E −0.61 %, pressure 9 %); 17 runs away (index 2) after `hessian_seek` lowered E 3 %, and 09 runs away (index 20–22) after `hessian_seek` lowered E 0.78 %, so gap off may let chords cut the curved walls; restore with `k 1` and a few `g`. Either make the assignment behave like `k` or have the generator emit `k` |
| 13 spline tank | linear default reached −0.169951 and linear `hessian_seek` −0.1699996; bare `hessian` then climbed to −0.169333. The axisymmetric reference ([`spline_tank_ref.py`](validation/mesh-audit/spline_tank_ref.py)) is **−0.169180662** | the linear energy is **biased low** by 4.6e-3 on this wall, which flares outward and is concave seen from the liquid. Contact-line chords and the content and wall integrals evaluated on them undercount; "lower" is not "better" here, so the Hessian climbing back toward the reference is not a failure. The wall formula's three `?:` pieces are one quadratic polynomial, so the branches are not the cause. Term split at the linear default against the reference: free area −0.0028 (−0.40 %), wall wetting term +0.0021 (wetted area −0.21 %), gravity −0.0001. The free surface stops at the contact-line chords and never covers the circular segments between the chords and the round wall, which accounts for about 0.0017 of the area deficit at 50 contact edges | use quadratic: the generator's own Q0 route gives +7.1e-6, wetted area −0.001 %, contact length 0.000 % in 1.7 s (§6), and the template seed with `M 2` and Hessian gave +1.2e-6 at 2 700 facets (§2's method) |

### 6. Generator-level settings: quadratic order, refinements and a one-step converge

Sections 2 and 2b changed the *run*; this section changes only the *design
settings* and regenerates the file with the real generator.

- **Driver.** [`regen_driver.cpp`](validation/mesh-audit/regen_driver.cpp) is
  a scratch unit suite. It reads a template, patches `mesh` and `study` in the
  embedded design JSON, calls `Fluid::generate` and `writeDesignFile`, and
  writes the `.fe`. With an empty patch it reproduces every template tested
  byte for byte, apart from `@author` ids.
- **Build.** The GUI was built on Linux with Qt 6.4. That needs five
  compatibility edits, listed in the driver's header comment.
- **Run.** Each file runs `fluid_solve`, then the polish `hessian_seek ×2;
  hessian ×2` ([`generated-then-polish.cmd`](validation/mesh-audit/generated-then-polish.cmd)).

**Finding 1: a design with Element order *quadratic* or *lagrange* produces a
file that does not load.**

- The engine stops at load with `ERROR 1038: Do convert_to_quantities for
  symmetric content for quadratic model` (`filmq.c:251`). Every body design
  emits `symmetric_content`.
- The Design page offers the order (`designpanels.cpp:580-588`). The only test
  is a unit check that generation succeeds (`test_generator.cpp:415`), and it
  never loads the file.
- **Fix:** emit the header keyword `everything_quantities` (`lexinit.c:695`
  sets the same option as `-q`) whenever the order is not linear (R0). A
  file patched with that one line loads and runs; all runs below use `-q`,
  which is equivalent.
- The catenoid film (14) refuses quadratic at generation: "a quadratic
  boundary edge needs an explicit midpoint vertex with its boundary
  parameter". Parametric-boundary designs (catenoid rings, and likely the
  solder column and pinned rims) cannot use quadratic from the Design page.

**Finding 2: with quadratic, no extra refinement and the converge loop cut to
one step (`convergence_iterations = 1`), the Hessian polish gives 45–2000×
lower energy error and about 100× closer wetted areas, in 1–41 % of the
default time** (1–2 % for the slow gravity cases 02 and 05). All of this is reachable from the
existing Design page fields once Finding 1 is fixed, except the polish.

| Template | Default as shipped: facets, time, rel. err, wetted area | Q0, default converge, + polish | **Q0, 1-step converge, + polish** | Q1, 1-step converge, + polish |
| --- | --- | --- | --- | --- |
| 01 sessile | 17 920, 7.8 s, +2.0e-4, −1.37 % | 1 120, 17.4 s, +3.9e-7, −0.003 % | **1 120, 1.1 s, +5.0e-7, −0.003 %** | 4 480, 5.1 s, +1.0e-6, −0.001 % |
| 02 pendant | 15 360, 65.9 s, +2.5e-4, +2.2 % | 960, 26.5 s, −1.2e-8, 0.000 % | **960, 0.8 s, +6.2e-7, 0.000 %** | 3 840, 4.5 s, +2.3e-7, 0.000 % |
| 05 plate bridge | 5 888, 59.8 s, +1.2e-4, −1.41 % / +1.81 % | 1 472, 48.0 s, −1.0e-6, 0.000 % / +0.001 % | **1 472, 1.4 s, +1.4e-7, 0.000 % / 0.000 %** | 5 888, 7.4 s, +7.6e-9, 0.000 % / 0.000 % |
| 06 rod bridge | 3 328, 2.2 s, +1.12e-3, −0.44 % / — | 832, 3.9 s, +1.7e-5, −0.008 % / −0.010 % | **832, 0.9 s, +2.5e-5, −0.009 % / −0.014 %** | 3 328, 4.0 s, +3.4e-6, −0.003 % / −0.002 % |
| 07 sphere bridge | 4 320, 9.1 s, +9.5e-4 | 1 080, 23.8 s, −1.0e-6 | **1 080, 3.4 s, −4.7e-7** | 4 320, 9.8 s, +4.7e-7 |
| 11 bubble in drop | 28 368, 37.7 s, +1.2e-4 | 7 092, 6.9 s, +7.1e-7 | **7 092, 7.3 s, +7.1e-7** | 28 368, 36.0 s, +3.8e-7 |
| 13 spline tank | 2 880, 72.9 s, −4.6e-3, −0.22 % | — | **720, 1.7 s, +7.1e-6, −0.001 %** | 2 880, 5.9 s, +6.3e-6, −0.001 % |
| 04 drop on sphere | 4 480, 111.9 s, +1.6e-3 | 1 120, 61.5 s, +5.4e-6 | diverges (+465) | diverges (+0.39) |
| 12 double bubble | 4 544, 51.8 s, +5.4e-4 | 1 136, `hessian` diverges; `hessian_seek` +2.9e-4 | `hessian` diverges; `hessian_seek ×6` stalls at +3.0e-4 | `hessian_seek ×6` stalls at +5.3e-4 |

Wetted areas are bottom / top for the bridges; "—" where the template has no
second contact. Energies can undershoot slightly in quadratic (numerical
integration on curved elements).

Reading the table:

- **The converge loop is the cost, not the mesh.** On the same Q0 mesh the
  default converge took 3.6–61 s and still left the wetted area 1–2 % off;
  the polish takes 0.2–2.4 s and lands within 0.014 %. Cutting the loop to
  one step loses nothing on rows 01, 02, 05, 06, 07, 11 and 13.
- **On fine meshes the default stop fires at once.** With two refinements
  in quadratic (Q2: 17 920 and 15 360 facets) the default converge stopped
  after **one** step on the sessile and pendant drops, because a single
  step already changes the energy by less than 1e-7. The reported wetted
  areas were 2.0 % and 3.4 % off. The polish then gave +2.4e-7 and +9.7e-8
  with wetted areas within 0.001 %. A finer mesh makes the default *less*
  converged, not more.
- **On coarse linear meshes the polish fixes the observables but not the
  energy.** Linear with one refinement (L1) plus the polish: sessile
  +1.6e-4 with wetted area +0.019 %, pendant +2.6e-4 with +0.037 %. The
  energy error is discretization; the footprint is right.
- **Refinement under quadratic is rarely worth it.** Q1 cost 3–6× Q0. It
  helped the bridges (05: 1.4e-7 → 7.6e-9; 06: 2.5e-5 → 3.4e-6) but not the
  sessile drop (5.0e-7 → 1.0e-6). Contact-line and gravity integration
  orders are probably the floor there; that is untested.
- **The drop on a sphere needs relaxation first.** From the 1-step state the
  polish diverges, and `hessian_seek ×4` alone stalls at +1.4e-2. After
  `g 200`, `hessian_seek ×2` and `hessian ×2`
  ([`relax-then-polish.cmd`](validation/mesh-audit/relax-then-polish.cmd))
  reach **+1.2e-5 in 8.2 s**,
  against +1.6e-3 in 112 s by default. The seed starts away from the target
  volume (R4), and the drop has three rotational zero modes about the sphere
  centre.
- **The quadratic triple junction rejects full Newton steps.** The double
  bubble's quadratic Hessian shows 1–4 negative directions from the
  one-step state, and after one seek it is positive definite, yet Newton
  steps must still be cut 10–50× (open item 9). Bare `hessian` diverges and `hessian_seek` stalls
  ([`seek-only-polish.cmd`](validation/mesh-audit/seek-only-polish.cmd)).
  - **Not the rigid motions.** Pinning all six
    ([`pin-rigid-then-hessian.cmd`](validation/mesh-audit/pin-rigid-then-hessian.cmd)
    fixes the +x pole, holds the −x pole on the axis and one vertex on the
    y = 0 plane) leaves index 4 → 3 and the same divergence.
  - **Linear is fine.** The same coarse mesh in linear (L0, 1 136 facets) has
    no negative directions and converges in four steps to its +2.4e-3
    discretization error.
  - **Relaxation helps.** `M 2` and `hessian_seek` from the relaxed linear
    default reached +7.9e-6 (§1).

### 7. Contact-angle estimators ([`angle_est.py`](validation/mesh-audit/angle_est.py))

`fluid_report` takes the angle from the flat facet beside each contact edge.
`angle_est.py` reproduces that value exactly from an Evolver `dump` (the
`facet` column) and compares two second-order estimators:

- **fit** (linear meshes): a least-squares quadratic fit of the free surface
  over the two-ring of each contact vertex, through the vertex;
- **patch** (quadratic meshes): the exact tangent of the curved six-node
  facet at the contact edge's midpoint,
  `dx = −A/2 − B/2 − C − 2 M_AB + 2 M_BC + 2 M_CA`, projected normal to the
  edge.

All runs are after the default solve and the Hessian polish (07 Q0: the
one-step converge and the polish). The target is 60° for 01 and 06 and 45°
for 07, whose walls are spheres (wall normal taken per point).

| Mesh | `fluid_report` (facet) | fit | patch |
| --- | ---: | ---: | ---: |
| 01 sessile, linear, 17 920 facets | 59.416° | **60.024°** | — |
| 01 sessile, quadratic Q0, 1 120 facets | 57.768° | — | 59.719° |
| 06 rod bridge, linear, 3 328 facets, plate / rod end | 61.492° / 61.645° | **59.909° / 59.926°** | — |
| 06 rod bridge, quadratic Q0, 832 facets, plate / rod end | 62.474° / 62.800° | — | 60.962° / 60.898° |
| 07 sphere bridge, linear, 4 320 facets, both spheres | 45.526° (45.46–45.59) | **45.075°** (45.06–45.12) | — |
| 07 sphere bridge, quadratic Q0, 1 080 facets, both spheres | 45.072° (44.30–45.84) | — | 45.181° (45.16–45.20) |

- On linear meshes the fit cuts the bias from 0.6–1.6° to 0.02–0.09°. The
  surface is already right; only the measurement is first order.
- The fit works on a curved wall too: on the sphere bridge it cuts the bias
  from 0.53° to 0.075°.
- On quadratic meshes the facet estimate is *worse* than on linear (2.2–2.8°
  on the planes) because the coarse mesh has long chords. On the sphere
  bridge its mean happens to land near 45°, but single edges spread ±0.8°. The patch tangent removes most of
  it, but 0.3–1.0° remains at 64–80 contact edges. The discrete Young
  condition holds only in the weak sense on so few edges.
- The angle is a poor convergence or accuracy signal on its own. Report the
  fitted angle as a resolution indicator next to the energy, wetted area and
  pressure, and compute it in the GUI from the published geometry snapshot
  rather than in the Evolver command language.

### 8. Two-layer template (10): the default stops 13.6 % above equilibrium

**What the design is.** "Two-layer liquid in a box tank" places two
cylinders (radius 1.5 mm, height 1 mm each, water below and light oil on top)
on the floor of an 8 × 8 × 4 mm box. The box walls never touch the liquid,
so the only contact is the floor. The physics is therefore an **oil lens
on a sessile water drop**: water 60° on the floor, and a triple ring where
water–air (72.75 mN/m), oil–air (30) and water–oil (50) meet. The spreading
coefficient is 72.75 − 30 − 50 = −7.25 mN/m, so the oil forms a lens with
Neumann angles of 161.34° (water), 50.89° (oil) and 147.77° (air). The
oil's 60° floor angle is defined but unused.

**Reference.** [`lens_drop_ref.py`](validation/mesh-audit/lens_drop_ref.py)
shoots the three axisymmetric meridians:

- water–air from the floor contact;
- water–oil and oil–air from the axis.

It imposes Neumann balance at the ring and both volumes. It uses the
generated file's scaled units and the same energy convention (checked
term by term against the engine's quantity values on the default state).
Residual 1e-15; four of five starting guesses reach the same root, and the
fifth fails to converge. The profile is valid: no interface crossings,
interfaces at least 0.042 apart away from the ring, and no oil overhang.

| | Energy | Floor contact radius | Ring r, z | Water / oil pressure at z = 0 | Interface areas wa / wo / oa |
| --- | ---: | ---: | ---: | ---: | ---: |
| Reference | **1.98933** | 0.7832 | 0.699, 0.116 | 2.546 / 1.537 | 0.670 / 1.645 / 2.446 |
| Design default (1 592 steps, 168 s) | 2.26084 (**+13.6 %**) | 0.6222 (−20.6 %) | 0.515, 0.301 | 1.931 / 1.416 | 1.137 / 0.877 / 2.208 |
| + 3 000 gradient steps (`g 200; V; u` ×15, 326 s more) | 2.18447 (+9.8 %) | 0.6506 | 0.519, 0.267 | 1.983 / 1.356 | 1.093 / 0.913 / 2.223 |
| + 40 × (`hessian_seek; g 20; u; V`), 169 s more | 2.10116 (+5.6 %) | 0.6858 | 0.550, 0.227 | 2.256 / 1.420 | 1.029 / 1.024 / 2.211 |
| then + 100 × (`g 50; V; u; hessian_seek`), 895 s more | 2.00337 (+0.71 %) | 0.7514 | 0.643, 0.151 | 2.539 / 1.543 | — |

- **The default answer is a different shape, not a less accurate one.** The
  oil should flow down around the water and flatten it (the ring drops from
  z = 0.30 to 0.12 and the footprint grows 26 %). The gradient flow does
  this so slowly that one step changes the energy by less than 1e-7 while
  the state is still 0.27 above the minimum. The absolute ΔE stop
  (Limitation 1) fires on a transient.
- **The Hessian at the default end is positive definite** (`eigenprobe 0`:
  0 negative of 6 358). So this is a slow descent in a convex region, not a
  saddle. The "index 2" reported earlier (§5) appeared only after
  `hessian_seek` steps had moved the state. Each `hessian_seek` lowers E by
  0.001–0.03, far more than 200 gradient steps (about 0.007), but the
  multipliers jump (water pressure 1.93 → 3.98 → 1.62 between seeks).
- **The stop is a jammed mesh, not slow physics.** From the default end,
  `g 200` alone lowers E by 1.5e-5 at step scale 1e-5. One `V` and one `u`
  (vertex averaging and equiangulation) lower it by 6e-5, and the next
  `g 200` then lowers it by **8.3e-3**, 550× more, at scale 7e-5. The
  generator's final `g 40` and converge loop run no mesh upkeep, so once a
  few facets lock the step scale the absolute ΔE test passes.
- **Getting there is slow even with upkeep.** Both continuations keep
  moving toward the reference (ring dropping, footprint growing,
  E falling), but after 5–8 more minutes they are still 5.6–9.8 % above
  it. Continuing the second one with mesh upkeep in every cycle reaches
  +0.71 % after 15 more minutes, with both pressures within 0.5 % of the
  reference: the Evolver state does converge to the lens reference, which
  confirms it (open item 11), but 20 minutes of solve is not a usable
  default. A seed nearer the equilibrium shape would save most of this.
- **No energy-only check on the default can catch this**: E, volumes and
  the Hessian inertia all look fine. Only a force residual, a long-run
  energy trend or an independent reference shows it. Of the 17 templates,
  this is the worst, and its error is not discretization.

### 9. Zero-vane template (15): the relax loop cannot pass its own test

Template 15 runs its own procedures (`fluid_prepare(0.8)`,
`fluid_relax(2000)`, `fluid_polish(1500)`), not the generic converge.
Stage timings on Linux (one fill):

| Stage | Wall time | Iterations | Converged |
| --- | ---: | ---: | --- |
| `fluid_prepare(0.8)` | 90 s | 600 | — |
| `fluid_relax(2000)` | 224 s | 2 000 (cap) | no |
| `fluid_polish(1500)` (`normal_motion on`) | 142 s | 1 500 (cap) | no |
| Total | **455 s** | 4 100 | audit reports unconverged |

`fluid_relax` stops only when *all* of these hold:

- the relative energy change is below 1e-7;
- the shortest free edge is at least 1/10 of the longest;
- the smallest facet area is at least 1/100 of the largest.

At the end the audit reports an edge-length ratio of **4 380** and an
area ratio of **6.9e7**. A traced run (`MAINT`/`RELAX` prints every 100
iterations) shows the mesh collapsing while the liquid moves:

- the energy falls 6.29 → 5.67 between iterations 300 and 600;
- the smallest facet area falls 2e-4 → 8e-9;
- after the next pass it is 7e-13, and then exactly zero (a division in
  the trace hit ERROR 1258).

`fluid_meshmaint` runs every 100 iterations but deletes only short
interior edges whose ends share exactly two neighbours (`common == 2 and
valence == 2`). It never repairs the collapsing facets, so the mesh
condition never holds. At the end of a traced run, 17 facets are below
1e-6 in area, of three kinds:

- needles with one edge of 2.3e-5 and two of 0.07;
- caps whose edges nearly add up (0.0025 + 0.02 ≈ 0.0225);
- one cluster of three edges of 2–6e-5.

The four shortest edges (2.3e-5 to 5.7e-5) are interior, unfixed and off
every constraint, so they are not protected. In the cluster their ends
share three neighbours, so the `common == 2` rule skips them, and edge
deletion cannot fix a cap at all. Every run spends the full 3 500-iteration budget
and is reported unconverged. The final relative change is 5.7e-6. That is
also above 1e-7: the step scale ends at 1e-3–1e-4 on the degenerate mesh.

### 10. Prototype: R0 and a guarded polish in the real generator

[`r0-r2-prototype.patch`](validation/mesh-audit/r0-r2-prototype.patch)
applies cleanly to this branch (46 added lines in seven files). It adds:

- **R0.** A `ModelDocument` setting `everythingQuantities`, written as the
  header line `everything_quantities`, saved and read in the model JSON,
  accepted by the source importer and compared in the editor's settings
  equality. The generator sets it whenever `mesh.order` is not `linear`.
- **R2/R8.** A study switch `hessian_polish` (JSON key, default off). After
  the converge it emits `check_increase on; hessian_seek 1; hessian_seek 1;
  hessian; hessian; check_increase off`, through the registered actions
  `evolve.check_increase`, `analysis.hessian_seek` and `analysis.hessian`.
  The generator refuses it for gap-energy contacts with "study
  hessian_polish is not available with gap-energy contacts (gap_energy has
  no Hessian)".

Built into the scratch Linux unit target. Each template was regenerated
with `{"mesh":{"order":"quadratic"},"study":{"refinements":0,
"convergence_iterations":1,"hessian_polish":true}}` and loaded by the
engine **without `-q`**:

| Template | Facets | Time | Rel. err | Observables vs reference | Newton steps rejected |
| --- | ---: | ---: | ---: | --- | ---: |
| 01 sessile | 1 120 | 1.0 s | +5.0e-7 | wetted area −0.003 % | 0 |
| 02 pendant | 960 | 1.1 s | +6.2e-7 | wetted area +0.0004 % | 0 |
| 05 plate bridge | 1 472 | 1.3 s | +1.4e-7 | wetted areas 0.000 % / +0.0001 % | 0 |
| 06 rod bridge | 832 | 0.7 s | +2.5e-5 | wetted areas −0.009 % / −0.014 % | 0 |
| 07 sphere bridge | 1 080 | 3.4 s | −4.7e-7 | pressure +2.5e-6 | 0 |
| 11 bubble in drop | 7 092 | 6.6 s | +7.1e-7 | — | 2 (at the 1e-10 level) |
| 13 spline tank | 720 | 1.7 s | +7.1e-6 | — | 0 |
| 12 double bubble | 1 136 | 0.9 s | +3.5e-4 | volumes within 5e-10 | 2 |
| 04 drop on sphere | 1 120 | 1.8 s | **+1.4 %** | volume +1.9e-5 | 1 |

- **R0 works.** Every quadratic file carries the header line and loads; no
  ERROR 1038. Linear designs regenerate unchanged (01 with an empty patch
  differs from the shipped template only in author ids).
- **The guard works.** On 12 and 04 the unguarded route diverged to 164 and
  +465 (§6); here the rising Newton steps are rejected and the state stays
  at the last seek. The double bubble ends at +3.5e-4 in 0.9 s against the
  default's +5.4e-4 in 52 s.
- **The guard does not make 04 accurate.** The drop on a sphere needs a few
  hundred gradient steps before the polish (§6, R4). A one-step converge is
  not a safe default for every design: R2 still needs the relax step, or an
  automatic fallback when the seek scale stays below 1.
- **Unit tests.** The original prototype passed all 10,760 checks in
  312 suites on Windows with the pinned Qt 6.8.3 / MinGW-w64 GCC 13.1 kit.
  On Linux Qt 6.4.2, a matched unpatched control reproduced all 28
  historical failing hashes byte for byte: 13 `fluidSiEmissionCompatibility`
  cases (01–03 and 05–14), 14 `generatorGradient` cases (01–03 and
  05–15), and the finite `fluidZeroVaneEquivalence` fixture. The latter's
  Linux normalized hash is
  `f36cea4e04c8f3e8ea190f4a11c50c6d7ad4c88c02f614b73689bf6f2849a916`.
  The failures predate the prototype. All shipped templates are linear
  with polish off. Keep their pinned-kit baselines. The updated patch
  checks the newly emitted quadratic header and the exact opt-in solve
  commands on template 05. With the added checks the matched Windows run passed 10,765/10,765 in 312 suites. The original Linux prototype alone ran 312 suites, 10,718 passed and 28 failed (the historical run included the scratch regeneration driver). The Linux and Windows unit executables are
  scratch logic builds. Neither was copied to `bin/`.
  Applying the patch also needs `.claude/skills/evolver-mcp-upkeep` (new
  design-format key).

### 11. Which default results are jammed ([`mesh-jam.cmd`](validation/mesh-audit/mesh-jam.cmd))

`g 100` from the default end, then one `V; u`, then `g 100` again. The
final step scale is a cheap detector:

| Template | Scale at the default end | ΔE, `g 100` | ΔE, `V; u` | ΔE, `g 100` after |
| --- | ---: | ---: | ---: | ---: |
| 01 sessile | 0.11 | −7.0e-6 | −1.2e-6 | −9.0e-6 |
| 02 pendant | 0.093 | −9.8e-6 | −1.2e-6 | −1.2e-5 |
| 05 plate bridge | 0.26 | −8.7e-6 | −3.8e-6 | +6.5e-6 |
| 06 rod bridge | 0.25 | −5.9e-6 | −1.3e-6 | −3.0e-6 |
| 07 sphere bridge | 0.19 | −4.0e-6 | −1.5e-5 | −8.6e-7 |
| 12 double bubble | 0.044 | −9.4e-6 | −2.0e-5 | −8.8e-6 |
| 04 drop on sphere (2000-step cap) | 0.098 | −7.8e-4 | +1.1e-5 | −7.2e-4 |
| **10 two-layer** | **1.1e-5** | −1.5e-5 (`g 200`) | −5.8e-5 | **−8.3e-3** (`g 200`) |
| **13 spline tank** | **7.2e-12** | −6.2e-7 | +3.2e-4 | −4.8e-4 |
| **09 tank ring** (cap) | 7.7e-4 | −1.0e-4 | −1.9e-5 | **−8.2e-3** (scale 6.3e-3) |
| 16 flattened tube (cap) | 8.9e-4 | −5.7e-3 | −6.7e-3 | −7.3e-3 |
| 17 elliptic tube (cap) | 1.7e-4 | −1.0e-2 | −3.4e-3 | −2.4e-2 |

- The gap-energy templates all stop at the 2000-step cap. The tank ring
  (09) is jammed: one `V; u` raises the scale eightfold and the next 100
  steps descend 80× faster. The tubes are not jammed, only slow: 16 loses
  about 0.07 % per 100 steps and is 0.74 % above its Newton minimum, and
  17 is still moving 0.6 % per 100 steps (see open item 1).
- Two templates end with a collapsed step scale. In 10 the mesh upkeep
  unlocks a large real descent (§8). In 13 it unlocks motion further
  *below* the reference, because the linear energy there is biased low
  (§5), so 13 needs quadratic, not more gradient steps.
- Everywhere else `V; u` changes nothing material: those stops are slow
  physics on a healthy mesh, which is what the Hessian polish fixes. The
  drop on a sphere is still descending at 7e-4 per 100 steps when the
  2000-step cap ends it.
- Results could flag "step scale collapsed" when the final scale is below
  about 1e-4 of its typical value. It costs nothing and would have flagged
  both bad cases.

### 12. Tank ring angle sweep and corner-energy correction

On the same Linux 2.70a CLI, set both tank angles before `fluid_solve`.
Run `mesh-jam.cmd` up to its first `q`,
then `check_increase on; k 0`, three seeks, `eigenprobe 0`, two Newton
steps, and `k 1; g 20; fluid_report()`. Energies below use the shipped
reference for wetted area. Both Newton steps were rejected in every run.

| Equal wall angles | Default E (2,000 steps each) | E after final relaxation | Negative modes after seeks | Final wall 3 angles |
| ---: | ---: | ---: | ---: | ---: |
| 45° | 1.642341 | 1.613529 | 19 | 7.09–76.12° |
| 50° | 1.774730 | 1.729224 | 28 | 1.62–152.93° |
| 60° | 2.029458 | 1.967039 | 52 | 21.24–94.93° |

The supercritical controls still stall. This experiment does not support
attributing the stall to the equal-angle threshold. The end cap is the
vertical plane y = 0 and its circular rim has finite length. The usual
unbounded straight wedge is a local geometric comparison. Equality is
the marginal case. Keep proposed R11 advisory pending independent
validation. For a future warning, evaluate the liquid-side interior
opening 2α and both angles through the same liquid on the same wetted
seam. Distinguish a negative margin θ₁ + θ₂ + 2α − 180° from equality
within the input tolerance.

Holding the angle fixed and varying transverse gravity gave a stronger
control. At Bo = 0 the 45° ring had index zero, accepted both Newton
moves, retained volume 0.600000 and gave wall angles 45.045–45.104°.
The side contact's axial coordinate y ranged only from 0.462800 to
0.462886. At 60° the zero-g ring also accepted both moves and gave
59.588–59.754° (index 2 before the moves). At Bo = 0.25 both angles
rejected Newton twice. The side-wall ranges widened to 23.35–49.23°
and 46.72–66.81°, respectively. Transverse gravity changes the ring
around its circumference. A zero-gravity 45° ring is a direct control
against diagnosing this finite rim from the contact angle alone.

**Limitation 15.** In `gui/fluid/generator.cpp` the contact loop uses
`wetText` for both `wetting_` (line 830) and `wetted_area_` (837).
Close the oriented boundary of each wetted face before emitting these
quantities. For this annular cap the omitted outer rim contributes
+A₀ = πR². A disk bounded entirely by the moving line gets zero offset.
Sum signed contributions once per face and liquid, counting holes with
opposite orientation. Apply only to known fully wetted fixed seams.
Partial seams require integration between their moving endpoints.

Tested on the 09 seed with R = 1. Set
`wetted_area_Water_Tank_0.volconst := pi` and
`wetting_Water_Tank_0.volconst := -tension_Water*cos(theta_Water_Tank*pi/180)*pi`,
then `recalc`. Area changed from −1.568193583884 to 1.573399069706,
total E from 1.998089576579 to −0.223351892500, and volume stayed
0.416204605151. At the previously reported −0.980 the corrected area
is 2.162. Use the engine quantity offsets for both solve and report.
Refresh the energy offset when a sweep changes angle or tension.

### 13. Quadratic double bubble junction controls

Run `fluid_solve; hessian_seek; hessian_seek; M 2; g 2` on 12 with
`-q`, then dump once. Reload that dump separately for every row.
Use `foreach edge ee where valence==3`. Fix `vertex[ee.midv]` for
midpoints, or `foreach ee.vertex vv where vv.id != ee.midv do fix vv`
for endpoints. Iterating all three quadratic edge vertices fixes both.
After pinning, run `g 1` to initialize pressures, enable
`check_increase`, take two seeks, probe zero and take one Newton step.

| Fixed vertices | Seek scales | Newton result | Final E |
| --- | --- | --- | ---: |
| None | 0.575785, 0.145937 | rejected | 5.72499906768 |
| 36 midpoints | 0.783346, 0.454650 | rejected | 5.72498112114 |
| 36 endpoints | 1.00510, 1.01590 | accepted | 5.72497920111 |
| All 72 | 1.00005, 1.00012 | accepted | 5.72498632712 |

Every probe returned index zero. Both final volume residuals were below
6e−12. Fixing endpoints alone removes the failure on this state while
leaving the quadratic midpoints mobile. This narrows open item 9 to
directions involving endpoint motion or its coupling to other degrees of
freedom. Pinning alters the variational problem. Retain R8 for production.

An independent Cartesian check fixes all but one endpoint and its
adjacent midpoint. Freeze the two pressures after one gradient step,
turn normal projection off, and dump the 6 × 6 Hessian of the resulting
energy E − p₁V₁ − p₂V₂. Central mixed energy differences on the same
coordinates test both diagonal blocks and their coupling. At step 3e−6,
maximum absolute differences divided by the largest entry of each block
were 6.55e−6 (endpoint), 4.51e−6 (midpoint) and 2.17e−5 (coupling).
At 3e−5 they were 6.81e−4, 4.37e−4 and 4.57e−4. This single-edge check
supports the assembled Cartesian derivatives. The constrained, projected
Newton direction and its near-null modes still need testing.
Run `python3 $A/junction_hessian_fd.py bin/evolver /path/to/12.dmp`
using the shared pre-pinning dump above.

The full constrained Newton direction gives a second diagnostic. Reload
the unpinned state, repeat `g 1; hessian_seek; hessian_seek`, then use
`hessian_menu` items 1, 2, 3 once. Restore with 7 before each move
(4) along that same direction. With signed scales ±0.002 and scale zero,
centered differences give slope −6.08241e−5 and curvature +6.42804e−5.
The local parabola predicts scale 0.9462 (also 0.9462 at ±0.005).
The measured energy goes from 5.724999068 at zero to 5.724995469 at
0.1, then 5.725672758 at one. A full step exceeds the interval where
the local quadratic model predicts energy well. A cut step by itself
cannot establish an incorrect Hessian entry.

### 14. Finite wall drop on the elliptic tube

Template 17 supports a bounded partial-wetting drop at 30° in the
numerical tests. The first seven cycles sampled an elongating transient.
Use `th := 30; recalc; fluid_solve`, then repeat `g 200; V; u` 100
times. Repeat independently at 75°. Measure the contact-line span as
`max(vertex where on_constraint 1,z)-min(vertex where on_constraint 1,z)`.
Quantities below are immediately after mesh maintenance.

| Angle | Cycle | E | Contact span |
| ---: | ---: | ---: | ---: |
| 30° | 0 | −3.683645 | 1.647004 |
| | 7 | −3.878460 | 1.691708 |
| | 50 | −4.322638 | 1.959809 |
| | 100 | −4.326800 | 1.960522 |
| 75° | 0 | 57.969438 | 1.112784 |
| | 7 | 57.969647 | 1.114732 |
| | 50 | 57.962777 | 1.115093 |
| | 100 | 57.964213 | 1.115134 |

At cycle 100 the volume residuals relative to the target 0.2 were
−3.00e−6 and +1.27e−5 in absolute volume units. The 75° final step
scale was zero. For an independent check, minimize the continuum free
area minus cos θ times the actual elliptic wall area at exactly fixed
volume. The Ritz surface uses two reflection planes and a free contact
footprint around one end of the ellipse. Increasing polynomial degree
from 2 to 3 gives spans 1.961743 → 1.960963 at 30° and
1.118313 → 1.115624 at 75°. The degree-three energies are −4.34713615
and 57.96013072. Both fits have positive minimum Hessian eigenvalues
in their coefficient basis (0.001956 and 0.004104). Increasing quadrature
from 32 to 48 points per coordinate changes each span by less than 3e−7.
This establishes a finite local minimum within the trial family. A whole-drop calculation also tests 12 symmetry-breaking modes in the
footprint and free surface. The smallest curvatures were +0.39658 at
30° and +0.78415 at 75°, with odd gradient norms below 6e−15.
Global minimality and perturbations outside the tested space remain open.

Reproduce with `python3 $A/elliptic_drop_ritz.py 30 3 48`, then change
30 to 75. The template has σ = 72.75, Bo = 0 and V = 0.2.

### 15. Two-layer continuation and refinement from above

The independent shooting calculation gives E = 1.98932801033 with
residual 1.89e−15. Start from the shipped 10 default and immediately
repeat `g 50; V; u; hessian_seek`. This omits the 40 preliminary
seek-first cycles in §8, so the two cycle-100 readings differ.
Refine once after cycle 500 and repeat the same maintenance cycle.

| State | Facets | E | Relative error | Floor r | Triple r | Triple z |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Default | 12,488 | 2.260836607 | +13.65% | 0.622200 | 0.514634 | 0.300728 |
| Cycle 100 | 12,488 | 2.032817942 | +2.186% | 0.724349 | 0.602110 | 0.176888 |
| Cycle 300 | 12,488 | 1.989532160 | +0.01026% | 0.783352 | 0.699620 | 0.116443 |
| Cycle 500 | 12,488 | 1.989502184 | +0.00876% | 0.783356 | 0.699690 | 0.116365 |
| Refined, cycle 100 | 49,952 | 1.989370169 | +0.00212% | 0.783233 | 0.699455 | 0.116247 |

The signed energy error fell by a factor of 4.13 on refinement. Both
final volumes were 0.348265589169 (target 0.34826558916938311) and
the pressures were 2.54607125 and 1.53666927. Energy still drifted
1.44e−6 over coarse cycles 480–500. Treat this as convergence at the
mesh-error scale. The run recorded 471 indefinite-Hessian warnings
(indices 1–2), so these energy and geometry checks do not certify inertia.

As an independent ladder, use `g 20; u; V; g 20` on the unrefined
generated seed. After 220 cycles E = 1.990136381 (3,084 facets).
One refinement and 60 cycles gave 1.989509804 (12,336 facets).
Both starting schedules approach the same reference from above.

Reproduce the main ladder by keeping the procedure definitions and
initial `fluid_solve` line in `lens-continuation.cmd`. Replace the
remainder starting at its first `eigenprobe 0` with:

```evolver
for (kk:=1; kk<=500; kk+=1) {g 50; V; u; hessian_seek; cen(); ring()};
r;
for (kk:=1; kk<=100; kk+=1) {g 50; V; u; hessian_seek; cen(); ring()};
q
q
```

The initial 38 triple edges also give a fixture for R9. For each edge,
project the three opposite facet vertices into the plane normal to the
edge, relative to its first endpoint. Sort the three rays by azimuth.
The phase common to a pair of consecutive interfaces owns the included
sector. This preserves reflex angles. The seed's length-weighted
water/oil/air sectors were 92.93°/92.93°/174.13°. At cycle 200 of the
independent seed ladder they were 161.85°/50.41°/147.74°. The normalized
mean tension imbalance fell from 0.405 to 0.0031 (norm of the vector sum
of tension-weighted unit rays divided by the sum of tensions).

## Limitations of the Design page and tools

Ranked by effect on results, then on cost.

1. **No equilibrium test.**
   - Code: `evolve.converge` (`gui/actions.cpp:813-829`) stops on an
     absolute per-step energy change. The generator always ends with it
     (`gui/fluid/generator.cpp:1079`).
   - Defaults: `StudySettings` = tolerance `1e-7`, limit 2000
     (`gui/fluid/fluiddesign.h:53`).
   - The check uses no step scale, gradient norm, volume residual or
     contact-angle residual. It never runs a Hessian check, so a stalled slow
     mode is reported as settled.
   - Results show contact-angle statistics but do not compare them with the
     prescribed angle.
   - Results never say why the solve stopped. `gui_converge_steps` is read
     only by verification routes (`verify_fluidphysics.cpp:138` and others);
     `fluid/results.cpp` raises warnings only for crossings, run-off, guard
     holds and stale values. A run that hit the 2000-step cap looks the same
     as one that met the tolerance.
2. **Plain gradient by default.** Hessian appears only for the
   `hessian_interleave` experiment, which is restricted to one domed-tank case
   (D-232, `generator.cpp:1376-1398`). Conjugate gradients are off for tank
   contacts (D-165).
3. **Linear elements by default, and the higher orders the page offers do
   not run.** Error is dominated by contact-line chords on curved walls.
   - The Design page's Element order box offers linear, quadratic and
     lagrange (`designpanels.cpp:580-588`; `generator.cpp:176`, `:740`).
   - A quadratic or lagrange body design fails at load with `ERROR 1038`,
     because `symmetric_content` needs `convert_to_quantities` (§6). No test
     loads such a file; `test_generator.cpp:415` only checks that
     generation succeeds.
   - Designs with parametric-boundary contacts (catenoid rings) refuse
     quadratic at generation (§6).
   - `fluid_report` measures contact angles from flat facet normals. That is
     an O(h) estimate, and it is worse on coarse quadratic meshes (§7).
     Wetted area comes from edge integrals and agrees with the references
     under quadratic (§6); contact length was not checked.
4. **General-purpose energy terms emitted unconditionally**
   (`generator.cpp:745-801`, `:831`, `:912`):
   - gravity as a three-component general `facet_vector_integral`, even when
     the direction is −z or gravity is off;
   - `gravity_wall_*` edge integrals with very large expressions on curved
     walls, even when `bond = 0`;
   - `tension_update_*` on every facet, even when the tension is never
     changed at run time;
   - `integral_order_1d` raised to 8, 16 or 20 for prism and curved-gradient
     contacts, which multiplies every edge integral's cost.
5. **Over-refined seeds and a fixed refinement count.**
   - The seed is built at the target length `h` (561 vertices for a 4 mm³
     drop) and then refined `refinements` more times. Contact edges get one
     extra refinement first.
   - Final meshes are 4–28k facets regardless of the accuracy needed, with
     no error estimate driving refinement.
   - Template defaults are 1–3 refinements, but a new design's default is
     `refinements = 3` (`fluiddesign.h:53`), 64× the seed facet count.
6. **Seed volume mismatch.** Generated seeds start at 0.83–1.39× the target
   volume (rows 03, 04, 08, 09). The first projection steps make large
   normal moves and spoil the mesh, which is fatal to an early Hessian.
7. **Pole-fan sphere caps** (§4), and earcut fans with valence up to 45 on
   revolved spline walls (template 13).
8. **`gap_energy` blocks every Hessian route** for tubes and tank rings.
   Their default solves hit the 2000-step cap with a 7° (tube) to 55°
   (tank-ring wall 3) contact-angle spread. The generator's own
   `gap_constant := v` assignment cannot switch it off for a Hessian step:
   only the single-letter `k v` clears `web.convex_flag` (§5).
9. **No symmetry reduction.** Axisymmetric or mirror-symmetric designs
   (sessile, pendant, bridges, catenoid, bubble-in-drop) are solved on the
   full 3D domain. A hand file would often model a half or a sector with
   mirror constraints. This is a valid factor of 2–8 in cost, but it
   suppresses asymmetric modes, so it must stay opt-in (see the stability
   notes in `reference/collicott-guide/ch14-16-stability-critical-wetting.md`).
10. **A run-time-flexible header costs every run.** Gravity components, bond
    and tension are run-time parameters so that Study can sweep them. That
    flexibility is paid for on every step of every run that does not use it.
11. **Some states have no safe Hessian path.** The quadratic double bubble
    (triple junction) has negative Hessian directions that pinning the rigid
    motions does not remove. The drop on a sphere diverges unless it is
    relaxed first. In both cases bare `hessian` diverges and `hessian_seek`
    stalls (§6). An inertia test does not catch it: after two seeks the
    quadratic double bubble reports index 0 by `eigenprobe 0` and its next
    Newton step still raises E from 5.72698 to 5.764 and then 164. The
    guard has to be on the energy; `check_increase on` provides it (§10).
12. **The only general-purpose accelerators are restricted.** Hessian
    interleaving and the fixed-scale window are limited to one domed-tank
    gas case and are labelled "not scientifically qualified"
    (`designpanels.cpp:729-732`). The page exposes no Hessian polish for any
    other design, although §6 shows it is the largest single gain.
13. **The final converge runs no mesh upkeep.** After the last refinement
    the generator emits `g 40` and the converge loop, with no `V`, `u` or
    weeding. When a few facets degrade, the step scale collapses and the
    absolute ΔE test passes on a jammed mesh. In the two-layer template one
    `V; u` made the next 200 steps 550× more effective (§8). The sessile
    drop and rod bridge showed no such effect (1–2× either way), so the jam
    depends on how far the shape still has to move.
14. **Template-specific loops can make convergence unreachable.** The
    zero-vane template's `fluid_relax` requires mesh-ratio conditions that
    its `fluid_meshmaint` cannot restore once facets collapse (§9). From
    about iteration 500 the step scale is exactly 0, yet the loop runs to
    its 2000 and 1500 caps. The audit reports the failure correctly, but
    only after 455 s per fill point.
15. **Wetted area is wrong when the wet region reaches a wall corner.** The
    wetting energy and the reported wetted area integrate one contact loop.
    In the tank ring (09) the liquid wets the floor out to the floor–wall
    corner, where no surface edge exists, so the corner circle's term is
    missing: Results print the floor's wetted area as −0.980 (= −π r_c²,
    r_c = 0.559) instead of π R² − π r_c² ≈ 2.16. The wetting energy has
    the same missing constant (−σ cos θ π R²), so the shape and the angle
    are right, but the reported energy and wetted area are not physical.
    The generator knows the corner and could add the constant, as Evolver's
    `volconst` does for volumes.

## Recommendations

### R0. Make the offered element orders load (small change, do first)

Emit `everything_quantities` in the generated header whenever
`mesh.order` is not `linear`, and add a test that *loads* a quadratic and a
lagrange design in the engine and runs `fluid_solve` and `fluid_report`.

The output is one header line, but the authoring model cannot express it
yet. `ModelDocument` settings have no `everything_quantities` field, and the
source importer does not list the keyword. Add it the way
`symmetric_content` is handled:

- emission (`authoring/modeldocument.cpp:2311`);
- JSON (`:3005`, `:3130`);
- import (`authoring/sourceimport.cpp:550`, `:1825`, `:3981`);
- keyword coverage.

Then set it from `generator.cpp:740` next to the order. A `read`-section
`convert_to_quantities` is too late, because the load itself fails.
Then teach the generator to emit boundary-parameter midpoints so that
parametric-boundary designs (catenoid, pinned rims) can use quadratic too.
Without R0, R2 is unreachable from the Design page.

### R1. Replace the final converge with a staged schedule that certifies equilibrium

Before any refinement:

1. Ramp the volume.
2. Run `g` until the volume residual is below 1e-9.
3. Run `u` and `V`.

Then, at each level:

1. Run `g 10`.
2. Run `hessian_seek` until the energy change is below `tol·|E|`.
3. Run `hessian` once or twice, and accept a step only if the energy did not
   rise and `hessian` reports no negative eigenvalue (`eigenprobe 0`).

Between the levels and inside the final loop, run `V` and `u` every few
dozen steps (and weed slivers), so a jammed mesh cannot pass the stop test:
in the two-layer template one `V; u` made the next 200 steps 550× more
effective (§8).

Finally:

- Stop on a *relative* energy change (1e-10) together with an observable
  test: contact-radius or wetted-area change < 1e-5 between Hessian steps,
  and volume residual < 1e-10·V.
- If any Hessian step increases the energy, fall back to the existing
  gradient converge. Record which path certified the result.
- Use Results' existing per-run provenance to show "certified: Hessian, n
  negative modes 0" or "gradient plateau: not certified".

**Acceptance.** Templates 01, 02 and 04 must land within 1e-4 of the yl.py
and closed-form wetted areas, and the reported mean angle must be within
0.05° of the prescribed angle.

### R2. Offer quadratic as the accuracy route and make it the default for smooth statics

Measured route (§6): generate quadratic with `refinements = 0`, run the
approach and the final `g 40`, skip the long converge, then `hessian_seek ×2;
hessian ×2` with the Newton steps guarded by `check_increase` (R8).
Prototyped as the study switch `hessian_polish` (§10). On rows 01, 02, 05, 06, 07, 11 and 13 this took 0.8–7.3 s for
+1e-7 to +2.5e-5 energy error and wetted areas within 0.014 %. The shipped
defaults take 2–73 s for +1e-4 to +4.6e-3 and wetted areas off by
0.2–2 %.

Raising order is better than refining. A quadratic solve on the *unrefined*
seed beat the full default on every smooth single-body template (§2, §6), at
1/10 of the time or less. The work needed:

- Teach `fluid_report` to measure angles at quadratic edge midpoints or by
  wall-normal projection, and check wetted area and contact length under
  quadratic (D-069 covers midpoint emission).
- Keep linear for zero-vane, prism-tube and gap-energy designs until each
  has its own gate.
- Run the FM1–FM7 physics gates and `verify_fluidphysics` under both orders.

### R3. Emit the cheapest exact energy form

- **Gravity off and not run-time.** Emit no gravity methods: no facet
  integral and no `gravity_wall`.
- **Gravity along a coordinate axis, fixed during the run.** Emit
  `gravity_method` (compiled) or the single-component integrand. For −z,
  emit native `gravity_constant` with body `density` when every body has
  its own density. This is 2.3–2.9× faster per step, with an identical
  energy measured to 12 digits.
- **Sweep or run-time direction.** Keep the current general form, and say
  in Study that it costs about 3× per step.
- **`tension_update`.** Emit it only when the tension is a run-time or swept
  parameter.
- **Integration orders.** Reconsider `integral_order_1d` 8/16/20 per
  integrand degree, or apply them only to the instances that need them.
  Evolver applies one global order.

### R4. Start the seed at the target volume and make density proportional to the requested accuracy

- Scale or offset the seed so that its own volume equals the target (the
  `fluidshape` volume correction already exists for fluid shapes). Do the
  same for cylinder, cap, revolve and solder seeds.
- Replace "`target_length` + fixed `refinements`" with an accuracy request:
  - Build a coarse seed (≈ 100–500 facets).
  - Refine with contact-edge pre-refinement while the Richardson estimate
    between the last two levels exceeds the requested tolerance on the
    chosen observable.
  - Two levels give the estimate for free. The hand ladders show clean
    O(h²) (linear) and O(h⁴) (quadratic, observed) behaviour.
- Replace pole fans with an icosahedral or geodesic cap, or a cap mesh with
  rings whose count shrinks toward the pole.

### R5. Unblock Hessian for gap-energy designs

`gap_constant := 0` does **not** work: the assignment leaves
`web.convex_flag` set, and `hessian.c:1651` refuses with ERROR 1604. The
single-letter `k 0` works (§5). Options, in order of effort:

1. Emit `k 0` / `k <v>` for the polish instead of the assignment. On the
   flattened tube (16) this gives a stable polish that lowers E 0.61 % and
   moves the pressure 9 % from the capped default. On the elliptic tube (17)
   the polish ran away, so each prism shape needs its own gate, and the
   result must be re-relaxed with `k 1; g 20` before reporting.
2. Fix the engine so that `gap_constant := v` does what `k v` does
   (`evalmore.c:654` versus `:450-456`). That is a legacy-C behaviour change:
   document it and check the zero-vane gates (D-206, D-207, D-225).
3. Add a Hessian to `gap_energy` in `src/` (method4.c). The engine says this
   "would need third derivatives" of the constraint; a Gauss-Newton
   approximation may be enough for a penalty term.

### R6. Make the Design page show these trade-offs

- Before Generate, show:
  - estimated final facets and seconds per step;
  - the gravity form chosen;
  - "certified by Hessian / not certified";
  - the seed volume ratio.
- After Solve, show:
  - the angle residual (mean − prescribed) on each contact;
  - the observable change between the last two refinement levels;
  - an explicit warning when the converge loop hit its step limit. Templates
    04, 09, 16 and 17 hit the 2000-step cap silently. The value is already
    in `gui_converge_steps`; only `fluid/results.cpp` needs to read it.

### R7. Report a second-order contact angle

Replace the flat-facet angle in Results with the two-ring quadratic fit
(linear meshes) or the curved-patch tangent (quadratic meshes) from §7.
Compute it in C++ from the published geometry snapshot, not in the Evolver
command language. On the tested meshes this cut the angle error from
0.6–1.6° to 0.02–0.09° (linear). Keep the facet value as a resolution
indicator: the gap between the two is a cheap local error estimate.

### R8. Guard the Hessian polish, and keep triple junctions linear for now

- Run the bare Newton steps under `check_increase on`. The engine then
  restores the coordinates of any `hessian` step that would raise the
  energy (`src/hessian.c:339`, WARNING 1596); measured on 12 and 04, the
  energy after the rejected step and a `recalc` matches the one before it
  to all 12 printed digits.
  Report which steps were rejected.
- Do not gate on inertia. At the end of a one-step converge, `eigenprobe 0`
  finds 2 negative directions on 04, 05 and 07 and 6 on 11; one or two
  `hessian_seek` steps clear them (except on 04). The quadratic double
  bubble shows index 0 after two seeks, and its Newton step still climbs
  from 5.72698 to 5.764.
  On linear meshes against concave curved walls the energy test can favour
  a biased state (template 13, §5), so pair it with an observable check.
- For designs with a triple junction (double bubble, two-layer tank), run
  the polish in linear until the quadratic indefiniteness is understood.
  Pinning rigid motions was tested and does not help (§6).
- Relax for a few hundred `g` steps before the first Hessian step when the
  seed starts away from its target volume (drop on a sphere; R4).

### R9. Seed multi-fluid designs near their equilibrium arrangement

The two-layer design stacks two equal cylinders. Its equilibrium is an oil
lens that has flowed down around a flattened water drop (§8). Gradient
descent needs thousands of steps with mesh upkeep to cover that distance,
and the default stops on the way.

- For stacked or nested liquids, check the spreading coefficient
  S = σ_a − σ_b − σ_ab at each triple line and warn when the seed's
  interface angles are far from the Neumann angles. Here S = −7.25 mN/m and
  the seed puts a 90° corner where the equilibrium has 161°/51°/148°.
- Offer an axisymmetric pre-solve (as in `lens_drop_ref.py`) when every
  body is coaxial with the gravity axis and a floor. Then build the seed on
  the solved meridians. `gui/fluid/meniscus.cpp` already shoots
  zero-gravity meridians (plate bridge and tube sleeve, CC-15) with RK4 and
  bisection; a gravity, three-interface version would extend it.
- Name the scenario honestly: the "box tank" in this template never
  touches the liquid. A Design check could flag wall features that no
  liquid contacts.

**Design check specification.** At a valence-three material junction,
identify the three distinct phases and their pairwise tensions in common
units. Require finite positive values. For each phase i compute
Sᵢ = σⱼₖ − σᵢⱼ − σᵢₖ. Positive Sᵢ favors a film of i between j and k.
Zero within tension uncertainty is the degenerate limit. In either case
flag the assumed three-interface seed. For a strict triangle compute
the angle through i as acos[(σⱼₖ² − σᵢⱼ² − σᵢₖ²)/(2σᵢⱼσᵢₖ)].
Compare against the oriented seed sectors in a plane perpendicular to
each junction tangent, weighted by segment length. Show sector ranges,
angle residuals and the phase labels. Report a zero-length edge or
missing tension as indeterminate. Re-evaluate for tension sweeps.
Fixtures should include the 10 tensions above, equal tensions (120°
each), and 1:1:2 on both sides of the spreading threshold.

### R10. Make the zero-vane relax loop able to finish

- Separate the energy test from the mesh-quality test, and report which one
  failed. Today the loop runs to its cap whenever the area ratio exceeds 100,
  even when the energy change is 0 (§9).
- Repair collapsing facets in `fluid_meshmaint`: weed edges below a length
  threshold whatever their neighbour count (`t` with a small length, or
  `delete` on constraint edges), and run `w` (`areaweed`) for zero-area
  facets. The current rule deletes only interior edges whose ends share
  exactly two neighbours.
- Stop when the step scale has been exactly 0 for 100 iterations and report
  it as a stall. That alone saves about 1 500 iterations (≈ 150 s) per fill
  point.
- Tested and rejected: adding `delete edge where not fixed and length <
  0.02*hh` and `delete facet where not fixed and area < 0.0005*hh^2` to
  `fluid_meshmaint`. Around iteration 490 it changed the surface's Euler
  characteristic from 0 to 2, `fluid_topocheck` aborted the relax, and the
  run ended in 70 s with a volume error of 1.7e-4. Weeding there has to
  keep the topology: restrict it to valence-2 interior edges, check χ after
  each pass, and prefer `u` and `V` on the vane seam.

## Open items for the next session

1. Done after the first handoff: linear Hessian after the default solve for
   10, 13, 16 and 17, and quadratic polish for 04, 12 and 13 (§1, §5).
   Gap-energy templates need `k 0`, not `gap_constant := 0`
   ([`gap-off-hessian.cmd`](validation/mesh-audit/gap-off-hessian.cmd)).
   The equal-angle tests are complete (§12). At both 50° and 60° the
   solve capped and both Newton steps were rejected. R11 remains an
   advisory candidate. The 17 axial-span follow-up is in §14.
2. Done after the first handoff: `bridge_gravity_ref.py` gives true
   references for rows 05 and 06. They agree with the converged quadratic
   values to 1e-9 and 3e-6.
3. Done after the first handoff: the spline-tank reference
   (`spline_tank_ref.py`, E = −0.169180662) confirms the quadratic result;
   the linear default is 4.6e-3 too low. The term split (§5) puts the bias
   in the free area: the circular segments between contact chords and the
   round wall are never covered. Still open: whether more contact
   pre-refinement, or a segment-area correction like Evolver's gap energy,
   removes it in linear.
4. Prototype R1 and R3 in `generator.cpp` behind a study flag:
   - `study.certify = hessian`;
   - `gravity_form = auto|general`.

   Measure against these tables. Follow `.claude/skills/evolver-mcp-upkeep`,
   since action and generator energies change. Template bytes will change,
   and so will FM gates that pin template hashes.
5. Check the per-step cost of the `pin_*` stability quantities and the prism
   wall fields (templates 16 and 17, `integral_order_1d 8`) the same way as
   §3.
6. Done: zero-vane template 15 profiled (§9). Its relax test cannot pass
   once facets collapse; see R10. Still open: where the collapsing facets
   sit (vane edge, wall seam or contact line), and whether `t`/`w` in
   `fluid_meshmaint` keep the area ratio below 100. Its schedule is
   governed by D-206, D-207 and D-225.
7. Prototype R0 (header keyword plus a load test) and R2's one-step-converge
   route in `generator.cpp`. Then rerun §6 through the GUI's own engine
   path. The §6 sweep was stopped after Q2 for 01 and 02. Q2 for the other
   templates, and all of L2 and Q3, were not run.
8. Sessile drop: Q1 (4 480 facets) was not more accurate than Q0
   (+1.0e-6 against +5.0e-7), whereas §2's seed with `M 2` and one `r`
   reached +5.3e-8. It is not the integration order: `integral_order_2d`
   4 and 6 gave +2.4e-6, and `integral_order_1d 8` gave the identical
   +9.98e-7. Vertex averaging between Hessian steps moved it to +6.7e-7
   (Q1) and +4.6e-6 (Q0). The likely cause is the mesh layout left by contact
   pre-refinement, equiangulation and weeding; the Hessian moves vertices
   only along the normal. Low priority: 1e-6 is far below practical
   needs.
9. Find why the quadratic double bubble's Hessian disagrees with its
   energy. New evidence: after one `hessian_seek` the index is 0, but each
   further seek picks a step scale that halves (0.086, 0.044, 0.022) and the
   energy falls only linearly (3.8e-4, 1.6e-4, 6.7e-5). On the sessile drop
   the same seeks pick scale 1.0 and converge quadratically (ΔE 2.6e-4,
   2.5e-6, about 1e-14). The short seeks motivated the derivative and finite-step checks in §13. A shared
   interface alone is not the cause: the quadratic bubble in drop (two
   bodies, one shared interface, no triple junction) takes the full Newton
   step and then moves only at the 1e-10 level. Ruled out so far:
   - `symmetric_content` (removing it gives the same scales, 0.01–0.36);
   - `hessian_normal` (off gives index about 940 and scale 5e-5, far
     worse).

   `hessian_diff on` would compare with a difference Hessian but refuses
   constrained quantities (ERROR 3902). Suspect the second derivatives at
   the triple-junction edges and their midpoints, where the normal-motion
   projection is ambiguous. The four controlled pinning runs in §13 isolate the
   failure to directions involving junction endpoint motion. The
   midpoint-only test still fails. A constrained finite-difference
   comparison at a mobile endpoint remains open.
10. Implement R7 in C++ against `angle_est.py`. The fit is checked on
    planes (01, 06) and spheres (07); the drop on a sphere and the
    revolved and prism walls are not checked yet.
11. Closed for the energy and shape refinement check (§15). R9 has a
    phase-sector diagnostic and fixtures in the implementation plan.


## Reproduce

```sh
cmake -S . -B build -DCMAKE_POLICY_VERSION_MINIMUM=3.5 -DEVOLVER_HEADLESS=ON -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel 4
export EVOLVERPATH=$PWD/fe:$PWD/doc
A=planning/fluid/validation/mesh-audit; chmod +x $A/run_template.sh
mkdir -p /tmp/runs && $A/run_template.sh gui/fluid/templates/01-sessile-drop.fe /tmp/runs
bin/evolver -f $A/template-then-hessian.cmd gui/fluid/templates/01-sessile-drop.fe < /dev/null | grep -E '^PST|^BODY'
bin/evolver -f $A/template-seed-quadratic.cmd gui/fluid/templates/07-sphere-bridge.fe < /dev/null | grep -E '^PST|^BODY'
python3 $A/mkcap.py 0.197078008978199 60 1 /tmp/sessile.fe && bin/evolver -f $A/ladder-linear.cmd /tmp/sessile.fe < /dev/null | grep LEVEL
python3 $A/yl.py 0.197078008978199 60 1 sessile      # pendant: ... 90 -1 sessile
python3 $A/bridge_ref.py 1.3107962043836836 1.441875824822052 45 1   # about 7 minutes
python3 $A/bridge_gravity_ref.py 0.73320044618783098 0.309569412595007 90 90 1   # under 1 s
python3 $A/spline_tank_ref.py 0.38520341148 60 1                                   # about 1 s
python3 $A/lens_drop_ref.py 0.34826558916938311 0.34826558916938311 1.931 1.4156 0.6222 0.3757 0.7525 0.33 0.52 0.85   # §8, under 1 min
bin/evolver -f $A/lens-continuation.cmd gui/fluid/templates/10-two-layer.fe < /dev/null | grep -E '^STEPS|^STAT|^RING|^CYCLE|Eigencounts'
bin/evolver -f $A/mesh-jam.cmd gui/fluid/templates/01-sessile-drop.fe < /dev/null | grep '^JAM'   # g 100 before and after one V; u
python3 $A/meshq.py gui/fluid/templates/*.fe
bin/evolver -f $A/gap-off-hessian.cmd gui/fluid/templates/16-flattened-tube.fe < /dev/null | grep -E '^PST|^BODY|fluid_report wall'
# §6: build evolver-gui-unit with regen_driver.cpp (see its header), then
REGEN_IN=gui/fluid/templates/02-pendant-drop.fe REGEN_OUT=/tmp/q0c1.fe \
  REGEN_PATCH='{"mesh":{"order":"quadratic"},"study":{"refinements":0,"convergence_iterations":1}}' \
  QT_QPA_PLATFORM=offscreen build-gui/gui/bin/evolver-gui-unit regen
bin/evolver -q -f $A/generated-then-polish.cmd /tmp/q0c1.fe < /dev/null | grep -E '^PST|wetted_area'
# §10: apply the prototype in a scratch worktree, rebuild the unit target, then regenerate and load without -q
git apply $A/r0-r2-prototype.patch
REGEN_IN=gui/fluid/templates/05-plate-bridge.fe REGEN_OUT=/tmp/r2.fe \
  REGEN_PATCH='{"mesh":{"order":"quadratic"},"study":{"refinements":0,"convergence_iterations":1,"hessian_polish":true}}' \
  QT_QPA_PLATFORM=offscreen build-gui/gui/bin/evolver-gui-unit regen
bin/evolver -x -f $A/prototype-solve.cmd /tmp/r2.fe < /dev/null | grep -E '^PROTO|^BODY|wetted_area|1596'
# §7: append  dump "/tmp/s.dmp";  to a run, then
python3 $A/angle_est.py /tmp/s.dmp 1:0,0,-1        # wall label : normal out of the liquid
python3 $A/angle_est.py /tmp/b.dmp 1:S:0,0,1.441875824822052:-1 3:S:0,0,-1.441875824822052:-1   # sphere walls
```

The command files use `t0`/`clock` for CPU time. `ladder-quadratic.cmd`'s
`wet` column uses vertex chords and is not valid under `quadratic`; use the
energy and height columns.

The closed-form references, all in model units with tension 1:

- **Catenoid.** Solve `a cosh(0.55/a) = 1` and take the larger root,
  a = 0.80457782. Then A = π a (2h + a sinh(2h/a)) = 6.5116735251.
- **Double bubble**, V = 0.625 and 0.375. The three caps meet at 120°, with
  1/r₃ = 1/r₂ − 1/r₁. This gives r₁ = 0.55271748, r₂ = 0.48228489 and
  A = 5.7249760486.
- **Bubble in drop.** Concentric spheres with water volume 1 and bubble
  0.0277492292 give E = 5.3682829147.
- **Drop on a sphere at 90°.** The two spheres are orthogonal:
  R_s = 2/2^{1/3}, ρ = 0.69134424, E = A_free = 4.2022087558,
  P = 2.89291483.
- **Sessile and pendant drops** (`yl.py`).
  - Sessile: E = 0.904944352035, wetted area 1.07932649426,
    height 0.326598617453.
  - Pendant: E = 1.26567851364, wetted area 0.62658793698,
    height 0.469564573561.
- **Sphere bridge** (`bridge_ref.py`): E = 0.821611847643,
  P = 0.96125770488, both wetted caps together 4.53983124131.
- **Gravity bridges between horizontal planes** (`bridge_gravity_ref.py`,
  Newton continuation in Bond number; checked against the zero-g cylinder
  to 1e-16).
  - Plate bridge (H 0.733200446, V 0.309569413, 90°/90°, Bo 1):
    E = 1.79892062909, P(z=0) = 3.0965256072, wetted areas bottom
    0.486681668872 and top 0.359018939793.
  - Rod bridge (H 0.366600223, V 0.154784706, 60°/60°, Bo 1):
    E = 0.411847669467, P(z=0) = 0.0672734500791, wetted areas plate
    0.511269097322 and rod end 0.497999105984.
- **Spline tank** (`spline_tank_ref.py 0.38520341148 60 1`). The wall is
  R(z) = a + b t + c t² with t = 2z/h − 1, from the generated constraint.
  Apex z₀ = 0.69062198621; contact at r = 0.460986105687,
  z = 0.778527488787. E = −0.169180661895, wall wetted area 2.02571257511,
  contact length 2.89646112606.
