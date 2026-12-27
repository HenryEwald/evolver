# Engine overhaul: performance plan

Status: work finished on 2026-12-27; not marked done until the eight serial fluid
routes have run on the final build, which needs the user's permission. Results are
in [the summary](validation/engine-overhaul/summary.md), task states in
[the ledger](engine-overhaul-loop/LEDGER.md).
Replaces: [the October performance plan](archive/2026-10-25-engine-performance-plan.md),
whose Task 4 is done (`679d0e55`) and whose thread cards 6-16 are reused below.
Runs as: the `evolver-2` relay (see the 2026-12-25 change below).

**Start on a new branch.** All work happens on `claude/engine-overhaul` in the
worktree `../evolver-engine-overhaul`, created by
`tools/session-loop/setup-engine-overhaul.ps1`. Nothing is built, edited or
committed for this plan on any other branch. The branch starts only after the
fix-ledger relay (`claude/fix-ledger`) has ended, because it is still changing
the same C files.

**Changed 2026-12-25.** The user chose to merge `claude/fix-ledger` into `main`
and restart the existing `evolver-2` relay. That relay's worktree
`../evolver-evolver-2` and branch `relay/evolver-2` therefore replace
`../evolver-engine-overhaul` and `claude/engine-overhaul` everywhere in this
plan, and the setup script is not used. The other start condition stands:
`claude/fix-ledger` must be an ancestor of `HEAD`.

**Goal.** Make the shared engine (`evolver` and `evolver-engine`) as fast as it
can reasonably go on real fluid models and on large films, while every result
keeps its present physical meaning.

## 1. What was measured

Core Ultra 7 255HX, 20 cores, TDM-GCC 10.3 Release, `-p1`, December 2026.
"Plug" is the elliptic-tube plug (2,320 facets, convex wall, gap energy).
"Cube r6" is `fe/cube.fe` refined six times.

| Finding | Number |
|---|---|
| Plug, 60 iterations: time in the tree walker `eval` + `eval_all` | 61% + 14% |
| Plug: quantity passes (`calc_quants`) per `g` | about 13 |
| Cube r6, 20 iterations: `get_facet_verts`, `get_edge_tailv`, `get_fe_edge` | 28%, 21%, 17% |
| Newton on the plug: `eval`, `facet_vector_integral_hess`, `eval_second`, `eval_all` | 42%, 23%, 16%, 8% |
| Newton on the plug: matrix factorization | about 2% |
| Prototype: vertices of each facet cached, cube r6 `g 10` | 2.61 s to 1.73 s, same 17 digits |
| Prototype: formulas simplified by hand, plug `g 30` | 1.27 s to 0.91 s, same to about 16 digits |
| Link-time optimization | 6% (plug), 10% (cube), same 17 digits |
| AVX2 flags, GCC 13 | no gain or slower |
| Threads today, plug `g 30` at p1/2/4/8 | 1.27 / 1.16 / 1.16 / 1.29 s |
| Threads today, cube r6 `g 10` at p1/2/4/8 | 2.53 / 2.76 / 3.02 / 4.23 s |
| Plug to convergence, gap off: 10 `g` + 12 `hessian_seek` | 3.48 s, energy 0.4536904570 |
| Same start: 400 `g` | 17.7 s, energy 0.48719, still about 7% high |

What this says:

- Fluid models spend their time evaluating formulas. Generated integrands are
  up to 857 characters long, full of `1*`, `-(0)` and terms multiplied by a
  zero Bond number, and are walked node by node at every Gauss point.
- Large films spend their time chasing facet, edge and vertex links.
- The biggest gain on real work is to need far fewer steps. Newton steps
  already exist, but refuse convex walls (error 1604) because the gap energy
  has no second derivative, and they start from a step of 1/100.
- Threads give almost nothing now, and the last digits depend on the count.

## 2. Targets

| After phase | Measure | Target | If missed |
|---|---|---|---|
| B, C | cube7 `g` wall time against the baseline | 1.8x faster | record, continue |
| D | plug `g 30` against the baseline | 2x faster | Task 15 decides on one more step |
| E | plug `g 30` against the end of phase D | 1.3x faster | record, continue |
| F | plug and sleeve, start to converged, `solve` against `g` | 5x faster | record; `solve` still ships if it is correct |
| G | one Newton step on the refined plug against the end of phase F | 2x faster | record, continue |
| H | cube7 at p8 against p1 | 3x faster | record with the phase profile |
| H | any model at p1 against the end of phase G | at most 3% slower | must be fixed |

Only the last row and the accuracy rules in Global Constraints can fail a
phase. A missed speed target gets at most one extra session, then its measured
number goes in the ledger and work moves on.

## 3. Decisions already made by the user

1. New branch, created after the fix-ledger relay has landed.
2. `solve` is a new command. Newly created fluid designs use it. Existing files
   and existing designs behave as before.
3. The external sparse solver (MUMPS, October Tasks 17-27) is deferred. It only
   matters above about 100,000 facets.
4. This plan replaces the October plan.
5. Relay sessions wind down at 200k tokens, stop at 250k, and each task is
   sized to finish within about 120k.

October decisions that still apply: one summation order for every thread count
is accepted (PD-1), because it changes only the last digits. Changing the
visible default thread count in the GUI or MCP (PD-6) is left to the user.

Left out on purpose: AVX2 or `-march` flags, a newer GCC, `-ffast-math`, GPU
code, and profile-guided builds.

## 4. Order of work

```text
A  Setup and measurement   1 branch  2 timer  3 benchmarks  4 accuracy gate
B  Compiler                5 link-time optimization
C  Flat arrays             6 cache + stamp audit  7 linear films  8 other models
D  Compiled formulas       9 values  10 first derivatives  11 second derivatives
                           12 engine hookup  13 vector integrals  14 constraints
                           15 phase check
E  Fewer passes            16 reuse unchanged results  17 combined passes
F  Newton `solve`          18 gap second derivative  19 command  20 driver
                           21 fallback and stability  22 known answers
                           23 new fluid designs  24 GUI and MCP action
G  Hessian assembly        25 block assembly  26 pattern reuse
H  Threads                 27 pool  28 bands and sums  29 gradients  30 Hessian
                           31 other loops  32 profile and phase check
I  Finish                  33 documentation  34 independent review
```

