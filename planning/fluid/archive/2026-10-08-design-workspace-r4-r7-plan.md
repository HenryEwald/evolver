# Design Workspace Redesign, Phases R4-R7: Implementation Plan

> Continues [2026-10-06-design-workspace-redesign-plan.md](2026-10-06-design-workspace-redesign-plan.md)
> (Tasks 1-31, R1-R3, all approved). Task numbers continue at 32. The binding
> authority is the [spec](2026-10-06-design-workspace-redesign-design.md)
> (RD-1 to RD-21, D-174, amended by D-176 and D-177); this plan argues from it.
> Tasks use the same block format (read list, rules, interfaces, behaviour,
> tests, commands, commit) so a controller can still extract one with
> `scripts/sdd/task-brief.ps1 -Task N` and run the loop in
> [DESIGN_REDESIGN_PROMPTS.md](../../../DESIGN_REDESIGN_PROMPTS.md).

**Goal:** Finish the Fusion-style Design workspace so that complete Evolver
fluid models are designed and edited visually: the remaining sketch entities
and edit tools (R4), command dialogs and the History bar (R5), parametric and
level-set walls of revolution from spline profiles plus the general
Constraint, Film and Boundary-curve roles (R6), and the release work (R7).

**Architecture:** Unchanged from R1-R3. Pure-logic units carry the behaviour
and are unit-tested without widgets: `spline` (Hermite fit-point curves),
`sketchgeom` (shared sampling, intersections), `sketchedit` (trim, extend,
break, fillet, offset, mirror, patterns, project), `designcommandmodel`
(command dialogs as functions from a design and field values to a design),
`historymodel`, `revolvedprofile`/`chebfit`/`paramwall` (spline wall fields
and emissions) and `filmgen` (films and boundary curves). Thin Qt widgets
render them: the viewport sketch painter, `CommandDialog`, `HistoryBar`.
Every document change still goes through `Shell::applyDesignEdit` and Design
Undo. The engine stays the numerical authority; there is no engine, bridge
or protocol change.

**Tech Stack:** Qt 6.8.3 Widgets + OpenGL + Svg, C++17, `evolver-gui-unit`
(`gui/tests/unit.h`), real-window `--verify-*` routes, the CLI `evolver` for
physics gates.

## How this plan is executed

- **Same loop as R1-R3.** One task at a time, in order; each task names what
  it reads, the rules, the interfaces it produces, the behaviour, the tests
  and its commit. Checkpoints end each phase (Tasks 41, 49, 58, 63).
- **2026-10-08 run.** The user asked for R4-R7 to be finished in one Claude
  Code session. That session ran on Linux (Ubuntu 24.04) with Qt 6.8.3 from
  conda-forge and the Linux engine and CLI, not on the pinned Windows kit.
  It built `evolver-gui` and `evolver-gui-unit` there, ran the unit suite and
  every CLI physics gate, and ran the new routes under Xvfb as a development
  check only. Per the Global Constraints those Xvfb runs are **not** gate
  evidence: each phase's Windows real-window route run, the full regression
  batch, `24-numerical.py` against the Windows engine and the package rebuild
  remain to be run on the pinned kit, and each `Rn.txt` says so. Checkpoint
  captures from that session are development captures and still need the
  user's review.
- **Tiers** are kept for a future controller: A (complete behaviour given),
  B (integration), C (judgment: overlays, input routing, numerical fields).

## Global Constraints

- Pinned GUI kit for gate evidence: Qt 6.8.3 `win64_mingw`, MinGW-w64 GCC
  13.1.0, C++17, `build-21-gui`; engine and CLI TDM-GCC 10.3 in
  `build-native`. A Linux build is a development build.
- No change under `src/`, to the bridge, or to protocol v1.
- Real graphics only for gate evidence; never `offscreen`/`minimal` or a
  software renderer for a gate. Route windows off the desktop.
- One description per operation: every new ribbon button is an `ActionSpec`
  in `gui/actions.cpp` with a `coverageRow` and an `ev-*` icon.
- Every Design document change goes through
  `Shell::applyDesignEdit(after, what, mergeId)`; a command dialog commits
  exactly one Design Undo entry; preview never changes `Shell::design`.
- Document compatibility: every new `FluidDesign`/`Sketch` JSON key is
  written only when it differs from its default, so existing designs,
  templates and `.fe` design blocks serialize byte for byte as before
  (provenance hashes and template round trips are unchanged). Readers accept
  documents without the new keys. `format_version` stays 1.
- Never reparent the viewport `QOpenGLWidget`; overlays are siblings inside
  `viewportCentre`.
- New code: one statement per line; no new file over about 600 lines; no new
  third-party dependency.
- Snap radius 10 logical px; tolerances relative to pixels per unit (RD-5).
- Sketch edits never leave a dangling reference: after every edit tool,
  `danglingReferences(sketch)` is empty (unit-tested per tool).
- Physics: a wall or role family is accepted only against a known solution
  or a reference datafile run in the real engine (CLI), tolerance fixed at
  the first run (spec section 11).

