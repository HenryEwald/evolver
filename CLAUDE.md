# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

## Automation and MCP

Use the local `evolver-mcp` stdio server for agent work; see `gui/mcp/AGENTS.md`
for interface upkeep and `gui/README.md` for build and connection details.
Research workflow and fluid intake are in `doc/agent/research.md` and
`doc/agent/fluid-statics.md`, also served as MCP guide resources. Follow
`research/README.md` and the selected project's README for evidence and gates.
The repository skill is `.claude/skills/evolver-research/SKILL.md`; `.mcp.json`
registers the local development build. GUI attachment requires enabled Automation
preferences and user consent; the engine remains the numerical authority.
Record broken tools, controls and features in `planning/gui/fix-ledger.md` (or with `issue_record`); read its open entries first.

For implementation and defect investigations follow [the shared workflow](planning/development/WORKFLOW.md).
On Windows run `tools/development/session-start.ps1`, preview GUI coverage with
`tools/regression/check.ps1 -Plan` and use `tools/development/session-close.ps1`
for the handoff. Keep the existing domain-specific verification gates.

## Builds must land in `bin/`

Every build you run (GUI `evolver-gui.exe`, `evolver-gui-unit.exe`, engine `evolver-engine.exe`, CLI `evolver.exe`) must also be copied into the repo-root `bin/` folder before you report done, so the user can always test the newest build there. Copy only the changed executables; `bin/` already holds the matching Qt and MinGW runtime DLLs and plugin folders. Verify each copy with `cmp`. Rebuild and recopy after any later source change. Say in the final report which `bin/` files were updated. If a build fails or is skipped, say so; never leave a stale exe in `bin/` unmentioned.

## Keep the repository tidy

Follow "Repository layout" in `AGENTS.md` and `planning/README.md`: nothing new in the root, dated plan names under `planning/<area>/`, finished plans in `archive/`, raw output only in ignored build trees. Run `tools/development/layout.ps1` after adding or moving files.

## What this is

Ken Brakke's **Surface Evolver** 2.70a (merged from 2.30c on branch engine-2.70): an interactive program that minimizes the energy of surfaces (soap films, strings, higher-dimensional simplices) under constraints. It is roughly 180k lines of pre-ANSI-era C in `src/`. Users load a datafile (`fe/*.fe`) that describes the geometry, then drive it with a small command language at the `Enter command:` prompt.

Layout: `src/` legacy C (flat; builds `bin/evolver` and optionally `evolver-engine`), `fe/` sample datafiles and `*.cmd` scripts (`fe/README-cmd.txt`), `doc/` HTML manual read by the in-program `help`, `man/man1/evolver.1`, `gui/` Qt 6 desktop app (Editor workspace in `gui/ide/`, D-238; vendored QScintilla 2.14.1, GPL-3.0, in `gui/third_party/qscintilla/`; architecture in `gui/ARCHITECTURE.md`), `packaging/windows/` installer, `planning/` plan state (`planning/gui/STATUS.md` is authoritative for the current task; folder and naming rules in `planning/README.md`; decisions D-nnn in `planning/gui/DECISIONS.md`; frozen protocol in `planning/gui/protocol.md`), `reference/collicott-guide/` fluid-mechanics notes (index in its `README.md`; source PDF never committed), `build*/` local ignored build trees (one per toolchain; never commit).

`AGENTS.md` at the root and in `src/`, `gui/`, `fe/` and `doc/` holds the working rules and the exact build, run and validation commands; read the directory's file before editing it. This file is the architecture reference.

## Build

Commands are in `AGENTS.md` (Unix/WSL) and `gui/README.md` ("Pinned Windows kit"). Native Windows uses two toolchains with separate caches, never mixed: TDM-GCC 10.3 for engine and CLI (`build-native`), Qt 6.8.3 with MinGW-w64 GCC 13.1.0 exactly for the GUI. MSVC is not configured. Any executable change invalidates the recorded installer package hashes.

Root options: `EVOLVER_BUILD_CLI` (default ON) adds `src/`, `EVOLVER_BUILD_GUI` (default OFF) adds `gui/`. In `src/`: `EVOLVER_HEADLESS=ON` swaps `glutgraph.c` for `nulgraph.c`, defines `EVOLVER_HEADLESS` and needs neither OpenGL nor GLUT; `EVOLVER_BUILD_ENGINE=ON` adds a second `evolver-engine` target that reuses the exact `evolver` source list minus the screen backend, plus `nulgraph.c`, `bridge.c`, `geomsnap.c` and `gui/protocol/`, compiled with `-DEVOLVER_BRIDGE -DEVOLVER_HEADLESS`.

