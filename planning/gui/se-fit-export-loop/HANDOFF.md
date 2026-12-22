<!--
Handoff template. Every session overwrites this whole file at the end and keeps
these sections. Keep it under about 150 lines. History goes in LEDGER.md,
checks.txt, INTEGRATION.md and commit messages.
STATUS is one of CONTINUE, DONE, BLOCKED (see GOAL.md "Definition of done").
-->
STATUS: CONTINUE

## Session
Session 9 (2026-12-22) ended at the soft context wind-down. Next is session 10.

## Where things stand
- Commits s9: 365b3740 (E2 help + docs + lesson note), 9fa0b434 (viewport STL
  preview, D-EXP-5), plus this handoff commit.
- E1 complete. E2: engine fields, core, panel, route, reader, help, docs done.
  Adjoint lesson: delivered as a user-guide lesson note only (no bundled
  tutorial: `fe/adjoint.cmd` is not shipped); recorded as optional gap.
- NEW s9: viewport STL preview. While the newest Export STL page is visible and
  the plan is writable, `Viewport::setExportPreview` draws the plan (copy 0
  frontTint, copies `finish`, seam pinnedLines, open boundary windowLines,
  wireframe <= 50k tris) instead of the live surface, with a chip
  "STL preview / <label>\n<n> triangles". Controller: `updatePreview()`
  (on `changed` and page Show/Hide). Unit `stlExportPreview` 7 PASS.
- Route `--verify-stl-export` 112 PASS / 0 FAIL on the s9 build, but it does not
  yet assert the preview.
- bin/: `evolver-gui.exe`, `evolver-gui-unit.exe` rebuilt s9 from the final tree
  (cmp OK). `evolver-engine.exe` s6; `evolver.exe` s1.
- Uncommitted work: none.

## Next
1. Route checks for the preview (add to `gui/export/verify_stlexport.cpp`
   section 9 halfcat reflect): `shell.viewport->showingExportPreview()` true
   with the tab visible, scene triangle count == plan, seam lines > 0 for
   reflect + merge, preview cleared when the tab is hidden (switch dock tab to
   Report) and live surface restored; window capture differs. Then look at a
   downscaled window crop: does the live camera frame the doubled extent? If
   not, decide on a fit (e.g. `Viewport` fit to `exportPreview.low/high`) and
   record it.
2. Screen 12 captures (1440x900, 394 px dock, both themes, canonical + compact
   1280x800 and 1000x768) and agent comparison vs
   `planning/gui/se-fit-mockups/approved/12-*.png` (GATES.md evidence format;
   log content top, dock x, status top). Approved layout: Results dock shows
   Export STL directly; viewport shows the preview with chip.
3. Docs for the preview (README STL section, user-guide `#stl-export`):
   one short paragraph each (CRLF files).
4. Then E3 (sequence playback), E4 (viewer), E5 (overlays): verify existing
   capability first; Screen 13; output release gate.

## Needs the user
- Final visual approval of Screens 12 and 13 later.

## Facts the next session needs
- Route launch must use `bin/evolver-gui.exe` (build-gui/gui/bin has no Qt
  DLLs, exit 127): copy first, then (Git Bash, worktree root)
  `QT_SCALE_FACTOR=0.6666666667 timeout 400 bin/evolver-gui.exe --engine
  bin/evolver-engine.exe --model fe/cube.fe --directory . --verify-stl-export
  DIR -qwindowgeometry 1280x800+-4000+-4000`; result `DIR/checks.txt` (~2 min).
  Reader: `py -3 planning/gui/validation/se-fit-export/stl_reader.py check DIR`.
- GUI build: `PATH=/c/Qt/Tools/mingw1310_64/bin:/c/Qt/6.8.3/mingw_64/bin:$PATH
  cmake --build build-gui --target evolver-gui evolver-gui-unit -j 4 > log`.
  Unit suites: `build-gui/gui/bin/evolver-gui-unit.exe <suite>` (Qt kit on PATH).
- Engine build: `PATH=/c/TDM-GCC-64/bin:$PATH cmake --build build-native
  --target evolver-engine -j 4` writes `bin/evolver-engine.exe` directly.
- Help catalog: act must be trigger/set/toggle/select or omitted (labels omit it).
- Heredocs lose `\n` inside Python strings written via bash: use the Edit tool
  for C++ string literals with escapes. NEVER run `py -3 -` (hangs).
- `dump` bumps the live revision; take revision baselines after it.
- Dumps store 15 significant digits: compare retained vs live by topology.
- Theme has no "success" token; `t.finish` is the green.
- Files are CRLF: README.md, user-guide.html, controls.json, viewport.{h,cpp},
  bridge.c, protocol.md. Patch with Python `newline=''`.
- Route checks: call `settled(before)` after any model-changing dispatch.
- gui has NO AUTOMOC (`qt6_wrap_cpp`). `Mcp::Workspace` has no Q_OBJECT.
- Codex works concurrently in the main checkout: `-j 4`, off-desktop windows.

## Warnings
- Never touch the main checkout or the original se-fit relay.
