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
| E3 | D-EXP-7 planned, sequence.h spec (s12); core + unit sequenceCore 37 PASS (s13); Sequence tab built (s13); route `--verify-sequence` 56 PASS, narrow-dock layout fixed, 8 help entries + docs (s14); Screen 13 captures (s19) | checks.txt s13, s14 |
| E4 | D-EXP-9, viewer window + Sequence button, route section 9b (104 PASS), 2 help entries + docs (s18); no packaged entry (user) | checks.txt s18 |
| E5 | D-EXP-8 + core + bubble fixture (s15); core built, unit reviewOverlay 40 PASS; panel + viewport wiring (s16); route sections 8-9 (92 PASS), 4 help entries + docs (s17); scientific review pending (user) | checks.txt s16, s17 |

## Screens
| Screen | Functional | Agent visual | User approval |
|---|---|---|---|
| 12 | route 145 PASS both themes, 3 sizes (s12) | PASS WITH DIFFERENCES, validation/se-fit-export/screens.md (s12) | pending |
| 13 | route section 9c 124 PASS both themes, 3 sizes (s19) | PASS WITH DIFFERENCES, validation/se-fit-export/screens.md (s19) | pending |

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
- s6-s12 (archived in LEDGER-ARCHIVE.md): E1 docs + help, route race fix (s6); E2 engine fields (s6),
  core + 3 suites (s7), panel + halfcat route (s8), help/docs + viewport preview D-EXP-5 (s9), route
  preview asserts + Screen 12 captures (s10), D-EXP-6 Design preview (s11), Screen 12 evidence +
  D-EXP-7 sequence spec (s12).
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
- s18 2026-12-22: D-EXP-9 recorded. E4 built: gui/export/readonlyviewer.{h,cpp}, Sequence tab
  "Open read-only viewer..." (snapshot of the shown frame, parentless window placed over the main
  window, WA_QuitOnClose off, deleted by the controller). updatePreview refactored through
  framePreview (shared by the viewer). Route section 9b, 104 PASS; 2 help entries, README "### Read-only
  viewer (SE-FIT E4)", user-guide #sequence paragraph. Decision: no command-line or packaged viewer
  entry (packaging is the user's; recorded gap). `bin/evolver-gui.exe`, `bin/evolver-gui-unit.exe`
  updated (cmp).
- s19 2026-12-22: Screen 13 captures as `--verify-sequence` section 9c (bubble frame 2, frame 3 missing,
  locked camera, fixed curvature scale, centroid, mass center unavailable; both themes, 1440/1280/1000):
  124 PASS; agent verdict PASS WITH DIFFERENCES in screens.md. Decision: keep the D-EXP-6 box fit for
  the locked camera (sphere smaller than the mockup) rather than tune to the picture; recorded as
  difference 1. `bin/evolver-gui.exe` updated (cmp).
- s19 step 2: Malformed reason fixed in shared gui/mcp/headlessworkspace.cpp (first engine ERROR line,
  else diagnostic): "Model load failed: SYNTAX ERROR 1106: Illegal token 'this'." New route check fails
  before (r3 "...: error", r4 generic diagnostic) and passes after: --verify-sequence 125 PASS (r5);
  mcpCoreTools 36, mcpExport 19 PASS. `bin/evolver-gui.exe`, `bin/evolver-gui-unit.exe` updated (cmp).