Work in numeric order. Each phase ends in a state that could ship, so the user
can stop after any phase. Two reorderings are allowed when a task is blocked:
Tasks 18-22 may run before Tasks 13-17, and Task 25 may run any time after
Task 20. Threads stay last, because every later change to an element loop would
otherwise have to be made twice.

## 5. How to run one task

1. Extract the brief. It contains the card and the Global Constraints:
   `scripts/sdd/task-brief.ps1 -Task N -Plan planning/engine/2026-12-25-engine-overhaul-plan.md -Workspace .sdd/engine-overhaul`
2. Read the anchors in the card with `Grep`, then `Read` with a range. Line
   numbers are from `claude/fix-ledger` at `60877620` and will have moved a
   little; the function names are the real anchors.
3. Write the check first where the card names one, and see it fail.
4. Implement in the card's numbered steps, one commit per step that builds.
5. Run the card's checks, then `gate.ps1` (Task 4) at the level the card names.
6. Copy changed executables to `bin/`, update the ledger, commit.

If a card grows past about 120k tokens of context or 500 changed lines, stop at
the end of a numbered step, commit, and record the remaining steps in the
ledger as `Na`, `Nb`.

## Global Constraints

These bind every task.

**Branch and safety**

- Work only in `../evolver-evolver-2` on `relay/evolver-2`. Never
  push, pull, merge, rebase, amend, force, publish, package, install or
  download. Never touch another checkout or worktree. Never edit `.mcp.json`,
  Automation preferences or user settings.
- Read `AGENTS.md` and `src/AGENTS.md` before C changes, and `gui/AGENTS.md`
  and `gui/mcp/AGENTS.md` before GUI or MCP changes.
- The user may be at this computer. No test moves the cursor, takes focus or
  opens a window on the visible desktop.

**Accuracy (these decide pass or fail)**

- *Identical* cards: every printed number at `%.17g` equals the previous
  commit, for the whole benchmark set.
- *Roundoff* cards: against the frozen baseline engine, after the short
  benchmark work, energies, quantities, pressures and volumes agree to 1e-12
  relative and coordinates to 1e-10 of the model size. Step scales and step
  counts agree to the printed 6 digits.
- *Solver* cards: `solve` ends at an energy no higher than a long `g` run from
  the same start (plus 1e-9 relative), with volumes and constraints at least as
  tight, and with no negative Hessian eigenvalue.
- Known-answer cases keep the tolerances fixed in Task 4. Never loosen a
  tolerance, skip a check or re-record a baseline to make a change pass. If a
  check fails only from roundoff, prove it (same run with the old engine and a
  1e-15 perturbation) and record the proof in the ledger before continuing.
- `g` and every existing command keep their meaning, messages and defaults. No
  existing datafile needs an edit.

**C code**

- Every `.c` file includes only `include.h` first. Declarations go in
  `extern.h`, definitions in `variable.c`, prototypes in `proto.h`; follow the
  `ARGS` pattern of the file. List new `.c` files in `src/CMakeLists.txt` (it
  does not glob). Use `REAL`, `outstring`, `mycalloc`/`temp_calloc`, and
  `kb_error` with an unused number.
- `kb_error` with a recoverable mode does not return. Leave no lock held and no
  half-updated cache at such a call.
- Both `WINTHREADS` and `PTHREADS` builds must compile. Use GCC `__atomic_*`
  builtins, not C11 atomics.
- No compiler flag that changes floating-point results. Set
  `-ffp-contract=off`.
- `lexyy.c` and `ytab.c` are generated files with no generator installed. Make
  the same hand edit in `datafile.lex`/`command.yac` and in the generated file,
  and never change a parser table.
- Protocol v1 is frozen. New state fields are optional and additive.
- Every fast path has an environment switch back to the old path, named in its
  card, so one executable can compare both. Fast paths are on by default.
- Models the fast path does not support take the old path silently. Never
  convert the user's model or change a setting without restoring it.

**Measuring**

- Compare with `bench.ps1` (Task 3): same machine, same session, baseline and
  candidate alternating, minimum of at least 5 runs, CPU time and wall time.
  Repeat a result that is within 3% of its target.
- Checks and benchmark scripts finish in about a minute where they can. Run
  independent checks in parallel, at most 8 processes, but run timing
  measurements alone. Never raise a timeout to hide a hang.

**Context**

- Read files in ranges of at most 600 lines and never a whole `src/*.c`. Send
  build and test output to a log; print the exit code, the errors and at most
  the last 30 lines.

**Builds**

```powershell
$env:PATH = "C:/TDM-GCC-64/bin;$env:PATH"
cmake -S . -B build-native -G 'MinGW Makefiles' '-DCMAKE_POLICY_VERSION_MINIMUM=3.5' '-DCMAKE_BUILD_TYPE=Release' '-DEVOLVER_HEADLESS=ON' '-DEVOLVER_BUILD_ENGINE=ON' '-DEVOLVER_BUILD_GUI=OFF' "-DEVOLVER_OUTPUT_DIRECTORY=$PWD/build-native/bin"
cmake --build build-native --parallel 8 *> build-native/build.log; $LASTEXITCODE
$env:EVOLVERPATH = "$PWD/fe;$PWD/doc"
cmake "-DEVOLVER_EXECUTABLE=$PWD/build-native/bin/evolver.exe" -P scripts/smoke.cmake
```

Copy each rebuilt executable to `bin/` and check it with `cmp`. Compact
evidence goes in `planning/engine/validation/engine-overhaul/`; raw logs stay
in `build-native/`. Commit messages end with
`Co-Authored-By: Claude Opus 5.6 <noreply@anthropic.com>`.

## Phase A: setup and measurement

### Task 1: New branch, frozen baseline and record keeping

**Goal.** A clean branch with an engine executable that every later task is
compared against.

