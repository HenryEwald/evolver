# C implementation guidance

Read the relevant architecture section in `../CLAUDE.md` before changing an
unfamiliar subsystem. The main routes are:

| Behavior | Starting files |
| --- | --- |
| Startup, CLI, command loop | `tmain.c`, `command.c` |
| Datafile loading and saving | `lexinit.c`, `lexinit2.c`, `dump.c` |
| Fast number text and threaded pieces for `dump` | `dumptext.c` |
| Language syntax and keywords | `command.yac`, `datafile.lex`, `yexparse.c` |
| Expression execution and derivatives | `evaltree.c`, `evalmore.c`, `eval_all.c`, `eval_sec.c`, `exprint.c` |
| Compiled formulas | `evalfast.c`, `evalfast.h` |
| Quantity methods on many elements | `quantblk.c` |
| Worker threads (`-p`) | `thpool.c`; locks and `thread_launch()` in `tmain.c` |
| Division of element loops among threads, order of sums | `runs.c` |
| Energies and quantities | `quantity.c`, `method*.c`, `calcforc.c` |
| Iteration, constraints, Hessians | `iterate.c`, `cnstrnt.c`, `fixvol.c`, `hessian*.c` |
| The `solve` command | `solve.c`; `solve_is_name()` in `datafile.lex` |
| Passes left out, topology cache | `reuse.c`, `meshcache.c` |
| Time per phase (`EVOLVER_PERF`) | `perfstat.c` |
| Element storage and connectivity | `storage.h`, `skeleton.h`, `web.h`, `storage.c` |
| Graphics | `graphgen.c`, `glutgraph.c`, `geomgraph.c`, `nulgraph.c` (headless) |
| GUI engine bridge (`EVOLVER_BRIDGE` only) | `bridge.c`, `bridge.h`, `geomsnap.c`; contract in `../planning/gui/protocol.md` |

## Switches

Environment variables, read by the CLI and the engine. Use them to find which layer changed a result.

| Variable | Values | Effect |
| --- | --- | --- |
| `EVOLVER_FORMULAS` | `tree`, `check` | Compiled formulas off, or compared with the tree |
| `EVOLVER_BLOCKS` | `off`, `check` | Block functions of methods |
| `EVOLVER_MESHCACHE` | `check` | Topology cache against the live links |
| `EVOLVER_REUSE` | `off`, `on`, `check` | Volume passes on unchanged coordinates |
| `EVOLVER_HESS_REUSE` | `off`, `on`, `check` | Reuse of Hessian blocks, pattern and elimination order |
| `EVOLVER_THREAD_LIMIT` | `0` | Threads on any surface, however small |
| `EVOLVER_LEGACY_ORDER` | `1` | Order of sums of one thread as before the runs |
| `EVOLVER_CONSTRAINT_PREVIEW` | `auto` | Engine build only: constraint surfaces show until the user or the file hides them (D-299); the GUI sets it for its own engine |
| `EVOLVER_GEOMETRY_MIB` | `17` to `128` | Engine build only: snapshot ceiling in MiB instead of 16 (D-300), over which `geomsnap.c` merges vertices (D-301); the GUI sets 128 for its own engine |
| `EVOLVER_PERF` | a file | Appends the time per engine phase at exit; leave unset when timing with `bench.ps1` |

`check` modes are slow and report a difference as an error. The CMake option `EVOLVER_LTO` is under Invariants.
Which check to run for which file is listed under "Validation and completion" in `../AGENTS.md`.

## Invariants

- Follow existing `include.h` inclusion and `ARGS`/`ARGS1`-style function patterns.
  Put shared declarations in `extern.h`, definitions in `variable.c`, and function
  prototypes in `proto.h` as appropriate.
- Use `REAL` for numerical values; preserve supported precision modes.
- Element IDs are packed, oriented integers, not pointers. Use accessors and
  `FOR_ALL_*` iteration macros. Storage can move and extra attributes have runtime
  offsets; do not cache raw element pointers across allocations.
