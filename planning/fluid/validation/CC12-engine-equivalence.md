# CC12: engine equivalence with stock Surface Evolver 2.30c

Recorded 2026-11-17 (Tasks 53 to 55 of the
[capillary channels tasks](../archive/2026-10-23-capillary-channels-tasks.md)).
Builds: [cc-task-53/builds.txt](cc-task-53/builds.txt). Replay matrix,
data and bisection: [cc-task-54/summary.txt](cc-task-54/summary.txt),
[equivalence.csv](cc-task-54/equivalence.csv),
[equivalence.json](cc-task-54/equivalence.json).

## What "Surface Evolver" means in the Problem 5 report

The Problem 5 results come from this branch's engine (`capillary-channels`,
CLI at `e066249c`, run through the GUI's `evolver-engine` and the native
Windows CLI). The engine is Ken Brakke's Surface Evolver 2.30c with the
changes listed below. None of them changes the energy, gradient or
constraint mathematics. The native CLI reproduces every value the GUI
engine recorded, bit for bit (G-CC12). Built from the same source on Linux,
the engine matches to the last bit on short runs. On the long channel
solves it differs by up to 2e-4 in energy, because the two toolchains round
the last bit differently and thousands of steps amplify that. Stock 2.30c
at `-p1` still runs its threaded code: its energies agree with ours to
about 2e-5, but its eigenvalue reports for pinned models are wrong (a
threaded Hessian bug this branch fixed). The comparisons with Jaron depend
on energy differences of 1e-2 and larger, so neither effect changes a
conclusion. A stability count at zero shift can differ between platforms
when an eigenvalue sits at zero (two seeds below).

## Source delta from `eb23492c`

27 files in `src/` changed (4149 lines added, 191 removed). Most of the
added lines are new files compiled only into `evolver-engine`
(`-DEVOLVER_BRIDGE`).

| File | Change | Can it change a number? |
|---|---|---|
| `bridge.c`, `bridge.h` | GUI protocol hooks (engine only) | No: input, output, cancellation and snapshots at command boundaries |
| `geomsnap.c`, `geomsnap.h` | Display snapshot through `graphgen()` (engine only) | No: reads the surface |
| `constraintvis.c`, `constraintvis.h` | Constraint formula sampler for drawing (engine only) | No: creates, moves and projects no element |
| `nulgraph.c` | Headless display publishes the snapshot | No |
| `display.c`, `graphgen.c`, `extern.h`, `variable.c` | Balanced graphics callback stack; headless version strings | No: graphics state only |
| `tmain.c` | Startup, `-p` handling: `-p1` runs the serial code instead of one worker thread (3f7d4d11); Windows thread wakeup fixes | Yes, at the last bit: summation order (see G-CC13) |
| `quantity.c` | Threaded quantity Hessian row offsets set in `calc_quant_hess()` (72aa15a1) | Yes, in threaded Hessians: stock misplaces quantity and body constraint rows |
| `model.h` | `MAXPROCS` 4 to 64 | No: array sizes for threads |
| `iterate.c` | Bridge cancellation point | No: only stops an iteration between steps |
| `evalmore.c` | Pause and `system` through the bridge, sandbox refusal | No |
| `evaltree.c` | MinGW setjmp for nested recovery; `size_t` pointer casts | No |
| `eval_all.c`, `eval_sec.c` | `size_t` pointer casts (64-bit Windows) | No: pointer attributes only |
| `storage.c` | Windows heap listing | No |
| `userio.c` | Input and error hooks for the bridge | No |
| `utility.c` | UTF-8 `EVOLVERPATH` on Windows | No |
| `include.h`, `proto.h` | Native MinGW headers, prototypes | No |
| `lexinit.c` | `bridge_model_reset()` call | No |
| `CMakeLists.txt` | Windows, headless and engine targets | No (flags recorded in builds.txt) |
| `AGENTS.md` | Working rules | No |

## G-CC12: native CLI against the GUI engine (1e-12 relative)

