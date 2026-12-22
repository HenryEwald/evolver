# SE-FIT-EXPORT relay ledger

Keep under about 15k characters. Move closed items to LEDGER-ARCHIVE.md.

## Environment
- Worktree `C:\Users\Henry\Documents\Research\evolver-se-fit-export`, branch
  `claude/se-fit-export`, base 690b4a49 (from `claude/admiring-dirac-vdqef6`).
- GUI: `build-gui` (Qt 6.8.3, MinGW-w64 13.1.0). Engine: `build-native`
  (TDM-GCC 10.3). Executables copied to this worktree's `bin/`.

## Card status
| Card | State | Evidence |
|---|---|---|
| E1 | core + unit (s2); dock (s3); route + reader + CLI compare (s4); retained mesh source, route 78 PASS, reader 80 PASS (s5); docs + 9 help entries, route race fix (s6) | checks.txt s2, s4, s5 |
| E2 | engine fields (s6); core + 3 unit suites (s7); panel, halfcat fixture, route 112 PASS, reader 116 PASS (s8); 4 help entries + docs + lesson note (s9); Screen 12 captures next | checks.txt s6-s8 |
| E3 | D-EXP-7 planned, sequence.h spec (s12); core + unit sequenceCore 37 PASS (s13); Sequence tab built (s13); route `--verify-sequence` 56 PASS, narrow-dock layout fixed, 8 help entries + docs (s14); Screen 13 captures next | checks.txt s13, s14 |
| E4 | not started | |
| E5 | D-EXP-8 + core + bubble fixture (s15); core built, unit reviewOverlay 40 PASS; panel + viewport wiring (s16); route checks next | checks.txt s16 |

## Screens
| Screen | Functional | Agent visual | User approval |
|---|---|---|---|
| 12 | route 145 PASS both themes, 3 sizes (s12) | PASS WITH DIFFERENCES, validation/se-fit-export/screens.md (s12) | pending |
| 13 | not started | | |

## Inventory (session 1, 2026-12-22)
- STL: CLI `fe/stl.cmd` prints one ASCII `solid` of all facets, `%f` (6 dp),
  facet orientation, no body split: keep as CLI baseline for comparison. GUI
  has no STL writer; `files.cpp:105` export formats (PS, OOGL, OFF, triangle,
  Softimage) have no STL slot. STL reader `gui/cad/meshreaders.h` `readStl`
  (ASCII+binary) exists for import: usable as a second in-repo reader in unit
  tests (shares no code with a new writer).
- Exact geometry: element pages (`Engine::queryElements`, protocol D-042),
  vertex `coordinates` as decimal strings; facet `corners[].vertex` in facet
  orientation, `front_body`/`back_body` refs (`src/bridge.c:1094`). Display
  snapshot (`snapshot.h`) is display-space floats with no body or sign: not an
  export source. Paging pattern: `gui/mcp/tools_export.cpp:132` (`export_data`
  CSV, 200/page, generation+revision stability check, `.json` sidecar).
  `Mcp::Workspace::queryElements` serves both live (ShellWorkspace, automation
  only) and disposable `HeadlessWorkspace` (usable for retained .dmp, E3).
- Atomic writes: `gui/atomicwrite.h` (QSaveFile, no direct fallback, writer
  hook for short-write tests); test-mode guard `gui/testwritepolicy.h`.
- Results dock: `Shell::buildFluidResults` (`gui/fluid/resultspanel.cpp:99`),
  tabs Report, Sweep (line 228); no geometry export.
- Centroid: `fluid/centroidresults.cpp` volume centroid = published moments /
  volume x L0, plus container complement; no mass centre or density. Tests
  `test_bodymoments.cpp`, `test_containmentmoments.cpp`.
- Sequence playback: none. Neighbours: ModelHistory `state-N-M.dmp`,
  checkpoints `.evc`+`.dmp`, snapshot open/save (`files.cpp:847`).
- Read-only viewer: none (no `--view` entry point).
- Overlays: no curvature/scalar colour overlay; inspector reads
  `mean_curvature`; `fluid/fieldarrows.cpp` 2-D display-only acceleration
  field widget.
- Transforms: snapshot already holds expanded transform copies
  (`transformIndex`), manifest `transforms_applied`; no generator matrices.
- Tests: unit target `evolver-gui-unit` (`target_sources(... tests/test_x.cpp)`),
  routes via `gui/verificationroutes.inc` or the `main.cpp` chain.

## Decisions
- 2026-12-22: parallel worktree authorized by the user for Phase 5.
- D-EXP-1 (s1 planned, s2 coded): E1 core in new `gui/export/stlexport.{h,cpp}`
  (pure: pages -> Source, plan(selection, scale, digits, ascii/binary) ->
  triangles + diagnostics: degenerate, boundary edges, open loops, nonmanifold,
  inconsistent winding, signed volume, bounds; writers; `<file>.stl.json`
  assumptions sidecar; save() rechecks generation/revision (current) or dump
  SHA-256 (retained), requires open-film acknowledgement, AtomicWrite).
  Body selection: `front_body==B` as-is, `back_body==B` reversed (cube.fe face
  1 lists 1,2,6,5: normal -y, outward, so a positive body facet is outward).
  Free facets: neither body. Refuse string/simplex, sdim!=3, torus/symmetry
  (E2). Quadratic/Lagrange: corner triangles, midpoints listed as omitted.
  Reason: exact engine decimals (gui/AGENTS.md rule 1); snapshot lacks bodies.
- D-EXP-2 (s1, planned): live paging via a small Shell hook: an
  `exportStateChanged` callback beside `agentStateChanged` (`shell.cpp:1487`)
  and an `exportQueryInFlight` flag honoured by `pumpElementQueries`
  (`inspector.cpp:168`); retained mesh via `Mcp::HeadlessWorkspace`. UI: an
  "Export STL" tab in the Results dock (`resultspanel.cpp:228`), Screen 12
  layout. Independent reader: stdlib Python parser (numpy-stl/trimesh absent).

## Sessions
- s1-s5 (archived in LEDGER-ARCHIVE.md): builds + inventory (s1); E1 core + unit (s2); live reader
  + dock (s3); route + independent reader (s4); retained mesh D-EXP-3 (s5).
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
