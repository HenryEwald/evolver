# `solve` against known answers and research models

Task 22 of the [engine overhaul](../../2026-12-25-engine-overhaul-plan.md), 2026-12-27; decision D-293. TDM-GCC 10.3, Release, headless, `-p1`.

**Result: the "done when" is met.** In all 32 cases and the four vane prisms, `solve` ends no higher than `g` (within 1e-9 of the
energy), and no volume or constraint is looser beyond 1e-12. Two changes of `solve` were needed, see "Defects found and fixed".
Three things are not covered by that sentence:

- **Errors against exact answers are not smaller everywhere.** The catenoid gets worse: 0.32% to 0.50% in energy, 0.0013 to 0.0030 in
  pressure, which is beyond the tolerances of `known-answers.py` (0.004 and 0.002). Its energy approaches the answer from below, so
  a lower energy on the same mesh is a larger error. The same holds for the energy of `circle-plug-80`. The pressure error of `cap-60` grows from
  1.5e-4 to 1.9e-4. The other increases, in `plug`, `tube-meniscus` and `sessile-90q`, are at the level of convergence.
- **Several lower states are not at rest** or have collapsed facets (sleeves, AR 3.0 plug, sphere-R9, simple vanes, vane prisms).
- **`solve` is slower than `g` in 8 of 32 cases:** `cap-60`, `cap-120`, `catenoid`, `cube-sphere`, `sessile-60` (all below 2 s), both circular
  side drops (6 to 7 s instead of 1.5 s), and simple vanes (61 s instead of 5 s).

`solve` before this task moved vertices along the normals only and ended above `g` in 20 of the 32 cases, by 2e-7 to 5e-4, and by 22% in
the AR 3.0 plug.

## Defects found and fixed

1. **Vertices did not slide.** `solve` now also moves them along the surface, once after it has converged and up to 3 times where steps gain little.
   A facet keeps at least 30% of its height, or its vertices are held. Without that guard, facets shrank to nothing in half of the models.
2. **Status 3 where the energy could still fall.** The lowest eigenvalue can come from a facet with no area, and a step along its vector
   gains nothing. `solve` took that for a stationary state (`capped-0.05`: 17.9, `g` 15.7). Now up to 20 conjugate gradient steps follow, once
   in each run. 3 rounds gave the same prisms and only cost time in the solder column.
3. **Error 1823.** A singular Hessian ended the user's whole procedure. It now counts as indefinite.

The slide costs time: the 28 quick cases take about 55 s of processor time instead of 10 s.

## Known answers

Each `g`, `conj_grad` and `hessian` stage of `known-answers.py` is replaced by one `solve`; both ways refine alike. Errors are against
the exact answer on the finer mesh, `g -> solve`. The side drops have no single exact answer here.

