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
