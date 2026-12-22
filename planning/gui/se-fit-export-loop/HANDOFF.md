<!--
Handoff template. Every session overwrites this whole file at the end and keeps
these sections. Keep it under about 150 lines. History goes in LEDGER.md,
checks.txt, INTEGRATION.md and commit messages.
STATUS is one of CONTINUE, DONE, BLOCKED (see GOAL.md "Definition of done").
-->
STATUS: CONTINUE

## Session
Session 4 (2026-12-22) ended at the soft context wind-down. Next is session 5.

## Where things stand
- Worktree `evolver-se-fit-export`, branch `claude/se-fit-export`, last commit
  46caa6a3 (s4).
- E1 current-revision export DONE and verified (s4): `--verify-stl-export`
  (`gui/export/verify_stlexport.cpp`) 55 PASS; independent reader
  `planning/gui/validation/se-fit-export/stl_reader.py` (`check DIR`,
  `compare GUI CLI`, `report FILE`) 66 PASS on the route output + CLI
  `fe/stl.cmd` comparison PASS. Evidence in checks.txt s4.
- E1 still missing: retained mesh source (plan card E1 "current revision or
  retained mesh"). Screen 12 visual captures not started.
- `bin/evolver-gui.exe` = s4 build (cmp, sha256 695d10e18cb39cee...).
  `bin/evolver-gui-unit.exe` = s2 build (unit sources unchanged since; only a
  shell.h declaration was added, so rebuild it with the next unit change).
  `bin/evolver.exe`, `bin/evolver-engine.exe` = s1 builds.
- E2-E5, Screen 13: not started.
- Uncommitted work: none.

## Next
1. Retained mesh as a second Source entry: `stlExport_source` combo gets
   "Saved mesh..." (pick a .dmp/.fe); read it through `Mcp::HeadlessWorkspace`
   (`queryElements`, see `gui/mcp/tools_export.cpp:132` paging pattern) into
   `StlExport::Source{kind="retained"}` with `sha256` of the file;
   `StlExport::staleReason` already compares the retained sha (unit-tested,
   s2). The live engine must stay untouched (assert revision unchanged).
   Extend the route: dump cube after `r` (`dump "x.dmp"`), load as retained,
   96 triangles, modify the file -> stale, save refused; rerun reader.
2. Screen 12 captures: approved refs `planning/gui/se-fit-mockups/approved/12-{dark,light}.png`
   (1440x900 client, 394 px right dock). In the route window the Results
   dock is only ~120 px tall; needs a 1440x900 window with the Results dock
   given the right-dock height (find how other Screen routes arrange docks,
   e.g. Codex's screen routes in `gui/verify_*` — read only). Full Screen 12
   also needs E2 (reflected copy, seam), so do it after E2.
3. E2 transformation-aware export (plan line 126): selected transforms on an
   export copy, determinant<0 reverses winding, bounded repetitions, seam
   weld tolerance, no double application; route + reader (`stl_reader.py`
   extent/normals/duplicates).
4. Then E3-E5 (verify existing first), Screen 13, output release gate.

## Needs the user
- Final visual approval of Screens 12 and 13 later.

## Facts the next session needs
- Route launch (from worktree root, Git Bash): `QT_SCALE_FACTOR=0.6666666667
  timeout 300 bin/evolver-gui.exe --engine bin/evolver-engine.exe --model
  fe/cube.fe --directory . --verify-stl-export DIR -qwindowgeometry
  1280x800+-4000+-4000`; result in `DIR/checks.txt` (RESULT PASS/FAIL).
  Then `py -3 planning/gui/validation/se-fit-export/stl_reader.py check DIR`.
- CLI baseline: `printf 'read "fe/stl.cmd"
stl >>> "OUT.stl"
q
q
' |
  EVOLVERPATH=$PWD/fe:$PWD/doc bin/evolver.exe -x fe/cube.fe`.
- Route-registration consistency: `powershell -NoProfile -File
  planning/gui/validation/route-inventory.ps1` (0 errors in s4).
- QComboBox::activated is not emitted by setCurrentIndex; routes do
  `box->setCurrentIndex(i); emit box->activated(i);`.
- Sidecar `encoding` is "ascii" or "binary float32".
- gui has NO AUTOMOC: a Q_OBJECT header needs `qt6_wrap_cpp`.
- Git Bash sed drops CRs; fine (autocrlf, repo stores LF). Never run
  `py -3 -`; write a .py file.
- Codex works concurrently in the main checkout: `-j 4`, off-desktop windows.
- Build: `PATH=/c/Qt/Tools/mingw1310_64/bin:/c/Qt/6.8.3/mingw_64/bin:$PATH
  cmake --build build-gui --target evolver-gui -j 4 > log`; output
  `build-gui/gui/bin/evolver-gui.exe`. Touching shell.h rebuilds everything
  (~several minutes).
- ctest gui-unit needs the same PATH; full run ~6 min; one suite:
  `evolver-gui-unit.exe SuiteName`.
- Facet page: `corners[].vertex.ordinal`, `front_body`/`back_body`;
  vertex `coordinates` decimal strings. Published `bodies[].volume`,
  `counts.facets`, `representation`, `model_type`, `space_dimension`,
  `capabilities.torus/symmetry_group`; Shell `loadedModelPath`.
- numpy-stl and trimesh are not installed; use the stdlib reader.

## Warnings
- Never touch the main checkout or the original se-fit relay.