1. Confirm the working tree is `../evolver-engine-overhaul`, the branch is
   `claude/engine-overhaul`, and
   `git merge-base --is-ancestor claude/fix-ledger HEAD` succeeds (if that
   branch was deleted or squashed, `worker_error` exists in `src/tmain.c`
   instead). If any of these is false, set `STATUS: BLOCKED` with the reason. Do not create or
   switch a branch from inside a session; the setup script owns that step.
2. Build `build-native` and run every engine check in `AGENTS.md` ("Validation
   and completion") plus `scripts/thread-error-check.py`. Record each result.
   A check that already fails here goes in the ledger as a known failure and in
   `planning/gui/fix-ledger.md`.
3. Copy `evolver.exe` and `evolver-engine.exe` to `build-baseline/` in the
   worktree (ignored by git) and record their SHA-256 and the commit. These two
   files are never rebuilt or replaced.
4. Check the anchors in cards 5-32 with one `Grep` per function name. Correct
   the plan where a function was renamed or removed. Do not refresh every line
   number.
5. Add `Status: superseded by 2026-12-25-engine-overhaul-plan.md` to the
   October plan and to `engine-perf-prompts.md`. Leave both in place until Task
   34, because the thread cards cite the October text. Add a short "Engine
   overhaul campaign" section to `tools/session-loop/README.md`.

**Done when:** the baseline hashes and check table are in the ledger and
`tools/development/layout.ps1` passes.

### Task 2: Phase timer

**Goal.** `EVOLVER_PERF=<file>` appends a table of time per engine phase at
exit.

Follow Task 1 of the October plan (extract it with `task-brief.ps1` and the
October path) with these changes: evidence goes in this plan's validation
folder, and the phases also include `LINE_SEARCH`, `FORMULA`, `GAP` and
`SOLVE_STEP`. Counters: quantity passes, content passes, energy passes, tree
walks, elements visited, threads launched.

**Done when:** all output is byte-identical with the variable unset; with it
set, the phases inside one `g` add up to at least 95% of `ITERATE` on the plug
and on cube7; the cost of an unset timer is not measurable (below 1%).

### Task 3: Benchmark set and scripts

**Goal.** One command that says how much faster a build is, on models people
use.

1. `scripts/perf/models.csv` with columns
   `name,datafile,options,setup,work,quick`. Use the October Task 2 rows and
   add these tracked fluid models:

   | name | datafile | work |
   |---|---|---|
   | plug | `research/aae518-project5/submission/p5_AR1.5_th40_plug.fe` | `g 30` |
   | plugr | same, setup `r; g 3` | `g 5` |
   | sleeve | `research/aae518-project5/submission/p5_AR1.5_th40_sleeve.fe` | `g 15` |
   | enddrop | `research/aae518-project5/submission/p5_AR1.5_th40_enddrop.fe` | `g 60` |
   | circleplug | `research/jaron-2008/designs/circle-plug.fe` | `g 30` |
   | sessile, bridge, tankring, twolayer, dbubble, spline, vane, tube | `gui/fluid/templates/` 01, 05, 09, 10, 12, 13, 15, 17 | `g 30` |

   Every one of these files ran 30 `g` without an error on 2026-12-25. `quick`
   marks the rows that together finish in under 20 seconds.
2. `scripts/perf/bench.ps1 -Base <exe> -New <exe> [-Models a,b] [-Runs 5]
   [-Quick]`: alternates the two executables, one process at a time, and prints
   CPU time, wall time and the ratio per model. It warns when other processes
   use more than 25% of the CPU.
3. `scripts/perf/determinism.ps1` as in October Task 2 (thread counts against
   each other), used in phase H.
4. Record the baseline table and the phase profile of plug, plugr, sleeve and
   cube7 in `planning/engine/validation/engine-overhaul/baseline.md`.

**Done when:** baseline against itself shows ratios between 0.97 and 1.03.

### Task 4: Accuracy gate

**Goal.** One script that decides whether a change kept the physics.

1. `scripts/perf/parity.py --base <exe> --new <exe> --class identical|roundoff
   [--quick]`. For every model it runs the same commands in both engines and
   compares, at `%.17g`: total energy, every quantity value, body volumes and
   pressures, the largest constraint residual, the last scale and the vertex
   coordinates (from a dump). It applies the tolerances in Global Constraints,
   prints one line per model, and exits nonzero on any failure. It runs up to 8
   models at once.
2. `scripts/perf/known-answers.py <exe> [--quick]`: cases with an independent
   answer. Choose the mesh and record the tolerance from the baseline engine's
   own error, rounded up to one digit, on first run. After that the tolerances
   are fixed.

   | Case | Answer |
   |---|---|
   | cube to sphere, volume 1 | area (36*pi)^(1/3) |
   | catenoid between two rings | closed form |
   | drop on a plane, no gravity | `sphericalCap` in `gui/fluid/oracles.cpp` |
   | plug in a circular tube | `plugEnergy` in the same file |
   | meniscus in a tube, and between plates | `tubeMeniscus`, `slotMeniscusRise` |
   | sessile drop with gravity | axisymmetric integration (Python, RK45) |
   | prism and side-drop references | the existing scripts in `planning/gui/validation/fluid-statics-*` |

   Each case checks energy, pressure and volume, and that the error falls when
   the mesh is refined once.
3. `scripts/perf/gate.ps1 -Level quick|phase [-Class ...]`: `quick` runs smoke,
   the threaded-hessian check and quick parity. `phase` adds full parity,
   known answers, every engine check in `AGENTS.md`, the protocol tests and the
   WSL `PTHREADS` build. Independent parts run in parallel.

**Done when:** baseline against baseline passes both classes; a deliberate
1e-9 change to one surface tension in a scratch build fails parity; a
deliberate sign error in one gravity term fails the known answers.

## Phase B: compiler

### Task 5: Link-time optimization

**Class:** identical. **Expected:** 6-10%.

Follow October Task 5: add `-flto` with `-ffp-contract=off` to the engine and
CLI Release targets through a CMake option `EVOLVER_LTO` (default ON for GCC
Release). Use `gcc-ar`/`gcc-ranlib` where the kit needs them. Keep
`-DCMAKE_BUILD_TYPE=Debug` and the WSL build working. State in
`gui/README.md` and `src/AGENTS.md` how to turn it off.

**Done when:** identical parity passes, `bench.ps1` shows at least 3% on the
geometric mean, and a full rebuild takes less than three times as long as
before. Otherwise leave the option in place but OFF, and record why.

## Phase C: flat arrays

### Task 6: Topology cache and stamp audit

**Class:** identical. **Goal.** A cache that is always right.

Read: `inline.h` setters that bump `top_timestamp` (38, 110, 137, 174, 222,
235, 244), `utility.c` `get_facet_verts` (2865), `_special` (2995), `_q`
(3077), `storage.c` 1446 and 1661, and the users of `el_list_timestamp` in
`quantity.c`.

1. Audit every function that changes a link between elements, frees an element
   or reorders storage, and confirm that it bumps `top_timestamp`. The 40 sites
   are in `model.c`, `modify.c`, `trirevis.c`, `simequi2.c`, `simplex.c`,
   `skeleton.c`, `storage.c`, `tordup.c`, `lexinit.c` and `inline.h`; the audit
   looks for link writes that are *missing* from that list, such as
   `popfilm.c`, `verpopst.c`, `reverse_orientation` and raw struct writes. Add
   missing bumps in their own commit with a table in the validation folder.
2. New `src/meshcache.c`: `mesh_cache_ready()` rebuilds when `top_timestamp` or
   an element maximum changed. Arrays by ordinal: facet to 3 vertices, facet to
   3 signed edges, facet to front and back body, edge to tail and head vertex.
   Accessors handle an inverted ID exactly as `get_facet_verts` does today.
   Rebuilding is done only on the main thread, before a pass starts.
3. `EVOLVER_MESHCACHE=off|on|check`. `check` compares every cached answer with
   the live links and raises an error on the first difference.
4. `scripts/meshcache-check.py <evolver>`: in `check` mode, runs refine,
   equiangulate, edge and vertex deletion, weeding, popping, dissolve, notching,
   edgeswap, rebody, `reorder_storage`, torus duplication, orientation reversal
   and reload on string, linear, quadratic, Lagrange, simplex and torus samples.

**Done when:** the check script passes, and fails when one bump is removed in a
scratch build. No engine loop uses the cache yet.

### Task 7: Linear film loops

**Class:** identical. **Expected:** 1.5x on large films.

Switch the hot loops of the linear soap-film model to the cache:
`get_facet_verts` (plain branch), the energy, force and content loops in
`calcforc.c`, `filml.c`, `fixvol.c`, and element setup in `calc_quants`,
`calc_quant_grads` and `calc_quant_hess`. Call `mesh_cache_ready()` once per
pass, then index directly. Keep the order of every addition as it is, so that
all digits stay the same.

Profile first with `EVOLVER_PERF`, convert the largest user, measure, and stop
converting when the next user is below 2% of cube7.

**Done when:** identical parity passes with the cache on and off, `check` mode
passes the whole benchmark set, and cube7 is at least 1.5x faster than the
baseline.

### Task 8: Other models and vertex data

**Class:** identical.

1. Extend the cache to strings, quadratic and Lagrange facets, and constraint
   and boundary edges, where `EVOLVER_PERF` shows more than 5% link time in
   `quad6`, `quad4`, `mound6`, `twointor5` or a fluid model.
2. Measure whether a per-pass array of vertex coordinates helps. Coordinates
   live at runtime offsets inside vertex records. Keep it only if two
   benchmark models gain more than 5%; otherwise record the number and drop it.
3. Run `gate.ps1 -Level phase -Class identical` and record phase C.

## Phase D: compiled formulas

Formulas are compiled once into a flat list of operations on numbered
registers (a "tape") and run without walking the tree. The tree stays the
authority: anything the tape cannot do goes back to it.

### Task 9: Formula compiler, values

**Class:** roundoff. New files `src/evalfast.c` and `src/evalfast.h`.

Read: `express.h:25` (`struct treenode`), `skeleton.h:24` (`struct expnode`),
the constant, parameter, arithmetic, power and math-function cases of `eval()`
in `evaltree.c` (use `Grep` for each node name; the function is thousands of
lines), and `scripts/power-check.py` for the harness that links object files.

1. Interface:

   ```c
   struct ef_tape;
   int  ef_compile(struct expnode **ex,int n,int pcount,int order,struct ef_tape **t);
   int  ef_run(const struct ef_tape *t,const REAL *x,REAL *f,REAL *df,REAL *d2f);
   void ef_free(struct ef_tape *t);
   ```

   `n` formulas share one tape (3 components of a vector integrand). `order` is
   0, 1 or 2. `ef_run` returns 0 when it cannot give an answer.
2. Supported nodes: constants, coordinates and parameters, real global
   variables, `+ - * /`, negation, integer and real powers, `sqr`, `sqrt`,
   `exp`, `log`, trigonometric, hyperbolic and inverse functions, `abs`, `min`,
   `max`, `atan2`, comparisons and `?:`. Everything else (attributes, arrays,
   user functions, strings, local variables, element queries, elliptic
   integrals) makes `ef_compile` refuse.
3. Copy the meaning of each operation from `eval()`, including integer powers,
   `0^0` and negative bases. `ef_run` never raises an error. On a zero divisor,
   a domain error or a non-finite result it returns 0, and the caller runs the
   tree, which raises the usual message.
4. Simplify while compiling: fold constants, `1*a`, `a/1`, `a^1`, `a+0`,
   `a-0`, repeated subexpressions, and `0*a` only when `a` is built from
   `+ - *`, constants, coordinates, nonnegative integer powers, `sin`, `cos`
   and `exp`, so that a hidden error or infinity is never removed.
5. Registers live on the caller's stack with a fixed limit; a longer tape is
   refused. The tape is read-only while it runs, so threads can share it.
6. `scripts/formula-check.py <evolver> --objects <dir> --cc <gcc>`: compares
   the tape with `eval()` on random formulas from the supported nodes, on every
   integrand and constraint of the benchmark models, and at edge cases (zero,
   negative, huge and tiny arguments).

**Done when:** values agree with the tree to 1e-14 relative to the largest term
and every case where the tree raises an error makes `ef_run` return 0.

### Task 10: First derivatives

**Class:** roundoff.

Differentiate at tape level at compile time: for each register keep a register,
a known constant or a known zero for each partial derivative, so that no code
is emitted for zeros. Share subexpressions between values and derivatives and
across the 3 components. Take the rule at kinks (`abs`, `min`, `max`, `?:`, a
power at 0) from `eval_all()`.

**Done when:** `formula-check.py` covers order 1 to 1e-13 relative, the
existing power, inverse, constant and attribute checks pass, and the combined
tape for one plug integrand costs at most twice its value-only tape.

### Task 11: Second derivatives

**Class:** roundoff.

Same method for the symmetric second-derivative matrix, computing only one
triangle and copying it. Take the special cases from `eval_second()`, including
the `pcount` limit (error 1009) and the elliptic exclusions. Remove unused
registers and reuse them in order so the tape stays within the register limit
for the plug, sleeve and vane integrands.

**Done when:** order 2 agrees to 1e-13 relative, and every integrand and
constraint of the benchmark set either compiles at order 2 or is listed in the
ledger with the node that refused it.

### Task 12: Use compiled formulas in the engine

**Class:** roundoff. **This is the risky card. Do its steps in order.**

Read: the top of `eval()` (104-160), `eval_all()` (180), `eval_second()` (54);
`free_expr` and `perm_free_expr` in `yexparse.c` (162-210); all value copies of
an `expnode` (`Grep "struct expnode"`: `evaltree.c` 122 and 784,
`eval_all.c` 297, `eval_sec.c` 173, `dump.c` 1946 and 1971, `lexinit2.c` 1030,
1075, 1121 for reallocated arrays).

1. Ownership. Keep a table of compiled formulas keyed by the address of the
   expression's first tree node, owned by `evalfast.c`. `free_expr` and
   `perm_free_expr` drop the entry. A copied `expnode` shares the key and never
   owns the tape. Redefining a constraint, boundary, quantity or method formula
   frees and recompiles.
2. Requests. Only owners of model formulas ask for compilation: method
   instances, constraints, boundaries, and mobility and metric formulas.
   Interactive commands never do.
3. Parameters. A global variable is a constant while a pass runs. Before each
   pass, on the main thread, compare the current values of the globals a tape
   uses with the values it was simplified for, and rebuild it if they differ.
   Cache the last two versions so that a loop that toggles a value does not
   rebuild every time. A formula that itself assigns a variable, or a value
   that changes during a pass, must refuse compilation.
4. Hook. At the top of the three evaluators, if a tape is ready, no breakpoint
   or single-step or profiling mode is active and `ef_run` succeeds, return its
   answer. All existing call sites then benefit without an edit. Read the
   `gauss_pt[m][2*SDIM]` slot only on the tree path; it is an attribute index.
5. `EVOLVER_FORMULAS=tree|fast|check`. `check` runs both and raises an error
   when they differ by more than 1e-12 relative.
6. Add to `formula-check.py`: change a parameter between and inside loops,
   redefine a constraint, load a second model, `reset_web`, undo through the
   GUI bridge restore path, `dump` and reload, and 200 load cycles without
   memory growth.

**Done when:** roundoff parity passes, `check` mode passes the whole benchmark
set, and `gate.ps1 -Level phase` passes.

### Task 13: Vector and scalar integrals

**Class:** roundoff. **Expected:** the largest single gain on fluid models.

Read `facet_vector_integral`, `_grad`, `_hess` (`method2.c` 911-1100),
`facet_scalar_integral`, `edge_vector_integral` and `edge_scalar_integral`
(`method1.c`, `method2.c`, `method3.c`), and their quadratic versions.

1. Compile the 3 components as one tape and call it once per Gauss point.
   Skip a component that is known to be zero, including its cross-product term.
2. Add `ef_run_many`, which takes all Gauss points of an element as arrays and
   loops over points inside each operation, so the compiler can use SSE2.
3. In `facet_vector_integral_hess`, replace the loop over
   `r, s, p, q, i` with the closed form of the same terms, using skew matrices
   of the two side vectors. Prove it equal to the old loop to 1e-13 with a test
   on random facets before switching.

**Done when:** roundoff parity passes and the plug's `FORMULA` phase is at
least 3x shorter than at the end of phase C.

### Task 14: Constraints, boundaries and the gap energy

**Class:** roundoff.

Read `project_v_constr` and the constraint gradient routines in `cnstrnt.c`,
boundary evaluation in `boundary.c`, and `gap_energy`/`gap_grads`
(`method4.c:559`).

1. Evaluate a constraint's value and gradient together once per vertex, instead
   of separately for value, gradient and projection.
2. Reuse a vertex's constraint gradient inside one pass while its coordinates
   have not changed.
3. Give the wall function of the gap energy an order-1 tape.

**Done when:** roundoff parity, `corner-check.py`, `content-check.py` and
`meshcache-check.py` pass, and enddrop and tube are faster than after Task 13.

### Task 15: Phase D check

1. Profile plug, plugr, sleeve, vane and spline. List what remains above 5%.
2. If calls and gathering of element data still cost more than 25% of the plug,
   add optional block callbacks that process 64 facets at a time for
   `facet_vector_integral` and `edge_vector_integral`, values and gradients
   only. If not, record the number and do not build them.
3. Run `gate.ps1 -Level phase -Class roundoff`, update the benchmark table and
   record phase D against its target.

## Phase E: fewer passes

### Task 16: Do not recompute unchanged results

**Class:** identical.

Read `trial_energy` (26), `seek_scale` (62), `recalc_energy` (137), `iterate`
(157), `calc_all_grads` (~320) and `project_all` (702) in `iterate.c`,
`volume_restore` in `fixvol.c`, and `calc_content` (597) and `calc_energy` (69)
in `calcforc.c`.

1. With the Task 2 counters, write down every energy, content and gradient pass
   in one `g` on the plug and on cube7, and which of them see coordinates that
   have not changed since the last such pass.
2. Add a coordinate stamp that is valid only inside `iterate()` and the line
   search. Every mover inside that window bumps it: `move_vertices`,
   `restore_coords`, `project_all`, `volume_restore`, jiggling and popping. On
   entry and on exit it is invalid, because datafile commands write coordinates
   directly.
3. Skip a pass whose stamp, mode and parameter values match the last one.
   `EVOLVER_REUSE=off` turns skipping off, and `check` recomputes and compares.

**Done when:** identical parity passes and `iterate-check.py` passes in all
three modes. Record the passes per `g` before and after.

### Task 17: Combined passes

**Class:** roundoff.

1. Compute fixed quantities and energy quantities of the same trial position in
   one element loop when no volume correction is needed after it.
2. Return the value from the gradient pass, where the gradient callback already
   computes it, instead of running a separate value pass first.
3. Start the volume correction from the content already known for that
   position. Keep `project_all`'s stopping rule and maximum of 10 rounds.
4. Leave the sequence of trial scales in `seek_scale` unchanged. A different
   line search would change what `g` does.

**Done when:** roundoff parity passes, step scales are unchanged to the printed
digits, and the phase E target is measured. Run `gate.ps1 -Level phase`.

## Phase F: Newton `solve`

### Task 18: Second derivative of the gap energy

**Class:** existing results identical; new Hessian terms.

Read `gap_energy` and `gap_grads` (`method4.c:559` on), the `gap_energy` row in
`quantity.c:95` (its Hessian is `null_q_hess`), `lexinit2.c:2470` (quantity
version), `calcforc.c` 200 and 388 (built-in version), `edge_energy_hessian` in
`hessian3.c`, and `hessian_fill` (2121) and `hessian_legal` (1585, error 1604)
in `hessian.c`.

For one end of the edge, with `s = x1 - x0`, wall function `f`, `g = grad f` and
`H` its second derivative at that end, `p = s.g` and `sigma = sign(p)`:

```text
E      = (k/12) |p| |s| / |g|                       (one end; k = gap constant)
phi_s  = sigma ( |s| g/|g| + p s/(|s||g|) )
phi_g  = sigma ( |s| s/|g| - p |s| g/|g|^3 )
phi_ss = sigma/|g| ( g s'/|s| + s g'/|s| + p I/|s| - p s s'/|s|^3 )
phi_sg = sigma ( |s| I/|g| - |s| g g'/|g|^3 + s s'/(|s||g|) - p s g'/(|s||g|^3) )
phi_gg = sigma |s| ( -s g'/|g|^3 - g s'/|g|^3 - p I/|g|^3 + 3 p g g'/|g|^5 )
```

`ds = +dx1 - dx0` and `dg = H dx_a` for the end `a` in question. The block for
`x_a, x_a` also has the term `phi_g . T`, where `T` is the third derivative of
`f`. `T` is zero when the wall formula is a quadratic polynomial (planes, and
cylinders, spheres and elliptic tubes written that way). For other walls take a
central difference of `H` along `phi_g`. The AAE 518 tubes need this, because
their formula has a `sqrt`. The approximation cannot move the solution, which
is where the exact gradient is zero.

These formulas, with the central difference, matched numerical differences of
the energy and gradient on 200 random edges of an AAE 518 wall on 2026-12-25.

1. Write one element function for value, gradient and Hessian. Check that the
   constant and the handling of errors 2148/2149 match the present code before
   relying on the formulas above.
2. Use it from the method table and from the built-in convex path. Replace
   error 1604 with a refusal only for cases that are still unsupported.
3. `scripts/gap-check.py`: Hessian against differences of the gradient for a
   cylinder, sphere, ellipse, cone, torus and a wall written with `sqrt`; edges
   with `p` near 0; `gap_constant 0`; both paths against each other.

**Done when:** every wall agrees with differences to 1e-6 relative,
`hessian` runs on the plug without converting it to quantities, and identical
parity passes for `g`.

### Task 19: The `solve` command

**Class:** identical for all existing commands.

`solve` takes an optional step limit: `solve` or `solve 40`. In this card it
runs `hessian_seek` steps; Tasks 20 and 21 replace the inside.

1. Keyword without regenerating the parser. Add `{"solve",HESSIAN_SEEK_TOK}` to
   the command keywords in `datafile.lex` (~583) and `lexyy.c` (~1211). In the
   keyword branch (`datafile.lex` ~1806, `lexyy.c` ~3700), after `yylval.i` is
   set, give `solve` a distinct `yylval.i` while still returning
   `HESSIAN_SEEK_TOK`. In the three grammar actions (`command.yac` 721-724,
   `ytab.c` 12662-12673) test the token's value and make a new `SOLVE_NODE`, or
   print the `solve` syntax message. The precedent for a hand edit of both
   files is commit `09770005`.
2. A file that defines its own `solve` (procedure, function or variable) must
   still load and run with its own meaning. When a user name `solve` exists, or
   the next characters define one (`solve :=`, `procedure solve`), the lexer
   returns an identifier. No tracked file does this today; test it anyway.
3. Add `SOLVE_NODE` to `node_names.h`, `yexparse.c` (~1420), `evalmore.c`
   (~2453) and `exprint.c` (~1917).
4. Read-only variables `solve_status`, `solve_steps` and `solve_decrement`,
   added the way `eigenpos` is (`express.h:320`, both lexer files,
   `evalmore.c:5561`). Status: 0 converged and stable, 1 converged with
   gradient steps, 2 step limit reached, 3 stationary but unstable, 4 stopped
   by the user, 5 failed.
5. `scripts/solve-check.py` starts here: syntax, printing, dump and reload,
   use inside procedures and loops, abbreviations, user-defined `solve`, and
   the variables.
6. Keep the GUI's language lists in step (`gui/authoring/programsource.cpp:820`,
   `programdocument.cpp:1471`, the keyword list for the editor) and run the
   MCP upkeep checklist in `gui/mcp/AGENTS.md`.

