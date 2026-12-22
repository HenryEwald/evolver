# SE-FIT-EXPORT integration notes

- Base commit: 690b4a49 (`claude/admiring-dirac-vdqef6`, SE-FIT 113)
- Branch: `claude/se-fit-export`

## Completed commits and features
- s2: E1 STL export core (gui/export/stlexport.{h,cpp}) + unit suite (gui/tests/test_stlexport.cpp); not yet wired to the UI.
- s3: E1 live reader + Results "Export STL" tab (gui/export/stlexportpanel.{h,cpp}); route pending.
- s4: `--verify-stl-export` route (gui/export/verify_stlexport.cpp, 55 PASS), independent reader
  planning/gui/validation/se-fit-export/stl_reader.py; new model resets the export selection.
- s5: retained mesh source (HeadlessWorkspace, D-EXP-3).
- s6: E1 docs + help catalog entries; route waits for a settled revision.
- s6-s7: E2 engine transform fields (bridge.c), E2 core + 3 unit suites (campaign files only).
- s8: E2 panel controls, fixture `planning/gui/validation/se-fit-export/fixtures/halfcat.fe`
  (opened by the route from the worktree root), route section 9, reader checks; campaign files only.
- s9: E2 help (4 entries), docs (README subsection, user-guide paragraphs + symmetry lesson note).
- s9: viewport STL preview (D-EXP-5): gui/export/stlpreview.{h,cpp}, stlpreviewchip.cpp.
- s11: Design-workspace preview + labels (D-EXP-6): exportPreviewCamera, previewCopyNames/previewLoops/previewLabels.
- s12: Screen 12 evidence (planning/gui/validation/se-fit-export/screens.md); route evolves halfcat (g 20), folds the Browser; preview docs.
- s13: E3 sequence core gui/export/sequence.{h,cpp} + unit suite sequenceCore (gui/tests/test_sequence.cpp); gui/CMakeLists.txt +3 tail lines.
- s13: E3 Sequence tab (gui/export/sequencepanel.{h,cpp}), fixture planning/gui/validation/se-fit-export/fixtures/sequence/ (mound_075/090/120.dmp, 105 missing); gui/fluid/resultspanel.cpp +2 lines (include, addTab "Sequence" after Export STL; Results tab index 3); gui/CMakeLists.txt +2 tail lines. Route not yet written.

## Shared files modified
- src/bridge.c (s6): facet `no_transform` (+2 lines after `nodisplay`), `view_transform_matrices` block before the element-visibility comment in add_display, cap `transform_matrix_array` (+1 line). planning/gui/protocol.md (+1 paragraph after the periods paragraph), gui/protocol/schema.json (+3 display keys, +1 element key). Engine rebuild required after integration.
- gui/help/controls.json: 9 (s6) + 4 (s9, E2) entries appended before the closing `]` (design.stlExport_*).
- gui/README.md: new section "STL export (SE-FIT E1)" inserted before "Checkpoints and recovery (phase 20)"; s9 adds its "### Transformed copies (SE-FIT E2)" subsection. s12 adds one "Viewport preview" paragraph after the sidecar `transform` bullet.
- gui/user-guide.html: new `<h2 id="stl-export">` inserted before `<h2 id="fluid-commands">`; s9 appends two `<p>` (transformed copies, symmetry lesson) inside it; s12 appends one `<p>` (viewport preview) after the transformed-copies paragraph.
- gui/CMakeLists.txt: lines appended at the end only (stlexport.cpp, stlexportpanel.cpp, verify_stlexport.cpp + qt6_wrap_cpp EVOLVER_EXPORT_MOC, test_stlexport.cpp).
- gui/shell.h: +4 lines after `agentQueryInFlight` (exportStateChanged, exportQueryInFlight);
  +1 line after `int verifyFluidVanes(...)` (verifyStlExport declaration).
- gui/verificationroutes.inc: +1 row at the end (`stl-export`).
- planning/gui/validation/regression-routes.txt: +1 line at the end (`stl-export`).
- gui/shell.cpp: +1 line after `if(agentStateChanged) agentStateChanged();`.
- gui/viewport.h (s9): +5 lines after setGhostScene (setExportPreview, showingExportPreview, exportPreviewScene), +2 after `designGeometry,ghostGeometry` members. gui/viewport.cpp (s9): +1 `else if (live && !exportPreview...)` before `else if (live)` in paintGL, +1 `else if(!exportPreview...)` chip line before `else if(sectionEnabled)paintSection`. gui/CMakeLists.txt (s9): +2 tail lines. s10: +1 line `exportPreviewChipText()` after `exportPreviewScene()`.
- gui/inspector.cpp: pumpElementQueries guard gains `|| exportQueryInFlight`.
- gui/fluid/resultspanel.cpp: +1 include, +1 addTab line ("Export STL").
- s11 gui/viewport.cpp: paintGL Local branch gains a leading `if(Local && !exportPreview...) paintDesign(exportPreview,exportPreviewCamera(),...)`; the QPainter Local overlay line, limitPreview and designAxisHighlights conditions gain `exportPreview.triangles.isEmpty()`. gui/viewport.h: setExportPreview gains optional copyNames; +2 public lines (label texts/boxes, chip box) after exportPreviewChipText; private member line gains exportPreviewCopyNames; +1 exportPreviewCamera decl.
- s11 gui/fluid/designworkspace.cpp (Codex area, layoutDesignOverlays): start-card visibility condition gains `&&!viewport->showingExportPreview()` (+1 line). Conflict risk if Codex edits that condition.
- s16 gui/viewport.h (D-EXP-8): `#include "export/previewoverlay.h"` after designsection.h; setExportPreview also clears `exportPreviewOverlay`; +3 lines after it (comment, setExportPreviewOverlay, exportPreviewOverlayState); +1 public `exportPreviewLegendBox` after the chip box line; +1 private `exportPreviewOverlay` member after the exportPreview line. gui/CMakeLists.txt +3 E5 tail lines (reviewoverlay, previewoverlay, test_reviewoverlay). New files gui/export/previewoverlay.{h,cpp}, gui/tests/test_reviewoverlay.cpp.
- s18 E4 (D-EXP-9): new gui/export/readonlyviewer.{h,cpp} (no Q_OBJECT); gui/CMakeLists.txt +2 lines after the E3 sequencepanel line; sequencepanel.{h,cpp} gain openViewer/framePreview and the `sequence_openViewer` button; gui/help/controls.json +2 entries (design.sequence_openViewer, design.readonlyViewer_close). No shared viewport.h change.
- s19 gui/mcp/headlessworkspace.cpp (shared MCP): a failed load names the engine's first ERROR line from stderr (else its diagnostic) instead of "Model load failed: error"; +5 lines in finishCommand. Affects MCP load-failure text only; mcpCoreTools 36, mcpExport 19 PASS.

## Potential conflicts with Codex
Likely hot spots: `gui/CMakeLists.txt`, `gui/main.cpp`, `gui/actions.cpp`,
`planning/gui/validation/regression-routes.txt`, `gui/README.md`,
`gui/user-guide.html`, coverage tables, `gui/fluid/resultspanel.cpp`,
`gui/verificationroutes.inc` and `gui/shell.h` route declarations (both sides append).

## Required integration order
1. Codex's branch first; then rebase or merge this branch (separately
   authorized). Resolve additive-list conflicts by keeping both sides.

## Tests required after integration
- `evolver-gui-unit`, affected `--verify-*` routes (see regression-routes.txt),
  Screen 12/13 routes, output release gate, `git diff --check`.
