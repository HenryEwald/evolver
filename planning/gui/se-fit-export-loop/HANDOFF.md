<!--
Handoff template. Every session overwrites this whole file at the end and keeps
these sections. Keep it under about 150 lines. History goes in LEDGER.md,
checks.txt, INTEGRATION.md and commit messages.
STATUS is one of CONTINUE, DONE, BLOCKED (see GOAL.md "Definition of done").
-->
STATUS: CONTINUE

## Session
Session 5 (2026-12-22) ended at the soft context wind-down. Next is session 6.

## Where things stand
- Worktree `evolver-se-fit-export`, branch `claude/se-fit-export`, last
  commit 3e95e569 (s5) + this handoff commit.
- E1 functionally complete: current revision (s4) and retained mesh (s5,
  D-EXP-3 in `DECISIONS-EXPORT.md`). `--verify-stl-export` 78 PASS; reader
  `stl_reader.py check` 80 PASS; retained-vs-live compare PASS. Evidence in
  checks.txt s4, s5.
- E1 still missing (required by GOAL "user-visible changes update ..."):
  `gui/README.md` section, `gui/user-guide.html` section (near
  `<h2 id="fluid-results">`, line ~1017), help catalog entries in
  `gui/help/controls.json` for `stlExport_{source,selection,scale,unit,
  precision,read,ack,cancel,save}` (entries are NOT sorted; format like
  `design.fluidResultsUpdate` ~line 33304: id, object, workspace "design",
  title, short, what, sources, act, how, when, effects, undo, manual, since;
  append before the final `]`, note in INTEGRATION.md as a shared file),
  and coverage if the coverage tooling lists dock controls (check
  `scripts/help/seed-controls.py` and any test reading controls.json).
- `bin/evolver-gui.exe` = s5 build (cmp OK, sha256 7066215757734b26...).
  `bin/evolver-gui-unit.exe` = s2 build (unit sources unchanged; panel is not
  in the unit target). `bin/evolver.exe`, `bin/evolver-engine.exe` = s1.
- E2-E5, Screens 12/13: not started.
- Uncommitted work: none.

## Next
1. E1 docs + help entries (above), then rebuild gui and gui-unit (controls.json
   is a resource in both), run the help/mcp drift suites that read
   controls.json, copy both exes to bin/ (cmp).
2. E2 transformation-aware export (plan line 126): selected transforms on an
   export copy, determinant<0 reverses winding, bounded repetitions, seam
   weld tolerance, no double application; route + reader (`stl_reader.py`
   extent/normals/duplicates). Currently `StlExport::unsupported` refuses
   torus/symmetry; snapshot has expanded transform copies but no generator
   matrices (ledger inventory) - find how the engine publishes `view_transforms`
   / transform generators before designing.
3. Screen 12 captures (refs `planning/gui/se-fit-mockups/approved/12-{dark,light}.png`,
   1440x900, 394 px right dock); needs E2 (reflected copy, seam) for the full
   screen. The route window dock is ~120 px tall; find how other screen
   routes size docks (read only).
4. Then E3-E5 (verify existing first), Screen 13, output release gate.

## Needs the user
- Final visual approval of Screens 12 and 13 later.

## Facts the next session needs
- Route launch (from worktree root, Git Bash): `QT_SCALE_FACTOR=0.6666666667
  timeout 400 bin/evolver-gui.exe --engine bin/evolver-engine.exe --model
  fe/cube.fe --directory . --verify-stl-export DIR -qwindowgeometry
  1280x800+-4000+-4000`; result in `DIR/checks.txt` (RESULT PASS/FAIL).
  Then `py -3 planning/gui/validation/se-fit-export/stl_reader.py check DIR`
  and `... compare A.stl B.stl`.
- NEVER run `py -3 -` (hangs the tool for 2 min); write scripts to
  `build-gui/tmp/*.py` and run them. Multi-line source edits: a small Python
  script with asserted `replace` works well.
- In route checks, evaluate the condition into a bool BEFORE building the
  label string: GCC evaluates arguments right-to-left, so `check(act(),
  "..." + c->status())` shows the status from before the action.
- `Mcp::Workspace`/`HeadlessWorkspace` have no Q_OBJECT: no findChildren on
  them (use `StlExportController::readerEngines()`).
- HeadlessWorkspace needs a Policy that outlives it (held by reference) and
  writes `work/runs/mcp-<id>/transcript.txt`; pass a scratch dir as work.
- CLI baseline: `printf 'read "fe/stl.cmd"
stl >>> "OUT.stl"
q
q
' |
  EVOLVERPATH=$PWD/fe:$PWD/doc bin/evolver.exe -x fe/cube.fe`.
- Route-registration consistency: `powershell -NoProfile -File
  planning/gui/validation/route-inventory.ps1` (0 errors in s4; no new route s5).
- QComboBox::activated is not emitted by setCurrentIndex; routes do
  `box->setCurrentIndex(i); emit box->activated(i);`.
- gui has NO AUTOMOC: a Q_OBJECT header needs `qt6_wrap_cpp`.
- Build: `PATH=/c/Qt/Tools/mingw1310_64/bin:/c/Qt/6.8.3/mingw_64/bin:$PATH
  cmake --build build-gui --target evolver-gui -j 4 > log`; output
  `build-gui/gui/bin/evolver-gui.exe`. Touching shell.h rebuilds everything.
- ctest gui-unit needs the same PATH; full run ~6 min; one suite:
  `evolver-gui-unit.exe SuiteName`.
- Codex works concurrently in the main checkout: `-j 4`, off-desktop windows.
- numpy-stl and trimesh are not installed; use the stdlib reader.

## Warnings
- Never touch the main checkout or the original se-fit relay.
