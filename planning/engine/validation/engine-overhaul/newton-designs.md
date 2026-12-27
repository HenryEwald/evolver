# New fluid designs with `solve`

Task 23 of the [engine overhaul](../../2026-12-25-engine-overhaul-plan.md), 2026-12-27; decisions D-284 and D-293.
Measured again in Task 22, after `solve` learned to slide vertices.
Each template was generated with `study.solver` `gradient` and `newton` and solved with `-p1`, 16 runs side by side,
so the times are only a guide.

    NEWTON_DESIGN_DIR=<dir> evolver-gui-unit newtonDesignEmission
    py -3 scripts/perf/newton-designs.py bin/evolver.exe <dir>

| Design | Energy, gradient | Energy, newton | Relative | Flag, status | Seconds |
|---|---|---|---|---|---|
| 01 sessile drop | 0.905128412606 | 0.904974916046 | -1.7e-4 | 1, 0 | 2.2 to 3.8 |
| 02 pendant drop | 1.26599146003 | 1.26575091773 | -1.9e-4 | 1, 0 | 16.0 to 3.1 |
| 03 inclined drop | 1.3356920028 | 1.33558026046 | -8.4e-5 | 1, 0 | 22.7 to 3.1 |
| 04 sphere drop | 4.20890251982 | 4.20330334693 | -1.3e-3 | 1, 0 | 16.1 to 1.1 |
| 05 plate bridge | 1.79913362825 | 1.79912796746 | -3.1e-6 | 1, 0 | 15.3 to 3.1 |
| 06 rod bridge | 0.412309142913 | 0.412183909084 | -3.0e-4 | 1, 0 | 0.6 to 0.7 |
| 07 sphere bridge | 0.82239412594 | 0.822308534652 | -1.0e-4 | 1, 0 | 0.7 to 2.7 |
| 08 solder column | 0.387811507125 | 0.387663637584 | -3.8e-4 | 0, 3 | 1.1 to 20.9 |
| 09 tank ring | 1.64202372704 | 1.46515691345 | -1.1e-1 | 1, 5 | 15.6 to 9.9 |
| 10 two layers | 2.26083660666 | 1.98915732246 | -1.2e-1 | 0, 2 | 33.7 to 14.4 |
| 11 bubble in drop | 5.36892501583 | 5.36886794107 | -1.1e-5 | 1, 0 | 11.8 to 9.8 |
| 12 double bubble | 5.7280949938 | 5.72785559937 | -4.2e-5 | 1, 0 | 10.7 to 0.7 |
| 13 spline tank | -0.16986551265 | -0.170447091421 | -3.4e-3 | 1, 0 | 11.0 to 1.1 |
| 14 catenoid film | 6.5108854392 | 6.51052009741 | -5.6e-5 | 1, 0 | 3.2 to 0.8 |
| 15 zero-vane tank | 5.64065379121 | the same program | 0 | 0 | 35.2 |
| 16 flattened tube plug | 7.68555297893 | 7.56998815213 | -1.5e-2 | 1, 0 | 13.0 to 2.8 |
| 17 elliptic tube plug | -3.68364487403 | -4.33869782361 | -1.8e-1 | 1, 0 | 10.6 to 2.1 |

- 14 designs converge, and no design ends above `gradient`.
- The solder column is stationary but not a minimum (status 3), and two layers reach the step limit (status 2). Both end lower than
  `gradient` and are reported as not converged, as before Task 22. The solder column takes 21 s instead of 1 s.
- The tank ring ends with status 5; the convergence loop of the program then sets the flag.
- The last mesh gets `solve; solve`. With the 40 gradient steps that stood between them until Task 22, the spline tank and both tubes ended
  with status 2: `solve` slides vertices now, and more steps squeezed their facets. With one `solve` only, the plate bridge ended
  2.8e-7 and the spline tank 5.6e-4 above `gradient`.
- Zero vanes: with `solve` the W4 ring used all steps in 5 rounds and ended at 5.636 instead of 5.620 (Task 23, not measured again).

## Fluid routes

Run on 2026-12-27 with the build of Task 22 (`regressions.ps1 -Build build-gui`), no retries. The user allowed the first group on the
desktop. Each route passed every check; the number of checks is after its name.

- With keyboard focus, one at a time: fluid-core 102, fluid-physics 170, fluid-multiphase 71, fluid-results 220, fluid-templates
  332, fluid-walls 159, tank-reference 31, fluid-vanes 264.
- Off the desktop, side by side: design-start 17, acceleration-ui 26, design-datafile 70, fluid-sweep 50, design-save-follow 51,
  tank-family 59, planar-cavity 67, vane-profiles 74, fluid-gg 109, critical-fill 42, limit-search 1671.
