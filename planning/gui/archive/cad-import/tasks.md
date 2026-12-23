# CAD import into Design: task cards

Plan: [plan.md](plan.md) (D-259). Mockup: [mockup.html](mockup.html).
Prompts: [prompts.md](prompts.md). Extract one card with:

```powershell
scripts/sdd/task-brief.ps1 -Task N -Plan planning/gui/archive/cad-import/tasks.md -Workspace .sdd/cad-import
```

## Global Constraints

- Native Windows Qt 6.8.3 desktop app with MinGW-w64 GCC 13.1.0
  (`build-gui`), engine and CLI with TDM-GCC 10.3 (`build-native-270`).
  Never mix the two caches. Commands: `gui/README.md` "Pinned Windows kit".
- Read `gui/AGENTS.md` before editing `gui/`, and `gui/mcp/AGENTS.md`
  before editing `gui/mcp/`. Read only the anchors a card lists. Never read
  these files whole: `gui/shell.cpp`, `gui/actions.cpp`,
  `gui/fluid/designworkspace.cpp`, `gui/fluid/designpanels.cpp`,
  `gui/fluid/generator.cpp`, `gui/main.cpp`, `gui/CMakeLists.txt`,
  `planning/gui/DECISIONS.md`. Use `rg -n` and read at most 600 lines at a
  time.
- One card per session, one commit per card, on branch `cad-import`.
  Commit messages end with the attribution line in use for the session. Do
  not commit, stash or revert the user's unrelated changes.
- The engine is the numerical authority (D-003). Protocol v1 is frozen: no
  engine or `src/` change in this plan. Every Design change is one
  `QUndoStack` command or macro.
- Design format stays version 1. New JSON keys are written only when
  non-default; a design without references or new fields serializes to the
  same bytes as before (test it in every card that touches the model).
- New code for CAD lives in `gui/cad/` (namespace `Cad`), except Design
  model, geometry and generator changes, which stay in `gui/fluid/`.
- Untrusted input: no recursion on file data, explicit size limits,
  parsing off the GUI thread, a cancel path, errors that name the line,
  entity or byte offset. A failed import changes nothing.
- No new third-party dependency in the GUI. OCCT is linked only by
  `evolver-cadimport` (Tasks 11-13).
- No synthesized OS input in product code or routes. Routes use real
  windows placed off the desktop (`-qwindowgeometry 1600x960+-4000+-4000`)
  and never take focus; never `-platform offscreen`.
- New `.cpp` files are added to `gui/CMakeLists.txt` by hand; unit tests
  join `evolver-gui-unit` as `tests/test_designcommands.cpp` does
  (`rg -n "test_designcommands" gui/CMakeLists.txt`).
- New commands are `ActionSpec`s with a coverage row
  (`rg -n "design.measure" gui/actions.cpp`), placed on the ribbon through
  the placements table.
- Fix-ledger rule: anything found broken outside the card's scope is
  appended to `planning/gui/fix-ledger.md` and listed under "Recorded for
  fixing" in the report. Do not fix it in this card.
- Report at the end of every card: files changed, tests and routes run
  with pass counts, `bin/` files copied (verified with `cmp`) or why not,
  deviations from the card, and "Recorded for fixing" (entries or "None").
- Builds land in `bin/`: copy each changed executable (`evolver-gui.exe`,
  `evolver-gui-unit.exe`, `evolver-mcp.exe`, `evolver-cadimport.exe` and
  new OCCT DLLs) and verify with `cmp`.

## Phase C1: model, readers, cache, Import dialog

### Task 1: Design model for references, patches and operations

Tier A. Size: 4 files, about 400 lines.

Read: plan 4.1; `gui/fluid/fluiddesign.h` (whole); `rg -n "planes|axes|kinds|roles" gui/fluid/fluiddesign.cpp`
and the `toJson`/`fromJson` bodies around those lines.

