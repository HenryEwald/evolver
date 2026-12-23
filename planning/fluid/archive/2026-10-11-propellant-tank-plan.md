# Propellant Tanks in the Design Workspace (PT1-PT4): Design and Implementation Plan

> **Current next work, 2026-10-16:** Phase A is **accepted by user decision**
> ([D-205](../../gui/DECISIONS.md)): `fe/vanetank-zero-thickness.fe` (V25c) with
> the ring W4 and open seeds W1–W3 is the hand reference. Results, unresolved
> fills and receipts: [V25 results](../validation/PT2-ring-phaseA-V25-results.md).
> Zero-thickness axial vanes with sector locks and seam seeds supersede PT-4/PT-6
> for vanes through the axis ([D-206](../../gui/DECISIONS.md)). Next: choose the
> Design-tool workflow for building this model (sketched starting body,
> sketched constraints), then the handoff's Phase C (generator and GUI), Phase D
> (Task 11, regenerated) and Tasks 15–17. Vertical is model z. The V16–V24
> histories ([V16/V17](../validation/PT2-ring-phaseA.md),
> [V18–V24](../validation/PT2-ring-phaseA-V18-followup.md)) stay FAIL as history.
> `fe/vanetank.fe` is not the reference for the vanes until Phase C replaces it.

> Status: Tasks 1-10 implemented; P11 INCOMPLETE and deferred; P12-P14 controls
> implemented by explicit user continuation (D-200/D-201). Task numbers start at 1 and are
> independent of the R-series plans. Extract a task with
> `scripts/sdd/task-brief.sh N planning/fluid/archive/2026-10-11-propellant-tank-plan.md .sdd/tank`
> (or `task-brief.ps1 -Task N -Plan ...`). The reference model for every
> physics gate is the hand-written [`fe/vanetank.fe`](../../../fe/vanetank.fe).

> **Geometry correction, 2026-10-14 (D-198).** The homework vanes meet on
> the tank axis (an X seen from above): in the cylinder each vane is a strip
> from the axis out to r = 0.15, not a strip at the wall. The outline below
> (Tasks 5, 6 and 15), `fe/vanetank.fe` before 2026-10-14 and every P11
> result before that date used the wall strip. The outline, Task 6 values,
> Task 11 seed note and Task 15 template are corrected here. D-199 adds
> matching box/ring generator seeds and tests; fresh gates remain required. Restart brief:
> [`validation/PT2-geometry-restart.md`](../validation/PT2-geometry-restart.md).

**Goal:** A user builds and solves a microgravity propellant-tank problem
entirely in the Design workspace. The motivating case is AAE518 Fall 2026
Homework 3: a closed, dimensionless tank (radius 1, cylinder length 1.2,
2:1 elliptic domes), four thin vanes, a zero-contact-angle liquid, and a
gas bubble whose volume follows the fill fraction. The user wants the
liquid centre of mass, or its range, for fills from 20% to 80%, at Bond
number 0 and at 0.3 with acceleration along y. Results come as a table,
a plot and a CSV file.

**Why it cannot be done today** (checked 2026-10-11 against `main` 32f842b9):

1. A contact angle of 0 is refused: `gui/fluid/generator.cpp` (about line
   191) rejects angles that are not strictly between 0 and 180 degrees. A
   zero-angle bubble does not need contact lines at all.
2. Guards are emitted only on faces the body wets (`generator.cpp` about
   lines 329-339). A bubble placed inside a tank gets no containment and
   passes through the wall.
3. Walls are modelled as infinite surfaces (design section 5, Roles).
   There is no closed-container level set, so an infinite dome ellipsoid
   would cut through the cylinder region.
4. Nothing models a finite thin plate that bodies stay outside of, such as
   a vane or baffle. An infinite plane guard would split the tank.
5. Sketches have no ellipse, and no primitive is a closed tank with domed
   ends.
6. Units are SI with derived scales: σ0 comes from the fluids and L0 is the
   capillary length. The homework is dimensionless, with length unit RD and
   a given Bond number.
7. Results report heights, angles and areas but no centroid. Nothing
   computes the liquid as the complement of the bubbles in the container.
8. There is no parameter sweep with continuation, no set of starting
   positions, and no result-versus-parameter plot. Only the solver energy
   history is plotted.

**Lesson from `fe/vanetank.fe` (2026-10-11).** One-sided constraints act
on vertices only. A facet can span a thin plate without any vertex
violating the constraint, and energy minimization exploits this: a growing
bubble's mesh slices through vanes, with edge crossings up to 0.37 deep on
a 3072-facet mesh. The plate model is safe only when every edge near a
plate is shorter than the plate thickness (PT-6). The generated program
must refine near obstacles and check for crossings.

**Lessons from the corrected geometry (2026-10-14).** The seed bubble must
lie clear of every plate and off every plate's mid-plane; a centred seed is
pierced by the axial vanes, and a seed symmetric about a vane plane puts
refined vertices exactly on it. A vertex exactly on a mid-plane inside the
plate region cannot be projected out of a `sqrt` distance (zero derivative
at 0), so the hand file uses `abs` inside the region (compare D-194). Vertex
averaging (`V`) across a plate creates such vertices, so `gomesh` omits it.
A bubble centred on the axis is threaded by the vanes and so is a torus,
a different topology from a sphere seed. The user requires BOTH starts
for Part B/C (D-199); the ring's stalled results remain unaccepted (see the
restart brief).

## Decisions (record as D-180 to D-188 in `planning/gui/DECISIONS.md`, Task 1)

| ID | Decision |
| --- | --- |
| PT-1 | **Film-separated bodies.** A contact angle of exactly 0 between a body and a wall means a liquid film always separates them. That pair has no contact line, wetting instance, wall content or gravity correction. The body is closed and fully meshed, and the wall acts on it only through a one-sided constraint. Angles strictly between 0 and 180 keep the MD-1 contact-line method. 180 stays refused. |
| PT-2 | **Containment constraints.** A closed container (a Domed tank, or a closed full revolve whose profile is single-valued in s) emits one NONNEGATIVE level set `f = (r2(s) - rho^2)/R^2 >= 0`. Here `r2 = rho^2` is a piecewise polynomial in the axial coordinate s, so f is exact for cylinders, cones, spheres and ellipsoids. Flat ends add `minimum(f, 2(s - s_end)/R)`. Each body inside the container gets the constraint, whether or not it wets the container. |
| PT-3 | **Domed tank primitive.** New `FeatureKind::DomedTank` with dims `radius`, `length` (cylinder), `low_aspect`, `high_aspect` (dome height / radius; 0 = flat, 0.5 = 2:1 ellipse, 1 = hemisphere) and `wall` (thickness, drawing only). The origin is the centre of the cylinder and the axis is local z. Faces: cylinder side; each end is a Plane disk (aspect 0), a Sphere (aspect 1) or a Revolved face with an exact ellipse profile. |
| PT-4 | **Plate obstacle role.** New `Role::Obstacle` on a planar feature (a Plate primitive or a Sketch profile, closed and simple). It emits a NONNEGATIVE constraint `distance(x, region) - halfThickness >= 0`. The region is a union of convex pieces (PT-5), and the distance is exact to each piece's half-planes, with rounded free edges. `copies` and `copy_axis` repeat the plate about an axis. Every vertex of every non-wall body gets every obstacle constraint. A body never wets an obstacle. |
| PT-5 | **Convex pieces.** A non-convex plate outline is triangulated with the vendored earcut and merged by Hertel-Mehlhorn into convex pieces. The distance to the union is the minimum over the pieces. |
| PT-6 | **Leak-proof thin plates.** The default `half_thickness` is 0.02 of the design's length scale. Before every solve step the generated program refines edges near an obstacle that are longer than 1.8 x half-thickness (`fluid_obstacle_refine`). An edge that crosses a plate within half-thickness of a free edge is refined, so its midpoint is projected onto the rounded edge and the surface wraps around it. An edge that crosses deeper is never refined, because halving it cannot remove the crossing. Gravity or Bond number is ramped in 10 steps after meshing (`fluid_set_bond`), never applied to the coarse starting mesh: in `fe/vanetank.fe` a bubble pushed at Bo 0.3 during the first refinements straddled a vane at once. `fluid_obstacle_check` counts edges that cross any plate deeper than half_thickness and prints them, and Results shows the count as an error. A facet budget (default 40000) stops refinement with a warning. |
| PT-7 | **Dimensionless designs.** `Units.system` is `si` (default, unchanged) or `dimensionless`. Dimensionless designs take lengths, tensions and densities as pure numbers, with σ0 = 1 and L0 = `Units.lengthScale` (default "1"). Gravity is given as a Bond number: `bond_<fluid> = Bo * (rho_f - rho_ambient)/rho_ref`, where rho_ref is the largest fluid density. A gas bubble in a liquid ambient gets `bond = -Bo`. Gravity direction keeps its meaning (the direction the liquid settles), so a tank accelerating toward +y has gravity direction -y. |
| PT-8 | **Centroids and complements.** Each body with unshared facets gets three info_only quantities `moment_<body>_x/y/z` (`facet_vector_integral`, `x^2/2` etc.). Results shows each body's centroid. For a body inside a closed container, Results also shows "Liquid in <container>": volume `V_c - sum V_bodies` and centroid `(M_c - sum M_bodies)/V_liquid`. The GUI computes `V_c` and `M_c` exactly from the container geometry. Obstacle volume is ignored and said so. |
| PT-4/PT-6 note (2026-10-16) | For an obstacle whose plane contains the copy axis (a radial vane), D-206 replaces PT-4's plate distance and PT-6's refine/check with zero-thickness vanes: per-sector locks, window constraints on seam elements and a seam seed (D-205 reference). PT-4 and PT-6 above stay in force for every other obstacle. |
| PT-9 | **Sweeps.** Study › Sweep generates procedures into the Program (no engine change). It steps a body's target volume by liquid fill fraction, or any runtime parameter, from a start to an end value. Each step moves in 10 sub-steps with continuation from the previous equilibrium. For each optional starting push (a temporary Bond number along a direction) it relaxes to a tolerance, runs the obstacle check and prints one `FLUID_SWEEP` line. The GUI parses those lines into a table, a plot (one series per push, plus a min-max band per value) and CSV. |

