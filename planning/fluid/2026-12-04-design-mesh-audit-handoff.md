# Design workspace mesh and result audit — handoff

4 December 2026. Baseline `b292cba` on branch `claude/sleepy-mendel-tq3jau`.
Analysis only: no generator, engine or GUI source changed. Scripts and command
files are in [`validation/mesh-audit/`](validation/mesh-audit/). Raw logs were
left untracked; rerun the scripts to regenerate them.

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
3. **The model stays linear.** The generator already supports `quadratic`
   (`mesh.order`), and its line-integral wetting works in it. With
   `quadratic` plus Hessian, the *unrefined generated seed* beats the full
   default solve by 250–7500× in error and 7–70× in time on every smooth
   single-body case tested: sessile, pendant, sphere bridge, bubble in drop and
   catenoid.
4. **Raw-seed Hessian is not safe everywhere.** Quadratic + Hessian straight
   from the seed diverged on:
   - the solder column (pinned rings, seed volume 39 % off target);
   - the two-layer tank (two bodies);
   - the double bubble (shared interface);
   - the drop on a sphere (rotational neutral modes).

   Starting from the gradient-relaxed default state, the solder column polishes
   cleanly in quadratic and the drop on a sphere in linear. The two-layer tank
   still diverges and is not at equilibrium after its default solve (§5). `gap_energy` has no Hessian, so no tube or tank-ring
   template can use Hessian at all.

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
| 04 drop on sphere, 90° | 4 480 | 111.9 s | **2000-step cap** | +1.6e-3 | +3.0e-4 | wet area +8.2 %, pressure +0.48 %, angle 88.5° |
| 05 plate bridge, Bo 1, 90° | 5 888 | 59.8 s | 1390 steps | +1.2e-4 | +9.8e-5 | bottom wet area −1.41 % → −0.04 % after Hessian; top +1.81 % → −0.02 %. Energy looked converged, the footprint was not |
| 06 rod bridge, Bo 1, 60° | 3 328 | 2.2 s | 35 steps | +1.12e-3 | +1.11e-3 | plate wet area −0.44 % (−0.14 % after Hessian); pressure −3.3 % after Hessian (small P, cancellation); angle 61.5° on the plate (target 60) even after Hessian: the facet-normal angle estimator has an O(h) bias |
| 07 sphere bridge, 0 g, 45° | 4 320 | 9.1 s | 12 steps | +9.5e-4 | +9.5e-4 | pressure +0.26 %, angle 45.6° |
| 08 solder column, pinned | 12 096 | 4.3 s | 1 step | −6.6e-5 (q-ref) | −6.6e-5; linear Hessian wanders ±1e-6 | seed volume 39 % above target; quadratic polish gives 0.3878361 |
| 09 tank ring | 3 528 | 128.8 s | **2000-step cap** | — | gap energy: no Hessian | angle on wall 3 spans 7.2–62.3° (target 45) |
| 10 two-layer box tank | 12 488 | 167.8 s | 1592 steps | — | not converged (§5) | wall angle 64.85° (target 60) |
| 11 bubble in drop, 0 g | 28 368 | 37.7 s | 148 steps | +1.2e-4 | — | pressures within 0.06 % |
| 12 double bubble | 4 544 | 51.8 s | 1675 steps | +5.4e-4 | +5.3e-4 (linear Hessian is stable from the default state) | pressures +0.12 %, +0.14 %; the error is in the triple-junction discretization, not the schedule |
| 13 spline tank | 2 880 | 72.9 s | 1387 steps | inconclusive (see §5) | — | — |
| 14 catenoid film | 8 320 | 5.8 s | 1184 steps | −1.2e-4 | — | — |
| 15 zero-vane tank, one fill | — | 431 s | 4490 iterations | — | gap/zero-vane | — |
| 16 flattened tube | 2 584 | 89.7 s | **2000-step cap** | — | gap energy: no Hessian | angle spans 28.8–35.7° (target 30) |
| 17 elliptic tube | — | see `runs/` | — | — | gap energy: no Hessian | — |

Reading the table:

