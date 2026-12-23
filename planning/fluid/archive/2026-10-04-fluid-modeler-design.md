# Fluid modeler: design

Status: approved design, 2026-10-04. Decision record: [D-143](../../gui/DECISIONS.md).
Implementation plan: [2026-10-04-fluid-modeler-plan.md](2026-10-04-fluid-modeler-plan.md).
Companion design: [modeling-grade viewport](../../viewport/archive/2026-10-04-modeling-viewport-design.md),
whose renderer split (VP1) and navigation (VP2) this design builds on.

## 1. Goal and success criteria

A fluids engineer builds a capillary problem the way they would in Fusion or
ANSYS: place a liquid, the solids it touches, the fluids and gravity, then
generate, solve and read engineering results, without writing integrals or
datafile syntax.

The work is complete when:

- A Design workspace creates liquids, gas bubbles, walls and pinned edges from
  parametric primitives and from sketches with extrude and revolve, placed in 3D
  with gizmos, and every dimension is editable afterwards.
- The generator turns a design into an ordinary `.fe` datafile and an
  editable solve program, deriving every wetting, volume and gravity integral
  for the supported wall surfaces, and refuses what it cannot derive.
- Drops on surfaces, liquid bridges, containers and tanks, and multiple fluids
  and bubbles are supported and each family passes a known-solution gate.
- Results report geometry measures, pressure and forces in physical units,
  with a fluid library, Bond number and a stability check.
- The engine and CLI are unchanged; the generated model runs in the plain CLI.

## 2. Scope and non-goals

In scope: the Design workspace, the fluid design document, primitives,
sketches with extrude and revolve, roles, fluids and units, contact angles and
interface tensions, gravity in any direction, the mesh and integrand
generator, solve programs, results, the stability check and a template
library.

Not in scope: mesh booleans; dynamic flow (no velocity, so no capillary
number); contact lines that cross a wall-wall corner (section 6); new wetting
or dewetting regions during a solve; engine, bridge or protocol changes; mesh
quality analytics (deferred by the viewport design).

## 3. How Evolver models a fluid, and the method chosen

Only fluid interfaces are meshed. A solid is a level-set **constraint** that
the liquid's contact-line vertices stay on. The wetted part of the solid is
**omitted** from the mesh, and its effect is restored by integrals along the
contact line:

- **Wetting energy.** The omitted face has interface energy density
  `T = -sigma_LV cos(theta)` (Young). Its energy is moved to the contact line
  with Stokes' theorem.
- **Volume.** The omitted face's share of the body volume is added as a
  constraint *content* integral (doc/constrnt.htm: integrated along each
  edge's positive direction and added to the body whose positively oriented
  facets contain it).
- **Gravity.** The omitted face's share of gravitational energy is added the
  same way.

The manual recommends this over keeping the wetted face with a tension: after
refinement the face's inner vertices feel no force and the face cannot shrink
(doc/mound.htm). `fe/mound.fe`, `fe/column.fe` and `fe/tankex.fe` all use it.
This design uses **only** the contact-line method (MD-1).

## 4. Decisions