## Review Focus

1. **Topology of edits.** Trim, extend, break, fillet and offset keep shared
   point identities, re-home or drop constraints, and never leave dangling
   refs. Tests: Tasks 36-38.
2. **Spline numerics.** Hermite tangents, closed splines, end tangents and
   curvature in the solver; area and revolved volume exact to quadrature.
   Tests: Tasks 32-33.
3. **Preview purity.** A command dialog's preview leaves `design`, Undo and
   the clean state unchanged; Cancel restores byte for byte. Tests: Tasks 43,
   45, 48.
4. **Wall field accuracy.** Chebyshev fits checked against Gauss-Legendre to
   1e-10 relative or refused; the open/closed self-check covers spline walls.
   Tests: Tasks 51-52.
5. **Boundary emission.** Contact-line vertices on a `BOUNDARY` carry no
   constraint (doc/constrnt.htm); parameters wrap correctly; level-set guard
   only where single-valued. Tests: Tasks 53-54.

## Task index

| Task | Phase | Title | Tier | Depends on |
| --- | --- | --- | --- | --- |
| 32 | R4 | Spline entity, point ids and shared sampling | A | 31 |
| 33 | R4 | Splines in solver, snaps, selection and profiles; curvature constraint | B | 32 |
| 34 | R4 | Create tools: centre rectangle, 2/3-point circles, 3-point and tangent arcs, point | A | 33 |
| 35 | R4 | Create tools: polygon, slot, spline | A | 34 |
| 36 | R4 | Edit core: intersections, trim, extend, break | A | 33 |
| 37 | R4 | Edit tools: fillet and offset | A | 36 |
| 38 | R4 | Edit tools: mirror, patterns, project | A | 36 |
| 39 | R4 | Controller wiring for the edit tools and budgets | B | 34-38 |
| 40 | R4 | Ribbon, palette, viewport drawing, project picking; sketch-tools route | C | 39 |
| 41 | R4 | Checkpoint R4 | B | 32-40 |
| 42 | R5 | Construction planes and axes; open-profile surface features | B | 41 |
| 43 | R5 | Command model (pure) and Measure | A | 42 |
| 44 | R5 | `CommandDialog` overlay | C | 43 |
| 45 | R5 | Dialogs wired to the ribbon and viewport picks | B | 44 |
| 46 | R5 | Design section tool | B | 45 |
| 47 | R5 | History bar | B | 45 |
| 48 | R5 | design-commands route | B | 45-47 |
| 49 | R5 | Checkpoint R5 | B | 42-48 |
| 50 | R6 | Boundary spike: `fe/tankex.fe` as `BOUNDARY 2 PARAMETERS 2` | B | 49 |
| 51 | R6 | Revolved profiles and Chebyshev fits | A | 50 |
| 52 | R6 | Spline-wall fields (RD-11) and self-check | C | 51 |
| 53 | R6 | Wall representation, level-set and boundary emission, guards | C | 52 |
| 54 | R6 | Wall physics gates | B | 53 |
| 55 | R6 | Film and Boundary-curve roles; catenoid gate | C | 53 |
| 56 | R6 | Constraint role | B | 55 |
| 57 | R6 | Roles and wall settings in the UI; fluid-walls route | B | 56 |
| 58 | R6 | Checkpoint R6 | B | 50-57 |
| 59 | R7 | Templates as `.fe`; template author rewrite | B | 58 |
| 60 | R7 | User guide, README, CLAUDE.md, coverage | B | 59 |
| 61 | R7 | Release validation | B | 60 |
| 62 | R7 | Final branch review fixes | B | 61 |
| 63 | R7 | Checkpoint R7 (status, decisions) | B | 62 |

---

## Phase R4: sketch entities and edit tools (spec 6.2, RD-9)

### Task 32: [R4] Spline entity, point ids and shared sampling

**Tier:** A. **Depends on:** Task 31 approved.

**Read first:** `gui/fluid/sketch.h`, `gui/fluid/sketch.cpp` (whole);
`gui/tests/test_sketch.cpp` (first 60 lines).

**Rules:**
- `EntityKind` gains `Spline` (JSON `"spline"`), appended so existing values
  keep their integers. `SketchEntity` gains `QVector<int> fit` (fit point ids
  in order), `QVector<int> handles` (one per fit point; `-1` = automatic
  tangent) and `bool projected`. For a spline `a == fit.first()` and
  `b == fit.last()`; a closed spline has `a == b` and at least three distinct
  fit points.
- JSON writes `fit`/`handles` only for splines and `projected` only when
  true. `fromJson` validates: fit size >= 2, every fit and handle id exists,
  handle count equals fit count, `a`/`b` match the fit ends, no repeated fit
  id except the closing one.
- `ConstraintKind::Curvature` (JSON `"curvature"`), appended; two entity refs;
  expression `"<endA>,<endB>,<sign>"` (`start`/`end`, `+`/`-`).