- **Schedule error.** In rows 01–04 the schedule error is 3–5× the
  discretization error. The geometric observables a user would read (footprint,
  height) are wrong at the percent level although the energy looks good to
  1e-4.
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
| 10 two-layer | raw-seed quadratic diverged to NaN; after the default solve, linear `hessian_seek` still lowered E by 6e-4 relative and body 1's pressure moved 1.93 → 3.98; quadratic `hessian_seek` lowered E a further 1.6 %; bare `hessian` then diverged to 278 | **the default result is not an equilibrium**; two bodies, box-tank corner contacts, CG excluded by D-165 | needs its own study: run a long gradient with `hessian_seek` only, check the corner constraints under `quadratic`, and compare with a 2D layer reference |
| 12 double bubble | raw-seed quadratic diverged | shared interface, triple junction; seed volumes 2 % off | linear Hessian after the default solve converged (5.7280519); quadratic polish of that state not yet run |
| 09, 16, 17 | `ERROR 1571: Method gap_energy has no Hessian available` | `gap_energy` (`src/`) lacks a Hessian | switch gap energy off for the polish, as `stability_check` already does, or add the Hessian in C |
| 13 spline tank | linear default reached −0.169951, quadratic −0.169180 | spline-wall integrands on chords; the sign of the chord error is unknown | needs an axisymmetric reference before either is trusted |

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
2. **Plain gradient by default.** Hessian appears only for the
   `hessian_interleave` experiment, which is restricted to one domed-tank case
   (D-232, `generator.cpp:1376-1398`). Conjugate gradients are off for tank
   contacts (D-165).
3. **Linear elements by default**, with error dominated by contact-line
   chords on curved walls.
   - The `quadratic` order is offered (`generator.cpp:176`, `:740`) but not
     recommended, not exercised in any template and not covered by the
     report procedure.
   - `fluid_report` measures contact angles from flat facet normals and
     wetted area from edge integrals, so it would need checking under
     quadratic.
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
   (tank-ring wall 3) contact-angle spread.
9. **No symmetry reduction.** Axisymmetric or mirror-symmetric designs
   (sessile, pendant, bridges, catenoid, bubble-in-drop) are solved on the
   full 3D domain. A hand file would often model a half or a sector with
   mirror constraints. This is a valid factor of 2–8 in cost, but it
   suppresses asymmetric modes, so it must stay opt-in (see the stability
   notes in `reference/collicott-guide/ch14-16-stability-critical-wetting.md`).
10. **A run-time-flexible header costs every run.** Gravity components, bond
    and tension are run-time parameters so that Study can sweep them. That
    flexibility is paid for on every step of every run that does not use it.

## Recommendations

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

Sequence: generate linear → relax as in R1 → `M 2` → `hessian_seek` /
`hessian`.

Raising order is better than refining. A quadratic solve on the *unrefined*
seed beat the full default on every smooth single-body template (§2), at 1/10
of the time or less. The work needed:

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

Either add a Hessian to `gap_energy` in `src/`, or set `gap_constant := 0`
for the polish and verify that the guard alone keeps the contact line on the
wall. The latter is what `stability_check` already does (CC-9).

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
    04, 09 and 16 hit the 2000-step cap silently.

## Open items for the next session

1. Not yet run, or not read before handoff. Fill the remaining cells in §1
   and §5 with `template-then-hessian.cmd` and a "default solve, then
   quadratic polish" variant (the fifth bullet of *How the comparison was
   run*):
   - linear Hessian after the default solve for 10, 13, 16 and 17;
   - quadratic polish after the default solve for 04, 09, 12, 13, 16 and 17.

   Gap-energy templates (09, 16, 17) need `gap_constant := 0` before any
   Hessian.
2. Done after the first handoff: `bridge_gravity_ref.py` gives true
   references for rows 05 and 06. They agree with the converged quadratic
   values to 1e-9 and 3e-6.
3. Template 13 spline tank: compute the axisymmetric reference for the fill
   meniscus and decide whether the linear or the quadratic result is right.
   The quadratic is 4.5e-3 *higher* than the linear default.
4. Prototype R1 and R3 in `generator.cpp` behind a study flag:
   - `study.certify = hessian`;
   - `gravity_form = auto|general`.

   Measure against these tables. Follow `.claude/skills/evolver-mcp-upkeep`,
   since action and generator energies change. Template bytes will change,
   and so will FM gates that pin template hashes.
5. Check the per-step cost of the `pin_*` stability quantities and the prism
   wall fields (templates 16 and 17, `integral_order_1d 8`) the same way as
   §3.
6. Zero-vane template 15 took 431 s and 4490 iterations for one fill point
   of the default sweep. Profile it separately; its schedule is governed by
   D-206, D-207 and D-225.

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
python3 $A/meshq.py gui/fluid/templates/*.fe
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
