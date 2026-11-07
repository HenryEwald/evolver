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

## What this is

Ken Brakke's **Surface Evolver** 2.30c: an interactive program that minimizes the energy of surfaces (soap films, strings, higher-dimensional simplices) under constraints. It is roughly 180k lines of pre-ANSI-era C in `src/`. Users load a datafile (`fe/*.fe`) that describes the geometry, then drive it with a small command language at the `Enter command:` prompt.

- `src/`: all legacy C source, flat layout. Builds the CLI `bin/evolver` and, optionally, the headless `evolver-engine` process.
- `fe/`: sample datafiles (`*.fe`) and user command scripts (`*.cmd`; see `fe/README-cmd.txt`)
- `doc/`: the HTML manual (`syntax.htm`, `commands.htm`, `datafile.htm`, `quants.htm`, `model.htm`, …) plus `manual230.pdf`. The in-program `help` command reads these files at runtime.
- `man/man1/evolver.1`: man page (`doc/evolver.1` is a duplicate)
- `gui/`: the native Windows Qt 6 Widgets desktop application (`evolver-gui`), the Editor workspace in `gui/ide/` (D-238), the vendored QScintilla 2.14.1 in `gui/third_party/qscintilla/` (GPL-3.0, linked statically), the model/program import, IR and emit library in `gui/authoring/`, the operation inventory in `gui/commands/coverage.csv`, the offline `gui/user-guide.html`, and the `gui/protocol/` transport, schema and test fixtures. Not part of a CLI build.
- `packaging/windows/`: the per-user Inno Setup installer (`stage.ps1` builds it, `selftest.ps1` installs, checks and uninstalls it, `evolver.iss`, `NOTICES.txt`).
- `planning/gui/`: the GUI work's plan state — `STATUS.md` (current), `STATUS-history.md`, `DECISIONS.md` (D-001…), `protocol.md`, `validation.md`, `release-checklist.md`, `coverage-operational.md`/`coverage-authoring.md`, `sessions/` (one card per session), `fixtures/`, baseline transcripts, and per-card evidence under `validation/` (which also holds `regressions.ps1` and `regression-routes.txt`).
- `GUI_PLAN.md`: the approved GUI design and phase map (phases 01–24 plus authoring V01–V14). `GUI_IMPLEMENTATION_PROMPTS.md` holds the per-session start prompts.
- `planning/viewport/` and `planning/fluid/`: the post-release designs and implementation plans (modeling-grade viewport VP1–VP7, D-142; fluid modeler FM1–FM7, D-143) with their per-phase validation summaries. `MODELING_IMPLEMENTATION_PROMPTS.md` holds their per-session prompts and run order.
- `reference/collicott-guide/`: internal product knowledge. These are condensed Markdown notes on Collicott's *A Practical Guide to Surface Evolver for Problems in Fluid Mechanics and Space Flight* (2026), one file per chapter group. They cover contact-line wetting and gap integrals, the default volume and gravity methods and when they fail, mesh management, stability (critical Bond number, `eigenprobe`), critical wetting (Concus–Finn), and tanks and PMDs. `gates-and-gaps.md` maps the book's known-answer cases to fluid-modeler physics gates and lists missing features. `README.md` is the index and records the pages missing from the scan. The source PDF is not committed.
- `cmake/`: `FindMetis.cmake`. `scripts/`: `smoke.cmake` (the CMake smoke check) and `smoke.cmd`.
- `build*/` directories are local, ignored build trees (one per toolchain/cache); never commit them.

`AGENTS.md` at the root and in `src/`, `gui/`, `fe/` and `doc/` holds the
working rules; read the directory's file before editing it. This file stays
the architecture reference. GUI/engine work additionally follows
`planning/gui/` — the plan in `GUI_PLAN.md`, the accepted decisions in
`planning/gui/DECISIONS.md` and the frozen protocol v1 in
`planning/gui/protocol.md`.

## Build

On Unix, macOS, and Cygwin CMake passes `-DLINUX -DOOGL -DPTHREADS`, and on Apple it also passes `-DMAC_OS_X`. `WIN32 AND NOT CYGWIN` now passes `-DWIN32 -DWINTHREADS` and drops `alloca.c`, so a native MinGW build works; MSVC is still not configured.

```sh
cmake -S . -B build -DCMAKE_POLICY_VERSION_MINIMUM=3.5 -DCMAKE_EXPORT_COMPILE_COMMANDS=ON
cmake --build build --parallel 2
export EVOLVERPATH="$PWD/fe:$PWD/doc"
cmake -P scripts/smoke.cmake
# output: bin/evolver  (CMAKE_RUNTIME_OUTPUT_DIRECTORY is <repo>/bin no matter where you build)
```