- Account for `web.representation` (STRING/SOAPFILM/SIMPLEX) and `web.modeltype`
  (LINEAR/QUADRATIC/LAGRANGE) in geometry changes.
- Use the existing output and allocation wrappers. `kb_error` can `longjmp` on
  recoverable errors, bypassing later cleanup; use temporary allocation facilities
  for command-lifetime scratch storage.
- Raise `top_timestamp` in every function that changes a link between elements, frees
  an element or reorders storage. The topology cache in `meshcache.c` relies on it;
  run with `EVOLVER_MESHCACHE=check` to compare the cache with the live links.
- Free the trees of model formulas with `free_expr()`, which also drops their compiled
  form (`evalfast.c`), and never change such a tree in place. `EVOLVER_FORMULAS=tree`
  turns compiled formulas off; `check` compares each one with the tree.
- In methods with integrands, get the formulas at the Gauss points from
  `gauss_formulas()` in `quantity.c`, as `method2.c` does; it uses one compiled run
  for all points and components, or the trees. For a constraint integrand along a
  straight edge use `edge_formulas()` in `cnstrnt.c`.
- A method can also have block functions, which `quantblk.c` calls for 64 elements at a time
  (`facet_vector_integral_block()` in `method2.c`). Keep them to the operations and the order of
  the usual functions, so that every bit is the same. `EVOLVER_BLOCKS=off` turns blocks off;
  `check` compares each result with the usual function.
- `iterate()` leaves out a volume pass on coordinates that have not changed (`reuse.c`). Call
  `coords_moved()` after any new code that moves vertices during a step. `EVOLVER_REUSE=off`
  turns this off; `check` repeats the pass and compares every bit.
- Sums over elements are made in runs of 256 (`runs.c`), so that every thread count gives the same digits. In element
  functions use `add_total_energy()`, `add_total_area()`, `add_body_volume()` and `run_add_method()`, never
  `binary_tree_add()` on the totals, and write forces of facets through `OWNED_FORCE()`. `M_LOCK` does nothing, so do not add
  to shared vertex data from a thread otherwise. Check with `scripts/perf/determinism.ps1 -Values -Threads 1,2,3,4,8,16`.
  An element function that runs in threads must not write to any global, not even one that nobody reads: that made
  the facet energy 7 times as slow at p8. `SET_FILE_ELEMENT()` and `THREADS_APART` are there for this. An energy that
  goes to `web.total_energy` itself uses `add_plain_energy()`, with `add_products()` after the launch.
  Other sums of a run go through `run_sum()`, which keeps the rounding error: the line search needs it.
  `EVOLVER_LEGACY_ORDER=1` gives one thread the order of sums used before.
- With `-p` above 1, `threads_choose()` (`runs.c`) sets `threadflag` for each iteration, `recalc()` and Hessian: a surface
  with fewer than 1250 vertices, edges and facets (4500 without named quantities; more above 10 threads) uses one thread.
  So does a model with a formula that reads a quantity value or body volume, since only the main thread can start a pass.
  `worker_threads` says whether the session has threads at all. Checks of threads on small surfaces need
  `EVOLVER_THREAD_LIMIT=0`; the check scripts set it. `py -3 scripts/perf/threads.py <evolver>` measures the limits.
- `vertex_loop(action)` and `band_loop(FACET or EDGE, action)` (`runs.c`) run with one thread or many and give the same
  digits. The action of `vertex_loop()` writes to its vertex only. That of `band_loop()` adds to vertices only through
  `OWNED_FORCE()` or after `OWNED_VERTEX()`, since elements between bands are calculated once for each band.
- The last volume pass of a move also adds up the energy. An energy added to the facet or edge
  loop of `local_calc_energy()` belongs in that of `local_calc_content()` too, and a change of
  `facet_energy_l()` or `facet_volume_l()` in `facet_volume_energy_l()`.
- A Hessian takes the blocks, packed pattern and elimination order of the last one where they fit
  (`sp_keep_blocks()` in `matrix.c`, `keep_order()` in `mindeg.c`). Fill it only through `sp_block_place()` or
  `sp_hash_search()`. Anything new that the elimination order depends on belongs in `same_order()`.
  `EVOLVER_HESS_REUSE=off` turns this off; `check` does both and compares.