The upstream README (`doc/README-upstream.txt`) describes a hand-edited `src/Makefile`. That file is **not shipped**, so ignore those steps. The compile-time switches the README describes are still real. Pass them with `cmake -DCMAKE_C_FLAGS="..." .`:

| Define | Effect |
|---|---|
| `-DMAXCOORD=n` | Maximum ambient space dimension (default 4). Sizes static arrays everywhere. |
| `-DLONGDOUBLE` | `REAL` becomes `long double`, and math functions are remapped to their `*l` versions in `include.h` |
| `-DPTHREADS` | Multithreaded energies and quantities (`-p n` at runtime). Also required for GLUT, which draws from its own thread. |
| `-DOOGL` | geomview support (`geomgraph.c`) |
| `-DMETIS` | METIS partitioning and factoring |
| `-DMEMSTRINGS` | Allocation macros record `__FILE__`/`__LINE__` for memory debugging |
| `-DUSE_READLINE` | GNU readline at the prompt |
| `-DLONG_ID` | 64-bit element IDs (see Element IDs below) |

Sources that exist but are **not** in `src/CMakeLists.txt`: `oglgraph.c`, `xgraph.c`, `gnugraph.c` (other graphics backends), `symmetry.c` (legacy; `registry.c` now registers symmetry groups), and `tokname.c` (already appended into `ytab.c`). `nulgraph.c`, `bridge.c` and `geomsnap.c` are conditional, not unused: `nulgraph.c` replaces `glutgraph.c` under `EVOLVER_HEADLESS`, and all three are compiled into `evolver-engine`. If you add a new `.c` file, you must list it in `src/CMakeLists.txt` yourself because the build does not glob.

## Running and verifying changes

Follow the validation scope in `AGENTS.md`. Build and run only what covers the changed behavior and affected regressions. Use a full suite only when the scope of the change warrants it or the task explicitly requires it. For documentation-only changes, review the diff and check any changed links or paths.

For CLI or engine changes, run the smoke check (`cmake -P scripts/smoke.cmake`) and a scripted session on a sample that exercises the change. For numerical changes, compare energies and constraint residuals before and after with identical commands and settings. `q` returns to the datafile prompt, so send it twice:

```sh
export EVOLVERPATH=$PWD/fe:$PWD/doc
printf 'g 10\nr\ng 10\nq\nq\n' | bin/evolver -x fe/cube.fe
bin/evolver -x -f script.cmd fe/mound.fe   # -f: read commands from a file; -x: exit on the first error
```

Useful flags: `-x`/`-w` exit on the first error or warning, `-e` echoes input, `-i` keeps datafile ID numbers, `-q` converts everything to named quantities, `-d` turns on parser (yacc) debug output, `-m` turns on memory debugging, `-Z` pauses so you can attach a debugger, `-p n` sets the thread count. Choose sample files that exercise the code you touched. For example, `cube.fe`/`mound.fe` are soap films, `knotty.fe` is knot energies, `twointor.fe` is a torus model, `simplex3.fe` is the simplex model, `quad*.fe` is the quadratic model, and `100grain.fe` is a large, multi-body test.

GUI, bridge and protocol checks (real-window `--verify-*` routes, `regressions.ps1`, protocol tests, numerics) are in `gui/ARCHITECTURE.md`. Use `regressions.ps1 -Routes` to run affected GUI routes. Never substitute an offscreen/headless Qt platform for a real-graphics check.

## Speed, threads and `solve`

- `evalfast.c` compiles model formulas to derivative tapes; `quantblk.c` runs methods on blocks of elements; `meshcache.c`
  holds flat element links; `reuse.c` and `sp_keep_blocks()` (`matrix.c`) leave out repeated volume passes and Hessian setup.
- `-p n` uses `thpool.c` and `runs.c`: every thread count gives the same digits, and small surfaces run on one thread.
- `solve` (`solve.c`, manual in `doc/commands.htm`) takes Newton steps to an equilibrium and sets `solve_status`,
  `solve_steps` and `solve_decrement`.
- The GUI and interactive MCP sessions take `kDefaultEngineThreads` (`gui/engine.h`); sweeps and replays run `-p1`.
- Switches (`EVOLVER_*` environment variables) and thread rules are in `src/AGENTS.md`; the check for each file is in
  `AGENTS.md` ("Validation and completion"); speed checks are in `scripts/perf/`.

## Code conventions that matter

