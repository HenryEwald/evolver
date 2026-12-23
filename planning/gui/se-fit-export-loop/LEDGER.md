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
| E2 | engine fields (s6); core + 3 unit suites (s7); panel, halfcat fixture, route 112 PASS, reader 116 PASS (s8); 4 help entries + docs + lesson note (s9); delivered; Screen 12 captures (s10-s12); final tree route 145 PASS, reader 116 PASS (s20) | checks.txt s6-s8, s12, s20 |
| E3 | delivered: core + unit sequenceCore (s13); Sequence tab (s13); route `--verify-sequence`, 8 help entries + docs (s14); Screen 13 captures (s19); final tree 125 PASS (s20) | checks.txt s13, s14, s19, s20 |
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
- s13-s17 (archived in LEDGER-ARCHIVE.md): E3 core + Sequence tab + mound fixture (s13); route
  `--verify-sequence` + narrow-dock layout + help/docs (s14); D-EXP-8 + E5 core + bubble fixture (s15);
  E5 build, unit, wiring (s16); E5 route sections 8-9 + help/docs, E4 inventory (s17).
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
- s20 2026-12-22: no source change. Output release gate on a fresh `--verify-stl-export` (145 PASS):
  independent reader stl_reader.py (git e579b4f5, Python 3.14.3) check 116 PASS; 12 files, units
  (model length / mm x10), triangle counts, signed volumes (closed cube 1 and 1000, open surfaces not
  claimed), boundary edges/loops recorded in checks.txt s20; no discrepancies against expected.json or
  sidecars; cancelled/failed/stale writes keep the destination (route lines 38, 40, 48, 68). Final tree:
  `--verify-sequence` 125 PASS, evolver-gui-unit 453 suites 15042 passed 0 failed, `git diff --check`
  clean. Ledger s13-s17 archived. INTEGRATION.md completed. bin/ unchanged (already cmp-equal to the
  final build). STATUS: DONE.

## Final integration report (s20)
- Delivered: E1 STL export (live and retained mesh sources, ASCII 17 digits / binary, units and scale,
  orientation and selection, sidecar diagnostics); E2 transformed copies (view transforms, reflect,
  repeated-copy skip, welding); E3 frame sequence (folder scan, filter/order, playback, locked camera,
  Missing/Malformed states, disposable reader engine); E4 read-only viewer window (D-EXP-9); E5 review
  overlays (curvature colour, fixed/auto scale, centroid, mass center, D-EXP-8). Screens 12 and 13:
  functional route passes and agent records (PASS WITH DIFFERENCES) in both themes at 1440/1280/1000.
- Final validation: checks.txt s20 (release gate, routes, unit, diff check). Builds in bin/:
  evolver-gui.exe and evolver-gui-unit.exe (s19 build, cmp-equal), evolver-engine.exe (s6), evolver.exe (s1).
- Outstanding (user): visual approval of Screens 12 and 13 (screens.md differences: Results ribbon
  Export/Review groups and sticky Cancel/Save footer are shared Codex areas and not built; locked-camera
  sphere smaller than the mockup from the D-EXP-6 box fit; light-theme Design viewport stays dark);
  scientific review of E5 interpretations (D-EXP-8 sign convention, flat-per-facet mean of supported
  corners, centroid from closed facet surfaces only, mass center needs every closed body's density,
  mound legend range includes the flat fixed facet at H = 0); whether to add a packaged or command-line
  read-only viewer entry; integration into main (order and conflicts in INTEGRATION.md).
- Validation gaps: 150% display scaling not exercised (routes ran at QT_SCALE_FACTOR 0.667 at three
  window sizes); real mouse drag in the viewer not exercised (programmatic orbit only; global input is
  forbidden off-desktop); packaged/installed entry point and installer hashes not rebuilt; STL
  compatibility tested with one independent reader only (no CAD or slicer import); signed volume is
  checked only for closed surfaces.
