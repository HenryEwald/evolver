# Engine overhaul: final record

Date: 2026-12-27. Baseline `d6a13771` (`build-baseline/`), final engine `d5426a2c` (`bin/`), both TDM-GCC 10.3,
Release, headless, on an Intel Core Ultra 7 255HX (8 performance and 12 efficiency cores).
Details: [baseline](baseline.md), [solve](solve.md), [new designs](newton-designs.md), [review](review.md), and the
`checks.txt` of each task. Task states and decisions are in [the ledger](../../engine-overhaul-loop/LEDGER.md).

**In short:** with one thread the benchmark models run 2.6 times as fast on average, films of 70,000 facets or more
2.3 to 4 times and most fluid models 2 to 5 times. Eight threads add a factor of 2 on average and give the same digits.
`solve` brings the plug to rest in 6 s, where `g` runs for 17 s and still ends higher.

## Time of every benchmark model

Whole process, startup included, one thread, least wall time of at least 3 runs (`bench.ps1`). The last four columns
are how many times as fast the iterations alone run with 2, 4, 8 and 16 threads as with one (`threads.py --models`,
2 runs). Runs differ by up to 10%. quad4, vane, simplex3 and quad6 take under 0.1 s, mostly startup.

| Model | Baseline, s | Final, s | Times as fast | p2 | p4 | p8 | p16 |
|---|---:|---:|---:|---:|---:|---:|---:|
| cube7 | 10.13 | 2.84 | 3.6 | 1.62 | 2.71 | 3.89 | 5.36 |
| cube7q | 10.31 | 4.22 | 2.4 | 1.76 | 3.29 | 5.30 | 7.13 |
| cube5 | 1.27 | 0.38 | 3.4 | 1.69 | 2.57 | 3.79 | 3.88 |
| mound6 | 3.30 | 0.83 | 4.0 | 1.63 | 2.85 | 3.80 | 4.56 |
| mound4 | 0.13 | 0.07 | 1.7 | 1.72 | 2.01 | 2.29 | 2.15 |
| twointor5 | 1.57 | 0.68 | 2.3 | 1.12 | 1.37 | 1.62 | 1.34 |
| catbody6 | 4.25 | 1.10 | 3.9 | 1.75 | 3.01 | 4.49 | 5.09 |
| column5 | 0.87 | 0.45 | 1.9 | 2.07 | 3.11 | 4.56 | 5.73 |
| quad6 | 0.10 | 0.08 | 1.2 | 1.58 | 2.80 | 3.62 | 4.84 |
| quad4 | 0.04 | 0.04 | 1.0 | 1.07 | 1.06 | 1.08 | 1.06 |
| grain2 | 0.63 | 0.63 | 1.0 | 0.96 | 1.04 | 0.98 | 1.15 |
| knotty4 | 0.53 | 0.27 | 1.9 | 1.27 | 1.37 | 1.20 | 0.96 |
| simplex3 | 0.09 | 0.08 | 1.1 | 0.99 | 1.00 | 1.00 | 1.01 |
| tankex5 | 1.28 | 0.19 | 6.8 | 1.76 | 2.45 | 3.66 | 4.20 |
| plug | 0.58 | 0.15 | 4.0 | 1.50 | 1.80 | 2.04 | 1.70 |
| plugr | 0.57 | 0.15 | 3.7 | 1.79 | 2.26 | 2.75 | 2.77 |
| sleeve | 0.53 | 0.16 | 3.3 | 1.79 | 2.29 | 2.69 | 2.49 |
| enddrop | 0.30 | 0.09 | 3.4 | 1.08 | 1.02 | 0.96 | 1.03 |
| circleplug | 0.75 | 0.16 | 4.6 | 1.64 | 2.33 | 2.45 | 1.80 |
| sessile | 0.21 | 0.10 | 2.2 | 1.73 | 1.91 | 1.73 | 0.98 |
| bridge | 0.29 | 0.13 | 2.3 | 1.49 | 1.75 | 1.92 | 1.50 |
| tankring | 0.54 | 0.11 | 4.9 | 1.41 | 1.82 | 1.39 | 1.21 |
| twolayer | 0.60 | 0.18 | 3.3 | 1.53 | 2.12 | 2.52 | 2.13 |
| dbubble | 0.22 | 0.09 | 2.4 | 1.39 | 1.89 | 2.09 | 1.26 |
| spline | 0.56 | 0.16 | 3.5 | 1.20 | 1.25 | 1.22 | 0.98 |
| vane | 0.09 | 0.07 | 1.3 | 0.97 | 1.39 | 1.42 | 1.42 |
| tube | 0.27 | 0.08 | 3.2 | 1.24 | 1.47 | 1.39 | 1.08 |
| geometric mean | | | 2.6 | 1.44 | 1.88 | 2.14 | 2.03 |

- No model is slower with more threads than with one. Surfaces below a size limit run on one thread (D-294).
- `grain2` and `quad4` hardly gain. Neither was a target.

## Time to a converged shape

Seconds by the clock of the engine, up to 8 runs side by side, so take ratios below 1.5 as equal. "Difference" is the
energy of `solve` against `g`, relative; `solve` is never higher than `g` by more than 1e-9 of the energy.

