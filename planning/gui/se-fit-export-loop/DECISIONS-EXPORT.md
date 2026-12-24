# SE-FIT-EXPORT decisions (D-EXP-n)

Distinct id prefix so these never clash with Codex's D-nnn entries.

- D-EXP-1 (s1/s2): pure E1 core in `gui/export/stlexport.{h,cpp}`; exact engine
  decimals from element pages, never the display snapshot. Details: LEDGER.md "Decisions".
- D-EXP-2 (s1/s3): live paging through a Shell hook (`exportStateChanged`,
  `exportQueryInFlight`); Export STL tab in the Results dock rebuilt from a
  persistent `StlExportController`. Details: LEDGER.md "Decisions".
- D-EXP-3 (s5, 2026-12-22): a retained (saved) mesh is read by a disposable,
  sandboxed `Mcp::HeadlessWorkspace` running the live engine's executable in a
  temporary scratch folder, never by the live engine. Its identity is the file's
  SHA-256 (taken before loading, rechecked after the read and on every Save).
  Reason: a content digest detects any edit and survives copying, and a separate
  engine keeps the live document, revision and history untouched (plan E1;
  the same isolation E4 needs). Alternative rejected: loading the file into the
  live engine (changes the user's document) or parsing .dmp in C++ (a second
  datafile parser; the engine is the authority).