**Pass.** All 248 comparable values match bit for bit: energy, total area
and each body's volume and pressure for 26 channel cases, and the inertia
counts and six `fluid_ritz` values for 16 existence points. The cases are
the seed, mid-branch, last accepted and first failed point of each G-CC4
angle (20, 40, 60, 80°) and one passing model per gate G-CC1 to G-CC11. This
closes the G-CC7 gap for existence rows, which record `replay: not_run`.

## G-CC13: three-way classification (recorded, not gated)

264 values; relative difference between builds.

| Comparison | Identical | Within 1e-12 | Larger |
|---|---|---|---|
| Native CLI against GUI engine (G-CC12) | 248 | 0 | 0 |
| WSL branch against native (platform) | 80 | 12 | 172 |
| WSL stock against WSL branch (source) | 40 | 37 | 187 |

By case group:

| Group | Identical or within 1e-12 | Larger, and cause |
|---|---|---|
| Samples `cube`, `mound`, `column`, `tankex` (`g 10; r; g 10`) | Platform: all 16 values identical. Source: `cube`, `mound`, `tankex` within 2e-13 | Source: `column.fe` 2.5e-9 energy, 4.2e-7 pressure, from the `-p1` thread path (summation order) |
| G-CC1 (load-time energy, no solve) | All, both comparisons | None |
| G-CC2, G-CC3, G-CC5 to G-CC11 (solved replays) | Volumes (1e-15) | Energy, area, pressure. Platform: first difference in the 15th digit at step 2 to 6, amplified over the solve. Source: thread path from the first steps |
| G-CC4 existence points | Volumes | Energy, area, pressure as above; inertia `>` counts (mesh size after weeding); `fluid_ritz` (partly converged Lanczos from a `drand48` start); stock `fluid_ritz` 1 and 2 near zero (Hessian rows) |

Largest relative difference per quantity (platform / source):

| Quantity | G-CC4 points | Gate replays | Samples |
|---|---|---|---|
| Energy | 4.1e-5 / 1.6e-5 | 1.8e-4 / 1.8e-5 | 0 / 2.5e-9 |
| Area | 8.8e-4 / 3.2e-4 | 3.3e-4 / 2.3e-4 | 0 / 2.6e-8 |
| Body volume | 3.2e-16 / 1.3e-15 | 5.6e-16 / 1.1e-15 | 0 / 1.3e-12 |
| Body pressure | 1.1e-3 / 1.6e-4 | 4.1e-4 / 2.4e-4 | 0 / 4.2e-7 |
| Inertia counts | `<`: 1 vs 0 at two seeds; `>`: 0.5% / 0.3% | not probed | not probed |
| `fluid_ritz` | 1e-1 / 1 (stock rigid modes) | not probed | not probed |

Causes:

- **Platform (TDM-GCC 10.3 with msvcrt against gcc 15.2 with glibc 2.43):**
  same source, different last-bit rounding in the compiled contact and gap
  integrands and the C library. Short sample runs do not show it. Channel
  solves of 1600 to 6800 steps amplify it, and weeding and refinement then
  take different decisions, so mesh sizes differ. At the 40 and 80° seeds,
  `eigenprobe 0` counts one negative eigenvalue in the native CLI and the
  GUI engine, and none in either WSL build: an eigenvalue at zero whose sign
  the platform decides.
- **Source (stock 2.30c against this branch, same platform and flags):**
  stock `-p1` starts one worker thread ("Created 1 worker threads.") and
  runs the threaded energy, force and Hessian code, which sums in a
  different order. Its threaded quantity Hessian does not set the quantity
  and body row offsets (fixed in 72aa15a1), so the fixed rigid-mode pins do
  not act: stock reports two eigenvalues near zero (1e-5 to 3e-9), and its
  third equals the branch's first. Stock eigenvalue reports for pinned
  channel models are not comparable; its energies are.
- **Thread count:** every run is `-p1`; multi-threaded runs were not part
  of this matrix.

Method note: the commands go through `-f run.cmd` (as `replay_cli` does),
with stdin from a closed file holding `q`, `q`. On stdin, the interactive
reader splits long lines and the generated convergence loop fails with
ERROR 2381 in stock and branch alike.
