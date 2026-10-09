# R6 Constraint-role gate (Task 56): settings fixed before the first run

Gate (RD-13): a drop on a Constraint plane with the user energy
`e1 = -cos(theta)*y` has the same energy as the Wall role's sessile drop.

- Wall fixture `wall-drop.fe`: `sessileDesign(60, gravity off)`: a 10x10x1 mm
  Plate Wall, a 1 mm Box drop of water in air, contact angle 60 degrees,
  mesh target 0.2 mm, 2 refinements x 100 iterations, tolerance 1e-12.
- Constraint fixture `constraint-drop.fe`: the same design with the Plate role
  Constraint, no contact angle, runtime design parameter
  `theta = 1.0471975511965976` (60 degrees in radians) and
  `dims.e1 = -cos(theta)*y`.
- Both fixtures are exported by `evolver-gui-unit constraintRoleLiquid`
  (`EVOLVER_R6_CONSTRAINT_FIXTURES`), unedited. Each `.fe` first line carries the design id and SHA-256.
- Schedule (`gate.cmd`, identical for both): the generated `fluid_solve`, then
  two blocks of `g 500`; `total_energy` printed after each.
- Tolerance: relative energy difference `abs(a-b)/max(abs(a),abs(b),1e-300)`
  <= 1e-6 at each checkpoint. A fresh second process must reproduce each
  fixture's final energy to 1e-12 relative.
- Not widened after any run.