- **Single header.** Every `.c` file includes only `include.h`. That header does the platform `#ifdef` setup and then pulls in `model.h`, `storage.h`, `skeleton.h`, `extern.h`, `express.h`, `quantity.h`, `web.h`, `lex.h`, and `proto.h`, in that order.
- **Globals.** Most state is global. The surface itself is the one `struct webstruct web` (`web.h`). Other globals are *declared* in `extern.h` and *defined* in `variable.c`, and a new global needs both. Prototypes live in `proto.h`.
- **K&R-compatible prototypes.** Function definitions use the `ARGS`/`ARGS1`…`ARGSn` macros so they still compile when `NOPROTO` is set. New functions should follow the pattern already in the file.
- **`REAL`, not `double`.** `REAL` can be `double`, `long double`, or `float`. Use `DOUBLE` only when you really need a plain `double`.
- **Output.** Use `sprintf(msg, ...); outstring(msg);` (or `erroutstring`), not `printf`. Output can be redirected and piped.
- **Errors.** Call `kb_error(number, message, mode)` (`userio.c`). The modes are defined in `extern.h`: `UNRECOVERABLE`, `RECOVERABLE`, `WARNING`, `PARSE_ERROR`, `COMMAND_ERROR`, `DATAFILE_ERROR`, and others. Recoverable errors **`longjmp` back to the command prompt** (`jumpbuf[subshell_depth]`, or C++ `throw` when built as C++). Code after the call never runs, so do not count on cleanup that comes later in the function. Each call site has an error number, so grep for the number to find where an error message comes from.
- **Memory.** Use `mycalloc`, `kb_realloc`, and `myfree` for permanent allocations. Use `temp_calloc` and `temp_dmatrix*` for scratch space, which `temp_free_all()` releases after each command and after each error. Use `my_list_calloc(..., ETERNAL_BLOCK)` for data that lives for the whole program. These are macros, so do not call the `kb_*` functions directly.
- **Version string.** The version is in `variable.c` (`evolver_version`, plus per-platform `VERSION` strings).

## Architecture

### Element model (`storage.h`, `skeleton.h`, `web.h`)
There are five element types: `VERTEX`, `EDGE`, `FACET`, `BODY`, and `FACETEDGE`. Facetedges link facets to their edges, one per facet–edge incidence, and form the connectivity web.
- **Element IDs are packed integers, not pointers**, because storage blocks get reallocated. An ID packs the type, a valid bit, an orientation (sign) bit, and an offset. `inverse_id(id)` gives the same element with reversed orientation. `id_type`, `valid_id`, `ordinal`, and `NULLID` are defined in `storage.h`.
- Iterate with `FOR_ALL_VERTICES(v_id)`, `FOR_ALL_EDGES`, `FOR_ALL_FACETS`, `FOR_ALL_BODIES`, and `FOR_ALL_FACETEDGES`. These macros skip freed slots. `MFOR_*` variants also include MPI-imported elements.
- Read and write elements through accessors (`get_coord`, `get_fe_edge`, `get_edge_tailv`, `get_fe_facet`, …), not raw struct fields. Some are macros in `skeleton.h`, and some are functions in `inline.h`, which also have non-inline versions for builds without `INLINE`. Coordinates and user-defined attributes are **"extras" stored at runtime offsets** (`EXTRAS(type)`, `VREAL`, `FREAL`, …), so element struct layout changes at runtime.
- Almost every geometry routine branches on two settings. `web.representation` is `STRING` (1-D), `SOAPFILM` (2-D), or `SIMPLEX` (n-D). `web.modeltype` is `LINEAR`, `QUADRATIC`, or `LAGRANGE` (with `web.lagrange_order`). File names follow the same split: `string*`, `film*`/`filml`/`filmq`, `simplex.c`/`hidim.c`, `lagrange.c`, and `*l.c`/`*q.c` for linear/quadratic versions.

### Two input languages, one lexer
- `datafile.lex` → **`lexyy.c`** (flex 2.5) provides `kb_yylex()` for both datafiles and commands. It also holds the keyword tables `datafile_keywords`, `command_keywords`, `mathfunc_keywords`, `togglenames`, and `colornames`, which are sorted at runtime and searched with `bsearch`.
- `command.yac` → **`ytab.c` / `ytab.h`** (Bison 2.1, with `tokname.c` appended to the end of `ytab.c`) is the grammar for commands and expressions.
- **Generated files are committed, and CMake compiles `lexyy.c` and `ytab.c` directly with no regeneration rule.** If you edit `datafile.lex` or `command.yac`, you must regenerate the files by hand. Neither flex nor bison is part of the build, and the `%{ %}` preambles contain workarounds for those exact old tool versions, so check the output carefully. Otherwise make the same edit in both the source and the generated file.
- Datafiles are read by `initialize()` in `lexinit.c` (with overflow in `lexinit2.c`), which pulls tokens and builds `web`. `dump.c` writes the surface back out in datafile syntax, so any new datafile feature must also be dumped.

