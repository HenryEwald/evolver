# P11 ring restart: zero-thickness vanes, sector locks, seam seed (handoff)

**Implementation status, 2026-10-18:** Tasks 1-21 of the zero-vane plan are
implemented on branch `zero-vanes` and Task 22 (ZV4) evidence is in
[ZV4.txt](ZV4.txt). The generated W2/W4 seeds replay the hand reference
(ZV1) and the production seed sweep passes the frozen W2 checks at fill 0.80,
Bo 0.3 (ZV3). The Phase B reference-file rename stays **deferred**: the
`fe/vanetank*.fe` names are read by the constraint-surfaces and
tank-reference routes and the Collicott notes, so it needs its own migration
with every consumer updated and those gates rerun. The unresolved Phase A
fills, the vertical pushes and the mesh study remain open physics work; this
branch did not run them.

**Implementation continuation, 2026-10-16:** the user selected the vane-plane
Obstacle / Zero (vane) workflow plus the Gas seed map. D-207-D-209 record the
workflow, disposable-engine seed sweeps, separate audit and typed Program/display
contracts. Continue with [the Tasks 1-22 zero-vane plan](../archive/2026-10-16-zero-thickness-vanes-plan.md)
and [its execution prompts](../archive/zero-vanes-prompts.md). The new plan supersedes
the older Phase C/D task descriptions below, including their ring-only scope;
Phase A acceptance and its unresolved fills remain as recorded. Full Tier A
code is in the plan; generator/UI work has not started. The planning rerun is
recorded in [the probe receipt](ZV-plan-probe.md). The user committed the
planning baseline as `082632cf`; implementation continues on `zero-vanes`.

**Continuation status, 2026-10-16:** Phase A is **accepted by user decision**
(D-205): `fe/vanetank-zero-thickness.fe` (V25c) with the ring W4 and the open
seeds W1–W3 is the hand reference. Read
[the V25 results](PT2-ring-phaseA-V25-results.md) for the valid states,
the unresolved fills and the stages that did not run. Phase B (records) is
done: D-205 records the acceptance and the 2026-10-15 decisions as amended by
V25, D-206 records zero-thickness axial vanes, and the plan, `STATUS.md` and
`PT2-geometry-restart.md` carry notes. Two Phase B items wait for Phase C:
renaming the reference files and updating
`reference/collicott-guide/ch19-tanks-pmds.md` and `gates-and-gaps.md`.
The workflow is now selected; the new zero-vane plan above is the Phase C
implementation and Phase D validation sequence, including open seeds and
multi-seed sweeps. Sections Phase C/D below are retained as historical context.

*Superseded status, 2026-10-15:* Phase A had been attempted and remained
unaccepted after [the V18–V24 follow-up](PT2-ring-phaseA-V18-followup.md) and
[the original V16/V17 results](PT2-ring-phaseA.md).

Written 2026-10-15. This supersedes the "next work" in
[`PT2-geometry-restart.md`](PT2-geometry-restart.md) and the
[`PT2-task11-handoff.md`](PT2-task11-handoff.md). Both stay as history.

## Start prompt (paste into a new session)

> Continue the zero-thickness vane implementation from
> `planning/fluid/2026-10-16-zero-thickness-vanes-plan.md` and
> `planning/fluid/zero-vanes-prompts.md`. Phase A is accepted (D-205), and
> the workflow is selected (D-207-D-209). Read the plan header and current
> ledger, then extract the first incomplete task. Preserve the user's dirty
> baseline; implementation waits until the user has committed or stashed it.
> Read `planning/fluid/validation/ZV-plan-probe.md` for the planning rerun's
> numerical agreement and failed audit; do not treat the drafts as a completed
> generator physics gate. No subagents unless asked. No merge, push or install.

## What changed on 2026-10-15

### Remarks from class (user's notes, verbatim)