| ID | Decision |
| --- | --- |
| MD-1 | Wetting, omitted-face volume and omitted-face gravity always use contact-line integrals. Wetted faces are never meshed. |
| MD-2 | Design dimensions are design-time expressions over named design parameters: numbers, `pi`, `e`, parameters, `+ - * / ^`, unary signs, parentheses and the math functions accepted by `Authoring::ModelDocument::advisoryValue()`. The GUI evaluates them with that existing advisory evaluator to build the initial mesh. Physical inputs that a user may change at run time are emitted as Evolver `PARAMETER`s, so runtime values stay engine-owned. This relaxes "the GUI never evaluates" for authored geometry only. |
| MD-3 | Sketches use an in-house 2D solver (Levenberg-Marquardt with analytic Jacobians and rank detection by pivoted QR). No GPL or LGPL solver is vendored. |
| MD-4 | Wettable wall surfaces are plane, cylinder, sphere and cone. Other faces (torus, from a revolved off-axis arc) are drawn but refuse wetting. |
| MD-5 | Planar caps are triangulated with vendored mapbox `earcut.hpp` (ISC), then refined to the target edge length. Licence added to `NOTICES.txt`. |
| MD-6 | No booleans. Liquids and bubbles may nest (one entirely inside another) or touch along exactly coincident faces; any other overlap is an error diagnostic. |
| MD-7 | The Design camera is GUI-local, because no engine model exists while designing. D-029 still governs engine snapshots. |
| MD-8 | Gravity is always a generated `facet_vector_integral` energy per body (the `fe/tankex.fe` `arb_grav` pattern), for any direction. Built-in `gravity_constant` is emitted as 0. |
| MD-9 | Body volumes use built-in bodies with target volumes, `symmetric_content`, wall content integrals and `volconst` for fixed contributions, so shared interfaces keep the engine's own body attribution. |
| MD-10 | Wetting energy is a named `edge_vector_integral` instance per (body, wall), applied to that body's contact-line edges. `ElementProperties::quantities` has no per-element `-` suffix, so where an element must count with the opposite orientation (a three-phase edge, a facet shared by two bodies) the generator emits a second instance with the negated integrand instead. |
| MD-11 | Designs are `.evfd` JSON files (`kind: evolver-fluid-design`, `format_version: 1`). The generated `.fe` starts with a provenance comment naming the design ID and the SHA-256 of its JSON. "Detach to element editor" copies the generated model into the Author document and ends the link. |

## 5. Design document

`FluidDesign` (in `gui/fluid/`) holds, with stable `AuthorId`s:

- **Units**: the internal system is SI. Each kind of quantity has a display
  unit (length mm/cm/m; tension mN/m, dyn/cm, N/m; density kg/m^3, g/cm^3;
  pressure Pa, kPa, dyn/cm^2; force uN, mN, N, dyn).
- **Design parameters**: name and expression (MD-2).
- **Fluids**: name, surface tension against the ambient, density, and an
  optional library source. One fluid is the **ambient** (default air,
  density 1.204 kg/m^3).
- **Interface tensions**: for each pair of non-ambient fluids that share an
  interface, a tension.
- **Features**, in tree order: kind (primitive, extrude, revolve), dimension
  expressions, placement (origin and rotation as expressions), role, fluid,
  suppressed flag.
- **Sketches**: plane, entities, constraints, dimensions (section 7).
- **Contact angles**: one per (fluid, wall), in degrees, measured through the
  fluid.
- **Gravity**: magnitude and direction expressions (default 9.80665 m/s^2,
  direction -Z).
- **Mesh settings**: target edge length, per-feature overrides, element order.
- **Study settings**: refinement levels, iteration counts, convergence
  tolerance, outputs.

### Roles

| Role | Engine form |
| --- | --- |
| Liquid | A body with target volume and density; its free surface is facets with tension. |
| Gas bubble | A body with fixed volume, or the ideal-gas model through the datafile `PRESSURE` line (doc/datafile.htm, Ideal gas model). |
| Wall | Drawn finite, modelled as the infinite surface. Per wall face a liquid touches: a two-sided **contact** constraint for contact-line vertices and edges (as `fe/mound.fe`), and a one-sided **guard** constraint on the same surface (`nonnegative`/`nonpositive`) on the body's other free-surface vertices, so the free surface cannot pass through the wall. |
| Pinned edge | A boundary curve (circle or line segment) that contact-line vertices stay on, as in `fe/column.fe`. |
| Ghost | Display-only reference geometry. |

### Fluid library

Reference values at 20 C unless stated, shipped in `gui/fluid/fluids.json`
with a `source` string per entry, and labelled "reference value; verify for
your material". Users can add and edit fluids in the design.

