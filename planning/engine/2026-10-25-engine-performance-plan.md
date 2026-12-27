# Engine performance: deterministic threading and a modern sparse solver

Status: superseded by [2026-12-25-engine-overhaul-plan.md](2026-12-25-engine-overhaul-plan.md).
Kept until its Task 34, because the thread cards there cite this text.

Prepared 2026-10-25 on branch `mcp-research` at `a48a1385`. The investigation
read the engine source and ran short timings with
`build-native/bin/evolver.exe`. It changed no source file. This plan covers the
shared engine in `src/`, which builds both the CLI (`evolver`) and the GUI's
`evolver-engine`. GUI and MCP changes are limited to the last phase.

The plan has three goals:

1. **CPU scaling.** Make results independent of the thread count. Replace the
   spin waits and the hot locks. Thread the loops of an iteration that still
   run serially. The target is 3-6x on large meshes, not 32x.
2. **Modern sparse solver.** Add a supernodal or multifrontal, threaded,
   BLAS-3 factorization for `hessian`, `saddle`, `eigenprobe`, `ritz` and the
   other Hessian commands. It must report inertia, including zero pivots,
   because `saddle` and `eigenprobe` count negative eigenvalues. MUMPS, PARDISO
   and HSL MA57/MA97 report inertia. CHOLMOD Cholesky alone does not.
3. **Short wins** found during the investigation (Phase Q).

The cards are written for a small-context implementer (GPT-6.1 Sol at medium
effort, or Claude) and follow [the execution prompts](engine-perf-prompts.md).
Each card gives the interfaces, rules, anchors, tests and checks. Code is given
only for small pure-logic parts where an error would be subtle.

## How to run this plan

- Extract a brief (always pass `-Plan`, because the script's default plan
  selection is for another plan):
  `scripts/sdd/task-brief.ps1 -Task N -Plan planning/engine/2026-10-25-engine-performance-plan.md -Workspace .sdd/engine-perf`.
- Engine cards use the implementer prompt. Spike and measurement cards (marked
  **Measure**) produce evidence and a report, and commit only scripts and
  evidence. Task 30 uses the reviewer prompt.
- A card that needs a user decision (section 3, PD-0 to PD-8) stops with
  NEEDS_CONTEXT until the user answers in chat. Never infer approval.
- Controller reading: sections 1-4, Global Constraints and the current card.
- Phases T (threading) and S (solver) touch mostly different files and may run
  in parallel sessions after Phase P. Merge by task number. The shared files
  are `src/extern.h`, `src/variable.c`, `src/proto.h` and `src/CMakeLists.txt`;
  resolve conflicts there by keeping both additions.

Controller prompt (paste into a fresh session):

```text
Continue the engine performance plan using
planning/engine/2026-10-25-engine-performance-plan.md (sections 1-4, Global
Constraints and the current card) and planning/engine/engine-perf-prompts.md
(execution contract, implementer, measure and reviewer prompts). No subagents.
Setup: git status; read the last 30 lines of .sdd/engine-perf/progress.md.
Run the first open card in numeric order whose dependencies and user decisions
are satisfied. Never widen a tolerance, never change a recorded baseline
without the card that says so, and never install software yourself.
```

## 1. Findings

What I checked: the code at the cited lines (they refer to `a48a1385`; search
for the quoted anchors if they moved), decision D-212 and its evidence in
`planning/gui/validation/engine-threads/`, D-175, and the timings in 1.3.

### 1.1 The thread runtime today

- Workers are created at startup for `-p N` with N >= 2 (D-212; `-p1` runs the
  serial code). Windows uses Events, `InterlockedDecrement` and
  `CRITICAL_SECTION` with spin count 4000 (`src/tmain.c:340-390`, worker loop
  `winthread_worker` at `:1000-1020`). POSIX uses one mutex and two condition
  variables (`pthread_worker`, `:1030-1075`). `thread_launch` exists twice,
  once per API (`:1340-1460`).
- One launch runs one task (`TH_*` in `src/extern.h:2043-2051`) through
  `task_caller` (`src/tmain.c:921`). Nine tasks exist: projection (two),
  classic facet energy, classic facet forces, quantity values, quantity
  gradients, the deferred-gradient fix, quantity Hessians, vertex moves.
- Partition (`thread_stage_setup`, `src/tmain.c:1135`): vertices are sorted on
  x (ties on y, z) and cut into `nprocs*2` equal bands; band size is
  `pcount/(nprocs*max_thread_stages)+1`. An element goes to the lower of the two
  adjacent bands that hold all its vertices, or to a "big" list run by proc 0
  after all others (`thread_element_band`, `:1112`). Band membership is stored
  as **user-visible element attributes** (`v_partition_coord`,
  `v_partition_stage`, `v_partition_proc`, and the edge and facet pairs).
- Loop macro `THREAD_FOR_ALL_NEW` (`src/extern.h:2313-2400`, two copies): proc
  p processes its two stages in turn and **spin-waits** with an empty `while`
  on `thread_stages[nextproc].stage` before each stage, and on every proc
  before the big stage. `thread_next_element` (`src/tmain.c:1482`) has the
  same spin waits but is used only under `OLDTHNEXT`, which nothing defines.
- Hot locks: `new_vgrad` takes `LOCK_WEB` for every new volume-gradient record
  (`src/fixvol.c:1474-1496`); on Windows `LOCK_WEB` is one global critical
  section. `ENTER_MEM_MUTEX` is a **kernel mutex** waited on with
  `MsgWaitForMultipleObjects` (`src/extern.h:1994`) in every
  `list_calloc`, `list_realloc` and `list_free` (`src/utility.c:410-640`), so
  `temp_calloc` from a worker costs a kernel transition. `M_LOCK` is empty
  under `THREADS` (`src/include.h:636`).
- Errors: `kb_error` always ends in `longjmp(jumpbuf[subshell_depth],1)`
  (`src/userio.c:1063-1072`). From a worker thread this jumps onto the main
  thread's stack frame: undefined behavior, in practice a crash or a hung
  barrier. `multi_calc_quants`, `m_calc_quant_grads` and `m_calc_quant_hess`
  set `m_jumpbuf[me]`, but only the interrupt catcher uses it. Every other
  task has no trap. Example trigger: error 1263, "Square root of negative
  number" (`src/evaltree.c:1590-1603`), in a quantity integrand.

### 1.2 Why results depend on the thread count

D-212 measured a spread of about 5e-15 relative across `-p 2..32`. D-175
recorded about 1e-8 relative on `fe/column.fe` in the threaded quantity path.
The causes:

1. **Per-thread partial sums.** `data->total_energy` and `data->total_area`
   (`src/filml.c:102-130`), `proc_total_area[GET_THREAD_ID]` (`filmq.c:520`,
   `:694`, `lagrange.c:60`, `:275`, `method1.c:183`, `:309`, `method2.c:84`,
   `metric.c:723`) and `mi->procvalue[me]`, `mi->procabstotal[me]`
   (`src/quantity.c:1171`, `:1188`, `:1695`) are summed in proc order
   (`src/quantity.c:1296-1306`, `:1900-1909`, `:2286-2294`;
   `src/tmain.c:1376-1383`, `:1452-1459`). The partial sum a thread holds
   depends on which elements it got, so the result depends on P. The
   `procvalue` arrays also put every thread's accumulator on one cache line.
2. **Different algorithms.** The serial path adds energies with
   `binary_tree_add` (`src/storage.c:1990`), the threaded path with `+=`.
3. **P-dependent partition.** The band size divides by `nprocs`, so band
   membership, and with it the order in which each vertex receives its force
   contributions, changes with P.
4. **Owner-computes gradients.** `m_calc_quant_grads` writes a force directly
   when the vertex's owner (`v_procnum`, assigned by sorted vertex position
   into `nprocs` bins in `make_el_list`, `src/quantity.c:1076-1085`) is the
   running proc, and otherwise pushes it on a per-proc list applied later by
   `m_fix_grads` (`:1716-1740`, `:1765`). Both the ownership and the list
   order depend on P.
5. **Hessian assembly.** Each proc fills its own hash table; `m_fix_hess`
   merges them in proc order (`src/quantity.c:3008`).

The user's first request, "give each thread its own partial sums and add them
in a fixed order", must be read as **per fixed work block**, not per thread:
partial sums per thread are what the code does today, and they are the cause.
This plan uses fixed work blocks (bands) whose number and content depend only
on the mesh. Any thread may process a band; the band's sums are combined in
band order.

### 1.3 Where the time goes (measured)

7950X3D, 16 cores in two CCDs, 32 threads, `build-native` (TDM-GCC 10.3,
Release), classic energies, wall time of the whole process:

| Case (`fe/cube.fe`) | Serial | `-p8` |
|---|---|---|
| `r 6; g 5` | 1.30 s | 0.98 s |
| `r 7; g 5` (about 65,500 vertices, 196,609 Hessian rows) | 7.53 s | 5.71 s |
| `r 7` only (refine) | 0.49 s | - |
| `r 7; g 5; hessian` | 13.33 s | - |
| `r 7; g 5; eigenprobe 0` | 11.90 s | - |

So one serial iteration at r 7 costs about 1.4 s, and `-p8` gains only 1.3x.
One `hessian` or `eigenprobe` factorization costs about 4.5-5.8 s, three to
four iterations. D-212 measured `-q` on cube r 6, `g 40`: serial 10.3 s, `-p4`
4.7 s, `-p8` 4.2 s, `-p16` 4.6 s. Its stack samples at `-p6` put 84% of the
main thread inside `thread_launch` and the rest in serial `volume_restore`,
`convert_forms_to_vectors`, `restore_coords` and `calc_leftside`. The flat
curve past 6-8 threads has three likely causes: the spin waits and the serial
big-element stage, the memory-bound element loops, and the cross-CCD cost of
the barrier. Task 3 measures which one dominates.

### 1.4 Serial loops still inside an iteration

`iterate()` (`src/iterate.c:24-250`) calls, besides the threaded tasks:
`save_coords`/`restore_coords`/`unsave_coords` (`:775`, `:870`, `:976`),
`convert_forms_to_vectors` (`:1669`), `calc_all_grads` (`:316`),
`calc_content` (`src/calcforc.c:599`, `:736`), `calc_pressure` (`:813`),
`calc_leftside`/`local_calc_leftside` (`src/fixvol.c:557`, `:676`),
`calc_lagrange` (`:730`), `lagrange_adjust` (`:916`), `volume_restore` and
`local_volume_restore` (`:1117`, `:1194`), `vgrad_init` (`:1355`), the
conjugate-gradient sums and directions (`src/iterate.c:1288-1435`), and the
`FOR_ALL_EDGES` boundary and triple-line loops in `local_calc_energy` and
`local_calc_force` (`src/calcforc.c:174-186`, `:340-352`). Most are per-vertex
loops with no writes to other vertices; `calc_leftside`, `calc_content` and
the CG sums are reductions.

