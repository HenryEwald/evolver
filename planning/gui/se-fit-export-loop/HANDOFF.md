<!--
Handoff template. Every session overwrites this whole file at the end and keeps
these sections. Keep it under about 150 lines. History goes in LEDGER.md,
checks.txt, INTEGRATION.md and commit messages.
STATUS is one of CONTINUE, DONE, BLOCKED (see GOAL.md "Definition of done").
-->
STATUS: CONTINUE
STATUS: CONTINUE

## Session
Session 13 (2026-12-22) ended at the soft context wind-down. Next is session 14.

## Where things stand
- Commits s13: 940260fa (E3 core `gui/export/sequence.cpp`, unit `sequenceCore` 37 PASS),
  1e0c2f89 (Sequence tab `gui/export/sequencepanel.{h,cpp}`, Results dock tab index 3; fixture
  `planning/gui/validation/se-fit-export/fixtures/sequence/` mound_075/090/120.dmp, 105 missing).
- E1, E2 complete (route `--verify-stl-export` 145 PASS s12). Screen 12 agent verdict PASS WITH
  DIFFERENCES; user approval pending.
- E3: core + unit done; Sequence tab compiles and links but has NEVER RUN (no route yet). Treat
  every panel behaviour as unverified.
- bin/: `evolver-gui.exe`, `evolver-gui-unit.exe` rebuilt s13 (cmp OK); `evolver-engine.exe` s6;
  `evolver.exe` s1.
- Uncommitted work: none (build-gui/ is untracked evidence).

## Next
1. E3 route `--verify-sequence` (new `gui/export/verify_sequence.cpp`; register in CMake tail,
   `gui/main.cpp` beside `--verify-stl-export`, `planning/gui/validation/regression-routes.txt`;
   copy the structure of `gui/export/verify_stlexport.cpp`). Temp folder (under build-gui or a
   QTemporaryDir): copy mound_075/090/120 + write a garbage `mound_135.dmp` + copy 120 as
   `mound_150.dmp` -> Missing 105 and Malformed 135 in the middle. Assert: listing order and
   states, readerEngines() returns to 0, play pauses at the gap (selected) then at the malformed
   frame, step into the gap, preview chip and scene (Design workspace), locked bounds = union and
   unchanged across frames, unlocked = per frame; isolation: live revision, generation,
   `dump` SHA (take baseline after a dump, it bumps revision), History count and current file
   unchanged before/after. Check `SequenceController::of(&shell)`, open Results tab 3.
   Possible issues to watch: HeadlessWorkspace load of a garbage file may hang to the 120 s
   limit (then lower loadWaits or detect `file_name` input context); QTableWidget
   currentCellChanged re-entrancy (refresh blocks signals).
2. Help entries `design.sequence_*` in `gui/help/controls.json` (CRLF) for sequence_choose,
   _filter, _order, _lockCamera, _table, _prev, _play, _next; run controlHelpLint, controlHelp,
   mcpDrift. Docs: gui/README.md section + user-guide paragraph.
3. Screen 13 captures (both themes, 1440/1280/1000) with the fixture folder, frame 2 selected;
   screens.md record. Then E4 read-only viewer, E5 overlays (curvature via
   `print vertex[n].mean_curvature` in the disposable engine; volume centroid; mass center
   "Unavailable - no density"), output release gate.

## Needs the user
- Final visual approval of Screens 12 and 13 later; decision on the Results ribbon
  Export/Review groups and a sticky Cancel/Save footer (shared Codex areas).

## Facts the next session needs
- Route launch must use `bin/evolver-gui.exe` (build-gui/gui/bin has no Qt
  DLLs): copy first, then (Git Bash, worktree root)
  `QT_SCALE_FACTOR=0.6666666667 timeout 500 bin/evolver-gui.exe --engine
  bin/evolver-engine.exe --model fe/cube.fe --directory . --verify-stl-export
  DIR -qwindowgeometry 1280x800+-4000+-4000`; result `DIR/checks.txt` (~2.5 min).
  The 0.667 scale gives DPR 1, so captures are exact 1440x900 client pixels.
  Reader: `py -3 planning/gui/validation/se-fit-export/stl_reader.py check DIR`.
- GUI build: `PATH=/c/Qt/Tools/mingw1310_64/bin:/c/Qt/6.8.3/mingw_64/bin:$PATH
  cmake --build build-gui --target evolver-gui evolver-gui-unit -j 4 > log`.
  Unit suites: `PATH=/c/Qt/6.8.3/mingw_64/bin:$PATH build-gui/gui/bin/evolver-gui-unit.exe <suite>`.
- Engine build: `PATH=/c/TDM-GCC-64/bin:$PATH cmake --build build-native
  --target evolver-engine -j 4` writes `bin/evolver-engine.exe` directly.
- Capture with `shell.screen()->grabWindow(shell.winId())` (QWidget::grab omits GL
  painter overlays). Theme switch: `Theme::setOverride(s); Theme::apply(*qApp)`.
- Preview code: gui/export/stlpreview.{h,cpp} (pure scene, names, loops, label layout),
  gui/export/stlpreviewchip.cpp (Viewport members: chip + labels painter,
  exportPreviewCamera). Route exposes `exportPreviewLabelTexts/Boxes`, `exportPreviewChipBox`.
- Shell quoting: never put backticks or `&&` inside a `py -3 -c "..."` string (bash
  command substitution broke s11 and hung the shell). Write a .py file under build-gui/
  and run `py -3 file.py . < /dev/null`. /tmp is not visible to Windows Python.
  NEVER run `py -3 -` (hangs).
- `dump` bumps the live revision; take revision baselines after it.
- Files are CRLF: README.md, user-guide.html, controls.json, viewport.{h,cpp},
  bridge.c, protocol.md. Patch with Python `newline=''`.
- gui has NO AUTOMOC (`qt6_wrap_cpp`). Codex works concurrently in the main
  checkout: `-j 4`, off-desktop windows.

## Warnings
- Never touch the main checkout or the original se-fit relay.
- gui/fluid/designworkspace.cpp is Codex territory: s11 added one condition only.
- s13: write python patches as files and run `py -3 build-gui/s13/patch.py . SPEC.py < /dev/null`
  (SPEC defines EDITS=[(path, old, new)], APPEND=[(path, text)]; keeps CRLF). Fixture dumps
  contain trailing blanks; `fixtures/sequence/.gitattributes` sets `*.dmp -whitespace`.
- Fixture regeneration: `printf 'angle := 75\nr\ng 20\nr\ng 20\ndump "DIR/mound_075.dmp"\nq\nq\n'
  | bin/evolver.exe -x fe/mound.fe` with EVOLVERPATH set (energies 3.290, 3.853, 4.584).
