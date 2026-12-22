<!--
Handoff template. Every session overwrites this whole file at the end and keeps
these sections. Keep it under about 150 lines. History goes in LEDGER.md,
checks.txt, INTEGRATION.md and commit messages.
STATUS is one of CONTINUE, DONE, BLOCKED (see GOAL.md "Definition of done").
-->
STATUS: CONTINUE

## Session
Session 12 (2026-12-22) ended at the soft context wind-down. Next is session 13.

## Where things stand
- Commits s12: 559d8fe9 (route: halfcat `g 20`, Browser folded, dock top per capture),
  63093787 (Screen 12 evidence `planning/gui/validation/se-fit-export/screens.md`),
  7ea931ac (preview docs: README paragraph, user-guide `<p>`), plus the E3 spec commit.
- E1 complete, E2 complete. Route `--verify-stl-export` 145 PASS / 0 FAIL
  (build-gui/s12/route1); reader `stl_reader.py check` PASS.
- Screen 12: agent verdict PASS WITH DIFFERENCES in screens.md (6 differences: cut
  direction/mesh density, Results ribbon groups, dock tab row + non-sticky Cancel/Save,
  dark Design viewport in light theme = Design default, folded Browser + timeline bar,
  label placement). User approval pending. 150% scaling not exercised (gap).
- E3 started: D-EXP-7 in DECISIONS-EXPORT.md. `gui/export/sequence.h` is committed as the
  spec only: no sequence.cpp, not in CMake, not built.
- bin/: `evolver-gui.exe` rebuilt s12 (cmp OK); `evolver-gui-unit.exe` s11 (unchanged
  sources since); `evolver-engine.exe` s6; `evolver.exe` s1.
- Uncommitted work: none (build-gui/ is untracked evidence).

## Next
1. E3 core: write `gui/export/sequence.cpp` per sequence.h (QCollator numeric for
   naturalLess; nameKey regex on the base name; list(): filter, order, regular-grid gap
   placeholders named from the neighbours' prefix/suffix/zero padding; Playback). Add CMake
   lines (evolver-gui and evolver-gui-unit, under the SE-FIT-EXPORT block at the file end)
   and unit suite `sequenceCore` in a new `gui/tests/test_sequence.cpp` (ordered set with
   a missing and a malformed middle frame, play pauses at the gap, step into the gap,
   filters, unkeyed tail, >256 gaps -> note). Build, run, copy gui-unit to bin.
2. E3 panel (D-EXP-7 "Panel"): Results dock "Sequence" tab, disposable HeadlessWorkspace
   reader (copy the retained reader pattern in stlexportpanel.cpp ~315-470), viewport
   preview via the export-preview path, locked camera; then route + Screen 13 fixture
   (a folder of 4 dumps of one model with the third missing).
3. E4 (read-only viewer), E5 (curvature via `print vertex[n].mean_curvature` in the
   disposable engine, volume centroid, mass center unavailable without density), Screen
   13 captures, output release gate.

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
