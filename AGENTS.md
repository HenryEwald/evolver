# Working on Surface Evolver

Surface Evolver 2.70a is a legacy C application for minimizing constrained surface
energies. This repository builds the CLI `evolver`; optionally the headless
`evolver-engine` process; the native Windows Qt desktop GUI `evolver-gui`, which
drives that engine over a private protocol; and a Windows installer. It is not a
web application.

## Start here

- For implementation and bug investigations follow
  [the development workflow](planning/development/WORKFLOW.md). On Windows run
  `tools/development/session-start.ps1` first, inspect
  `tools/regression/check.ps1 -Plan` for affected GUI checks, then record the
  handoff with `tools/development/session-close.ps1`. Preserve required checks
  below and in directory instructions. No special prompt is needed.

- For MCP and agent automation, read `gui/mcp/AGENTS.md`; for research
  projects, read `research/README.md`.
- Preserve `CLAUDE.md` and any Claude configuration. It remains the detailed
  architecture reference; read the relevant sections for unfamiliar subsystems.
- Before editing a directory, read its `AGENTS.md`: `src/` for C code, `gui/` for
  the desktop application and protocol, `fe/` for models and scripts, and `doc/`
  for the manual.
- GUI and engine-bridge work also follows `planning/gui/`: `GUI_PLAN.md`,
  `STATUS.md` (current state and next task), `DECISIONS.md` (accepted decisions,
  cited as D-nnn), `protocol.md` (frozen protocol v1 and its additive fields) and
  `validation.md`. Do not redesign an accepted decision without evidence of a
  concrete incompatibility; record a new one in `DECISIONS.md`. Historical
  per-card evidence, session cards, `STATUS-history.md` and the completed
  `*_PROMPTS.md` files were pruned in the repository cleanup; recover them from
  git history (for example `git show 257c2a93:<path>`).
- For capillary-fluid modeling, the fluid modeler, physics gates, or debugging
  a fluids `.fe` file, consult `reference/collicott-guide/` (start with its
  `README.md`). It condenses Collicott's *A Practical Guide to Surface Evolver
  for Problems in Fluid Mechanics and Space Flight* (2026) into topic notes:
  wetting and gap integrals, volume and gravity methods, stability, critical
  wetting, tanks and PMDs, and a list of candidate gates. The book's own `.fe`
  files are not in `fe/`, so rebuild and run any listing before you rely on
  it. Never commit the source PDF.
- Keep changes focused and follow the surrounding legacy style. Avoid sweeping
  formatting, compiler modernization, or parser regeneration in unrelated tasks.
- Search specific source files and HTML manual pages with `rg`. Generated parser
  files and the PDF manual are poor starting points for broad exploration.

## Repository layout

- The root holds only entry points and tool configuration. Do not add files or
  folders there. Plans, handoffs, prompts and notes go in `planning/<area>/`
  as `YYYY-MM-DD-topic-kind.md`; finished ones move to that area's `archive/`.
  See `planning/README.md` for the full rules.
- Evidence goes in `planning/<area>/validation/<topic>/`. Build trees use
  `build-<purpose>/` and are ignored. Reuse an existing tree for the same
  toolchain, and remove one you created once its work is merged.
- Point any run output at a build tree or the system temporary folder, never
  the root, `fe/` or a source folder.
- `scripts/` holds checks and helpers run by hand; `tools/` holds the session,
  regression and campaign tooling.
- Run `tools/development/layout.ps1` after adding or moving files.

## Build and run

Run these commands in a Unix, macOS, WSL, or Cygwin shell at the repository root:

```sh
cmake -S . -B build -DCMAKE_POLICY_VERSION_MINIMUM=3.5 -DCMAKE_EXPORT_COMPILE_COMMANDS=ON
cmake --build build --parallel 2
export EVOLVERPATH="$PWD/fe:$PWD/doc"
cmake -P scripts/smoke.cmake
```