1. "faces need to be oriented consistently; check with back color (I think
   we can already do this with the gui version using the face orientation
   tool)"
2. "bubble needs to be fully enclosed by the spaces (important for higher
   gas fill values, but already covered I think)"
3. "constraint formulas are enforced on vertices; edges are assigned
   constraints so that new vertices inherit those constraints; start the gas
   bubble vertices at the constraint edges"
4. "at extreme fill fractions (beyond those required for the problem
   (20-80%)), vertices can overlap in non-physical ways towards the center;
   you can fix this by locking vertices in specific quadrants"
5. "the bubble for the problem is in the center position (in a ring);
   neglect the off center case that was being tested (centroid refers to the
   vertical change)"

### User decisions (2026-10-15)

| # | Question | Answer |
| --- | --- | --- |
| 1 | Does the centred ring alone replace D-199's "both off-axis and ring" requirement? | Yes. Drop the off-axis bubble and its gates. |
| 2 | Which direction is "vertical"? | The cylinder axis, where the central vanes run: model **z**. The reported result is the liquid centroid z and its range. |
| 3 | Adopt zero-thickness vanes with quadrant locks instead of the 0.02-thick plates? | Yes: "the plates are modeled without a thickness" (the homework's model). This matches Collicott §19.2 (the course text, [`ch19-tanks-pmds.md`](../../../reference/collicott-guide/ch19-tanks-pmds.md)), which models vanes as zero-thickness constraints on fluid vertices and puts the bubble's crossing vertices on the vane planes beyond the vane tip. Remarks 3 and 4 describe the same method. The 0.02-thick plates (VEPS) were this project's own workaround, not the homework's model. |
| 4 | Should P15 (Task 15) wait until the rebuilt hand reference converges? | Yes. |

### Assessment of the current work against these remarks

- **Remark 1:** The GUI has the viewport toolbar's "Orientation tint" (front
  and back colours with a legend), the `backcolor` facet property and the
  Reverse orientation actions. Gap: the generated ring seed skips the
  per-triangle outward test (`gui/fluid/seedmesh.cpp:142`); only its total
  volume and centre are checked.
- **Remark 2:** The tank is covered: constraint 1 (hand files) and PT-2
  containment (generator) act on every vertex. Per-sector "spaces" do not
  exist yet. Phase A adds them.
- **Remark 3:** Not followed. The vanes are global 0.02-thick plate distance
  constraints. Because constraints act on vertices only, `vanerefine` and
  `vanecheck` (`fluid_obstacle_refine` and `fluid_obstacle_check` in the GUI)
  try to stop facets spanning a plate. Task 11 fails in exactly that
  machinery: WARNING 1055, step caps, 900 s timeouts and the 40000-facet
  budget. The ring seed is turned 0.1 rad so that no vertex lies in a vane
  plane. That is the opposite of the class advice.
- **Remark 4:** No sector locks exist anywhere. The ring's recorded failure
  ("zero-area facets where the inner surface pinches round the X", plus
  reaching FMAX) is the overlap the class describes. Our ring already fails
  at fill 0.8, inside the required range.
