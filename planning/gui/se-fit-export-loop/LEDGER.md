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
| E1 | not started | |
| E2 | not started | |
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
- D-EXP-1 (s1, planned, not yet coded): E1 core in new `gui/export/stlexport.{h,cpp}`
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
