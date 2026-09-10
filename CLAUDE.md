# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

## What this is

Ken Brakke's **Surface Evolver** 2.30c: an interactive program that minimizes the energy of surfaces (soap films, strings, higher-dimensional simplices) under constraints. It is roughly 180k lines of pre-ANSI-era C in `src/`. Users load a datafile (`fe/*.fe`) that describes the geometry, then drive it with a small command language at the `Enter command:` prompt.

- `src/`: all source code, flat layout, single executable
- `fe/`: sample datafiles (`*.fe`) and user command scripts (`*.cmd`; see `fe/README-cmd.txt`)
- `doc/`: the HTML manual (`syntax.htm`, `commands.htm`, `datafile.htm`, `quants.htm`, `model.htm`, …) plus `manual230.pdf`. The in-program `help` command reads these files at runtime.
- `man/man1/evolver.1`: man page (`doc/evolver.1` is a duplicate)

## Build

CMake only handles Unix, macOS, and Cygwin. On those platforms it passes `-DLINUX -DOOGL -DPTHREADS`, and on Apple it also passes `-DMAC_OS_X`. Native Windows/MSVC builds need `WIN32`/`MSC` defines that CMake never sets. Use WSL or Cygwin on Windows.

```sh
cmake . && make            # in-source build; .gitignore expects this (CMakeFiles*, CMakeCache.txt, Makefile, bin/*)
# output: bin/evolver  (CMAKE_RUNTIME_OUTPUT_DIRECTORY is <repo>/bin no matter where you build)
```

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

Sources that exist but are **not** in `src/CMakeLists.txt`: `oglgraph.c`, `xgraph.c`, `nulgraph.c`, `gnugraph.c` (other graphics backends), `symmetry.c` (legacy; `registry.c` now registers symmetry groups), and `tokname.c` (already appended into `ytab.c`). If you add a new `.c` file, you must list it in `src/CMakeLists.txt` yourself because the build does not glob.

## Running and verifying changes

```sh
export EVOLVERPATH=$PWD/fe:$PWD/doc     # search path for datafiles, `read` scripts, and help docs
bin/evolver fe/cube.fe                  # interactive
bin/evolver -h                          # list options
```

There is **no test suite**. To verify a change, run a sample datafile through a scripted session and compare the printed energy before and after the change. `q` returns to the "Enter new datafile name" prompt, so send it twice to exit:

```sh
printf 'g 10\nr\ng 10\nq\nq\n' | bin/evolver -x fe/cube.fe
bin/evolver -x -f script.cmd fe/mound.fe   # -f: read commands from a file; -x: exit on the first error
```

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
