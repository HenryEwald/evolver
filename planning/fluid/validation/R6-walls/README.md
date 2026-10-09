# R6 wall physics gates (Task 54)

This directory records the pinned Windows CLI runs of Task 53's generated wall
representations. The GUI is only a fixture exporter. The CLI is the numerical
authority. `settings.json` was written before the first numerical run; neither
the numerical schedule nor its tolerances were changed afterward.

## Reproduce

From the repository root in PowerShell, using the existing pinned build caches:

```powershell
$env:PATH='C:/Users/Henry/TDM-GCC-64/bin;'+$env:PATH
cmake --build build-native --parallel 2
$env:PATH='C:/Qt/Tools/mingw1310_64/bin;C:/Qt/6.8.3/mingw_64/bin;'+$env:PATH
cmake --build build-21-gui --parallel 2
$env:EVOLVER_R6_WALL_FIXTURES=(Resolve-Path planning/fluid/validation/R6-walls).Path
build-21-gui/gui/bin/evolver-gui-unit.exe wallPhysicsFixtures
Remove-Item Env:EVOLVER_R6_WALL_FIXTURES
py -3.14 planning/fluid/validation/R6-walls/run-gates.py
$cli=(Resolve-Path build-native/bin/evolver.exe).Path
cmake "-DEVOLVER_EXECUTABLE=$cli" -P scripts/smoke.cmake
ctest --test-dir build-21-gui -R gui-unit --output-on-failure
git diff --check
```

The fixture export is optional. Replaying the committed `.fe` files preserves
the exact recorded design/provenance IDs. Re-exporting allocates new authoring
IDs and writes new hashes, while retaining geometry and solver settings.
The harness exits nonzero if any physics gate fails. Each process runs
`build-native/bin/evolver.exe -x -f <fixture>.cmd <fixture>.fe`, with EOF on stdin
and `EVOLVERPATH=<repository>/fe;<repository>/doc`. `results.json` records argv,
exit codes, checkpoint energies, volume targets, mesh counts, residuals,
replay differences, solver drift, engine errors and gate outcomes.

## Fixtures and schedule

`wallPhysicsFixtures` in `gui/tests/test_wallrepresentation.cpp` reuses the
existing Task 53 `cylinderDesign` and `splineDesign` factories. Each saved
`.evfd` is the source document; the `.fe` first line carries its design ID and
SHA-256. `provenance.json` records the generated files, source documents and
pinned CLI binary hashes. No hand-edited generated geometry or integrands.

The cylinder is radius 1 m, height 3 m, initial fill height 1 m, with 60 degree
wall contact and gravity disabled. The spline is the existing open revolved
cubic wall / closed liquid profile fixture about the Z axis, with gravity
direction (0.3, 0.4, -0.8660254037844386); its default contact is 90 degrees.
All generated fixtures have mesh target length 0.2, three refinement rounds,
100 study iterations per stage, and study tolerance `1e-12`. The unchanged
production generator also emits contact refinement, equiangulation/averaging,
final `go 40`, and convergence with a limit of 2000 steps. Every generated
fixture then runs two fixed `g 500` blocks, with checkpoints before/between/after.
No additional mesh refinement is applied to one representation alone.

Cylinder Exact is the reference for Level-set and Boundary; all three pairwise
energies are compared at `1e-6` relative. Spline Level-set is the reference for
Boundary at 0.5 percent. These are comparisons to production reference
datafiles run in the real engine, without claiming an independent analytical
solution. Fresh, independent CLI processes start from each original `.fe` and
repeat the complete command file, with `1e-12` relative energy tolerance.

The Task 50 spike uses byte-identical copies of the historical corrected
`tankex-constraint.fe` and `tankex-boundary.fe`, and its original
`schedule.cmd` simulation commands. Tolerance remains `1e-6` relative. Its
historical Linux FAIL is context; this directory contains actual Windows runs.
Auto spline fallback remains Level-set; no product default is changed.

Relative differences use `abs(a-b)/max(abs(a),abs(b),1e-300)`. Additional
diagnostic limits, also fixed before the first run, are `1e-8` for relative
energy drift across the final two checkpoints and `1e-8` absolute for volume
and emitted dimensionless constraint residuals. Equality residuals are absolute
formula differences; inequalities measure only violations; Boundary vertices
are additionally checked against the wall's implicit guard. These diagnostics
do not widen the required representation or replay tolerances.

## Retained attempts

