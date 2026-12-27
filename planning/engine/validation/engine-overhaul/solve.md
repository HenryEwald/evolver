# `solve` against known answers and research models

Task 22 of the [engine overhaul](../../2026-12-25-engine-overhaul-plan.md), 2026-12-27. TDM-GCC 10.3, Release, headless, `-p1`.

**Result: the "done when" is not met.** `solve` ends above `g` in 20 of 32 cases (15 of 18 known answers, 5 of 14
research models), by 2e-7 to 5e-4 of the energy in 19 of them, and by 22% for the AR 3.0 plug, where neither ends at rest.
The four vane prisms are judged apart, below; `solve` ends higher in one of them.
No case has looser volumes or constraints beyond 1e-12. Where a model has a minimum and a contact line on a tube, `solve` is lower
and 10 to 50 times faster.

## Why it ends higher

- `solve` moves vertices along the normals, as Task 20 of the plan asks. `g` also slides them along the surface. That lowers the
  energy of the mesh without changing the surface it stands for.
- The excess is smaller than the error of the mesh. Refining once and solving again ends below `g` in 19 of the 20 cases (all but the
  AR 3.0 plug). In the research models the two steps together still take less time than `g` alone. See the last columns below.
- Pressures suffer most. In `plug` and `tube-meniscus` the pressure is exact on every mesh at a true minimum of the mesh; the error
  is 1e-7 with `g` and 3e-4 and 6e-4 with `solve`.
- Judged by the fixed tolerances of `known-answers.py`, `solve` would fail `plug` and `tube-meniscus` (pressure), `sessile-60`
  (height), and `sessile-90` and `sessile-90q` (energy, pressure, height).

What was tried at the end of a run, without engine changes (`--after`):

| Added steps | Effect |
|---|---|
| `hessian_normal off; solve` | Below `g` in 12 of 18 known answers, and it cures the pressure of `plug` and `tube-meniscus`. But it squeezes facets to nothing in all side drops, all circular plugs, the AR 1.5 plug and end drop and three tanks (areas 0 to 1e-9, status 3 or 5) |
| the same after every `solve` | `tube-meniscus` runs away to energy -3.84 (answer -1.975), a state only the coarse mesh allows |
| `conj_grad on; g 100` | Removes 10 to 90% of the excess, keeps the meshes usable in most cases, but leaves volume errors up to 4e-8 |

## Known answers

Each `g`, `conj_grad` and `hessian` stage of `known-answers.py` is replaced by one `solve`; both ways refine alike. Errors are against
the exact answer on the finer mesh, `g -> solve`. The side drops have no single exact answer here. "Refined" is one more `r; solve`, relative to `g`.