## Architecture

New pure-logic units in `gui/fluid/`, each unit-tested without widgets:

- `containment.h/.cpp`: PT-2 level sets: `domedTank`, `containmentValue` and `containmentFormula`.
- `convexpieces.h/.cpp`: PT-5 convex decomposition.
- `obstacle.h/.cpp`: PT-4/PT-6 plate distance and its text, rotated copies, crossing depth, and the Evolver functions for the check.
- `tankvolume.h/.cpp`: PT-8 exact container volume and first moment.
- `sweep.h/.cpp`: PT-9 procedure text and the `FLUID_SWEEP` parser.
- `freebody.h/.cpp`: the PT-1 generation path, called from `generateOne`. It keeps `generator.cpp` from growing past its 911 lines.

Thin widgets: Domed tank and Obstacle in Create and Properties, the
dimensionless units and Bond rows in Fluid setup, the Sweep command dialog,
`sweeppanel.cpp` (table, plot, CSV) in the Results dock, and the obstacle
drawing in `designscene.cpp`. Every document change goes through
`Shell::applyDesignEdit`. The engine stays the numerical authority, with
no change under `src/`, to the bridge or to protocol v1.

## How this plan is executed

- One task at a time, in order. Each task names what it reads, its rules,
  the interfaces it produces, its behaviour, tests, commands and commit.
  Tiers: **A** means complete code is given (transcribe it), **B** means
  integration, **C** means judgment (Codex high or Claude Opus).
- Per task: run only that task's unit suites and build `evolver-gui-unit`
  (and `evolver-gui` when GUI files change). Physics tasks also run the CLI.
- Per phase: run only the new or changed routes plus one visual route with
  full-window captures at factors 1/1.5/2. Then **stop** for the user's
  screenshot approval (checkpoints after Tasks 11 and 16).
- Once, at the end (Task 17): the full regression batch, `24-numerical.py`,
  coverage and the package.
- Ledger: `.sdd/tank/progress.md`, in the same format as the R-series ledger:
  one line per event, never committed.

## Global Constraints

- Pinned kit for gate evidence: Qt 6.8.3 `win64_mingw` with MinGW-w64 GCC
  13.1.0 in `build-21-gui`; engine and CLI built with TDM-GCC 10.3 in
  `build-native`. Never use an offscreen or minimal Qt platform for a gate,
  and keep route windows off the desktop.
- No change under `src/`, to the bridge, or to protocol v1.
- Document compatibility: a new `FluidDesign` or `Feature` JSON key is
  written only when it differs from its default, so existing designs,
  templates and `.fe` design blocks serialize byte for byte as before.
  `format_version` stays 1.
- Every new ribbon button or menu operation is an `ActionSpec` in
  `gui/actions.cpp` with a `coverageRow`, sends through `Shell::dispatch`,
  and uses an `ev-*` icon.
- Every Design change goes through `Shell::applyDesignEdit(after, what)`.
  A command dialog commits exactly one Design Undo entry, and preview never
  changes `Shell::design`.
- New code: one statement per line, no new file over about 600 lines, and
  no new third-party dependency (earcut is already vendored).
- Engine text: an identifier is at most 31 characters (`identifier()` in
  `generator.cpp`), and a method name under 40. Evolver identifiers are
  case-insensitive, so a function may not share a name with a parameter (for
  example `vdepth` and `VDEPTH` collide). Single-letter names are reserved.
  A `}` followed by another statement inside a procedure needs a `;`.
  `#define` macros do not reach the command section, so use parameters
  there.
- A model with obstacles sets `constraint_tolerance 1e-8` in its header:
  the plate distance is a minimum of smooth pieces, and the projection at a
  crease settles near 1e-9, which floods the 1e-12 default with
  "doesn't converge" warnings (seen in `fe/vanetank.fe`).
- The initial body must start clear of every obstacle. A start that
  overlaps a plate can never be untangled, because a crossing edge is
  never refined (PT-6). Task 7's feasibility check enforces this.
- At most 20 global constraints per model (MAXCONPER is 23 in
  `src/skeleton.h`). The generator refuses more, with a diagnostic.
- Physics: a family is accepted only against a known solution or
  `fe/vanetank.fe` in the real CLI. The tolerance is fixed at the first run,
  and widening it needs a recorded reason.

## Review Focus

1. **Containment exactness.** f is continuous across piece joins, zero on
   the wall, and equal to the hand formula in `fe/vanetank.fe`. Tests: Task 3.
2. **Obstacle distance.** Exact for convex pieces and rounded free edges;
   the text and the C++ value agree; copies are rotated correctly. Tests:
   Tasks 5-6.
3. **Leak control.** The emitted refine never refines a crossing edge, the
   check counts crossings, and the gate runs report 0. Tests: Tasks 10-11.
4. **Signs.** A bubble moves toward the acceleration, and the liquid
   centroid moves against it. Bond sign per PT-7. Tests: Task 11.
5. **Compatibility.** Old designs and templates round-trip byte for byte.
   Tests: Task 2.

## Task index

| Task | Phase | Title | Tier | Depends on |
| --- | --- | --- | --- | --- |
| 1 | PT1 | Record decisions, link the plan | A | - |
| 2 | PT1 | Document model: DomedTank, Obstacle, dimensionless units, Bond, sweep settings | B | 1 |
| 3 | PT1 | Containment level sets | A | 2 |
| 4 | PT1 | Domed tank geometry and exact volume/moment | B | 3 |
| 5 | PT1 | Convex pieces | A | 1 |
| 6 | PT1 | Plate obstacle distance, text, copies, crossing depth | A | 5 |
| 7 | PT2 | Film-separated generation: containment and obstacles | C | 4, 6 |
| 8 | PT2 | Dimensionless scales and Bond input | B | 7 |
| 9 | PT2 | Centroid quantities and the liquid complement | B | 7 |
| 10 | PT2 | Sweep, refine and check procedures; FLUID_SWEEP parser | B | 7, 9 |
| 11 | PT2 | CLI physics gates (checkpoint PT2) | C | 8, 10 |
| 12 | PT3 | Create Domed tank and Obstacle; Properties; drawing | C | 11 |
| 13 | PT3 | Fluid setup: dimensionless units, Bond, zero angle | B | 12 |
| 14 | PT3 | Study › Sweep dialog, Results sweep table, plot, CSV | C | 13 |
| 15 | PT3 | Template 15 "Propellant tank with vanes", user guide | B | 14 |
| 16 | PT3 | Route `--verify-fluid-tank`, captures (checkpoint PT3) | C | 15 |
| 17 | PT4 | Final batch, numerics, coverage, package, STATUS | B | 16 |

---

### Task 1: [PT1] Record decisions, link the plan

Tier A.

**Read:** this plan's Decisions table; `planning/gui/DECISIONS.md` (the
last 40 lines, for format and the last number, D-179); `planning/gui/STATUS.md`
(whole, 85 lines).

**Do:**
- Append D-180 to D-188 to `planning/gui/DECISIONS.md`, one per PT-1 to
  PT-9, in the file's existing format. Each entry gets title, date
  2026-10-11, context (one sentence citing this plan), decision text copied
  from the table, and consequences: PT-1 and PT-4 change what the generator
  emits, PT-7 adds a units system, PT-9 adds a Program section.
- In `STATUS.md`, add a "Next plan" paragraph linking this file and
  `fe/vanetank.fe`, and state that Task 2 is next.

**Tests:** none (docs). **Commit:** `Record propellant-tank decisions D-180 to D-188`

### Task 2: [PT1] Document model

Tier B.

**Read:** `gui/fluid/fluiddesign.h` (whole); `gui/fluid/fluiddesign.cpp`
(the `kinds` list at line 9 and the JSON writer and reader for `Feature`,
`Units`, `Gravity` and `StudySettings`); `gui/tests/test_fluiddesign.cpp`
(round-trip tests).

