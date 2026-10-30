# Task 9 setup correction

2026-10-30, authorized by the user's request to fix Task 9's setup. BASE
`d62a844da8d65c73f0b9d087961d0b170688831c`. Ruling R-24 supersedes the
blocking reference assumption in R-23; the original failed results in
[checks.txt](checks.txt) remain failed historical evidence.

The mandated CC-4 Content field stays unchanged. For a z-axis prism it is
`F = z (x nx + y ny) (ny, -nx, 0) / 3`. It gives the correct smooth-wall
flux. Its extension inside a straight contact chord is normal dependent;
on the slot it does not yield exactly the volume of the inscribed polygon.
Brakke gap energy adds no volume. Substituting polygon volume or adding a
gap-volume term would change the stated engine model.

The corrected card keeps the reference-accuracy threshold at **1e-9
relative**, but uses an independent closed-form reference for the field
actually required by CC-4. The exact polygon-volume check remains as a
centred-circle control, where it is valid. The old slot/polygon equality
is explicitly superseded as an incorrect reference, not reclassified as
passing. Requested-volume **1e-3 relative** and fresh-CLI energy replay
**1e-12 relative** are unchanged.

Include every profile segment join in sampling. Divide each segment into
`ceil(N * segment_length / perimeter)` intervals, initially
`N = max(24, ceil(perimeter/h))`. Halve the sampling interval and remesh
until the seed's field-based volume meets the requested-volume tolerance,
with at most eight refinements and the existing 200000-facet limit. Report
failure explicitly if those limits are reached. Neither requested volume
nor `ell = V / prismArea(host)` changes. The fixture is a slot with AR 1.5,
perimeter 2 pi, target V = 2 and h = 0.1; its first two join-aligned samples
have 64 and 128 intervals. The former misses the target tolerance; the latter
resolves it. This sampling rule uses profile segments, not tube-specific
names, and also works for single-segment circles and ellipses.

For the independent reference, let `q(t) = q0 + t d` on a circular cap of
centre C, where `d = b-a`, `q0 = a-C` and `0 <= t <= 1`. Set
`K = cross(q0,d)`, `A = d.d`, `B = 2 q0.d`, `D = q0.q0`,
`m = C.d`, `n = C.q0`, and `S = sqrt(4 A D - B^2)`. At z = 1:

```text
integral F.dx = -K/3 * (1 + I)
I = m/(2 A) log((A+B+D)/D)
    + (n-m B/(2 A)) * 2/S * [atan((2 A+B)/S)-atan(B/S)]
```

On a horizontal flat the integral is simply `-cross(a,b)/3`. Each chord
lies within one segment because joins are sampled. For the bottom CCW
loop, sum these primitives to J and compute its signed polygon area Ap.
The symmetric free caps contribute `Ap*ell/3`, and the missing wall loops
contribute `-ell*J`, so the reference is `ell*(Ap/3-J)`.
This uses neither `prismField`, numerical quadrature nor an engine volume.

The unit suite exports its actual vertices, triangles and contact loops
when `EVOLVER_FLUIDSHAPE_FIXTURE` is set. The committed helper builds a
native datafile from those exact triangles, using the Task 2 constraint
fields/signs and reporting gap constant 1. It compares both fresh native
volumes and the production seed volume with the closed-form reference,
checks the requested-volume threshold and checks replay energy:

```powershell
$env:EVOLVER_FLUIDSHAPE_FIXTURE="$PWD/build-mcp-gui/cc-task-9-mesh.json"
build-mcp-gui/gui/bin/evolver-gui-unit.exe fluidshape
python scripts/channel-seed-check.py --mesh build-mcp-gui/cc-task-9-mesh.json --output build-native/cc-task-9-seed
```

The generic implementation remains based on the existing `meshFaces`,
`prismField` and `lineIntegral` interfaces. `PrismProfile::host` is set in
`profiles.cpp`, where Task 7 actually constructs it. Hosted shapes already
use the host's evaluated world frame; the geometry dispatcher must not
apply another feature placement to them. Evaluating a shape's host must
filter to that one wall to avoid recursion through other FluidShapes.

This correction qualifies a starting mesh only. It does not qualify a
converged plug, wetting energy or stability; the phase physics gates remain
required. Independent review is pending; no subagents were used.