- **Remark 5:** `fe/vanetank.fe` (the plan's reference for every gate), the
  generated box seed, Task 11 check 3 and the Task 15 template all use the
  off-axis box. The ring, which the user now requires alone, is the case
  that currently fails every run.

## Read first

- `AGENTS.md`, `fe/AGENTS.md`, and `gui/AGENTS.md` before Phase C.
- `planning/gui/STATUS.md` (top entries and "Next").
- `planning/fluid/2026-10-11-propellant-tank-plan.md`: the goal, the
  Decisions table (PT-1 to PT-9), Global Constraints, and Tasks 6, 7, 10,
  11, 15 and 16.
- `planning/gui/DECISIONS.md`: D-189 to D-202, especially D-198, D-199 and
  D-200.
- `planning/fluid/validation/PT2-geometry-restart.md` (corrected geometry,
  the off-axis reference numbers, the vanes-off areas).
- `fe/vanetank.fe` and `fe/vanetank-ring.fe` (whole). Keep the tank
  constraint, the `accel` and moment quantities, and the procedure style.
- `reference/collicott-guide/ch19-tanks-pmds.md` (§19.2 vanes),
  `ch06-creating-fe-files.md` (orientation, constraint naming),
  `ch08-09-grid-and-drawing.md` (refinement, `vug`, grid quality),
  `ch10-11-curved-walls-nonnegative.md` (nonnegative constraint rules) and
  `gates-and-gaps.md`.

## Rules for every phase

- No change under `src/`, to the bridge or to protocol v1.
- The working tree has the user's uncommitted edits (`.gitignore`,
  `AGENTS.md`, `CLAUDE.md`, `gui/AGENTS.md` and the staged
  `reference/collicott-guide/`). Do not revert them, and do not include
  them in a commit without asking.
- The physics-gate policy applies: fix each tolerance at its first run and
  record any change with a reason. Keep failed histories; use a new settings
  version (V16 onward) for any changed schedule.
- Run the native CLI as `build-native/bin/evolver.exe` with
  `EVOLVERPATH=<repo>/fe;<repo>/doc`. Use `-f file.cmd` command files that
  end with two `q` lines. Do not pipe commands from PowerShell, because it
  adds a byte-order mark. Run long jobs in the background with a fixed time
  budget.
- Physics evidence is compact numbers only (no transcripts), under
  `planning/fluid/validation/`.
- For GUI work, follow `gui/AGENTS.md` and the plan's Global Constraints.
  Use the pinned kits (`build-21-gui` with Qt 6.8.3 and GCC 13.1.0;
  `build-native` with TDM-GCC 10.3). Use real-window routes only, never an
  offscreen platform. Any executable change invalidates the package hashes.

## Phase A: rebuild the hand reference (CLI only)

Create `fe/vanetank-zero-thickness.fe`. Leave `fe/vanetank.fe` and
`fe/vanetank-ring.fe` unchanged until Phase C, because GUI tests and
`--verify-tankreference` read them.

### Geometry (unchanged from D-198)

RD = 1. z is the tank axis. The cylinder is |z| <= ZC = 0.6. The domes are
2:1 ellipses of height DH = 0.5. WV = 0.15, ZVT = ZST = 0.95, and
VTANK = 5.864306. Each vane lies in a half-plane through the axis (+x, +y,
-x, -y). In its (r, z) half-plane the vane region is {r <= WV} ∪
{z <= -ZC} ∪ {z >= ZVT}, inside the tank. The **window** is the rest of the
half-plane inside the tank: r >= WV and -ZC <= z <= ZVT.

### Class reference code (photo of the instructor's file, 2026-10-15)

The user photographed lines 23–45 of the class file (a 160-line `.fe` shown
in class). Transcription:

```
constraint xpv nonnegative // positive x vane
formula: (x-VW)*(RD-x) = 0

constraint ypv nonnegative // positive y vane
formula: (y-VW)*(RD-y) = 0

constraint xnv nonnegative // negative x vane
formula: (-VW-x)*(RD+x) = 0

constraint ynv nonnegative // negative y vane
formula: (-VW-y)*(RD+y) = 0

constraint vz nonnegative // z-direction vane limit
formula: ((HC+UVH)-z)*(z+HC) = 0

vertex
 1   0    0  (HC+BB) fixed constraint tankout // tank outline vertex
 2  RD    0    HC    fixed constraint tankout // tank outline vertex
 3   0   RD    HC    fixed constraint tankout // tank outline vertex
 4 -RD    0    HC    fixed constraint tankout // tank outline vertex
 5   0  -RD    HC    fixed constraint tankout // tank outline vertex
 6  RD    0   -HC    fixed constraint tankout // tank outline vertex
```

What it shows:

