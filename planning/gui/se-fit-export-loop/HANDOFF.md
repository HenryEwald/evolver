<!--
Handoff template. Every session overwrites this whole file at the end and keeps
these sections. Keep it under about 150 lines. History goes in LEDGER.md,
checks.txt, INTEGRATION.md and commit messages.
STATUS is one of CONTINUE, DONE, BLOCKED (see GOAL.md "Definition of done").
-->
STATUS: CONTINUE

## Session
Session 3 (2026-12-22) ended at the soft context wind-down. Next is session 4.

## Where things stand
- Worktree `evolver-se-fit-export`, branch `claude/se-fit-export`.
- E1 core + unit suite DONE (s2, `gui/tests/test_stlexport.cpp`, 57 PASS).
- E1 live reader + Results dock tab CODED AND BUILT, NOT VERIFIED (s3):
  `gui/export/stlexportpanel.{h,cpp}` (`StlExportController::of(shell)`,
  `read()`, `cancel()`, `setOptions()`, `setAcknowledged()`,
  `saveBlocked()`, `saveTo(path,&why)`, `saveInteractive()`, hooks
  `choosePath` and `writer`, `buildView()`); Shell hooks
  `exportStateChanged`/`exportQueryInFlight`; tab "Export STL" in
  `fluid/resultspanel.cpp`. Widget objectNames are in the LEDGER s3 entry.
  It has never run: the first route run may expose bugs (for example whether
  `stateRevision` stays fixed while paging, or Shell's own handler reacting
  to the export's element page).
- `bin/evolver-gui.exe` = s3 build (cmp). `bin/evolver-gui-unit.exe` = s2
  build, still current (unit target compiles none of the s3 files).
  `bin/evolver.exe`, `bin/evolver-engine.exe` = s1 builds.
- E2-E5, Screens 12/13: not started.
- Uncommitted work: none.

## Next
1. `--verify-stl-export DIR` route in new `gui/export/verify_stlexport.cpp`:
   add `int verifyStlExport(Shell&,Engine&,const QString&)` declaration
   (pattern: shell.h:1280 list), a row `{"stl-export", verifyStlExport,
   Parallel, Cube, Verify},` at the end of `gui/verificationroutes.inc`,
   the source in the `evolver-gui` target (CMake tail), and the route name in
   `planning/gui/validation/regression-routes.txt`. Launch as
   regressions.ps1 does: `--engine bin/evolver-engine.exe --model fe/cube.fe
   --directory . --verify-stl-export DIR -qwindowgeometry 1280x800+-4000+-4000`.
   Open the dock with `shell.showDesignPanel("Results")`, pick the tab in
   `QTabWidget "fluidResultsTabs"`, drive the controller and the buttons
   programmatically (`click()`, `setChecked`, no global input). Planned
   checks: cube.fe 24 triangles, body 1 closed, volume vs engine-published
   `bodies[0].volume`, bounds [0,1]^3; save ASCII 17 digits, binary, scale 10
   mm and AllFacets; cancel during read frees the slot (second read works);
   `choosePath` returning "" writes nothing; failing `writer` keeps an
   existing destination byte-identical; `r` -> stale, refused save keeps
   destination, reread 96; `reverse_orientation facet[1]` -> body still +1,
   reversed count 1, AllFacets shows inconsistent edges; `g 1` -> stale;
   `openModel(fe/cat.fe)` -> Free facets, 2 loops, walls > 0, Save disabled
   until ack, then saved. Write `expected.json` (engine values) beside the
   STLs and grab the dock (`dock->grab()`) for Screen 12 evidence.
2. Independent stdlib reader `planning/gui/validation/se-fit-export/stl_reader.py`
   (ASCII + binary; tolerances fixed BEFORE first run: ASCII-17 coords
   1e-12 rel, volume 1e-12 rel; binary 1e-6 abs, volume 1e-5 rel; CLI %f
   5e-7 abs). Checks count, signed volume, bounds, boundary loops, directed
   edge consistency, normal vs vertex winding; compares cube AllFacets with
   CLI `fe/stl.cmd` output (bash: `printf 'read "fe/stl.cmd"\nstl >>>
   "out.stl"\nq\nq\n' | bin/evolver.exe -x fe/cube.fe`). Record in
   `planning/gui/validation/se-fit-export/checks.txt`, update INTEGRATION.md.
3. Fix whatever the route finds, rebuild evolver-gui, copy to `bin/` (cmp).
4. Retained mesh (HeadlessWorkspace on a .dmp, sha256 identity) as a second
   Source entry; then E2; then E3-E5 (verify first).

## Needs the user
- Final visual approval of Screens 12 and 13 later.

## Facts the next session needs
- gui has NO AUTOMOC: a Q_OBJECT header needs `qt6_wrap_cpp`.
- Git Bash sed drops CRs; fine (autocrlf, repo stores LF). Never run
  `py -3 -` (hangs on stdin even with a heredoc); write a .py file.
- Canonical DPR 1 on this 150% desktop uses `QT_SCALE_FACTOR=0.6666666667`.
- Codex works concurrently in the main checkout: `-j 4`, off-desktop windows.
- Build: `PATH=/c/Qt/Tools/mingw1310_64/bin:/c/Qt/6.8.3/mingw_64/bin:$PATH
  cmake --build build-gui --target evolver-gui -j 4 > log`; output
  `build-gui/gui/bin/evolver-gui.exe`.
- ctest gui-unit needs the same PATH; full run ~6 min; one suite:
  `evolver-gui-unit.exe SuiteName`.
- Facet page: `corners[].vertex.ordinal`, `front_body`/`back_body`;
  vertex `coordinates` decimal strings. Bridge `front_body` =
  get_facet_body(f), the body the normal points out of.
- Published values: `representation` (soapfilm/string/simplex),
  `model_type`, `space_dimension`, `capabilities.torus`,
  `capabilities.symmetry_group`, `counts.facets`; Shell `loadedModelPath`.
- numpy-stl and trimesh are not installed; use a stdlib Python reader.

## Warnings
- Never touch the main checkout or the original se-fit relay.
