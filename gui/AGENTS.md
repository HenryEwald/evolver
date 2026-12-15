# Desktop GUI guidance

`gui/` is the native Windows Qt 6 Widgets application `evolver-gui` and the
`protocol/` transport it shares with the engine. Read `ARCHITECTURE.md` for the
architecture, `README.md` for the build
and the per-phase behavior, and `../planning/gui/STATUS.md` for the current
state and the next task. `../planning/gui/DECISIONS.md` records why things are
the way they are; cite a decision (D-nnn) rather than re-arguing it.

## Rules that hold everywhere

- **The engine is the only numerical authority.** The GUI never links the C
  engine (D-003), never evaluates Evolver expressions, never re-derives a
  coordinate and never repeats a transformation the geometry manifest says
  `graphgen` already applied. Every number it shows or edits comes from the
  state route as a round-trippable decimal string. Display floats in a
  snapshot are a rendering approximation only.
- **One route to the engine.** A button, a form, the console and a program all
  go through `Shell::dispatch(command, origin)` and then
  `Engine::submit`, and are recorded in History. Camera navigation sends
  nothing (D-276); the only unrecorded text is its sync in front of a
  view-reading command. Do not add a second input path
  or a command the user cannot see.
- **One description per operation.** Add an operation as an `ActionSpec` in
  `actions.cpp`, with its `commands/coverage.csv` row id, local manual anchor,
  capability key and exact command template. Menus, search and forms build from
  it. Never send a bare redefinable letter; use the word command or `'X'`.
- **Capabilities come from the engine.** Enable, disable or explain a control
  from the published capability map. An unavailable control stays visible with
  the engine's reason; an unpublished key is "unknown", not disabled.
- **Selections are identities, not indices.** Use the packed, oriented source
  ID with `model_generation` and `state_revision`. Reconfirm after a revision
  change and refuse stale, forged or wrong-type captures; never widen a
  selection-scoped command to the whole model.
- **No polling with side effects.** Never refresh state with `recalc`, a
  `print` of a model expression or any other command that changes solver state.
  Explicit reads are user actions and clear on the next revision.
- **The camera is `view_matrix`.** `camera.cpp` reproduces `src/grapher.c` and
  the legacy orthographic window. A drag previews locally and commits once, at
  the gesture's end, as `view_matrix[i][j] := value`. A purely local
  presentation setting must be labelled as such and must not leak into the
  engine camera.
- **Protocol v1 is frozen.** Additions are optional, additive fields or
  capability keys, documented in `../planning/gui/protocol.md` and
  `protocol/schema.json`, with a decision entry. A geometry layout change needs
  a new encoding name that the client accepts beside the old one.
- **Documents are not the simulation.** Author and Program documents have their
  own Undo; Preview uses a disposable engine; Apply is an explicit reload.
  Checkpoints restore a validated subset and are never described as Undo.

## Build

Use the pinned kit only: Qt **6.8.3** `win64_mingw` with MinGW-w64 **GCC
13.1.0** (`CMakeLists.txt` refuses any other Windows compiler), C++17, desktop
OpenGL 2.1 or newer. The engine is a separate TDM-GCC 10.3 build
(`build-native`). Keep separate caches and do not put the two kits' runtime
DLLs on the same PATH. Commands are in `README.md` ("Pinned Windows kit").

List every new `.cpp` in `CMakeLists.txt`; the build does not glob. Match the
surrounding style: C++17 and Qt types, comments that say which engine source or
decision a behavior reproduces, and no new third-party dependency without a
decision entry.

## Verification

- Every feature has a real-window gate: a `verify_<name>.cpp` with a
  `--verify-<name> DIR` option, listed in `CMakeLists.txt` and
  appended once to `../planning/gui/validation/regression-routes.txt`.
  For a standard delayed Shell/Engine handler, add a row to
  `verificationroutes.inc` with scheduling, fixture and workspace policy.
  Keep special setup and harness options in `main.cpp`. Pair a focused unit
  at the feature owner with its closest real route. A gate
  drives the production controls against the real engine and, where it
  applies, compares an independent typed engine and a fresh CLI. A route that
  must stay out of the matrix (alias, child process, separate harness) goes
  in `route-exceptions.txt` with its reason instead. `route-inventory.ps1`
  checks main.cpp, CMake, the runner and both lists, and must report 0 errors.