**Done when:** the check script passes and `expression-check.py` passes.

### Task 20: The Newton driver

**Class:** solver. New file `src/solve.c`.

Read `hessian_seek` (362), `hessian_line_seek` (487), `hessian_init` (1673),
`hessian_fill` (2121), `hessian_move` (2220) and `hessian_exit` in `hessian.c`,
and where `S.neg` and `S.zero` are set in `bk.c` (~709).

One step:

1. Fill the Hessian and gradient, factor, and read the number of negative and
   zero eigenvalues.
2. With none negative, take the Newton direction `d`. Otherwise factor
   `H + lambda*M`, using the shift that `eigenprobe` already uses, and raise
   `lambda` by a factor of 4 until none is negative. The direction then always
   goes downhill. Lower `lambda` by 4 after each accepted step.
3. Limit the step so that no vertex moves more than half the length of its
   shortest edge.
4. Try the full step first. Accept it when the energy after projection to the
   constraints and volumes falls by at least `1e-4 * t * |g.d|`. Otherwise
   shrink `t` by interpolation, at most 8 times. Reject a trial that turns over
   a facet or produces a non-finite energy.
5. Stop when the predicted decrease `|g.d|/2` is below `1e-12` of the energy
   scale, the largest move is below `1e-7` of the mean edge, and the volume and
   constraint errors are within the model's tolerances. Close to the answer,
   where the energy change is below roundoff, accept a full step that reduces
   the projected gradient.