**Interfaces (add exactly):**

```cpp
enum class Role { Liquid, Gas, Wall, PinnedEdge, Ghost, Film, BoundaryCurve, Constraint, Obstacle };   // Obstacle appended
enum class FeatureKind { Box, Cylinder, Sphere, SphericalCap, Plate, Rod, Ring, CylinderTank, BoxTank, Extrude, Revolve, DomedTank };   // DomedTank appended
struct Units { QString length = "mm", tension = "mN/m", density = "kg/m^3", pressure = "Pa", force = "uN";
               QString system = "si";          // si | dimensionless (PT-7)
               QString lengthScale = "1"; };    // dimensionless only: L0 expression
struct Gravity { bool enabled = true; QString magnitude = "9.80665"; Vec3Expr direction{"0", "0", "-1"};
                 QString bond; };              // PT-7: non-empty in dimensionless designs = Bond number expression
struct SweepSettings { Id body; QString variable = "fill"; QString from = "0.8", to = "0.2", step = "0.05";
                       QVector<Vec3Expr> pushes; QString pushBond = "1"; int maxIterations = 600; QString tolerance = "1e-7"; };
// FluidDesign gains: SweepSettings sweep;
```

Feature dims used by the new kinds and roles, as strings: DomedTank uses
`radius`, `length`, `low_aspect`, `high_aspect` and `wall`. Obstacle uses
`half_thickness` (default "0.02*L" in dimensionless designs, "0.5" mm in SI),
`copies` (default "1"), and `copy_axis_point`/`copy_axis_dir` as "x,y,z"
expression triples (defaults "0,0,0" and "0,0,1").

**Rules:** JSON key names are `"domed_tank"` (kind), `"obstacle"` (role),
`units.system`, `units.length_scale`, `gravity.bond` and `sweep`. Write each
one only when it differs from its default. The reader accepts documents
without them. `fromJson` refuses an unknown `units.system`.

**Tests (`test_fluiddesign.cpp`):**
- Every template in `gui/fluid/templates/` round-trips byte for byte.
- A design with every new key round-trips.
- An unknown units system is refused with an error naming it.
- `FluidDesign::empty()` serializes unchanged (compare with the pre-change
  bytes in a fixture string).

**Commit:** `Add domed tank, obstacle, dimensionless units and sweep settings to the design document`

### Task 3: [PT1] Containment level sets

Tier A.

**Read:** `gui/fluid/wallfields.h` (Vec3, line 5) and `gui/fluid/vecmath.h`
(whole); `fe/vanetank.fe` (constraint 1 and `tankf`).

**Files:** create `gui/fluid/containment.h`, `gui/fluid/containment.cpp` and
`gui/tests/test_containment.cpp`. Add both sources to `evolver-gui` and
`evolver-gui-unit` in `gui/CMakeLists.txt`, next to `paramwall.cpp`.

```cpp
// containment.h
#pragma once
#include "vecmath.h"
#include <QString>
#include <QVector>
namespace Fluid {
// PT-2: the inside of a closed wall of revolution as one NONNEGATIVE level
// set f = (r2(s) - rho^2)/R^2, with r2 = rho(s)^2 a polynomial per piece
// (exact for cylinders, cones, spheres and ellipsoids) and flat ends as
// planes. Positive inside, zero on the wall.
struct ContainPiece { double sFrom = 0, sTo = 0; QVector<double> r2; };   // r2(s) = sum r2[k] s^k
struct Containment {
    Vec3 c0, axis{0, 0, 1};          // model units; axis is a unit vector
    double R = 1;                    // normalising radius
    QVector<ContainPiece> pieces;    // contiguous, increasing s
    bool flatLow = false, flatHigh = false;
};
Containment domedTank(Vec3 c0, Vec3 axis, double radius, double length, double lowAspect, double highAspect);
double containmentValue(const Containment &, Vec3 x);
QString containmentFormula(const Containment &);   // "<f> = 0"
}
```

```cpp
// containment.cpp
#include "containment.h"
#include <algorithm>
#include <cmath>
namespace Fluid {
namespace {
QString num(double v)
{
    return QString::number(v, 'g', 17);
}
double polyValue(const QVector<double> &c, double s)
{
    double value = 0;
    for (int k = c.size() - 1; k >= 0; --k)
        value = value * s + c[k];
    return value;
}
QString polyText(const QVector<double> &c, const QString &s)
{
    QString text = "(" + num(c.last()) + ")";
    for (int k = c.size() - 2; k >= 0; --k)
        text = "(" + text + "*" + s + "+(" + num(c[k]) + "))";
    return text;
}
int pieceAt(const Containment &c, double s)
{
    int i = 0;
    while (i + 1 < c.pieces.size() && s > c.pieces[i + 1].sFrom)
        ++i;
    return i;
}
QVector<double> dome(double R, double h, double join)
{
    // R^2 (1 - ((s - join)/h)^2) with join = sign*half
    return {R * R * (1 - join * join / (h * h)), R * R * 2 * join / (h * h), -R * R / (h * h)};
}
}
Containment domedTank(Vec3 c0, Vec3 axis, double R, double L, double lowAspect, double highAspect)
{
    Containment c;
    c.c0 = c0;
    c.axis = unit(axis);
    c.R = R;
    const double half = L / 2;
    const double hl = lowAspect * R;
    const double hh = highAspect * R;
    if (hl > 0)
        c.pieces.append({-half - hl, -half, dome(R, hl, -half)});
    else
        c.flatLow = true;
    c.pieces.append({-half, half, {R * R}});
    if (hh > 0)
        c.pieces.append({half, half + hh, dome(R, hh, half)});
    else
        c.flatHigh = true;
    return c;
}
double containmentValue(const Containment &c, Vec3 x)
{
    const Vec3 y = x - c.c0;
    const double s = dot(y, c.axis);
    const double rho2 = dot(y, y) - s * s;
    double f = (polyValue(c.pieces[pieceAt(c, s)].r2, s) - rho2) / (c.R * c.R);
    if (c.flatLow)
        f = std::min(f, 2 * (s - c.pieces.first().sFrom) / c.R);
    if (c.flatHigh)
        f = std::min(f, 2 * (c.pieces.last().sTo - s) / c.R);
    return f;
}
QString containmentFormula(const Containment &c)
{
    const QString dx = "(x-(" + num(c.c0.x) + "))";
    const QString dy = "(y-(" + num(c.c0.y) + "))";
    const QString dz = "(z-(" + num(c.c0.z) + "))";
    const QString s = "(" + num(c.axis.x) + "*" + dx + "+" + num(c.axis.y) + "*" + dy + "+" + num(c.axis.z) + "*" + dz + ")";
    const QString rho2 = "(" + dx + "^2+" + dy + "^2+" + dz + "^2-" + s + "^2)";
    auto piece = [&](int i) {
        return "((" + polyText(c.pieces[i].r2, s) + "-" + rho2 + ")/(" + num(c.R * c.R) + "))";
    };
    QString f = piece(0);
    for (int i = 1; i < c.pieces.size(); ++i)
        f = "((" + s + " > (" + num(c.pieces[i].sFrom) + ")) ? " + piece(i) + " : " + f + ")";
    if (c.flatLow)
        f = "minimum(" + f + ",2*(" + s + "-(" + num(c.pieces.first().sFrom) + "))/(" + num(c.R) + "))";
    if (c.flatHigh)
        f = "minimum(" + f + ",2*((" + num(c.pieces.last().sTo) + ")-" + s + ")/(" + num(c.R) + "))";
    return f + " = 0";
}
}
```

Check `dome()`: for the low dome, join = -half gives
`R^2(1 - (s + half)^2/h^2)`, with coefficients `R^2(1 - half^2/h^2)`,
`-2 R^2 half/h^2` and `-R^2/h^2`. The middle term is `2 R^2 join/h^2`, which
is correct for both signs.

**Tests (`test_containment.cpp`, suite `fluidContainment`):** use
`T = domedTank({0,0,0},{0,0,1},1,1.2,0.5,0.5)`.
- Values: origin 1; (1,0,0) 0; (0,0,1.1) 0; (0,0,-1.1) 0; (0,0,0.85) 0.75;
  (0.9,0,0.6) 0.19. Each within 1e-14.
- Continuity: at s = ±0.6 ± 1e-12 the values differ by less than 1e-10.
- Outside: (0,0,1.2) < 0 and (1.01,0,0) < 0.
- Equality with the hand formula of `fe/vanetank.fe` (`tankf`) on a 9x9x9
  grid over [-1.2,1.2]^3, within 1e-13.
- Flat: `domedTank(0, z, 1, 1.2, 0, 0)` gives 0 at (0,0,0.6) and -0.2 at
  (0,0,0.7). Its text contains `minimum(` twice.
- Rotated: `domedTank({1,2,3},{1,0,0},2,1,1,0.5)` gives 0 at
  (1+0.5+2, 2, 3), the hemisphere apex.
- The text ends with " = 0" and contains no "nan" or "inf".

