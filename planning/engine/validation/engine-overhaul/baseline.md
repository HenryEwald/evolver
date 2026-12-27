# Engine overhaul baseline

Recorded 2026-12-26 on an Intel Core Ultra 7 255HX (20 processors), Windows 11.
Models are the rows of `scripts/perf/models.csv`.

## Times: baseline against itself

`scripts/perf/bench.ps1 -Base build-baseline/evolver.exe -New build-baseline/evolver.exe`

```text
Base build-baseline/evolver.exe
New  build-baseline/evolver.exe
1 thread(s), least of at least 5 runs, seconds, ratio = New/Base
model       runs  base cpu   new cpu   ratio base wall  new wall   ratio
cube7          5    9.1774    9.1954   1.002    9.3196    9.3326   1.001
cube7q         5    9.8080    9.7854   0.998    9.9440    9.9333   0.999
cube5          5    1.1615    1.1752   1.012    1.1938    1.2054   1.010
mound6         5    3.0895    3.0417   0.985    3.1468    3.1038   0.986
mound4        15    0.1100    0.1096   0.996    0.1263    0.1284   1.017
twointor5      5    1.4845    1.4789   0.996    1.5204    1.5137   0.996
catbody6       5    4.0075    3.9893   0.995    4.0934    4.0652   0.993
column5        5    0.8034    0.8037   1.000    0.8341    0.8384   1.005
quad6         20    0.0839    0.0834   0.994    0.1016    0.1012   0.997
quad4         40    0.0294    0.0294   1.000    0.0456    0.0461   1.011
grain2         5    0.5986    0.5911   0.987    0.6499    0.6449   0.992
knotty4        5    0.5117    0.5120   1.001    0.5325    0.5344   1.004
simplex3      21    0.0745    0.0748   1.005    0.0915    0.0919   1.005
tankex5        5    1.2248    1.2226   0.998    1.2587    1.2550   0.997
plug           5    0.5555    0.5534   0.996    0.5800    0.5761   0.993
plugr          5    0.5312    0.5350   1.007    0.5538    0.5619   1.014
sleeve         5    0.5076    0.5106   1.006    0.5282    0.5358   1.014
enddrop        7    0.2728    0.2732   1.001    0.2931    0.2907   0.992
circleplug     5    0.7320    0.7279   0.994    0.7561    0.7558   1.000
sessile       10    0.1916    0.1941   1.013    0.2114    0.2128   1.007
bridge         7    0.2765    0.2743   0.992    0.2955    0.2940   0.995
tankring       5    0.5165    0.5145   0.996    0.5417    0.5389   0.995
twolayer       5    0.5618    0.5634   1.003    0.5850    0.5873   1.004
dbubble        9    0.2016    0.2019   1.002    0.2201    0.2197   0.998
spline         5    0.5346    0.5343   0.999    0.5562    0.5578   1.003
vane          23    0.0701    0.0694   0.989    0.0868    0.0860   0.991
tube           8    0.2427    0.2446   1.008    0.2632    0.2632   1.000
geomean                                0.999                       1.001
```

- Times cover the whole process. Startup and setup take 0.04 to 0.15 s (0.4 s for
  `cube7`, `cube7q` and `plugr`),
  so they hide much of a speedup on `vane`, `quad4`, `quad6`, `mound4` and
  `simplex3`. Judge the long rows first.
- CPU time comes from the processor cycle count, because the Windows process
  clock steps by 15.6 ms.
- Runs use only the performance cores.

## Phase profile

Task 2 build with `EVOLVER_PERF` set, `-p1`, one run each, the four models at the
same time. Self seconds, and share of ITERATE. Self times leave out nested phases.

| Phase | plug | plugr | sleeve | cube7 |
|---|---:|---:|---:|---:|
| FORMULA | 0.631 (63.6%) | 0.571 (55.5%) | 0.518 (57.0%) | - |
| QUANT_VALUE | 0.211 (21.3%) | 0.282 (27.4%) | 0.245 (27.0%) | - |
| CONTENT | 0.050 (5.0%) | 0.062 (6.0%) | 0.043 (4.7%) | 4.267 (48.0%) |
| ENERGY | 0.016 (1.6%) | 0.030 (2.9%) | 0.018 (2.0%) | 2.278 (25.6%) |
| VOLFIX | 0.026 (2.6%) | 0.031 (3.0%) | 0.028 (3.1%) | 1.229 (13.8%) |
| QUANT_GRAD | 0.031 (3.2%) | 0.037 (3.6%) | 0.034 (3.8%) | 0.000 (0.0%) |
| FORCE | 0.005 (0.5%) | 0.008 (0.8%) | 0.006 (0.7%) | 0.656 (7.4%) |
| SAVE_RESTORE | 0.004 (0.4%) | 0.005 (0.5%) | 0.004 (0.4%) | 0.307 (3.4%) |
| PROJECT | 0.007 (0.7%) | 0.006 (0.6%) | 0.007 (0.7%) | 0.112 (1.3%) |
| GAP | 0.009 (0.9%) | 0.008 (0.8%) | 0.008 (0.8%) | - |
| MOVE | 0.001 (0.1%) | 0.001 (0.1%) | 0.001 (0.1%) | 0.108 (1.2%) |
| CONVERT | 0.002 (0.2%) | 0.002 (0.2%) | 0.001 (0.2%) | 0.050 (0.6%) |
| ITERATE | 0.004 (0.4%) | 0.001 (0.1%) | 0.002 (0.2%) | 0.007 (0.1%) |
| LINE_SEARCH | 0.000 (0.0%) | 0.000 (0.0%) | 0.000 (0.0%) | 0.000 (0.0%) |
| **ITERATE, nested included** | 0.992 | 1.028 | 0.908 | 8.887 |

| Counter | plug | plugr | sleeve | cube7 |
|---|---:|---:|---:|---:|
| QUANT_PASSES | 470 | 142 | 242 | 0 |
| CONTENT_PASSES | 283 | 86 | 147 | 99 |
| ENERGY_PASSES | 127 | 40 | 65 | 49 |
| TREE_WALKS | 8,825,308 | 9,332,496 | 9,223,972 | 0 |
| ELEMENTS_VISITED | 4,471,000 | 5,316,776 | 5,269,760 | 142,213,080 |

The timer raises FORMULA, because every formula walk reads the clock twice. Use
these shares to choose work, and `bench.ps1` without the timer to measure speedups.

## Thread counts

`determinism.ps1 -Threads 1 -Repeats 2` passes on all 27 rows: one thread always
gives the same digits. `determinism.ps1 -Quick -Threads 1,2` passes only `grain2`
and `simplex3`. The other 18 quick rows differ in the energy at `-p2`, mostly
in the last digits; `sessile`, `tankring` and `sleeve` near the seventh; `spline` already in the third digit
(-0.17031 against -0.17068). Phase H has to remove these differences.
