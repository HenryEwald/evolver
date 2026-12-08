# G-CAD3 body conversion (D-259 Task 23): PASS

Plan section 6: the revolved vessel fixture (lid, R 60 shell, R 12
knuckle, R 120 dish) through Convert body gives one Revolve wall whose
cavity volume is within 0.1 % of the source and whose deviation is at most
the fit tolerance (0.05 mm); Apply and solve run with 0 Checks issues.

Produced 2026-12-07 on Windows (pinned kit, OCCT 7.8.1 helper):

- Geometry half: `gui/tests/test_cadgate3.cpp` (suite `cadGate3Vessel`),
  `g-cad3-summary.txt`. The STEP vessel, read at 0.005 mm chord accuracy
  so its mesh volume is the part's to about 0.01 %: one Revolve wall of
  2 lines and 2 arcs on the exact surfaces; vertex deviation 1.2e-5 mm
  max; cavity volume relative to the source mesh 6.5e-5 (limit 1e-3).
  The STL vessel (72 segments) converts into the same wall (cavity volumes
  equal to 1e-11 relative); against its own polygon volume it reads 0.142 %
  more, which is the chord deficit of its tessellation, not a conversion
  error (reported with a 2e-3 limit).
- Engine half: route `--verify-cad-body` (`../task-23/checks.txt`, real
  window off the desktop, 100% and 200%): both vessels converted through
  DESIGN > INSERT > Convert body in one Undo step, INSPECT > Deviation
  numbers as above, then a drop in the STEP-converted vessel with zero
  gravity: Checks 0 issues, Generate, Preview, Apply and `g 20` in the
  real engine.

The profile is put on the recognised (STL) or exact (STEP) surfaces after
fitting: lines onto the shell cylinder and lid plane, arcs onto the
knuckle torus and dish sphere, shared ends re-intersected, axis points
fixed.