- These are the seam window constraints of this handoff, in Collicott's
  §19.2 product form. `xpv` keeps a vertex between the vane edge and the
  wall (VW <= x <= RD). `vz` keeps it in the axial window
  (-HC <= z <= HC+UVH).
- The tank is a Collicott §19.1 outline: `fixed` vertices on `tankout`, the
  apex at HC+BB and junction vertices at z = ±HC on the axes.

Names map to this handoff: VW = WV = 0.15, HC = ZC = 0.6, BB = DH = 0.5,
and HC+UVH = ZVT.

Not visible in the photo:
- lines 1–22: the parameters, `tankout`, any inside-tank constraint, and
  the vane-plane equalities;
- lines 46–160: the bubble, any quadrant locks and the procedures.

Assume nothing about the missing lines.

**Check UVH before Phase A runs.** Under D-198 the window top is
ZVT = 0.95, so UVH must be 0.35 (70% of BB). The class name might instead
mean the vent-cap height, 0.3·BB = 0.15. With that value, HC+UVH = 0.75 and
the formula would describe a different vane. If the user can share lines
1–22 or the handout's value, use it. Otherwise ask the user before running.

Use the class names and forms in the new hand file:
- RD, HC, BB, VW, UVH;
- `xpv`, `ypv`, `xnv`, `ynv`, `vz`;
- `tankout` for the outline.

Then the user can compare it line by line with the class file. Add a
Collicott-style tank outline: `fixed bare no_refine` edges on `tankout`,
coloured, and not part of the body. Exclude fixed outline vertices from the
audit and from `report` counts.

### Constraints

| Name (suggested) | Type | Formula | Carried by |
| --- | --- | --- | --- |
| tank (1) | global nonnegative | the existing three-branch formula | every vertex |
| `xpos`, `xneg`, `ypos`, `yneg` | nonnegative | `x = 0`, `-x = 0`, `y = 0`, `-y = 0` | sector locks: Q1 = xpos+ypos, Q2 = xneg+ypos, Q3 = xneg+yneg, Q4 = xpos+yneg. Put them on every facet, every interior edge and every non-seam vertex of that sector. |
| `xzero`, `yzero` | equality | `x = 0`, `y = 0` | seam elements in the ±y and ±x half-planes |
| `xpv`, `xnv`, `ypv`, `ynv` (radial window, class form) | nonnegative | `(x-VW)*(RD-x) = 0`, `(-VW-x)*(RD+x) = 0`, `(y-VW)*(RD-y) = 0`, `(-VW-y)*(RD+y) = 0` | seam elements of the +x, -x, +y and -y half-planes |
| `vz` (axial window, class form) | nonnegative | `((HC+UVH)-z)*(z+HC) = 0` | all seam elements |

Why each element carries constraints:

- A refined edge's midpoint inherits that edge's constraints
  (`src/modify.c` around line 997).
- New edges inside a refined facet inherit the facet's constraints
  (around line 1237).
- A polygon face that is fanned at load gives its centre vertex and spokes
  the facet's constraints (around line 175).

So interior sector edges must carry exactly the facet's two locks.
Equiangulation then swaps them, because `equal_constr` in
`src/trirevis.c` around line 1963 refuses to swap an edge whose constraints
differ from its facets'. Seam edges therefore never swap across a seam.
Vertex averaging (`V`) averages a constrained vertex only along edges that
carry all of its constraints (`src/veravg.c` around line 264). That should
make `V` safe again, but verify it with the audit before you rely on it.

The locks act as both the vane faces and the mesh partition. Each sector is
convex, so an edge or facet whose vertices are all in one closed sector
cannot cross a vane. That removes the thick plate, `vanerefine`,
`vanecheck`, VEPS/VLEN/VNEAR/VDEPTH/FMAX and the `abs`/`sqrt` crease
workaround. Try the default `constraint_tolerance` first. Record a reason if
you need a looser one.

