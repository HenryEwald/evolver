<!--
Handoff template. Every session overwrites this whole file at the end and keeps
these sections. Keep it under about 150 lines. History goes in LEDGER.md,
checks.txt, INTEGRATION.md and commit messages.
STATUS is one of CONTINUE, DONE, BLOCKED (see GOAL.md "Definition of done").
-->
STATUS: CONTINUE

## Session
Session 6 (2026-12-22) ended at the soft context wind-down. Next is session 7.

## Where things stand
- Last commits: 0441ae79 (E1 docs, help, route settle), 51e116aa (E2 engine
  fields) + this handoff commit.
- E1 complete: docs (`gui/README.md` "STL export (SE-FIT E1)",
  `gui/user-guide.html#stl-export`), 9 `design.stlExport_*` help entries,
  route 78 PASS after a route-only race fix (`settled(before)` in
  `gui/export/verify_stlexport.cpp`), reader 80 PASS. checks.txt s6.
- E2 step 1 done: `src/bridge.c` publishes optional `display.view_transform_
  matrix_count`, `display.view_transform_matrices` (each a FLAT row-major list
  of (sdim+1)^2 exact strings; index 0 normally identity),
  `display.view_transform_matrices_truncated`, facet page `no_transform`,
  capability `transform_matrix_array`. Documented in protocol.md and
  schema.json. Real-engine harness 59 PASS. The new fields have NOT yet been
  observed directly; the E2 route must check them.
- E2 design fixed in D-EXP-4 (`DECISIONS-EXPORT.md`): read it before coding.
- bin/: `evolver-gui.exe` (s6, sha256 f7a42... then rebuilt for the route
  fix, cmp OK), `evolver-gui-unit.exe` (s6, cmp OK), `evolver-engine.exe` (s6,
  rebuilt in place by build-native, 74d621718cabe993...). `evolver.exe` s1.
- Uncommitted work: none.

## Next
1. E2 core in `gui/export/stlexport.{h,cpp}` per D-EXP-4: Options gain
   operation (None, ReflectX/Y/Z, ViewTransform k, AllViewTransforms), copies,
   seam policy (Merge/Keep); Source gains `QVector<std::array<double,16>>
   transforms`, `transformsTruncated`, per-facet `noTransform`
   (`addFacetPage` reads `no_transform`). `plan()` currently builds one
   vertex-index table (line ~146) and one triangle list: generalise to copies
   (vertex key = copy index + ordinal, then optional weld by grid hash),
   coincident-face removal, counts (copies, skipped copies, seam faces
   removed, welded vertices), sidecar fields. Diagnostics text "8,192 x 2 =
   16,384" style for triangles. `unsupported()` keeps refusing torus/symmetry.
   Unit tests in `gui/tests/test_stlexport.cpp` (reflected half box closes,
   volume doubles, normals outward, repeated reflection skipped, singular and
   non-affine refused, coincident wall removed, keep policy keeps boundary).
2. Panel: "Transformed copies" section (`stlExport_operation`, `_copies`,
   `_seam`, `_reflectedNormals`) between Precision and Output preview, as in
   `planning/gui/se-fit-mockups/approved/12-dark.png`. Live source reads the
   matrices from `shell.engine->stateValues["display"]`; retained source from
   the headless `queryState` values (check where readRetained stores state).
   Help entries + docs for the new controls (same pattern as s6).
3. Fixture: `planning/gui/validation/se-fit-export/fixtures/halfcat.fe` (open
   tube film, one ring on x=0, one at x=1, fixed vertices, `VIEW_TRANSFORMS 1`
   = diag(-1,1,1,1)). Extend the route (or add `--verify-stl-transform`):
   reflect X vs "View transform 1" vs "All" give identical STL; transforms on
   does not double copies; 2 open loops after merge; retained source; revision
   and source facets unchanged. Extend `stl_reader.py` with extent, normals
   and duplicate-face checks (tolerances fixed first).
4. Screen 12 captures (1440x900, 394 px dock), then E3-E5, Screen 13, output
   release gate.

## Needs the user
- Final visual approval of Screens 12 and 13 later.

## Facts the next session needs
- Route launch (Git Bash, worktree root): `QT_SCALE_FACTOR=0.6666666667
  timeout 400 bin/evolver-gui.exe --engine bin/evolver-engine.exe --model
  fe/cube.fe --directory . --verify-stl-export DIR -qwindowgeometry
  1280x800+-4000+-4000`; result `DIR/checks.txt`. Reader: `py -3
  planning/gui/validation/se-fit-export/stl_reader.py check DIR`.
- Engine build: `PATH=/c/TDM-GCC-64/bin:$PATH cmake --build build-native
  --target evolver-engine -j 4` writes `bin/evolver-engine.exe` directly.
  Real-engine harness: `py -3 gui/protocol/test_real_engine.py
  bin/evolver-engine.exe` (~3 min). `test_protocol.py` needs the mock fixture
  from a gui/protocol build (not built here).
- GUI build: `PATH=/c/Qt/Tools/mingw1310_64/bin:/c/Qt/6.8.3/mingw_64/bin:$PATH
  cmake --build build-gui --target evolver-gui evolver-gui-unit -j 4 > log`.
  Unit suites run one name per invocation: `evolver-gui-unit.exe stlExportCube`
  (suites are `UNIT_SUITE(name)`; s2 total 57 checks across 5 stlExport* suites).
- Files are CRLF: README.md, user-guide.html, controls.json, bridge.c,
  protocol.md. Patch with Python `newline=''` and CRLF-aware replace (see
  `build-gui/tmp/*.py` from s6 for examples).
- Route checks: call `settled(before)` after any model-changing dispatch; a
  command can publish more than one revision.
- NEVER run `py -3 -` (hangs); write scripts to `build-gui/tmp/`.
- Evaluate a route condition into a bool before building its label (GCC
  argument order). QComboBox::activated needs an explicit emit in routes.
- gui has NO AUTOMOC (`qt6_wrap_cpp`). `Mcp::Workspace` has no Q_OBJECT.
- Codex works concurrently in the main checkout: `-j 4`, off-desktop windows.

## Warnings
- Never touch the main checkout or the original se-fit relay.
