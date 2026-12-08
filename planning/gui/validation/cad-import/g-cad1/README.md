# G-CAD1 face conversion is exact: mesh half (D-259 Task 8)

Plan section 6: write a tank template's wall as a mesh, import it, convert
every wall face to a Patch, Generate; the constraint lines match the
template's after numeric normalisation (1e-9 relative), and `g 200` energy
and body volumes match within 1e-8 relative. The STEP half follows the
STEP helper (Tasks 11-13).

Produced by `gui/tests/test_cadgate1.cpp` (suites `cadGate1CylinderTank`,
`cadGate1DomedTank`) on Linux (scratch harness, Qt 6.4.2; Surface Evolver CLI
built from this tree), with

    EVOLVER_CAD_GATE_CLI=<evolver CLI> EVOLVER_CAD_GATE_DIR=<this folder> evolver-gui-unit cadGate1CylinderTank

## Cylindrical tank (`09-tank-ring.fe`): PASS

`cylinder-tank/`:

- `cylinder-tank-wall.stl`: the template wall (floor disk, inner floor
  annulus, shell, outer ring) as an ASCII STL in design units, 17 digits.
- Import as the dialog does: read, heal (one closed body), scale to SI,
  recognise: 5 faces, 3 planes and 2 cylinders.
- The scripted conversion (canonical axis with the largest component
  positive, axis point nearest the origin, circle loops snapped and stored
  as arcs) replaces the CylinderTank with five Patch walls in the template's
  face order; contact angles are copied to each Patch.
- Constraint blocks: 12 lines each, equal after normalisation (1e-9).
- `template.*` and `converted.*`: datafile, commands (`g 200`, energy,
  body volumes) and transcript of each engine run.
- `g-cad1-summary.txt`: energy and volume agree exactly (relative 0).

Normalisation for the engine runs: both datafiles have every constraint
formula coefficient below 1e-15 written as 0. The template writes
cos(90 degrees) = 6.1e-17 as a `z` coefficient of its floor planes where the
converted Patch writes 0, and this start is unstable under `g 200`: that
round-off alone moves the energy by 0.22 percent (the template with only
that term zeroed reproduces the converted run bit for bit). The raw
template run is kept as `template-raw.*` and in the summary.

## Domed tank: import half only

`cadGate1DomedTank` builds the Domed tank of `tests/test_tankphysics.cpp`
with hemispherical domes, writes its wall as an STL, imports and
recognises it (1 cylinder, 2 spheres; every wall face has its recognised
face) and converts it. Not run further:

- The shipped Domed tank template (`15-zero-vane-tank.fe`) has spheroid
  domes (aspect 0.5), which no Patch surface type represents.
- A Domed tank generates only as a filled container, through the
  generator's whole-tank containment path; converted faces cannot express
  that path, and a drop on a dome is refused for the DomedTank itself
  ("no support"). The engine half needs containment by a closed set of
  Patch faces, which is outside Task 8.

## STEP half (D-259 Task 12, Windows pinned kit): PASS

`cylinder-tank-step/`, produced on 2026-12-07 by suite
`cadGate1CylinderTankStep` with the TDM-GCC 10.3 CLI `bin/evolver.exe`:

- `cylinder-tank-step-wall.step`: the same wall written by
  `evolver-cadimport --make-cup` as an exact B-rep (solid cylinder less the
  bore), millimetres.
- Import through the helper: 5 exact faces (3 planes, 2 cylinders),
  residual 0, closed mesh. Each template face is matched by its surface.
- Constraint blocks equal after normalisation; `g 200` energy
  1.6069301164361482 and body volume 0.6 agree with the template run
  exactly (relative 0). `g-cad1-summary.txt` has the numbers.