Root options: `EVOLVER_BUILD_CLI` (default ON) adds `src/`, `EVOLVER_BUILD_GUI` (default OFF) adds `gui/`. In `src/`: `EVOLVER_HEADLESS=ON` swaps `glutgraph.c` for `nulgraph.c`, defines `EVOLVER_HEADLESS` and needs neither OpenGL nor GLUT; `EVOLVER_BUILD_ENGINE=ON` adds a second `evolver-engine` target that reuses the exact `evolver` source list minus the screen backend, plus `nulgraph.c`, `bridge.c`, `geomsnap.c` and `gui/protocol/`, compiled with `-DEVOLVER_BRIDGE -DEVOLVER_HEADLESS`.

**Native Windows (the GUI release platform).** Two toolchains, two caches, never mixed:

- Engine and CLI: TDM-GCC 10.3, `cmake -S . -B build-native -G "MinGW Makefiles" -DCMAKE_POLICY_VERSION_MINIMUM=3.5 -DCMAKE_BUILD_TYPE=Release -DEVOLVER_HEADLESS=ON -DEVOLVER_BUILD_ENGINE=ON -DEVOLVER_BUILD_GUI=OFF`. Outputs land in `build-native/bin/`.
- GUI: Qt **6.8.3** `win64_mingw` with MinGW-w64 **GCC 13.1.0** exactly (`gui/CMakeLists.txt` fails configuration with any other Windows compiler), configured with `-DEVOLVER_BUILD_CLI=OFF -DEVOLVER_BUILD_GUI=ON`. Output: `<build>/gui/bin/evolver-gui.exe`. The full PowerShell commands, including the quoted `-D` arguments, are in `gui/README.md` ("Pinned Windows kit").
- Installer: `packaging/windows/stage.ps1` stages the GUI, engine, CLI, `fe/`, `doc/`, the user guide and license notices with a SHA-256 manifest, and compiles `evolver.iss` with Inno Setup 6.7.3. Any executable change invalidates the recorded package hashes.

MSVC is still not configured.

Dependencies: OpenGL and GLUT (the screen graphics are `glutgraph.c`) and pthreads. METIS is optional. `cmake/FindMetis.cmake` searches `/opt/local`, `/usr/local`, and `/usr`, and adds `-DMETIS` if it finds METIS. METIS enables the `metis`, `kmetis`, `body_metis`, and `metis_factor` commands.

The README describes a hand-edited `src/Makefile`. That file is **not shipped**, so ignore those steps. The compile-time switches the README describes are still real. Pass them with `cmake -DCMAKE_C_FLAGS="..." .`:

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

```sh
export EVOLVERPATH=$PWD/fe:$PWD/doc     # search path for datafiles, `read` scripts, and help docs
bin/evolver fe/cube.fe                  # interactive
bin/evolver -h                          # list options
```

There is **no test suite for the legacy C engine**; `gui/protocol/` does have CTest tests (`protocol-c-codec` and the Python `protocol-v1-adversarial`/real-engine harnesses). To verify an engine change, run the smoke check (`cmake -P scripts/smoke.cmake`), then run a sample datafile through a scripted session and compare the printed energy before and after the change. `q` returns to the "Enter new datafile name" prompt, so send it twice to exit:

```sh
printf 'g 10\nr\ng 10\nq\nq\n' | bin/evolver -x fe/cube.fe
bin/evolver -x -f script.cmd fe/mound.fe   # -f: read commands from a file; -x: exit on the first error
```

GUI and bridge changes have their own checks, all run from the repository root in PowerShell:

- **Real-window routes.** Every GUI feature has a `--verify-<route> DIR` gate in `gui/verify_*.cpp`, registered in `gui/main.cpp`, which drives the production controls against the real engine (and usually an independent typed engine and a fresh CLI) and writes `checks.txt`, transcripts and captures to `DIR`. `planning/gui/validation/regressions.ps1 [-Build build-21-gui] [-Engine build-native/bin/evolver-engine.exe]` runs every route in `regression-routes.txt` (94 at the release, 107 after the viewport and fluid plans, VP7 and FM7), four at a time, with windows placed off the desktop. Never substitute an offscreen/headless Qt platform for a real-graphics check.
- **Protocol.** `ctest` in a `gui/protocol` build plus `gui/protocol/test_protocol.py` (mock engine) and `test_real_engine.py` (47 real-engine groups).
- **Numerics and coverage.** `planning/gui/validation/24-numerical.py` compares fresh CLI and bridge processes at 17 digits; `V14-coverage.py` regenerates the operational and authoring coverage reports from the CSV inventories.