Constraint names in element lists: check in `doc/datafile.htm` that named
constraints work in vertex, edge and face lists. If they do not, use
numbers.

### Seed: a diamond annulus with its corners on the vane half-planes

- The outer diamond has |x| + |y| = b and the inner diamond
  |x| + |y| = a, for -h/2 <= z <= h/2. The corners are on the four
  half-planes at r = a and r = b.
- Volume: 2(b² - a²)h = (1 - FILL)*VTANK. Start directly at fill 0.8. For
  example, a = 0.3 and b = 0.9 give h = 0.8145.
- Check the seed: a > WV; |z| < ZC; b < RD.
- The 16 seam vertices (4 per half-plane: (a, ±h/2) and (b, ±h/2)) carry
  that half-plane's equality, radial window and axial window constraints.
- The 4 rectangle edges in each half-plane are the seam edges, and carry
  the same constraints.
- Each sector has four quadrilateral faces (outer, inner, top, bottom)
  between its two seams. They are fanned at load, as in
  `fe/vanetank-ring.fe`, and carry that sector's locks.
- Orient every face outward: outer faces radially out, inner faces toward
  the axis, top +z, bottom -z.

### Procedures

Keep the existing procedure names and CSV columns so that later comparisons
line up:

- `relax`, `setfill`, `rampbond`, `setbond`, `report`, `csvheader`,
  `sweep`, `kickrelax`, `gomesh`.
- Remove `vanerefine` from `relax`, `setfill` and `rampbond`.
- `gomesh` uses global refinement with `g` and `u`. Add `V` only after the
  audit shows that it is safe.
- `explore` pushes only along +z (label "vent") and -z ("outflow"), plus the
  unpushed start ("seed"). Drop the y and diagonal pushes, because the
  off-centre case is out of scope.
- Keep the column `v_on_vane` and redefine it: the number of vertices with
  an active sector-lock or window constraint.
- Replace `vanecheck` with an audit procedure (for example `sectorcheck`).
  It prints counts of:
  - vertices that violate any of their constraints by more than 1e-8;
  - vertices that carry no lock and no seam constraint (remark 2: every
    element must belong to a space);
  - facets with area <= 1e-12 (the old ring failure);
  - the ratio of longest to shortest edge, and of largest to smallest
    facet area. Collicott ch. 8 says to keep these within one order and
    two orders of magnitude.

### Orientation check (remark 1)

- At load, the body volume equals the target, and is positive.
- `set facet backcolor red`: with the bubble rotated, no red is visible.
  Check this once in the GUI too: load the file in a real window, turn on
  Orientation tint, and save a capture.
- Repeat after `gomesh` and after the last fill.

### Runs (fix tolerances at the first run)

1. Bo 0: `gomesh`, `csvheader`, `sweep(0.80,0.20,0.05)`.
2. Fresh session: `gomesh`, `setbond(0.3)` along +y, the same sweep.
3. At fills 0.8 and 0.5, at Bo 0 and Bo 0.3: `explore` (vent and outflow).
   The liquid centroid z over the three starts is the "range".
4. Mesh study at fill 0.5, Bo 0: one more global refinement. Record the
   relative change in energy and in liquid centroid z.
5. Remark 4 diagnostic, not acceptance: fills 0.1 and 0.9 at Bo 0 with the
   audit. Then compare one extreme run with the locks removed, to show the
   overlap that the locks prevent.

### Phase A acceptance (propose bounds; the user approves them)

- Every 20–80% row converges before the step cap: relative energy change
  < 1e-7 over 10 steps, as `relax` already uses.
- The audit is clean on every row: zero violations, zero vertices without
  a space constraint, zero degenerate facets, and spreads within Collicott's
  guide.
- Bo 0 symmetry: the liquid centroid has |x| and |y| < 1e-3 RD. The tank, the
  vanes and the seed are symmetric under a 90° turn about z.