Edit `gui/fluid/fluiddesign.h/.cpp`:
```cpp
struct ReferenceSource { QString path, sha256, format, units; };
struct ReferenceBody { Id id; QString name; ReferenceSource source; QString up = "+z", scale = "1";
                       Vec3Expr origin; Vec3Expr rotationAxis{"0","0","1"}; QString rotationDegrees = "0";
                       QString cache; bool hidden = false; };
struct PatchLoop { QVector<Vec3Expr> points; QVector<int> kinds; };       // design units; 0 line, 1 arc
struct FeatureLink { Id reference; QString face, key; bool isEmpty() const; };
// FeatureKind: append Patch (kind name "patch"); keep existing order.
// Feature: QVector<PatchLoop> loops; QString operation = "new"; QVector<Id> targets;
//          QString rim = "seal"; QString extentTo; FeatureLink link;
// Sketch (sketch.h): optional source {reference, kind, plane}.
// FluidDesign: QVector<ReferenceBody> references; const ReferenceBody *reference(const Id &) const;
```
JSON per plan 4.1, written only when non-default; `fromJson` validates
`operation`, `rim`, `surface` and loop shapes and names the bad field.

Create `gui/tests/test_designreferences.cpp`: round trip of every new key;
a design without them keeps its bytes (use a template design and
`serialize()`); bad values are rejected with the field named.

Verify: gui-unit suite for this file and the existing fluid design suites.

### Task 2: Mesh readers and healing

Tier A. Size: 5 files, about 650 lines.

Read: plan 4.2; `gui/fluid/wallfields.h` (Vec3).

Create `gui/cad/trimesh.h/.cpp`, `gui/cad/meshreaders.h/.cpp`:
```cpp
namespace Cad {
struct TriMesh { QVector<Fluid::Vec3> v; QVector<std::array<int,3>> t; QVector<int> faceOf; };
struct MeshReport { int vertices = 0, triangles = 0, openEdges = 0, nonManifoldEdges = 0, flipped = 0,
                    components = 0; bool watertight = false; Fluid::Vec3 boxMin, boxMax; QStringList warnings; };
struct ReadLimits { qint64 maxBytes = 2LL << 30; int maxTriangles = 20000000; };
std::optional<TriMesh> readStl(QIODevice &, const ReadLimits &, QString *error);   // ASCII and binary
std::optional<TriMesh> readObj(QIODevice &, const ReadLimits &, QString *error);
std::optional<TriMesh> readPly(QIODevice &, const ReadLimits &, QString *error);   // ascii, binary LE/BE
std::optional<TriMesh> readMesh(const QString &path, const ReadLimits &, QString *format, QString *error);
MeshReport heal(TriMesh &, double weldTolerance, bool fixOrientation);
MeshReport inspect(const TriMesh &);
}
```
Binary STL detection by size (84 + 50 n), not by the "solid" prefix.
Errors name the line (text) or byte offset (binary).

Create `scripts/cad/make-mesh-fixtures.py` (Python 3, stdlib only):
writes into `gui/tests/data/cad/` a closed cylinder (R 60, H 186, mm),
the revolved vessel of plan 6 (G-CAD3), a cube with one flipped triangle,
an open box, and a non-manifold pair, as ASCII STL, binary STL, OBJ and
PLY. Commit the generated files (keep each under 1 MB).

Create `gui/tests/test_meshreaders.cpp`: every fixture reads; counts and
box match; healing welds and reorients; open and non-manifold edges are
reported; truncated and oversized files fail with the offset or limit.

### Task 3: DXF reader to sketch

Tier B. Size: 3 files, about 450 lines.

Read: `gui/fluid/sketch.h` (entity and constraint types);
`rg -n "Spline|Ellipse" gui/fluid/sketch.h`.

Create `gui/cad/dxfreader.h/.cpp`:
```cpp
struct DxfOptions { QString layer; QString targetUnits = "mm"; double joinTolerance = 1e-6; };
struct DxfResult { Fluid::Sketch sketch; QStringList layers, warnings; QString fileUnits; };
std::optional<DxfResult> readDxf(QIODevice &, const DxfOptions &, QString *error);
```
Group-code pair parser (R12 to 2018 ASCII), entities per plan 4.2,
LWPOLYLINE bulge to arc, `$INSUNITS` scaling, coincident constraints at
shared endpoints within `joinTolerance`. Unsupported entities are counted
in `warnings`, never fatal. Fixtures: extend the Task 2 script with
`bracket.dxf` (the Section mockup outline) and `units-inch.dxf`.

Test `gui/tests/test_dxfreader.cpp`: entity counts, bulge arcs, units,
layers, malformed pair stream reports the line.

### Task 4: Reference cache and import job

