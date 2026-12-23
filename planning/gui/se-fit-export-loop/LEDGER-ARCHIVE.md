# SE-FIT-EXPORT ledger archive

Closed session entries moved from LEDGER.md (verbatim).

- s1 2026-12-22: builds started (native done: smoke pass, `bin/evolver.exe`
  and `bin/evolver-engine.exe` rebuilt in place by CMake output dir, headless
  CLI); GUI built, `bin/evolver-gui.exe` and `bin/evolver-gui-unit.exe` updated (cmp); inventory + E1 design recorded.
- s2 2026-12-22: unit baseline PASS; E1 core `gui/export/stlexport.{h,cpp}` and
  `gui/tests/test_stlexport.cpp` (57 PASS) registered at the gui/CMakeLists.txt
  tail (additive). `bin/evolver-gui-unit.exe` updated (cmp). `evolver-gui` NOT
  rebuilt this session (its source list now includes stlexport.cpp, unused yet);
  `bin/evolver-gui.exe` is still the s1 build.
  Degenerate rule: doubled area <= 1e-12 x squared bbox diagonal, omitted and
  counted (sidecar). Topology uses engine vertex identity, not welded coords.
  Selections: Body (front as-is, back reversed), FreeFacets, AllFacets (engine
  orientation, for comparison with CLI `fe/stl.cmd`).
- Live-reader design (s2, for s3): the Results dock form is rebuilt on every
  render (`gui/fluid/designpanels.cpp:123`; old children are disconnected and
  renamed), so the Export STL tab must be a view rebuilt from a persistent
  controller (`StlExportController`, QObject child of Shell, new files in
  `gui/export/`) holding Source, plan, options, ack and status; connect widgets
  to the controller, not Shell. Add the tab in `resultspanel.cpp:228`
  (`tabs->addTab(...,"Export STL")`). Hook: shell.h `exportStateChanged` +
  `exportQueryInFlight`, called beside `agentStateChanged` (`shell.cpp:1487`);
  `pumpElementQueries` (`inspector.cpp:168`) also waits on the flag. Reply
  match as `shellworkspace.cpp:34`: `engine->stateRequest==req &&
  engine->elementPageRequest==req`; page has `elements`, `more`,
  `next_offset`; identity `engine->stateGeneration/stateRevision`; start a page
  only when `engine->ready && !engine->busy() && !engine->readPending()` and no
  inspector/agent/binding read is pending; afterwards clear the flag and
  `pumpElementQueries()`. Save: `TestWritePolicy::writeRefused` first, then
  `StlExport::save` with the live identity. Retained mesh (step 5) is not wired.
- s3 2026-12-22: E1 live reader + dock coded and built, NOT yet route-verified.
  New `gui/export/stlexportpanel.{h,cpp}`: `StlExportController::of(shell)`
  (lazy QObject child of Shell; Phase Empty/Reading/Ready/Failed; pages
  vertex then facet, 200/page, 10 s page deadline, 30 s ready wait; rejects
  generation/revision drift between pages and a facet total different from
  published `counts.facets`; ack resets on selection change; `saveBlocked()`
  order: reading, unread, plan problem, no triangles, stale, unacknowledged
  open film; `saveTo(path)` = `TestWritePolicy::writeRefused` then
  `StlExport::save`; `choosePath`/`writer` hooks for routes; first view
  auto-reads once). View objectNames `stlExport_{source,selection,scale,unit,
  precision,read,triangles,boundaries,walls,winding,volume,bounds,warning,
  warningText,ack,status,cancel,save}`; Save tooltip and `unavailable`
  property carry the reason. Scale = spin box + unit combo (model length, mm,
  cm, m, in) so dock rebuilds lose no draft. Shell hooks `exportStateChanged`,
  `exportQueryInFlight`. moc via `qt6_wrap_cpp(EVOLVER_EXPORT_MOC)` (gui has
  no AUTOMOC). Only the "Current" source is offered (retained = later step).
  `bin/evolver-gui.exe` updated (cmp); gui-unit unaffected.