**Commit:** `Add exact containment level sets for closed walls of revolution`

### Task 4: [PT1] Domed tank geometry and exact volume/moment

Tier B.

**Read:** `gui/fluid/geometry.cpp` (lines 1-30 `tankFill`, and the switch
cases `CylinderTank` (about line 90), `Sphere` and `Revolve`, for how a
Revolved face with a `RevolvedProfile` is built); `gui/fluid/revolvedprofile.h`
(whole); `gui/fluid/profiles.h` (`ProfileSegment`); `gui/fluid/designcommandmodel.cpp`
(lines 40-80, `featureKind` and `dimSpecs`).

**Files:** modify `geometry.cpp`; create `gui/fluid/tankvolume.h/.cpp` and
`gui/tests/test_tankvolume.cpp`.

**Behaviour:**
- `evaluate()` handles `FeatureKind::DomedTank` with the PT-3 faces. Use
  inward walls: the liquid side is the inside, with `outwardAway` matching
  CylinderTank's inner side face. Index the faces as 0 low end, 1 cylinder,
  2 high end.
  - Aspect 0 gives a Plane disk.
  - Aspect 1 gives a Sphere centred at the join, with its loop at the join
    circle.
  - Any other aspect gives a Revolved face. Its profile is a
    `ProfileSegment` chain sampling the exact ellipse
    `rho = R sqrt(1 - ((s - join)/h)^2)` with 64 segments (as R4 splines are
    sampled). The analytic data travel in `Feature.dims`, so containment
    stays exact.
- `Solid.volume` is the inner volume
  `pi R^2 L + (2/3) pi R^2 (hl + hh)`.
- `tankFill` accepts DomedTank: the fill becomes a Gas or Liquid body with
  the inner volume times the fraction, as a sphere or cylinder that fits.
  Refuse with "fill shape does not fit the domed tank" if a sphere of that
  volume does not fit.

```cpp
// tankvolume.h
#pragma once
#include "fluiddesign.h"
#include "vecmath.h"
#include <optional>
namespace Fluid {
// PT-8: exact inner volume and first moment of a closed container, in
// model units, in the feature's placed frame. Obstacles are not subtracted.
struct ContainerMoments { double volume = 0; Vec3 moment; };   // moment = integral of x dV
std::optional<ContainerMoments> domedTankMoments(double R, double L, double lowAspect, double highAspect,
                                                  Vec3 c0, Vec3 axis);
}
```

```cpp
// tankvolume.cpp
#include "tankvolume.h"
#include <cmath>
namespace Fluid {
std::optional<ContainerMoments> domedTankMoments(double R, double L, double la, double ha, Vec3 c0, Vec3 axis)
{
    if (!(R > 0) || !(L >= 0) || la < 0 || ha < 0)
        return std::nullopt;
    const double half = L / 2;
    const double hl = la * R;
    const double hh = ha * R;
    const double vc = M_PI * R * R * L;
    const double vl = 2.0 / 3.0 * M_PI * R * R * hl;
    const double vh = 2.0 / 3.0 * M_PI * R * R * hh;
    // half-ellipsoid centroid: 3h/8 from its base
    const double axial = vh * (half + 3 * hh / 8) - vl * (half + 3 * hl / 8);
    ContainerMoments m;
    m.volume = vc + vl + vh;
    m.moment = c0 * m.volume + unit(axis) * axial;
    return m;
}
}
```

**Tests:**
- `test_tankvolume`: R=1, L=1.2, aspects 0.5/0.5 at the origin give volume
  `1.8666666666666667*pi` and moment 0, within 1e-14. Aspects 0.5/0 give
  axial moment `-(2/3)pi*0.5*(0.6+3*0.5/8)` = -0.82467...
- `test_geometry`: a DomedTank evaluates to 3 faces with the types above,
  and the volume matches the formula.
- `test_designcommandmodel`: the Create list contains "Domed tank" with
  dims radius 1, length 1.2, low_aspect 0.5, high_aspect 0.5, wall 0.05.

**Commit:** `Domed tank primitive with exact ends, volume and moment`

### Task 5: [PT1] Convex pieces

Tier A.

**Read:** `gui/fluid/mesher.cpp` lines 1-10 and 90-100 (earcut include and
call); `gui/fluid/vendor/earcut.hpp` (the `mapbox::earcut<N>` signature only).

**Files:** create `gui/fluid/convexpieces.h/.cpp` and
`gui/tests/test_convexpieces.cpp`, and add them to CMake.

```cpp
// convexpieces.h
#pragma once
#include <QPointF>
#include <QString>
#include <QVector>
namespace Fluid {
// PT-5: a simple polygon (no holes, either orientation, at least three
// corners) as convex pieces with counter-clockwise corners. Earcut
// triangles are merged across shared diagonals while the union stays
// convex (Hertel-Mehlhorn). Empty result and *error on refusal.
QVector<QVector<QPointF>> convexPieces(const QVector<QPointF> &polygon, QString *error);
}
```

```cpp
// convexpieces.cpp
#include "convexpieces.h"
#include "vendor/earcut.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <vector>
namespace Fluid {
namespace {
double cross(QPointF o, QPointF a, QPointF b)
{
    return (a.x() - o.x()) * (b.y() - o.y()) - (a.y() - o.y()) * (b.x() - o.x());
}
bool properCross(QPointF a, QPointF b, QPointF c, QPointF d)
{
    const double d1 = cross(a, b, c);
    const double d2 = cross(a, b, d);
    const double d3 = cross(c, d, a);
    const double d4 = cross(c, d, b);
    if (d1 == 0 || d2 == 0 || d3 == 0 || d4 == 0)
        return false;
    return ((d1 > 0) != (d2 > 0)) && ((d3 > 0) != (d4 > 0));
}
bool isConvex(const QVector<int> &loop, const QVector<QPointF> &p, double tolerance)
{
    const int n = loop.size();
    for (int i = 0; i < n; ++i) {
        if (cross(p[loop[i]], p[loop[(i + 1) % n]], p[loop[(i + 2) % n]]) < -tolerance)
            return false;
    }
    return true;
}
// a has edge u->v and b has v->u: the union loop, or empty when no such edge.
QVector<int> merged(const QVector<int> &a, const QVector<int> &b)
{
    for (int i = 0; i < a.size(); ++i) {
        const int u = a[i];
        const int v = a[(i + 1) % a.size()];
        const int j = b.indexOf(v);
        if (j < 0 || b[(j + 1) % b.size()] != u)
            continue;
        QVector<int> loop;
        for (int k = 1; k <= a.size(); ++k)
            loop.append(a[(i + k) % a.size()]);
        for (int k = 2; k < b.size(); ++k)
            loop.append(b[(j + k) % b.size()]);
        return loop;
    }
    return {};
}
}
QVector<QVector<QPointF>> convexPieces(const QVector<QPointF> &input, QString *error)
{
    auto fail = [&](const QString &why) {
        if (error)
            *error = why;
        return QVector<QVector<QPointF>>{};
    };
    QVector<QPointF> p = input;
    if (p.size() >= 2 && p.first() == p.last())
        p.removeLast();
    if (p.size() < 3)
        return fail("a plate needs at least three corners");
    double area = 0;
    double scale = 0;
    for (int i = 0; i < p.size(); ++i) {
        const QPointF a = p[i];
        const QPointF b = p[(i + 1) % p.size()];
        area += a.x() * b.y() - b.x() * a.y();
        scale = std::max({scale, std::fabs(a.x()), std::fabs(a.y())});
    }
    if (std::fabs(area) <= 1e-12 * scale * scale)
        return fail("the plate outline has no area");
    if (area < 0)
        std::reverse(p.begin(), p.end());
    for (int i = 0; i < p.size(); ++i) {
        for (int j = i + 1; j < p.size(); ++j) {
            if (properCross(p[i], p[(i + 1) % p.size()], p[j], p[(j + 1) % p.size()]))
                return fail("the plate outline crosses itself");
        }
    }
    std::vector<std::vector<std::array<double, 2>>> rings(1);
    for (const QPointF &q : p)
        rings[0].push_back({q.x(), q.y()});
    const auto tris = mapbox::earcut<uint32_t>(rings);
    if (tris.size() < 3)
        return fail("the plate outline could not be triangulated");
    QVector<QVector<int>> pieces;
    for (size_t i = 0; i + 2 < tris.size(); i += 3) {
        QVector<int> t{int(tris[i]), int(tris[i + 1]), int(tris[i + 2])};
        if (cross(p[t[0]], p[t[1]], p[t[2]]) < 0)
            std::swap(t[1], t[2]);
        pieces.append(t);
    }
    const double tolerance = 1e-12 * scale * scale;
    bool changed = true;
    while (changed) {
        changed = false;
        for (int a = 0; a < pieces.size() && !changed; ++a) {
            for (int b = a + 1; b < pieces.size() && !changed; ++b) {
                const QVector<int> loop = merged(pieces[a], pieces[b]);
                if (loop.isEmpty() || !isConvex(loop, p, tolerance))
                    continue;
                pieces[a] = loop;
                pieces.removeAt(b);
                changed = true;
            }
        }
    }
    QVector<QVector<QPointF>> out;
    for (const QVector<int> &loop : pieces) {
        QVector<QPointF> piece;
        for (int index : loop)
            piece.append(p[index]);
        out.append(piece);
    }
    return out;
}
}
```