- Dependencies are a C compiler, CMake, OpenGL, GLUT, and pthreads. METIS is
  optional; inspect `cmake/FindMetis.cmake` when investigating detection/linking.
  On Ubuntu/WSL, install the base tools with
  `sudo apt-get update` followed by
  `sudo apt-get install build-essential cmake freeglut3-dev libgl1-mesa-dev libglu1-mesa-dev`.
- The policy override accommodates the old CMake minimum on CMake 4; it does not
  modernize the build. Older CMake may report the variable as unused.
- The executable defaults to `bin/evolver` unless `EVOLVER_OUTPUT_DIRECTORY`
  is set. Use the 2.70a CLI for terminal checks. On this Windows branch, use
  `build-native-270/bin/evolver.exe` or the current 2.70a copy at
  `bin/evolver.exe`. The compilation database goes in `build/compile_commands.json`.
- MSVC is not configured. Native Windows uses MinGW: the engine and CLI build
  with TDM-GCC 10.3 (`build-native`, `-G "MinGW Makefiles"`,
  `-DEVOLVER_HEADLESS=ON -DEVOLVER_BUILD_ENGINE=ON -DEVOLVER_BUILD_GUI=OFF`), and
  the GUI builds with Qt 6.8.3 and MinGW-w64 GCC 13.1.0 exactly
  (`-DEVOLVER_BUILD_CLI=OFF -DEVOLVER_BUILD_GUI=ON`). `gui/README.md` has the
  exact PowerShell commands. For the Unix CLI path from PowerShell, use
  `wsl -d Ubuntu` (or your installed distribution) at this checkout's Linux path.
- Keep one CMake cache per toolchain (`build-native`, a GUI build directory,
  `build` under WSL). Never mix Windows and Linux caches or the two Windows kits.
  If configuration or compilation fails, capture the actual diagnostic before
  proposing build-system changes; this old code may expose toolchain issues.
- The historical `doc/README-upstream.txt` refers to `src/Makefile`, which is absent. Use CMake.

## Validation and completion

- Run only the builds and checks needed to validate the changed behavior and
  affected regressions. Use a full suite only when the scope of the change
  warrants it or the task explicitly requires it.
- For CLI or engine changes, build the affected targets, run the CLI smoke
  check, and exercise a sample that covers the change. There is no comprehensive
  automated suite.
- The smoke check loads `fe/cube.fe`, evolves, refines, and evolves again. It checks
  successful completion and decreasing positive energy; it is not a numerical
  regression baseline. For numerical changes, compare identical commands and
  settings before/after and report energies, constraint residuals, and tolerances.
- For changes to threaded (`-p N`) code or the quantity Hessian, also run
  `cmake -P scripts/threaded-hessian.cmake`. It requires `-p1`, `-p2` and `-p4`
  to equal the serial run.
  `py -3 scripts/perf/threads.py <evolver> --small` times small surfaces by thread count (a minute, run alone).
- For engine performance work and changes that may move numbers, `scripts/perf/gate.ps1 -Level quick` (10 seconds) or
  `-Level phase` (90 seconds; build `evolver-engine` first, run alone) compares the build with a base CLI
  (`-Class identical|roundoff`, `-Base`; the default base is `build-baseline/evolver.exe`, never rebuilt).
  `gate.ps1` runs `parity.py` (physics of two builds) and `known-answers.py` (exact solutions).
  `scripts/perf/determinism.ps1 -Values -Threads 1,2,3,4,8,16` requires the same digits at every thread count.
  `scripts/perf/bench.ps1 -Base <old> -New <new> -Models a,b` times two builds (run alone).
  `scripts/perf/wsl-check.sh` builds and checks the Linux `PTHREADS` variant.
- For changes to `solve` or the Newton schedule of the fluid modeler, also run
  `py -3 scripts/perf/solve-prisms.py` (20 seconds) and
  `py -3 scripts/perf/newton-designs.py <evolver> <designs dir>` (a minute). Read the header of each for its inputs.
- For changes to `dump.c` or number printing, run
  `py -3 scripts/dump-check.py <evolver> --objects <evolver.dir> --cc <gcc>`.
  `evolver.dir` is that build's CMake object folder; it enables the failed
  write, flush, close and rename checks. Then compare the text with an older
  build: `py -3 scripts/dump-compare.py <old evolver> <new evolver>`.

  write, flush, close and rename checks.
