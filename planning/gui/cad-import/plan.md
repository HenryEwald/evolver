# CAD import into Design: reference bodies, face conversion and design booleans

Approved by the user on 2026-12-06 as D-259, with the recommended option for
each open decision. Mockup: [mockup.html](mockup.html) (published copy:
claude.ai artifact "CAD Import to Design"). Task cards: [tasks.md](tasks.md).
Execution prompts: [prompts.md](prompts.md).

## 1. Goal

A user brings a part from a CAD tool into the Design workspace and turns it
into features the generator already writes exactly:

1. **Import.** Insert > Import CAD (also File > Import CAD and
   drag-and-drop) reads STL, OBJ, PLY, DXF, and with the optional CAD
   component STEP and IGES. The part arrives as a display-only
   **reference body**.
2. **Recognise.** Each face is fitted to a plane, cylinder, cone, sphere or
   torus with a residual. STEP and IGES faces usually arrive already exact.
   Anything else is freeform.
3. **Convert faces.** A fitted face becomes a Wall, Constraint, Pinned
   edge, Plate obstacle, or a construction plane or axis.
4. **Section to sketch.** A plane section through any reference becomes an
   editable sketch of fitted lines, arcs and circles.
5. **Design booleans.** Extrude and Revolve gain an Operation (New, Join,
   Cut, Intersect). Cut makes ports and slots in walls, and the hole rim
   gets a role.
6. **Convert body.** An axisymmetric or prismatic part becomes one Revolve
   or Extrude Tube wall from an extracted profile, plus proposed features
   for ports, plates and small blends.
7. **Re-import.** When the source file changes, linked values are listed
   for review.

The source file never reaches the engine. Only converted features are
generated, so Apply, Checks, Save and the engine contract are unchanged for
designs without references.

## 2. Settled decisions (2026-12-06)

| Topic | Decision |
|---|---|
| STEP and IGES | OpenCASCADE (OCCT 7.8.1, LGPL-2.1 with the OCCT exception) in a separate optional helper process `evolver-cadimport.exe`, built with the GUI kit. The GUI never links OCCT. Without the helper, STEP and IGES are listed as "needs the CAD import component". |
| Mesh and 2D formats | STL (ASCII and binary), OBJ, PLY and DXF read by built-in readers in the GUI. 3MF later. Proprietary native formats are not planned. |
| Source file | Linked by path and SHA-256. The tessellation and recognised faces are cached beside the design. A design never needs the source to Apply, Save or run. |
| Freeform faces | First release: ignore, fit a primitive by hand (Fit as…), or convert through a section. The level-set fit stays a later research item (Phase C10). |
| Order of work | Import, recognition and face conversion first; then sections and STEP; then booleans (Cut); then Convert body; then Modify tools and re-import. |

## 3. Constraints carried over

- The engine is the numerical authority (D-003). Converted walls are checked
  by generating and solving, never by display.
- Protocol v1 is frozen. This work is GUI side: Design model, geometry,
  generator text and UI. No engine change.
- Design format stays version 1. Every new key is additive and written only
  when non-default, so existing designs keep their bytes (as R5 did for
  `planes` and `axes`).
- Every Design change is one `QUndoStack` command or macro.
- Reading untrusted files: size limits, no recursion on file data, all
  parsing on a worker thread or in the helper process, cancel at any time.
  A malformed file changes nothing and names the line, entity or byte
  offset. OCCT crashes stay in the helper (same reasoning as D-003).
- Real-window graphics for every GUI route; never `-platform offscreen`.
  Routes run with windows off the desktop and never take focus.
- Builds land in `bin/` (CLAUDE.md), including `evolver-cadimport.exe` and
  its OCCT DLLs when the CAD component is built. Any executable change
  invalidates the installer package hashes.
- Fix-ledger rule (D-258): anything found broken outside a card's scope is
  recorded in `planning/gui/fix-ledger.md`.

## 4. Architecture

```
file ──► reader ─────────────────────────► RefData (SI, file frame)
          STL/OBJ/PLY/DXF: gui/cad (worker thread)     mesh + faces + report
          STEP/IGES: evolver-cadimport.exe (QProcess)  ── same CBOR format
                                │
               recognise() (mesh only) ─► RefFace { surface, loops, residual, exact }
                                │
   Design document: ReferenceBody { source path + sha256, units, transform, cache }
                                │                        (never generated)
     Faces panel / viewport ── Convert face ─► Feature kind Patch (Wall, Constraint, PinnedEdge)
                            ── Section     ─► Sketch (fitted entities, source link)
                            ── Convert body ─► Sketch + Revolve/Extrude + Cuts + Plates
                                │
   evaluate() ─► Solid/Face (exact Surface, loops with holes) ─► generator ─► datafile
```

