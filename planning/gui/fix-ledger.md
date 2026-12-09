# Fix ledger

Tools, controls and features found non-functional or unusable, recorded for
a later session (D-258). Agents add entries with the MCP tool
`issue_record` or, while working in the repository, by editing this file.
Users add entries with Report broken on a control's help card. Recording
does not mean fixing in the same session. Each agent session lists the
entries it added under "Recorded for fixing" in its session summary.

The next session reads the open entries first. A fix sets `Status` to
`fixed` and adds the commit and the validation link.

Open rows of the UI sweep stay in
[validation/ui-sweep/bugs.md](validation/ui-sweep/bugs.md) and are not
copied here.

## Entry format

```
### FIX-nnn: <control or tool id>: <one-line symptom>

- Date: YYYY-MM-DD
- Build: <executable and build date or commit>
- Kind: broken | unusable | wrong-doc
- Tried: <what was done, exact command or clicks>
- Observed: <what happened, with exact error text>
- Expected: <what should happen, and the source that says so>
- Workaround: <what was used instead, or none>
- Session: <agent session or "user">
- Status: open | fixed (<commit>, <validation link>)
```

## Entries

### FIX-001: generator (Cylindrical tank): rotation round-off written into constraint formulas

- Date: 2026-12-06
- Build: evolver-gui-unit, Linux scratch harness, branch cad-import (D-259 Task 8)
- Kind: broken
- Tried: generate `09-tank-ring.fe` and run `g 200` with the CLI (`gui/tests/test_cadgate1.cpp`, raw template run)
- Observed: `constraint 1 convex formula: 0*x+1*y+6.123233995736766e-17*z=...` (cos 90 degrees); the same datafile with that coefficient written as 0 ends `g 200` at energy 1.6079892709 instead of 1.6044707226 (0.22 percent), because this start is unstable
- Expected: a rotation by a multiple of 90 degrees writes exact 0 and 1 coefficients, so the datafile does not depend on floating-point round-off
- Workaround: G-CAD1 writes coefficients below 1e-15 as 0 in both datafiles before the engine runs
- Session: D-259 cad-import session
- Status: open

### FIX-002: recognise (thin extrusions): arc walls fitted as spheres, fillet strips absorbed by planes

- Date: 2026-12-07
- Build: evolver-gui-unit, pinned Windows kit, branch claude/wizardly-edison-7uvaz8 (D-259 Task 15)
- Kind: broken
- Tried: `Cad::recognise` on `gui/tests/data/cad/bracket-binary.stl` (the bracket outline extruded 10 mm, arcs every 5 degrees), default options, mesh in metres
- Observed: the R 30 top arc wall is recognised as `sphere|30000,190000,5000|30414` and the R 14 fillet as two spheres R 14.866 plus two cones; the y = 38 and x = 60 planes take part of the fillet (residual 2.2e-5 m). With only two vertex rings, a sphere centred at mid-thickness passes through every vertex of a short cylinder, and the triangle normals stay within the 8 degree region test
- Expected: two cylinders (R 30 and R 14, axis +z) and planes that stop at the tangent lines, as for the vessel shell (plan 4.3: the simplest surface under the tolerance; normals should separate a cylinder from a sphere)
- Workaround: Section to sketch snaps only exact (STEP/IGES) faces, so the section follows the tessellation
- Session: D-259 cad-import session, Task 15
- Status: partly fixed (CAD import review session: a sphere fit whose triangle normals are all perpendicular to one direction is a ruled region and is dropped, so the R 30, R 14 and R 10 arcs are cylinders; unit suite recogniseThinExtrusion. Planes taking part of the fillet are not rechecked)

### FIX-003: --verify-design-commands: crashes when INSPECT > Section is not on the ribbon