Useful flags: `-x`/`-w` exit on the first error or warning, `-e` echoes input, `-i` keeps datafile ID numbers, `-q` converts everything to named quantities, `-d` turns on parser (yacc) debug output, `-m` turns on memory debugging, `-Z` pauses so you can attach a debugger, `-p n` sets the thread count. Choose sample files that exercise the code you touched. For example, `cube.fe`/`mound.fe` are soap films, `knotty.fe` is knot energies, `twointor.fe` is a torus model, `simplex3.fe` is the simplex model, `quad*.fe` is the quadratic model, and `100grain.fe` is a large, multi-body test.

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
The native Windows GUI is a separate Qt 6 Widgets/C++ application in `gui/`. It never links the engine: the legacy C runs as an isolated `evolver-engine` process (decision D-003), because recoverable errors `longjmp` and must not cross C++ lifetimes.

- **Transport.** `gui/protocol/` holds frozen protocol v1: a 12-byte big-endian header, strict UTF-8 JSON control messages and bounded binary snapshot chunks over a private loopback TCP socket, with vendored cJSON 1.7.19. `gui/protocol/schema.json` is the machine-readable shape; `planning/gui/protocol.md` carries direction, IDs, limits, states and the cancellation route. stdout and stderr stay separate transcript channels. An incompatible change needs a new negotiated major version.
- **Engine side.** `src/bridge.c` (compiled only with `EVOLVER_BRIDGE`) implements the hooks; `src/bridge.h` compiles them away for CLI builds. The call sites are deliberately few: `bridge_open`/`bridge_close` in `tmain.c`, `bridge_boundary` at the `READY_MAIN` and `NO_MODEL` boundaries, `bridge_input` in `userio.c` (and the `tmain.c` file-name prompt), `bridge_error` in `userio.c`, `bridge_model_reset` in `lexinit.c`, `bridge_cancel_point` in `iterate.c`, and `bridge_geometry` in the headless `display()` in `nulgraph.c`. Input still flows through the legacy prompt/`getstring`/MOREIN/file-stack machinery — do not add a second parser or input path.
- **Geometry.** `src/geomsnap.c` (also `EVOLVER_BRIDGE` only) captures one complete display snapshot through the ordinary `graphgen()` pipeline and `bridge.c` publishes it as the `evolver-primitives-v2` encoding (v1 was frozen in phase 08; v2, from phase 17/D-056, adds each facet corner's packed edge ID, so facet records are 240 bytes) at the same owner boundary as the state snapshot. Coordinates are model display space: after everything `graphgen` does (torus wrapping/clipping, symmetry copy expansion, slice and clip planes, tessellation, homogeneous normalization) and before the interactive camera each backend applies itself. They are a declared rendering approximation; authoritative numbers stay on the state route. `graphgen.c` now owns a shared balanced device-callback stack (`graph_callbacks_push`/`_pop`, unwound by `graph_callbacks_unwind` at `kb_error`'s recovery targets) that `display.c`'s exporters use too, so a recoverable error inside `graphgen()` cannot leave an exporter or a capture installed as the screen device.
- **Ownership.** The engine owns runtime truth. Only complete, immutable state and geometry snapshots are published, generated at interpreter-safe boundaries; partial or recovered captures are discarded. Selections use typed, oriented packed IDs plus `model_generation` and `state_revision` so a reload cannot silently retarget them. Never poll with state-changing commands such as `recalc`.
- **Windows encoding.** With `EVOLVER_BRIDGE` on Windows, `bridge_fopen`/`bridge_findfirst` macro over `fopen`/`_findfirst` and `utility.c` reads EVOLVERPATH through wide APIs, so engine paths are UTF-8. CLI codepage behavior is unchanged; this is not a general Unicode port.
- **Additive state.** Protocol v1 is frozen, but phases and cards have added *optional* state fields and capability keys (display, solver, mesh counters, constraints, element-page flags, curvature/flow/numeric settings, …). Each one is recorded in its own `protocol.md` section and decision. A new field must be optional and additive, published only at an owner boundary, and computed without changing solver state; anything else needs a new negotiated version.
- **GUI process structure.** `main.cpp` parses options (`--engine`, `--model`, `--directory`, and the `--verify-*` routes). `engine.cpp` launches and talks to the engine (`Engine::submit`); `snapshot.cpp` decodes geometry. `shell.cpp`/`shell.h` is the `QMainWindow` with every dock and `Shell::dispatch(command, origin)`, the one route by which a control, a form, the console and a program reach `Engine::submit`. `viewport.cpp` (QOpenGLWidget, GLSL 1.20) draws snapshots, picks source elements and draws the author overlay. `camera.cpp` *is* the engine's `view_matrix`: navigation reproduces `src/grapher.c`, and a finished gesture commits as `view_matrix[i][j] := value`. The viewport plan (D-142) split the viewport into units: `presentation.cpp` (the local `ViewPresentation`: style, lighting, mouse preset, perspective, Home and saved views), `scenerenderer.cpp` and `renderrules.cpp` (Studio/Legacy drawing and the engine edge/face rules), `navigation.cpp`/`navigationcontroller.cpp` (presets, pivot orbit, zoom to cursor, standard views, animation), `viewcube.cpp` (cube and triad), `sectiontool.cpp` (section plane over `clip_coeff`/`clip_view`), `viewporthud.cpp` (bottom HUD), `theme.cpp` (System/Dark/Light palette and Lucide icons through Qt6::Svg), `modeltree.cpp` (live Model tree from published state) and `contextmenus.cpp` (viewport and tree menus that call the panels' own functions). Pure logic is covered by the `evolver-gui-unit` target in `gui/tests/` (`ctest -R gui-unit`). Perspective and every presentation setting are display-only; only `view_matrix` and the section plane's engine commands reach the engine. Panels live in `workflow.cpp`, `selection.cpp`/`inspector.cpp`, `evolution.cpp`, `mesh.cpp`, `model.cpp`, `analysis.cpp`, `display.cpp`, `files.cpp`, `checkpoints.cpp`, `session*.cpp`, `startup.cpp` and `externalio.cpp`. The Editor workspace (D-238, plan `planning/ide/2026-11-04-fe-ide-plan.md`) replaced the visual Author builders, the Program dock and the Source dock: `ideshell.cpp` builds the workspace selector (Explore / Evolve, Editor, Design), and `gui/ide/` holds the QScintilla-based editor (`editorworkspace.cpp`, `feeditor.cpp`), byte-exact files (`documentstate.cpp`), the lexer, index, completion, hover, navigation, rename, lint, format and Problems, the manual index, and `programrunner.cpp`, which runs Design solves without a widget. The text is the only model; every change is one text edit, and F5 applies through `Shell::dispatch` with the origin `editor`. `gui/authoring/` stays a library (import, validation, canonical emission, Design generation). `install.cpp` resolves the engine, samples and manual in an installed layout.
- **Fluid modeler (`gui/fluid/`, D-143).** A GUI-owned `Fluid::FluidDesign` document is saved as `.evfd` JSON (`kind: "evolver-fluid-design"`, `format_version: 1`; a newer format is refused). `evaluator.cpp` evaluates design parameter expressions with the advisory evaluator (MD-2), `geometry.cpp`/`profiles.cpp` turn primitives, sketches, extrudes and revolves into faces with exact plane, cylinder, sphere, cone or torus surfaces, `mesher.cpp` meshes the free faces (vendored earcut for planar caps), `wallfields.cpp`/`poly.cpp` derive the contact-line integrals, and `generator.cpp` compiles the design into an ordinary `Authoring::ModelDocument` plus an editable `fluid_solve` program; the generated `.fe` starts with `// evolver-fluid-design <id> sha256 <hex>`. Wetted wall faces are never meshed: wetting, omitted-face volume and gravity are line integrals (MD-1). `designpanel.cpp`, `sketchpanel.cpp` and `resultspanel.cpp` are the Design workspace (local camera, Design Undo, Study Generate/Preview/Apply/Solve, Results), `report.cpp`/`results.cpp` parse the explicit `fluid_report` and convert published values to physical units, and `templates.cpp` lists the fourteen template `.fe` design documents in `gui/fluid/templates/` (authored with `--author-fluid-templates`). The redesign (R1-R6) added the sketch create/edit tools (`sketchedit*.cpp`, `sketchshapes*.cpp`), command dialogs (`commanddialog.cpp`, `designcommandmodel.cpp`, `commandsession.cpp`), the History bar (`historybar.cpp`), a view-only Design section plane (`sectionpanel.cpp`, `designsection.cpp`), wall representations Auto/Exact/Boundary/Level-set (`wallrepresentation.cpp`, `revolvedprofile.cpp`, `paramwall.cpp`) and the Film, Boundary-curve and Constraint roles (`filmgen.cpp`, `constraintrole.cpp`). Every Design document change goes through `Shell::applyDesignEdit`. The Boundary representation failed its physics gates (`planning/fluid/validation/R6.txt`); Level-set stays the default for spline walls. Coverage rows are `design.workspace`, `design.sketch` and `design.roles`. The engine stays the numerical authority; no engine, bridge or protocol change was made for the fluid modeler.
- **Capillary channels (D-235).** A closed profile extruded as a Tube wall (`dims["tube"] = "inside"`) is one `SurfaceType::Prism` face with a closed-form level set (`gui/fluid/prismwall.h`); infinite walls pin the axial mode, and concave contact constraints are `CONVEX` with gap energy. `FeatureKind::FluidShape` (`fluidshape.cpp`, `clipmesh.cpp`, Place fluid in `placefluidpanel.cpp`) builds drop, plug, sleeve, bridge and blob starts on a host wall; one active shape per host. `designchecks.cpp`/`checksmodel.cpp` are the pure Checks (errors block Generate). `interface.cpp` classifies a converged state by its contact-loop signature and `interfaceevents.cpp` raises the continuation events; both are advisory. `continuation.cpp` and `gui/mcp/existence.cpp` find existence limits; `regime.cpp` and `gui/mcp/regimerun.cpp` run regime maps in two stages (existence, then engine-free energy winners), with the Regime map panel, plot and Map view in `regimepanel.cpp`, `regimeplot*.cpp` and `regimeview*.cpp`. Templates 16 (stadium) and 17 (elliptic, Problem 5) are the examples; gates G-CC1 to G-CC11 run in `--verify-channel-physics`, the UI in `--verify-channel-authoring` and `--verify-regime-map`. The plan is `planning/fluid/2026-10-23-capillary-channels-plan.md`.
- **Defaults.** `FluidDesign::empty()` starts dimensionless (bond 0); templates and older `.evfd` files keep their stored system.
- **Physics gates.** Each fluid feature family is accepted only against a known solution or a reference datafile run in the real engine (spherical cap, `fe/mound.fe`, `fe/column.fe`, `fe/tankex.fe`, tube meniscus, bubbles, bridges), with the tolerance fixed at the first run; widening one needs a recorded reason. Candidate new gates (SP-106 partially filled sphere, θ_crit = 45° square-cylinder corner, 120° sessile cap, exact `mound.fe` wetting arithmetic) are in `reference/collicott-guide/gates-and-gaps.md`. A generated model must also replay in the plain CLI to 1e-12 relative energy (`--verify-fluid-core`, `-physics`, `-multiphase`, `-results`, `-templates`).
- **Action registry.** Every operation is one `ActionSpec` in `gui/actions.cpp`: its id (the `gui/commands/coverage.csv` row), menu, manual anchor, capability key, letter, command template and parameter schema. Menus, toolbars, action search (Ctrl+Shift+A) and the generated `ActionForm`s all build from it and send through `Shell::dispatch`. The registry never sends a bare redefinable letter; it sends the word command or the quoted `'X'` form. Capability answers come only from the engine's published map: available, no model, unavailable with a reason, or unknown.
- **Coverage.** `gui/commands/coverage.csv` (operational) and `gui/authoring/coverage.csv` (authoring constructs, `implemented_ide` since D-238) are the completion inventories. Every row is implemented and demonstrated, an alias, accurately unavailable, or a reviewed exclusion. `V14-coverage.py` publishes `planning/gui/coverage-*.md` from them.
- **State of the work.** Phases 01–24 and V01–V14 are complete: coverage is 202/202 and 80/80, the 94-route matrix passes, and the release installer is finalized locally but not published (`planning/gui/release-checklist.md`). `planning/gui/STATUS.md` is authoritative for the current phase and the next task. Phases and cards have gates with recorded evidence under `planning/gui/validation/`. Do not skip a gate or substitute a mock/headless run for a required real-engine or real-graphics check. Any executable change after the release needs matching validation and new package hashes. The post-release viewport (VP1–VP7) and fluid modeler (FM1–FM7) plans are complete; the FM7 package is rebuilt locally and unpublished. Post-release work followed `MODELING_IMPLEMENTATION_PROMPTS.md`; its gate policy (one real-window route per phase plus the full regression batch, D-142) replaces the per-card session ceremony for those phases only.
