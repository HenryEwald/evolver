<!--
Handoff template. Every session overwrites this whole file at the end and keeps
these sections. Keep it under about 150 lines. History goes in LEDGER.md,
checks.txt, INTEGRATION.md and commit messages.
STATUS is one of CONTINUE, DONE, BLOCKED (see GOAL.md "Definition of done").
-->
STATUS: CONTINUE

## Session
Session 10 (2026-12-22) ended at the soft context wind-down. Next is session 11.

## Where things stand
- Commits s10: 3fcee794 (route asserts the viewport preview), 4085ffc7 (Screen 12
  capture section 10 + PaletteChange recolour), plus this handoff commit.
- E1 complete. E2 functionally complete (core, panel, route, reader, help, docs,
  lesson note, viewport preview). Route `--verify-stl-export` 137 PASS / 0 FAIL;
  reader `stl_reader.py check` 116 PASS.
- Screen 12: functional checks pass in both themes at 1440/1280/1000 (section 10),
  but the AGENT VISUAL verdict is NOT passed: captures are in the Evolve workspace
  (Inspector on top of the right dock, Export STL a short pane at its foot, no
  Design ribbon, content top 69 vs 165). Approved 12 is the Design workspace with
  the Results dock showing Export STL full height and the preview in the viewport.
- In Design the viewport is `CameraMode::Local`; paintGL's Local branch draws only
  `designGeometry`, so the export preview does not show there yet.
- bin/: `evolver-gui.exe`, `evolver-gui-unit.exe` rebuilt s10 from the final tree
  (cmp OK). `evolver-engine.exe` s6; `evolver.exe` s1.
- Uncommitted work: none.

## Next
1. D-EXP-6 (record it in DECISIONS-EXPORT.md): Design-mode preview. In
   `gui/viewport.cpp` paintGL: `if(cameraMode==Local && !exportPreview.triangles
   .isEmpty()) sceneRenderer.paintDesign(exportPreview,exportPreviewCamera(),
   projectionMatrix()); else if(cameraMode==Local){...existing...}` and in the
   QPainter part skip the Local design overlays while previewing (so the chip line
   `else if(!exportPreview...)` applies). Add `Camera exportPreviewCamera() const;`
   to viewport.h (private, after paintExportPreviewChip) and implement it in
   `gui/export/stlpreviewchip.cpp`: copy `camera`, keep its rotation, fit
   scale/centre to `exportPreview.low/high` exactly like `Viewport::fit(const
   QMargins&)` (viewport.cpp ~497-545: similarity branch 0.85/extent, then the
   `designFitInsets` zoom+shift). Paint-time only: the design camera is unchanged.
   Update INTEGRATION.md (viewport.cpp/h are shared).
2. Route section 10: before capturing, `shell.selectWorkspace(Shell::Workspace
   ::Design)`, `showDesignPanel("Results")`, `openTab()`; new failing-before check:
   Design frame shows the preview (viewport grabFramebuffer: >1000 saturated
   pixels, none on the border). Consider `g 20` on halfcat only inside section 10
   (after section 9's asserts) so the film reads as a catenoid; re-read the source.
   Re-run, compare downscaled captures vs approved/12-*.png, write GATES.md
   evidence entries ("Evidence format") into
   `planning/gui/validation/se-fit-export/screens.md` (new file).
3. Docs for the preview (README STL section, user-guide `#stl-export`): one short
   paragraph each (CRLF files).
4. Then E3 (sequence playback), E4 (viewer), E5 (overlays): verify existing
   capability first; Screen 13; output release gate.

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
  Unit suites: `build-gui/gui/bin/evolver-gui-unit.exe <suite>` (Qt kit on PATH).
- Engine build: `PATH=/c/TDM-GCC-64/bin:$PATH cmake --build build-native
  --target evolver-engine -j 4` writes `bin/evolver-engine.exe` directly.
- Capture with `shell.screen()->grabWindow(shell.winId())` (QWidget::grab omits GL
  painter overlays). Theme switch: `Theme::setOverride(s); Theme::apply(*qApp)`.
- s10 halfcat side camera: `standardView({0.35,-1,0.45})`, then wait for
  `!viewport->navigation.animating()`.
- Help catalog: act must be trigger/set/toggle/select or omitted.
- Heredocs lose `\n` inside Python strings written via bash: use the Edit tool
  for C++ string literals with escapes. NEVER run `py -3 -` (hangs; s10 hit it).
- `dump` bumps the live revision; take revision baselines after it.
- Files are CRLF: README.md, user-guide.html, controls.json, viewport.{h,cpp},
  bridge.c, protocol.md. Patch with Python `newline=''`.
- gui has NO AUTOMOC (`qt6_wrap_cpp`). Codex works concurrently in the main
  checkout: `-j 4`, off-desktop windows.

## Warnings
- Never touch the main checkout or the original se-fit relay.
