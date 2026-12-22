<!--
Handoff template. Every session overwrites this whole file at the end and keeps
these sections. Keep it under about 150 lines. History goes in LEDGER.md,
checks.txt, INTEGRATION.md and commit messages.
STATUS is one of CONTINUE, DONE, BLOCKED (see GOAL.md "Definition of done").
-->
STATUS: CONTINUE

## Session
Session 2 (2026-12-22) ended at the soft context wind-down. Next is session 3.

## Where things stand
- Worktree `evolver-se-fit-export`, branch `claude/se-fit-export`.
- `build-native` built (s1); `bin/evolver.exe`, `bin/evolver-engine.exe` current.
- gui-unit baseline PASS (361 s) before any E1 code (checks.txt s2).
- E1 core DONE and unit-tested: `gui/export/stlexport.{h,cpp}` (pages ->
  Source, `plan()`, ASCII/binary writers, sidecar, `save()` with identity,
  acknowledgement and AtomicWrite guards) + `gui/tests/test_stlexport.cpp`
  (six suites, 57 PASS). Registered at the tail of `gui/CMakeLists.txt`.
- `bin/evolver-gui-unit.exe` updated (cmp). `evolver-gui` NOT rebuilt since
  s1: its source list now includes stlexport.cpp (nothing calls it yet), so
  `bin/evolver-gui.exe` is the s1 build. Rebuild it with the next GUI change.
- E1 live reader, Results "Export STL" tab and route: not started (design
  in LEDGER.md s2 entry). E2-E5, Screens 12/13: not started.
- Uncommitted work: none.

## Next
1. Live reader + dock per the LEDGER s2 design: new
   `gui/export/stlexportpanel.{h,cpp}` with a persistent
   `StlExportController` (QObject child of Shell) and a view rebuilt into a
   third Results tab "Export STL" (`gui/fluid/resultspanel.cpp:228`). Screen 12
   layout (`build-gui/sefx/12-dock.png`): Source, Selection (bodies, Free
   facets, All facets), Scale (+ unit label), Precision (ASCII 6-17 digits /
   binary), Output preview (triangles, open boundaries, walls, winding, signed
   volume, bounds), open-film warning + "Export as an open film" checkbox,
   Cancel, Save STL... (disabled with reason until acknowledged or when
   stale). Shell hook: `exportStateChanged`, `exportQueryInFlight`
   (shell.h, shell.cpp:1487, inspector.cpp:168). Save path hook overridable
   for routes; `TestWritePolicy::writeRefused` first.
2. `--verify-stl-export DIR` route (new `gui/export/verify_stlexport.cpp`):
   cube.fe -> 24, `r` -> 96 triangles, body 1 volume 1; independent stdlib
   Python reader under `planning/gui/validation/se-fit-export/` (tolerances
   fixed first); compare with CLI `fe/stl.cmd`; cat.fe open-film
   acknowledgement; stale source after `g 1`; failed write keeps destination;
   cancel. Register in CMake, main.cpp, regression-routes.txt;
   update INTEGRATION.md. Off-desktop windows, `-j 4`.
3. Rebuild evolver-gui and evolver-gui-unit, copy both to `bin/` with cmp.
4. Retained mesh (HeadlessWorkspace on a .dmp, sha256 identity), then E2,
   then E3-E5 (verify first).

## Needs the user
- Final visual approval of Screens 12 and 13 later.

## Facts the next session needs
- Canonical DPR 1 on this 150% desktop uses `QT_SCALE_FACTOR=0.6666666667`.
- Codex works concurrently in the main checkout: `-j 4`, off-desktop windows.
- ctest gui-unit needs `C:/Qt/Tools/mingw1310_64/bin;C:/Qt/6.8.3/mingw_64/bin`
  on PATH; full run ~6 min. A single suite: `evolver-gui-unit.exe SuiteName`.
- Facet page: `corners[].vertex.ordinal`, `front_body`/`back_body` refs
  (`null: true` when none); vertex `coordinates` decimal strings
  (`src/bridge.c:1020-1135`). StlExport keys vertices by ordinal.
- Orientation: bridge `front_body` = get_facet_body(f), the body the facet
  normal points out of (cube.fe face 1: normal -y, body interior +y).
- numpy-stl and trimesh are not installed; use a stdlib Python reader.
- In Git Bash never run `python -` (hangs on stdin); use `py -3`.

## Warnings
- Never touch the main checkout or the original se-fit relay.