- s4 2026-12-22: `--verify-stl-export` route (gui/export/verify_stlexport.cpp,
  registered in shell.h, verificationroutes.inc, CMake tail, regression-routes.txt;
  route-inventory 0 errors) 55 PASS; first run found the selection carrying over
  between models -> fixed: a new model (label#generation) defaults to its first
  body, else free facets (decision: per-model default beats a sticky choice
  because body ordinals and free facets are model-specific). Independent reader
  `planning/gui/validation/se-fit-export/stl_reader.py` 66 PASS on 7 outputs +
  CLI `fe/stl.cmd` comparison PASS. Route captures the tab page
  (stlExportPage, 294x715) and window; the dock is only ~120 px tall in a
  1280x800 route window, so Screen 12 canonical captures need a 1440x900 dock
  arrangement (later). `bin/evolver-gui.exe` updated (cmp); gui-unit not
  rebuilt (only a shell.h declaration changed for it; s2 build still current).
- s5 2026-12-22: E1 retained mesh (D-EXP-3): Source combo "Saved mesh..." (hook
  `chooseMesh`) -> `readRetained(path)`: SHA-256 of the file, then a disposable
  sandboxed `Mcp::HeadlessWorkspace` (engine = live `executablePath()`, cwd and
  transcript in a QTemporaryDir, Policy roots: scratch rw, mesh dir ro) loads it,
  queryState (counts, representation, caps) then the same vertex/facet pages;
  digest rechecked after the read; workspace shut down (policy+scratch kept alive
  by the shutdown lambda). Identity = content hash: display uses a size+mtime
  cache, Save rehashes. Live engine never queried (no exportQueryInFlight).
  Reason: content identity survives copies and detects edits; a separate engine
  keeps the live document and revision untouched (plan E1, E4 isolation).
  Route 78 PASS, reader 80 PASS + retained-vs-live compare. `bin/evolver-gui.exe`
  updated (cmp). Docs (gui/README.md, user-guide.html) and help catalog entries
  for the stlExport_* controls are still missing for all of E1 (next session).
- s6 2026-12-22: E1 docs (gui/README.md section, user-guide `#stl-export`) and 9
  `design.stlExport_*` help entries; controlHelpLint/controlHelp/mcpDrift pass. Route
  race: reread after `reverse_orientation` raced the revision (Save refused as stale,
  correctly); route now waits for a settled revision (`settled(before)`), 78 PASS.
  `bin/evolver-gui.exe`, `bin/evolver-gui-unit.exe` updated (cmp).
- s6 E2 step 1: bridge.c publishes `view_transform_matrices` (+count, truncated flag),
  facet `no_transform`, cap `transform_matrix_array`; real-engine harness 59 PASS.
  `bin/evolver-engine.exe` rebuilt. Design D-EXP-4 recorded in DECISIONS-EXPORT.md.
- s7 2026-12-22: E2 core in `gui/export/stlexport.{h,cpp}` (D-EXP-4): Operation/copies/seam options,
  `addTransforms`, matrix helpers, copy list with repeat skip, 2M-triangle and 64-copy bounds, weld
  (1e-9 x diagonal, different copies only) and coincident-face removal, sidecar `transform` object.
  3 new suites (stlExportReflectedHalfBox 14, CoincidentSeams 4, ViewTransforms 15); all 9 stlExport
  suites 90 PASS. A test expectation (reflect Y "copies do not touch") was wrong: the half box y=0
  face lies on that mirror and is correctly removed as an interior wall; assertion corrected.
  `bin/evolver-gui-unit.exe` and `bin/evolver-gui.exe` rebuilt and copied (cmp OK); the GUI
  only gains the sidecar `transform` object until the panel exposes the options. Panel not started.
- s8 2026-12-22: E2 panel "Transformed copies" (stlExport_operation/copies/seam/reflectedNormals;
  view items only when the source holds >1 untruncated engine transforms; a view operation the
  newly read model cannot carry falls back to None, reflections stay; ack resets when operation,
  index, copies or seam change; suggested name gains -reflectx/-view1/-allviews). Transforms read
  from state `display` (live page 1 and retained queryState; both confirmed by the route).
  Fixture `validation/se-fit-export/fixtures/halfcat.fe`; route section 9; reader doubled-face and
  mirror checks. Dump bumps the live revision (3 -> 5) - not an export defect, noted only.
  `bin/evolver-gui.exe` updated (cmp); gui-unit unchanged since s7 (core untouched).
  No shared integration file touched this session.
- s9 2026-12-22: E2 help (4 `design.stlExport_*` entries: operation, copies, seam,
  reflectedNormals; the label has no `act`); controlHelpLint 12 PASS, controlHelp, mcpDrift
  pass. Docs: README "### Transformed copies (SE-FIT E2)", user-guide paragraphs.
  Decision (adjoint lesson, plan card E2): delivered as a short user-guide lesson note
  (Schwarz reflection, adjoint swaps straight lines and symmetry planes, how to complete
  a patch with Export STL reflections). A bundled interactive tutorial is NOT built:
  `fe/bonnet_movie.cmd`/`cmccousin.cmd` read `adjoint.cmd`, which is not shipped in fe/,
  and the E2 acceptance column does not require it. Recorded as an outstanding gap
  (optional polish, final report). Ledger s1-s5 moved to LEDGER-ARCHIVE.md.
  `bin/evolver-gui.exe`, `bin/evolver-gui-unit.exe` updated (cmp).
- s9 step 2: viewport STL preview (D-EXP-5). Reason: approved Screen 12 draws the export
  (original vs reflected copy, merged seam, open loops, "STL preview" chip); the numeric
  panel alone cannot show a "visible seam". Plan gains triangleCopy, boundarySegments,
  seamSegments; `gui/export/stlpreview.{h,cpp}` builds a model-unit DesignScene (copy 0
  frontTint, copies `finish`, seam = pinnedLines accent 3 px, open boundary = windowLines
  edgeConstraint 2 px, wireframe <= 50k triangles); `stlpreviewchip.cpp` paints the chip.
  Viewport draws it instead of the live surface while the latest Export STL page is
  visible and the plan is writable (controller event filter on Show/Hide). Unit
  stlExportPreview 7 PASS; route 112 PASS, 0 FAIL (route does not assert the preview yet).
  Camera is the live engine camera (no refit for the doubled extent) - check in captures.
  `bin/evolver-gui.exe`, `bin/evolver-gui-unit.exe` updated again (cmp).
- s10 2026-12-22: route asserts the viewport preview (section 5 stale chip, section 9 scene
  counts, seam/boundary lines, chip, framing by saturated-pixel border test, Report tab clears,
  tab return); `Viewport::exportPreviewChipText()` accessor (viewport.h, shared, +1 line).
  Route 121 PASS, reader 116 PASS. Framing decision: keep the engine camera (no refit). Reason:
  the engine owns the camera (D-003, gui/AGENTS.md); halfcat's display already includes its
  mirror so the frame fits. A reflection beyond the live display extent (e.g. Reflect Z on a
  model without that transform) can exceed the frame; recorded as optional polish (gap).
  `bin/evolver-gui.exe`, `bin/evolver-gui-unit.exe` updated (cmp).
- s10 step 2: route section 10 Screen 12 captures (both themes, 1440/1280/1000), 137 PASS;
  controller rebuilds the preview on QEvent::PaletteChange (theme switch recolour). Agent
  visual verdict: not passed (Evolve workspace capture; see checks.txt s10). Planned D-EXP-6:
  in Design (Local camera) paint the export preview instead of the design scene with a
  paint-time camera = current orientation fitted to the preview bounds (copy of
  Viewport::fit(insets) similarity branch), skip design overlays while previewing; then
  capture in the Design workspace. `bin/evolver-gui.exe`, `bin/evolver-gui-unit.exe` (cmp).
- s11: D-EXP-6 Design-workspace preview (paint-time fitted camera; design overlays and start card hidden) and labels (Original / Reflected copy / Open loop k / Merged seam; pure previewLabels, unit-tested). Route section 10 captures in Design: 143 PASS, reader PASS; stlExportPreview unit 15/15. Chip moves right of the Design Browser. Captures build-gui/s11-route3. `bin/evolver-gui.exe`, `bin/evolver-gui-unit.exe` updated (cmp).
- s12 2026-12-22: Screen 12 evidence `validation/se-fit-export/screens.md` (GATES format, 6 captures
  hashed, landmarks, 6 recorded differences, agent verdict PASS WITH DIFFERENCES). Route: halfcat
  `g 20` (reads as a catenoid), Browser folded, dock at top per capture; 145 PASS, reader PASS.
  Light-theme dark viewport is the Design default (viewport.cpp designGuideColours), not export.
  Not changed (shared Codex areas, recorded for the user): Results ribbon Export/Review groups,
  sticky Cancel/Save footer in the dock scroll area. `bin/evolver-gui.exe` updated (cmp).
- s12 step 3: preview docs (README paragraph, user-guide `<p>`). E3 started: D-EXP-7 recorded
  (DECISIONS-EXPORT.md); `gui/export/sequence.h` committed as the spec, NOT built yet (no .cpp,
  no CMake line). Stopped at the soft context wind-down.

## Sessions s13-s17 (moved from LEDGER.md in s20)
- s13 2026-12-22: E3 core `gui/export/sequence.cpp` + unit `sequenceCore` 37 PASS (commit 940260fa).
  Sequence tab `gui/export/sequencepanel.{h,cpp}` (SequenceController, Results dock tab 3): folder
  scan, Filter/Order/Lock camera, frame table, prev/Play/next, position, gap note, trust note; frames
  read one by one in a disposable HeadlessWorkspace (D-EXP-3 pattern); a refused load = Malformed and
  the reader is replaced (HeadlessWorkspace failure is sticky); plan(AllFacets) -> previewScene; a
  gap keeps the last Ready frame drawn with a chip note; locked camera = union of Ready bounds via
  scene.low/high (Design paint-time fit). Fixture `fixtures/sequence/` mound.fe dumps (angle 75, 90,
  120; 105 missing) made with bin/evolver.exe (`angle := a; r; g 20; r; g 20; dump`). Decision: Missing
  or Malformed frame keeps the previous Ready geometry visible (honest chip) rather than reverting
  the viewport to the live surface. Builds only; route not written (soft wind-down).
  `bin/evolver-gui.exe`, `bin/evolver-gui-unit.exe` updated (cmp).
- s14 2026-12-22: E3 route `gui/export/verify_sequence.cpp` (`--verify-sequence`, registered in
  verificationroutes.inc, shell.h, CMake, regression-routes.txt): 56 PASS, ~10 s. Builds a temp
  folder (fixture dumps + garbage 135 + copy as 150) under the route DIR. Panel fixes found by the
  first capture: State column was cut off at a 274 px dock -> contents-sized columns, Source
  stretch + middle elide, no horizontal scroll, table height fits up to 10 rows, compact
  prev/Play/next, folder label shows the folder name (full path tooltip). Decision: keep the
  app-wide Responsive form stacking (Filter/Order labels above fields in a narrow dock) rather
  than override it per panel. `bin/evolver-gui.exe` updated (cmp).
- s14 step 2: 8 `design.sequence_*` help entries, user-guide `#sequence`, README section; help
  suites pass. `bin/evolver-gui.exe`, `bin/evolver-gui-unit.exe` updated (cmp). Soft wind-down.
- s15 2026-12-22: decision: E4/E5 before the Screen 13 captures (the mockup's Overlays group and
  viewer button are E4/E5; capturing first would repeat evidence). D-EXP-8 (E5 overlays) recorded.
  Engine probe (bin/evolver.exe, cube.fe refined): `mean_curvature` is signed by `vertexnormal`
  (outward sphere +1/R); mean H*R = 1.0136, 1.0035, 1.0009, 1.0002 at 1-4 refinements, relative sd
  0.0000/0.0024/0.0036/0.0019 (pointwise spread from the irregular cube-corner mesh). Redirection
  is `>>>` (overwrite); `>` is a comparison. Core `reviewoverlay.{h,cpp}` committed (43ad691b),
  not in CMake and not compiled. Fixture `fixtures/bubble/` (cube.fe `r; g 40` 0/1/3 times, `g 100`,
  key 2 missing, frame 3 `set body density 1`). Soft wind-down at 34% context. bin/ unchanged.
- s16 2026-12-22: E5 core in CMake + unit reviewOverlay 40 PASS (d95a3f50). E5 wiring: overlay read
  after the facet pages, Overlays group, PreviewOverlay legend/centroid/mass markers painted in
  stlpreviewchip.cpp through the preview projection; defaults colour = Mean curvature, scale = Fixed,
  centroid on (match the Screen 13 mockup state). Decision: unsupported field colours all facets with
  the no-data colour (mutedText) and shows the reason as the legend text, never a ramp. Mass center
  marker (ring) shown whenever available. --verify-sequence still 56 PASS. bin/evolver-gui.exe and
  bin/evolver-gui-unit.exe updated (cmp). Soft wind-down at 35% context.
- s17 2026-12-22: ledger s6-s12 archived. E5 route: `--verify-sequence` sections 8 (mound overlays) and 9
  (bubble numerics), 92 PASS. The overlay path works end to end (reader accepts the `>>>` command).
  Bubble |H R - 1| 0.057/0.014/0.0009, centroid within 1.4e-15. Note: the mound legend range starts at 0
  because the fixed table-top display facet is flat (engine H is geometric, unprojected force): honest,
  not changed. E5 help (4 entries) + README/user-guide overlay docs; help suites pass.
  `bin/evolver-gui.exe`, `bin/evolver-gui-unit.exe` updated (cmp).
- s17 E4 inventory (no code yet): no viewer or read-only entry point exists in gui/ (grep). The approved
  Screen 13 puts "Open read-only viewer..." at the foot of the Sequence tab. Finding: a second `Viewport`
  in CameraMode::Local with `setExportPreview(scene)` paints through the shared renderer with the
  paint-time fitted camera (viewport.cpp paintGL line ~312) and skips design overlays (line ~340), so it
  can be the read-only viewer. Readers already run with `--sandbox` (Mcp::Policy::sandbox defaults true).
  Soft wind-down at 34% context before the D-EXP-9 decision.