Use normal motion (`hessian_normal`) unless the user turned it off. Restore
every setting, the step scale and the conjugate-gradient state on every exit,
including errors, which `longjmp` past the driver. Print one line per step in
the style of `hessian_seek`.

**Done when:** plug, sleeve, circleplug, sessile, bridge and tankring converge
from 10 `g` steps with the last three steps showing the fast (quadratic)
decrease, and end no higher than 2,000 `g` steps from the same start.

### Task 21: Fallback, contact changes and stability

**Class:** solver.

1. Refusals. Split `hessian_legal` into a test that returns the reason and the
   existing function that raises it. `solve` on a model without second
   derivatives runs gradient steps to the same stopping rule, says why in one
   line, and returns status 1.
2. Start. When pressures are not set yet, run up to 5 `g` first. When 3
   consecutive steps fail, run 5 `g` and try again. After 3 such rounds finish
   with `g` steps.
3. One-sided constraints. After convergence run one `g` to let vertices leave
   or reach a one-sided constraint. If the set of touching vertices changed,
   continue with Newton steps, at most 10 rounds, then accept the lowest state.
4. Stability. At the end factor the unshifted Hessian. If an eigenvalue is
   negative, move along that direction downhill (`hessian_saddle` has the
   method) and continue, at most 3 times. If it stays negative, return status 3
   and say that the state is not a minimum. Count zero eigenvalues from free
   sliding separately and do not treat them as unstable.