Tier A. Size: 4 files, about 450 lines.

Read: plan 4.2; `gui/fluid/geometry.h` (`Surface`, `Loop`).

Create `gui/cad/refcache.h/.cpp`, `gui/cad/importjob.h/.cpp`:
```cpp
struct RefFace { int index = 0; Fluid::Surface surface; QVector<Fluid::Loop> loops; QVector<int> triangles;
                 double residual = 0, area = 0; bool exact = false; bool freeform = false; QByteArray fingerprint; };
struct RefData { TriMesh mesh; QVector<RefFace> faces; MeshReport report; QString units, format, sha256; };
bool writeCache(const QString &path, const RefData &, QString *error);   // CBOR, format evolver-ref v1
std::optional<RefData> readCache(const QString &path, QString *error);
class ImportJob : public QObject {   // worker thread for meshes; QProcess for the helper (Task 12)
    Q_OBJECT
public:
    struct Request { QString path; QString units; QString up; double accuracy = 0.05; bool heal = true; };
    void start(const Request &); void cancel();
signals: void progress(int percent, QString stage); void finished(Cad::RefData); void failed(QString why);
};
}
```
Surfaces in SI; `units` records the file or chosen unit. Cache
version mismatch is an error, never a guess.

Test `gui/tests/test_refcache.cpp`: round trip with a recognised face
(fill one by hand), version and truncation errors; ImportJob on an STL
fixture finishes, cancel stops it with no result.

### Task 5: Import dialog, reference display and Insert group

Tier B. Size: 6 files, about 700 lines.

Read: mockup tab "1 · Import"; `rg -n "design.measure|design.offset_plane" gui/actions.cpp`;
`rg -n "class DesignScene|void .*draw" gui/fluid/designscene.h`;
`rg -n "addPlane|planes" gui/fluid/designpanels.cpp | head -30`;
`rg -n "SetDesignCommand" gui/fluid/designcommands.h`.

Create `gui/cad/importdialog.h/.cpp` (fields: Units, Up axis, Place,
Display accuracy, Heal, Bodies; preview of the mesh; File check list from
`MeshReport`; formats line). STEP and IGES appear disabled with "needs the
CAD import component" until Task 12. STL, OBJ and PLY require a unit
choice; the default guess comes from the box size.

