<!--
Handoff template. Every session overwrites this whole file at the end and keeps
these sections. Keep it under about 150 lines. History goes in LEDGER.md,
checks.txt, INTEGRATION.md and commit messages.
STATUS is one of CONTINUE, DONE, BLOCKED (see GOAL.md "Definition of done").
-->
STATUS: CONTINUE

## Session
Session 11 (2026-12-22) ended at the soft context wind-down. Next is session 12.

## Where things stand
- Commit s11: 2e42b5cb (D-EXP-6 Design-workspace preview + labels), plus this handoff.
- E1 complete. E2 functionally complete. Route `--verify-stl-export` 143 PASS / 0 FAIL
  (build-gui/s11-route3); reader `stl_reader.py check` PASS; unit `stlExportPreview` 15/15.
- Screen 12: section 10 now captures in the Design workspace (Results dock, Export STL
  full height, preview in viewport, start card hidden, chip right of the Browser, labels
  Original / Reflected copy / Open loop 1 / Open loop 2 / Merged seam). Landmarks at 1440:
  content top 165, dock x 1046, dock width 394, status top 868 (all match GATES targets).
- Agent visual verdict for 12 NOT yet written (no screens.md yet).
- Known visual differences vs approved/12-*.png: (a) halfcat is unevolved (r r only), so
  it reads as a cylinder cut lengthwise (approved: catenoid mirrored across its waist);
  (b) Results ribbon shows Report / Classify point / Stability, approved shows Report /
  Export / Review groups (ribbon is shared with Codex: judge whether an additive Export
  group is in scope); (c) the Design Browser overlay is visible at the upper left
  (approved has none); (d) the Design viewport background stays dark in the light theme
  capture (check whether that is the Design default, not an export bug).
- bin/: `evolver-gui.exe`, `evolver-gui-unit.exe` rebuilt s11 from the final tree (cmp OK).
  `evolver-engine.exe` s6; `evolver.exe` s1.
- Uncommitted work: none (build-gui/ is untracked evidence).

## Next
1. Write `planning/gui/validation/se-fit-export/screens.md` (new file): GATES.md
   "Evidence format" entries for Screen 12 dark and light (captures
   build-gui/s11-route3/screen12-{dark,light}-{1440,1280,1000}.png; hash them with
   sha256sum; approved digests in planning/gui/se-fit-mockups/SHA256SUMS.txt). Look at
   each capture once, downscaled. Give an honest agent verdict listing (a)-(d) above.
2. Optional: make the film read as a catenoid (evolve halfcat before the s9 dump, e.g.
   `g 20`; re-read section 9 asserts first, because the retained-read comparisons use the
   dump). Only if cheap and the asserts stay exact.
3. Docs for the preview: README STL section and user-guide `#stl-export`, one short
   paragraph each (Design preview, labels). CRLF files; patch with a Python script file
   (see Facts) and update INTEGRATION.md.
4. Then E3 (sequence playback), E4 (viewer), E5 (overlays): verify existing capability
   first (inventory in LEDGER.md); Screen 13; output release gate.

## Needs the user
- Final visual approval of Screens 12 and 13 later.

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