**Tests (suite `fluidConvexPieces`):**
- A unit square gives 1 piece with 4 corners.
- An L-shape gives 2 pieces.
- The homework vane outline in the (r, z) half-plane, extended past the
  wall, gives at most 4 pieces, each convex. Corners (axial strip, D-198):
  `(0,-1.2) (1.2,-1.2) (1.2,-0.6) (0.15,-0.6) (0.15,0.95) (1.2,0.95) (1.2,1.2) (0,1.2)`.
  (Before 2026-10-14 this read `(0,-1.2) (1.2,-1.2) (1.2,1.2) (0,1.2) (0,0.95)
  (0.85,0.95) (0.85,-0.6) (0,-0.6)`, the wrong wall strip.)
- For every case, the summed piece area equals the polygon area within
  1e-12, and each piece is counter-clockwise.
- A clockwise input gives the same total area.
- A bowtie is refused with "crosses itself".
- Two points are refused, and a zero-area outline is refused.

**Commit:** `Convex decomposition of plate outlines`

### Task 6: [PT1] Plate obstacle distance, text, copies, crossing depth

Tier A.

**Read:** `gui/fluid/vecmath.h`; `fe/vanetank.fe` (constraints 2 and 3,
`vanef`, `vane_depth`, `vanecheck`).

**Files:** create `gui/fluid/obstacle.h/.cpp` and `gui/tests/test_obstacle.cpp`,
and add them to CMake.

```cpp
// obstacle.h
#pragma once
#include "vecmath.h"
#include <QPointF>
#include <QString>
#include <QVector>
namespace Fluid {
// PT-4: a thin plate obstacle. A planar region (a union of convex pieces in
// the plane's (u, v)) thickened by halfThickness with rounded free edges.
// Bodies stay outside through NONNEGATIVE plateFormula.
struct PlateObstacle {
    Vec3 origin, eu{1, 0, 0}, ev{0, 1, 0}, n{0, 0, 1};   // orthonormal, n = eu x ev
    QVector<QVector<QPointF>> pieces;                     // convex, counter-clockwise
    double halfThickness = 0.02;
};
double plateDistance(const PlateObstacle &, Vec3 x);            // to the mid-surface region; 0 on it
// The same distance as Evolver text over the variable names given
// ("x","y","z" in a constraint; "xx","yy","zz" inside a function).
QString plateDistanceText(const PlateObstacle &, const QStringList &names = {"x", "y", "z"});
QString plateFormula(const PlateObstacle &);                    // distance - halfThickness = 0
PlateObstacle rotatedCopy(const PlateObstacle &, Vec3 axisPoint, Vec3 axisDirection, double radians);
// Where segment a-b crosses the plate's plane: depth of the crossing point
// inside the region (> 0 inside). -inf when the segment does not cross.
double crossingDepth(const PlateObstacle &, Vec3 a, Vec3 b);
// Evolver text of the same depth for an edge with ends (x1..z2): used by
// the generated fluid_obstacle_check. Returns -1e30 when no crossing.
QString crossingDepthText(const PlateObstacle &);   // over names x1,y1,z1,x2,y2,z2
}
```

```cpp
// obstacle.cpp
#include "obstacle.h"
#include <QStringList>
#include <algorithm>
#include <cmath>
namespace Fluid {
namespace {
QString num(double v)
{
    return QString::number(v, 'g', 17);
}
struct EdgeLine { double mu, mv, c; };   // mu*u + mv*v - c, positive outside
QVector<EdgeLine> lines(const QVector<QPointF> &piece)
{
    QVector<EdgeLine> out;
    for (int i = 0; i < piece.size(); ++i) {
        const QPointF a = piece[i];
        const QPointF b = piece[(i + 1) % piece.size()];
        const double ex = b.x() - a.x();
        const double ey = b.y() - a.y();
        const double len = std::hypot(ex, ey);
        if (len <= 1e-14)
            continue;
        const double mu = ey / len;
        const double mv = -ex / len;
        out.append({mu, mv, mu * a.x() + mv * a.y()});
    }
    return out;
}
double regionDistance(const PlateObstacle &o, double u, double v)
{
    double best = INFINITY;
    for (const auto &piece : o.pieces) {
        double d = -INFINITY;
        for (const EdgeLine &l : lines(piece))
            d = std::max(d, l.mu * u + l.mv * v - l.c);
        best = std::min(best, d);
    }
    return best;
}
QString linear(Vec3 e, Vec3 origin, const QStringList &names)
{
    const double c[3] = {e.x, e.y, e.z};
    const double o[3] = {origin.x, origin.y, origin.z};
    QStringList terms;
    for (int k = 0; k < 3; ++k) {
        if (std::fabs(c[k]) < 1e-15)
            continue;
        const QString coordinate = o[k] == 0 ? names[k] : "(" + names[k] + "-(" + num(o[k]) + "))";
        terms.append("(" + num(c[k]) + ")*" + coordinate);
    }
    return terms.isEmpty() ? QString("0") : "(" + terms.join("+") + ")";
}
QString regionText(const PlateObstacle &o, const QString &u, const QString &v)
{
    QString region;
    for (const auto &piece : o.pieces) {
        QString d;
        for (const EdgeLine &l : lines(piece)) {
            const QString t = "((" + num(l.mu) + ")*" + u + "+(" + num(l.mv) + ")*" + v + "-(" + num(l.c) + "))";
            d = d.isEmpty() ? t : "maximum(" + d + "," + t + ")";
        }
        region = region.isEmpty() ? d : "minimum(" + region + "," + d + ")";
    }
    return region;
}
Vec3 rotate(Vec3 v, Vec3 k, double t)
{
    return v * std::cos(t) + cross(k, v) * std::sin(t) + k * (dot(k, v) * (1 - std::cos(t)));
}
}
double plateDistance(const PlateObstacle &o, Vec3 x)
{
    const Vec3 y = x - o.origin;
    const double h = dot(y, o.n);
    const double d = std::max(0.0, regionDistance(o, dot(y, o.eu), dot(y, o.ev)));
    return std::sqrt(h * h + d * d);
}
QString plateDistanceText(const PlateObstacle &o, const QStringList &names)
{
    const QString u = linear(o.eu, o.origin, names);
    const QString v = linear(o.ev, o.origin, names);
    const QString h = linear(o.n, o.origin, names);
    return "sqrt(" + h + "^2+maximum(0," + regionText(o, u, v) + ")^2)";
}
QString plateFormula(const PlateObstacle &o)
{
    return plateDistanceText(o) + "-(" + num(o.halfThickness) + ") = 0";
}
PlateObstacle rotatedCopy(const PlateObstacle &o, Vec3 p, Vec3 axis, double radians)
{
    const Vec3 k = unit(axis);
    PlateObstacle r = o;
    r.origin = p + rotate(o.origin - p, k, radians);
    r.eu = rotate(o.eu, k, radians);
    r.ev = rotate(o.ev, k, radians);
    r.n = rotate(o.n, k, radians);
    return r;
}
double crossingDepth(const PlateObstacle &o, Vec3 a, Vec3 b)
{
    const double ha = dot(a - o.origin, o.n);
    const double hb = dot(b - o.origin, o.n);
    if (!(ha * hb < 0))
        return -INFINITY;
    const double t = ha / (ha - hb);
    const Vec3 c = a + (b - a) * t - o.origin;
    return -regionDistance(o, dot(c, o.eu), dot(c, o.ev));
}
QString crossingDepthText(const PlateObstacle &o)
{
    const QString h1 = linear(o.n, o.origin, {"x1", "y1", "z1"});
    const QString h2 = linear(o.n, o.origin, {"x2", "y2", "z2"});
    const QString t = "(" + h1 + "/(" + h1 + "-" + h2 + "))";
    const QStringList at{"(x1+" + t + "*(x2-x1))", "(y1+" + t + "*(y2-y1))", "(z1+" + t + "*(z2-z1))"};
    const QString u = linear(o.eu, o.origin, at);
    const QString v = linear(o.ev, o.origin, at);
    return "((" + h1 + ")*(" + h2 + ") < 0 ? -(" + regionText(o, u, v) + ") : -1e30)";
}
}
```

**Tests (suite `fluidObstacle`):** build the +y vane of the homework.
Origin 0, eu = (0,1,0), ev = (0,0,1), n = (1,0,0), with pieces from Task 5
on the outline above and halfThickness 0.02.
- `plateDistance` at (0.5, 0.9, 0) is `hypot(0.5, 0.6)` = 0.78102 (the
  nearest piece is the outflow sector). At (0, 0.5, 0) it is 0.35 (the
  free edge is at r = 0.15). At (0, 0.5, -0.7) it is 0 (in the outflow
  sector). At (0.1, 0.5, 0.8) it is `hypot(0.1, min(0.35, 0.15))` = 0.18028.
