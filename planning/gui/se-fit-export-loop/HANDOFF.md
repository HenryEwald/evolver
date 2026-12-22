<!--
Handoff template. Every session overwrites this whole file at the end and keeps
these sections. Keep it under about 150 lines. History goes in LEDGER.md,
checks.txt, INTEGRATION.md and commit messages.
STATUS is one of CONTINUE, DONE, BLOCKED (see GOAL.md "Definition of done").
-->
STATUS: CONTINUE

## Session
Session 1 (2026-12-22) ended at the soft context wind-down. Next is session 2.

## Where things stand
- Worktree `evolver-se-fit-export`, branch `claude/se-fit-export`.
- `build-native` configured and built (TDM-GCC 10.3, headless + engine);
  smoke check passed. CMake writes `evolver.exe`/`evolver-engine.exe`
  straight into repo `bin/` (EVOLVER_OUTPUT_DIRECTORY), so they are current.
- `build-gui` configured; a background `cmake --build build-gui --parallel 4`
  was at ~29% when the session ended. It may have finished or been killed:
  check `build-gui/build.log` tail, rerun the build (same PATH as
  `gui/README.md` "Pinned Windows kit") and copy `evolver-gui.exe`,
  `evolver-gui-unit.exe` (and `evolver-mcp.exe` if rebuilt) from
  `build-gui/gui/bin/` to `bin/` with `cmp`.
- Inventory done and in LEDGER.md "Inventory". E1 design recorded as
  D-EXP-1 / D-EXP-2 in LEDGER.md "Decisions" (not yet coded; move them to
  `DECISIONS-EXPORT.md` when the code lands).
- E1-E5 code: not started. Screens 12, 13: not started.
- Uncommitted work: none.

## Next
1. Finish/verify the GUI build, run `ctest --test-dir build-gui -R gui-unit`
   as the baseline (Qt kit on PATH), copy exes to `bin/`.
2. E1 core: `gui/export/stlexport.{h,cpp}` per D-EXP-1 plus
   `gui/tests/test_stlexport.cpp` (fixture pages for a unit cube: 24
   triangles, volume 1; reversed body; open film loops; degenerate; stale
   identity; failed write keeps destination via AtomicWrite writer hook;
   read back with `Cad::readStl`). Register in `gui/CMakeLists.txt`.
3. Live paging hook (D-EXP-2) and the Results "Export STL" tab matching the
   Screen 12 dock (Source, Selection, Scale, Precision, Output preview:
   triangles, open boundaries, walls; open-film warning + acknowledgement
   checkbox; Cancel, Save STL...).
4. `--verify-stl-export DIR` route: cube.fe -> 24, `r` -> 96 triangles,
   parse back with an independent stdlib Python reader (write it under
   `planning/gui/validation/se-fit-export/`, tolerances fixed first), compare
   with CLI `fe/stl.cmd` output; cat.fe open film acknowledgement; stale
   source; failed write. Register route in CMake, main.cpp,
   regression-routes.txt; update INTEGRATION.md for shared files.
5. Then retained mesh (HeadlessWorkspace on a .dmp), E2, E3-E5.

## Needs the user
- Final visual approval of Screens 12 and 13 later.

## Facts the next session needs
- Canonical DPR 1 on this 150% desktop uses `QT_SCALE_FACTOR=0.6666666667`.
- Codex works concurrently in the main checkout: `-j 4`, off-desktop windows.
- Facet page fields: `corners[].vertex.id`, `front_body.id`/`back_body.id`
  (`null: true` when none); vertex `coordinates` decimal strings
  (`src/bridge.c:1020-1135`). State values: `representation`, `model_type`,
  `space_dimension`; torus/symmetry in `capabilities.torus/symmetry_group`.
- Screen 12 mockup crop: `build-gui/sefx/12-dock.png` (untracked).
- numpy-stl and trimesh are not installed; use a stdlib Python reader.

## Warnings
- Never touch the main checkout or the original se-fit relay.
