# Capillary-channel rerun, November 18–19, 2026

The first production attempt with one constraint per rim station failed the
engine bridge's numerical-state detail check after solving. The retry uses
16 constraints, each a product of well-separated radial-plane factors. A
station starts on one simple root. Contact height and the interior vertices
remain free. All production stability and geometry events are enabled.

## AR 3, 60° plug and end-drop controls

The archived end drops at V* = 5.6875 and 5.7875 passed fresh production CLI
replay. Their source runs are `20261115-225658-1` and `20261115-230615-1`,
with replay work runs `20261119-045540-1` and `20261119-045651-1`.

| V* | Stations per loop | Production plug run | Plug E* | End drop E* − plug E* |
| ---: | ---: | --- | ---: | ---: |
| 5.6875 | 128 | `20261119-051032-1` | −1.203689 | −0.025532 |
| 5.7875 | 128 | `20261119-051214-1` | −1.326551 | +0.043681 |
| 5.6875 | 256 | `20261119-051347-1` | −1.202511 | −0.026710 |
| 5.7875 | 256 | `20261119-051629-1` | −1.325332 | +0.042463 |

Linear interpolation gives V* = 5.724 on the original mesh and 5.726 on
the finer mesh. All four plug replays and both drop replays matched the
recorded reporting-gap energies exactly at the available precision
(relative tolerance 10⁻¹²). Each production surface has two rim loops of unit winding,
zero reversed contact edges, no reported geometry events, and no negative
gap-off modes with the azimuths fixed. The largest volume residual is
1.8×10⁻¹⁵ V*. The axial clearances range from 1.451 to 1.484 L_ref.
All reported pressures are within 0.074% of the exact elliptic prism value
P* = −1.228075. The production mean contact-angle range is 61.51–61.54° on
the original mesh and about 60.84° on the finer mesh. The two energies
establish a pairwise crossing. J-16 still needs coverage of other families.

The independent native pilots gave E* = −1.203694 and −1.326539 on the
original fixed-rim meshes and −1.202512 and −1.325331 after subdivision.
Both meshes preserve the sign change in end-drop energy minus plug energy.
The largest azimuth interval on either loop is 5.9002° on the original
mesh and 2.9501° on the subdivided mesh. It stayed at the seeded value
through relaxation. All four pilots had positive axial clearance, zero
folded length, no guard hits, and zero gap-off negative modes with the
azimuths fixed. The finer mesh brings the mean measured contact angles from
61.53–61.54° to 60.84°. The independent prism pressure is P* ≈ −1.2282.
The smallest clearance among the four pilots was 1.4507 L_ref.

## AR 3, 40° proximity bracket

The production V* = 4 anchors converged with no geometry events and zero
negative modes. Fresh CLI replays matched both energies exactly.

| Stations per loop | Production run | Replay run | E* | P* | Mean contact angle |
| ---: | --- | --- | ---: | ---: | ---: |
| 128 | `20261119-154951-1` | `20261119-155320-1` | −2.537767 | −1.880587 | 43.08° |
| 256 | `20261119-155123-1` | `20261119-155440-1` | −2.538590 | −1.881162 | 41.69° |

The native pilot starts at V* = 4 with the archived production wall integrals
and fixed-azimuth rim. Independent subdivisions used 128 and 256 stations on
each loop. The child meshes at lower fill start from the corresponding
V* = 4 solution or a closer clear state on the same mesh. The menisci were
translated axially in opposite directions before relaxation. Each endpoint
was rerun in a fresh native CLI. The same
classifier and distance routines used by production evaluated the resulting
interfaces.

| Stations per loop | Last clear sample V* | First sampled `self_proximity` V* | Minimum self-distance / mean edge, clear / flagged |
| ---: | ---: | ---: | ---: |
| 128 | 2.15 | 2.14 | 0.525 / 0.497 |
| 256 | 2.05 | 2.04 | 0.536 / 0.480 |

Both flags precede actual contact and agree with the preset threshold
of 0.5 mean edge lengths. The bracket moved by 0.10 V*, exceeding A-06's
0.02 V* tolerance. All four samples had zero negative modes and zero folded
length. The coarse mesh intersects at 1.965 and is separate at 1.980. The
fine mesh intersects at 1.950 and has 0.00195 L_ref of axial clearance at
1.965. These trial brackets put first touch about 0.38–0.41 V* above the
discarded floor. The independent
graph estimate of first touch is about 1.955. The old production floor of
1.574 and its 13 under-resolved rim runs remain excluded from boundary and energy
claims. The 40° and 80° drop/plug crossings remain open.