### 4.1 Design model (additive)

- `FluidDesign::references` (`QVector<ReferenceBody>`), JSON `references`
  only when non-empty:
  ```
  { "id", "name",
    "source": { "path", "sha256", "format", "units" },
    "up": "+z", "scale": "1", "origin": [x,y,z], "rotation_axis": [..],
    "rotation_degrees": "0", "cache": "<design>.refs/<id>.evref", "hidden": false }
  ```
  `path` is stored relative to the design file when it is below the design's
  folder, else absolute. A reference is never part of `evaluate()`,
  Checks, Generate or Apply.
- New `FeatureKind::Patch` (appended to the enum and kind-name list): one
  trimmed face with an exact surface. `dims["surface"]` is `plane`,
  `cylinder`, `cone`, `sphere` or `torus`; surface parameters are
  expression dims in design units (`px py pz ax ay az radius k s0 minor`).
  `Feature::loops` holds the outer loop and any inner loops
  (`points` in design units, `kinds` 0 line / 1 arc). Roles: Wall,
  Constraint, PinnedEdge, BoundaryCurve.
- Feature fields, each written only when non-default:
  `operation` (`new` default, `join`, `cut`, `intersect`), `targets`
  (feature ids; empty means every touched body), `rim` (`seal` default,
  `pinned`, `bore`), `extent_to` (face reference for Up to face), `link`
  (`{ "reference", "face", "key" }` for re-import).
- `Sketch` gains an optional `source` (`{ "reference", "kind": "section" |
  "profile" | "dxf", "plane" }`).

### 4.2 Readers and the reference cache (`gui/cad/`)

- `trimesh.{h,cpp}`: `TriMesh` (vertices, triangles, optional B-rep face
  index per triangle), weld, orientation repair, report (open and
  non-manifold edges, components, box).
- `meshreaders.{h,cpp}`: STL ASCII and binary, OBJ (v, f, polygons
  fan-triangulated), PLY (ASCII and binary little/big endian, vertex and face
  elements). Limits: 2 GB file, 20 M triangles; over the limit is refused.
- `dxfreader.{h,cpp}`: LINE, ARC, CIRCLE, LWPOLYLINE (with bulges),
  POLYLINE, SPLINE (as sketch spline), ELLIPSE (as sketch ellipse);
  `$INSUNITS`; one layer or all; result is a `Sketch` on a chosen plane.
- `refcache.{h,cpp}`: the `.evref` file, CBOR, `{"format":"evolver-ref",
  "version":1}`: mesh, faces (`surface` type and parameters in SI, loops,
  `residual`, `area`, `exact`, `fingerprint`), report, units and the
  source SHA-256. Written by the GUI for meshes and by the helper for
  STEP and IGES.
- `importjob.{h,cpp}`: runs a reader on a `QThread` or the helper by
  `QProcess`, with progress, cancel and a timeout, and returns `RefData`
  or an error.

### 4.3 Recognition (`gui/cad/recognise.{h,cpp}`)

- Region growing over triangle adjacency by normal deviation (default 8°)
  and curvature continuity; B-rep face indices, when present, are the
  regions.
- Least-squares fits with numeric Gauss-Newton (no new dependency):
  plane, sphere, cylinder, cone, torus. Each fit starts from closed-form
  estimates (normals and principal directions). A region takes the
  simplest surface whose RMS residual is under the fit tolerance
  (default 0.05 mm, scaled by units); adjacent regions with the same
  surface merge.
- A face's loops come from its boundary edges, chained and sampled.
- `fingerprint`: surface type, rounded parameters and area, so a refit
  after re-import finds the same face.

### 4.4 STEP and IGES helper (`gui/cad/occt/`, optional)

- CMake option `EVOLVER_WITH_OCCT` (default OFF) builds
  `evolver-cadimport` against OCCT 7.8.1 built with MinGW-w64 GCC 13.1.0
  (pinned recipe in `gui/README.md`). Components: TKDESTEP, TKDEIGES,
  TKXSBase, TKShHealing, TKMesh, TKBRep, TKTopAlgo, TKGeomBase, TKG3d,
  TKMath, TKernel.