| Fluid | Tension vs air (mN/m) | Density (kg/m^3) | Source string |
| --- | --- | --- | --- |
| Water (20 C, 100 kPa) | 72.75 | 998.21 | CRC Handbook of Chemistry and Physics, 84th ed., Properties of Water, p. 6-3 |
| Ethanol | 22.3 | 789.3 | CRC Handbook of Chemistry and Physics, 53rd ed. tension (CRC Applied Engineering Science Table 1-49); 84th ed. density, entry 4800 |
| Glycerol | 63.0 | 1261.3 | CRC Handbook of Chemistry and Physics, 53rd ed. tension (CRC Applied Engineering Science Table 1-47); 84th ed. density, entry 5561 |
| Mercury (25 C) | 485.48 | 13533.59 | CRC Handbook of Chemistry and Physics, 84th ed., Surface Tension of Common Liquids; Density of Mercury |
| Silicone oil, 10 cSt (25 C) | 20.1 | 935 | Typical manufacturer data sheet |
| Solder (Sn-Pb, molten) | 460 | 8000 | `fe/column.fe` example values |
| Air (20 C, dry, 760 torr) | - | 1.204 | CRC Handbook of Chemistry and Physics, 64th ed., p. F-198 (reproduced in Lessons in Industrial Instrumentation) |

The FM1 implementer checks each value against the named source and corrects
the table and the JSON together if they differ.

## 6. Geometry and its limits

### Features

- **Primitives**: box, cylinder, sphere, spherical cap, plate (thin box),
  rod (cylinder), ring (a circle curve used for pinned edges), cylindrical
  tank and box tank (open-top containers whose inner faces are walls).
- **Extrude**: a closed sketch profile swept a distance (one side or
  symmetric). Faces: planar caps; a line segment gives a plane; an arc gives a
  cylinder.
- **Revolve**: a closed profile turned about an axis line in the sketch plane,
  360 degrees or a partial angle. Faces: a segment perpendicular to the axis
  gives a plane, a parallel segment a cylinder, a slanted segment a cone, an
  arc centred on the axis a sphere, any other arc a torus (not wettable, MD-4).
- **Placement**: move and rotate gizmos, numeric origin and rotation, and
  **Place on face**, which puts a feature's chosen face onto a picked face
  with opposite normals and a shared plane or surface.

Each evaluated feature is a list of faces. A face has a surface type
(plane, cylinder, sphere, cone, torus) with its exact parameters, boundary
loops, and its liquid side.

### Contact classification

For each liquid or bubble face the generator decides one of:

- **Free**: meshed, tension `sigma_fluid/sigma0` against the ambient, or the
  interface tension against another fluid when coincident with that fluid's
  face (shared, meshed once, belongs to both bodies).
- **Wetted**: coincident with a wall face (same surface within
  `1e-9 * model size`, opposite normals). Omitted. Its boundary edges shared
  with free faces are **contact-line edges** on that wall's constraint.
- **Corner curves**: where two wetted faces of the same body meet along a
  wall-wall corner (a tank floor meeting its side wall), the corner curve is
  wetted along its whole length and does not move. Each wetted face's Stokes
  boundary includes it, so the line integrals of both faces' fields along the
  corner are **constants**: the generator evaluates them once (Gauss-Legendre,
  16 points per segment or arc) and adds the content part to the body's
  `volconst` and the energy parts to the reported energy constant. A wetted
  face bounded only by corner curves (a fully wetted floor) is the special
  case with no contact line at all. `fe/tankex.fe` has exactly this
  structure: contact loops on the floor and on the wall, and a wetted corner
  circle between them.
- **Pinned**: a free face boundary on a pinned edge; the open disk or strip
  it would close contributes constants the same way.

Limits, each reported as an error diagnostic naming the faces:

- A contact line that meets a corner between two wall faces.
- A wetted region on a sphere covering a pole of the chosen integration axis
  that cannot be avoided by axis choice (a wetted cap wider than a hemisphere).
- A wetted face on a torus.
- Overlapping liquids that are neither nested nor coincident (MD-6).

