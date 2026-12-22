<!--
Handoff template. Every session overwrites this whole file at the end and keeps
these sections. Keep it under about 150 lines. History goes in LEDGER.md,
checks.txt, INTEGRATION.md and commit messages.
STATUS is one of CONTINUE, DONE, BLOCKED (see GOAL.md "Definition of done").
-->
STATUS: CONTINUE

## Session
Session 7 (2026-12-22) ended at the soft context wind-down. Next is session 8.

## Where things stand
- Last commits: c64bc910 (E2 core + unit tests) + this handoff commit.
- E1 complete (s1-s6). E2 engine fields done (s6). E2 core done (s7):
  `gui/export/stlexport.{h,cpp}` now has `Matrix` (row-major 4x4, applied to
  (x,y,z,1), normalised by w), `Facet::noTransform`, `Source::transforms /
  transformCount / transformsTruncated`, `addTransforms(source, displayObj)`,
  `Options::operation / transformIndex / copies / seam`, `Operation`
  {None, ReflectX/Y/Z, ViewTransform, AllViewTransforms}, `Seam` {Merge, Keep},
  `kMaxCopies` 64, `kMaxTriangles` 2,000,000, helpers `operationWord`,
  `identity`, `reflection(axis)`, `determinant`, `matrixProblem`, `sameMatrix`.
  `Diagnostics` gained copies, skippedCopies, reflectedCopies,
  trianglesPerCopy (-1 when copies differ), trianglesBeforeSeam,
  seamFacesRemoved, weldedVertices, weldTolerance; `Plan::copyMatrices`.
  Sidecar has a `transform` object (operation, matrices, determinants, seam,
  weld rule/tolerance, counts). Semantics: original is copy 0 (except
  AllViewTransforms = exactly the engine list, copy count ignored, plus
  no_transform facets once untransformed); ViewTransform copies skip
  no_transform facets; weld only between different copies.
- Unit: 9 stlExport suites, 90 PASS (new: stlExportReflectedHalfBox 14,
  stlExportCoincidentSeams 4, stlExportViewTransforms 15).
- bin/: `evolver-gui.exe` and `evolver-gui-unit.exe` rebuilt s7 (cmp OK);
  `evolver-engine.exe` s6; `evolver.exe` s1.
- Uncommitted work: none. checks.txt has no s7 entry yet (add the unit
  counts with the next evidence batch).

## Next
1. Panel (`gui/export/stlexportpanel.cpp` `buildView`, ~line 554): add a
   "Transformed copies" heading + form between Precision/Read row and
   "Output preview", as in `planning/gui/se-fit-mockups/approved/12-dark.png`
   (crop of the dock: `build-gui/tmp/crop12.py` writes
   `build-gui/tmp/m12-dock.png`; view it downscaled once). Widgets:
   `stlExport_operation` (combo: None, Reflect across X=0/Y=0/Z=0, View
   transform k for k in 1..transforms-1, All view transforms; view items only
   when `src.transforms` non-empty and not truncated), `stlExport_copies`
   (spin 1..64, disabled for None/All), `stlExport_seam` (Merge coincident
   edges / Keep copies separate), `stlExport_reflectedNormals` (label: e.g.
   "Corrected: N copies reversed" from d.reflectedCopies). Triangles text:
   "8,192 x 2 = 16,384" when d.copies > 1 and trianglesPerCopy >= 0, plus
   seam removed / welded counts. Connect with `QComboBox::activated` and
   `setOptions`. Reset ack when operation/seam changes (closure changes).
   `suggestedPath` could add "-reflectx" etc.
2. Source wiring: live read (`published()`, pages==1 branch ~line 192): call
   `StlExport::addTransforms(reading, v.value("display").toObject())`;
   retained `retainedState` (~line 387) same with `v`. Check that the
   headless queryState values include "display" (bridge publishes display
   inside state values; verify the key path in a route).
3. Help entries + docs for the 4 new controls (pattern from s6:
   `design.stlExport_*` help, gui/README.md "STL export (SE-FIT E1)" section,
   user-guide `#stl-export`; CRLF files). The plan card also asks for an
   "adjoint minimal-surface lesson" (docs; decide scope, record in ledger).
4. Fixture `planning/gui/validation/se-fit-export/fixtures/halfcat.fe` and
   route extension (`--verify-stl-export` or new `--verify-stl-transform`):
   reflect X == View transform 1 == All, no doubled copies, 2 open loops,
   retained source, revision unchanged; directly observe the engine's
   `display.view_transform_matrices` fields. Extend `stl_reader.py`
   (extent, normals, duplicate faces; tolerances fixed first).
5. Screen 12 captures (1440x900, 394 px dock), then E3-E5, Screen 13,
   output release gate.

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
  bin/evolver-engine.exe` (~3 min).
- GUI build: `PATH=/c/Qt/Tools/mingw1310_64/bin:/c/Qt/6.8.3/mingw_64/bin:$PATH
  cmake --build build-gui --target evolver-gui evolver-gui-unit -j 4 > log`.
  Executables land in `build-gui/gui/bin/` (copy both to `bin/`, cmp).
  Unit suites run one name per invocation:
  `build-gui/gui/bin/evolver-gui-unit.exe stlExportCube` (needs the Qt kit
  on PATH).
- A helper named `apply(Matrix, ...)` collides with std::apply via ADL; use
  distinct names for free functions taking std::array.
- Files are CRLF: README.md, user-guide.html, controls.json, bridge.c,
  protocol.md. Patch with Python `newline=''` (scripts in `build-gui/tmp/`).
- Route checks: call `settled(before)` after any model-changing dispatch.
- NEVER run `py -3 -` (hangs); write scripts to `build-gui/tmp/`.
- Evaluate a route condition into a bool before building its label (GCC
  argument order). QComboBox::activated needs an explicit emit in routes.
- gui has NO AUTOMOC (`qt6_wrap_cpp`). `Mcp::Workspace` has no Q_OBJECT.
- Codex works concurrently in the main checkout: `-j 4`, off-desktop windows.

## Warnings
- Never touch the main checkout or the original se-fit relay.