`python-alias-failed.txt`: the Windows Store `python` alias was unavailable;
the installed Python 3.14 launcher `py` was used.

`smoke-relative-path-failed.txt`: an unquoted relative `-D` executable argument
was misparsed; the absolute quoted command above passed.

`concurrency.txt`: the first harness used two workers. Its verified supervisor
PID was stopped while both independently started Exact CLI children continued
untouched; Windows handles retained their exit status. The remaining twelve
processes were started concurrently. No numerical settings were changed.

`spike-*-diagnostic-failed.txt`: the full spike simulation completed, then a
read-only residual print failed because `TR` is a datafile preprocessor macro
and is unavailable in the command file. All four transcripts are retained.
`residual-probe.*` confirms the diagnostic correction: the fixed spike radius
literal `1`. The unchanged spike simulation was repeated in four fresh CLI
processes; `corrected-spike-runs.json` and `spike-diagnostic-rerun.txt` record
their successful exits. This correction changes no simulation command.

Failed generated spline solves remain recorded as ERROR/FAIL. They do not
count as accepted wall physics or as successful `1e-12` fresh replay gates.
No source, bridge, protocol, JSON compatibility, product UI or dependency
change is part of this task.

The first six cylinder attempts completed the physics schedule, then a
harness diagnostic called the generated procedure as `fluid_report;` instead
of `fluid_report();`. The original attempts/command files are archived; the
corrected six full runs retain the same numerical schedules and original
datafiles. All seven load-only reporting/residual probes passed before these
full reruns started. The harness now requires that validation before expensive
runs. `cylinder-observer-rerun.txt` and `corrected-cylinder-runs.json` record
the corrected attempts. An unused constraint's empty-set `max` value `-1e38`
is marked N/A in results, rather than treated as a measured negative residual.

Authentic CLI warning transcripts and copied historical reference files have
trailing whitespace. The standard diff check is recorded as failing on those
raw artifacts. A separate exact-path check of code, harness, documentation and
design JSON passes. The five generated `.fe` files separately fail only for
the production emitter's terminal blank line, which is preserved. No whitespace
policy or repository attributes were changed to suppress the standard failure.

`validated-original-bytes.zip` preserves original source/datafile/command/CLI
text bytes; `validated-original-bytes.json` records every original hash and
staged Git blob hash. `core.autocrlf=true` normalizes 62 of these 73 text
artifacts in the index. Checkout newline conversion may also change file-byte
hashes; use the archive for the exact CLI-validated originals. Archive CRC,
all member hashes, actual bytes, provenance, staged normalization and all five
design-header hashes pass `archive-validation.txt`. No newline or terminal
blank-line normalization was applied to validated originals.

Fix round 1 adds a separate `fix-round1/` confined spline tank: a 3 mm
sidewall, 1 mm fill, physical Plate floor and 0.25 mm initial mesh. The new
common schedule was fixed before solving (one refinement, 100 iterations,
1e-12 generated convergence; then g 200 / g 200). The original fixtures,
settings, transcripts and generated schedules remain unchanged.

Boundary contact vertices cannot carry constraints (RD12 and the native
manual); the floor guard applies to other liquid vertices. Every checkpoint
requires all-vertex floor residuals, contact axial-domain observations and,
for Boundary, cubic parameter-domain observations. Both initial load-only
probes validated every reporting tail before four independent full solves.
All contacts remain well inside the wall domain. This is evidence for the
tested wet range, without general endpoint confinement outside that range.

The new native CLI first/replay energies match exactly, with finite complete
observations, zero volume/floor/domain residuals and passing convergence.
The confined comparison still FAILS: Level-set 0.08464007546962382 versus
Boundary 0.0851830036644669, relative 0.00637366812024686 > 0.005. Level-set
prints 393 zero-area facet warnings per run; Boundary prints none. The spline
family remains unaccepted. Original cylinder/spike comparison failures and
the original spline ERROR attempts remain explicit concerns.

`observations.py` now rejects missing/nonfinite/duplicate observations,
undeclared empty aggregates and engine ERROR records. Named residuals from
both first and replay runs are required. `test-observations.py` uses actual
native transcripts and mutations, including replay failures and domain
violations. `fix-round1/reassess-original.py` reassesses existing logs only:
18 PASS / 10 FAIL, with every original family still unaccepted. New confined
results contain 14 PASS / 2 FAIL. No numerical core, boundary cubic, protocol,
bridge, product UI, dependency or JSON compatibility change is included.