5. Never end worse than the start: keep the lowest-energy state that met the
   volume and constraint tolerances, and restore it on failure.
6. Breaks. The user's stop request ends `solve` between steps with status 4 and
   a consistent surface.

**Done when:** `solve-check.py` covers each path above, including a string in
an unstable position, a drop that leaves a one-sided wall, a knot model with no
second derivatives and a stop during a run.

### Task 22: `solve` against known answers and research cases

**Class:** solver. Change no engine code here except to fix defects found.

1. Run every known-answer case of Task 4 with `solve` instead of `g`. The error
   must be no larger than with `g`.
2. Run the plug, sleeve and end-drop cases of the AAE 518 project for the
   tracked aspect ratios, with their own `fluid_solve` and with a version that
   uses `solve` at each level. Compare energy, pressure, areas and the final
   eigenvalue counts, plus the total time to the same energy.
3. Compare a subset of `research/jaron-2008/reports/replication.md` and
   `research/veal-2026/reports/replication.md` using scratch copies. Do not
   edit files under `research/`.
4. Write `planning/engine/validation/engine-overhaul/solve.md` with every case,
   including the ones where `solve` was slower or fell back.

**Done when:** no case ends higher in energy or with looser volumes than `g`.
A case where `solve` finds a different, lower state is listed separately for
the user, because it may be a different shape.