- `evolver-cadimport --in FILE --out FILE.evref [--accuracy MM] [--heal]`
  reads with `STEPControl_Reader` or `IGESControl_Reader`, heals with
  `ShapeFix_Shape`, meshes with `BRepMesh_IncrementalMesh`, maps each
  `Geom_Plane`, `Geom_CylindricalSurface`, `Geom_ConicalSurface`,
  `Geom_SphericalSurface`, `Geom_ToroidalSurface` to an exact `RefFace`
  (residual 0), and marks other surfaces freeform. Trimmed loops are
  sampled from the face wires. Exit code 0 success, 2 unreadable, 3 no
  solids or shells, 4 internal error; message on stderr.
- `--make-fixtures DIR` writes the STEP and IGES test fixtures from OCCT
  primitives, so they are reproducible.
- The installer gets an optional component "CAD import (STEP and IGES)"
  with the helper, OCCT DLLs and their licence notices.

### 4.5 Patch geometry and generation

- `evaluate()` builds one `Face` per Patch from its stored surface and
  loops, with the same `Surface` the primitive kinds use, so wall fields,
  constraint formulas and Checks apply unchanged.
- `insideFace` and `onFaceSurface` handle inner loops (holes) on every
  surface type by mapping points to the surface's own (u, v) chart: plane
  (in-plane), cylinder and cone (angle, height), sphere (longitude,
  latitude about the axis), torus (two angles). Today `insideFace` covers
  planar faces only.
- A Patch Wall with the same surface as an existing primitive wall writes
  the same constraint text, so converted walls and hand-made walls agree
  exactly.

### 4.6 Design booleans

- Operation on Extrude and Revolve, and later the Combine feature. Join
  merges into `Solid::joined`. Cut subtracts the tool solid from each
  target face: the intersection curve is traced on the face's parametric
  patch (marching squares on the patch grid, then Newton refinement onto
  both surfaces) and added as an inner loop or a trimmed outer loop. The
  target keeps its exact surface. Intersect keeps the tool's part inside the
  target. A result that cannot be represented with exact surfaces and loops
  is refused with the reason, and nothing changes.
- New extents: Up to face, Up to next, Two sides.
- Hole rim roles on a Cut through a Wall:
  - `seal`: the hole is display only; the wall constraint still applies
    across it (default; for ports the liquid never reaches);
  - `pinned`: contact-line vertices on the rim carry both the wall
    constraint and the tool's lateral-surface constraint, so the contact
    line is fixed to the rim curve exactly, and the liquid surface spans the
    opening;
  - `bore`: the tool's lateral face becomes a Wall face (trimmed to the
    wall thickness or the extent) with its own contact angle.
  An "open" rim (free flow-through) is not offered.

### 4.7 Section, profile and body conversion

- `section.{h,cpp}`: plane-mesh intersection, chained into closed and
  open polylines. With B-rep faces, sections run on the tessellation and
  snap to exact face surfaces.
- `curvefit.{h,cpp}`: splits a polyline into lines, arcs and full circles
  within a tolerance (recursive split at the largest error, arc fits by
  algebraic circle fit then refinement), optional splines for what stays,
  rounding to 0.1 of the design's length unit, and coincident, tangent,
  horizontal and vertical constraints. The result goes into a new Sketch
  through the sketch controller's edit path.
- `bodyconvert.{h,cpp}`: finds a common axis among cylinder, cone, sphere
  and torus fits and reports the axisymmetric fraction of wetted area;
  finds a prism direction from planar faces parallel to one direction;
  extracts the meridian or cross-section profile; proposes per-group
  features (ports as Cut with a rim, parallel plane pairs as Plate,
  blends smaller than the mesh length as Ignore). Apply runs one undo
  macro.
- Wetted side: the faces whose outward normals point into the largest
  enclosed cavity, used to pick the inner skin of thick walls.

### 4.8 UI

- DESIGN ribbon: new INSERT group (Import CAD, Section to sketch,
  Convert); MODIFY gains Combine, Split, Pattern; CONSTRUCT gains From face;
  INSPECT gains Deviation. File > Import CAD (Ctrl+I) and drag-and-drop on
  the viewport.
- Import dialog, Faces panel (fit table, Same type, Tangent chain,
  Coplanar, Wetted side), face colours by surface type with freeform
  hatched (Okabe-Ito colours, as in the mockup), Convert properties,
  Convert body panel, Section to sketch panel, Extrude/Revolve Operation
  rows, Re-import review.
- References appear in the Browser in italics with Show/Hide, Relink,
  Re-import and Remove.

### 4.9 MCP and actions

- Every new command is an `ActionSpec` with a coverage row, so
  `action_run` and the agent (D-258) drive it like the ribbon.