## D-EXP-4 (s6, 2026-12-22): E2 transformed copies
Screen 12 shows a "Transformed copies" section: Operation, Copies, Seam,
Reflected normals. Operations: None; Reflect across X=0 / Y=0 / Z=0 (export
defined); View transform k and All view transforms (engine matrices from the new
optional `display.view_transform_matrices`, refused when truncated or absent).
Copies n applies the operation 1..n times (bounded: n <= 64, triangles <=
2,000,000); a copy whose matrix equals an earlier one (identity included,
1e-12) is skipped and reported (reflection repeats after 1). Matrices must be
affine (last row 0..0 w, w != 0) and non-singular (|det| > 1e-12), else refused.
Orientation: determinant of the full homogeneous matrix (as graphgen.c
`view_transform_det`); det < 0 reverses corner order. View-transform copies skip
`no_transform` facets (as graphgen.c). Source data are the engine's
fundamental-region element pages; display copies are never read, so nothing is
applied twice; the engine is never sent `transforms` or `transform_expr`.
Seam: "Merge coincident edges" (default) welds vertices within 1e-9 x bbox
diagonal (snapped to the first copy's coordinates) and removes coincident
faces from different copies (same orientation: keep one; opposite: interior
wall, both removed); "Keep copies separate" welds nothing. Sidecar records
operation, matrices, copies, skipped copies, weld tolerance and counts.
Reason: exact engine data, matches the engine's own display convention, and the
mockup's export-defined reflection works for models without view transforms.

D-EXP-5 (s9): Screen 12 viewport preview. While the newest Export STL page is visible and
the plan has triangles and no problem, the viewport draws the plan (model units = output /
scale) instead of the live surface, coloured by copy, with seam and open-boundary lines
and a "STL preview / <source>" chip (+ "Source changed: read again" when stale). Hiding the
page or a failed/cleared plan restores the live surface. Display only: no measurement is
taken from it. Reason: the approved Screen 12 shows the export, not the model, in the
viewport; reusing SceneRenderer::paintDesign avoids a new renderer.

D-EXP-6 (s11): Design-workspace preview and labels. In Design (CameraMode::Local) the export
preview replaces the design geometry and Design overlays (origin, sketches, gizmo, limit
preview, axis highlights) and is drawn through a paint-time copy of the design camera
fitted to the plan bounds like Viewport::fit(QMargins) (same rotation, designFitInsets);
the design camera is never changed. The Start a design card hides while the preview shows.
Labels name each copy ("Original", "Reflected copy" when det < 0, else "Copy", numbered if
several), each open loop ("Open loop k", segments joined by exact endpoints) and the
"Merged seam"; boxes avoid the chip, sibling overlays and the view cube and never overlap
(an unplaceable label is omitted). Reason: approved Screen 12 is the Design workspace, and
GATES forbids colour-only distinctions.

## D-EXP-7 (s12, planned): E3 saved-sequence playback
- Pure core `gui/export/sequence.{h,cpp}` (header committed s12; .cpp, CMake lines and unit
  suite `sequenceCore` next): scan a folder, filter FE/DMP/both, order by name key (last number
  in the file name; mockup "Orientation"), natural name or modified time; on a regular key grid
  insert Missing placeholder frames (<= 256, else a note); Playback step/play/pause/tick that
  pauses on (and selects) a frame that is not Ready or at the end; "Frame k of n"; the index is
  an equilibrium index, no physical clock.
- Panel (next): Results dock "Sequence" tab, "Saved sequence / Read-only" (approved 13): Filter,
  Order, Lock camera across frames, frame table (Frame, key, Source, State), prev/play/next,
  "Frame k of n", note "Each frame is an equilibrium. Playback pauses at the missing file.",
  trust note, Open read-only viewer (E4). Frames read in one disposable HeadlessWorkspace (as
  D-EXP-3 retained mesh), pages -> StlExport::Source -> plan(AllFacets) -> stlpreview scene,
  drawn through the viewport export-preview path with chip "Read-only preview, N triangles".
  Locked camera = paint-time fit to the union of Ready frame bounds; unlocked = per frame.
  Malformed = the reader engine refuses the file. Live engine, History, document untouched
  (route compares the live revision and the dump digest before and after).
- Reason: reuse the verified E1/E2 retained reader, plan and preview instead of a second
  renderer; mean curvature (E5) is not in element pages, only `print vertex[n].mean_curvature`,
  so E5 will need a per-frame interpreter read in the disposable engine.

## D-EXP-8 (s15): E5 overlays on saved frames
- Source: after a frame's element pages, the disposable sandboxed reader runs one interpreter
  command that writes `v id H n1 n2 n3 x y z` per vertex (engine `mean_curvature`,
  `vertexnormal`, coordinates) and `b id volume density` per body to a scratch file
  (`>>>`, 17 digits). The coordinates must equal the element-page coordinates (else the
  overlay is refused: numbering mismatch). No value is taken from the viewport.
- Curvature sign convention (declared): H = (k1 + k2)/2 in 1/model length, positive where the
  surface bends away from the side its written facet normals point to (sphere with outward
  facets: +1/R). Engine H is relative to its own `vertexnormal` (teix.c: force . vnorm /
  area * 3/2), so H_declared = H_engine * sign(vertexnormal . mesh normal), mesh normal = area
  weighted sum of the frame's facet normals at the vertex.
- Unsupported (no value, never zero): non-linear models (quadratic/Lagrange), vertices on an
  open boundary or a non-manifold or inconsistently oriented edge, |cos| < 0.5 between the
  two normals, missing/mismatched vertices. Interpolation: a facet is coloured by the mean of
  its supported corner values (flat per facet); a facet with no supported corner is drawn in
  the no-data colour.
- Scale: "Fixed across frames" = min/max of supported values over all read Ready frames
  (the legend states it); "Per frame" = the shown frame's min/max. Values are not clipped.
- Volume centroid: per body, the closed polyhedral surface of its facets (front as-is, back
  reversed), divergence theorem with tetrahedra from the origin; refused for an open or
  non-manifold body surface. The engine body volume is shown beside it and a difference
  above 1e-6 relative is reported (constraint content or volconst not in the facets).
- Mass center: sum(rho V c)/sum(rho V) over closed bodies; "Unavailable - no density" when
  any such body has density 0 (the engine default). Acceleration arrows: not available from
  a saved frame (no acceleration field is stored); recorded, not drawn.
- Reason: the engine owns the numbers (curvature, coordinates, volume, density); the GUI
  only applies a declared sign and the exact polyhedral centroid of the engine coordinates.

## D-EXP-9 (s18): E4 read-only viewer
- Entry point: no installed or packaged viewer entry exists (s17 grep of gui/ and
  packaging/). The viewer opens from "Open read-only viewer..." at the foot of the Sequence
  tab (Screen 13), enabled while a Ready frame is shown. No command-line or packaged entry
  is added (packaging is the user's; recorded as a gap).
- What it is: a separate top-level window (`gui/export/readonlyviewer.{h,cpp}`) holding a
  second `Viewport` in CameraMode::Local that shows a snapshot of the shown frame: the same
  preview scene, chip and E5 overlay the main viewport paints, copied at open time. Later
  sequence changes do not alter it; pressing the button again replaces the snapshot.
- Read-only: the window has no engine, no document, no History, no command input and no
  save; Local navigation never submits a command (MD-7, commitCamera). The frame was read by
  the sandboxed reader engine (D-EXP-3/D-EXP-7), so no datafile command runs in the live
  engine and nothing runs on opening the viewer. No autosave or study launch path exists in it.
- The window is parentless with WA_QuitOnClose off (its viewport's action object names must
  not appear twice under the main window); the SequenceController deletes it on exit.
- Reason: reuses the one renderer (no second rendering path) and the existing trust boundary.

## D-EXP-10 (2026-12-24): frames never run their own commands
- Finding: the reader engine ran each file's `read` section. `--sandbox` stops external
  processes only, so a file in the chosen folder could write or overwrite any file, without a
  prompt. It could also change the surface before it was shown. The E4 card disables implicit
  script execution.
- Change: engine option `--data-only` (bridge only), set through `Mcp::Policy::dataOnly` by the
  Sequence reader. It closes the file before the `read` section and refuses `load_library`.
  An engine without the option is refused before any frame loads.
- Effect: a `.fe` whose `read` section refines or evolves now shows its written mesh. This
  replaces the D-EXP-7 note that a datafile's commands run in the reader.
- Not changed: the retained mesh of STL export and MCP sessions still run the file as before.
- Entry point: still none packaged or on the command line (D-EXP-9); that is the user's choice.