- In a worker thread `S->saver` is set and `sp_block_place()` returns zeros that are added later, in the serial order
  (`add_saved_blocks()` in `runs.c`). So add each number of a block once per call, and never read the block. Only
  `quant_hess_element()` runs this way. Check with `scripts/perf/determinism.ps1 -Quick -Work 'g 5; hessian; hessian'`.
- The built-in gap energy and the method `gap_energy` share `gap_edge()` in `method4.c`, for value, gradient
  and Hessian. `gap_third()` gets the third derivative of the wall formula by a difference.
- Get the value and gradient of a constraint at a vertex from `eval_constr()` in
  `cnstrnt.c`, which reuses the results of the last projection.
- Register new energy methods in `basic_gen_methods[]` in `quantity.c`, keeping
  value, gradient, and Hessian implementations consistent.
- Add new C files explicitly to `CMakeLists.txt`; the build does not glob sources.
- GCC Release builds use link-time optimization (`EVOLVER_LTO`, default ON). Turn it
  off with `cmake -S . -B <build> -DEVOLVER_LTO=OFF`. CLI objects also hold machine
  code, so link them outside CMake with `-fno-lto`.
- `-ffp-contract=off` is always set. Add no flag that changes floating-point results.

## Engine bridge

`evolver-engine` compiles the same sources as `evolver` with `-DEVOLVER_BRIDGE
-DEVOLVER_HEADLESS`, plus `bridge.c`, `geomsnap.c`, `nulgraph.c` and
`../gui/protocol/`. `bridge.h` turns every hook into nothing in a CLI build.

- Keep the CLI unchanged. Guard bridge-only behavior with `#ifdef EVOLVER_BRIDGE`
  at an existing call site. Do not add hook call sites lightly; the current set
  is listed in `../CLAUDE.md`.
- Input reaches the interpreter only through the legacy prompt, `getstring`,
  MOREIN and file-stack route. Do not add a second parser or input path.
- Publish state and final geometry only at the `READY_MAIN`/`NO_MODEL` owner
  boundary. The one exception is D-204's rate-limited provisional geometry
  frames from complete `display()` captures while a command runs. A capture or
  snapshot unwound by `kb_error` is discarded, never published.
- New state fields are optional additive v1 fields computed read-only from
  `web`. Do not evaluate user expressions or call anything that changes solver
  state (such as `recalc`) to fill them. Document each field in
  `../planning/gui/protocol.md` and `../gui/protocol/schema.json`.
- The geometry encoding (`evolver-primitives-v2`) declares its record sizes in
  the manifest and header. Changing a record means a new encoding name that the
  GUI accepts beside the old one, not a silent layout change.
- Validate bridge changes with the CLI smoke check, the protocol tests, the
  real-engine harness (`../gui/protocol/test_real_engine.py`) and the affected
  GUI routes (`../gui/AGENTS.md`).

## Parser changes

`datafile.lex` generates committed `lexyy.c`; `command.yac` generates committed
`ytab.c` and `ytab.h`, with `tokname.c` appended to `ytab.c`. CMake compiles these
outputs directly and does not regenerate them. The checked-in output uses old
flex/Bison versions: inspect preambles before regeneration and avoid unrelated
generator churn. Keep source and generated counterparts consistent.

A language feature can also require node construction in `yexparse.c`, execution
in `evaltree.c`/`evalmore.c`, printing in `exprint.c`, and first/second derivatives
in `eval_all.c`/`eval_sec.c`. Datafile additions need dump/reload support. Update the
relevant `../doc/*.htm` pages and verify both valid input and error handling.

## Choose relevant validation

Use `cube.fe`/`mound.fe` for soap films, `knotty.fe` for knots, `twointor.fe` for
periodic surfaces, `simplex3.fe` for simplices, and `quad*.fe` for quadratic models
in `../fe/`. Check gradients/Hessians and constraint preservation when those
calculations change; a successful build alone cannot establish correctness.
