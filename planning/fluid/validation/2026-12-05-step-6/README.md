# Plan 2026-12-05 step 6: evidence

Step 6 (R3) of the
[design mesh implementation plan](../../2026-12-05-design-mesh-implementation-plan.md):
specialized gravity and tension energies for designs whose fields are fixed
(D-255 in `planning/gui/DECISIONS.md`). Developed from 53ce6b3
(`claude/youthful-dirac-mqswgt`) on `claude/loving-goldberg-42vj92`, on Linux
in a cloud container. The GUI unit binary was a Qt 6.4.2 scratch build of
`evolver-gui-unit` with the five compatibility edits of
[`regen_driver.cpp`](../mesh-audit/regen_driver.cpp) and the scratch-only
regen suite. The CLI was a GCC 13 headless `bin/evolver` (2.70a, no `src/`
change). The pinned Windows kit and the real-window routes were not
available. Exact numbers are in [checks.txt](checks.txt).

## What changed

`fixedFieldDesign` in `gui/fluid/generator.cpp` decides, on the complete
design, whether gravity direction, Bond and tension can change at run time.
They can when the design has any of:

* a sweep body or a push (load ramp, `fluid_rampbond`/`fluid_pushrelax`);
* an obstacle (its load ramp);
* the `gradient` or `both` acceleration model (`uniform` is the ordinary
  load-time gravity vector);
* a runtime design parameter;
* a variable wall offset.

Otherwise the design is *fixed* and:

| Energy | General (D-144) | Fixed (D-255) |
|---|---|---|
| `gravity_<fluid>` facet_vector_integral | modulus `bond`, components `-(gx*x+gy*y+gz*z)^2/2*g_i` | modulus 1, `(bond)*(c_i)`. Axis-aligned: one expanded component. General vector: `(c_i)*(lin)^2` with numeric c_i and lin. Zero Bond: not emitted |
| `gravity_wall_<fluid>_<wall>` edge_vector_integral | modulus `bond`, symbolic `runtimeGravity` field | modulus 1, `(bond)*(…)` of the numeric `c.gravity` field. Not emitted at zero Bond or when the field is identically 0 (g·n = 0, e.g. +x gravity on a z plate) |
| `tension_update_<fluid>`, interface `update_tension_*` | emitted | not emitted |

Parameters gx, gy, gz, `bond_*`, `tension_*` are still declared, so reports,
Results and MCP read them unchanged. The zero-vane generator (template 15) is
separate and unchanged. Template 14 (catenoid film) has no gravity or tension-update
energy. Templates 15 (zero vane) and 16 and 17
(runtime parameter `th`) stay general. Templates 01-13 change bytes.

Left general for now, and noted in D-255: the boundary-representation inline
wall integrands, and the information-only `pressure_height_*` quantities.

## 6a. Independent reference first (script specialization)

Before the generator changed, [`specialize.py`](specialize.py) rewrote each
shipped template (01-13, 16, 17) independently. It substituted gx/gy/gz,
simplified with sympy (or textually), dropped `tension_update_`/
`update_tension_`, and with `--zero` dropped the gravity terms of zero-Bond
templates (04, 07, 11, 12). [`compare.py`](compare.py) ran both files on the
identical mesh: stage A `recalc`, B `g 20`, C `r; g 10`. At each stage it
printed every quantity, total energy, and each body's volume, target, residual
and pressure at `%.17g`.