At run time the Results panel warns when a contact-line vertex lies outside
a wall's drawn extent ("the contact line has run off plate X") and when a
free-surface vertex is held by a one-sided wall it does not wet.

## 7. Sketches

- Planes: XY, XZ, YZ with an offset expression, or a picked planar face.
- Entities: point, line, arc (centre-start-end), circle, rectangle (four
  lines with constraints), polyline.
- Constraints: coincident, horizontal, vertical, parallel, perpendicular,
  tangent, equal length/radius, symmetric about a line, fixed, point on
  entity. Dimensions: distance, horizontal/vertical distance, radius,
  diameter, angle, each an expression (MD-2).
- Solver: unknowns are point coordinates and radii. Each constraint adds
  residual rows with analytic Jacobian rows. Levenberg-Marquardt iterates to
  `|r| < 1e-12 * scale` or 100 iterations. Pivoted Householder QR of the
  Jacobian gives its rank. Status: **under-constrained** (free degrees of
  freedom = unknowns - rank, shown with free points highlighted), **fully
  constrained**, or **conflicting** (no convergence, or a row dependent on
  others with nonzero residual; the conflicting constraints are listed).
- Profiles: closed loops found from the solved entities. Self-intersecting
  loops are refused; loops inside loops become holes.

## 8. Wall integrals

All three densities are integrated over the omitted face `S` with the
liquid's outward normal `n` (pointing from the liquid into the wall):

| Integral | Density on `S` |
| --- | --- |
| Wetting energy, per (body, wall) | `T = -(sigma_LV/sigma0) cos(theta)` |
| Content (volume), per wall | `(x . n) / 3` (with `symmetric_content`) |
| Gravity correction, per (body, wall) | `-((g . x)^2 / 2) (g . n)`, times the body's gravity modulus, with `g` the unit gravity direction |

Stokes' theorem turns each into a line integral of a field `w` with
`curl w . n = density` on `S`, integrated along the contact line. The
generator builds `w` exactly:

- **Plane.** Orthonormal in-plane `e_u, e_v` with `e_u x e_v = n`, point
  `x = x0 + u e_u + v e_v`. For a polynomial density `p(u, v)`, take
  `P(u, v) = integral of p du` and `w = P(u, v) e_v`. Then
  `curl w . n = dP/du = p`.
- **Surface of revolution** (cylinder, sphere, cone): axis unit `a` through
  `c0`, orthonormal `e1, e2` normal to `a`; `y = x - c0`,
  `s = a . y`, `rho = sqrt(|y|^2 - s^2)`, `cos phi = (y . e1)/rho`,
  `sin phi = (y . e2)/rho`; the surface is `rho = f(s)` with
  `f = R` (cylinder), `sqrt(R^2 - s^2)` (sphere), `k (s - s0)` (cone).
  The oriented area element is `J(s) ds dphi` with
  `J = +-f sqrt(1 + f'^2)`, the sign fixed by whether `n` points away from
  or toward the axis. Each density becomes a polynomial in `s` with
  coefficients that are trigonometric polynomials in `phi` (on the sphere,
  odd powers of `f` occur only with odd trigonometric degree, so the
  phi-mean stays polynomial in `s`). Split `p J = m(s) + q(s, phi)` into the
  phi-mean `m` and a zero-mean remainder `q`. Then
  `A(s) = integral of m ds`, `B(s, phi) = -(zero-mean integral of q dphi)`,
  and `w = A(s) (a x y)/rho^2 + B(s, phi) a`, which is the 1-form
  `A dphi + B ds`, whose exterior derivative is `(A' - dB/dphi) ds dphi = p J ds dphi`.
- **Sphere axis choice.** `a` is perpendicular to the wetted region's mean
  normal, so both poles (where `w` is singular) lie outside the region.

For `fe/mound.fe`'s case (plane `z = 0`, `n = -k`, wetting density `T`), the
plane rule gives a field equivalent to its `e1: -(WALLT*y)` up to a gradient;
for `fe/tankex.fe`'s cylinder it gives its `wstuff` term. FM1 and FM3 check
both equivalences.