- Date: 2026-12-08
- Build: evolver-gui, pinned Windows kit, branch claude/wizardly-edison-7uvaz8 (D-259 Task 30)
- Kind: broken
- Tried: `evolver-gui.exe -qwindowgeometry 1600x960+-4000+-4000 --engine bin/evolver-engine.exe --model fe/cube.fe --directory . --verify-design-commands <dir>` with the DESIGN ribbon folding INSPECT into its menu
- Observed: "FAIL visible enabled ribbon action viewport.section", then the process ends with a segmentation fault (exit 139) and no RESULT line: `gui/verify_designcommands.cpp` reads `shell.designSectionPanel->section()` without checking that the panel exists
- Expected: the route records the failure and goes on (or returns 1) without dereferencing a null panel
- Workaround: the ribbon now keeps INSPECT expanded at 1600 px (D-259 Task 30), so the route passes
- Session: D-259 cad-import session, Task 30
- Status: fixed (the null check in `gui/verify_designcommands.cpp`, CAD import review session)

### FIX-004: Design Save and Apply: an imported part alone saves as an empty .fe and Apply ignores it

- Date: 2026-12-08
- Build: evolver-gui, pinned Windows kit, branch claude/wizardly-edison-7uvaz8 (after D-259 Phase W)
- Kind: broken
- Tried (user): import `whole-sans-barbs.stl` into a new design, Save as `Downloads/Untitled.fe`, Apply and evolve
- Observed: `Untitled.fe` is 0 bytes (only `Untitled.refs/` was written); reopening loses the reference. Apply said only "This design is empty", and Convert body refused the part ("neither axisymmetric nor prismatic") even with Prismatic chosen. Re-importing the same file gave 250 to 266 recognised faces from run to run. A liquid that touches no converted wall generated a free drop with no message
- Expected: Save keeps the reference; Apply and Checks say a reference is display only until converted; recognition is repeatable; a chosen class converts the main part; a wall the liquid never touches is reported
- Workaround: none
- Session: CAD import review session
- Status: fixed (see the commit "CAD import: save references, repeatable recognition, Convert body fallbacks"; unit suites designReferencesOnlySaves, recogniseDeterministic, curveFitStraightRuns, bodyConvertTrough)

### FIX-005: Convert body (axisymmetric): no way to put liquid against the converted Revolve wall

- Date: 2026-12-08
- Build: evolver-gui, pinned Windows kit, branch claude/wizardly-edison-7uvaz8
- Kind: unusable
- Tried: Convert body on `vessel-binary.stl`, then Place fluid; `--verify-cad-body` adds a Sphere drop R 20 at z = 80 inside the R 60 vessel
- Observed: Place fluid offers only Tube walls (Extrude), so a Revolve wall gets no drop, plug or fill. The route's drop touches no wall: generation now warns "the liquid Drop does not touch Converted wall", and the route passes with the wall absent from the model. A fill needs a Revolve liquid whose profile shares the wall's curve (as `13-spline-tank.fe` does), and the R 12 knuckle is a torus face, which exact walls cannot wet
- Expected: a Fill command for a converted Revolve wall (fill height or volume), with the wall as a level-set representation where it has torus faces, and the route solving with the liquid against the wall (G-CAD3 Apply half)
- Workaround: Prismatic parts convert to Tube or solid Extrude walls; place a primitive (for example a Spherical cap) exactly on a converted plane face
- Session: CAD import review session
- Status: fixed (FIX-005 session). Fill tank accepts a 360 degree Revolve wall of an open profile: the fill is a Revolve liquid on the wall's sketch (`fill_of`, `fill_height`, `fill_fraction`) whose profile is the wall's own chain up to the fill height, so every wetted face lies on a wall face; editing it reopens Fill tank. Torus faces are wetted through their profile (Level-set; Exact is refused). Found on the way: seam integrals of revolved (patch) faces used the two-ring tank sign and straight chords, which put the vessel fill's start volume 26 % off; they now follow the patch orientation and curve (start volume within the mesh's chord error, 5e-4). Convert body no longer leaves the shell a cone with k 1e-9: arc ends are put on their circle and near axis-parallel or axis-normal lines are made exact. Validation: unit suite bodyConvertFill (pi R^2 dh between shell heights to 1e-12; engine half with EVOLVER_CAD_GATE_CLI: shell level at the fill height with energy pi R^2, knuckle start volume and torus wetted area equal to the analytic zone area to 1e-5); `--verify-cad-body` now fills the converted vessel through Fill tank and fails on a "does not touch" warning. Not validated: a level free surface on the knuckle is not a stable minimum at zero gravity (the meniscus climbs at lower energy), so the knuckle has no converged known-solution gate
