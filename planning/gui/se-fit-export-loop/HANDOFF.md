<!--
Handoff template. Every session overwrites this whole file at the end and keeps
these sections. Keep it under about 150 lines. History goes in LEDGER.md,
checks.txt, INTEGRATION.md and commit messages.
STATUS is one of CONTINUE, DONE, BLOCKED (see GOAL.md "Definition of done").
-->
STATUS: CONTINUE

## Session
Session 14 (2026-12-22) ended at the soft context wind-down. Next is session 15.

## Where things stand
- Commits s14: c7910872 (route `--verify-sequence` 56 PASS, ~10 s; narrow-dock Sequence layout
  fixed), 6675cfc0 (8 `design.sequence_*` help entries, user-guide `#sequence`, README section).
- E1, E2 complete. Screen 12 agent verdict PASS WITH DIFFERENCES; user approval pending.
- E3: core + unit `sequenceCore` 37 PASS, Sequence tab route-verified (listing, gap, malformed,
  reader closed, playback, locked/unlocked bounds, filter/order cache, isolation incl. dump
  SHA-256), help + docs done. Remaining for E3: Screen 13 captures.
- bin/: `evolver-gui.exe`, `evolver-gui-unit.exe` rebuilt s14 (cmp OK); `evolver-engine.exe` s6;
  `evolver.exe` s1.
- Uncommitted work: none (build-gui/ is untracked evidence; s14 runs in build-gui/s14/r1..r6).

## Next
1. Screen 13 captures: extend `gui/export/verify_sequence.cpp` with a capture block like the
   Screen 12 one in `gui/export/verify_stlexport.cpp` (end of file: Theme::setOverride both
   themes, shell.setFixedSize 1440x900/1280x800/1000x700, Design workspace, dock scrolled to top,
   `shell.screen()->grabWindow(shell.winId())`, reachability of controls). Mockup state: frame 2
   selected, the gap third, camera locked (the fixture has the gap at frame 3 already). Compare
   with `planning/gui/se-fit-mockups/approved/13-{dark,light}.png`; record in
   `planning/gui/validation/se-fit-export/screens.md`. The mockup's Overlays group (facet colour,
   curvature scale, volume centroid, mass center) and "Open read-only viewer..." are E4/E5 and
   are expected differences until then.
2. E4 read-only viewer, then E5 overlays (curvature via `print vertex[n].mean_curvature` in the
   disposable engine; volume centroid; mass center "Unavailable - no density"); document the
   scientific assumptions; output release gate.
3. Small: the Malformed reason reads "The engine refused the file: Model load failed: error"
   (HeadlessWorkspace failure text); a clearer wording would help users.

## Needs the user
- Final visual approval of Screens 12 and 13 later; decision on the Results ribbon
  Export/Review groups and a sticky Cancel/Save footer (shared Codex areas).

## Facts the next session needs
- Route launch must use `bin/evolver-gui.exe` (build-gui/gui/bin has no Qt DLLs): copy first,
  then (Git Bash, worktree root) `QT_SCALE_FACTOR=0.6666666667 timeout 500 bin/evolver-gui.exe
  --engine bin/evolver-engine.exe --model fe/cube.fe --directory . --verify-sequence DIR
  -qwindowgeometry 1280x800+-4000+-4000`; result `DIR/checks.txt`. Same for
  `--verify-stl-export` (~2.5 min). The 0.667 scale gives DPR 1 (exact client pixels).
- The sequence route builds its folder under `DIR/frames` from `fixtures/sequence/` and must
  `shell.selectWorkspace(Shell::Workspace::Design)` (showDesignPanel alone does not switch).
- Build check messages AFTER the action (`bool acted = click(...); check(acted && ..., msg)`):
  C++ argument order is unspecified, so a message built in the same call can be stale.
- A file reading `shell.historyRecords` must include `../commandhistory.h`.
- `gui/responsive.cpp` stacks QFormLayout rows below Responsive::StackWidth app-wide; do not
  override per panel (s14 decision).
- GUI build: `PATH=/c/Qt/Tools/mingw1310_64/bin:/c/Qt/6.8.3/mingw_64/bin:$PATH
  cmake --build build-gui --target evolver-gui evolver-gui-unit -j 4 > log`.
  Unit suites: `PATH=/c/Qt/6.8.3/mingw_64/bin:$PATH build-gui/gui/bin/evolver-gui-unit.exe <suite>`.
- Engine build: `PATH=/c/TDM-GCC-64/bin:$PATH cmake --build build-native --target evolver-engine -j 4`
  writes `bin/evolver-engine.exe` directly.
- Theme switch: `Theme::setOverride(s); Theme::apply(*qApp)`. Captures via grabWindow (QWidget::grab
  omits GL painter overlays).
- Shell quoting: never put backticks or `&&` inside `py -3 -c "..."`. Write a .py under build-gui/
  and run `py -3 file.py . < /dev/null`. NEVER run `py -3 -` (hangs). /tmp is invisible to Windows Python.
- Patching: `py -3 build-gui/s14/patch.py . SPEC.py < /dev/null` (SPEC defines EDITS=[(path, old,
  new)], APPEND=[(path, text)]; keeps CRLF). Crop/downscale: `build-gui/s14/crop.py SRC DST x0 y0 x1 y1 scale`.
- `dump` bumps the live revision; take revision baselines after it. A dump's line 1 names the file.
- gui has NO AUTOMOC (`qt6_wrap_cpp`). Codex works concurrently in the main checkout: `-j 4`,
  off-desktop windows.

## Warnings
- Never touch the main checkout or the original se-fit relay.
- gui/fluid/designworkspace.cpp is Codex territory: s11 added one condition only.
- Fixture dumps contain trailing blanks; `fixtures/sequence/.gitattributes` sets `*.dmp -whitespace`.
- Fixture regeneration: `printf 'angle := 75\nr\ng 20\nr\ng 20\ndump "DIR/mound_075.dmp"\nq\nq\n'
  | bin/evolver.exe -x fe/mound.fe` with EVOLVERPATH set (energies 3.290, 3.853, 4.584).