Add actions `design.import_cad` (ribbon DESIGN > INSERT, File menu,
Ctrl+I) and drag-and-drop of supported files on the Design viewport.
Import writes the cache to `<design>.refs/<id>.evref` (or the unsaved
design's temp folder, moved on Save) and adds a `ReferenceBody` in one
undo step "Import <file>". The Browser lists references in italics with
Show/Hide and Remove. `DesignScene` draws the reference mesh with the
metal shading of the mockup; references are excluded from `evaluate()`,
Checks, Generate and Apply (assert this in a test).

Create `gui/verify_cadimport.cpp`, option `--verify-cad-import DIR`
(beside `--verify-design-commands` in `gui/main.cpp`): open the dialog,
import each mesh fixture, check Browser rows, the report text, undo and
redo, Save and reopen (cache found), a corrupt file leaves the design
unchanged; captures at 100% and 200%. Add the route to
`planning/gui/validation/regressions.ps1`.

## Phase C2: recognition and face conversion

### Task 6: Primitive fitting

Tier A. Size: 3 files, about 600 lines.

Read: plan 4.3; `gui/fluid/geometry.h` (`Surface` fields and meaning).

Create `gui/cad/fit.h/.cpp`:
```cpp
struct FitResult { Fluid::Surface surface; double rms = 0, maxError = 0; bool ok = false; };
FitResult fitPlane(const QVector<Fluid::Vec3> &p);
FitResult fitSphere(const QVector<Fluid::Vec3> &p);
FitResult fitCylinder(const QVector<Fluid::Vec3> &p, const QVector<Fluid::Vec3> &n);
FitResult fitCone(const QVector<Fluid::Vec3> &p, const QVector<Fluid::Vec3> &n);
FitResult fitTorus(const QVector<Fluid::Vec3> &p, const QVector<Fluid::Vec3> &n);
FitResult fitBest(const QVector<Fluid::Vec3> &p, const QVector<Fluid::Vec3> &n, double tolerance); // simplest under tolerance
```
Closed-form starts, Gauss-Newton with numeric Jacobian and step halving,
at most 50 iterations. Surface conventions exactly as `Surface` documents
them (cone `rho = k (s - s0)`, torus `radius` major and `minor`).

Test `gui/tests/test_cadfit.cpp`: each primitive from synthetic points
with and without 0.01 mm noise recovers parameters to 1e-6 (no noise) and
1e-3 (noise); `fitBest` picks a plane over a huge-radius cylinder and a
cylinder over a cone with k near 0; degenerate input returns `ok=false`.

### Task 7: Segmentation and recognised faces

Tier A. Size: 3 files, about 500 lines.

Read: plan 4.3; Task 4 `RefFace`; Task 6 API.

Create `gui/cad/recognise.h/.cpp`:
```cpp
struct RecogniseOptions { double angleDegrees = 8; double tolerance = 5e-5; double minArea = 0; };   // SI
QVector<RefFace> recognise(const TriMesh &, const RecogniseOptions &, const std::function<bool(int)> &progress = {});
QVector<int> sameType(const QVector<RefFace> &, int face, double tolerance);
QVector<int> tangentChain(const TriMesh &, const QVector<RefFace> &, int face, double angleDegrees);
QVector<int> coplanar(const QVector<RefFace> &, int face, double tolerance);
QVector<int> wettedSide(const TriMesh &, const QVector<RefFace> &);
```
Region growing (plan 4.3), B-rep `faceOf` regions when present, merge
of neighbours with equal surfaces, boundary loops chained and sampled,
fingerprints. Tolerance scales up by the mesh's chord height estimate.
Hook into `ImportJob` so mesh imports carry faces.

Test `gui/tests/test_recognise.cpp`: the vessel fixture gives lid plane,
shell cylinder R 60, knuckle torus, dish sphere R 120, and the right loops;
selection helpers on it; the noisy cube gives 6 planes.

### Task 8: Patch feature geometry and generation

Tier A. Size: 5 files, about 500 lines.

Read: plan 4.5; `gui/fluid/constraintrole.h` (whole);
`rg -n "insideFace|onFaceSurface" gui/fluid/constraintrole.cpp`;
`rg -n "case FeatureKind::Plate" gui/fluid/geometry.cpp`;
`rg -n "Role::Wall\|\|" gui/fluid/generator.cpp | head`.

Implement `FeatureKind::Patch` in `evaluate()` (one Face from the stored
surface and loops, outward from the loop orientation), in kind lists,
the Properties panel (read-only surface parameters, editable role and
contact angle), and in Checks. Extend `insideFace` and `onFaceSurface` to
all surface types and inner loops through a per-type (u, v) chart.

Test `gui/tests/test_patchgeometry.cpp`: points inside, outside and in a
hole for each surface type; a Patch cylinder wall and the Cylindrical
tank template's shell generate identical constraint text.

Gate G-CAD1 (plan 6), mesh half: script the conversion in a unit test
and an engine run (`tests/tankphysicscli.h` pattern). Evidence to
`planning/gui/validation/cad-import/g-cad1/`.

### Task 9: Faces panel, colours and picking

Tier B. Size: 4 files, about 550 lines.

Read: mockup tab "2 · Recognise faces"; `rg -n "pick|hover" gui/fluid/designscene.h`;
`rg -n "class .*Panel" gui/fluid/designpanels.cpp | head`.

Faces panel in the Design dock area: rows with type swatch, name, fit
text, residual; Same type, Tangent chain, Coplanar, Wetted side buttons;
multi-select synced with the viewport. Viewport colours by type (Okabe-Ito
from the mockup, freeform hatched), dimming unselected faces. Selection
state is not part of the undo stack.

Route `--verify-cad-convert` (create `gui/verify_cadconvert.cpp`), first
half: select by list and by viewport, helpers select the expected sets,
colours legible at 100% and 200%.

### Task 10: Convert face and Fit as…

Tier B. Size: 5 files, about 600 lines.

Read: `gui/fluid/designcommandmodel.h` (whole);
`rg -n "case CommandKind::OffsetPlane|case CommandKind::Axis" -A25 gui/fluid/designcommandmodel.cpp`.

Add `CommandKind::ConvertFace` and `CommandKind::FitFace`. Convert targets:
Wall (exact), Constraint, Pinned edge (from the face's outer loop),
Plate obstacle (from a parallel plane pair: mid-surface and thickness),
Construction plane, Construction axis. Several faces convert in one undo
macro; each feature carries `link`. Freeform faces offer only Fit as…
(choose a primitive, show its residual, store the fit on the reference
face so later conversions use it).

Finish `--verify-cad-convert`: convert shell and dish of the vessel to
walls, Generate and Apply, Checks 0 issues, undo
restores the reference only.

**Checkpoint: stop for the user** (mesh import to working walls).

## Phase C3: STEP and IGES

### Task 11: OCCT build recipe and the helper skeleton

Tier B. Size: 4 files plus README section.

Read: plan 4.4; `gui/README.md` "Pinned Windows kit".

Pin OCCT 7.8.1 source build with Qt's MinGW 13.1.0 (CMake, Ninja,
`BUILD_MODULE_*` limited to Foundation, Modeling, DataExchange; no
Visualization, no Draw, no third-party). Document the exact commands and
install path in `gui/README.md`. If the build fails, stop and report the
error; do not change toolchains.

Root option `EVOLVER_WITH_OCCT` (OFF) adds `gui/cad/occt/` with target
`evolver-cadimport` (Qt Core only plus OCCT). Arguments and exit codes per
plan 4.4; writes the cache through `gui/cad/refcache.cpp` (shared source).

### Task 12: STEP and IGES reading, fixtures and GUI hookup

Tier A. Size: 5 files, about 600 lines.

Read: Task 11 skeleton; Task 4 `ImportJob`.

Helper: readers, healing, meshing per face with `faceOf`, exact surface
mapping (axis and reference direction converted to `Surface` conventions,
cone half-angle to `k` and `s0`), sampled wires, units from the file.
`--make-fixtures DIR` writes `vessel.step`, `vessel.igs`, `cylinder.step`
and `plate-with-hole.step` into `gui/tests/data/cad/`.

GUI: `ImportJob` runs the helper found beside `evolver-gui.exe` with a
timeout (default 120 s) and cancel; maps exit codes to messages; the dialog
enables STEP and IGES when the helper exists.

Tests: helper fixture reads give exact surfaces with residual 0 and the
vessel's parameters; GUI test with a stub helper for exit codes and
timeout. Extend `--verify-cad-import` with the STEP fixture (skipped with a
logged reason when the helper is absent). G-CAD1 STEP half.

### Task 13: Packaging the CAD component

Tier C. Size: packaging files and `bin/`.

Read: `rg -n "Component|evolver-mcp" packaging/windows/*`.

Optional installer component "CAD import (STEP and IGES)": helper, OCCT
DLLs (only the linked toolkits), `LICENSE_LGPL_21.txt` and
`OCCT_LGPL_EXCEPTION.txt`. Update package hashes. Copy helper and DLLs to
`bin/`, verify with `cmp`. `--verify-package` passes with and without the
component.

## Phase C4: sections and sketches from references

### Task 14: Plane sections

Tier A. Size: 3 files, about 350 lines.

Create `gui/cad/section.h/.cpp`:
```cpp
struct SectionCurve { QVector<Fluid::Vec3> points; bool closed = false; QVector<int> face; };   // face per point
QVector<SectionCurve> sectionMesh(const TriMesh &, const Fluid::PlaneFrame &, double weldTolerance);
QVector<QVector<QPointF>> toPlane(const QVector<SectionCurve> &, const Fluid::PlaneFrame &);   // sketch coords
```
Vertex-on-plane cases handled by a consistent sign rule; curves chained
by shared edges. Points on exact faces snap to the face surface.

Test: vessel sections at z and through the axis; cube corner cases;
open meshes give open curves.

### Task 15: Curve fitting and Section to sketch

Tier A. Size: 5 files, about 650 lines.

Read: plan 4.7; `rg -n "projectLoops" gui/fluid/*.h gui/fluid/sketchcontroller.cpp`;
`gui/fluid/sketch.h` constraint kinds.

Create `gui/cad/curvefit.h/.cpp`:
```cpp
struct FitOptions { double tolerance; bool splines = false; double snap = 0; bool constraints = true; };
Fluid::Sketch fitSketch(const QVector<QVector<QPointF>> &polylines, const FitOptions &, QString *report);
```
Add `CommandKind::SectionToSketch` (plane choice: XY, XZ, YZ offset, plane
from face, named plane; offset; tolerance; fit to; snap; constraints) and
action `design.section_to_sketch` (INSERT). The sketch gets `source`.
Also `design.plane_from_face` (CONSTRUCT > From face) if Task 10 did not
already expose it on the ribbon.

Tests: the bracket polyline fits 6 lines, 2 arcs, 1 circle within 0.05
mm; noisy circle fits a circle; spline option off never emits splines.
Route `--verify-cad-section` (`gui/verify_cadsection.cpp`): section the
bracket STL, create the sketch, Extrude it as a Plate.

### Task 16: Project imported edges and silhouettes

Tier B. Size: 3 files, about 300 lines.

Read: `rg -n "SketchTool::Project" -B3 -A20 gui/fluid/sketchedittools.cpp`.

Project gains sources "Imported edges" (sharp edges between faces whose
normals differ by more than the angle) and "Silhouette" (view-direction
outline in the sketch plane), from visible references. Test and extend
`--verify-cad-section`.

## Phase C5: design booleans

### Task 17: Operation, targets and extents in the model and dialogs

Tier B. Size: 4 files, about 450 lines.

Read: `rg -n "extentChoices|extrudeResults" -A6 gui/fluid/designcommandmodel.cpp`;
`rg -n "joined" gui/fluid/geometry.cpp`.

Fields: Operation (New, Join, Cut, Intersect), Target (bodies the tool
touches, or a chosen list), extents Up to face, Up to next, Two sides;
Hole rim (Seal, Pinned edge, Bore as wall) and bore contact angle shown
only for Cut against a Wall. Join reuses `Solid::joined`. Cut and
Intersect evaluate as "pending" until Task 18 (Checks says so).

Tests in `test_designcommandmodel.cpp`: fields per operation, round trip,
editing keeps ids.

### Task 18: Cut and Intersect geometry

Tier A. Size: 3 files, about 700 lines.

Read: plan 4.6; `gui/fluid/geometry.h`; `rg -n "patch\b|patchCols" gui/fluid/geometry.cpp`.

Create `gui/fluid/booleans.h/.cpp`:
```cpp
struct CutResult { QVector<Solid> solids; QStringList refused; };
CutResult applyBooleans(const FluidDesign &, QVector<Solid> solids);   // called at the end of evaluate()
```
Intersection curves by marching squares on each target face's patch grid
and Newton refinement onto both surfaces; inner loops or trimmed outer
loops; tool faces inside the target become bore faces (kept for `bore`).
Tangent, grazing or self-intersecting results are refused with the
feature name and reason.

Tests `gui/tests/test_booleans.cpp`: cylinder through cylinder (port), through plane,
through a Revolve wall; Intersect; refusals.

### Task 19: Rim roles in the generator

Tier A. Size: 3 files, about 450 lines.

Read: plan 4.6; `rg -n "PinnedEdge" gui/fluid/generator.cpp`;
`rg -n "constraint [0-9]|CONSTRAINT" gui/fluid/generator.cpp | head`.

`seal`: no change. `pinned`: rim vertices of the seeded liquid boundary
get both constraints (wall and tool lateral surface); the seed places the
liquid's wetted boundary on the rim. `bore`: the bore face is a wall with
its contact angle. Checks: over-constrained rim vertices, liquid not
reaching a pinned rim.

Gate G-CAD2 (plan 6) with an engine run; evidence to
`planning/gui/validation/cad-import/g-cad2/`.

### Task 20: Boolean UI and route

Tier B. Size: 3 files, about 400 lines.

Operation segmented control, Target, Hole rim rows as in mockup tab
"5 · Extrude Cut"; preview colours (tool in the operation colour, hole
outline). Route `--verify-design-booleans` (`gui/verify_designbooleans.cpp`):
each operation, undo, Generate and Apply with a pinned port.

**Checkpoint: stop for the user** (ports cut through a wall and solved).

## Phase C6: whole-body conversion

### Task 21: Axisymmetric and prismatic detection, profile extraction

Tier A. Size: 3 files, about 550 lines.

Create `gui/cad/bodyconvert.h/.cpp`:
```cpp
struct BodyClass { enum Kind { Axisymmetric, Prismatic, FacesOnly } kind; Fluid::Vec3 point, axis;
                   double fraction = 0; QVector<int> onAxis, offAxis; };
BodyClass classify(const RefData &, const QVector<int> &wetted);
std::optional<Fluid::Sketch> meridianProfile(const RefData &, const BodyClass &, const FitOptions &, QString *why);
std::optional<Fluid::Sketch> prismSection(const RefData &, const BodyClass &, const FitOptions &, QString *why);
```
Test on the vessel (Z axis, 98 % or more) and on a rectangular channel
fixture (prismatic).

### Task 22: Convert body panel and proposals

Tier B. Size: 4 files, about 600 lines.

Read: mockup tab "3 · Convert body".

`CommandKind::ConvertBody` and action `design.convert` (INSERT > Convert
with a body selected): Classify as, Use surface (Wetted, Outer), measured
wall thickness, per-group proposals (Revolve wall or Extrude Tube wall;
ports as Cut with rim; plate pairs as Plate; blends under the mesh length
ignored), check against source, Apply as one undo macro.

### Task 23: Deviation check and G-CAD3

Tier B. Size: 3 files, about 400 lines.

Inspect > Deviation: sample reference faces against converted features,
colour map on the reference, max and RMS distance, volume comparison.
Route `--verify-cad-body` (`gui/verify_cadbody.cpp`): STL and STEP vessel
to one Revolve tank, deviation and volume within plan 6 limits, Apply and
solve with 0 Checks issues. Gate G-CAD3; evidence to
`planning/gui/validation/cad-import/g-cad3/`.

**Checkpoint: stop for the user** (whole vessel converted).

## Phase C7: Modify tools

### Task 24: Combine

Tier B. Combine feature (Join, Cut, Intersect of existing bodies) on Task
18 code; MODIFY > Combine. Tests and route `--verify-design-modify`
(`gui/verify_designmodify.cpp`) first part.

### Task 25: Split body

Tier B. Split a body by a plane, keep one side or both; the cut face is
recorded so a symmetry study can mark it. Tests; route.

### Task 26: Pattern and Mirror

Tier B. Circular and linear pattern of features, mirror across a plane;
copies follow the source feature's edits; one undo step. Tests; route.
Reuse the obstacle `copies` convention where it applies
(`rg -n "copy_axis" gui/fluid/*.cpp`).

### Task 27: Shell and offset face

Tier B. Offset a Patch or primitive face by a distance (exact for every
surface type); "Inner surface from wall thickness" on a reference body.
Tests; finish the route.

## Phase C8: re-import

### Task 28: Re-import and links

Tier B. Size: 4 files, about 500 lines.

Read: mockup tab "6 · Re-import".

Watch referenced files (`QFileSystemWatcher`, plus a hash check on design
open). Banner, Re-import review (per value, values edited since import
shown as kept), Unlink, Relink for missing files. Matching by face
fingerprint. Route `--verify-cad-reimport`.

## Phase C9: MCP, docs, validation

### Task 29: MCP tools and guides

Tier B. Read `gui/mcp/AGENTS.md` and the upkeep skill
(`.claude/skills/evolver-mcp-upkeep`). Add `design_import`,
`reference_faces`, `design_convert`; `design_edit` gains the new command
kinds; `tools.csv` rows; catalog minor bump; guide
`doc/agent/cad-import.md` served as `evolver://guide/cad-import`; MCP tests.

### Task 30: User guide, validation and STATUS

Tier C. `gui/user-guide.html` section "Importing CAD"; run every route of
this plan plus `--verify-design-commands`, `--verify-design-workspace`,
`--verify-fluid-templates` and gui-unit; record pass counts in
`planning/gui/validation/cad-import/checks.txt`; update
`planning/gui/STATUS.md`; copy all changed executables to `bin/` with
`cmp`.

## Phase W: Windows verification (added 2026-12-06)

The cards above were first built in a Linux cloud session with no Windows
kit (user direction, 2026-12-06). There each card was compiled and its
pure-logic unit suites run against the system Qt 6.4.2 (and OCCT 7.6.3 for
the helper) through a scratch harness that relaxes only the Qt version
check; nothing ran in a real Windows window, no engine gate ran on the
pinned engine build, and nothing was copied to `bin/`. Each card's commit
lists its pending Windows checks under "Windows pending". Phase W closes
them. Run it on the user's Windows machine, in order, one commit per task.

Linux baseline: 28 gui-unit checks fail on Linux at the plan commit
(652b2875) before any card, all byte-exact emission or template SHA-256 pins
(`fluidSiEmissionCompatibility`, `generatorGradient`,
`fluidZeroVaneEquivalence` and related). They are platform number-formatting
differences, not card regressions; on Windows the same checks must pass.

Status 2026-12-08: closed. From Task 11 on every card was built and run on
the Windows pinned kit, so each card's Windows checks ran in its own commit.
W1: full gui-unit 384 suites, 11661 passed, 0 failed (no Linux baseline
failures remain; `validation/cad-import/w1`, `checks.txt`). W2: every D-259
route and the three regression routes pass at 100% and 200%
(`validation/cad-import/checks.txt`; the ribbon fault found there is fixed in
852639c9, its route crash is FIX-010). W3: OCCT 7.8.1 helper and fixtures
(`task-12/summary.txt`). W4: G-CAD1 (STL and STEP halves), G-CAD2 and G-CAD3
with the TDM-GCC 10.3 CLI and engine (`g-cad1/`, `g-cad2/`, `g-cad3/`). W5:
package re-staged and self-tested with and without the component
(`w5/summary.txt`); `bin/` matches build-cad.

### Task W1: Pinned-kit build and full unit suite

Tier A. Build `evolver-gui`, `evolver-gui-unit` and `evolver-mcp` with the
pinned kit (`gui/README.md` "Pinned Windows kit"), build log to a file, no
new warnings in `gui/cad/` or the D-259 changes of `gui/fluid/`. Fix any
Qt 6.4 to 6.8 or GCC 13 to MinGW 13.1 difference found (the Linux pass used
system GCC). Run `ctest --test-dir <gui build> -R gui-unit
--output-on-failure`: every suite passes, including the 28 Linux-only
failures above and every D-259 suite (`designReferences*`, mesh readers,
DXF, cache, fit, recognise, patch geometry, sections, curve fit, booleans,
body conversion). Record counts in
`planning/gui/validation/cad-import/w1/checks.txt`.

### Task W2: Real-window routes

Tier A. Run every D-259 route with real windows off the desktop
(`-qwindowgeometry 1600x960+-4000+-4000`, never `-platform offscreen`):
`--verify-cad-import`, `--verify-cad-convert`, `--verify-cad-section`,
`--verify-design-booleans`, `--verify-cad-body`, `--verify-design-modify`,
`--verify-cad-reimport`, then `regressions.ps1 -Routes` for
`--verify-design-commands`, `--verify-design-workspace` and
`--verify-fluid-templates`. Review the 100% and 200% captures against the
mockup. Fix route or UI faults in a commit per route; anything outside
D-259 goes to the fix ledger.

### Task W3: OCCT 7.8.1 and the helper

Tier B. Task 11's recipe with the pinned MinGW 13.1 kit. Build
`evolver-cadimport` with `EVOLVER_WITH_OCCT=ON`; run the helper tests and
`--make-fixtures`, and confirm the committed STEP and IGES fixtures match
(the Linux pass generated them with OCCT 7.6.3; regenerate and commit if
7.8.1 writes different bytes, and recheck their readings). If OCCT does not
build, record the exact error and leave STEP and IGES disabled.

### Task W4: Physics gates on the engine

Tier A. Run G-CAD1 (STL and STEP halves), G-CAD2 and G-CAD3 (plan 6)
against the TDM-GCC 10.3 engine and a fresh CLI replay at 1e-12 relative
energy. Fix tolerances at the first run. Evidence in
`planning/gui/validation/cad-import/g-cad1/`, `g-cad2/`, `g-cad3/`.

### Task W5: Packaging and bin/

Tier C. Task 13 on Windows: optional component, package hashes,
`--verify-package` with and without it. Copy every changed executable
(`evolver-gui.exe`, `evolver-gui-unit.exe`, `evolver-mcp.exe`,
`evolver-cadimport.exe`, OCCT DLLs) to `bin/` and verify each with `cmp`.

### Task W6: Close out

Tier C. Rerun the Task 30 matrix on the final build, update
`planning/gui/validation/cad-import/checks.txt` and `planning/gui/STATUS.md`,
and mark each card's Windows pending list closed.