- For changes to `parameter_file` reading, attribute functions or the `printf` formats, run
  `py -3 scripts/input-check.py <evolver>` (seconds).
- For changes to energy methods, named quantities, method instances or their Hessians, run
  `py -3 scripts/metric-check.py <evolver>` (metrics: lengths, areas, totals, gravity, threads; seconds),
  `py -3 scripts/wulff-check.py <evolver>` (crystalline integrands against exact caps and facets, seconds) and
  `py -3 scripts/method-check.py <evolver>` (force against energy, Hessian against force, moduli, conversion,
  symmetry, reload and threads on small models, seconds). Add a model for each new method or fixed entry.
  `--only GROUP|FIX` selects models; `--expect-fail FIX` checks that the model of an open entry still fails.
- For changes to `fixvol.c`, `kusner.c` (`approx_curv`), the metric of `hessian3.c`, `write_hessian()` or attribute
  functions, run `py -3 scripts/crash-check.py <evolver>` (small models of former crashes with their right results, seconds).
- For changes to symmetry groups (`quotient.c`, `dodecGroup.c`, `khyp.c`, `torus.c`, `registry.c`) or `wrap_vertex`, run
  `py -3 scripts/symmetry-check.py <evolver>` (composing, inverting and applying wraps in every group, seconds). A new
  group needs a line in its `groups()`.
- For changes to film popping (`popfilm.c`), run `py -3 scripts/pop-check.py <evolver>` (small films popped at one edge,
  then links, fixed vertices, constraints and area, seconds) and `scripts/meshcache-check.py`.
- For changes to settings, toggles or `reset_web()`, run
  `py -3 scripts/settings-check.py <evolver>` (dump, reload and next model, seconds).
- For changes to `exprint.c` or operator precedence in `command.yac`, run
  `py -3 scripts/expression-check.py <evolver>` (print, reload and compare values, seconds).
- For changes to the `solve` command or how the lexer finds it (`solve_is_name()` in `datafile.lex`), run
  `py -3 scripts/solve-check.py <evolver>` (syntax, dumps, user names `solve`, status variables, seconds).
  `py -3 scripts/perf/solve-cases.py <evolver> --out <dir>` compares it with `g` on known answers and research models (minutes).
- For changes to `sp_block_place()`, `sp_hash_end()`, `hessian_init()`, `mindeg.c` or anything that fills a Hessian, run
  `py -3 scripts/hess-reuse-check.py <evolver>` (`EVOLVER_HESS_REUSE=off`, `on` and `check` give the same bytes, half a
  minute; `--all` in minutes) and `py -3 scripts/hessian-check.py <old evolver> <evolver>` (the matrix, half a minute;
  `--threads 8` for the new one in threads).
- For changes to `iterate.c`, `reuse.c` or the autopop code, run
  `py -3 scripts/iterate-check.py <evolver>` (step choice, rollback and volume passes left out, seconds).
- For changes to `reverse_orientation`, string body assignment or facetedge links, run
  `py -3 scripts/orientation-check.py <evolver>` (links, control points, areas and volumes, two seconds).
- For changes to the simplex model, the Lagrange order or the facet reader in `lexinit.c`, run
  `py -3 scripts/simplex-check.py <evolver>` (vertex counts, reversal, control points of a new order, three seconds).
- For changes to body assignment, constraint or boundary content integrals, or `content_rank`, run
  `py -3 scripts/content-check.py <evolver>` (volumes against exact values and a fresh load, seconds).
- For changes to powers in `yexparse.c`, `evaltree.c`, `eval_all.c` or `eval_sec.c`, run
  `py -3 scripts/power-check.py <evolver> --objects <evolver.dir> --cc <gcc>` (values, gradients and Hessians
  against differences and exact values, seconds).
- For changes to `asinh`, `atanh`, `tanh`, `asin` or `acos` in the same files, run `scripts/inverse-check.py` with the
  same arguments (seconds).