**Orientation.** The generator orients each contact-line edge as the
boundary of the omitted face with normal `n` (right-hand rule) and applies
each instance, or its negated twin (MD-10), relative to the edge as emitted, following the
content rule in doc/constrnt.htm for content and the orientation rule in
doc/quants.htm for named instances.

**Self-check (required).** For every supported (surface, integral, gravity
direction) combination, a unit test builds a static mesh twice: open with
contact-line integrals, and closed with the omitted face triangulated as
real facets carrying the density directly (tension `T`, content facets,
gravity facets). The engine-evaluated totals must agree to `1e-9` relative
for planes and to the triangulation error, decreasing at second order, for
curved walls. A sign error fails at once.

## 9. Generator

`FluidGenerator::generate(design) -> GeneratedStudy` produces:

1. **Scales.** `sigma0` = tension of the first liquid against the ambient.
   `L0` = capillary length `sqrt(sigma0/((rho1 - rho_amb) g))` when gravity
   is on and the result is finite, otherwise the cube root of the total
   liquid volume. Lengths are emitted divided by `L0`, tensions by `sigma0`.
2. **Parameters.** `PARAMETER`s for every contact angle (degrees), tension
   ratio, gravity modulus `bond_<fluid> = (rho - rho_amb) g L0^2 / sigma0`,
   gravity direction components and wall placement offsets the user marked as
   variable. Integrands reference these parameters, so a runtime edit
   through the Parameters panel changes the model.
3. **Mesh.** Each free face is meshed to the target edge length:
   planar faces by earcut plus longest-edge bisection, cylinder and cone faces
   by an `(s, phi)` grid, sphere faces by a subdivided icosahedron or a
   latitude grid for caps. Edges shared between faces (and coincident faces
   between bodies) are sampled once, so the mesh conforms. Contact-line
   vertices and edges get their wall constraint; pinned vertices get their
   boundary.
4. **Declarations.** Per wetted wall face a contact constraint (formula,
   content integrand) and a one-sided guard constraint. One boundary per pinned edge. Named method
   instances: wetting per (body, wall); gravity per body on its facets
   (`facet_vector_integral`, `F = -((g . x)^2/2) g`, modulus `bond_<fluid>`;
   a negated instance for facets oriented against the body, MD-10); gravity corrections per
   (body, wall) on contact-line edges.
5. **Bodies.** Target volume (`V / L0^3`), `volconst` for fixed
   contributions, and `symmetric_content` in the header.
6. **Info quantities.** `info_only` quantities for each wetted area (the
   wetting field with `T = 1`) and each contact-line length (`edge_length` on
   contact edges).
7. **Solve program** (a `ProgramDocument`): refine contact-line edges first
   (as `mound.fe`'s `re`), then `g`, `u` and `V` cycles per refinement level,
   ending with the existing run-to-convergence command; editable in the
   Program dock.
8. **Report procedure** `fluid_report`: prints height and footprint per body,
   measured contact angle per contact edge (`acos(n_f . m)` with `n_f` the
   adjacent free facet's unit normal and `m` the wall normal into the
   liquid), its length-weighted mean, minimum and maximum, and per-wall
   contact-line length and wetted area.

The output is an `Authoring::ModelDocument` plus a `ProgramDocument`, so
Preview (disposable engine), Apply, source maps and diagnostics are the
existing ones. The model validates with `ModelDocument::validate()` before
Preview is offered.

## 10. Design workspace

- The workspace selector gains **Design** beside Explore/Evolve and Author.
- Layout: the **Browser** dock (feature tree with role icons, sketches,
  fluids, design parameters; visibility and suppress toggles; drag to
  reorder), the viewport (the viewport design's renderer, cube, triad, HUD,
  with the GUI-local camera), the **Properties** dock (selected feature's
  dimensions, placement, role, fluid; contact-angle table; diagnostics), and
  a tabbed tool bar: **Sketch, Create, Modify, Fluid, Mesh, Study, Results**.
- Rendering: liquids translucent blue (per-fluid colour), walls grey with
  edges, pinned edges as thick lines, ghosts faint; the mesh preview overlays
  the generated triangles and colours contact-line edges.
- Picking works on the design's own faces and edges (they are GUI-owned
  geometry); gizmos and Place on face use it.