- Bo 0.3 along +y: gas centroid y > 0 and liquid centroid y < 0.
- The ring's area is at least the free-sphere area at the same volume
  (5.3806 at fill 0.8).
- The mesh-study change is small enough to justify the gate tolerances
  (Task 11 uses energy 0.5% and centroid 0.01 RD).

Record the compact results in `planning/fluid/validation/PT2-ring-phaseA.md`:
- the settings;
- one table per Bond number (fill, steps, facets, area, energy, gas and
  liquid centroid, audit counts);
- the explore table;
- the mesh study;
- the extreme-fill diagnostic;
- the hashes of the model and command files.

**STOP.** Report to the user and wait for approval of the Phase A numbers
and bounds.

## Phase B: records (after the Phase A stop)

- **New decision (allocate the next unused ID):** ring only (decision 1, superseding D-199's both-topology
  requirement); vertical = z (decision 2); P15 waits for the hand reference
  (decision 4). Quote the user's answers.
- **New decision (allocate the following unused ID):** zero-thickness vanes (decision 3: the homework models the
  plates without thickness) with sector locks and a seam seed, for vanes
  whose plane contains the copy axis. This supersedes PT-4 and PT-6 for
  those vanes. The existing thick-plate mode stays for other obstacles.
  Name what becomes history: the box seed's gates, the V3–V15 thick-plate
  evidence and the 2026-10-14 reference numbers.
- Update the plan (header, PT-4/PT-6 note, Task 11 check 3, Tasks 15 and 16),
  `STATUS.md`, `PT2-geometry-restart.md` (a superseded note pointing here),
  and `reference/collicott-guide/ch19-tanks-pmds.md` and `gates-and-gaps.md`
  once the files are renamed.

The original proposed D-203/D-204 identifiers were provisional. D-203 is now
allocated to the separate constraint-display repair; do not overwrite it.

## Phase C: generator and GUI (after Phase A approval and the zero-thickness decision)

Design this before you code it, and show the user the design if it changes
a public structure.

1. **Obstacle model.** Add an explicit zero-thickness mode to the Obstacle
   role, beside the thick plate. Write the JSON key only when it differs
   from the default, so old designs round-trip byte for byte. Only accept
   it when every copy's plane contains the copy axis and each sector angle
   is <= 180°, so each sector is convex. In each half-plane, the window
   (container section minus the vane outline) must be one convex region;
   otherwise refuse with a diagnostic. The homework window is a convex
   rectangle clipped by the convex tank.
2. **Constraints.** Emit the sector locks: shared half-spaces when copies
   come in opposite pairs, giving four for the homework. Emit one plane
   equality per copy plane, the window inequalities per half-plane, and the
   global containment. Count them against the 20-constraint limit and
   MAXCONPER.
3. **Per-element tags.** Today `freebody.cpp` attaches constraints only
   globally, or to every element of a body. `MeshVertex` and
   `MeshTriangle` have no per-element constraint tags. Add tags so that the
   emitter can give:
   - seam vertices and edges their half-plane's constraints;
   - each sector's facets, interior edges and vertices that sector's locks.

   Reuse the per-element attachment that guards already use in
   `generator.cpp`.
4. **Seed.** Use a ring seed whose corners lie on the copy half-planes,
   with n sectors for n copies, as in Phase A. Keep the current ring
   (turned off the planes, D-199) unchanged for thick-plate designs. Add an
   exact orientation check that works for a torus: each directed edge is
   used exactly once in each direction, together with the volume check.
5. **Program.** For zero-thickness designs, do not emit
   `fluid_obstacle_refine` or `fluid_obstacle_guard`. Emit the Phase A
   audit. Keep the `FLUID_SWEEP` line format unchanged, and put the audit
   failure count in the existing crossings column, so P14's table, banner
   and CSV keep working. Update the banner text and the Results note
   "Obstacle volume ignored" for zero thickness.