| Case | `g`, s | `solve`, s | Difference | At rest with `solve`? |
|---|---:|---:|---:|---|
| Plug AR 1.5 | 16.9 | 6.1 | -9.6e-4 | yes |
| End drop AR 1.5 | 7.7 | 6.1 | -2.2e-5 | yes |
| Plug AR 3.0 | 17.8 | 11.9 | -0.35 | no, step limit |
| Sleeve AR 1.1 | 18.7 | 16.6 | -0.18 | no, step limit |
| Sleeve AR 1.5 | 23.8 | 17.2 | -0.30 | no, it pinches off |
| Circular plug, 30 degrees | 37.2 | 4.3 | -5.3e-3 | yes |
| Circular plug, 40 degrees | 33.6 | 2.9 | -9.1e-4 | yes |
| Circular plug, 60 degrees | 17.3 | 2.8 | -1.0e-4 | yes |
| Circular plug, 80 degrees | 8.7 | 1.6 | -1.2e-5 | yes |
| Capsule R4.5 | 8.1 | 0.6 | -2.3e-6 | yes |
| Sphere R4.5 | 8.1 | 0.7 | -3.5e-6 | yes |
| Sphere R9 | 4.3 | 2.1 | -5.3e-3 | no, step limit |
| Sessile drop, 90 degrees | 2.6 | 1.1 | -6.9e-9 | yes |
| Side drop on a flat wall, 60 to 120 degrees | 1.1 | 0.5 | -2e-6 to -7e-6 | yes |
| Side drop on a circular wall | 1.3 | 5.0 to 6.0 | -3.5e-5 | yes |
| Cap, 60 degrees | 0.2 | 1.7 | -5.2e-7 | yes |

Both columns use the final engine. `g` does not reach the energy of `solve` on any of the AAE 518 or circular plugs in 45 s
more (measured in Task 22). New fluid designs use `solve`: 14 of 17 converge, and none ends above the gradient program.

## Accuracy

All on the clean final build:

- `gate.ps1 -Level phase` against the baseline: 32 of 32 parts, with parity on all 27 models, the known answers, every
  engine check named in `AGENTS.md`, the protocol tests and the PTHREADS build in WSL.
- `solve-cases.py`: every case that was run passes. Simple vanes were not run again.
- `newton-designs.py` and `solve-prisms.py`: the energies recorded in Tasks 22 and 23.
- 487 of 487 GUI unit suites, `test_mcp.py` (11 groups), and 25 of 25 GUI routes off the visible desktop, 11 of them fluid.
- `determinism.ps1 -Quick`: 20 of 20 models give the same digits at p 1, 2, 4 and 8.
- **Not run on the final build:** the eight fluid routes that take keyboard focus (fluid-core, fluid-physics, fluid-multiphase,
  fluid-results, fluid-templates, fluid-walls, tank-reference, fluid-vanes). They passed in Task 23, before the changes of
  Tasks 25 to 33. They need the user's permission, because they take over the desktop.

## Targets

| Phase | Measure | Target | Result | |
|---|---|---|---|---|
| B, C | cube7 against the baseline | 1.8 | 2.77 | met |
| D | plug `g 30` against the baseline | 2 | 3.97 | met |
| E | plug against the end of phase D | 1.3 | 1.10 | **missed** |
| F | plug and sleeve to converged, `solve` against `g` | 5 | plug 13 when it was measured; sleeve cannot be measured | met on the plug only |
| G | a Newton step on the refined plug against phase F | 2 | 1.88 | **missed** |
| H | cube7 at p8 against p1 | 3 | 3.9 | met |
| H | any model at p1 against phase G | at most 3% slower | all but spline, 8% | **missed on spline** |

- The 13 of phase F is from Task 24, 1.5 s against 19.2 s. The whole submitted procedure, in the table above, is
  2.8 times as fast.
- Spline takes more trial steps because rounding sends it another way. Each trial is faster than before.

## Known limits

- Models with a formula that reads a quantity value or a body volume use one thread (FIX-472, fixed in Task 34; they hung before).
- `solve` ends lower than `g` on the catenoid, but further from the exact answer (0.50% against 0.32% in energy), because
  the energy on that mesh approaches from below.
- `solve` is slower than `g` on small caps and circular side drops, and 12 times slower on the simple vanes, which end with
  collapsed facets. The solder column and the two layers of the templates end not converged.
- More than 8 threads help large films only. Compound quantities and knot energies stay in one thread.
- `hessian`, `solve` and `eigenprobe` still factor in one thread. The external sparse solver (October Tasks 17-27) is deferred.
- Open defects found on the way, all in the baseline too: FIX-468, FIX-470, FIX-471, FIX-473.
- The installer hashes in `packaging/windows/README.md` are out of date. No package was built.

## Left to the user

1. The merge into `main`.
2. The default number of threads (D-294): 8 is proposed for the GUI and interactive MCP engines. It is still 1.
3. D-293, that `solve` slides vertices along the film: chosen by a session, not confirmed.
4. Permission for the eight serial fluid routes on the final build.