- **Design Undo/Redo** covers every document change and is separate from
  Author Undo and the simulation.
- **Study tab**: Generate (diagnostics and mesh preview), Preview in a
  disposable engine, Apply (explicit reload, as the Author dock does), Solve
  (runs the generated program), Stop.
- **Simulation view**: when the loaded model's provenance matches an open
  design, walls are drawn as display-only ghosts from the design, with any
  variable placement parameter taken from the published parameter values.
  Contact-line edges are highlighted through the viewport design's
  CONSTRAINT edge class.

## 11. Results

The Results dock shows, in display units:

- Per body: volume and its target (published), Laplace pressure
  (published body pressure times `sigma0/L0`), height and footprint radius
  (from `fluid_report`).
- Per wall: wetted area and contact-line length (published info
  quantities), measured contact angle mean/min/max against the input.
- **Force on a planar wall** along its normal into the liquid:
  `F = p A - sigma_LV sum_e sin(theta_e) l_e`, from published pressure and
  area and the reported angles and lengths, in physical units. For curved
  walls, **virtual work**: an explicit action that moves the wall parameter by
  `+-h`, recalculates and restores it, reporting `-dE/dh` and stating that it
  re-projects vertices.
- Bond number per liquid, capillary length, and the scales `sigma0` and `L0`.
  Capillary number is listed as not applicable (static equilibrium).
- **Stability check**: runs the existing eigenvalue action (21at) on the
  converged model and reports the number of negative eigenvalues: 0 is
  stable, otherwise unstable with the count.
- Energy: the engine's total energy and, separately, the generator's
  constant for fixed faces, in physical units.
- Export: CSV of every reported value with units.

`fluid_report` and virtual work are explicit user actions sent through
`Shell::dispatch`; they are never automatic refreshes.

## 12. Templates

The Design workspace starts from an empty design or one of these templates,
each a saved `.evfd` with editable dimensions:

1. Sessile drop on a plate.
2. Pendant drop under a plate.
3. Drop on an inclined plate.
4. Drop on a sphere.
5. Liquid bridge between parallel plates.
6. Liquid bridge between a rod end and a plate.
7. Liquid bridge between two spheres.
8. Solder column between pinned rings (the `column.fe` problem).
9. Liquid ring in a cylindrical tank (the `tankex.fe` problem, a revolved profile; needs FM5).
10. Two-layer liquid in a box tank.
11. Gas bubble in a liquid drop.
12. Double bubble (two gas bodies sharing a film).

## 13. Verification

Gate policy as [D-142](../../gui/DECISIONS.md) (lighter gates): each phase adds
one real-window route and runs the full regression batch, with a summary in
`planning/fluid/validation/FMn.txt`. Pure logic is covered by the new
`evolver-gui-unit` Qt Test executable, registered with CTest.