### 1.5 The sparse solver today

- A function-pointer table (`src/extern.h:1636-1665`):
  `sp_AIJ_setup_func`, `sp_constraint_setup_func`, `sp_ordering_func`,
  `sp_factor_func`, `sp_solve_func`, `sp_solve_multi_func`, `sp_CHinvC_func`,
  `sp_hess_project_setup_func`, `sp_mul_func`. `change_hessian_functions`
  (`src/evalmore.c:5617`) switches sets. `sp_kernel_func` is declared but never
  assigned.
- Default: `MINDEG_FACTORING`, `xmd_factor` (`src/mindeg.c:2003`), Brakke's
  own minimum-degree LDLᵀ with region and supernode bookkeeping, plain C inner
  loops, no BLAS (`BLAS` is never defined), no threads. YSMP (`ysmp`) and METIS
  ordering (`metis_factor`, only when METIS is found; the native Windows build
  has no METIS) are alternatives.
- Storage (`struct linsys`, `src/extern.h:1471`): upper triangle in 1-based
  CSR (`A_OFF` is 1, `src/extern.h:1415-1420`), each row starting at its
  diagonal. With `augmented_hessian_mode`, the constraint rows are appended
  with zero diagonals (a KKT matrix, `bk_constraint_setup`,
  `src/bk.c:355-400`).
- Shift: the factor works on A - λM, with M the metric (`Met`, linear or star
  metric) or the identity (`src/mindeg.c:1434-1449`).
- Pivots: with `BK_flag` off (the default) every pivot is 1×1; a pivot with
  `|d| <= hessian_epsilon * rowmag[row]` is a zero pivot and its row is
  dropped (`src/mindeg.c:1556-1566`). With `bunch_kaufman` on, 2×2 pivots are
  allowed. Inertia is counted per pivot (`S->pos`, `S->neg`, `S->zero`), and
  `S->degencon` counts zero pivots in constraint rows. `xmd_factor` copies the
  counts to `eigen_pos`, `eigen_neg`, `eigen_zero` (`:2088-2090`), which the
  read-only variables `eigenpos`, `eigenneg`, `eigenzero` return
  (`src/evalmore.c:5147-5151`).
- Constraints: `BK_hess_project_setup` (`src/bk.c:604-720`) either adjusts the
  KKT inertia (`neg -= CN-degencon`, `pos -= CN-degencon`,
  `zero -= degencon`) or builds `C^T H^-1 C` and subtracts its index
  (Haynsworth). `sp_factor` (`src/bk.c:1904`) adds low-rank updates.
