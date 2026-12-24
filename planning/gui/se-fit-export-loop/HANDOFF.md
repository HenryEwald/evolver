<!--
Handoff template. Every session overwrites this whole file at the end and keeps
these sections. Keep it under about 150 lines. History goes in LEDGER.md,
checks.txt, INTEGRATION.md and commit messages.
STATUS is one of CONTINUE, DONE, BLOCKED (see GOAL.md "Definition of done").
-->
STATUS: DONE

## Session
Session 20 (2026-12-22) met the definition of done. No further relay session is needed.

## Where things stand
- Commits s20: 948c1567 (output release gate, final-tree validation, integration report) + this handoff.
- E1-E5 delivered; Screens 12 and 13 have functional route passes and agent records (PASS WITH
  DIFFERENCES) in both themes at 1440/1280/1000.
- Output release gate (checks.txt s20): fresh `--verify-stl-export` 145 PASS; independent reader
  stl_reader.py (git e579b4f5, Python 3.14.3) check 116 PASS; units, triangle counts, signed volumes,
  boundary counts recorded for 12 files; no discrepancies; cancelled/failed/stale writes keep the
  destination.
- Final tree: `--verify-sequence` 125 PASS; evolver-gui-unit 453 suites, 15042 passed, 0 failed;
  `git diff --check` clean; working tree clean.
- Final integration report: LEDGER.md "Final integration report (s20)". INTEGRATION.md complete.
- bin/: `evolver-gui.exe`, `evolver-gui-unit.exe` (s19 build, cmp-equal to build-gui/gui/bin),
  `evolver-engine.exe` (s6), `evolver.exe` (s1). No source change in s20, so no rebuild.
- Uncommitted work: none.

## Next

Merged at `bcb405a5`. Continue in the [shared queue](../SE-FIT-HANDOFF.md).
This relay is closed. The notes below describe the original export worktree.

## Needs the user
- Final visual approval of Screens 12 and 13 (screens.md differences: Results ribbon Export/Review
  groups and sticky Cancel/Save footer are shared Codex areas; locked-camera sphere smaller than the
  mockup from the D-EXP-6 box fit; light theme Design viewport stays dark).
- Whether to add a packaged/command-line read-only viewer entry (none added, D-EXP-9; checked again 2026-12-24).
- Scientific review of E5 interpretations (D-EXP-8 sign convention, flat-per-facet mean of supported
  corners, centroid from closed facet surfaces only, mass center needs every closed body's density;
  the mound legend range includes the flat fixed table-top facet, H = 0 there).
- Integration of `claude/se-fit-export` into main after Codex's branch.

## Facts the next session needs
- Route launch must use `bin/evolver-gui.exe` (build-gui/gui/bin has no Qt DLLs): (Git Bash, worktree
  root) `QT_SCALE_FACTOR=0.6666666667 timeout 500 bin/evolver-gui.exe --engine bin/evolver-engine.exe
  --model fe/cube.fe --directory . --verify-sequence DIR -qwindowgeometry 1280x800+-4000+-4000`;
  same for `--verify-stl-export DIR`, then `py -3 planning/gui/validation/se-fit-export/stl_reader.py
  check DIR`.
- GUI build: `PATH=/c/Qt/Tools/mingw1310_64/bin:/c/Qt/6.8.3/mingw_64/bin:$PATH
  cmake --build build-gui --target evolver-gui evolver-gui-unit -j 4 > log`.
  Unit: `PATH=/c/Qt/6.8.3/mingw_64/bin:$PATH build-gui/gui/bin/evolver-gui-unit.exe [suite]`.

## Warnings
- Never touch the main checkout or the original se-fit relay.
- viewport.h, gui/mcp/headlessworkspace.cpp and gui/fluid/designworkspace.cpp are shared; see
  INTEGRATION.md before integrating.
