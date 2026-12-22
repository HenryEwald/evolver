<!--
Handoff template. Every session overwrites this whole file at the end and keeps
these sections. Keep it under about 150 lines. History goes in LEDGER.md,
checks.txt, INTEGRATION.md and commit messages.
STATUS is one of CONTINUE, DONE, BLOCKED (see GOAL.md "Definition of done").
-->
STATUS: CONTINUE

## Session
Session 8 (2026-12-22) ended at the soft context wind-down. Next is session 9.

## Where things stand
- Last commits: e579b4f5 (E2 panel, fixture, route, reader) + this handoff commit.
- E1 complete (s1-s6). E2: engine fields (s6), core + unit (s7), panel + route +
  reader (s8). Remaining E2 work: help entries, docs, Screen 12 captures.
- Panel (`gui/export/stlexportpanel.cpp` buildView): "Transformed copies" heading
  after the Read row, form rows Operation (`stlExport_operation`, item data
  QVariantList{int(Operation), transformIndex}), Copies (`stlExport_copies`
  QSpinBox 1..64, enabled for reflect / view transform k), Seam
  (`stlExport_seam`, enabled unless None), Reflected normals
  (`stlExport_reflectedNormals`: "No copies" / "Reversed for winding (N of M
  copies mirrored)" in `t.finish` green / "No mirrored copies; winding kept").
  Triangles label "192 × 2 = 384" (English grouping), plus seam removed,
  repeated copies skipped, vertices welded. Transforms come from state
  `display` via `readTransforms` (live page 1 and retained queryState).
- Route `--verify-stl-export` 112 PASS; reader 116 PASS (doubled faces, x mirror
  symmetry, `mirror_rel` 1e-12). Evidence in checks.txt s8.
- bin/: `evolver-gui.exe` rebuilt s8 (cmp OK; the route file's header comment
  was edited after that build, comment only). `evolver-gui-unit.exe` s7 (core
  unchanged since). `evolver-engine.exe` s6; `evolver.exe` s1.
- Uncommitted work: none.

## Next
1. Help entries for the 4 new controls: append to `gui/help/controls.json`
   (CRLF; pattern in `build-gui/tmp/help_e1.py`: ids `design.stlExport_operation`,
   `_copies`, `_seam`, `_reflectedNormals`, manual `#stl-export`, since
   "SE-FIT E2"). Then run unit suites controlHelpLint, controlHelp, mcpDrift
   (one name per invocation, Qt kit on PATH). Rebuild gui + gui-unit, copy to
   bin/, cmp. Update INTEGRATION.md (shared file touched).
2. Docs: gui/README.md "STL export (SE-FIT E1)" section and user-guide
   `#stl-export` (both CRLF): transformed copies, determinant/winding rule,
   weld tolerance 1e-9 x diagonal, coincident faces removed, view transforms
   from engine (no_transform facets skipped), All = engine list, bounds 64
   copies / 2M triangles, sidecar `transform`. Plan card asks for an "adjoint
   minimal-surface lesson": decide scope (likely a short user-guide note or
   out of scope; record the decision in the ledger).
3. Screen 12 captures (1440x900, 394 px dock, both themes, canonical +
   compact) and agent comparison vs `planning/gui/se-fit-mockups/approved/12-*.png`;
   route already shoots `screen12-halfcat-reflect.png` (tab page only).
4. Then E3 (sequence playback), E4 (viewer), E5 (overlays): verify existing
   capability first; Screen 13; output release gate.

## Needs the user
- Final visual approval of Screens 12 and 13 later.

## Facts the next session needs
- Route launch (Git Bash, worktree root): `QT_SCALE_FACTOR=0.6666666667
  timeout 400 bin/evolver-gui.exe --engine bin/evolver-engine.exe --model
  fe/cube.fe --directory . --verify-stl-export DIR -qwindowgeometry
  1280x800+-4000+-4000`; result `DIR/checks.txt` (~2 min). Reader: `py -3
  planning/gui/validation/se-fit-export/stl_reader.py check DIR`.
- GUI build: `PATH=/c/Qt/Tools/mingw1310_64/bin:/c/Qt/6.8.3/mingw_64/bin:$PATH
  cmake --build build-gui --target evolver-gui evolver-gui-unit -j 4 > log`.
  Executables land in `build-gui/gui/bin/` (copy to `bin/`, cmp). Unit suites:
  `build-gui/gui/bin/evolver-gui-unit.exe stlExportCube` (Qt kit on PATH).
- Engine build: `PATH=/c/TDM-GCC-64/bin:$PATH cmake --build build-native
  --target evolver-engine -j 4` writes `bin/evolver-engine.exe` directly.
- `dump` bumps the live revision; take revision baselines after it.
- Dumps store 15 significant digits: compare retained vs live by topology and
  bounds, not bit-exact triangles.
- Theme has no "success" token; `t.finish` is the green.
- A helper named `apply(Matrix, ...)` collides with std::apply via ADL.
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