### Task 23: New fluid designs use `solve`

**Class:** existing generated files byte-identical.

Read `gui/fluid/generator.cpp` 1226-1340, `filmgen.cpp:483`,
`seamprogram.cpp:239`, `fluiddesign.cpp:470`, `designpanels.cpp` 793-797, and
decisions D-165 and D-232 in `planning/gui/DECISIONS.md`.

1. Add `study.solver` with the values `gradient` and `newton`. A document
   without the field means `gradient` and generates exactly today's bytes. A
   newly created design writes `newton`. Record the choice as a new decision.
2. With `newton`, `fluid_solve` keeps the volume ramp, refinement, weeding and
   gap handling, and uses `solve` for the relaxation at each level and at the
   end. The convergence flag uses `solve_status` and the existing certificate
   variables. Keep a fallback to the gradient loop when the engine reports
   status 5.
3. Refuse `newton` together with the experimental `hessian_interleave` and with
   `conjugate_gradient`, as those pairs are refused with each other today.
4. Add the choice to the study panel, help, schema, MCP design documentation
   and coverage. Do not regenerate tracked templates or fixtures.

**Done when:** every existing generator test passes unchanged, the fluid gates
pass, and a new sessile drop, bridge, plug and tank design converge with
`newton` to energies no higher than with `gradient`.

### Task 24: GUI and MCP action

1. Action `analysis.solve` next to `analysis.hessian_seek` in
   `gui/actions.cpp` (~1105), with an optional step limit and the status shown
   after the run. Add it to `historypolicy.cpp:54`, the run-type list at
   `actions.cpp:3076`, help, coverage and the MCP upkeep list.
2. Publish `solve_status`, `solve_steps` and `solve_decrement` as optional
   state fields.
