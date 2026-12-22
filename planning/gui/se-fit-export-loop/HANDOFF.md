<!--
Handoff template. Every session overwrites this whole file at the end and keeps
these sections. Keep it under about 150 lines. History goes in LEDGER.md,
checks.txt, INTEGRATION.md and commit messages.
STATUS is one of CONTINUE, DONE, BLOCKED (see GOAL.md "Definition of done").
-->
STATUS: CONTINUE

## Session
Session 17 (2026-12-22) ended at the soft context wind-down. Next is session 18.

## Where things stand
- Commits s17: 1b534880 (ledger s6-s12 archived), 3da55653 (E5 route checks: `--verify-sequence`
  sections 8 mound overlays + 9 bubble numerics, 92 PASS), 2c6293db (4 E5 help entries, README
  "### Sequence overlays and centroid (SE-FIT E5)", user-guide #sequence paragraph), 2a9d6536 + this
  commit (ledger).
- E1, E2, E5 complete (E5 scientific review is the user's). E3 complete except Screen 13 captures.
  E4 not started in code; inventory done (ledger s17 E4 line).
- bin/: `evolver-gui.exe`, `evolver-gui-unit.exe` updated s17 (cmp). Engine s6, CLI s1 unchanged.
- Uncommitted work: none.

## Next
1. E4 read-only viewer. Record D-EXP-9 in DECISIONS-EXPORT.md first. Proposed design (from the s17
   inventory): a "Open read-only viewer..." button at the foot of the Sequence tab (object name
   `sequence_openViewer`, enabled when a Ready frame is shown) opens a non-modal top-level window
   (new files `gui/export/readonlyviewer.{h,cpp}`, add to CMake for both targets) holding a second
   `Viewport` with `setCameraMode(CameraMode::Local)`, `setExportPreview(scene, chip)` and
   `setExportPreviewOverlay(po)` copied from the shown frame (a snapshot; later sequence changes do
   not alter it), a line naming file + triangles + "Read-only: no edits, scripts, autosave or study
   launch", and Close. No engine, no document, no History; mouse rotate uses the viewport's own Local
   camera. Check first that the standalone Viewport's std::function callbacks (picks, designDragged,
   cameraChanged ...) are null-checked, else set no-op ones. No packaged/installed entry point
   (packaging is user-only; record as gap). Route: extend `--verify-sequence` (open viewer on
   frame 4, viewer window exposed off-desktop, scene triangle count == frameTriangles, rotate by
   changing its camera programmatically and confirm repaint, no extra engine/reader, live revision,
   History, document unchanged, closing destroys it). Help entry + README/user-guide line.
2. Screen 13 captures (both themes, 1440x900/1280x800/1000x700, compare with approved/13-*.png;
   mockup state: frame 2 selected, 3rd missing, camera locked, fixed scale, centroid, mass center
   unavailable), record in `validation/se-fit-export/screens.md` (GATES format as Screen 12).
   The bubble fixture (frames 0,1,3; 3rd missing; sphere) matches the mockup well.
3. Output release gate (GOAL.md definition of done), final integration report, INTEGRATION.md.
4. Small: the Malformed reason reads "The engine refused the file: Model load failed: error".

## Needs the user
- Final visual approval of Screens 12 and 13 later; decision on the Results ribbon
  Export/Review groups and a sticky Cancel/Save footer (shared Codex areas).
- Scientific review of E5 interpretations (D-EXP-8 sign convention, flat-per-facet mean of supported
  corners, centroid from closed facet surfaces only, mass center needs every closed body's density;
  the mound legend range includes the flat fixed table-top facet, H = 0 there).

## Facts the next session needs
- Route launch must use `bin/evolver-gui.exe` (build-gui/gui/bin has no Qt DLLs): copy first,
  then (Git Bash, worktree root) `QT_SCALE_FACTOR=0.6666666667 timeout 500 bin/evolver-gui.exe
  --engine bin/evolver-engine.exe --model fe/cube.fe --directory . --verify-sequence DIR
  -qwindowgeometry 1280x800+-4000+-4000`; result `DIR/checks.txt` (s17: 92 PASS, ~1 min).
- The sequence route builds `DIR/frames` (mound) and `DIR/bubble` folders; sections 0-7 E3,
  8-9 E5, 10 isolation. `painted()` lambda = update + wait 150 ms, returns exportPreviewLegendBox.
- Bubble numbers (s17): V 1, R_eq 0.62035049, |H R - 1| 0.05718/0.01364/0.0009021, rel sd < 0.4%.
- Readers run the engine with `--sandbox` (Mcp::Policy::sandbox defaults true); datafile commands
  run only in that engine.
- Build check messages AFTER the action (`bool acted = click(...); check(acted && ..., msg)`).
- A file reading `shell.historyRecords` must include `../commandhistory.h`.
- `gui/responsive.cpp` stacks QFormLayout rows below Responsive::StackWidth app-wide (s14 decision).
- GUI build: `PATH=/c/Qt/Tools/mingw1310_64/bin:/c/Qt/6.8.3/mingw_64/bin:$PATH
  cmake --build build-gui --target evolver-gui evolver-gui-unit -j 4 > log`.
  Unit suites: `PATH=/c/Qt/6.8.3/mingw_64/bin:$PATH build-gui/gui/bin/evolver-gui-unit.exe <suite>`.
  Help suites: controlHelpLint, controlHelp, mcpDrift. Help entries: copy `build-gui/s17/help.py`
  (header + entries list + tail from s14) and run `timeout 60 py -3 file.py . < /dev/null`.
- Engine build: `PATH=/c/TDM-GCC-64/bin:$PATH cmake --build build-native --target evolver-engine -j 4`.
- Theme switch: `Theme::setOverride(s); Theme::apply(*qApp)`. Captures via grabWindow.
- Shell quoting: never put backticks or `&&` inside `py -3 -c "..."`. Write a .py under build-gui/
  and run `py -3 file.py . < /dev/null`. NEVER run `py -3 -` (hangs).
- Patching: `py -3 build-gui/s14/patch.py . SPEC.py < /dev/null` (SPEC defines EDITS=[(path, old,
  new)], APPEND=[(path, text)]; keeps CRLF). Crop/downscale: `build-gui/s14/crop.py SRC DST x0 y0 x1 y1 scale`.
  Mockup downscale: `build-gui/s14/m13-small.png` (viewer button bottom right of the Sequence tab).
- `dump` bumps the live revision; take revision baselines after it.
- gui has NO AUTOMOC (`qt6_wrap_cpp`): a new Q_OBJECT header needs adding to that list.
  Codex works concurrently in the main checkout: `-j 4`, off-desktop windows.

## Warnings
- Never touch the main checkout or the original se-fit relay.
- gui/fluid/designworkspace.cpp is Codex territory: s11 added one condition only.
- Fixture dumps contain trailing blanks; fixture `.gitattributes` set `*.dmp -whitespace`.
- Never run `py -3 -` even with `< /dev/null`. Write spec files with the Write tool (bash
  heredocs drop backslashes) and run `timeout 60 py -3 file.py ...`.
- Engine redirection: `>>>` overwrites, `>>` appends; `>` is a comparison (syntax error).
- viewport.h is shared: keep additions to one-liners and record them in INTEGRATION.md.