| Case | E, `g` | E, `solve` | difference | pressure, `g` / `solve` | energy error | pressure error | volume or constraint error | negative/zero eigenvalues | smallest facet | seconds |
|---|---|---|---|---|---|---|---|---|---|---|
| cap-120 | 4.5705198 | 4.57049945 | -4.5e-06 | 3.047039 / 3.047 | 0.00081 -> 0.00079 | 0.00056 -> 0.00053 | 0e+00 / 0e+00 | 0/0 / 0/0 | 2e-04 / 1e-04 | 0.2 / 0.5 |
| cap-60 | 2.60499376 | 2.60499239 | -5.2e-07 | 1.736611 / 1.736656 | 0.0003 -> 0.00029 | 0.00015 -> 0.00019 | 0e+00 / 0e+00 | 0/0 / 0/0 | 2e-04 / 1e-04 | 0.2 / 1.7 |
| catenoid | 6.50842508 | 6.50669933 | -2.7e-04 | -0.001340791 / -0.002983322 | 0.0032 -> 0.005 | 0.0013 -> 0.003 | 0e+00 / 0e+00 | 0/0 / 0/0 | 4e-03 / 2e-03 | 0.1 / 0.3 |
| cube-sphere | 4.83699408 | 4.83698044 | -2.8e-06 | 3.224662 / 3.224654 | 0.001 -> 0.001 | 0.00068 -> 0.00067 | 0e+00 / 0e+00 | 0/0 / 0/0 | 3e-04 / 2e-04 | 0.2 / 0.6 |
| plug | -0.840347545 | -0.840347545 | +4.4e-11 | -1.285575 / -1.285575 | 0.0069 -> 0.0069 | 1.1e-07 -> 2.4e-07 | 3e-14 / 9e-16 | 0/0 / 0/0 | 5e-03 / 5e-03 | 1.5 / 0.1 |
| sessile-60 | 2.98318623 | 2.98314067 | -1.5e-05 | 2.226282 / 2.226119 | 0.00033 -> 0.00029 | 0.00036 -> 0.00019 | 0e+00 / 0e+00 | 0/0 / 0/0 | 2e-04 / 2e-04 | 0.3 / 1.3 |
| sessile-90 | 4.37901336 | 4.37901333 | -6.9e-09 | 3.25415 / 3.254139 | 0.00048 -> 0.00048 | 0.00033 -> 0.00032 | 2e-13 / 0e+00 | 0/0 / 0/0 | 2e-04 / 2e-04 | 2.8 / 1.2 |
| sessile-90q | 4.37901336 | 4.37901333 | -7.0e-09 | 3.254133 / 3.254139 | 0.00048 -> 0.00048 | 0.00031 -> 0.00032 | 7e-14 / 0e+00 | 0/0 / 0/0 | 2e-04 / 2e-04 | 5.5 / 1.2 |
| side-drop-circle-60-0 | 2.23045293 | 2.23037472 | -3.5e-05 | 1.348405 / 1.348408 | - | - | 1e-12 / 8e-13 | 0/0 / 0/0 | 9e-05 / 7e-06 | 1.4 / 6.7 |
| side-drop-circle-60-90 | 2.2304528 | 2.23037241 | -3.6e-05 | 1.348425 / 1.348408 | - | - | 1e-12 / 1e-12 | 0/0 / 0/0 | 1e-04 / 3e-05 | 1.5 / 5.8 |
| side-drop-flat-120-0 | 4.57027092 | 4.57026075 | -2.2e-06 | 3.046973 / 3.04684 | - | - | 0e+00 / 1e-16 | 0/0 / 0/0 | 1e-04 / 8e-05 | 1.2 / 0.6 |
| side-drop-flat-120-90 | 4.57027092 | 4.57026075 | -2.2e-06 | 3.046973 / 3.04684 | - | - | 0e+00 / 0e+00 | 0/0 / 0/0 | 1e-04 / 8e-05 | 1.2 / 0.6 |
| side-drop-flat-60-0 | 2.60498925 | 2.60497238 | -6.5e-06 | 1.736683 / 1.736646 | - | - | 0e+00 / 1e-16 | 0/0 / 0/0 | 2e-04 / 5e-05 | 1.3 / 0.7 |
| side-drop-flat-60-90 | 2.60498925 | 2.60497238 | -6.5e-06 | 1.736683 / 1.736646 | - | - | 1e-16 / 0e+00 | 0/0 / 0/0 | 2e-04 / 5e-05 | 1.3 / 0.7 |
| side-drop-flat-90-0 | 3.83875355 | 3.83873148 | -5.7e-06 | 2.559282 / 2.559154 | - | - | 0e+00 / 0e+00 | 0/0 / 0/0 | 2e-04 / 6e-05 | 1.3 / 0.5 |
| side-drop-flat-90-90 | 3.83875355 | 3.83873148 | -5.7e-06 | 2.559282 / 2.559154 | - | - | 0e+00 / 1e-16 | 0/0 / 0/0 | 2e-04 / 6e-05 | 1.2 / 0.5 |
| slot-meniscus | 0.960776289 | 0.96077296 | -3.5e-06 | 1.512673e-05 / 7.212243e-08 | 9e-06 -> 5.7e-06 | 1.5e-05 -> 7.2e-08 | 0e+00 / 1e-16 | 0/0 / 0/0 | 1e+00 / 1e+00 | 0.1 / 0.1 |
| tube-meniscus | -1.96969517 | -1.96969517 | +2.2e-12 | -1.532089 / -1.532089 | 0.0054 -> 0.0054 | 3e-08 -> 2.4e-07 | 2e-14 / 9e-16 | 0/0 / 0/0 | 5e-03 / 5e-03 | 0.8 / 0.1 |

All runs of `solve` end with status 0. The margin of `cap-60` means little: with 10 to 200 steps in place of `g 20`, `g` itself moves by -1e-7 to
+7e-6, and other settings of the guard moved `solve` by -5e-6 to +1e-5.

### Vane prism references

`scripts/perf/solve-prisms.py`. Every `g 10` and `g 100` of `fluid-statics-prism-reference/run_reference.py` is replaced by `solve`.
Energy of the three stages:

| Case | `g`: zero, loaded, fill | `solve` | Smallest facet, `g` / `solve` | Seconds |
|---|---|---|---|---|
| w2-0.05 | 17.533, 17.506, 17.592 | 13.256, 13.176, 13.258 | 2e-11 / 4e-14 | 6.4 / 12.7 |
| w2-0.025 | 18.284, 18.030, 18.069 | 13.388, 13.325, 13.404 | 5e-08 / 4e-14 | 8.9 / 17.9 |
| capped-0.05 | 16.149, 15.596, 15.693 | 14.443, 14.443, 14.540 | 3e-12 / 2e-12 | 5.6 / 8.6 |
| capped-0.025 | 17.747, 16.491, 16.381 | 14.498, 14.483, 14.581 | 4e-09 / 2e-13 | 6.9 / 10.6 |

