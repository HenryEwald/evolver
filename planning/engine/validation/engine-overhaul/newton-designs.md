# New fluid designs with `solve`

Task 23 of the [engine overhaul](../../2026-12-25-engine-overhaul-plan.md), 2026-12-27; decision D-284.
Each template was generated with `study.solver` `gradient` and `newton` and solved with `-p1`, 16 runs side by side,
so the times are only a guide.

    NEWTON_DESIGN_DIR=<dir> evolver-gui-unit newtonDesignEmission
    py -3 scripts/perf/newton-designs.py bin/evolver.exe <dir>

| Design | Energy, gradient | Energy, newton | Relative | Flag, status | Seconds |
|---|---|---|---|---|---|
| 01 sessile drop | 0.905131700501 | 0.90497892817 | -1.7e-4 | 1, 0 | 2.4 to 3.8 |
| 02 pendant drop | 1.2659913869 | 1.26575079428 | -1.9e-4 | 1, 0 | 16.7 to 3.1 |
| 03 inclined drop | 1.33569204151 | 1.33559397139 | -7.3e-5 | 1, 0 | 23.4 to 3.1 |
| 04 sphere drop | 4.20888749988 | 4.20346946462 | -1.3e-3 | 1, 0 | 16.0 to 1.0 |
| 05 plate bridge | 1.79913362825 | 1.79910854195 | -1.4e-5 | 1, 0 | 16.1 to 1.1 |
| 06 rod bridge | 0.412309142913 | 0.412249930795 | -1.4e-4 | 1, 0 | 0.6 to 0.7 |
| 07 sphere bridge | 0.822394125715 | 0.822369302053 | -3.0e-5 | 1, 0 | 0.8 to 0.9 |
| 08 solder column | 0.387811507125 | 0.387763947562 | -1.2e-4 | 0, 3 | 1.2 to 9.7 |
| 09 tank ring | 1.6420227644 | 1.465318043 | -1.1e-1 | 1, 0 | 15.9 to 1.9 |
| 10 two layers | 2.26083660666 | 1.98905603482 | -1.2e-1 | 0, 2 | 35.7 to 20.5 |
| 11 bubble in drop | 5.36892501583 | 5.36889326671 | -5.9e-6 | 1, 0 | 11.5 to 5.6 |
| 12 double bubble | 5.7280949938 | 5.72798756245 | -1.9e-5 | 1, 0 | 11.3 to 0.7 |
| 13 spline tank | -0.16991610616 | -0.171572559525 | -9.7e-3 | 1, 0 | 11.2 to 1.0 |
| 14 catenoid film | 6.5108854392 | 6.51091943065 | +5.2e-6 | 1, 0 | 3.0 to 0.4 |
| 15 zero-vane tank | 5.62046943439 | the same program | 0 | 0 | 32 |
| 16 flattened tube plug | 7.68555297893 | 7.59546815344 | -1.2e-2 | 1, 0 | 14.4 to 1.0 |
| 17 elliptic tube plug | -3.68364487402 | -4.32111973355 | -1.7e-1 | 1, 0 | 11.8 to 0.9 |

- The sessile drop, the bridges, the plugs and the tank ring converge, and none ends above `gradient`.
- The solder column is stationary but not a minimum (status 3), and two layers reach the step limit (status 2). Both end lower than
  `gradient` and are reported as not converged.
- The catenoid film ends 5e-6 above `gradient`: its vertices are spread less evenly. 100 slide steps still left 3e-6.
- With one `solve` at the end and no slide, four designs ended 4e-7 to 7e-5 above `gradient` and the spline tank 3e-3.
  More rounds of slide and `solve` lower the energy slowly, but wore out the meshes of the tank ring and the flattened tube (status 5).
- Zero vanes: with `solve` the W4 ring used all steps in 5 rounds and ended at 5.636 instead of 5.620.
