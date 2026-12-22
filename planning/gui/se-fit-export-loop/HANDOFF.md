<!--
Handoff template. Every session overwrites this whole file at the end and keeps
these sections. Keep it under about 150 lines. History goes in LEDGER.md,
checks.txt, INTEGRATION.md and commit messages.
STATUS is one of CONTINUE, DONE, BLOCKED (see GOAL.md "Definition of done").
-->
STATUS: CONTINUE

## Session
Session 15 (2026-12-22) ended at the soft context wind-down. Next is session 16.

## Where things stand
- Commit s15: 43ad691b (E5 overlay core `gui/export/reviewoverlay.{h,cpp}` + D-EXP-8 + bubble
  fixture). The core is NOT in CMake and has never been compiled.
- E1, E2 complete. Screen 12 agent verdict PASS WITH DIFFERENCES; user approval pending.
- E3 complete except Screen 13 captures. Decision s15: do E5 and E4 first, then capture Screen 13
  once (the mockup's Overlays group and viewer button belong to E4/E5).
- bin/: unchanged in s15 (`evolver-gui.exe`, `evolver-gui-unit.exe` from s14; engine s6; CLI s1).
- Uncommitted work: none.

## Next
1. E5 build + unit: add `export/reviewoverlay.cpp` to both targets in `gui/CMakeLists.txt`
   (beside line ~734, the sequence lines) and write `gui/tests/test_reviewoverlay.cpp`
   (UNIT_SUITE reviewOverlay): parse good/bad text; command has `>>>`, `\n`, forward slashes;
   closed unit cube (8 verts, quads 0231 4576 0154 2673 0462 1375 split into 2 triangles, index
   = x+2y+4z, front body "1", representation "SOAPFILM", modelType "LINEAR") with engine normals
   inward and h=-2 -> declared +2 everywhere; outward/h=2 -> +2; open cube (top removed) ->
   top vertices unsupported; QUADRATIC -> problem; moved coordinate -> mismatch problem;
   perpendicular normal -> unsupported; triangleValues vs StlExport::plan(source, Options{});
   centroid of a cube offset (1,2,3) = (1.5,2.5,3.5), engine volume 1.1 -> note; back-body
   facets reversed; open body -> problem; massCenter: density 0 -> "Unavailable - no density",
   two cubes density 1 and 3 -> weighted (differs from the plain centroid mean); ramp ends;
   colourScene NaN -> noData.
2. E5 wiring in `gui/export/sequencepanel.cpp`: after the facet pages (readerPage, where it calls
   finishFrame({})), `headless->submit(ReviewOverlay::overlayCommand(scratch/frame-N.txt), ...)`,
   read the file, parseFrameRead; keep Source + FrameRead + Curvature + centroids in `Cached`;
   an overlay failure leaves the frame Ready with an overlay note. Panel "Overlays" group (mockup
   13): Facet colour (None / Mean curvature), Scale (Fixed across frames / Per frame), Volume
   centroid checkbox, Mass center row, notes. updatePreview: colourScene + a legend and centroid
   marker painted by the viewport (small additive `PreviewOverlay` struct in a new
   gui/export header; viewport.h +1 member/setter, record in INTEGRATION.md). Unsupported
   curvature must show "Unsupported ..." text, never zeros; switching frames must never show the
   previous frame's colours.
3. Route: extend `--verify-sequence` with the bubble fixture: frames 0,1,3 Ready, 2 Missing; sphere
   check fixed now: finest frame mean H within 1% of 1/R_eq (R_eq from the engine volume, 1.0),
   |mean*R-1| frame 3 < frame 0 (expected 1.0136 -> 1.0009 from the s15 CLI probe), relative sd
   < 1% each frame; centroid (0.5,0.5,0.5) within 1e-6; frame 1 mass center "Unavailable - no
   density", frame 3 available; mound frames: curvature contact-line vertices unsupported,
   centroid unavailable (open body). Then help entries, README, user-guide.
4. E4 read-only viewer ("Open read-only viewer..."), then Screen 13 captures (both themes,
   1440x900/1280x800/1000x700, compare with approved/13-*.png, record in screens.md), then the
   output release gate.
5. Small: the Malformed reason reads "The engine refused the file: Model load failed: error".

## Needs the user
- Final visual approval of Screens 12 and 13 later; decision on the Results ribbon
  Export/Review groups and a sticky Cancel/Save footer (shared Codex areas).
- Scientific review of E5 interpretations (D-EXP-8 sign convention and centroid rules).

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
- Never run `py -3 -` even with `< /dev/null` (s15 hung again). Write spec files with the Write
  tool (bash heredocs drop backslashes) and run `timeout 60 py -3 file.py ...`.
- Engine redirection: `>>>` overwrites, `>>` appends; `>` is a comparison (syntax error).