These references never reached an equilibrium with `g` either, and `solve` ends most of its runs there with status 2 or 5. The lower energies are
**no better answers**: the audit finds film inside a vane in w2-0.025 and capped-0.05. The energies also scatter: before fix 2, `capped-0.05` ended between
14.0 and 18.0 with step limits of 10 to 100, and `g` between 15.6 and 16.2 with 0.8 to 2 times its steps.

## AAE 518 project

`fluid_solve` as submitted, and with `solve` for each `go 300` and for the last relaxation. Pressures, areas and lengths are in the
starred units of `report`. Constraint errors are at most 1e-12. "Solves" gives status and steps of each.

| Case | way | energy | P* | free area* | wetted area* | contact length* | volume error | negative/zero eigenvalues | smallest facet | seconds | solves |
|---|---|---|---|---|---|---|---|---|---|---|---|
| AR1.1_sleeve | g | 1.02494543 | -0.528126 | 9.421859 | 10.957084 | 13.752748 | 2e-16 | 4/0 | 1e-11 | 21.2 |  |
| AR1.1_sleeve | solve | 0.83860941 | -0.350604 | 8.173043 | 9.570908 | 13.132575 | 2e-16 | 2/0 | 8e-06 | 19.0 | 2/50, 2/90, 2/50, 2/50 |
| AR1.5_enddrop | g | 0.27623440 | -0.028994 | 2.635155 | 3.056798 | 6.212820 | 6e-17 | 0/0 | 4e-05 | 8.9 |  |
| AR1.5_enddrop | solve | 0.27622825 | -0.028900 | 2.635047 | 3.056661 | 6.212640 | 6e-17 | 0/0 | 3e-05 | 7.0 | 0/51, 0/29, 0/31, 0/26, 0/34, 0/38 |
| AR1.5_plug | g | 0.45134463 | -1.578177 | 7.687765 | 9.409938 | 13.091808 | 4e-16 | 0/0 | 2e-06 | 18.6 |  |
| AR1.5_plug | solve | 0.45091092 | -1.579255 | 7.689493 | 9.413929 | 13.090549 | 4e-16 | 0/0 | 7e-06 | 7.2 | 0/63, 0/25, 0/48, 0/20 |
| AR1.5_sleeve | g | 0.97658669 | -0.793907 | 11.246239 | 13.326913 | 22.248827 | 2e-16 | 55/0 | 4e-12 | 26.6 |  |
| AR1.5_sleeve | solve | 0.68105314 | -0.536653 | 9.411632 | 11.341482 | 14.163530 | 1e-15 | 1/0 | 2e-05 | 19.9 | 2/50, 2/50, 2/50, 2/50 |
| AR3.0_plug | g | -0.92746987 | -1.445263 | 7.023812 | 11.392649 | 17.490224 | 0e+00 | 2/0 | 2e-09 | 19.5 |  |
| AR3.0_plug | solve | -1.25281708 | -1.691202 | 7.242450 | 12.528224 | 15.116130 | 0e+00 | 0/0 | 3e-06 | 13.2 | 2/66, 2/50, 2/58, 2/50 |

- **Time to the same energy:** in none of the five cases does `g` get to the energy of `solve` within 45 s more, with conjugate gradients.
- **AR 1.5 plug and end drop:** converged, lower, and 2.6 and 1.3 times faster in all.
- **AR 3.0 plug:** 35% below `g`, but not at rest. All four runs reach the 50 steps while the energy still falls. The file header
  calls this case "mesh-limited at the sharp ends". Rounds of `g 10; solve 20; u; V` give -1.507 (measured before the slide).
- **Sleeves:** both still falling, see below.
- The `g` rows of the sleeves and of the AR 3.0 plug change by 1 to 2% with the roundoff of the engine build.

## Research reports

Scratch copies of `research/jaron-2008/designs/circle-plug.fe` (V = 3, contact angle in the name; targets J-02 and the circular map,
errors against the closed form) and of the tanks of `research/veal-2026/designs`. The report of Veal has no finished target, so
these are compared with `g` only. Nothing under `research/` was changed.

