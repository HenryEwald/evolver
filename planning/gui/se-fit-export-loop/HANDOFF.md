<!--
Handoff template. Every session overwrites this whole file at the end and keeps
these sections. Keep it under about 150 lines. History goes in LEDGER.md,
checks.txt, INTEGRATION.md and commit messages.
STATUS is one of CONTINUE, DONE, BLOCKED (see GOAL.md "Definition of done").
-->
STATUS: CONTINUE

## Session
Session 18 (2026-12-22) ended at the soft context wind-down. Next is session 19.

## Where things stand
- Commit s18: fca55239 (E4 read-only viewer, D-EXP-9; `--verify-sequence` section 9b, 104 PASS;
  help entries design.sequence_openViewer + design.readonlyViewer_close; README "### Read-only viewer
  (SE-FIT E4)", user-guide #sequence paragraph; ledger, checks, INTEGRATION) + this handoff commit.
- E1, E2, E4, E5 complete (E5 scientific review and any packaged viewer entry are the user's).
  E3 complete except Screen 13 captures.
- bin/: `evolver-gui.exe`, `evolver-gui-unit.exe` updated s18 (cmp). Engine s6, CLI s1 unchanged.
- Uncommitted work: none.

## Next
1. Screen 13 captures (both themes, 1440x900/1280x800/1000x700, compare with approved/13-*.png;
   mockup state: frame 2 selected, 3rd missing, camera locked, fixed scale, centroid, mass center
   unavailable), record in `validation/se-fit-export/screens.md` (GATES format as Screen 12).
   The bubble fixture (frames 0,1,3; 3rd missing; sphere) matches the mockup well. Read
   GATES.md screen 13 first; consider a `--verify-sequence` capture mode or a separate small route
   section that sets theme + window size and grabs (Theme::setOverride + Theme::apply; grabWindow).
2. Output release gate (GOAL.md definition of done): independent reader (stl_reader.py), version,
   units, triangle count, signed volume, boundary count, discrepancies; cancelled/failed writes keep
   an existing destination. Then evolver-gui-unit full run, affected routes (--verify-stl-export,
   --verify-sequence), final integration report in the ledger, INTEGRATION.md complete.
3. Small: the Malformed reason reads "The engine refused the file: Model load failed: error".

## Needs the user
- Final visual approval of Screens 12 and 13 later; decision on the Results ribbon
  Export/Review groups and a sticky Cancel/Save footer (shared Codex areas); whether to add a packaged/command-line read-only
  viewer entry (none added, D-EXP-9).
- Scientific review of E5 interpretations (D-EXP-8 sign convention, flat-per-facet mean of supported
  corners, centroid from closed facet surfaces only, mass center needs every closed body's density;
  the mound legend range includes the flat fixed table-top facet, H = 0 there).

## Facts the next session needs
- E4 viewer: SequenceController::openViewer()/viewerWindow(); window `readonlyViewer`, viewport
  `readonlyViewer_viewport`. QWidget::grab of a QOpenGLWidget omits its QPainter layer (chip,
  legend, markers): capture with `shell.screen()->grabWindow(w->winId())`. Viewport has no Q_OBJECT
  (findChildren<Viewport*> does not compile; use QOpenGLWidget).
- Route launch must use `bin/evolver-gui.exe` (build-gui/gui/bin has no Qt DLLs): copy first,
  then (Git Bash, worktree root) `QT_SCALE_FACTOR=0.6666666667 timeout 500 bin/evolver-gui.exe
  --engine bin/evolver-engine.exe --model fe/cube.fe --directory . --verify-sequence DIR
  -qwindowgeometry 1280x800+-4000+-4000`; result `DIR/checks.txt` (s18: 104 PASS, ~1 min).
- The sequence route builds `DIR/frames` (mound) and `DIR/bubble` folders; sections 0-7 E3,
  8-9 E5, 9b E4 viewer, 10 isolation. `painted()` lambda = update + wait 150 ms, returns exportPreviewLegendBox.
- Bubble numbers (s17): V 1, R_eq 0.62035049, |H R - 1| 0.05718/0.01364/0.0009021, rel sd < 0.4%.
- Readers run the engine with `--sandbox` (Mcp::Policy::sandbox defaults true); datafile commands
  run only in that engine.
- Build check messages AFTER the action (`bool acted = click(...); check(acted && ..., msg)`).
- A file reading `shell.historyRecords` must include `../commandhistory.h`.
- `gui/responsive.cpp` stacks QFormLayout rows below Responsive::StackWidth app-wide (s14 decision).
- GUI build: `PATH=/c/Qt/Tools/mingw1310_64/bin:/c/Qt/6.8.3/mingw_64/bin:$PATH
  cmake --build build-gui --target evolver-gui evolver-gui-unit -j 4 > log`.
  Unit suites: `PATH=/c/Qt/6.8.3/mingw_64/bin:$PATH build-gui/gui/bin/evolver-gui-unit.exe <suite>`.
  Help suites: controlHelpLint, controlHelp, mcpDrift. Help entries: copy `build-gui/s18/help.py` (e(src, obj, ...))
  and run `timeout 60 py -3 file.py . < /dev/null`.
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