| Case | E, `g` | E, `solve` | difference | energy error | pressure error | volume or constraint error, `g` / `solve` | negative/zero eigenvalues, `g` / `solve` | seconds | refined |
|---|---|---|---|---|---|---|---|---|---|
| cap-120 | 4.5705198 | 4.57050644 | -2.9e-06 | 0.00081 -> 0.0008 | 0.00056 -> 0.00055 | 0e+00 / 0e+00 | 0/0 / 0/0 | 0.2 / 0.3 | -1.3e-04 |
| cap-60 | 2.60499376 | 2.60499431 | +2.1e-07 | 0.0003 -> 0.0003 | 0.00015 -> 0.00012 | 0e+00 / 0e+00 | 0/0 / 0/0 | 0.2 / 0.3 | -8.4e-05 |
| catenoid | 6.50842508 | 6.50828922 | -2.1e-05 | 0.0032 -> 0.0034 | 0.0013 -> 0.0019 | 0e+00 / 0e+00 | 0/0 / 0/0 | 0.1 / 0.1 | +3.7e-04 |
| cube-sphere | 4.83699408 | 4.83701315 | +3.9e-06 | 0.001 -> 0.001 | 0.00068 -> 0.00069 | 0e+00 / 0e+00 | 0/0 / 0/0 | 0.2 / 0.2 | -1.6e-04 |
| plug | -0.840347545 | -0.840276037 | +8.5e-05 | 0.0069 -> 0.007 | 1.1e-07 -> 0.00027 | 3e-14 / 5e-14 | 0/0 / 0/0 | 1.5 / 0.1 | -6.1e-03 |
| sessile-60 | 2.98318623 | 2.9831899 | +1.2e-06 | 0.00033 -> 0.00033 | 0.00036 -> 0.00031 | 0e+00 / 0e+00 | 0/0 / 0/0 | 0.4 / 0.5 | -8.2e-05 |
| sessile-90 | 4.37901336 | 4.37911351 | +2.3e-05 | 0.00048 -> 0.00058 | 0.00032 -> 0.00059 | 3e-14 / 0e+00 | 0/0 / 0/0 | 2.9 / 0.4 | -7.6e-05 |
| sessile-90q | 4.37901336 | 4.37911351 | +2.3e-05 | 0.00048 -> 0.00058 | 0.00033 -> 0.00059 | 2e-13 / 0e+00 | 0/0 / 0/0 | 5.8 / 0.4 | -7.6e-05 |
| side-drop-circle-60-0 | 2.23045293 | 2.23044934 | -1.6e-06 | - | - | 1e-12 / 7e-13 | 0/0 / 0/0 | 1.6 / 0.5 | -1.0e-04 |
| side-drop-circle-60-90 | 2.2304528 | 2.23045625 | +1.5e-06 | - | - | 1e-12 / 2e-13 | 0/0 / 0/0 | 1.5 / 0.5 | -1.0e-04 |
| side-drop-flat-120-0 | 4.57027092 | 4.57036762 | +2.1e-05 | - | - | 2e-16 / 0e+00 | 0/0 / 0/0 | 1.7 / 0.5 | -8.7e-05 |
| side-drop-flat-120-90 | 4.57027092 | 4.57036762 | +2.1e-05 | - | - | 0e+00 / 0e+00 | 0/0 / 0/0 | 1.5 / 0.5 | -8.7e-05 |
| side-drop-flat-60-0 | 2.60498925 | 2.60501527 | +1.0e-05 | - | - | 0e+00 / 1e-16 | 0/0 / 0/0 | 1.4 / 0.4 | -8.1e-05 |
| side-drop-flat-60-90 | 2.60498925 | 2.60501527 | +1.0e-05 | - | - | 1e-16 / 0e+00 | 0/0 / 0/0 | 1.4 / 0.5 | -8.1e-05 |
| side-drop-flat-90-0 | 3.83875355 | 3.83880001 | +1.2e-05 | - | - | 0e+00 / 0e+00 | 0/0 / 0/0 | 1.4 / 0.5 | -8.2e-05 |
| side-drop-flat-90-90 | 3.83875355 | 3.83880001 | +1.2e-05 | - | - | 0e+00 / 0e+00 | 0/0 / 0/0 | 1.6 / 0.5 | -8.2e-05 |
| slot-meniscus | 0.960776289 | 0.960776562 | +2.8e-07 | 9e-06 -> 9.3e-06 | 1.5e-05 -> 1.3e-05 | 0e+00 / 0e+00 | 0/0 / 0/0 | 0.1 / 0.1 | -7.0e-06 |
| tube-meniscus | -1.96969517 | -1.96961743 | +3.9e-05 | 0.0054 -> 0.0055 | 6.2e-08 -> 0.00063 | 1e-14 / 1e-13 | 0/0 / 0/0 | 0.8 / 0.1 | -2.0e-03 |

The catenoid is the one case where a lower energy means a larger error: its energy approaches the answer from below.

### Vane prism references

Every `g 10` and `g 100` of `fluid-statics-prism-reference/run_reference.py` is replaced by `solve`. These references never reached an
equilibrium with `g` either. Final energy of the three stages:

| Case | `g`: zero, loaded, fill | `solve` | How it went |
|---|---|---|---|
| w2-0.05 | 17.533, 17.506, 17.592 | 17.250, 13.315, 13.395 | lower, but film passes through the vanes from "loaded" on |
| w2-0.025 | 18.284, 18.030, 18.069 | 13.287, 13.283, 13.353 | the same, from "zero" on |
| capped-0.05 | 16.149, 15.732, 15.823 | 13.684, 13.683, 13.748 | the same |
| capped-0.025 | 17.747, 16.491, 16.380 | 18.737, 18.737, 14.496 | higher in two stages: stops at an edge that shrank to nothing (status 3) |

The constraints hold to 1e-12 there. The model only ties vertices to their sector, so a facet can span a vane; `g 9000` does the same
in capped-0.025. The energies of `solve` below 14 are therefore no better answers.

## AAE 518 project

`fluid_solve` as submitted, and with `solve` for each `go 300` and for the last relaxation. Pressures, areas and lengths are in the
starred units of `report`. The states of all rows have V* as asked, to 2e-15.