3. Document `solve` in `doc/commands.htm` next to `hessian_seek`: what it does,
   when it falls back, what each status means, and that a stable result is a
   local minimum, not proof of the lowest state.
4. Build the GUI, run the affected routes off the visible desktop, copy the
   executables to `bin/`, and run `gate.ps1 -Level phase`. Record phase F.

## Phase G: Hessian assembly

### Task 25: Block assembly

**Class:** roundoff.

Read `fill_grad` (101), `fill_self_entry` (137), `fill_mixed_entry` (171) and
`hessian_fill` (2121) in `hessian.c`, `calc_quant_hess` (2442-2790) in
`quantity.c`, and `sp_hash_search`.

1. Project each element's Hessian to the free directions of its vertices in one
   operation, with fixed-size loops for 1, 2 and 3 free directions, instead of
   two general matrix products per vertex pair.
2. Find the storage place once per vertex pair instead of once per number.
3. Use the symmetry of diagonal blocks. Remove the temporary allocations inside
   the element loop.

**Done when:** a new `scripts/hessian-check.py` shows the assembled matrix equal
to the old one to 1e-13 relative on the benchmark set, `threaded-hessian.cmake`
passes, and `HESS_FILL` on plugr is at least 2x shorter.

### Task 26: Reuse the matrix pattern

**Class:** identical to Task 25.

Between Newton steps on an unchanged mesh, keep the row lengths, the place of
every element block and the elimination order, and refill only the numbers.
Invalidate on a change of `top_timestamp`, the constraint set of any vertex,
the number of free directions, the active quantities or the solver choice.
`EVOLVER_HESS_REUSE=off|on|check`.

**Done when:** `check` mode passes `solve` on the benchmark set and on a run in
which vertices reach and leave one-sided constraints. Run
`gate.ps1 -Level phase` and record phase G.

## Phase H: threads

The October plan has the detailed design for these cards. Extract the named
October card as well, with
`task-brief.ps1 -Task <n> -Plan planning/engine/archive/2026-10-25-engine-performance-plan.md -Workspace .sdd/engine-overhaul/october`.
Where the two differ, this plan wins. The mesh cache, tapes, their parameter
values and the matrix pattern are all prepared on the main thread before a
launch and only read by workers.

### Task 27: Thread pool

**October card 6.** Replace the thread launch code with a pool and a barrier
that spins briefly and then sleeps. Keep the present partition. Keep the worker
error handling that the fix-ledger relay added (`worker_error`,
`report_worker_error` in `tmain.c`); October card 11 is covered by it.

**Done when:** at each thread count the output equals the output before this
card, 200 repeated short runs at p8 finish without a hang, and
`thread-error-check.py` passes.

### Task 28: Fixed work bands and fixed-order sums

**October cards 7, 8 and 12.** Divide elements into bands from the mesh alone,
sum within each band, then add the bands in a fixed order. One thread uses the
same order, so every thread count gives the same digits.
`EVOLVER_LEGACY_ORDER=1` keeps the old order.

**Class:** roundoff against the baseline, identical between thread counts.

**Done when:** `determinism.ps1` passes for the value passes at p1, 2, 3, 4, 8
and 16, and p1 is at most 3% slower than before.

### Task 29: Quantity gradients

**October card 9.** Band owners write shared vertices without locks.

**Done when:** `determinism.ps1` passes for `g` on models that use quantities,
and plugr scales at least 2x at p8.

### Task 30: Hessian assembly

**October card 10**, applied to the block assembly of Tasks 25 and 26. With a
known pattern each band writes to its own places, and shared blocks are added in
band order.

**Done when:** `determinism.ps1` passes for `hessian`, `hessian_seek` and
`solve`, and `threaded-hessian.cmake` passes.

### Task 31: Remaining loops

**October cards 13, 14 and 15.** Per-vertex loops (projection, moving, saving
and restoring), the reductions of an iteration, body content, edge loops and
the built-in energies. Take them in the order the profile gives and stop below
3% of cube7 at p8.

**Done when:** `determinism.ps1` passes for all models and cube7 at p8 is
measured against its target.

### Task 32: Thread profile and phase check

**October card 16.**

1. Profile every benchmark model at p1, 2, 4, 8 and 16. Set a size limit below
   which a pass runs on one thread, so that small models are never slower with
   more threads.
2. Recheck the refusal of fluid stability in threaded sessions (D-170) with its
   own fixture and report the result. Do not lift it here.
3. Run `gate.ps1 -Level phase -Class roundoff`, update the benchmark table, and
   write the recommended default thread count for the user to decide. Sweeps
   that already run many engines stay at `-p1`.

## Phase I: finish

### Task 33: Documentation and launch settings

1. Update `CLAUDE.md` and `src/AGENTS.md` (new files, switches, which check to
   run for which file), `AGENTS.md` (new check scripts), `doc/` for `solve` and
   its variables, `gui/README.md`, and the MCP research guide.
2. Follow October card 28 for the plumbing of a thread setting in GUI and MCP
   launches, but leave the visible default as it is. Put the proposed default
   and its measurements in the handoff under "Needs the user".
3. Note in `packaging/windows/` documentation that the recorded hashes are out
   of date. Do not build a package.

### Task 34: Independent review and final record

1. In a fresh session, review `git diff <base>...HEAD` for `src/` one phase at
   a time, looking for stale caches, missed invalidation, error paths that
   `longjmp` past cleanup, and thread races. Fix defects with a failing check
   first.
2. Rebuild everything from clean trees, run `gate.ps1 -Level phase`, the
   protocol tests, the fluid gates and the affected GUI routes, and copy all
   executables to `bin/`.
3. Write `planning/engine/validation/engine-overhaul/summary.md`: the baseline
   and final time of every benchmark model, time to a converged shape with `g`
   and `solve`, thread scaling, accuracy results, missed targets and known
   limits.
4. Move the October plan and prompts to `planning/engine/archive/`, fix their
   links (`planning/gui/gui-latency-audit.md`, `tools/development/layout.ps1`),
   mark this plan done, and set `STATUS: DONE`. The merge into `main` is the
   user's decision.