- `rotatedCopy(..., {0,0,0}, {0,0,1}, pi/2)` maps the +y vane onto the -x
  vane: its distance at (-0.1, 0.3, 0) is 0.3 (inside the axial strip).
- `crossingDepth`: the segment (-0.05,0.05,0)-(0.05,0.05,0) gives 0.1. The
  segment (-0.05,0.5,0)-(0.05,0.5,0) gives a value < 0. Same-side segments
  give -inf.
- Text: `plateFormula` contains `sqrt(`, `maximum(0,` and ends with " = 0".
  A `rotatedCopy` text contains no coefficient below 1e-15.
- The Evolver text agrees with `plateDistance` on 200 random points. Run
  them through `fe/vanetank.fe`'s closed form (`vanef` for the +y vane);
  the same check runs in the CLI in Task 11.

**Commit:** `Plate obstacles: distance, Evolver text, rotated copies and crossing depth`

### Task 7: [PT2] Film-separated generation: containment and obstacles

Tier C.

**Read:** `gui/fluid/generator.cpp` lines 17-60 (helpers and `Contact`),
119-260 (body selection, scales, parameters, contact detection), 320-345
(guards), 560-647 (vertex, edge and facet emission; body; program) and
858-906 (`generate`, report import); `gui/fluid/generator.h`;
`gui/authoring/modeldocument.h` lines 74-84 (`Constraint`, with `global`
and `nonnegative`) and 107-160 (`MethodInstance`, `Quantity`); Tasks 3-6
headers; `fe/vanetank.fe` (whole).

**Files:** create `gui/fluid/freebody.h/.cpp`; modify `generator.cpp`
(only the call sites below); tests in `gui/tests/test_generator.cpp`.

**Behaviour:**
- In `generateOne`, a body–wall pair whose angle expression evaluates to
  exactly 0 (PT-1) is not a contact. Skip it in contact detection before
  the "strictly between 0 and 180" check, and change that message to
  "contact angle must be 0 (film-separated) or strictly between 0 and 180
  degrees".
- `freebody.cpp` exposes:

  ```cpp
  struct FreeBodyConstraints { QVector<Authoring::Constraint> constraints; QVector<PlateObstacle> obstacles;
                               QVector<Containment> containers; QStringList errors, warnings; };
  FreeBodyConstraints freeBodyConstraints(const FluidDesign &, const QVector<Solid> &, double lengthUnit /* 1/L0 */,
                                          const std::function<double(const QString &)> &value);
  ```

  It returns one containment constraint per closed container that contains
  the body's initial centroid. Supported containers are DomedTank and a
  closed full revolve whose profile is single-valued in s. Any other
  container is refused: "containment needs a domed tank or a closed revolve
  single-valued in s: <name>". It also returns one obstacle constraint per
  Obstacle copy. Each has `nonnegative = true` and `global = true`. Label
  them after the existing constraints, in feature order.
- Containment is emitted for every Liquid or Gas body inside a container,
  whatever its angles. When the body also wets that container (angle in
  (0,180)), the existing contact and guard path stays and no containment is
  added for that wall.
- Use `global` constraints only when every body in the design is
  film-separated from every wall. Otherwise attach the constraint ids to
  each body vertex, edge and facet, as guards are attached at
  `generator.cpp` 560-600.
- More than 20 global constraints gives the error "too many containers and
  obstacles (n > 20)".
- **Feasibility:** every initial mesh vertex must satisfy each emitted
  constraint with value >= 1e-9 (use `containmentValue` and
  `plateDistance - halfThickness`). Otherwise give the error "initial
  <body> crosses <feature>: move or shrink it".
- **Obstacle leak rule (PT-6):** `GeneratedStudy` gains
  `QVector<PlateObstacle> obstacles` and `QVector<Containment> containers`
  (model units) for Tasks 9-10 and Results.
- The solve program (lines 619-646) for a design with obstacles inserts
  `fluid_obstacle_refine()` after every `mesh.refine*` and after every
  second `evolve.go`. It ends with `fluid_obstacle_check()`. Task 10 emits
  those procedures; until then, emit an empty procedure stub with the same
  names.

**Tests (`test_generator.cpp`, suite `fluidGeneratorFreeBody`):**
- Fixture: dimensionless-free SI design, a DomedTank (R 10 mm, L 12, 0.5,
  0.5) and a Gas sphere of radius 4 mm at the origin, angle 0.
  Generation has no errors. There is 1 constraint, NONNEGATIVE, global,
  whose formula equals `containmentFormula(domedTank(...scaled))`. There
  are no contact instances (no method named `wetting_*`), and the body
  target volume is (4/3)pi 4^3 / L0^3.
- Adding an Obstacle (the homework vane scaled by 10, 4 copies) gives 5
  global constraints.
- A sphere of radius 9.5 mm gives the error "initial ... crosses".
- Angle 30 on the tank: the old contact path runs (wetting instance
  present) and containment is not duplicated.
- 21 obstacle copies give the "too many" error.

**Commit:** `Generate film-separated bodies with containment and plate obstacles`

### Task 8: [PT2] Dimensionless scales and Bond input

Tier B.

**Read:** `gui/fluid/units.h` and `gui/fluid/units.cpp` (whole);
`generator.cpp` lines 145-160 (scales, bond parameter);
`gui/tests/test_units.cpp`.

**Behaviour:**
- `toSI`/`fromSI` with the unit "1" are the identity for every quantity,
  and `unitsFor(q)` lists "1" last.
- A design with `units.system == "dimensionless"` uses "1" for every unit
  field, whatever is stored. Its σ0 is 1 and L0 is
  `value(units.lengthScale)` (refuse a value <= 0).
- If `gravity.bond` is non-empty, `bond_<fluid> = value(bond) *
  (rho_f - rho_amb)/rho_ref`, where rho_ref is the maximum fluid density.
  `gravity.magnitude` is then ignored. `Scales.capillary` is false.
- SI designs are unchanged. A test proves this by comparing the generated
  text of every template with a pre-change fixture.

**Tests:**
- A dimensionless gas bubble (rho 0) in a liquid ambient (rho 1) with Bo
  0.3 has the parameter `bond_<gas> = -0.3`.
- L0 is 1, and vertex coordinates equal the design numbers.
- An SI template's emitted datafile is byte-identical to the fixture.

**Commit:** `Dimensionless designs with a direct Bond number`

### Task 9: [PT2] Centroid quantities and the liquid complement

Tier B.

**Read:** `generator.cpp` 560-610 (facet quantities); `gui/fluid/results.h`
and `gui/fluid/results.cpp` (whole); `gui/fluid/report.h`; Task 4
`tankvolume.h`.

**Behaviour:**
- For each body whose facets are not shared, add three `info_only`
  Quantities `moment_<body>_x`, `_y` and `_z` (identifier rules). Each has
  one `facet_vector_integral` method with integrands `x^2/2,0,0`,
  `0,y^2/2,0` and `0,0,z^2/2`, attached to that body's facets. Shared
  facets: skip and warn "centroid not available for <body> (shared
  interface)".
- `PhysicalResults::Body` gains `Vec3 centroid` (NaN when not published),
  computed as moment/volume and scaled by L0.
- `PhysicalResults` gains `struct Complement { QString container; double
  volume; Vec3 centroid; }` and a `QVector<Complement> complements`. Each
  is computed from `domedTankMoments` of the container (placed by the
  feature origin and rotation), minus the bodies inside it.
- `resultRows` adds rows "Centroid <body>" (length unit, x/y/z),
  "Liquid in <container> volume" and "Liquid in <container> centroid". CSV
  follows.
- Note row: "Obstacle volume ignored (half-thickness h, about V_o)".

**Tests:**
- A published state with known moment values gives the expected centroid.
- Complement of a domed tank (V 5.864306) with one bubble (V 1.172861, M
  (0, 0.4116*V, 0.02696*V)) gives liquid centroid (0, -0.10290, -0.00674)
  within 1e-5, matching `fe/vanetank.fe`'s report at fill 0.8, Bo 0.3.

**Commit:** `Body centroids and container liquid complements in Results`

### Task 10: [PT2] Sweep, refine and check procedures; FLUID_SWEEP parser

Tier B.

**Read:** `fe/vanetank.fe` (procedures `relax`, `vanerefine`, `setfill`,
`kickrelax`, `report`, `sweep`, `vanecheck`); `gui/fluid/report.cpp`
lines 1-30 (procedure text style); `generator.cpp` lines 895-906 (how the
report procedure is imported with `Authoring::importProgramText`).

**Files:** create `gui/fluid/sweep.h/.cpp` and `gui/tests/test_sweep.cpp`.