At 60° and 80° the fine trial plugs at V* = 1.22 and 0.46, respectively,
had positive clearance, no classifier events and zero negative modes.
The first sampled proximity flags were at 1.17 and 0.415. Facet
intersections were present at 1.12 and 0.365, near the graph touch estimates
of 1.123 and 0.367. These are single-resolution trial brackets. At 20° the
fine trial at V* = 8 still measured a mean contact angle of 23.74°.
The 20° boundary remains unresolved.

## AR 1.5, 10° single filament

Inputs were the map endpoint `20261115-231928-1` (`v20.dmp`, V* = 4.0875)
and the rejected point `20261115-224234-1` (`v17.dmp`, V* = 4.1000).
Tests ramped each endpoint to the other volume and independently stretched
both dumps to V* = 4.5. The endpoint probes were repeated after one mesh
subdivision. A 25-step fixed-scale pass at 10⁻⁵ preceded the adaptive
relaxation and gap-off stability probe.

| Start | V* | E* | P* | Gap-off negative modes | Guard hits |
| --- | ---: | ---: | ---: | ---: | ---: |
| v20 | 4.0875 | −4.841409 | −1.175791 | 1 | 0 |
| v17 | 4.1000 | −4.851034 | −1.171925 | 1 | 1 |
| v20, finer | 4.0875 | −4.856868 | −1.171879 | 3 | 0 |
| v17, finer | 4.1000 | −4.865883 | −1.169207 | 1 | 1 |
| v20, stretch | 4.5000 | −5.339203 | −1.178985 | 0 | 0 |
| v17, stretch | 4.5000 | −5.334147 | −1.174879 | 0 | 0 |
| v20, finer stretch | 4.5000 | −5.355941 | −1.176650 | 5 | 0 |
| v17, finer stretch | 4.5000 | −5.350110 | −1.173120 | 2 | 1 |

Every trial retained the production class `Side drop` and contact signature
`c1 l0:0{end +u,side +v,side -v}`. The finer stretch from `v17` triggered
`self_proximity`. The other trials had no wall or self-proximity events.
All volume residuals were below 4×10⁻¹⁵ V*, and all fresh CLI
replays matched the diagnostic energy. Across the old bracket, the residual
`ΔE* − mean(P*) ΔV*` was −1.73×10⁻⁵ from the lower dump and +1.87×10⁻⁵ from
the upper dump. On the longer stretches it was −0.0121 and −0.0138 E*,
respectively. The two coarser 4.5 trials fall within 0.02 E* of the split trial.
The `v20` stretch returned to an evolution scale of 6.83×10⁻¹⁴, and
subdivision gave a different inertia at the old lower endpoint. V* = 4.0875
remains the last accepted map point. The 5.0 and 5.2 continuation depended
on a clean connection through 4.5. The split–plug crossing near 5.03
remains a pairwise comparison.

## Records

The [rerun data](../data/results/plug-diagnostics/production-rerun.json)
retain run IDs, energy errors, maximum rim intervals, signed
clearance, contact geometry and Ritz values. The [production job list](../data/inputs/plug-rerun-jobs.json)
uses seeds generated by [prepare_plug_rerun.py](../scripts/prepare_plug_rerun.py).
The [40° anchor jobs](../data/inputs/plug-rerun-40-anchor-jobs.json) use the
same seed producer with `--theta 40`.
The [native plug pilot](../scripts/plug_rim_pilot.py) and the
[filament and geometry probe](../scripts/channel_rerun_probe.py) preserve the
diagnostic inputs and output under `build-mcp-gui/cc-plug-rerun`.

The production batch used catalog 1.33 from the rebuilt MCP executable,
with the project and budget read from `.mcp.json`. The two archived end
drops were replayed using the executable already selected in `.mcp.json`.
After both batches and their replays, the ledger charged 366.17 of 407
job-hours, and the run directory held 28.879 GB. That leaves about
40.83 job-hours and 1.521 GB
before the runner's 95% disk stop.
From the checkout root, prepare and dry-run the new plug batch with the
following commands. To submit, omit `--dry-run` and use a fresh state path
when repeating a completed batch.

```powershell
py -3 research/jaron-2008/scripts/prepare_plug_rerun.py
$jobs = 'research/jaron-2008/data/inputs/plug-rerun-jobs.json'
$state = 'build-mcp-gui/cc-plug-rerun/grouped-state.json'
$server = 'build-mcp-gui/cc47-map-schema-runtime/gui/bin/evolver-mcp.exe'
& build-mcp-gui/mcp-sdk-venv/Scripts/python.exe research/tools/campaign.py --jobs $jobs --state $state --engines 1 --server $server --dry-run
```