6. **Display.** The constraint-surface preview (D-197) would draw the sector
   lock planes as whole planes. Check what it shows, and make it show the
   vane outlines (the design already draws the plates), not the lock
   half-spaces.
7. **Reference files.** Make `fe/vanetank.fe` the accepted Phase A model.
   Delete `fe/vanetank-ring.fe` and `fe/vanetank-zero-thickness.fe`; git
   history keeps them (`3d2cbedd`). Then update the tests and route that
   read them: `test_seedmesh` (`compareHandSeed`), `test_tankphysics`,
   `test_containment`, `verify_tankreference.cpp`,
   `verify_constraintsurfaces.cpp`, and the seed comparison in
   `seedmesh.cpp`.
8. **Remove the off-axis box from the homework path** (template, gates,
   tests). The generic `seed_mesh=box` feature may stay.

Validation: unit suites for every changed unit; `evolver-gui-unit`; the
affected real-window routes at factors 1, 1.5 and 2; CLI smoke. Record the
evidence under `planning/gui/validation/pt2-ring/`.

## Phase D: Task 11 gates, ring only (checkpoint PT2)

- Freeze V16 settings before running. Gates 1 (zero-g sphere) and 2 (Bo 5
  containment) still apply and passed before; rerun them on the final
  build.
- Gate 3: the generated model against the hand `fe/vanetank.fe` (ring) at
  fills 0.8, 0.5 and 0.3, Bo 0 and Bo 0.3 (+y). Energy within 0.5% and
  bubble centroid within 0.01 RD. Both audits clean. The tolerances may
  change only with the recorded Phase A reasoning.
- Gate 4: replay to 1e-12 relative energy.
- Write `PT2.txt` with compact numbers. **STOP** for the PT2 checkpoint
  approval.

## Phase E: Task 15, then Task 16

- Template `15-propellant-tank.fe`:
  - DomedTank R 1, L 1.2, aspects 0.5/0.5;
  - Obstacle sketched on XZ with the 8-corner outline, zero-thickness mode,
    4 copies about Z;
  - the Gas ring seed with its corners on the vane half-planes, at angle 0
    against the tank;
  - Bond 0 and settling direction -y;
  - sweep 0.8 to 0.2 by 0.05 with pushes none, +z and -z;
  - Results plot column Liquid centroid z by default.
- User guide "Propellant tanks" section:
  - film-separated bubbles and containment;
  - zero-thickness vanes, sector locks and seams (why the seed vertices
    start on the vane planes);
  - the orientation check with Orientation tint;
  - dimensionless designs with Bond;
  - the sweep and the vent/outflow range;
  - a pointer to `fe/vanetank.fe`.
- Task 16 route: update "5 global constraints" to the new constraint
  layout, and the crossings checks to audit checks. Add an Orientation tint
  capture. Then **STOP** for screenshot approval.

## Report format at each stop

- What changed, with file links.
- The checks actually run, with exact counts.
- What is NOT RUN, and why.
- The open decisions.

Say plainly when a gate fails, and keep the failed numbers.
# Zero-vane continuation (2026-10-17)

Template15 is authored through production Design controls; see
[the workflow](../../../gui/user-guide.html#fluid-zero-vanes). The accepted
reference remains PT2-ring-phaseA-V25-results.md and ZV1.txt; unresolved fills,
vertical pushes and the full mesh study remain explicit limits.

Phase B rename of fe/vanetank.fe and fe/vanetank-ring.fe is deferred to Task22's
consumer inventory/follow-up. No rename or deletion is authorized by Task20.
Consumers include gui/verify_constraintsurfaces.cpp, verify_tankreference.cpp,
tests/test_seedmesh.cpp, tests/test_tankphysics.cpp and comments in
tests/test_containment.cpp and fluid/seedmesh.cpp. Keep both historical files
until consumers have an explicit migration and equivalent validation.
