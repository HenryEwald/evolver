# G-CAD2 pinned meniscus over a hole (D-259 Task 19): PASS

Plan section 6: a planar wall with a circular Cut of radius a, rim
`pinned`, zero gravity, liquid volume V spanning the hole; after refine 3
and convergence the cap height h satisfies V = pi h (3a^2 + h^2) / 6
within 1e-3 relative, and every rim vertex lies on both constraints within
1e-8 (design units).

Produced 2026-12-07 on Windows by `gui/tests/test_cadgate2.cpp` (suite
`cadGate2PinnedHole`) with the TDM-GCC 10.3 CLI:

    EVOLVER_CAD_GATE_CLI=bin/evolver.exe EVOLVER_CAD_GATE_DIR=planning/gui/validation/cad-import evolver-gui-unit cadGate2PinnedHole

- Design (mm): 60 x 60 x 5 plate wall; a R 10 circle extruded 30 mm from
  z = -10 as a Cut with a pinned rim; a liquid column R 10 x 8 standing on
  the hole (V = 800 pi mm^3); gravity off.
- The generator turns the pinned rim into a parametric circular boundary
  (the circle where the plate's top plane meets the tool's cylinder), so
  rim vertices are on both surfaces by construction. The hole on the
  plate's underside is reported as a pinned rim the liquid does not reach.
- `pinned-hole.fe`, `pinned-hole.cmd` (g 50, r, g 50, r, g 100, r, g 200,
  V, g 200, hessian, hessian) and `pinned-hole.log`: the engine run.
- `g-cad2-summary.txt`: h = 11.2535 mm; pi h (3a^2 + h^2)/6 against V:
  relative 2.5e-4; rim vertices (256) within 3.0e-15 mm of the circle
  radius and 2.3e-15 mm of the plane.

Rim vertices carry the circle boundary rather than two level-set
constraints (the pinned-ring path the generator already had); the result
is the same contact line, exact to round-off.