- Curated tools (toolset `design`): `design_import` (path, units, up,
  placement; returns reference id and report), `reference_faces`
  (faces with type, parameters, residual, proposed conversion),
  `design_convert` (face ids or body, target kind and role, options).
  Section and booleans go through `design_edit` command kinds.
- `tools.csv` rows, catalog minor bump, guide `doc/agent/cad-import.md`
  served as `evolver://guide/cad-import`.

## 5. Phases

| Phase | Content | Tasks | Gate |
|---|---|---|---|
| C1 | Model, mesh and DXF readers, cache, Import dialog | 1-5 | unit tests; `--verify-cad-import` |
| C2 | Recognition, Patch geometry, Faces panel, Convert face, Fit as… | 6-10 | G-CAD1; `--verify-cad-convert` |
| C3 | STEP and IGES helper, GUI hookup, packaging | 11-13 | helper tests; `--verify-cad-import` STEP checks |
| C4 | Section, curve fit, Project imported edges | 14-16 | unit tests; `--verify-cad-section` |
| C5 | Extrude and Revolve Operation, Cut geometry, rim roles | 17-20 | G-CAD2; `--verify-design-booleans` |
| C6 | Convert body, Deviation check | 21-23 | G-CAD3; `--verify-cad-body` |
| C7 | Combine, Split, Pattern and Mirror, Shell and offset | 24-27 | unit tests; `--verify-design-modify` |
| C8 | Re-import and links | 28 | `--verify-cad-reimport` |
| C9 | MCP tools, guides, user guide, validation, STATUS | 29-30 | MCP tests; affected routes; `bin/` current |
| W | Windows verification of work built on Linux: pinned-kit builds, unit suites, real-window routes, OCCT 7.8.1 helper, engine gates, `bin/` | W1-W6 | every gate of C1-C9 on the pinned kit |
| C10 | Later: level-set fit for freeform faces; 3MF | — | separate plan |

Cards run on Linux first (2026-12-06, user direction): each card is
implemented, compiled and unit-tested there against the system Qt 6.4 and
OCCT 7.6 in a scratch harness, and committed with its Windows checks
listed as pending. Phase W then runs everything the Linux pass could not:
the pinned Qt 6.8.3 / MinGW 13.1 build, real-window routes, the OCCT 7.8.1
helper, engine runs for the physics gates and the `bin/` copies. A card is
done only when its Phase W row passes.

Checkpoints for user approval: after Task 10 (import a mesh and get a
working wall end to end), after Task 20 (ports cut through a wall and
solved), after Task 23 (whole vessel converted).

## 6. Physics gates

- **G-CAD1 face conversion is exact.** For the cylindrical tank and domed
  tank templates: write the template's wall as an STL and a STEP fixture,
  import, convert every wall face, Generate. The constraint lines match
  the template's datafile after numeric normalisation (1e-9 relative), and
  Apply, `g 200` energy and body volume match the template within 1e-8
  relative.
- **G-CAD2 pinned meniscus over a hole.** A planar wall with a circular Cut
  of radius a, rim `pinned`, zero gravity, liquid volume V spanning the
  hole: after refine 3 and convergence, the cap height h satisfies
  V = π h (3a² + h²) / 6 within 1e-3 relative, and every rim vertex lies on
  both constraints within 1e-8 (design units).
- **G-CAD3 body conversion.** The revolved vessel fixture (lid, R 60
  shell, R 12 knuckle, R 120 dish): Convert body gives one Revolve wall
  whose cavity volume is within 0.1 % of the source and whose deviation is
  at most the fit tolerance; Apply and solve run with 0 Checks issues.

Evidence goes to `planning/gui/validation/cad-import/`.

## 7. Risks

- **Fitting noisy meshes.** Coarse STL tessellation of cylinders has large
  chord error. Tolerance scales with the reported chord height; the Faces
  panel shows residuals, and Fit as… lets the user force a primitive.
- **OCCT on MinGW 13.1.** The build recipe is pinned in Task 11. If it
  fails, C3 stops and the user decides; the mesh route (C1, C2) does not
  depend on it.
- **Cut intersection curves.** Tangent or grazing cuts give unstable
  curves. They are refused with a reason, never approximated silently.
- **Rim constraints.** Two constraints on rim vertices can over-constrain
  vertices that also touch another wall; Checks reports that case before
  Apply.
- **Large files.** Display uses the cached tessellation, decimated for
  the viewport above 2 M triangles; recognition runs once at import.