### Expressions and commands are the same tree machinery
`exparse()` (`yexparse.c`) runs `yyparse` and stores the result as `struct expnode` trees (`struct expnode` is defined in `skeleton.h`, and node types are in `express.h`/`lex.h`). Commands are trees too.
- `evaltree.c` `eval()` executes and evaluates trees. `evalmore.c` holds overflow from `eval()`. `eval_all.c` computes first derivatives and `eval_sec.c` computes second derivatives of expressions. Constraint and energy integrands need their gradients.
- `exprint.c` turns a tree back into source text. The `list`, `dump`, and procedure-listing features use it.
- `command.c` handles the interactive command interpreter, the single-letter commands (`g`, `r`, `u`, `V`, `q`, …), and `recalc()`. `tmain.c` holds `main()`, option parsing, `startup()`, and the `exec_commands()` read-eval loop. `symtable.c` and `variable.c` manage user variables and the symbol table.
- **Adding a command, keyword, or math function usually touches several files:** the token in `command.yac` (and `ytab.c`/`ytab.h`), the keyword entry in `datafile.lex` (and `lexyy.c`), node construction in `yexparse.c`, execution in `evaltree.c`/`evalmore.c`, printing in `exprint.c`, and, for math functions, derivatives in `eval_all.c`/`eval_sec.c`. Document it in `doc/*.htm`.

### Energies and named quantities (`quantity.c`, `quantity.h`)
Modern energies are "named quantities" made of **method instances**. Each method is one row of the `basic_gen_methods[]` table in `quantity.c`: name, element type, `NEED_*` flags, `SPEC_*` datafile flags, and `init`, `value`, `gradient`, `hessian`, and `cleanup` callbacks. Each callback receives a `struct qinfo` with the element's vertices and coordinates already gathered. The implementations are spread across `method1.c`–`method5.c`, `knot1-3.c`, `sqcurve*.c` (square curvature), `meanint.c`, `stringl.c`/`stringq.c`, `filml.c`/`filmq.c`, `wulff.c`, `metric.c`, and others. **To add an energy method, write the value, gradient, and hessian functions and register them in `basic_gen_methods[]`.** The older built-in energies are computed directly in `calcforc.c`. The `-q`/`-a` options convert those to named quantities.

### Iteration and optimization
The `g` command calls `iterate()` (`iterate.c`). One iteration runs:
1. `calc_energy`/`calc_force` in `calcforc.c`
2. projection onto level-set constraints and parametric boundaries (`cnstrnt.c`, `boundary.c`)
3. volume and quantity constraints, solved with Lagrange multipliers (`fixvol.c`, `calc_lagrange`/`lagrange_adjust`)
4. `move_vertices` with an optimizing scale factor, conjugate gradient, jiggling, and autopop/autochop

Second-order methods live in `hessian.c`, `hessian2.c`, and `hessian3.c`, and use sparse factorization (`sdrv.c`/`odrv.c`/`mindeg.c`/`bk.c`, or `metis.c`) plus the general linear algebra in `matrix.c`. Mesh-changing operations include refinement (`trirevis.c`, `simplex.c` for simplices), equiangulation and deletion (`modify.c`), vertex averaging (`veravg.c`), and vertex popping (`popfilm.c`, `verpopst.c`).

### Torus and symmetry
Periodic ("torus") models use `torus.c`, `torvol.c` (volumes), and `tordup.c` (duplicating the fundamental region). Quotient-space symmetry groups are registered in `registry.c`, and their implementations are in `khyp.c`, `klein.c`, `dodecGroup.c`, `quotient.c`, and similar files.

### Graphics
Graphics use a pluggable function-pointer interface declared in `extern.h`: `init_graphics`, `graph_start`, `graph_facet`, `graph_edge`, and `finish_graphics`. `graphgen.c` walks the surface (applying clipping, torus wrapping, and symmetry transforms) and calls whichever backend is active. The backends are `glutgraph.c` (the default screen display, which runs in a separate thread), `geomgraph.c` (geomview), `psgraph.c` (PostScript), `painter.c` (hidden-surface sorting for the painter's algorithm), and other file exporters.

### Desktop GUI and the engine bridge
The Qt 6 GUI in `gui/` never links the engine: the legacy C runs as an isolated `evolver-engine` process (D-003), because recoverable errors `longjmp` and must not cross C++ lifetimes. The engine owns runtime truth and publishes only complete snapshots at interpreter-safe boundaries; protocol v1 is frozen and any new state field must be optional and additive. Engine-side hooks live in `src/bridge.c` and `src/geomsnap.c` (compiled only with `EVOLVER_BRIDGE`); input still flows through the legacy prompt machinery, so never add a second parser or input path. Every GUI operation reaches the engine through `Shell::dispatch`. Full detail (transport, geometry encoding, process structure, fluid modeler, action registry, coverage, gates) is in `gui/ARCHITECTURE.md`.