- For changes to `idiv`, `imod`, `%`, `log`, division or constant folding in the same files, run
  `scripts/constant-check.py` with the same arguments (literals against run-time values, seconds).
- For changes to element attributes or to `&&`, `||` and `not` in the same files, run `scripts/attribute-check.py` with
  the same arguments (derivatives, forces and Newton steps, seconds).
- For changes to elliptic integrals in `userfunc.c` or the same files, run `scripts/elliptic-check.py` with the same
  arguments (values, gradients and Hessians against quadrature, seconds).
- For changes to `evalfast.c`, `quantblk.c` or block functions of methods, or to any operation in `eval()`, `eval_all()` or `eval_second()`, run `scripts/formula-check.py` with the
  same arguments (compiled formulas against the tree, on random formulas and the benchmark models, seconds).
- For changes to `gap_edge()` in `method4.c`, or to edges and body volumes in `hessian3.c`, run `scripts/gap-check.py`
  with the same arguments (gap energy derivatives on seven walls, and `hessian` with and without conversion, two seconds).
- For changes to `edge_constr_hessian()` or the Hessian of constraint energy, run
  `py -3 scripts/integrand-check.py <evolver>` (the matrix against differences of the force on straight and curved walls,
  linear and quadratic edges, with and without conversion, three seconds).
- For changes to `sqcurve.c`, `sqcurve2.c` or the curvature toggles, run
  `py -3 scripts/curvature-check.py <evolver>` (forces against differences of the energy, a second).
- For changes to the hooke methods in `method1.c`, run `py -3 scripts/spring-check.py <evolver>`
  (exact energies, forces and stiffnesses, a second).
- For changes to edge length, circular arc or spherical arc methods in `method1.c`, run `py -3 scripts/arc-check.py <evolver>`
  (lengths, areas, forces and Hessians of single edges against 50-digit values, two seconds).
- For changes to `K` (`skinny()` and its histogram in `trirevis.c`) or to vertex valence, run
  `py -3 scripts/element-check.py <evolver>` (angles, cutoffs, valence derivatives, a second).
- For changes to `project_v_constr()` in `cnstrnt.c`, run `py -3 scripts/corner-check.py <evolver>`
  (vertices on more one-sided constraints than dimensions, a second).
- For changes to `delete_edge()` or unstarring, run `py -3 scripts/edge-delete-check.py <evolver>`
  (mesh consistency after deleting edges of the samples and fluid templates, five seconds).
- For changes to mesh operations, element storage, `top_timestamp` or `meshcache.c`, run
  `py -3 scripts/meshcache-check.py <evolver>` (the topology cache against the live links, seconds).
- For changes to `prompt()`, `getstring()`, `rawinput()` or the command history, run
  `py -3 scripts/long-line-check.py <evolver>` (commands of 150 to 120,000 characters from every source, a second).
- For a custom session: `printf 'g 10\nr\ng 10\nq\nq\n' | bin/evolver -x fe/cube.fe`.
  Send `q` twice: once leaves the surface and once exits the datafile prompt.
  Avoid graphics commands during unattended validation.
- For GUI, protocol or bridge changes, follow `gui/AGENTS.md`. Build the
  targets needed for the selected checks. When GUI behavior changes, run its
  real-window `--verify-*` route and the affected regression routes. Use
  `regressions.ps1 -Routes` to select those routes. Record compact evidence
  (`checks.txt`, summaries) under `planning/gui/validation/` and keep raw
  route output untracked. For bridge changes, also verify that the CLI smoke
  check still passes with unchanged output.
- For documentation-only changes, review the diff and check any changed links
  or paths.
- Run `git diff --check`; report what changed, checks actually run, and any missing
  tools or failed checks. Do not describe blocked validation as passing.

## Code review rules

Prioritize numerical correctness, topology/orientation validity, cleanup across
recoverable errors, parser/source consistency, and compatibility with existing
datafiles. See `src/AGENTS.md` for concrete invariants. For GUI changes, also
check that the engine stays the single source of truth, every model change goes
through the shared dispatcher, and protocol additions stay optional and additive
(`gui/AGENTS.md`).