- A route writes at least one `PASS` line to `DIR/checks.txt`, and returns
  from the event loop normally; `main.cpp` then appends `ROUTE-EXIT <code>`,
  which the runner requires. Each route gets a fresh settings store in
  `DIR/settings`, so never rely on the user's preferences or on another route's.
- Pure logic (presentation, camera and navigation, cube, render rules,
  section, theme, Model tree, fluid design, mesher, generator, sketch solver,
  units, report, results and templates) has unit tests in `tests/`, built as the
  `evolver-gui-unit` target. Run them with
  `ctest --test-dir <gui build> -R gui-unit --output-on-failure`; list a new
  test file and any logic source it needs on that target in `CMakeLists.txt`.
- A route that asserts pixel colours pins the Legacy presentation at its start
  (`shell.viewport->setPresentation(ViewPresentation::legacy())`, viewport
  design VD-5) so its evidence stays comparable with the phase-17 picture;
  keep probes in fill interiors, at least 2 px from an edge, since
  multisampling changes edge pixels. Studio is the default and is never the
  basis of a pixel comparison.
- Run `../planning/gui/validation/regressions.ps1` (every route in
  `regression-routes.txt`, 107 after FM7, off-desktop windows) for the
  affected routes or the full matrix. Run windows off the
  desktop (`-qwindowgeometry 1400x900+-4000+-4000`) or minimized, never over
  the user's screen. Routes that need keyboard focus run serially. Retries
  are off by default; a route that passes only on `-Retry` is reported
  FLAKY, not PASS, and its failed attempts stay in the output folder.
- Never use the offscreen or minimal Qt platform, a software renderer or the
  mock engine for a check that requires real graphics or the real engine.
  Report blocked or headless-only validation as exactly that.
- Fluid modeler (`fluid/`): designs are `.evfd` JSON (`kind:
  "evolver-fluid-design"`, `format_version: 1`) and generate ordinary
  datafiles whose first line names the design ID and its SHA-256. Wetted wall
  faces are never meshed; their energy, volume and gravity are contact-line
  integrals. A physics change is accepted only by a known-solution or
  reference-datafile gate in the real engine with its tolerance fixed at the
  first run, plus a fresh CLI replay at 1e-12 relative energy. Candidate
  known-solution cases, wall-integral derivations and modeling pitfalls are in
  `../reference/collicott-guide/` (start with `gates-and-gaps.md`). Templates in
  `fluid/templates/` are authored with `--author-fluid-templates DIR` through
  the Design controls, not by editing JSON.
  Every Design document change goes through `Shell::applyDesignEdit(after,
  what, mergeId)`; a command dialog (`fluid/commanddialog.cpp`) previews through
  `Shell::previewDesign` and commits one Undo entry on OK. The History bar and
  Section panel are siblings inside `viewportCentre`; never reparent the
  viewport. New `FluidDesign`/`Sketch` JSON keys are written only when they differ
  from their default. The Boundary wall representation failed its physics gates
  (Level-set is the default for spline walls); do not enable it by default without
  a new passing gate. Coverage rows `design.workspace`, `design.sketch` and
  `design.roles`.
- Protocol changes: `ctest` in a `gui/protocol` build, `protocol/test_protocol.py`
  and `protocol/test_real_engine.py`.
- Record evidence under `../planning/gui/validation/<card>/` with
  `checks.txt`, keep failed first attempts, and update `STATUS.md` and, when a
  row changes, the coverage CSVs (regenerate with
  `../planning/gui/validation/V14-coverage.py`). Commit compact text evidence;
  raw transcripts and captures stay untracked under the build tree, as
  `regressions.ps1` does. Earlier per-card evidence and most session cards were
  pruned in the repository cleanup and are in git history
  (`git show 257c2a93:<path>`); keep the files that verify routes and
  `V14-coverage.py` still read (fixtures, prior `checks.txt`, engine-rules).
- User-visible behavior changes update `README.md` and `user-guide.html`.
  An executable change after the release also needs a new package build and
  hashes (`../packaging/windows/stage.ps1`, `selftest.ps1`).