| Case | E, `g` | E, `solve` | difference | pressure, `g` / `solve` | energy error | pressure error | volume or constraint error | negative/zero eigenvalues | seconds | status: runs |
|---|---|---|---|---|---|---|---|---|---|---|
| circle-plug-30 | -0.306987296 | -0.308614482 | -5.3e-03 | -1.726392 / -1.731856 | 0.0022 -> 0.00062 | 0.0057 -> 0.00019 | 1e-12 / 1e-12 | 0/0 / 0/0 | 45.4 / 4.9 | 0: 3 |
| circle-plug-40 | 0.64695899 | 0.646369132 | -9.1e-04 | -1.530072 / -1.532029 | 0.00092 -> 0.00033 | 0.002 -> 6e-05 | 1e-12 / 1e-12 | 0/0 / 0/0 | 39.8 / 3.1 | 0: 3 |
| circle-plug-60 | 2.87254323 | 2.87225711 | -1.0e-04 | -0.9987484 / -1.000138 | 0.00018 -> 0.00011 | 0.0013 -> 0.00014 | 1e-12 / 1e-12 | 0/0 / 0/0 | 19.7 / 3.3 | 0: 3 |
| circle-plug-80 | 5.19369656 | 5.19363476 | -1.2e-05 | -0.3459265 / -0.347326 | 6.4e-06 -> 5.5e-05 | 0.0014 -> 3e-05 | 1e-12 / 9e-13 | 0/0 / 0/0 | 9.1 / 1.6 | 0: 3 |

| Case | E, `g` | E, `solve` | difference | pressure, `g` / `solve` | volume or constraint error | negative/zero eigenvalues | smallest facet | seconds | status: runs |
|---|---|---|---|---|---|---|---|---|---|
| capsule-R4.5 | 6.29506302 | 6.29504829 | -2.3e-06 | 5.204285 / 5.203506 | 0e+00 / 2e-16 | 0/0 / 0/0 | 3e-05 / 6e-04 | 9.1 / 0.7 | 0: 1, 2: 2 |
| simple-vanes | 0.00210630846 | 0.00178759533 | -1.5e-01 | 1.043455 / 0.8579905 | 6e-08 / 3e-13 | 1/0 / 26/0 | 2e-09 / 0e+00 | 5.1 / 61.3 | 0: 5, 1: 25, 2: 133, 5: 247 |
| sphere-R0.1 | 4.84012293 | 4.84010276 | -4.2e-06 | 3.226741 / 3.226763 | 4e-16 / 0e+00 | 0/0 / 0/0 | 1e-03 / 1e-03 | 4.5 / 0.2 | 0: 3 |
| sphere-R4.5 | 6.29504501 | 6.29502266 | -3.5e-06 | 5.204202 / 5.203411 | 0e+00 / 0e+00 | 0/0 / 0/0 | 3e-05 / 5e-04 | 8.9 / 0.7 | 0: 1, 2: 2 |
| sphere-R9 | 12.1746011 | 12.1106552 | -5.3e-03 | 21.92254 / 21.78302 | 1e-12 / 1e-12 | 0/0 / 0/0 | 7e-10 / 7e-10 | 4.6 / 2.1 | 2: 3 |

- **Circular plugs:** lower energy, 9 to 46 times smaller pressure errors, 6 to 13 times faster. The map of the report has 0.647070 at 40 degrees and
  2.872592 at 60; `solve` gives 0.646369 and 2.872257, the closed form 0.646042 and 2.872365. At 60 and 80 degrees the energy
  is now below the closed form by the error of the mesh. `g` does not reach these energies within 45 s more.
- **Tanks:** each first `solve` uses up its 50 steps in rounds of letting vertices go from the wall.
- **Simple vanes:** a tiny bubble (fill 0.99984) with collapsed facets. `solve` is 12 times slower than `g`; 247 of 410 runs end with
  status 5 and 25 with gradient steps. The state has 26 negative eigenvalues and facets of no area: not usable.

## Different, lower states (for the user)

1. **AR 1.1 sleeve:** 0.839 against 1.025 with `g`, both still falling, with 2 and 4 negative eigenvalues. `solve` leaves the
   unstable round sleeve sooner.
2. **AR 1.5 sleeve:** 0.681 against 0.977, both still falling. The file header says it pinches off into two end drops.
3. **AR 3.0 plug:** -1.253 against -0.927, both still falling; no negative eigenvalues against 2.
4. **sphere-R9:** 12.111 against 12.175, step limit reached, smallest facet 7e-10 in both.
5. **Simple vanes and vane prisms:** collapsed facets, partly film inside a vane, see above. Not usable.

## Checks

`gate.ps1 -Level phase -Base build-prev/evolver.exe -IgnoreMemory`: 32 of 32 parts pass. `solve-check.py` has a case for the slide;
no small model was found for fixes 2 and 3, so `solve-prisms.py` covers fix 2.

## How to repeat

    py -3 scripts/perf/solve-cases.py build-native/bin/evolver.exe --out build-native/t22/run [--only known|aae|jaron|veal|<case>] [--after] [--reach]
    py -3 scripts/perf/solve-prisms.py build-native/bin/evolver.exe --out build-native/t22/prisms

`--reach` times `g` to the energy of `solve`. Times are the `clock` of the engine with up to 12 runs side by side on 20 cores (wall time for the
prisms), so take ratios below 1.5 as equal.