- Consumers: `hessian`, `hessian_seek`, `hessian_menu` (whose factor print at
  `src/hessian.c:1131-1147` reads mindeg's `LIA`/`psize`), `saddle`
  (`hessian_saddle`, `src/hessian.c:600`, through `lowest_eigenpair`,
  `src/bk.c:746`), `eigenprobe` (`src/hessian2.c:802`), `lanczos`, `ritz`
  (`:1328`), and the fluid stability and critical-fill tools that run these
  commands.

### 1.6 The contract a new solver must keep

1. Factor A - λM for any λ, with M the identity or `Met`.
2. Report `pos`, `neg`, `zero` and `degencon` with the zero-pivot rule of
   1.5, so that `eigenneg` and `Eigencounts` keep their meaning, including on
   the zero modes (rigid motions) that many models have.
3. Solve one or many right-hand sides; a zero pivot contributes no component
   (the minimum-norm convention of mindeg's dropped rows).
4. Work in both constraint modes (augmented and projected).
5. Free its storage in `free_system` (`src/bk.c:124`) and after a recoverable
   error.
6. Give the same result every run for the same input and settings.

### 1.7 Candidate libraries

| Library | Method | Inertia and zero pivots | License and build |
|---|---|---|---|
| MUMPS 5.x | multifrontal, threshold pivoting with 2×2 pivots, METIS/AMD ordering, OpenMP tree parallelism plus BLAS-3 | negative pivots `INFOG(12)`; null-pivot detection `ICNTL(24)` with `INFOG(28)` and `PIVNUL_LIST`; null-space basis `ICNTL(25)`; Schur complement `ICNTL(19)` | CeCILL-C (LGPL-like; redistributable with notices). Fortran 90 with a C interface; builds with gfortran. Needs BLAS/LAPACK (OpenBLAS) and METIS |
| PARDISO in oneMKL | supernodal, OpenMP, Bunch-Kaufman | positive and negative counts in `iparm[21]`, `iparm[22]` (mtype -2); no zero count; small pivots are **perturbed** (`iparm[9]`, count in `iparm[13]`) | Intel Simplified Software License (redistributable). Supported with MSVC/Intel compilers; MinGW works only through the `mkl_rt` C entry points. Redistributable DLLs are large (well over 100 MB) |
| HSL MA57, MA97 | multifrontal; MA97 is threaded | report negative eigenvalues and rank | HSL license: free for academic use; redistribution in an installer needs a license |
| SPRAL SSIDS | MA97's successor, threaded | `num_neg` and `matrix_rank` | BSD-3; Fortran and C++ with OpenMP; no known Windows MinGW build |
| CHOLMOD | supernodal LLᵀ | none for indefinite matrices; simplicial LDLᵀ has no pivoting | LGPL; not enough, as stated |

Recommendation (decision PD-3 confirms it after the spike, Task 22): **MUMPS**
as the default backend. Its null-pivot detection matches the zero-pivot rule
of 1.5 and gives `degencon` from `PIVNUL_LIST`. Its inertia does not depend on
pivot perturbation. It is redistributable. The Qt kit's
`C:/Qt/Tools/mingw1310_64/bin/gfortran.exe` (GCC 13.1) exists on this machine,
so it can be built without a new toolchain. Measure PARDISO in the same spike as
the speed reference. Its perturbed pivots turn a zero mode into a ±1 in the
inertia, which is exactly the count `saddle` and stability work depend on.
Treat HSL as "bring your own license" only.

The solver is loaded at run time as a plug-in DLL behind a small C ABI (Task
20). The engine stays a TDM-GCC build, the plug-in builds with the toolchain
its library needs, and an engine without the plug-in behaves exactly as today.

## 2. Targets and gates

- **Determinism.** For every model in the determinism matrix (Task 2), the
  printed energy, quantity values, body volumes and pressures, and every vertex
  coordinate at `%.17g` are byte-identical for `-p 1, 2, 3, 4, 6, 8, 12, 16,
  32`, and across three repeats of each.
- **Scaling.** On `cube7` and `cube7q` (Task 2), iteration wall time at the
  best of `-p 8/16` is at least 3x faster than today's serial time, measured by
  the `ITERATE` phase timer. Stretch goal: 6x. A miss is reported with the
  phase profile, not hidden.
- **Solver.** On the gate matrices (Task 19), the backend gives the same `neg`
  and `zero` counts as mindeg (with `bunch_kaufman` off and on), relative
  residual at most 1e-10, and factor plus solve at least 5x faster than
  `xmd_factor` at 196,609 rows with 16 threads.
- **Physics.** The fluid gates (`--verify-fluid-core`, `-physics`,
  `-multiphase`, `-results`, `-templates`) and the research replays keep their
  recorded tolerances. Changing the summation order changes results only at
  roundoff (about 1e-15 relative); a gate that fails on roundoff is reported as
  roundoff-sensitive with evidence, as D-212 did for fluid-vanes ZV3 W2.

Size estimate (planning aid, not a measurement): Phase P 2-3 days, Phase Q
1-2 days, Phase T 2-3 weeks, Phase S 2-3 weeks (half of it the spike and the
plug-in build), Phase G 3-5 days.

## 3. User decisions

- **PD-0 Branch.** Recommended: branch `engine-perf` from `main`. The
  alternative is `mcp-research`, if the research campaign must use the faster
  engine before `mcp-research` merges. The two branches share only
  `gui/mcp/headlessworkspace.cpp` (its `-p1`), which Task 28 changes.
- **PD-1 Canonical order for every thread count.** Recommended: the banded
  order runs for every P, including `-p1` and no `-p`. Then the GUI (`-p1`
  today) and the CLI agree at 17 digits at any thread setting. The cost is one
  roundoff-level change of every serial result. Literal baselines are
  re-recorded once (Task 12), as D-212 did. The old serial order stays
  available through `EVOLVER_LEGACY_ORDER=1` for comparisons during the
  transition. Alternative: keep the legacy serial order for P = 1, make only
  P >= 2 identical to each other, and keep the GUI at `-p1` with no speedup.
- **PD-2 Solver threads.** Recommended: the solver's thread count is its own
  setting (`-S` option suffix, Task 25), independent of `-p`. Its default is a
  fixed 8, so that results do not depend on the machine. The spike (Task 22)
  measures whether the backend is bitwise reproducible across its own thread
  counts. If it is, the default may follow `-p`.
- **PD-3 Backend.** After Task 22: MUMPS (recommended), PARDISO, or another.
- **PD-4 Selection.** Recommended: a startup option `-S<name>[:threads]`
  (Task 25) plus a GUI and MCP launch setting. A runtime toggle needs a new
  parser token and GUI catalog rows; leave it for later.
- **PD-5 Default solver.** After Task 27: make the plug-in the default when it
  is present, or keep mindeg as the default and the plug-in as an option.
  Recommended: plug-in default for the GUI and MCP launch, mindeg default for
  the plain CLI until one release has passed.
- **PD-6 GUI and MCP thread default.** After Task 16: the GUI and MCP launch
  with `-p N`. Recommended N = 8, which avoids the second CCD on this machine,
  with a preference to change it. Also decide whether D-170's refusal of fluid
  stability in threaded sessions is lifted (Task 28 re-runs its fixture).
- **PD-7 Downloads and installs.** The user downloads or installs third-party
  sources and binaries (MUMPS, METIS, OpenBLAS, oneMKL). Cards give the pinned
  versions and SHA-256 checks; they never install anything.
- **PD-8 Link-time optimization.** Accept LTO in the release engine only if
  Task 5 shows a gain of at least 3% with byte-identical results.

## 4. Order of work

```text
Phase P  1 perfstat -> 2 scripts -> 3 baseline
Phase Q  4 mem mutex, 5 LTO (after 3; independent of T and S)
Phase T  6 runtime -> 7 bands -> 8 block sums -> 9 gradients -> 10 Hessian
         assembly -> 11 worker errors -> 12 canonical P=1 (PD-1)
         -> 13 vertex loops -> 14 reductions -> 15 content and edges
         -> 16 profile pass and phase report (PD-6)
Phase S  17 factor dump -> 18 adapter and ABI -> 19 gate matrices
         -> 20 plug-in loader -> 21 dense reference plug-in
         -> 22 spike (PD-2, PD-3, PD-7) -> 23 production plug-in
         -> 24 symbolic reuse -> 25 selection and state -> 26 consumers
         -> 27 solver gates (PD-5)
Phase G  28 GUI and MCP defaults (PD-6) -> 29 docs and packaging
         -> 30 independent review and final batch
```

Phase S may start after Task 3, in parallel with Phase T. Task 22 needs PD-7.

## Global Constraints

**Scope and branch.**

- Work on the branch chosen in PD-0. One card per session. One commit per
  card, with the card's commit message. Never push, merge, publish, install or
  uninstall. Third-party downloads and installs belong to the user (PD-7).
- Do only what the card says. Do not refactor, reformat or rename outside it.
  If the card is wrong about an interface, stop and report NEEDS_CONTEXT with
  the path, the symbol and the diagnostic. Do not redesign an accepted decision
  (D-nnn) or a PD answer.
- Never edit `.mcp.json`, client MCP configuration or Automation preferences.

**Reading limits.**

- Read only the card's listed files, in batches of at most 600 lines. Never
  read a file in `src/` whole. Find the place with `rg -n '<anchor>' <file>`
  and read about 80 lines around it. Never read `src/ytab.c` or `src/lexyy.c`
  except at an anchor.
- Line numbers refer to `a48a1385` and may have moved. Search for the anchor.
- Keep tool output small: build logs go to a file; show the errors and the
  last 40 lines; keep the exit code before filtering.

**Engine rules** (`src/AGENTS.md`).

- Every `.c` file includes `include.h` first; a file that needs a newer
  Windows API defines `_WIN32_WINNT` before it, as `src/bridge.c:4` does.
  Shared declarations go in `src/extern.h`, definitions in `src/variable.c`,
  prototypes in `src/proto.h`. Use the `ARGS`/`ARGSn` patterns of the file you
  edit. A new `.c` file is listed by hand in `src/CMakeLists.txt` (the engine
  target reuses the CLI source list).
- Use `REAL`, `outstring`/`erroutstring`, `kb_error` with a new error number
  (pick one not found by `rg -n 'kb_error\(NNNN'`), `temp_calloc` for command
  scratch, `mycalloc`/`myfree` for persistent storage.
- Atomics use the GCC builtins `__atomic_load_n`, `__atomic_store_n`,
  `__atomic_fetch_add`, `__atomic_sub_fetch` (available in TDM-GCC 10.3 and
  in GCC on Linux). Do not use C11 `<stdatomic.h>`.
- Both thread APIs must build: `WINTHREADS` (native Windows) and `PTHREADS`
  (Linux, macOS, Cygwin). A threading card ends with the WSL build check below.
- No compiler flag may change floating-point results: no `-ffast-math`, no
  `-march`, no FMA contraction (`-ffp-contract=off` is explicit from Task 5).
- Protocol v1 is frozen. A new state value or field is optional and additive,
  published only at the owner boundary, and documented in
  `planning/gui/protocol.md` and `gui/protocol/schema.json`.
- The engine is the numerical authority (D-003). Numbers in evidence come from
  engine output, never from hand typing.

**Determinism rules (Phase T).**

- Results may depend on the mesh, the command history and the settings, never
  on the thread count, the thread scheduling or the machine.
- A sum over elements is accumulated per band, in the band's element order,
  in thread-private storage; the band values are combined by the main thread in
  band order (Task 8). A write to shared vertex data either happens in a
  conflict-free color phase (Task 7) or goes through the band owner and
  deferred lists (Task 9).
- Engine-private partition data never becomes an element attribute.
- Every card from Task 7 on runs the determinism script; a card may not commit
  with a determinism FAIL that the card does not explain as expected (Tasks 7
  to 11 explain the parts that later cards fix).

**Builds (PowerShell, repository root).**

```powershell
$env:PATH = "C:/TDM-GCC-64/bin;$env:PATH"
cmake -S . -B build-native -G 'MinGW Makefiles' '-DCMAKE_POLICY_VERSION_MINIMUM=3.5' '-DCMAKE_BUILD_TYPE=Release' '-DEVOLVER_HEADLESS=ON' '-DEVOLVER_BUILD_ENGINE=ON' '-DEVOLVER_BUILD_GUI=OFF' "-DEVOLVER_OUTPUT_DIRECTORY=$PWD/build-native/bin"
cmake --build build-native --parallel 4 *> build-native/build.log; $LASTEXITCODE
$env:EVOLVERPATH = "$PWD/fe;$PWD/doc"
cmake "-DEVOLVER_EXECUTABLE=$PWD/build-native/bin/evolver.exe" -P scripts/smoke.cmake
```

The existing `build-native` cache already sets `EVOLVER_OUTPUT_DIRECTORY` to
`build-native/bin`. Without it, a fresh cache writes to `bin/`, which other
tools read. `planning/gui/validation/24-numerical.py` reads `bin/evolver.exe`
and `bin/evolver-engine.exe`. Before running it, copy the two
`build-native/bin` executables there and say so in the report.
`gui/protocol/test_real_engine.py` takes the engine path as its first
argument.

WSL check (threading and build-system cards):

```powershell
wsl -d Ubuntu -- bash -lc 'cd "$(wslpath "C:/Users/Henry/Documents/evolver")" && cmake -S . -B build-wsl -DCMAKE_POLICY_VERSION_MINIMUM=3.5 -DCMAKE_BUILD_TYPE=Release -DEVOLVER_HEADLESS=ON -DEVOLVER_OUTPUT_DIRECTORY=$PWD/build-wsl/bin > build-wsl.log 2>&1 && cmake --build build-wsl --parallel 4 >> build-wsl.log 2>&1; echo exit $?'
```

If WSL or its packages are missing, mark the check NOT RUN and say so. Never
install packages yourself. To check threads in WSL, run the `cube5` row at
`-p1` and `-p4` with `build-wsl/bin/evolver` and compare the two WSL outputs.
Do not compare Linux numbers with Windows numbers: the C math libraries
differ.

GUI build (Task 28 only): the "Pinned Windows kit" commands in `gui/README.md`.

**Checks (light by default).**

- Every engine card: build, smoke check, and its named model runs.
- From Task 7: `scripts/perf/determinism.ps1` on the quick matrix while
  iterating, and on the full matrix before the commit.
- Bridge or state changes:
  `py -3 gui/protocol/test_real_engine.py build-native/bin/evolver-engine.exe`,
  and `py -3 planning/gui/validation/24-numerical.py` (after the copy above).
- Real-window GUI routes run only when a card names them, off the desktop
  (`-qwindowgeometry 1400x900+-4000+-4000`). Never use the offscreen or
  minimal Qt platform. The full regression batch, numerics and packaging run
  once, in Task 30.

**Reporting.** Status words: DONE, DONE_WITH_CONCERNS, NEEDS_CONTEXT,
BLOCKED. Report path: `.sdd/engine-perf/task-N-report.md`. A check that was not
run is NOT RUN, never PASS. Compact evidence goes to
`planning/perf/validation/task-N/checks.txt` (plus any CSV the card names).
Raw logs stay in `build-native/` or `.sdd/engine-perf/`.

## Phase P: measurement

### Task 1: Engine phase timer (`EVOLVER_PERF`)

**Engine.** Tier B. Size: 1 new file plus about 40 call-site lines. Depends:
none.

Read: `src/tmain.c` around `parse command line options` (lines 200-300) and
`my_exit` (`rg -n 'void my_exit' src/`); `src/iterate.c:24-60`;
`src/calcforc.c:69-80`, `:254-280`; `src/quantity.c` at `void calc_quants`,
`void calc_quant_grads`, `void calc_quant_hess` (`rg -n`); `src/fixvol.c` at
`void calc_leftside`, `void volume_restore`; `src/bk.c:1904-1925`;
`src/hessian.c` at `void hessian_fill`; `src/tmain.c` at the two
`void thread_launch`; `src/CMakeLists.txt` (the source list).

Do:

1. New `src/perfstat.c` with:
   - `void perf_init(void)`: if the environment variable `EVOLVER_PERF` is set
     and not empty, enable timing and remember the path; register
     `perf_report` with `atexit`. Called once in `main` after option parsing.
   - `void perf_begin(int phase)`, `void perf_end(int phase)`: when disabled,
     return after one test of a global `perf_enabled`. When enabled, add the
     elapsed wall time between the matching calls to `perf_seconds[phase]` and
     count `perf_calls[phase]`. Times are inclusive; nesting different phases
     is allowed; nesting the same phase is not (keep a per-phase start time).
     Only the main thread calls these.
   - `void perf_count(int counter, long n)`: adds to `perf_counters[counter]`.
   - `void perf_report(void)`: writes one line per phase,
     `phase <name> seconds <%.6f> calls <n>`, then one line per counter,
     `counter <name> <n>`, to the file (append), then a line `end`.
   - Clock: `QueryPerformanceCounter`/`QueryPerformanceFrequency` on `WIN32`,
     `clock_gettime(CLOCK_MONOTONIC)` otherwise.
2. Phases (an `enum` in `src/extern.h`, names in a table in `perfstat.c`):
   `ITERATE`, `ENERGY`, `FORCE`, `QUANT_VALUE`, `QUANT_GRAD`, `QUANT_HESS`,
   `PROJECT`, `VOLFIX` (leftside, Lagrange, adjust, restore), `SAVE_RESTORE`,
   `CONVERT`, `MOVE`, `CONTENT`, `HESS_FILL`, `HESS_FACTOR`, `HESS_SOLVE`,
   `THREAD_LAUNCH` (main thread from launch to completion), `PARTITION`.
   Counters: `THREAD_LAUNCHES`, `MEM_MUTEX` (entries to `ENTER_MEM_MUTEX`
   while workers exist), `WEB_LOCKS` (copy the existing `web_locks` and
   `web_unlocks` at report time), `BIG_ELEMENTS` (the big-list size at the last
   partition).
3. Wrap the matching functions at their single entry and exit. A function with
   several `return`s gets the `perf_end` before each return. Do not wrap code
   that can `kb_error` between begin and end without also ending in the error
   path: instead call `perf_abort_all()` (ends every open phase) from the
   recoverable-error path in `kb_error`, next to `graph_callbacks_unwind()`.
4. The timer must not change any computed value or any output when
   `EVOLVER_PERF` is unset.

Tests: run `fe/cube.fe` with `r 5; g 10` with and without `EVOLVER_PERF`;
the transcripts are byte-identical; the report has every phase line and
`ITERATE calls 10`. Run with `-p4` once to show `THREAD_LAUNCH` and
`THREAD_LAUNCHES`.

Checks: build, smoke, WSL check.

Commit: `feat(engine): add EVOLVER_PERF phase timer`

### Task 2: Benchmark and determinism scripts

**Measure.** Tier A. Size: 2 PowerShell scripts, 1 CSV, about 12 command
files. Depends: 1.

Read: `planning/gui/validation/24-numerical.py:90-100` (its `printf` report
lines); `scripts/smoke.cmake`; the headers of the listed `fe/*.fe` files only
when a command fails.

Do:

1. `scripts/perf/models.csv` with columns `name,datafile,options,setup,work,quick`.
   `setup` and `work` are command text with `;` separators. Rows (sizes
   measured 2026-10-25):

   | name | datafile | options | setup | work | quick |
   |---|---|---|---|---|---|
   | cube7 | fe/cube.fe | | `r 7` | `g 10` | no |
   | cube7q | fe/cube.fe | `-q` | `r 7` | `g 10` | no |
   | cube5 | fe/cube.fe | | `r 5` | `g 10; r; g 5` | yes |
   | mound6 | fe/mound.fe | | `r 6` | `g 20` | no |
   | mound4 | fe/mound.fe | | `r 4` | `g 20` | yes |
   | twointor5 | fe/twointor.fe | | `r 5` | `g 10` | yes |
   | catbody6 | fe/catbody.fe | | `r 6` | `g 10` | no |
   | column5 | fe/column.fe | `-q` | `r 5` | `g 20` | yes |
   | quad6 | fe/quad.fe | | `r 6` | `g 10` | no |
   | quad4 | fe/quad.fe | | `r 4` | `g 10` | yes |
   | grain2 | fe/100grain.fe | | `r 2` | `g 20` | yes |
   | knotty4 | fe/knotty.fe | | `r 4` | `g 20` | yes |
   | simplex3 | fe/simplex3.fe | | `r 3` | `g 10` | yes |
   | tankex5 | fe/tankex.fe | | `r 5` | `g 20` | no |

   If a setup fails, record the error and the change you made (for example
   one less refine) in the CSV comment line `# note:`.
2. `scripts/perf/determinism.ps1 [-Engine path] [-Threads 1,2,3,4,6,8,12,16,32] [-Quick] [-Repeats 1] [-Out dir]`:
   for each selected row and each P, write a command file with `setup`,
   `work`, then the three report commands of `24-numerical.py` with the prefix
   `PERF_` instead of `RELEASE_`, then `q` twice. Run
   `<engine> -x <options> -pP -f <file> <datafile>` with `EVOLVERPATH` set.
   Keep the `PERF_` lines, write them to `<out>/<name>-p<P>-r<k>.txt`, and
   compare SHA-256 values. Print one line per model:
   `PASS <name> <lines> lines, identical for p=...` or
   `FAIL <name>: p=<a> differs from p=1 at line <n>: <first 120 chars of both>`.
   Exit code 1 on any FAIL. `-p1` with the current engine runs the serial
   code; that is intended.
3. `scripts/perf/bench.ps1 [-Engine path] [-Threads ...] [-Models ...] [-Repeats 3] [-Out file.csv]`:
   same command files without the report lines, with `EVOLVER_PERF` set to a
   per-run file. Record `name,P,repeat,wall_s,iterate_s,energy_s,force_s,quant_value_s,quant_grad_s,volfix_s,project_s,thread_launch_s,hess_factor_s`
   and print the best of the repeats per (name, P) with the speedup over
   P = 1.
4. Both scripts default to `build-native/bin/evolver.exe` and accept the
   engine executable too (the engine runs the same command files without
   `--bridge`). Neither script changes files outside `-Out`.

Tests: `determinism.ps1 -Quick -Threads 1,2` runs to the end and reports per
model; `bench.ps1 -Models cube5 -Threads 1,2 -Repeats 1` writes a CSV.

Checks: script runs only. No engine change.

Commit: `test(perf): add engine benchmark and determinism scripts`

### Task 3: Baseline record

**Measure.** Tier A. Depends: 2.

Do:

1. Run `determinism.ps1` (full matrix, repeats 3) and `bench.ps1` (all models,
   threads 1, 2, 4, 6, 8, 12, 16, 32, repeats 3) on the current engine.
2. Add a Hessian line: `cube7` setup plus `g 5; hessian` and
   `g 5; eigenprobe 0`, and `column5` with `g 20; hessian`, each at `-p1`, with
   `EVOLVER_PERF`: record `HESS_FILL`, `HESS_FACTOR`, `HESS_SOLVE`.
3. Write `planning/perf/validation/baseline/summary.md`: CPU, build commit,
   the best-of-3 table, the phase share at P = 1 and P = 8 for `cube7` and
   `cube7q`, the determinism result per model (FAIL is expected today; give
   the largest relative difference you see), and the three largest serial
   phases. Commit the CSV files beside it.

Commit: `docs(perf): record engine performance baseline`

## Phase Q: short wins

### Task 4: Replace the kernel memory mutex on Windows

**Engine.** Tier A. Size: about 30 lines. Depends: 3.

**Status: DONE_WITH_CONCERNS, 2026-12-23, commit `679d0e55`.** The lock is
initialized by a load-time constructor in `src/variable.c`, because lists are
allocated before `main()` creates the other locks. With `cube.fe`, `r 4`,
`g 200`, 16 processes at once finish 8.17 runs/s instead of 2.32, and
8 processes 5.71 instead of 2.95. Output at 17 digits is unchanged on eight
samples, each with and without `-q`. Smoke, the threaded Hessian check and a
headless WSL build pass. Not run: `determinism.ps1 -Quick` (the script is not
in the repository) and the `cube7q` bench at P = 1, 8, 16.

Read: `src/extern.h:1965-2025` (the `WIN32` and `PTHREADS` mutex macros);
`src/tmain.c` at `CreateMutex` (`rg -n 'CreateMutex|mem_mutex' src/`);
`src/utility.c:400-640`.

Do:

1. On `WIN32`, make `mem_mutex` a `CRITICAL_SECTION` (initialized once at
   startup where the mutex is created today, spin count 1000). Define
   `ENTER_MEM_MUTEX` as `EnterCriticalSection(&mem_cs);` and
   `LEAVE_MEM_MUTEX` as `LeaveCriticalSection(&mem_cs);`. Keep the declaration
   style that avoids including `windows.h` everywhere (see
   `src/extern.h:2141-2148`).
2. Do not change `graphmutex`: its `MsgWaitForMultipleObjects` keeps the
   drawing thread's message pump alive.
3. The `PTHREADS` macros stay as they are.

Tests: `determinism.ps1 -Quick` gives the same per-model hashes as the Task 3
baseline at every P (this card does not change the order of any sum). Bench
`cube7q` at P = 1, 8, 16; record the change.

Checks: build, smoke, WSL check.

Commit: `perf(engine): use a critical section for the Windows memory lock`

### Task 5: Link-time optimization and explicit FP contraction

**Engine.** Tier A. Size: `src/CMakeLists.txt` only. Depends: 3. Decision:
PD-8.

Read: `src/CMakeLists.txt` (whole file is short); `CMakeLists.txt`.

Do:

1. Add `-ffp-contract=off` to the C flags of both targets for GCC and Clang
   (it is the current behavior on x86-64 without `-mfma`; this makes it
   explicit).
2. Add an option `EVOLVER_LTO` (default OFF). When ON and the compiler is GCC,
   add `-flto` to compile and link flags of `evolver` and `evolver-engine`.
3. Build twice (OFF, ON) in separate build directories (`build-native` and
   `build-native-lto`). Run `determinism.ps1 -Quick` with both engines and
   compare their hashes: they must be identical. Run `bench.ps1` for `cube7`,
   `cube7q`, `mound6` at P = 1 and 8 with both.
4. If the gain is under 3% or any hash differs, keep the option OFF, record the
   numbers and stop with DONE_WITH_CONCERNS. Otherwise ask the user (PD-8)
   before making it the default for Release.

Commit: `build(engine): add optional LTO and explicit fp-contract=off`

## Phase T: deterministic threading

### Task 6: Portable thread runtime with a spin-then-block barrier

**Engine.** Tier C. Size: 1 new file (about 250 lines) and the launch and
worker code in `src/tmain.c` replaced. Depends: 3.

Read: `src/tmain.c:30-70` (thread globals), `:330-440` (worker creation),
`:921-955` (`task_caller`), `:990-1080` (both workers), `:1330-1465` (both
`thread_launch`); `src/extern.h:2080-2170` (thread structures and macros).

Do:

1. New `src/thpool.c` (define `_WIN32_WINNT 0x0601` before `include.h`; list
   it in `src/CMakeLists.txt`) with one implementation for both APIs:
   - `th_mutex_t`/`th_cond_t`: `SRWLOCK` and `CONDITION_VARIABLE` on
     `WINTHREADS`; `pthread_mutex_t` and `pthread_cond_t` on `PTHREADS`.
   - `struct th_barrier` and `th_barrier_wait`, a central barrier that spins
     for a bounded time and then blocks:

     ```c
     struct th_barrier { volatile int count; volatile int generation;
                         int parties; th_mutex_t lock; th_cond_t cond; };

     void th_barrier_wait(struct th_barrier *b)
     { int gen = __atomic_load_n(&b->generation,__ATOMIC_ACQUIRE);
       int spins;
       if ( __atomic_sub_fetch(&b->count,1,__ATOMIC_ACQ_REL) == 0 )
       { __atomic_store_n(&b->count,b->parties,__ATOMIC_RELAXED);
         th_mutex_lock(&b->lock);
         __atomic_store_n(&b->generation,gen+1,__ATOMIC_RELEASE);
         th_cond_broadcast(&b->cond);
         th_mutex_unlock(&b->lock);
         return;
       }
       for ( spins = 0 ; spins < th_spin_limit ; spins++ )
       { if ( __atomic_load_n(&b->generation,__ATOMIC_ACQUIRE) != gen ) return;
         th_pause();   /* __builtin_ia32_pause() on x86, nothing elsewhere */
       }
       th_mutex_lock(&b->lock);
       while ( __atomic_load_n(&b->generation,__ATOMIC_ACQUIRE) == gen )
         th_cond_wait(&b->cond,&b->lock);
       th_mutex_unlock(&b->lock);
     }
     ```

     `th_spin_limit` is 20000 by default and 0 when the machine has one
     logical processor.
   - Pool: `th_pool_start(int nworkers)` creates the workers once, each with
     its `thread_data` (keep `thread_data_ptrs`, `worker_id`, TLS keys). A
     worker loops: wait on the `start` barrier, read the global task number,
     call `task_caller(task)`, wait on the `done` barrier. `thread_launch(task,
     type)` sets the task, waits on `start` and then on `done` as the extra
     party (barriers have `nworkers + 1` parties), then does the existing
     "cleanup and amalgamation" switch.
2. Replace both `thread_launch` versions, both worker functions and the event,
   critical-section and condition-variable setup in `src/tmain.c` with calls to
   the pool. Keep `threadflag`, `nprocs`, `procs_requested`, `MAXPROCS` and the
   `-p` parsing unchanged. Delete `thread_next_element`, the `OLDTHNEXT`
   blocks and the `THR_ALL`/`THREAD_FOR_ALL_*` macros that call it
   (`src/skeleton.h:437-456`); nothing uses them (check with
   `rg -n 'THREAD_FOR_ALL_(VERTICES|EDGES|FACETS|BODIES|FACETEDGES)|THR_ALL' src/`).
3. `THREAD_FOR_ALL_NEW` and the partition are **not** changed in this card,
   so every result at a given P stays byte-identical to the Task 3 baseline.
4. Count launches with `perf_count(THREAD_LAUNCHES,1)`.

Tests: `determinism.ps1` (full matrix) gives, for every model and P, the same
hash as the Task 3 baseline at that P. A loop test: `cube5` with `-p16` and the
work `g 2000` finishes, and so do 20 repeats of `knotty4` at `-p8` and `-p32`
(D-212 found its hangs there). Bench `cube7` and `cube7q` at P = 1, 8, 16.

Checks: build, smoke, WSL check (with the `cube5` thread comparison).

Commit: `perf(engine): replace thread events and spin waits with a barrier pool`

### Task 7: Canonical work bands

**Engine.** Tier C. Size: `thread_stage_setup`, `thread_element_band`, the
loop macro and the pool, about 300 lines. Depends: 6.

Read: `src/tmain.c:1080-1325` (partition); `src/extern.h:2080-2095` and
`:2310-2400` (stage data and macro); `src/iterate.c:600-640` and `:740-770`
(two macro users); `src/calcforc.c:20-56`; `src/quantity.c:1060-1100`,
`:1142` and `:1646` (macro users); `src/dump.c:630-640` (what dump writes).

Rules:

- The partition depends only on the mesh, never on `nprocs`.
- An element's band, its color and its position in the band are fixed when
  the partition is built.
- Partition data lives in engine-private arrays indexed by element ordinal
  (`loc_ordinal`), not in element attributes. Remove the `*_partition_*`
  attributes and their globals in `src/variable.c:1334-1344`.

Do:

1. Band count. Let `nv` be the vertex count. Start with
   `nbands = 2*ceil(nv/2048)`, clamped to `[4, TH_MAXBANDS]` with
   `TH_MAXBANDS = 1024`; `nbands` is always even. Axis: the coordinate with
   the largest extent of the vertex bounding box (ties: lower index). Sort
   vertices on that coordinate, then the others in index order, then the
   vertex ordinal (a total order, so `qsort` gives the same result on every C
   library). Cut into `nbands` bands of `ceil(nv/nbands)` vertices.
2. Element bands: keep `thread_element_band`'s rule (lower of two adjacent
   bands, the symmetric wrap rule, or big). If more than 2% of the facets (or of
   the edges, for a string model) are big and `nbands > 4`, halve `nbands`
   (keep it even) and repeat. Record the big count with
   `perf_count(BIG_ELEMENTS,...)`.
3. Lists: for each element type (vertex, edge, facet) and band, an array of
   element ids in `FOR_ALL_*` order; one big list per type.
4. Phases. Phase 0 runs the even bands, phase 1 the odd bands, phase 2 the big
   list. Inside a phase any worker claims the next band with
   `__atomic_fetch_add` on the phase's counter; one band is processed by one
   worker, start to end. A barrier separates phases. The big list is one
   pseudo-band (index `nbands`) claimed by one worker.
5. Macro. Replace both `THREAD_FOR_ALL_NEW` copies with one definition.
   Keep the `action` argument semantics, including `continue` inside `action`
   (it must continue the element loop; `thread_move_vertices` relies on it).
   Set `data->band` and `data->phase` before the element loop. Add hooks
   `th_band_begin(data)` and `th_band_end(data)` (empty in this card; Task 8
   fills them).
6. A task that only writes to its own vertex (`thread_move_vertices`,
   `thread_project_all`) may run all vertex bands in one phase: add a flag
   argument or a second macro `THREAD_FOR_ALL_OWN(VERTEX, action)`.
7. Rebuild the partition when `partition_timestamp < top_timestamp`, as
   today. A change of `nprocs` no longer needs a rebuild. Element bands depend
   only on the vertex band labels, not on the current coordinates, so the
   color phases stay conflict-free while vertices move.
8. `v_procnum` in `make_el_list` is replaced in Task 9; leave it.

Expected determinism: per-vertex force order is now P-independent, but the
per-thread sums of Task 8 and the gradient owners of Task 9 still differ. The
report lists which models pass.

Tests: determinism (full matrix); a `dump` of `cube5` after `g 5` at `-p4`
contains no `partition` attribute; `list vertex 1` shows no partition
attribute; the knotty and cube loop tests of Task 6; bench `cube7` and
`cube7q` at P = 1, 4, 8, 16.

Checks: build, smoke, WSL check.

Commit: `perf(engine): partition threaded loops into canonical bands`

### Task 8: Fixed-order sums per band

**Engine.** Tier C. Size: about 200 lines across `thpool.c`, `filml.c`,
`filmq.c`, `lagrange.c`, `method1.c`, `method2.c`, `metric.c`, `quantity.c`,
`tmain.c`. Depends: 7.

Read: the reduction sites listed in 1.2 item 1 (about 20 lines around each);
`src/quantity.h:175-190` (`procvalue`); `src/storage.c:1985-2000`
(`binary_tree_add`); `src/extern.h:736` (`proc_total_area`).

Interface (in `src/thpool.c`, declared in `src/proto.h`):

```c
/* Fixed-order sums.  Before a launch that sums, the main thread calls
   th_sum_open(n).  A worker adds to TH_SUM(data,slot), its private
   accumulators, which th_band_begin() zeroes and th_band_end() copies to
   the band's row.  After the launch, th_sum_value(slot) returns the sum of
   the band rows in band order 0..nbands (the big band last). */
void th_sum_open ARGS((int nslots));
#define TH_SUM(data,slot) ((data)->sum_local[slot])
REAL th_sum_value ARGS((int slot));
void th_sum_close ARGS((void));
```

- `sum_local` is a per-thread array (`struct thread_data`), allocated for the
  largest `nslots` seen and padded to 64 bytes.
- Band rows are allocated by `th_sum_open` with `temp_calloc`.
- Slot plan: slot 0 total energy, slot 1 total area, then two slots per method
  instance (`newvalue`, `abstotal`) at `2 + 2*k`.

Do:

1. Replace every per-thread partial sum of 1.2 item 1 with `TH_SUM`. The
   combine loops after `thread_launch` call `th_sum_value` per slot. Combine
   the energy and area slots with `binary_tree_add` into
   `web.total_energy_addends`/`web.total_area_addends` per band in band order
   (keep the tree), and the method values with plain `+=` in band order.
2. Delete `proc_total_area`, `procvalue` and `procabstotal`, or leave them
   unused with a comment; do not leave two paths that both write.
3. `TH_CALC_FACET_ENERGY`'s amalgamation in `thread_launch` uses the slots.

Expected determinism: models without named-quantity gradients (classic
`cube5`, `mound4`, `twointor5`, `quad4`, `simplex3`) pass at P >= 2. P = 1
still runs the legacy serial code (Task 12).

Tests: determinism; the energies of the quick matrix at `-p4` differ from the
Task 3 `-p1` values by at most 1e-13 relative (roundoff only); bench.

Checks: build, smoke, WSL check.

Commit: `perf(engine): sum threaded values per band in band order`

### Task 9: Band owners for quantity gradients

**Engine.** Tier C. Size: about 200 lines in `quantity.c`, `fixvol.c`,
`thpool.c`. Depends: 8.

Read: `src/quantity.c:1617-1800` (`m_calc_quant_grads`, `m_fix_grads`),
`:1860-1915` (launch and combine), `:1060-1090` (`v_procnum`);
`src/fixvol.c:1355-1550` (`vgrad_init`, `new_vgrad`, `get_bv_new_vgrad`).

Rules: a method's vertex list (`q_info.v`, `q_info.vcount`) can reach
beyond the element's own vertices, so color phases alone do not protect
gradient writes. Use owners:

- A vertex's owner is its band (Task 7). A worker writes a force or a
  volume-gradient contribution directly only when the vertex's band is the
  band it is processing. Otherwise it appends `(vertex, kind, fixnum, qnum,
  b_id, vector)` to the current band's deferred list.
- At band end, the deferred list is grouped by target band (stable, in append
  order).
- Fix launch (`TH_FIX_GRADS`, one phase over target bands): for target band t,
  for source band s = 0..nbands, apply s's entries for t in append order.

Do:

1. Replace `v_procnum`, `phead`, `pbase`, `ptop`, `pmax` with the band owner
   lists. Keep the force sign and the symmetric pull-back
   (`sym_form_pullback`) exactly as now.
2. Volume gradients: allocate `volgrad` records from a per-thread pool so that
   `new_vgrad` takes no lock in a worker (`LOCK_WEB` stays for the main
   thread path). The pool must survive until `vgrad_end`; grow it in blocks as
   `new_vgrad` does today.
3. Apply deferred volume-gradient entries in the fix launch through
   `get_bv_new_vgrad` in the owner's band.

Expected determinism: all models pass at P >= 2 except where Hessian assembly
or a worker error is involved.

Tests: determinism; `column5` (`-q`) at `-p4` and `-p16` equal; the D-175 case
(`sqtube.fe` if the user provides it, otherwise `column5`) `hessian` at `-p2`
and `-p8` gives the same `Eigencounts` line; bench `cube7q`.

Checks: build, smoke, WSL check.

Commit: `perf(engine): give quantity gradients band owners`

### Task 10: Hessian assembly per band

**Engine.** Tier C. Size: about 150 lines in `quantity.c`. Depends: 9.

Read: `src/quantity.c:2240-2300` (launch), `:2726-3032` (`m_calc_quant_hess`,
`m_fix_hess`); `src/hessian.c:45-130` (`hess_hash_search`, `fill_grad`).

Do:

1. Each worker builds the band's entries in a thread-private hash table
   (reset at band start). At band end, copy the used entries in table-slot
   order to the band's entry array.
2. `m_fix_hess` merges band arrays in band order with `sp_hash_search`, then
   frees them. Keep the `m_hash_per_row` sizing heuristic.
3. Keep `m_rhs` handling (the right-hand side) on the band owner rule of
   Task 9 if it is written per vertex; read the code to decide and say which in
   the report.

Tests: `cube5` and `column5` with `hessian` and with `eigenprobe 0` at
`-p2, -p4, -p8, -p16`: identical energies after `hessian` and identical
`Eigencounts`; determinism; bench `cube7q` `g 5; hessian` at P = 1 and 8 with
`HESS_FILL`.

Checks: build, smoke, WSL check.

Commit: `perf(engine): assemble threaded Hessians per band`

### Task 11: Worker error trap

**Engine.** Tier C. Size: about 120 lines in `userio.c`, `thpool.c`,
`tmain.c`, `extern.h`. Depends: 10.

Read: `src/userio.c` at `void kb_error` (from its start to the final
`longjmp`, about 250 lines in two batches); `src/tmain.c:921-955`;
`src/quantity.c:1124-1136` (`m_jumpbuf` and `catcher`).

Rules:

- A recoverable error (any mode except `WARNING` and `UNRECOVERABLE`) raised
  in a worker never jumps to the main thread's buffer.
- The error that reaches the user is the one serial canonical order would
  meet first: the lowest (phase, band) that errors, and the first element of
  that band.
- A `WARNING` raised in a worker is not printed at once. It is kept with its
  (phase, band, sequence) and printed by the main thread after the launch in
  that order.

Do:

1. `struct thread_data` gets `jmp_buf trap`, `int in_task`, the first error
   (number, mode, text up to `ERRMSGSIZE`) and a warning buffer.
2. `task_caller` sets the trap. When it returns through the trap, the worker
   records the band, sets the shared `th_abort_band` to the minimum with an
   atomic compare-exchange loop, and continues to the barriers without
   processing more work. Workers stop claiming bands whose index in the
   current phase is greater than `th_abort_band`; bands already claimed with a
   smaller index finish (bands are claimed in increasing order, so every band
   before the failing one has been claimed).
3. `kb_error`: if the calling thread is a worker inside a task, copy the
   message and mode, and `longjmp(data->trap,1)` before any output, cleanup or
   `temp_free_all`. Keep `UNRECOVERABLE` as today.
4. After the launch, the main thread prints the buffered warnings, then, if a
   worker failed, calls `kb_error` with the recorded number, text and mode of
   the minimum band. Normal recovery follows on the main thread.
5. Leave the interrupt catcher's `m_jumpbuf` as it is.

Tests: a new model `scripts/perf/models/worker-error.fe`: `fe/cube.fe`'s
geometry plus

```text
parameter zcut = -1
quantity qerr energy method facet_scalar_integral global
scalar_integrand: sqrt(z - zcut)
```

The model loads without error (`z - zcut > 0`). Run `-p1`, `-p4` and `-p16`
with `r 4; zcut := 0.45; recalc; print 1+1`. The `recalc` raises error 1263
on the facets below `z = 0.45`. Each run prints the same error 1263 text
(same facet), returns to the prompt and prints `2`. 50 repeats at `-p16`
never hang. Then run determinism on the full matrix.

Checks: build, smoke, WSL check.

Commit: `fix(engine): trap recoverable errors raised in worker threads`

### Task 12: Canonical order for one thread (PD-1)

**Engine.** Tier B. Size: call sites plus re-recorded literals. Depends: 11,
PD-1.

Read: the `threadflag` call sites (`rg -n 'if \( threadflag \)' src/`), each
about 20 lines; `src/tmain.c` `-p` parsing; D-212 in
`planning/gui/DECISIONS.md`; the literal baselines in
`gui/protocol/test_real_engine.py`, `gui/verify_bridge.cpp` and
`gui/verify_startup.cpp` (search for the energies listed in
`planning/gui/validation/engine-threads/summary.txt`).

Do (with PD-1 as recommended):

1. A new global `canonical_order` (default 1). `EVOLVER_LEGACY_ORDER=1` at
   startup sets it to 0.
2. Each `if ( threadflag ) thread_launch(...) else FOR_ALL...` site uses the
   banded path when `threadflag || canonical_order`. With no workers,
   `thread_launch` runs `task_caller` on the main thread with
   `default_thread_data` (worker id 0), the same phases and the same sums. No
   worker threads are created for P = 1.
3. Write the next free D number in `planning/gui/DECISIONS.md`: canonical
   banded order for every thread count; `EVOLVER_LEGACY_ORDER`; the measured
   change of the serial results; the re-recorded baselines.
4. Re-record the literal baselines in the three files above from the new
   `-p1` engine. Each new value must equal the value printed by
   `build-native/bin/evolver.exe` without `-p` (not typed by hand).

Tests: determinism, full matrix, now including P = 1: PASS for every model;
`EVOLVER_LEGACY_ORDER=1` reproduces the Task 3 `-p1` hashes; real-engine
protocol harness; `24-numerical.py`; GUI routes `--verify-bridge`,
`--verify-state`, `--verify-startup` (build the GUI for this card).

Checks: build, smoke, WSL check.

Commit: `perf(engine): use the canonical banded order for every thread count`

### Task 13: Thread the per-vertex loops of an iteration

**Engine.** Tier B. Size: about 250 lines in `iterate.c`, `fixvol.c`,
`tmain.c`, `extern.h`. Depends: 12.

Read: `src/iterate.c:775-1000` (save, restore, unsave), `:1669-1800`
(convert forms); `src/fixvol.c:912-1010` (`lagrange_adjust`,
`local_lagrange_adjust`), `:1110-1260` (`volume_restore`,
`local_volume_restore`, `one_sided_volume_adjust`), `:1355-1375`
(`vgrad_init` reset loop).

Do: for each loop below, add a `TH_` task that runs it with
`THREAD_FOR_ALL_OWN(VERTEX, ...)` when `threadflag || canonical_order`, and
keep the old loop as the `canonical_order == 0` path:

1. `save_coords`, `restore_coords`, `unsave_coords` for `SAVE_IN_ATTR`.
2. `local_convert_forms_to_vectors` for the plain per-vertex branch only. If a
   branch uses a global solve (`hessian_linear_metric_flag`,
   `web.area_norm_flag`, `approx_curve_flag`, or anything else that is not
   per vertex), leave that branch serial and say which in the report.
3. `local_lagrange_adjust`.
4. `local_volume_restore`, including `one_sided_volume_adjust` and
   `project_v_constr` for each vertex.
5. The `vgrad_init` pointer reset (`MFOR_ALL_VERTICES`; under MPI keep it
   serial).

Each function must only write its own vertex. If you find a write to another
element, stop and report NEEDS_CONTEXT with the line.

Tests: determinism, full matrix; bench all models at P = 1, 8, 16 and compare
with Task 12 per phase.

Checks: build, smoke, WSL check.

Commit: `perf(engine): thread the per-vertex loops of an iteration`

### Task 14: Thread the iteration's reductions

**Engine.** Tier C. Size: about 200 lines. Depends: 13.

Read: `src/fixvol.c:557-730` (`calc_leftside`, `local_calc_leftside`),
`:852-912` (`local_calc_rightside`); `src/iterate.c:1288-1435` (CG sums and
directions).

Do:

1. `local_calc_leftside`: workers compute each vertex's `(bi, bj, value)`
   triplets in chain order into a band-local list; the main thread adds the
   bands' lists in band order to `rleftside` or, with
   `sparse_constraints_flag`, to `LS` through `sp_hash_search`. `degfree` is a
   sum slot.
2. `local_calc_rightside`: the same pattern, or sum slots if its target is a
   short vector.
3. Conjugate gradient: per-vertex dot products (`cg_calc_gamma`,
   `ribiere_calc`, `cg_sum_calc`) become sum slots; the direction update
   (`cg_direction`, `cg_direction_local`) is a `THREAD_FOR_ALL_OWN` loop.

Tests: determinism; `grain2` (100 bodies) and `mound6` with conjugate gradient
on (`U` toggles it; check `rg -n "case 'U'" src/command.c`): identical at all
P; bench.

Checks: build, smoke, WSL check.

Commit: `perf(engine): thread volume-constraint and conjugate-gradient sums`

### Task 15: Body content and edge loops

**Engine.** Tier B. Size: about 150 lines. Depends: 14.

Read: `src/calcforc.c:599-760` (`calc_content`, `local_calc_content`),
`:160-190` and `:330-360` (edge loops in energy and force).

Do:

1. `local_calc_content` for the soap-film and string branches: facet (or edge)
   bands add each element's contribution to its one or two bodies in a
   band-local `(body, value)` list; the main thread adds the lists in band
   order. Keep any branch that is not a plain element loop serial and name it.
2. The `FOR_ALL_EDGES` loops for `BDRY_ENERGY` and `DENSITY` (triple lines) in
   `local_calc_energy` and `local_calc_force`: run them through the edge bands
   with color phases (they write the edge's own vertices) and sum slots for
   the energy.

Tests: determinism; `grain2`, `catbody6`, `tankex5` at all P; bench.

Checks: build, smoke, WSL check.

Commit: `perf(engine): thread body volumes and edge energy loops`

### Task 16: Profile pass and Phase T report (PD-6)

**Measure, then Engine.** Tier C. Size: at most two bounded changes.
Depends: 15.

Do:

1. Run `bench.ps1` (all models, P = 1, 2, 4, 8, 12, 16, 32, repeats 3) and
   write `planning/perf/validation/phase-t/summary.md`: speedups, the phase
   profile at P = 1 and P = 16 for `cube7`, `cube7q`, `mound6`, the remaining
   serial share, and the gate result of section 2.
2. If the scaling gate is missed, pick at most two of the largest remaining
   costs and fix them under the same rules (a new `TH_` task, sum slots, band
   owners), one commit each. If the cost is memory bandwidth (the profile shows
   the threaded phases themselves flat past 8 threads), say so and stop.
3. Run `determinism.ps1` full matrix with repeats 3 and the WSL check.
4. Ask the user for PD-6 with the table.

Commit: `docs(perf): record the threading phase results`

## Phase S: sparse solver

### Task 17: Factor dump (`EVOLVER_DUMP_FACTOR`)

**Engine.** Tier B. Size: about 150 lines in a new `src/spdump.c`. Depends: 3.

Read: `src/bk.c:1890-1926` (`sp_factor`), `:124-160` (`free_system`);
`src/extern.h:1471-1500` (`struct linsys`); `src/mindeg.c:1425-1450` (shift),
`:2003-2040`, `:2085-2100`; `src/hessian3.c:474-560` (`ysmp_factor`'s shift).

Do:

1. When `EVOLVER_DUMP_FACTOR` names a directory, `sp_factor` writes, before
   calling `sp_factor_func`, the matrix that will be factored: `A - λM` in
   Matrix Market coordinate format (`symmetric`, upper triangle, 1-based,
   `%.17g`), as `f<k>.mtx`, `k` counting from 1 per process.
2. After the factor, write `f<k>.json`: `N`, `A_rows`, `CN`, `augmented`
   (`augmented_hessian_mode`), `lambda`, `metric` (`none`, `linear`, `star`),
   `hessian_epsilon`, `BK_flag`, the factoring name, and the inertia
   `pos`, `neg`, `zero`, `degencon`, and the factor time in seconds.
3. On the first `sp_solve_func` call after a factor, write the right-hand side
   and solution as `f<k>.rhs` and `f<k>.sol` (one `%.17g` per line).
4. The shifted matrix must equal the one the active factoring set factors.
   mindeg subtracts λ times `Met` (pattern union, or the diagonal metric, or
   the identity; `src/mindeg.c:1434-1449`). YSMP subtracts λ on the diagonal
   only (`src/hessian3.c:495-502`). State the source lines you matched in the
   report.

Tests: `cube5` with `g 5; hessian; eigenprobe 0` writes `f1` and `f2`; the
JSON inertia equals the printed `Eigencounts`; with the variable unset nothing
is written and the transcript is unchanged.

Checks: build, smoke.

Commit: `feat(engine): dump factored Hessians for solver work`

### Task 18: Backend ABI and the engine adapter

**Engine.** Tier C. Size: 1 header, 1 new file (about 350 lines), small edits
in `bk.c`, `evalmore.c`, `extern.h`. Depends: 17.

Read: `src/evalmore.c:5617-5700` (`change_hessian_functions`);
`src/extern.h:1622-1665`; `src/bk.c:124-160`, `:604-720`, `:1456-1600`
(`sp_hessian_solve`, `sp_hessian_solve_multi`), `:1815-1926`;
`src/mindeg.c:1737-1850` (`xmd_solve`, `xmd_solve_multi`);
`src/userio.c` at `graph_callbacks_unwind`.

The ABI header `src/evsolver.h` is plain C, includes no engine header, and is
shared with plug-ins:

```c
#define EVSOLVER_ABI 1
typedef struct evsolver_options {
  int threads;          /* 0: backend default */
  double null_tol;      /* relative zero-pivot threshold (hessian_epsilon) */
  int bunch_kaufman;    /* 1 when the engine's bunch_kaufman toggle is on */
  int verbose;
} evsolver_options;
typedef struct evsolver_api {
  int abi;              /* EVSOLVER_ABI */
  const char *name;     /* library and version, e.g. "mumps 5.7.3 openblas 0.3.28" */
  void *(*create)(const evsolver_options *opt, char *err, int errlen);
  /* Upper triangle including the diagonal, 0-based CSR, columns ascending. */
  int (*analyze)(void *h, int n, const int *rowptr, const int *col,
                 char *err, int errlen);
  /* null_rows (capacity n): 0-based original rows of the zero pivots. */
  int (*factor)(void *h, const double *val, int *pos, int *neg, int *zero,
                int *null_rows, char *err, int errlen);
  /* b: n*nrhs values, column-major, overwritten by the solution. */
  int (*solve)(void *h, int nrhs, double *b, char *err, int errlen);
  void (*destroy)(void *h);
} evsolver_api;
/* A plug-in exports:  const evsolver_api *evsolver_get_api(int abi); */
```

Return values: 0 success, nonzero failure with `err` filled.

Do:

1. New `src/spext.c` with `ext_factor`, `ext_solve`, `ext_solve_multi`, set as
   a fourth function set `EXTERNAL_FACTORING` in `change_hessian_functions`
   (the other members stay `bk_mul`, `bk_AIJ_setup`, `bk_constraint_setup`,
   `BK_hess_project_setup`, `sp_CHinvC`; `sp_ordering_func` is NULL).
2. `ext_factor`: build the 0-based upper CSR of `A - λM` exactly as Task 17
   dumps it (sort each row's columns); compute a 64-bit FNV-1a hash of `n`,
   `rowptr` and `col`; call `analyze` only when the hash differs from the
   handle's last one; call `factor`; set `S->pos`, `S->neg`, `S->zero`,
   `S->degencon` (null rows `>= S->A_rows`), `eigen_pos`, `eigen_neg`,
   `eigen_zero`. `REAL` converts to `double`; in a `LONGDOUBLE` build the
   external set refuses with a recoverable error.
3. `ext_solve`/`ext_solve_multi`: copy to `double`, call `solve`, copy back.
4. `struct linsys` gets `void *ext` (the handle). `free_system` destroys it.
   A recoverable error after `create` must not leak it: keep a short list of
   live handles and destroy them in the `kb_error` recovery path next to
   `graph_callbacks_unwind()`.
5. `hessian_menu`'s factor print (`src/hessian.c:1131-1147`) prints
   "not available with the external solver" for this set.
6. In this card the api pointer comes from a function
   `const evsolver_api *spext_api(void)` that returns NULL; Task 20 loads it,
   Task 21 provides the first real one. Selecting the set with a NULL api is a
   recoverable error.

Tests: build only, plus a unit check in Task 21.

Checks: build, smoke.

Commit: `feat(engine): add an external sparse solver adapter`

### Task 19: Gate matrix set

**Measure.** Tier A. Depends: 17.

Do: with `EVOLVER_DUMP_FACTOR`, collect into `.sdd/engine-perf/matrices/`
(not committed; record SHA-256 values in the evidence):

- `cube7`: `g 5; hessian`; `eigenprobe 0`; `saddle` (record its line).
- `cube5`: the same three, plus `bunch_kaufman on` and `augmented_hessian on`
  variants, plus `linear_metric on; eigenprobe 0`.
- `column5 -q`: `g 20; hessian; eigenprobe 0`.
- `mound4`, `quad4`, `simplex3`, `twointor5`, `grain2`: `g 10; hessian`.
- `tankex5`: `g 20; hessian; eigenprobe 0`.
- The D-175 square-tube scan if the user provides `sqtube.fe`.

Write `planning/perf/validation/task-19/matrices.csv`: file, model, command,
N, nonzeros, A_rows, CN, augmented, lambda, metric, mindeg pos/neg/zero/degencon,
factor seconds, SHA-256.

Commit: `docs(perf): record the solver gate matrices`

### Task 20: Plug-in loader

**Engine.** Tier B. Size: about 120 lines in `spext.c`. Depends: 18.

Read: `src/utility.c` at the `EVOLVERPATH` wide-API reader (search
`_wgetenv` or `EVOLVERPATH`); `src/bridge.c` at `bridge_fopen` (UTF-8 paths).

Do:

1. `spext_load(const char *name)`: build the file name
   `evolver-solver-<name>.dll` (Windows) or `libevolver-solver-<name>.so`
   (other); look in the environment variable `EVOLVER_SOLVER_PATH` if set,
   else in the directory of the running executable
   (`GetModuleFileNameW`/`/proc/self/exe`, else `argv[0]`). Load it with
   `LoadLibraryExW(..., LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR |
   LOAD_LIBRARY_SEARCH_DEFAULT_DIRS)` so its dependencies load from its own
   folder, or `dlopen(RTLD_NOW|RTLD_LOCAL)`. Resolve `evsolver_get_api`, call
   it with `EVSOLVER_ABI`, check `abi`.
2. Errors are recoverable and name the file and the system message.
3. Linux links `-ldl` (`src/CMakeLists.txt`, Unix branch only).

Tests: in Task 21.

Checks: build, smoke, WSL check.

Commit: `feat(engine): load external solver plug-ins`

### Task 21: Dense reference plug-in

**Engine.** Tier B. Size: 1 new C file (about 250 lines) and a CMake target.
Depends: 20.

Purpose: test the adapter, the loader and the inertia mapping without any
third-party library.

Do:

1. `solvers/dense/evsolver_dense.c`: a plug-in `evolver-solver-dense`
   (CMake target in a new `solvers/CMakeLists.txt`, added from the root
   `CMakeLists.txt` under option `EVOLVER_BUILD_SOLVERS`, default OFF). It
   stores the matrix densely (refuse `n > 4000`), factors with
   symmetric Bunch-Kaufman (α = (1+√17)/8) when `bunch_kaufman` is set and with
   1×1 pivots otherwise, applies the zero-pivot rule
   `|d| <= null_tol * rownorm(original row)` (drop the row), counts
   pos/neg/zero, and solves with dropped rows giving zero components.
2. Output goes next to the engine (`EVOLVER_OUTPUT_DIRECTORY`).
3. Temporary selection until Task 25: at startup, if the environment variable
   `EVOLVER_SOLVER` names a plug-in, `spext_load` it and switch to
   `EXTERNAL_FACTORING`; a load failure prints the reason and keeps mindeg.

Tests (new script `scripts/perf/solver-check.ps1`): for each gate matrix of
Task 19 with `N <= 4000` (use `cube5` and `quad4`; add `cube4` dumps if
needed), run the engine with the dense plug-in selected (temporary
`EVOLVER_SOLVER=dense` read by the adapter until Task 25) and compare with
mindeg: identical `Eigencounts`, `eigenneg`, energies after `hessian` within
1e-12 relative; both constraint modes; `bunch_kaufman` on and off.

Checks: build, smoke, WSL check (the plug-in builds there too).

Commit: `test(engine): add a dense reference solver plug-in`

### Task 22: Solver spike (PD-2, PD-3, PD-7)

**Measure.** Tier C. Depends: 19, 21, PD-7.

Do:

1. Give the user the pinned list to download (versions current on the day,
   each with its SHA-256): MUMPS source, METIS 5.x source, OpenBLAS source or
   its official Windows x64 binary, and oneMKL's redistributable `mkl_rt`
   (NuGet `intelmkl.redist.win-x64` or the pip `mkl` wheel). Wait for them.
2. Build two plug-ins with `C:/Qt/Tools/mingw1310_64` (gcc and gfortran 13.1;
   a separate build tree `build-solvers`):
   - `evolver-solver-mumps`: sequential MUMPS (`libseq`), METIS ordering,
     OpenBLAS, `SYM=2`, null-pivot detection `ICNTL(24)=1` with `CNTL(3)`
     derived from `null_tol`, `degencon` from `PIVNUL_LIST`, OpenMP only if
     it builds without extra DLLs, else BLAS threads only. Link the Fortran
     runtime statically where the toolchain allows.
   - `evolver-solver-pardiso`: `mkl_rt` through an import library made with
     `gendef`/`dlltool`, `mtype=-2`, METIS ordering, Bunch-Kaufman, inertia
     from `iparm[21]`/`iparm[22]`, zero count = `n - pos - neg`, and the
     perturbed-pivot count `iparm[13]` reported.
3. For every gate matrix and each plug-in at threads 1, 4, 8, 16: factor and
   solve time (best of 3), inertia against mindeg, relative residual
   `||Ax-b||/||b||`, run-to-run bitwise equality, and equality across thread
   counts. Also record the DLL set and its size.
4. Write `planning/perf/validation/task-22/spike.md` with a recommendation for
   PD-3 and PD-2, and stop for the user's decision.

Commit (scripts and evidence only): `docs(perf): record the sparse solver spike`

### Task 23: Production plug-in

**Engine.** Tier C. Depends: 22, PD-3.

Do:

1. Move the chosen plug-in's source to `solvers/<name>/` with
   `packaging/solvers/build-<name>.ps1`: inputs are the user's downloaded
   archives (paths as parameters), checked against the SHA-256 values in the
   script; output is the plug-in DLL and its dependency DLLs in one folder.
2. Settings from `evsolver_options`; the backend's own messages are quiet
   unless `verbose`.
3. Error mapping: every library error code becomes a nonzero return with a
   short text that names the code.
4. Record the library versions and licenses in
   `planning/perf/validation/task-23/notices.txt` for Task 29.

Tests: `solver-check.ps1` for every gate matrix (not only the small ones):
inertia equal to mindeg (both pivot modes) or a listed explanation per
mismatch; residual at most 1e-10; time table.

Commit: `feat(solvers): add the <name> sparse solver plug-in`

### Task 24: Symbolic reuse

**Engine.** Tier B. Depends: 23.

Do:

1. Keep the plug-in handle and the pattern hash across factorizations in one
   command (for example `eigenprobe`, `ritz`, `hessian_seek`, and `saddle`'s
   line search) and across commands while `top_timestamp` and the pattern
   hash are unchanged: a module-level cache in `spext.c` holds one handle,
   released on topology change, on solver change, on `free_system` of a
   system with a different hash, and in the error recovery path.
2. Count analyses and factorizations with `perf_count`.

Tests: `cube7` with `g 5; eigenprobe 0; eigenprobe 0.1; eigenprobe 0.2` runs
one analysis; results equal Task 23's per-call results bitwise.

Commit: `perf(engine): reuse symbolic analysis across Hessian factorizations`

### Task 25: Selection option and published state (PD-2, PD-4)

**Engine.** Tier B. Depends: 24.

Read: `src/tmain.c` option parsing and help text; `src/bridge.c:1495-1510`
(`factoring` state) and `:425-435` (`thread_count`); `planning/gui/protocol.md`
section for solver state (`rg -n factoring planning/gui/protocol.md
gui/protocol/schema.json gui/*.cpp`).

Do:

1. Option `-S<name>[:<threads>]` (for example `-Smumps:8`): load the plug-in
   at startup and select `EXTERNAL_FACTORING`; failure prints the reason and
   keeps mindeg (a startup warning, not an exit). Add it to the `-h` text,
   `doc/evolver.1`, `man/man1/evolver.1` and `doc/general.htm`.
2. Remove the temporary `EVOLVER_SOLVER` variable of Task 21.
3. `ysmp` and `metis_factor` still switch away. Add to
   `change_hessian_functions`' messages the external case
   (`"(was external <name>)"`).
4. Bridge state: `factoring` publishes `"external"` for the new set, and a new
   optional field `factoring_library` publishes the api `name`. Document both
   in `planning/gui/protocol.md` and `gui/protocol/schema.json`; check that the
   GUI accepts an unknown `factoring` value (`rg -n factoring gui/`) and say
   what it shows.

Tests: real-engine protocol harness; `24-numerical.py`; a CLI run with
`-Smissing` warns and still runs `hessian`.

Commit: `feat(engine): select an external sparse solver at startup`

### Task 26: Inertia consumers

**Engine.** Tier C. Depends: 25.

Read: `src/hessian.c:460-700` (`hessian_line_seek`, `hessian_saddle`),
`:709-1225` (menu), `src/hessian2.c:802-1560` (eigenprobe, lanczos, ritz);
`src/bk.c:746-900` (`lowest_eigenpair`), `:1904-1926` (low rank).

Do: run every Hessian command with the plug-in on the gate models and fix
whatever reads mindeg internals (`LIA`, `LJA`, `psize`, `P`, `IP`) for the
external set, by guarding it or by giving the external set an equivalent.
List each place in the report. Check low-rank updates
(`quantity_function_sparse_flag` models), `hessian_seek`, `ritz(0,5)`,
`lanczos`, and `hessian_menu` options 1-9.

Tests: each command's output with mindeg and with the plug-in on `cube5`,
`column5`, `tankex5`: same `Eigencounts`, eigenvalues within 1e-9 relative,
energies after a `hessian` step within 1e-10 relative.

Commit: `fix(engine): make Hessian commands independent of mindeg internals`

### Task 27: Solver gates (PD-5)

**Measure.** Tier B. Depends: 26.

Do:

1. Timing: `cube7` `hessian`, `eigenprobe 0`, `saddle` at plug-in threads 1,
   4, 8, 16 against mindeg; gate of section 2.
2. Physics: the fluid stability gates that use the Hessian (critical Bond
   number, `eigenprobe`) from `reference/collicott-guide/gates-and-gaps.md`
   that already exist as routes or scripts, run with both solvers; same
   decisions, values inside the recorded tolerances.
3. Write `planning/perf/validation/phase-s/summary.md` and ask the user for
   PD-5.

Commit: `docs(perf): record the solver phase results`

## Phase G: integration

### Task 28: GUI and MCP launch settings (PD-5, PD-6)

**GUI.** Tier B. Depends: 16, 27, PD-5, PD-6.

Read: `gui/AGENTS.md`; `gui/startup.cpp:60-140` (the `threads` option and
`-p` list); `gui/mcp/headlessworkspace.cpp:35-50`; D-170 and D-212 in
`planning/gui/DECISIONS.md`.

Do:

1. The GUI's default worker threads become the PD-6 value; the preference
   stays. Add a "Sparse solver" startup option that passes `-S` (values: the
   plug-ins found next to the engine, plus "minimal degree").
2. The MCP headless engine uses the same defaults (replace its `-p1`).
3. Keep every `--verify-*` route's explicit `-p1` for CLI replays; they still
   compare equal because of the canonical order.
4. Re-run D-170's fixture; if it passes, record a decision that lifts the
   refusal; otherwise keep it and say why.
5. Coverage: add or update the rows for the new startup option in
   `gui/commands/coverage.csv` and regenerate with `V14-coverage.py`.

Checks: GUI build; unit suites; routes `--verify-startup`, `--verify-bridge`,
`--verify-state`, and the fluid routes listed under "Physics" in section 2;
the MCP SDK harness if `gui/mcp/python/test_mcp.py` exists on the branch.
The startup dialog changes visibly: end with full-window captures of it at
actual DPR 1 and 2, and stop for the user's screenshot approval.

Commit: `feat(gui): launch engines with threads and the sparse solver plug-in`

### Task 29: Documentation and packaging

**Docs and packaging.** Tier B. Depends: 28.

Do:

1. Manual: `-p` and the canonical order, `EVOLVER_LEGACY_ORDER`, `-S`,
   `EVOLVER_PERF`, `EVOLVER_DUMP_FACTOR` in `doc/general.htm` and the Hessian
   pages (`rg -n 'ysmp|metis_factor' doc/*.htm` for the place).
2. `CLAUDE.md` architecture: `thpool.c`, bands, sum slots and band owners;
   `spext.c`, `evsolver.h`, plug-ins under `solvers/`.
3. Packaging: `packaging/windows/stage.ps1` stages the plug-in folder beside
   the engine; `NOTICES.txt` gets the libraries' licenses from Task 23;
   `evolver.iss` installs them; the manifest gets their SHA-256 values.

Checks: `packaging/windows/selftest.ps1` (installs into a temporary per-user
folder and uninstalls; ask the user before running it, because it installs).

Commit: `docs: document engine threading and the solver plug-in`

### Task 30: Independent review and final batch

**Review.** Depends: 29.

Do: the reviewer prompt on the whole branch; then the full regression batch
(`planning/gui/validation/regressions.ps1`), `24-numerical.py`, the protocol
tests, `determinism.ps1` full matrix with repeats 3, `bench.ps1` all models,
and the package rebuild. Write `planning/perf/validation/final/summary.md`.

Commit: `docs(perf): record the final validation`