```cpp
// sweep.h
#pragma once
#include "generator.h"
namespace Fluid {
// PT-6 procedures: fluid_obstacle_refine() and fluid_obstacle_check(), from
// study.obstacles. Empty text when there are no obstacles.
QString obstacleProcedureText(const GeneratedStudy &, double halfThickness, int facetBudget = 40000);
// PT-9 procedure fluid_sweep() for the design's sweep settings.
QString sweepProcedureText(const GeneratedStudy &, const SweepSettings &, double containerVolume,
                           const QString &bodyLabel, const QVector<Vec3> &pushes);
struct SweepRow { double value = 0, bond = 0; QString start; double vGas = 0, energy = 0;
                  Vec3 gasCentroid, liquidCentroid; int crossings = 0, iterations = 0; };
QVector<SweepRow> parseSweep(const QString &transcript);   // FLUID_SWEEP lines only
}
```

**Engine text to emit.** Transcribe from `fe/vanetank.fe`, replacing the
hand-coded vanes with the generated obstacle functions:
- For each obstacle k, emit
  `function real fluid_obstacle_dist_k(real xx, real yy, real zz) { return <plateDistanceText(o, {"xx","yy","zz"})>; }`
  and
  `function real fluid_obstacle_depth_k(real x1, real y1, real z1, real x2, real y2, real z2) { return <crossingDepthText(o)>; }`.
- `fluid_obstacle_refine()` is `vanerefine` with `cuts` set when any
  `fluid_obstacle_depth_k(...) > h`, "near" set when any
  `fluid_obstacle_dist_k(midpoint) - h < VNEAR + length/2`, VLEN = 1.8 h,
  VNEAR = 4 h, and the facet budget.
- `fluid_obstacle_check()` is `vanecheck` with depth > h counted. It prints
  `fluid_report obstacle_crossings %d deepest %.6g`.
- `fluid_set_bond(real bnew)` is `setbond`: it ramps `bond_<fluid>` (and the
  Bond parameter of every body) to `bnew` in 10 steps, each `recalc; g 10;
  fluid_obstacle_refine(); g 10; u`, then relaxes. The solve program applies
  the design Bond through it after the global refinements; the initial
  `bond_*` parameters are emitted as 0 when obstacles exist.
- `fluid_sweep()`: for value in from..to by step: set the target volume
  `(1 - value)*V_c` (variable "fill") in 10 sub-steps, each `g 5;
  fluid_obstacle_refine(); g 5; u`. Then for each push (the first push is
  "none"), call `kickrelax` (with the generated gravity parameters
  `gx,gy,gz` and `bond_<fluid>` saved and restored; every Bond change goes
  through the 10-step ramp: ramp to 0, set the push direction, ramp to the
  push Bond, relax, ramp to 0, restore, ramp back), relax to the tolerance
  with `maxIterations`, and call `fluid_obstacle_check()`. Then print:

  `printf "FLUID_SWEEP,%.10g,%.10g,%s,%.10g,%.10g,%.10g,%.10g,%.10g,%.10g,%.10g,%.10g,%.10g,%d,%d\n", value, bond, start, vgas, xg, yg, zg, xl, yl, zl, energy, crossings, iters`

  Here x_l = (M_c - moment)/(V_c - vgas), with M_c from Task 4 written as
  constants. A runtime-parameter variable sets that parameter instead of the
  target volume.
- Remember the Global Constraints engine-text rules: `;` after `}`, no
  single-letter names, and no parameter/function name collisions.

`parseSweep` (complete):

```cpp
QVector<SweepRow> parseSweep(const QString &transcript)
{
    QVector<SweepRow> rows;
    const auto lines = transcript.split('\n');
    for (const QString &line : lines) {
        const QString trimmed = line.trimmed();
        if (!trimmed.startsWith("FLUID_SWEEP,"))
            continue;
        const QStringList f = trimmed.split(',');
        if (f.size() != 14)
            continue;
        bool ok = true;
        auto d = [&](int i) {
            bool good = false;
            const double v = f[i].toDouble(&good);
            ok &= good;
            return v;
        };
        SweepRow r;
        r.value = d(1);
        r.bond = d(2);
        r.start = f[3];
        r.vGas = d(4);
        r.gasCentroid = {d(5), d(6), d(7)};
        r.liquidCentroid = {d(8), d(9), d(10)};
        r.energy = d(11);
        r.crossings = f[12].toInt(&ok);
        r.iterations = f[13].toInt();
        if (ok)
            rows.append(r);
    }
    return rows;
}
```

Fields: tag 0, value 1, bond 2, start 3, vgas 4, xg 5, yg 6, zg 7, xl 8,
yl 9, zl 10, energy 11, crossings 12, iterations 13, so a row has 14
comma-separated parts.

**Tests:**
- `parseSweep` on a 3-line fixture plus noise lines returns 3 rows with
  exact values. A line with 13 parts is ignored.
- `obstacleProcedureText` for 4 copies has 4 `fluid_obstacle_dist_` and 4
  `fluid_obstacle_depth_` functions, and both procedures. It imports with
  `Authoring::importProgramText` with no diagnostics.
- `sweepProcedureText` imports with no diagnostics and contains
  `FLUID_SWEEP`, the 10-step loop and `fluid_obstacle_check()`.

**Commit:** `Generated obstacle refine/check and fill sweep procedures`

### Task 11: [PT2] CLI physics gates (checkpoint PT2)

Tier C.

**Read:** `fe/vanetank.fe` (whole);
`planning/fluid/validation/R6.txt` (the gate format); the Task 7-10
outputs.

**Do:** write `gui/tests/test_tankphysics.cpp`. It generates each design,
writes the `.fe`, and runs `build-native/bin/evolver.exe -x` (skip with
"NOT RUN" if the CLI is missing). Record the results in
`planning/fluid/validation/PT2.txt` with compact numbers only, no
transcripts. Gates, with tolerances fixed at first run:

1. **Zero-g free bubble.** A domed tank with no obstacles and a bubble of
   V = 1.172861: converged area equals the sphere area `4 pi r^2`
   (r = (3V/4pi)^(1/3)) within 0.2%. The bubble centroid is anywhere
   (neutral).
2. **Containment holds.** The same model at Bo = 5 along +y: every vertex
   has `containmentValue >= -1e-9` after convergence. The bubble centroid
   y is > 0, and the liquid complement y is < 0 (signs, PT-7).
3. **Homework reference.** The generated template (Task 15 design built in
   code here) against `fe/vanetank.fe`, at the same refinement (4 global
   refinements plus obstacle refinement), at fills 0.8, 0.5 and 0.3, for Bo
   0 and Bo 0.3 (+y). Energy within 0.5%, bubble centroid within 0.01 RD,
   and both report 0 obstacle crossings. Since D-198 the hand file's seed
   is the off-axis box 0.1 <= x, y <= 0.6, -0.5 <= z <= 0.8 (initial fill
   0.94458), and its `gomesh` has no vertex averaging; the generated seed
   must match it. Both gate histories use the same explicit preparation,
   frozen before execution (D-199). Results before 2026-10-14 used the wall
   strip and do not count. D-199 additionally requires the same generated/
   reference/replay family for the centred ring in `fe/vanetank-ring.fe`,
   retaining its target volume, rotated square-annulus geometry and
   quadrilateral centre fans. Record each topology separately; passing one
   does not accept the other.
   **Superseded for the vanes (2026-10-16, D-205/D-206):** the reference
   is `fe/vanetank-zero-thickness.fe` with its W1–W4 seeds, not the box or
   the turned ring. Compare at the fills and Bond numbers with a valid
   state in [the V25 results](../validation/PT2-ring-phaseA-V25-results.md)
   (energy within 0.5%, liquid centroid within 0.01 RD), with the same
   seed and the same row checks; the obstacle-crossing count is replaced by
   the wall-contact and collapsed-crossing counts. Phase D of the
   [ring handoff](../validation/PT2-ring-handoff.md) freezes the exact rows.
4. **Replay.** The generated `.fe` replays in the plain CLI to 1e-12
   relative energy (as `--verify-fluid-core`).

Then STOP: report the PT2 numbers to the user and wait for approval before
Task 12.

**Sequencing override (2026-10-14, D-200):** the user explicitly instructed
starting P12 while P11 remains incomplete, to return to P11 later. Proceed
without subagents. This does not accept PT2 physics or its checkpoint.

**Commit:** `PT2 physics gates for film-separated tanks and obstacles`

### Task 12: [PT3] Create Domed tank and Obstacle; Properties; drawing

Tier C.

**Read:** `gui/fluid/designcommandmodel.h/.cpp` (CommandKind, dimSpecs);
`gui/fluid/commanddialog.cpp` (how a primitive dialog builds rows);
`gui/fluid/roleproperties.cpp` (whole); `gui/fluid/designscene.h/.cpp`
(how walls and faces are drawn); `gui/actions.cpp` lines 2455-2540
(design actions).

**Interaction table:**

