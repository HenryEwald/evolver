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
| E2 | engine fields (s6); core + 3 unit suites (s7); panel, halfcat fixture, route 112 PASS, reader 116 PASS (s8); help/docs + Screen 12 captures next | checks.txt s6-s8 |
| E3 | not started | |
| E4 | not started | |
| E5 | not started | |

## Screens
| Screen | Functional | Agent visual | User approval |
|---|---|---|---|
| 12 | not started | | |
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