| Case | way | energy | P* | free area* | wetted area* | contact length* | volume error | constraint error | negative/zero eigenvalues | smallest facet | seconds | status of each `solve` |
|---|---|---|---|---|---|---|---|---|---|---|---|---|
| AR1.1_sleeve | g | 1.01239136 | -0.503908 | 9.255569 | 10.756442 | 13.217590 | 7e-16 | 1e-12 | 3/0 | 7e-12 | 23.1 |  |
| AR1.1_sleeve | solve | 0.91536564 | -0.367809 | 8.426384 | 9.801080 | 12.982109 | 4e-16 | 1e-12 | 2/0 | 1e-05 | 28.3 | 2: 4 |
| AR1.5_enddrop | g | 0.27623439 | -0.028987 | 2.635153 | 3.056795 | 6.212816 | 3e-16 | 1e-12 | 0/0 | 4e-05 | 10.6 |  |
| AR1.5_enddrop | solve | 0.27629622 | -0.028554 | 2.634688 | 3.056145 | 6.212034 | 6e-17 | 1e-12 | 0/0 | 6e-05 | 0.9 | 0: 6 |
| AR1.5_plug | g | 0.45132407 | -1.577955 | 7.688267 | 9.410691 | 13.091542 | 4e-16 | 1e-12 | 0/0 | 5e-06 | 19.2 |  |
| AR1.5_plug | solve | 0.45114620 | -1.578995 | 7.690220 | 9.413266 | 13.091529 | 0e+00 | 1e-12 | 0/0 | 6e-05 | 1.5 | 0: 4 |
| AR1.5_sleeve | g | 0.96374703 | -0.787993 | 11.168839 | 13.243675 | 21.974792 | 7e-16 | 1e-12 | 406/0 | 2e-13 | 23.5 |  |
| AR1.5_sleeve | solve | 0.68105315 | -0.536653 | 9.411632 | 11.341482 | 14.163530 | 2e-15 | 1e-12 | 1/0 | 2e-05 | 26.6 | 2: 4 |
| AR3.0_plug | g | -0.93885806 | -1.425969 | 6.980393 | 11.362769 | 15.817891 | 4e-16 | 1e-12 | 1/0 | 1e-10 | 12.6 |  |
| AR3.0_plug | solve | -0.73118560 | -1.762256 | 8.127703 | 12.305361 | 16.875540 | 0e+00 | 1e-12 | 0/0 | 1e-06 | 14.3 | 2: 4 |

- **AR 1.5 plug:** `solve` is lower and 13 times faster. 45 s more of `g` do not reach its energy.
- **AR 1.5 end drop:** 2.2e-4 higher, 12 times faster. Refined once more it is 1.8e-4 below `g`, after 2.6 s in all.
- **AR 3.0 plug: `solve` is worse.** All four runs reach the 50 steps while the energy still falls. The file header calls this case
  "mesh-limited at the sharp ends", and no energy here is final: from the state after the ten volume steps `g 3000` with conjugate gradients gives -1.327
  with facets of 3e-11, and 20 rounds of `g 10; solve 20; u; V` give -1.507 with sound facets (1e-4), still falling, in 8.3 s.
- **Sleeves:** see below.

## Research reports

Scratch copies of `research/jaron-2008/designs/circle-plug.fe` (V = 3, contact angle in the name; targets J-02 and the circular map,
errors against the closed form) and of the tanks of `research/veal-2026/designs`. The report of Veal has no finished target, so
these are compared with `g` only. Nothing under `research/` was changed.