| Gate | Expected result |
| --- | --- |
| Integral self-check (FM1 planes, FM3 curved) | Section 8 agreement for every supported combination. |
| Sessile drop, no gravity, theta = 60 and 90 degrees, V = 1 | Spherical cap: `R = (3V/(pi(2 - 3c + c^3)))^(1/3)` with `c = cos theta`, height `R(1 - c)`, footprint radius `R sin theta`, energy `2 pi R^2 (1 - c) - c pi R^2 sin^2 theta`, pressure `2/R`. Within 0.5 percent after three refinements. |
| Drop with gravity | Generated mound design and `fe/mound.fe` at the same angle, volume and gravity agree in energy within 0.5 percent after the same refinements. |
| Inclined and pendant drops | Force balance: the normal force on the plate from Results equals the component of the liquid weight along the plate normal within 1 percent. |
| Bridge between plates, theta = 90, no gravity | Cylinder: pressure `1/r` (dimensionless); plate force of magnitude `pi sigma r`, pulling the plate toward the liquid (negative in the section 11 convention). Stability: stable at length `0.8 pi r`, unstable at `1.2 pi r` (free contact lines; limit `pi r`). |
| Pinned-ring column | Generated design and `fe/column.fe` agree in energy within 0.5 percent. |
| Tank meniscus (FM4), no gravity, cylindrical tank radius `a`, side-wall angle `theta`, floor fully wetted | The free surface is a spherical cap of radius `a/cos(theta)`; contact-line height `H = (V + V_cap)/(pi a^2)` with sagitta `h = (a/cos theta)(1 - sin theta)` and `V_cap = pi h (3a^2 + h^2)/6` (concave case); pressure `-2 cos(theta)/a`; energy `pi(a^2 + h^2) - cos(theta) 2 pi a H` plus the floor constant. Within 0.5 percent. |
| Tank ring (FM7 template 9) | Generated revolved-ring design and `fe/tankex.fe` at the same parameters agree in converged energy within 0.5 percent (excluding constants), with `CONVEX` gap energy enabled as in `tankex.fe`. |
| Bubble in drop, no gravity | Concentric spheres: outer pressure `2 sigma_LV/R_o`, bubble pressure that plus `2 sigma_12/R_b`, within 1 percent. |
| Double bubble, equal tensions | Films meet at 120 degrees within 1 degree; `1/R_3 = 1/R_1 - 1/R_2` within 1 percent. |
| CLI replay | Every template's generated `.fe` and program run in the plain CLI with the same energy as the GUI engine to 1e-12 relative. |

Tolerances are fixed by these first runs; widening one requires a recorded
reason in the phase summary.

## 14. Phases

| Phase | Deliverable | Depends on |
| --- | --- | --- |
| FM1 Core | `FluidDesign` document and `.evfd` I/O; units and fluid library; design parameters; primitives; plane wall fields; mesher for planar and spherical faces; generator for one liquid on planar walls; `evolver-gui-unit` target; sessile-drop and mound gates. | none (parallel with VP1) |
| FM2 Design workspace | Design mode, Browser, Properties, GUI-local camera, design rendering, picking, gizmos, Place on face, Design Undo/Redo. | VP1, VP2, FM1 |
| FM3 Walls and physics | Revolution-surface fields (cylinder, sphere, cone), pinned edges, gravity in any direction, one-sided walls, solve program, Preview/Apply/Solve, ghost walls; drop, incline, pendant, bridge and column gates. | FM2, VP3 |
| FM4 Containers and multiple fluids | Tanks, fill level, baffles, corner curves, multiple bodies, coincident-face interfaces, interface tensions, bubbles and ideal gas; tank meniscus, bubble and double-bubble gates. | FM3 |
| FM5 Sketches | Sketch planes and entities, constraints and dimensions, solver and status, profiles, extrude and revolve features. | FM2 |
| FM6 Results | `fluid_report`, Results dock, forces, virtual work, Bond number, stability check, CSV export. | FM3 |
| FM7 Templates and release | The 12 templates (tank ring gate), user guide fluids chapter, licences, full matrix and package. | FM4-FM6, VP7 |

## 15. Risks

- **Integral signs.** Mitigated by the required self-check before any
  physics gate.
- **Corner contact lines** are refused in v1, which excludes some container
  problems; the diagnostic says so.
- **Mesh quality on curved walls**: straight edges cut across curved walls.
  One-sided walls and refinement on contact lines limit it; `CONVEX` gap
  energy (doc/constrnt.htm) is offered as an option for cylinders.
- **Stability check cost** on large meshes; the check runs only on request.
- **Fluid library accuracy**; values are cited and editable.