- Tangents (Catmull-Rom with quadratic ends): interior
  `T_i = (P_{i+1} - P_{i-1})/2`; open ends `T_0 = 2(P_1 - P_0) - T_1` and
  `T_{n-1} = 2(P_{n-1} - P_{n-2}) - T_{n-2}`; two points: `T = P_1 - P_0`;
  closed splines wrap. A handle point `H_i` sets `T_i = 3 (H_i - P_i)`, so
  the handle is the outgoing Bezier control point.

**Files:** Create `gui/fluid/spline.h/.cpp`, `gui/fluid/sketchgeom.h/.cpp`,
`gui/tests/test_spline.cpp`; modify `sketch.h/.cpp`; CMake (both targets).

**Produces:**
- `struct CubicSegment { QPointF p0, c0, c1, p1; };`
- `QVector<QPointF> splineTangents(const QVector<QPointF> &fit, const QVector<std::optional<QPointF>> &handles, bool closed);`
- `QVector<CubicSegment> splineSegments(const QVector<QPointF> &fit, const QVector<std::optional<QPointF>> &handles, bool closed);`
- `QVector<CubicSegment> splineSegments(const Sketch &, const SketchEntity &);`
- `QPointF cubicPoint(const CubicSegment &, double t)`, `cubicDerivative`, `cubicSecond`.
- `QVector<int> entityPointIds(const SketchEntity &)` (a, b, centre, fit, handles; no `-1`, no repeats).
- `QVector<QPointF> entitySamples(const Sketch &, const SketchEntity &, int perPiece = 32)`.
- `QVector<QString> danglingReferences(const Sketch &)`: one line per entity or constraint that names a missing point or entity, or a constraint whose ref count or kinds do not fit.

**Tests:** tangents for 2, 3 and 5 collinear equally spaced points equal the
chord step; a handle at `P + (1,0)` gives `T = (3,0)`; the Bezier form
reproduces the Hermite curve at t = 0.37 to 1e-15; closed tangents wrap;
JSON round trip of a spline with one handle and of a closed spline; each
`fromJson` refusal; `entitySamples` end points equal the fit ends;
`danglingReferences` finds a missing fit point and a Curvature with one ref.

**Commit:** `Add spline sketch entities, handles and shared sampling`

### Task 33: [R4] Splines in solver, snaps, selection and profiles; curvature constraint

**Tier:** B. **Depends on:** 32.

**Read first:** `sketchsolver.cpp`, `sketchsnap.cpp`, `sketchselect.cpp`
(`samplesOf`, `deleteSelection`), `sketchannotate.cpp` (`frameOf`),
`profiles.cpp` (whole), `geometry.h`.

**Rules:**
- Solver: a spline adds no intrinsic row. `Tangent` with a spline uses the
  end tangent at the end named in its expression (or the end sharing a
  point id with the other entity): line `cross(d, T)/(|d||T|)`, arc or circle
  `dot(P - c, T)/(|P - c||T|)`, spline `cross(T_a, T_b)/(|T_a||T_b|)`.
  `Curvature` adds the tangent row and a curvature row: line `kappa`, arc or
  circle `kappa^2 - 1/r^2`, spline `kappa_a - sign*kappa_b`, with
  `kappa = cross(B', B'')/|B'|^3` at the end. `PointOnEntity` on a spline is
  refused ("Constrain a fit point instead").
- Snap: spline fit points are endpoints; handle points are not snap
  targets; on-curve, intersection and nearest use the sampled polyline; no
  tangent or midpoint snap on splines. Inference adds no constraint for an
  on-curve snap to a spline.
- Selection and delete use `entitySamples` and `entityPointIds`. Deleting a
  fit point deletes its spline; deleting a handle point resets that handle to
  `-1`.
- Profiles: `ProfileSegment` gains `QVector<QPointF> ctrl` (Bezier points,
  4 per piece, in segment direction; reversed with the segment). Area uses
  8-point Gauss-Legendre per cubic piece (exact). Crossing tests sample
  splines (64 per piece). A closed spline is a loop by itself.