| Case | E, `g` | E, `solve` | difference | pressure, `g` / `solve` | energy error | pressure error | volume or constraint error | negative/zero eigenvalues | seconds | status: runs | refined |
|---|---|---|---|---|---|---|---|---|---|---|---|
| circle-plug-30 | -0.306987296 | -0.307989825 | -3.3e-03 | -1.726392 / -1.731161 | 0.0022 -> 0.0012 | 0.0057 -> 0.00089 | 1e-12 / 1e-12 | 0/0 / 0/0 | 51.9 / 0.9 | 0: 3 | -6.3e-03 |
| circle-plug-40 | 0.64695899 | 0.646744341 | -3.3e-04 | -1.530072 / -1.531668 | 0.00092 -> 0.0007 | 0.002 -> 0.00042 | 1e-12 / 1e-12 | 0/0 / 0/0 | 47.1 / 1.0 | 0: 3 | -1.1e-03 |
| circle-plug-60 | 2.87254323 | 2.87252109 | -7.7e-06 | -0.9987484 / -0.9999671 | 0.00018 -> 0.00016 | 0.0013 -> 3.3e-05 | 1e-12 / 1e-12 | 0/0 / 0/0 | 24.4 / 0.8 | 0: 3 | -4.8e-05 |
| circle-plug-80 | 5.19369656 | 5.19368496 | -2.2e-06 | -0.3459265 / -0.3473053 | 6.4e-06 -> 5.2e-06 | 0.0014 -> 9e-06 | 1e-12 / 9e-13 | 0/0 / 0/0 | 10.1 / 0.8 | 0: 3 | -1.5e-06 |
| sphere-R0.1 | 4.84012293 | 4.84051898 | +8.2e-05 | 3.226741 / 3.22673 | - | - | 4e-16 / 1e-16 | 0/0 / 0/0 | 4.8 / 0.1 | 0: 3 | -6.1e-04 |
| sphere-R4.5 | 6.29504501 | 6.29809129 | +4.8e-04 | 5.204202 / 5.212766 | - | - | 2e-16 / 0e+00 | 0/0 / 0/0 | 9.3 / 0.5 | 0: 1, 2: 2 | -5.3e-04 |
| sphere-R9 | 12.1775663 | 12.1420062 | -2.9e-03 | 21.88039 / 21.85902 | - | - | 1e-12 / 1e-12 | 3/0 / 0/0 | 11.2 / 1.0 | 2: 3 | -7.0e-03 |
| capsule-R4.5 | 6.29506302 | 6.2980918 | +4.8e-04 | 5.204285 / 5.212767 | - | - | 2e-16 / 0e+00 | 0/0 / 0/0 | 9.2 / 0.4 | 0: 1, 2: 2 | -5.3e-04 |
| simple-vanes | 0.00210359169 | 0.00205690466 | -2.2e-02 | 1.039816 / 1.018989 | - | - | 4e-09 / 7e-19 | 1/0 / 2/1 | 3.5 / 73.5 | 0: 20, 1: 11, 2: 209, 3: 49, 5: 121 | - |

- **Circular plugs:** lower energy, 6 to 150 times smaller pressure errors, 13 to 58 times faster. The map of the report has
  0.647070 at 40 degrees and 2.872592 at 60; `solve` gives 0.646744 and 2.872521, the closed form 0.646042 and 2.872365.
  `g` needs 20.8 s and 10.5 s in all to the energy of `solve` at 60 and 80 degrees, and more than 45 s extra at 30 and 40.
- **Tanks:** each first `solve` uses up its 50 steps in rounds of letting vertices go from the wall (5 Newton steps for each round).
- **Simple vanes:** a tiny bubble (fill 0.99984) with edges down to 1e-10. `solve` is 20 times slower than `g` and fell back to
  gradient steps in some of its runs.

## Different, lower states (for the user)

1. **AR 1.1 sleeve:** 0.915 against 1.012 with `g`, both still falling, with 2 and 3 negative eigenvalues. `solve` leaves the
   unstable round sleeve sooner.
2. **AR 1.5 sleeve:** 0.681 against 0.964, both still falling. The file header says it pinches off into two end drops.
3. **sphere-R9:** 12.142 against 12.178. `g` stopped at a state with 3 negative eigenvalues and facets of 1e-10; `solve` has none.
4. **Vane prisms:** film through the vanes, see above. Not usable.

## Defect found and fixed

A singular Hessian raised error 1823 inside `solve` and ended the user's whole procedure (simple vanes, capped-0.025). It now counts
as an indefinite Hessian: the shift grows, and gradient steps follow if that does not help. Other commands raise the error as before.
After the fix both cases run to the end, all other cases above keep their numbers, `solve-check.py` passes, and `gate.ps1 -Level phase
-Class identical` passes 31 of 31 parts against the build of Task 21. No small model was found that raises it, so `solve-check.py` has no case.

## How to repeat

    py -3 scripts/perf/solve-cases.py build-native/bin/evolver.exe --out build-native/t22/run [--only known|aae|jaron|veal|<case>] [--after] [--reach]

`--after` adds the variants tried above and the refined runs, `--reach` times `g` to the energy of `solve`. Times are the `clock` of the engine
with up to 12 runs side by side on 20 cores, so take ratios below 1.5 as equal.