| User does | Result |
| --- | --- |
| DESIGN › Create › Domed tank | Command dialog "Domed tank" with rows Radius 1, Cylinder length 1.2, Bottom aspect 0.5, Top aspect 0.5, Wall 0.05, and Role Wall preselected. The preview draws the tank. OK makes one Undo entry. |
| Select a Plate or a closed sketch profile, Modify › Role › Obstacle | Role becomes Obstacle. Properties shows rows "Half thickness" (`designObstacleHalfThickness`), "Copies" (`designObstacleCopies`, spin 1-36) and "Copy axis" (`designObstacleAxis`, combo: Z through origin / X / Y / pick construction axis). |
| Change Copies to 4 | One Undo entry. The viewport draws 4 translucent orange plates (accent `#ffb454`, 40% alpha) at 90° steps. |
| Sketch on the XZ plane, draw the 8-corner vane outline, Finish | The profile is available. Role › Obstacle accepts it. An open or self-crossing profile shows the Task 5 refusal text in Properties diagnostics. |

Object names: `designCreateDomedTank` (ribbon), `designRoleObstacle`
(role menu). New `ActionSpec`s use coverage rows `design.workspace`
(create) and `design.roles` (role), with icons `ev-tank-domed` and
`ev-obstacle`: draw them in the existing mockup style (24 px grid, 1.6 px
round strokes, currentColor plus accent).

**Tests:**
- `test_designcommandmodel`: domed tank dims and defaults.
- `test_designscene`: an obstacle with 4 copies yields 4 plate meshes.
- A real-window spot check is deferred to Task 16.

**Commit:** `Create domed tanks and plate obstacles in the Design workspace`

### Task 13: [PT3] Fluid setup: dimensionless units, Bond, zero angle

Tier B.

**Read:** `gui/fluid/designpanels.cpp` lines 280-340 (Fluid setup form:
gravity rows) and the units rows; the contact-angle table code.

**Interaction table:**

| User does | Result |
| --- | --- |
| Fluid setup › Units › System: Dimensionless | All unit combos show "1" and are disabled. A "Length scale" row (`designLengthScale`) appears, default 1. Gravity rows change to "Bond number" (`designBondNumber`) plus "Settling direction" (the existing direction preset). A hint label reads "Tank accelerating toward +y: choose settling direction -y". |
| Type Bond 0.3 | One Undo entry. Generate shows `bond_<gas> = -0.3` in the Datafile panel. |
| Contact angle cell = 0 | Accepted. Tooltip: "0 = film-separated: no contact line; the wall holds the body by containment". |

**Tests:** `test_units` (identity unit); `test_fluiddesign` (the system
round trip from Task 2 already exists); form logic, if any, in the existing
design form tests.

D-201 clarification: the direct `bond_<gas> = -0.3` declaration witness uses
an unramped film-separated bubble. Existing D-192 obstacle/sweep models start
their runtime Bond at zero and retain the requested value for Solve's load
ramp. Task 13 does not change that initialization or accept P11 physics.

**Commit:** `Dimensionless units, Bond number and film-separated angles in Fluid setup`

### Task 14: [PT3] Study › Sweep dialog, Results sweep table, plot, CSV

Implemented by user continuation without subagents (D-202). P11 remains
INCOMPLETE and deferred; no PT2 acceptance is claimed. Evidence:
[`p14-sweep/checks.txt`](../../gui/validation/p14-sweep/checks.txt).

Tier C.

**Read:** `gui/fluid/resultspanel.cpp` (whole); `gui/evolution.h`
(`SolverPlot`, the QPainter plot style and its "what it drew" accessor
for routes); `gui/fluid/designpanels.cpp` line 445 (Study buttons);
`gui/shell.h` (Results dock members).

**Interaction table:**

| User does | Result |
| --- | --- |
| STUDY › Sweep… (`designStudySweep`) | Command dialog "Sweep" with rows Body (combo of Liquid/Gas features), Variable (Fill fraction / runtime parameters), From 0.8, To 0.2, Step 0.05, Starting pushes (checkable list: none, +axis, −axis, +y, −y, +x, −x; default none), Push Bond 1, Max iterations 600, Tolerance 1e-7. OK stores `design.sweep` (one Undo entry) and enables Run sweep. |
| STUDY › Run sweep (`designStudyRunSweep`) | Requires an applied model whose provenance matches. Dispatches `fluid_sweep()` through `Shell::dispatch`. The Results dock's Sweep tab (`fluidSweepTable`) gains one row per `FLUID_SWEEP` line as transcript lines arrive. Stop works as Solve's does. |
| Results › Sweep › Plot column combo (`fluidSweepColumn`: Liquid centroid x/y/z, Gas centroid x/y/z, Energy) | `fluidSweepPlot` redraws. x = swept value, y = column, one marker series per start, and a shaded min–max band per x when there is more than one start. |
| Export CSV… (`fluidSweepCsv`) | Writes a header plus all rows with units. |
| A row with crossings > 0 | That row's cells are red. A banner reads "obstacle crossings: refine or reduce step". |

The plot widget is a pure view: no engine command, accessible name "Fluid
sweep plot", with a `drawnSeries()` accessor for the route (as SolverPlot
has).

**Tests:** `test_sweep` covers parsing. Add a pure `sweepPlotModel(rows,
column)` returning series and bands; test it (2 starts at 3 values give 2
series and 3 bands with correct min/max).

**Commit:** `Fill sweeps with a results table, plot and CSV`

### Task 15: [PT3] Template 15 "Propellant tank with vanes", user guide

Tier B.

**Read:** `gui/fluid/templates.cpp` (whole);
`gui/fluid/templates/09-tank-ring.fe` (the header and design block shape);
`--author-fluid-templates` in `gui/main.cpp`; `gui/user-guide.html` (the
fluid section).

**Do:**
- Author `gui/fluid/templates/15-propellant-tank.fe` through
  `--author-fluid-templates`. It is dimensionless, with:
  - DomedTank R 1, L 1.2, aspects 0.5/0.5, role Wall;
  - an Obstacle sketched on XZ with the 8-corner axial-strip vane outline
    (Task 5, D-198), half thickness 0.02, 4 copies about Z;
  - a Gas bubble off the axis, clear of the vanes and off both vane planes
    (the hand file's seed box 0.1 <= x, y <= 0.6, -0.5 <= z <= 0.8), angle
    0 against the tank; a sphere on the axis would be pierced by the vanes;
  - Bond 0 and settling direction -y;
  - sweep settings 0.8 to 0.2 by 0.05 with pushes none, +z, −z, +y.
- `test_templates` expects 15 templates.
- User guide: a "Propellant tanks" section of about 40 lines covering
  film-separated bubbles, containment, obstacles and the leak rule,
  dimensionless designs with Bond, sweeps and the "range of positions"
  pushes, and a pointer to `fe/vanetank.fe`.

**Superseded details (2026-10-16, D-206):** the vanes are zero-thickness
(no half thickness) and the starting gas is the seam seed of the accepted
reference, not the off-axis box; sweeps report the liquid centroid z range
across seeds. The workflow that builds them in Design is chosen before
Phase C. The user guide points to `fe/vanetank-zero-thickness.fe` (or its
Phase C replacement).

**Commit:** `Propellant tank template and user guide section`

### Task 16: [PT3] Route `--verify-fluid-tank`, captures (checkpoint PT3)

Tier C.

**Read:** `gui/verify_fluidwalls.cpp` (structure: build the design through
production controls, Generate, Apply, Solve, checks.txt); `gui/main.cpp`
(route registration); `planning/gui/validation/regression-routes.txt`.

**Route checks (write each to checks.txt):**
- Start from template 15 through the production template picker.
- Generate gives no errors and 5 global constraints.
- Apply loads the model, whose provenance matches.
- Run sweep over fills 0.8, 0.6, 0.4 with pushes none and +z: the table
  has 6 rows, every row has crossings 0, and the plot drew 2 series and 3
  bands.
- Liquid centroid z at fill 0.8 with push +z is below that with push none
  (the bubble went to the vent dome).
- CSV export has 7 lines.
- Full-window captures at factors 1/1.5/2: Design view with plates, the
  solved bubble, and the Results sweep plot.

Register the route in `main.cpp` and `regression-routes.txt`, and run only
this route plus `--verify-fluid-core` and `--verify-fluid-templates`.
Write `planning/fluid/validation/PT3.txt` (compact). Then STOP for the
user's screenshot approval.

**Note (2026-10-16, D-206):** "5 global constraints" and "crossings 0"
assume thick plates. For zero-thickness vanes the route instead checks the
generated sector-lock and window constraints, wall contacts 0 and collapsed
crossings 0, and the seeds the sweep runs. Rewrite these checks when the
Phase C workflow is chosen.

**Commit:** `Real-window route for propellant tanks with captures`

### Task 17: [PT4] Final batch, numerics, coverage, package, STATUS

Tier B.

**Do:**
- Run `planning/gui/validation/regressions.ps1` (full batch, once),
  `24-numerical.py`, `V14-coverage.py` (coverage rows `design.roles` and
  `design.workspace` updated for Obstacle, DomedTank and Sweep), the
  protocol tests and the package stage plus selftest (record "NOT RUN" if
  the per-user install is present, as before).
- Update STATUS.md and `planning/fluid/validation/PT4.txt` with compact
  numbers only. Do not commit raw route output; keep `checks.txt` and
  summaries.

**Commit:** `PT4: final validation for propellant tanks`