- `sketchSolid`: spline side faces of an extrude and spline faces of a
  revolve are patch faces of a new `SurfaceType::Freeform` (meshed as free
  faces; refused as wetted walls until R6 with "spline walls need the R6
  wall representation"). Revolved volume integrates the spline derivative.

**Tests:** solver: line tangent to a spline end converges with residual
< 1e-12 and the end tangent parallel to the line; curvature with an arc
gives `|kappa| = 1/r` to 1e-9; snap to an interior fit point is Endpoint;
window select picks a spline fully inside; deleting a fit point removes the
spline and its orphan points; profile of a closed 4-point spline has area
equal to the polygon-sampled area to 1e-6 relative and to the exact Bezier
area to 1e-12; an extruded closed spline has volume area x distance; a
revolved spline profile volume matches a 20000-step Simpson integration
to 1e-9 relative.

**Commit:** `Solve, snap, select and profile splines; curvature constraint`

### Task 34: [R4] Create tools: centre rectangle, 2/3-point circles, 3-point and tangent arcs, point

**Tier:** A. **Depends on:** 33.

**Read first:** `sketchcontroller.h/.cpp`, `sketchshapes.cpp`, `sketchpick.cpp`
(`rebuildView`).

**Rules:**
- `SketchTool` appends `CentreRectangle, Circle2, Circle3, Arc3, TangentArc,
  Point, Polygon, Slot, Spline, Trim, Extend, Break, Offset, Fillet, Mirror,
  Pattern, CircularPattern, Project` after `Dimension` (existing indices
  unchanged).
- Centre rectangle: centre click, corner click; four lines with H/V and two
  construction diagonals with the centre point `Midpoint` of the first; Tab
  width/height boxes as for Rectangle.
- 2-point circle: two diameter ends; 3-point circle: circumcircle; snapped
  existing points get `PointOnEntity` to the new circle.
- 3-point arc: start, end, then a point on the arc; stored CCW (swap ends
  when the three points turn clockwise).
- Tangent arc: first click must snap to an endpoint of a line or arc; the arc
  starts there tangent to it (Tangent constraint, shared point).
- Point: a standalone point; on-curve and midpoint snaps add the inferred
  constraint.
- New tools preview through `pendingLines`/`pendingCurves`; one Design Undo
  entry per created shape.

**Files:** Create `gui/fluid/sketchshapes2.cpp`, `gui/tests/test_sketchshapes.cpp`.

**Tests:** each tool by synthetic clicks at pixels-per-unit 10: entity
kinds and counts, exact geometry (1e-12), constraints added, solve status
not Conflicting, one commit per shape, Esc mid-gesture leaves no entity and
no commit.

**Commit:** `Centre rectangle, circle, arc and point sketch tools`

### Task 35: [R4] Create tools: polygon, slot, spline

**Tier:** A. **Depends on:** 34.

**Rules:**
- Polygon: centre, then a vertex; `Sides` input (default 6, 3-64); n lines,
  a construction circumcircle, each vertex `PointOnEntity` on it, `Equal`
  sides; 4 free degrees (centre, radius, rotation).
- Slot (centre to centre): two arc centres, then a width click or `Width`
  input; two lines and two half-circle arcs, tangent at all four joins,
  equal arcs, a construction centre line.
- Spline: click fit points; Enter or a click on the last point finishes an
  open spline; a click on the first point closes it (at least three
  points); Esc with two or more points finishes, with fewer cancels. Fit
  points take snaps like line ends.

**Files:** Create `gui/fluid/sketchshapes3.cpp`; extend `test_sketchshapes.cpp`.

**Tests:** hexagon vertices on the circle to 1e-12, freedoms 4 after solve;
slot length and width exact; closed spline has `a == b`; an open spline
committed by Enter; Esc with one point commits nothing.

**Commit:** `Polygon, slot and spline sketch tools`

### Task 36: [R4] Edit core: intersections, trim, extend, break

**Tier:** A. **Depends on:** 33.

**Rules (RD-9):**
- `curveIntersections(sketch, entity)` returns parameters along the entity
  (line t, arc/circle angle from the start, spline sampled) where it meets
  every other entity, ends excluded.
- Trim: remove the piece between the nearest intersections around the pick;
  no intersection removes the entity; a circle needs two and becomes an arc.
  Extend: move the end nearest the pick to the nearest intersection beyond
  it (lines along the ray, arcs along the circle); an end shared with another
  entity is refused. Break: split at the nearest intersections around the
  pick and keep every piece. Splines are refused by all three ("Break a
  spline at a fit point").
- Constraint mapping: the first piece keeps the entity id; new pieces get
  new ids. Pieces of one line get `Collinear`, pieces of one arc or circle
  get `Concentric` and `Equal`. Each new cut end gets `PointOnEntity` on the
  cutting entity. Constraints on removed points, `Distance`/`Equal`/`Midpoint`
  on a changed length, and `Radius`/`Diameter` copies are dropped; other
  constraints stay on the first piece (re-homed to the piece that still
  holds their point). Orphan points are removed.

**Files:** Create `gui/fluid/sketchedit.h/.cpp`, `gui/tests/test_sketchedit.cpp`.

**Produces:** `std::optional<Sketch> trimEntity(const Sketch &, int entity, QPointF pick, QString *why)`, `extendEntity`, `breakEntity` (same signature).

**Tests:** a line crossed by two lines trims to two collinear pieces with
exact endpoints; trim with one side free shortens; trim of an isolated line
deletes it; circle crossed twice becomes the remaining arc; extend reaches a
far line exactly; break of a line crossed twice gives three pieces; every
result has no dangling refs and solves without Conflicting; spline refused.

**Commit:** `Trim, extend and break sketch geometry`

### Task 37: [R4] Edit tools: fillet and offset

**Tier:** A. **Depends on:** 36.

**Rules:**
- Fillet a corner point shared by exactly two lines: tangent distance
  `d = r / tan(theta/2)` must be shorter than both lines; the corner point
  is replaced by the two tangent points; a new arc with `Tangent` to both
  lines and `Radius = <expression>`; constraints on the removed corner are
  dropped.
- Offset a chain (entities joined end to end, ordered from the first
  selected): lines move along their left normal by the signed distance,
  arcs and circles change radius; consecutive offset lines meet at their
  intersection; arcs keep shared ends; new lines get `Parallel` to their
  source, arcs and circles `Concentric`. Splines are refused.

**Tests:** fillet r = 4 on a 40 x 20 rectangle corner: arc centre at
(36, 16) relative to the corner, tangency residual < 1e-12, line lengths 36
and 16; fillet too large refused with no change; offset of a closed
rectangle by 2 gives a 44 x 24 rectangle with shared corners; offset of a
circle by -1 gives radius r - 1; no dangling refs.

**Commit:** `Fillet and offset sketch geometry`

### Task 38: [R4] Edit tools: mirror, patterns, project

**Tier:** A. **Depends on:** 36.

**Rules:**
- Mirror the selected entities about a line: points on the axis (within
  1e-9 of scale) are shared; other points are reflected and paired with
  `Symmetric(p, p', axis)`; arcs swap their ends (orientation); circles get
  `Equal` with their source.
- Rectangular pattern: counts `n1, n2 >= 1`, steps as expressions; each copy
  point is tied to its source by `HorizontalDistance` and `VerticalDistance`
  with expressions `k*(dx)` and `k*(dy)`; constraints whose refs lie entirely
  in the copied set are copied with remapped refs.
- Circular pattern about a point: count and total angle; copies are rotated
  geometry with copied internal constraints and `Equal` per entity (their
  angular placement is free, a documented limitation).
- Project: loops (from a design face, already in sketch coordinates) become
  fixed geometry: a loop of 8 or more circular samples becomes a circle with
  a fixed centre and `Radius`; other loops become lines with `Fixed` points;
  every new entity has `projected = true`.

**Tests:** mirror of a line about the y axis gives exact reflected ends and
two Symmetric constraints; mirrored arc orientation; 3 x 2 rectangular
pattern of a circle: six circles at the exact steps, freedoms unchanged
after solve; circular pattern of 4 copies at 90 degrees; project of a
square and a circle loop: fixed, projected, solve FullyConstrained for the
projected part; no dangling refs anywhere.

**Commit:** `Mirror, pattern and project sketch geometry`

### Task 39: [R4] Controller wiring for the edit tools and budgets

**Tier:** B. **Depends on:** 34-38.

**Rules:**
- Trim (T): one click on the piece. Extend and Break: one click. Fillet:
  one click on a corner point, then the `Radius` value box (Tab), Enter.
  Offset (O): click an entity (its chain), `Distance` box, Enter; the side
  follows the cursor. Mirror: the selection, then a click on the axis line.
  Pattern: the selection, then `Count`/`Spacing` boxes (and a second
  direction), Enter. Circular pattern: the selection, a click on the
  centre point, `Count`/`Angle`, Enter. Project (P): handled by the Shell
  (Task 40); the controller exposes `projectLoops(...)`.
- Each successful edit is one Design Undo entry through the existing commit
  callback; a refused edit sets `view().message` and commits nothing.
- Keys: T, O, P select Trim, Offset, Project; existing letters unchanged.

**Files:** Create `gui/fluid/sketchedittools.cpp`; extend `test_sketchcontroller.cpp`.

**Tests:** spec 6.8 budgets with synthetic events: "Fillet a corner with
radius 4": Fillet, 1 click, type `4`, Enter -> arc radius 4 to 1e-12;
"Trim a crossing segment": T, 1 click -> piece removed; Undo restores the
document byte for byte (the commit sink keeps the before sketch); Esc and
tool switches mid-gesture commit nothing.

**Commit:** `Controller tools for trim, extend, break, fillet, offset, mirror and patterns`

### Task 40: [R4] Ribbon, palette, viewport drawing, project picking; sketch-tools route

**Tier:** C. **Depends on:** 39.

**Rules:**
- New `ActionSpec`s `design.sketch_tool_<name>` for every new tool and
  `design.sketch_constraint_curvature`, `coverageRow = "design.sketch"`,
  placed in SKETCH CREATE and MODIFY (and CONSTRAINTS for curvature) with
  `ev-*` icons; missing icons are drawn in the mockup style (24 px, stroke
  1.6, `currentColor`, sketch accent `#7fb2ff`).
- `viewportsketch.cpp` draws every entity from `entitySamples`, spline
  handles as thin lines with a diamond, standalone points, and projected
  geometry in purple `#c9a2f2`.
- The palette shows the new input kinds (`Sides`, `Distance`, `Radius`,
  `Count`, `Spacing`) with labels; the context menu lists the new tools.
- Project: with the Project tool active, a viewport click picks a design
  face (the existing design pick) instead of sketch geometry; the Shell
  projects the face loops into the sketch frame and calls the controller.
- Route `--verify-sketch-tools DIR` (`gui/verify_sketchtools.cpp`): real
  mouse and key events draw a centre rectangle, a polygon, a slot and a
  spline, fillet a corner (budget), trim a crossing segment (budget),
  mirror and pattern, project a box face, and check geometry to 1e-12,
  Undo byte for byte and full-window captures at scale 1.

**Commit:** `Ribbon, drawing and route for the R4 sketch tools`

### Task 41: [R4] Checkpoint R4

Write `planning/fluid/validation/R4.txt` (commits, unit counts, route runs,
what is development-only), `R4-captures/`, and update `STATUS.md`. Stop for
user review of the captures.

---

## Phase R5: command dialogs and history (spec 7, RD-3, RD-18)

### Task 42: [R5] Construction planes and axes; open-profile surface features

**Tier:** B. **Depends on:** 41.

**Rules:**
- `FluidDesign` gains `QVector<ConstructionPlane> planes` (`id, name, base`
  = `xy|xz|yz`, `offset` expression) and `QVector<ConstructionAxis> axes`
  (`id, name, point` and `direction` as `Vec3Expr`). JSON arrays `planes`
  and `axes` are written only when non-empty.
- `Sketch` gains `planeRef` (a construction plane id; JSON `plane_ref`, only
  when set): `sketchPlaneFrame` resolves base and offset from the plane plus
  the sketch's own offset.
- `Feature` gains `axisRef` (a construction axis id for Revolve when
  `axisEntity < 0`; the axis must lie in the sketch plane to 1e-9) and
  `profileOpen` (bool, JSON `profile_open` only when true): the profile index
  then selects an open chain from `openChains(sketch)`.
- An open chain makes surface faces only (no caps, volume 0) and is allowed
  for roles Wall, Film and Constraint; other roles are refused with
  "an open profile makes a surface; use Wall, Film or Constraint".

**Tests:** JSON round trip with and without the new arrays (old documents
byte for byte); offset-plane sketch frame; revolve about a construction
axis equals revolve about the equivalent sketch line; open-chain extrude
gives side faces only; liquid open profile refused.

**Commit:** `Construction planes and axes; open-profile surface features`

### Task 43: [R5] Command model (pure) and Measure

**Tier:** A. **Depends on:** 42.

**Rules:**
- `designcommandmodel.h`: `enum class CommandKind { Extrude, Revolve, Box,
  Cylinder, Sphere, SphericalCap, Plate, Rod, Ring, CylinderTank, BoxTank,
  Move, Rotate, PlaceOnFace, FillTank, OffsetPlane, Axis, Measure }`;
  `struct CommandField { QString key, label, value; enum Type { Expression,
  Choice, Check, Selection } type; QStringList choices; }`;
  `QVector<CommandField> commandFields(CommandKind, const FluidDesign &, const CommandContext &)`;
  `std::optional<FluidDesign> applyCommand(const FluidDesign &before, CommandKind, const QMap<QString,QString> &values, const CommandContext &, QString *why)`.
  `CommandContext` carries the selected feature, sketch, profile index,
  axis entity, picked faces and an edited feature id (editing an existing
  feature replaces it in place, keeping its id and position).
- Measure is read-only: `measureFaces(const Face &, const Face &)` returns
  centroid distance, closest sampled-point distance, the angle between
  normals and both areas.

**Tests:** each command builds the expected feature; invalid input returns
`why` and no design; editing keeps the feature id and order; Move adds to
the origin expressions; Fill tank equals `tankFill`; Offset plane and Axis
add their records; applying the same values twice is idempotent; Measure of
two parallel box faces gives their separation.

**Commit:** `Pure command model for Design command dialogs and Measure`

### Task 44: [R5] `CommandDialog` overlay

**Tier:** C. **Depends on:** 43.

**Rules (RD-3):** a `QFrame` sibling overlay in `viewportCentre`, below the
view cube at the top right; title with icon; one row per field (expression
line edits validated with the evaluator, combo boxes, check boxes,
selection boxes that show the picked item, highlight, and clear with x);
OK, Cancel. Enter is OK, Esc is Cancel. Every field change rebuilds the
proposed design and shows it through `Shell::previewDesign(after)`, which
draws without touching `design`; OK calls `applyDesignEdit` once; Cancel
redraws the current document.

**Files:** Create `gui/fluid/commanddialog.h/.cpp`; Shell `previewDesign`,
`endDesignPreview`.

**Commit:** `Command dialog overlay with live preview`

### Task 45: [R5] Dialogs wired to the ribbon and viewport picks

**Tier:** B. **Depends on:** 44.

**Rules:** DESIGN CREATE, MODIFY, CONSTRUCT and INSPECT buttons and FLUID
Fill tank open their dialog instead of acting at once; Offset plane, Axis
and Measure stop reporting "Arrives in phase R5"; viewport face picks fill
the active selection box; Revolve shows the wall representation choice
(Task 53 fills its emission). The sketch plane chooser lists construction
planes.

**Commit:** `Open command dialogs from the ribbon`

### Task 46: [R5] Design section tool

**Tier:** B. **Depends on:** 45.

**Rules:** in Design, INSPECT Section shows a local section plane over the
design scene (X, Y or Z normal, offset slider and value box, flip), drawn
by discarding fragments on one side; it is presentation only, sends no
engine command and is not part of the document.

**Commit:** `Local section plane for the Design scene`

### Task 47: [R5] History bar

**Tier:** B. **Depends on:** 45.

**Rules (RD-18):** a 40 px strip at the bottom of `viewportCentre` lists
sketches and features in document order (icon, name, suppressed and error
state). Clicking a feature opens its command dialog in edit mode; right
click offers Edit, Suppress and Delete; dragging reorders through
`applyDesignEdit` (`historymodel.h`: `historyItems(design)`,
`moveFeature(design, from, to)`).

**Tests (pure):** items follow the document; move keeps every feature and
angle; suppress toggles; delete removes its contact angles.

**Commit:** `History bar`

### Task 48: [R5] design-commands route

**Tier:** B. **Depends on:** 45-47.

`--verify-design-commands DIR`: for Extrude, Revolve, Box and Fill tank via
real clicks: preview leaves `design` bytes, Undo index and clean state
unchanged; OK adds one Undo entry; Cancel and Esc restore byte for byte;
History click reopens the dialog in edit mode; drag reorders; Measure
reports the known separation; captures at scale 1, 1.5 and 2.

**Commit:** `design-commands route`

### Task 49: [R5] Checkpoint R5

`planning/fluid/validation/R5.txt`, `R5-captures/`, `STATUS.md`. Stop for review.

---

## Phase R6: parametric walls and general roles (spec 8, RD-10 to RD-13)

### Task 50: [R6] Boundary spike

**Tier:** B. **Depends on:** 49.

Write `planning/fluid/validation/R6-spike/tankex-constraint.fe` (`fe/tankex.fe`
with `CONVEX` removed) and `tankex-boundary.fe` (the cylinder wall as
`BOUNDARY 2 PARAMETERS 2`: `x1: TR*cos(p1)`, `x2: p2`, `x3: TR*sin(p1)`, the
same energy and content integrands, wall vertices given as `(p1, p2)`).
Run both in the CLI with one identical schedule (refine, iterate,
equiangulate, converge) and compare total energy and volume. Gate: 1e-6
relative. If the engine misbehaves, record it and make Level-set the
default for spline walls (spec 12).

**Commit:** `R6 boundary spike: parametric cylinder wall matches the constraint`

### Task 51: [R6] Revolved profiles and Chebyshev fits

**Tier:** A. **Depends on:** 50.

**Rules:** `revolvedprofile.h`: a wall face of revolution made from a
profile chain (lines, arcs, splines) in `(s, rho)` (axial, radial) with
pieces, each with `s(t)`, `rho(t)` and derivatives; `monotoneInS` and the
wetted range. `chebfit.h`: Chebyshev fit of a function on `[a, b]` to degree
<= 16 with the maximum relative error checked at 64 Gauss-Legendre points
(`1e-10` relative, or refuse), returned as monomial coefficients in
`u = (2s - a - b)/(b - a)` with Horner text.

**Tests:** fit of `sqrt(1 + s)` and of a cubic Hermite piece; refusal of a
step function; `rho(s)` of a spline piece inverted to 1e-12.

**Commit:** `Revolved wall profiles and checked Chebyshev fits`

### Task 52: [R6] Spline-wall fields (RD-11) and self-check

**Tier:** C. **Depends on:** 51.

**Rules:** generalize `revolutionField` to `rho = f(s)` from a revolved
profile: densities for wetting, content and gravity become polynomials in
`(F, F', s, G, g_a, g_1, g_2)` with trigonometric modes; for each mode and
gravity monomial the s-coefficient (`A` integrated, `B` pointwise) is fitted
per profile piece and emitted with `?:` on `s`; runtime gravity components
stay symbolic. A numeric `evaluate` uses the exact profile. The
closed/open self-check (design section 8) runs for a revolved spline wall:
the contact-line integral of each field over a closed loop on the surface
equals the surface integral of its density to 1e-8 relative.

**Commit:** `Spline-wall wetting, content and gravity fields`

### Task 53: [R6] Wall representation, level-set and boundary emission, guards

**Tier:** C. **Depends on:** 52.

**Rules (RD-10, RD-12):** `Feature::wallSurface` (`auto|exact|boundary|levelset`,
JSON `wall_surface` only when not `auto`). Revolved wall faces with spline
pieces get `SurfaceType::Revolved` with their profile. Exact keeps MD-4.
Level-set emits `rho - r(s) = 0` (piecewise, `?:`), refused where the profile
is not single-valued in `s`. Boundary emits `BOUNDARY n PARAMETERS 2` with
`p1` the profile parameter (exact piecewise cubic) and `p2` the angle; the
contact-line vertices carry `(p1, p2)` and no constraint; `INTERP_BDRY_PARAM`
is set when both ends of an edge are on the same boundary; the wetting,
content and gravity integrands are attached to the boundary. Guards: a
level-set `rho - r(s) >= 0` (or `<= 0`) on the other free-surface vertices
where single-valued; otherwise no guard and a diagnostic. A cylinder can be
forced to all three representations.

**Commit:** `Level-set and parametric-boundary walls of revolution`

### Task 54: [R6] Wall physics gates

**Tier:** B. **Depends on:** 53.

Spec 11 rows: a cylinder tank meniscus emitted Exact, Level-set and Boundary
gives the same energy within 1e-6 relative after the same refinement; a
revolved spline tank agrees with its level-set form within 0.5 percent; the
Task 50 spike. Each run in the CLI with the generated `fluid_solve`, plus a
fresh CLI replay to 1e-12. Evidence in `planning/fluid/validation/R6-walls/`.

**Commit:** `Wall representation physics gates`

### Task 55: [R6] Film and Boundary-curve roles; catenoid gate

**Tier:** C. **Depends on:** 53.

**Rules (RD-13):** `Role::Film` (a meshed surface with tension and no
volume, from an open-profile revolve or extrude or a primitive face set;
`dims["tension"]`, default 1) and `Role::BoundaryCurve` (a sketch circle or
ring, or a sketch line chain, emitted as a 1-parameter `BOUNDARY` like
`fe/cat.fe`, `fixed` optional). A design whose bodies are films only
generates through `filmgen.cpp`: mesh the film faces, put film boundary
loops that coincide with a boundary curve on that boundary (vertex `p1`
from the angle or chord), add a `fluid_solve` program. Gate: the catenoid
between two Boundary-curve rings (radius 1, separation as `fe/cat.fe`)
matches `fe/cat.fe`'s converged energy within 0.5 percent.

**Commit:** `Film and Boundary-curve roles; catenoid gate`

### Task 56: [R6] Constraint role

**Tier:** B. **Depends on:** 55.

**Rules (RD-13):** `Role::Constraint` turns a surface feature into a plain
`CONSTRAINT` (level-set from its exact or revolved surface) or a parametric
`BOUNDARY` (Task 53 choice), with optional user energy (`e1..e3`) and content
(`c1..c3`) integrands in `dims` and `dims["applies_to"]` (feature ids,
comma-separated; empty = every liquid and film). Mesh vertices of those
features that lie on the surface get the constraint; edges with both ends
on it get it too. Gate: a drop on a Constraint plane with energy
`e1 = -cos(theta)*y` matches the Wall role's sessile drop energy within 1e-6.

**Commit:** `Constraint role with user integrands`

### Task 57: [R6] Roles and wall settings in the UI; fluid-walls route

**Tier:** B. **Depends on:** 56.

ASSIGN gains Film, Boundary curve and Constraint (`design.role_film`,
`design.role_boundary_curve`, `design.role_constraint` wired); Properties
shows the wall representation, film tension, boundary fixed flag and the
Constraint integrands; route `--verify-fluid-walls DIR` generates, applies
and solves a spline tank (Boundary and Level-set), a catenoid film and a
Constraint drop in the real engine and compares a fresh CLI replay to 1e-12.

**Commit:** `UI for roles and wall representations; fluid-walls route`

### Task 58: [R6] Checkpoint R6

`planning/fluid/validation/R6.txt`, `R6-captures/`, `STATUS.md`. Stop for review.

---

## Phase R7: release (spec 11)

### Task 59: [R7] Templates as `.fe`; template author rewrite

The twelve templates are saved as `.fe` design documents (user text empty,
generated blocks plus the embedded design block) in `gui/fluid/templates/`,
read by `loadTemplate` through `readDesignFile` (`.evfd` still read); two new
templates use R6: a spline tank (Boundary wall) and a catenoid film.
`--author-fluid-templates` drives the SketchController and the command
model (no JSON editing) and writes the `.fe` files.

### Task 60: [R7] User guide, README, CLAUDE.md, coverage

User-guide chapters for the sketch tools, command dialogs, History bar,
wall representations and roles; `gui/README.md`; `CLAUDE.md` and
`gui/AGENTS.md` architecture lines; `gui/commands/coverage.csv` rows
`design.sketch`, `design.workspace`, `design.roles` and the regenerated
coverage reports.

### Task 61: [R7] Release validation

Unit suite; CLI smoke; protocol `ctest`, mock and real-engine tests;
`24-numerical.py`; the new routes; and, on the pinned kit, the full
regression batch and the package rebuild with selftest. Results that could
not be run on the executing platform are recorded as not run.

### Task 62: [R7] Final branch review fixes

Review the R4-R7 diff against spec sections 2, 6, 7, 8 and 11; fix every
Critical and Important finding.

### Task 63: [R7] Checkpoint R7

`planning/fluid/validation/R7.txt`, `STATUS.md`, decisions D-178 onward,
and the user's review.