* Bit-identical (rel 0) at A, B and C for 01-04, 07, 08, 10-13, 16 and 17.
* 05 and 06 within 1e-12 (sympy's rational rounding). The textual
  substitution is bit-identical.
* 09: the sympy form drifted 4e-8 after `g 20`. The textual form is
  bit-identical, and changing gz by one ulp in the *general* file drifts
  4e-7. The difference is the line search's conditioning, not the form.
* Short-run stage-B speedups (noisy, sub-second) were 1.5-3.5× specialized
  for 01-13, and up to 9× with the zero drop. 16 and 17 gained little until
  the zero drop (1.5-1.8×). Section 6d has the quiet timings.

## 6b. Generator pairs on identical meshes

[`regen_pairs.py`](regen_pairs.py) regenerated each case twice through the
regen suite: `<case>-spec.fe` (the design as given) and `<case>-gen.fe` (the
same design plus an unused runtime parameter `r3_live`, which keeps the
general form). The mesh is the same in both. Cases: templates 01-13, 16 and
17 (with `th` made non-runtime), 05x (+x gravity, an axis case off z) and six
tilted designs at g = (0.3, 0.2, −0.93) (01t, 03t, 06t, 09t, 10t, 13t).

**Zero and axis-aligned cases.** All of 01-13, 16, 17 and 05x match bit for
bit (rel 0) in every common quantity, total energy, body volume, residual and
pressure at stages A, B and C. Dropped quantities are 0 in the general model.

**General vector.** The first form expanded the polynomial and was no
faster. The shipped form is the factored `(c_i)*(lin)^2`.

| Case | A energy rel | B (`g 20`) energy / pressure rel | C energy / pressure rel |
|---|---|---|---|
| 01t | 0 | 1.84e-11 / 9.2e-10 | 2.11e-11 / 5.4e-11 |
| 03t | 0 | 4.43e-13 / 1.4e-11 | 4.21e-13 / 1.8e-12 |
| 06t | 0 | 4.0e-16 / 6.5e-13 | 0 / 8.8e-13 |
| 09t | 0 | 2.44e-7 / 1.0e-7 | 3.89e-7 / 2.8e-7 |
| 10t | 0 | 0 / 2.0e-15 | 0 / 1.9e-15 |
| 13t | 0 | 1.92e-5 / 8.6e-5 | 2.32e-5 / 1.9e-4 |

At A (the seed), every quantity agrees to ≤2.5e-16, and to ≤2.4e-15 for 09t
and 10t. Body volumes agree to ≤1.0e-12 relative and volume residuals to
≤4e-13 absolute at every stage. The
B/C differences come from the optimizing-scale line search, so two more checks
separate the form from the search:

* **Fixed scale** (`m 0.001`, 20 steps, [`fixedstep.cmd`](fixedstep.cmd)):
  01t, 09t and 13t have identical energies at every printed step, and
  pressures within 3e-15. The gradients are the same.
* **One-ulp control.** The general file with gx changed by one ulp
  (`13t-ulp`) differs from the general file by 6.1e-6 at B and 7.4e-6 at C in energy,
  and 6.8e-5 at C in pressure. That is the same order as the specialization
  (energy 2.3e-5, pressure 1.9e-4). After 600 steps ([`long.cmd`](long.cmd)):

  | Case | general | general, gx + 1 ulp | specialized |
  |---|---|---|---|
  | 01t | 0.9017257138 | 0.9017256895 | 0.9017256667 |
  | 09t | −0.70852 | −0.71027 | −0.71042 |
  | 13t | −0.181682 | −0.181861 | −0.181998 |

  The specialized result is within the general form's own one-ulp spread.
  These tilted cases are not converged at 600 steps, so the spread is the
  path's sensitivity, not an equilibrium difference.

## 6c. Consumers of the quantity names

Quantity names are unchanged. Absent terms are only those that are zero.

* Results (`gui/fluid/results.cpp`) reads `bond_*`, `w.area`, `w.length`,
  `w.heightMoment`, θ and tension. It does not read `gravity_*` or the tension
  updates.
* Reports (`report.cpp`) read the gx/gy/gz parameters, which are still
  declared.
* MCP: `results_get` follows Results. `tools_study` reads `bond_*`.
* Critical fill reads `moment_*`. Sweeps and regime maps reference no
  `gravity_*`, `tension_update_*` or `update_tension_*` name. Sweep and push
  designs stay general.
* Only the verify routes sum `gravity_*`. An absent term adds 0.
  * `--verify-fluid-core`'s runtime-edit fixture now declares `fm1_live`, so
    it still checks D-144 runtime edits on the general form.
  * `--verify-fluid-gg` uses the gradient model and stays general.
  * `accelerationpanel` only displays lines.

## 6d. Per-step cost (audit §3 method)

[`cost.cmd`](cost.cmd) runs the generated `fluid_solve`, prints the solved
state, then times `g 20` three times on the solved mesh (`bin/evolver -p1`,
one machine, nothing else running). The solved state (energy, facets, volume,
pressure) is identical for gen and spec in every axis and zero case.

| Case | facets | solved state gen = spec | general g 20 (s, median of 3) | fixed g 20 (s) | speedup | energy after 3×g 20, rel |
|---|---|---|---|---|---|---|
| 01 | 17920 | identical | 3.192 | 1.816 | 1.76× | 0.0e+00 |
| 02 | 15360 | identical | 2.462 | 1.392 | 1.77× | 0.0e+00 |
| 03 | 13392 | identical | 1.947 | 1.461 | 1.33× | 0.0e+00 |
| 04 | 4480 | identical | 1.131 | 0.186 | 6.08× | 0.0e+00 |
| 05 | 5888 | identical | 0.917 | 0.513 | 1.79× | 0.0e+00 |
| 06 | 3328 | identical | 0.551 | 0.266 | 2.07× | 0.0e+00 |
| 07 | 4320 | identical | 2.784 | 0.346 | 8.05× | 0.0e+00 |
| 08 | 12096 | identical | 1.701 | 0.959 | 1.77× | 0.0e+00 |
| 09 | 3528 | identical | 1.401 | 0.529 | 2.65× | 0.0e+00 |
| 10 | 12488 | identical | 2.332 | 1.287 | 1.81× | 0.0e+00 |
| 11 | 28368 | identical | 4.761 | 0.843 | 5.65× | 0.0e+00 |
| 12 | 4544 | identical | 0.826 | 0.106 | 7.79× | 0.0e+00 |
| 13 | 2880 | identical | 1.076 | 0.613 | 1.76× | 0.0e+00 |
| 16 | 2584 | identical | 0.994 | 0.649 | 1.53× | 0.0e+00 |
| 17 | 2192 | identical | 0.844 | 0.526 | 1.60× | 0.0e+00 |
| 05x | 5888 | identical | 1.054 | 0.522 | 2.02× | 0.0e+00 |
| 01t | 17920 | E rel 5.0e-08 | 2.930 | 2.345 | 1.25× | 5.0e-08 |
| 03t | 13392 | E rel 5.8e-08 | 2.156 | 1.799 | 1.20× | 5.5e-08 |
| 06t | 3328 | E rel 4.8e-12 | 0.493 | 0.411 | 1.20× | 5.4e-12 |
| 09t | 3528 | E rel 9.1e-07 | 1.274 | 0.982 | 1.30× | 1.0e-06 |
| 10t | 12488 | E rel 3.9e-13 | 2.046 | 1.756 | 1.17× | 1.6e-12 |
| 13t | 2880 | E rel 3.5e-08 | 0.900 | 0.791 | 1.14× | 1.3e-07 |

Zero Bond (04, 07, 11, 12) drops the gravity terms. 16 and 17 are timed with
`th` made non-runtime; as shipped they stay general. The tilted solves are
not bit-identical, because the line search amplifies last-bit differences.
Their solved-state differences are compared with a one-ulp control below.

* Along an axis (01-03, 05, 06, 08-10, 13, 05x): 1.3-2.7×, median about 1.8×.
* Zero Bond: 5.7-8.1×.
* General vector: 1.1-1.3×.
* Specialized 16 and 17 with `th` fixed: 1.5-1.6×.

The audit's §3 estimate (about 3×, 5.7× at zero Bond) is met at zero Bond.
Axis-aligned gains are smaller, because the wall and contact integrals that
remain are unchanged.

**Tilted solved states against a one-ulp control.** The same `cost.cmd` was run
on the general file with gx changed by one ulp. Each value is relative to the
general solve.

| Case | spec E | ulp E | spec P | ulp P |
|---|---|---|---|---|
| 01t | 5.0e-8 | 1.4e-6 | 1.1e-7 | 2.9e-6 |
| 09t | 9.1e-7 | 2.0e-5 | 1.24e-3 | 1.20e-3 |
| 13t | 3.5e-8 | 1.4e-5 | 1.5e-5 | 1.1e-3 |

Volumes agree to ≤2e-16. The specialization stays within the general form's
own last-bit sensitivity. 09t's pressure, the volume multiplier of a tilted
ring in a tank, is poorly determined by the solve in all three files. With a
fixed scale (`fixedstep.cmd`, `m 0.001`), energies are identical at steps 0, 1,
2, 5 and 20 for 01t, 09t and 13t, and pressures agree to ≤3e-15 relative.

## 6e. Unit suite

New suite `fluidFixedFields` (`gui/tests/test_fixedfields.cpp`, 93 checks).
It covers:

* −z, +x and general-vector specialization;
* zero gravity; a bridge's top-plate wall term;
* the general form kept for a runtime parameter, pushes, acceleration `both`,
  a fill sweep, an obstacle load ramp and an obstacle without a sweep;
* every template, including the two-layer interface updates.

Changed expectations, each with a general-form counterpart:

* `fluidMultiphase`: the twin-gravity check uses a runtime parameter. A new
  check covers fixed zero gravity.
* `fluidGenerator`: fixed sessile contact edges carry 4 instances, and 5 in
  the general form.
* `generatorPrism`: fixed zero-Bond rims carry 3 instances and no
  `gravity_wall`, and 4 in the general form.

Full suite: 332 suites, 11258 passed, 30 failed, against the baseline of
331 suites, 11163 passed and 28 failed (both with the scratch regen suite).
The failure set is the baseline's plus two expected pins: the
`generatorGradient` SHA256 of template 04 and the `fluidSiEmissionCompatibility`
"Drop on a sphere" fixture. Template 04 previously matched on Linux. It is
zero Bond, so its bytes no longer contain gravity text. All other SHA and SI
messages fail in both runs (Linux float format); their hashes change for
01-13.

## Not done here (pinned kit)

* Refresh template bytes 01-13 (and 10's lens seed from step 4), their
  `generatorGradient` SHA256 pins and the SI emission fixtures.
* Run the real-window routes. `--verify-fluid-core` with the new `fm1_live`
  fixture, plus templates, physics, results, multiphase, sweep, walls and
  channel.
* Installer hashes and `bin/` copies.
