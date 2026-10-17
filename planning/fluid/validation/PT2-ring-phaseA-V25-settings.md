# PT2 ring Phase A — V25 settings: window-crossing seeds (frozen before production)

2026-10-15. V16–V24 remain failed, unaccepted histories. CLI only; no GUI,
`src/`, bridge or protocol change; no commit.

## Why V25

Investigation (V17–V24 records plus scratchpad probes, 2026-10-15): the zero-thickness
seam method fixes, through the seed, which vane windows the bubble crosses.
The ring crosses all four windows and is the right shape only where it is stable.

- **Bo 0, fill 0.8:** the centred ring is an unstable equilibrium. Unpushed, its
  transverse offset doubles about every 50 steps; a Bo 0.05 nudge sends it to a one-sided,
  pinched state 11% lower in energy.
- **Bo 0.3 (+y), fill 0.8:** the −y half of the ring collapses to a zero-volume thread on
  the vane tips. All V17–V20 degenerate facets are in that thread.
- **Two failure signatures** follow from forcing the wrong shape:
  - a crossing collapses, because the bubble wants to leave that window;
  - non-seam vertices press on a lock plane inside a window, because the bubble wants to
    cross a window it was not seeded through (an artificial wall).
- **Pilot (scratchpad, Bo 0, fill 0.8), the two-window seed W2:** energy 5.58051. It
  converged in 170 steps with spreads 5.2/9.8, no wall contact and no collapsed crossing,
  and it held after a transverse push. W1 then hit 15 wall contacts after its push, and
  W3 and W4 collapsed 2 crossings each.

## Source and user decisions

AAE518 HW3 (scan p. 1, outside the repo): part B asks for the liquid "mass center
position **or range of positions**" for fills 20–80%, part C repeats it at Bo 0.3 along y,
and part A asks for at least 3000 faces. The liquid has zero contact angle and the gas
bubble is enclosed in facets. The figure shows the diamond-ring seed with seam
constraints. User decisions, 2026-10-15 ("do the recommended"):

1. **Several seed shapes are allowed.** The ring stays the class start. W1–W3 compute
   the states the ring itself falls into; this replaces "ring only".
2. **Gate changes:**
   - drop the Bo 0 transverse symmetry gate (|x|, |y| < 1e-3);
   - allow Euler characteristic 2 for open seeds;
   - add the wall-contact and collapsed-crossing checks;
   - report a range wherever several valid states exist.
3. **Order of work:** homework deliverables first, then the Phase A records.

## Model and seeds

- **Model** `fe/vanetank-zero-thickness.fe` (V25) has unchanged geometry, constraints,
  quantities and tolerances. Procedure changes:
  - `topocheck` checks Euler characteristic against `seed_chi`;
  - `meshmaint` uses link-filtered short-edge deletion (V19), then refines edges longer
    than 1.8h, then `u 3; V`;
  - `relax` (see the schedule below);
  - `sectorcheck` adds seed, Euler, topology flag, wall contacts, crossed windows, minimum
    crossing width and collapsed crossings to the end of the AUDIT line;
  - `pushrelax` adds a push on top of the current acceleration, so the base Bond load
    stays on;
  - `explore` uses `pushrelax`;
  - `target_tolerance = 1e-7` and `volgrads_every on` are now set in the model.
- **Seeds** come from [PT2-ring-seeds.cjs](PT2-ring-seeds.cjs). At a window that is not
  crossed, the seam loop becomes a flat cap that carries the adjacent sector's locks.

| Seed | Quadrants | Windows crossed | Euler | Seed volume |
|---|---|---|---|---|
| W4 (ring, the model itself) | all | +x, +y, −x, −y | 0 | (1−FILL)·VTANK |
| W3 (C shape) | all | +x, +y, −x | 2 | (1−FILL)·VTANK |
| W2 | Q4, Q1, Q2 | +x, +y | 2 | 0.75 of that |
| W1 | Q1, Q2 | +y | 2 | 0.5 of that |

All four seeds load with volume equal to target and positive. The independent audit
passes every seed, and W4 reproduces the ring exactly. By symmetry each open seed stands
for its rotated copies at Bo 0, and for its mirror image in x at Bo 0.3.

## Schedule

- **Preparation**, per seed and Bond number: `gomesh` at the seed volume; `setfill(0.80)`;
  then `rampbond(Bo)` along +y for Bo 0.3.
- **Row:** `relax(2000)`, audit and report; then a transverse push of Bo 0.1 along +x for
  30 gradient steps on top of the load; then `relax(1500)`, audit, report and dump. The
  sweep continues from the post-push state.
- **Sweeps:** fills 0.80 down to 0.20 in steps of 0.05, for W1–W4 at Bo 0 and Bo 0.3. The
  ring also runs from its 0.20 state back up to 0.80 (hysteresis). The fill ramp is
  unchanged: ten substeps of `g 10; u; V`.
- **`relax`:**
  - Mesh upkeep runs only when the mesh is outside the acceptance bounds (degenerate
    facet, edge spread > 10 or area spread > 100), and at most once every 100 steps. V18
    triggered at 8/80, which never let the stop rule fire.
  - Stop when the normalized ten-step change `abs(dE)/(1+abs(E))` is below 1e-7, at least
    30 steps after the last upkeep, with the mesh inside the bounds.
  - Caps of 2000 and 1500 steps replace 600, because V17/V18 rows were still changing by
    1e-5 to 1e-7 at the cap. This changes the schedule, not a tolerance.
- **Vertical range:** from each selected state, an independent push of Bond KICK = 1
  along +z (vent) and along −z (outflow) for 300 steps on top of the load, then
  `relax(2000)`.
- **Mesh study:** at the selected states at fills 0.8 and 0.5 for both Bond numbers, one
  global refinement with upkeep scaled to 4× facets, then `relax(3000)`.
- **Budget:** 5400 s per Evolver process, with 12 processes in parallel. The 900 s V16
  budget was sized for 600-step rows; V25 runs 13 rows of up to 3500 steps per process.
- **Commands:**
  - [sweep](PT2-ring-phaseA-V25-sweep.cmd), [push](PT2-ring-phaseA-V25-push.cmd) and
    [mesh](PT2-ring-phaseA-V25-mesh.cmd);
  - the runner [PT2-ring-v25.cjs](PT2-ring-v25.cjs) writes small preambles that set the
    run's variables. Raw logs, preambles, models and dumps stay in
    `.sdd/tank/phaseA-v25/`.

## Acceptance

**Per row (state):** a state is valid only if every one of these holds:

- no violating vertices, no unassigned vertices and no degenerate facets (area ≤ 1e-12);
- edge spread ≤ 10 and area spread ≤ 100;
- relative volume error ≤ 1e-7;
- converged under the stop rule above;
- Euler characteristic equals the seed's (0 for the ring, 2 for open seeds), with no
  topology change;
- no wall contacts;
- no collapsed crossing (width below 0.01 RD);
- at least 3000 facets (homework);
- the independent [audit](PT2-ring-audit.cjs) passes topology, quality and branch.

Bo 0.3 keeps its buoyancy sign check (gas y > 0, liquid y < 0). Area stays at least the
free-sphere area at the same volume, with the existing 0.2% allowance.

**Selection:** at each Bond number and fill, the valid post-push state of lowest energy
is the expected state. The range is the minimum and maximum liquid-centroid coordinates
over all valid states, including the valid vertical pushes. If no state is valid, the
row is reported as unresolved; no other state replaces it.

**Mesh study:** energy change ≤ 0.5% and centroid change ≤ 0.01 RD.

These bounds are unchanged from V16 except for decision 2. No tolerance is loosened.

**Not in scope:** GUI orientation capture (CLI-only restriction), Phase B/C, Task 15/16,
packaging and commits.

Frozen inputs (SHA256):

| File | SHA256 |
|---|---|
| `fe/vanetank-zero-thickness.fe` | `64ad63275e1eb72fe61292e8084ed55c0e84bf3034415073db92a17c2ccbbd77` |
| `planning/fluid/validation/PT2-ring-seeds.cjs` | `9ab724ff327ddb79b6acfca754e0467d66e4f37bcc50bb1653cb09c561680792` |
| `planning/fluid/validation/PT2-ring-v25.cjs` | `0243a9d1fe4ca316ba5bac8001fc389677553da9c35bd722d925ac8a514ee4c6` |
| `planning/fluid/validation/PT2-ring-audit.cjs` | `535dc1b4910cbf77534b8904aeac506f52e34a14ba52a24d9b0d4501af5faf45` |
| `planning/fluid/validation/PT2-ring-phaseA-V25-sweep.cmd` | `43ebb7cae0961e2fe1d54ac968953dae15b95093f4b62964e1223a7afd618cd6` |
| `planning/fluid/validation/PT2-ring-phaseA-V25-push.cmd` | `add7c9cd73337d813b9c3bef12b70ceee156e77d49e4b820e4ecc7f62025e381` |
| `planning/fluid/validation/PT2-ring-phaseA-V25-mesh.cmd` | `89b05857cda1df11a73c60ae94e6cad78cbf9e06045cf33f609bd9ce47eeb1bd` |
| `build-native/bin/evolver.exe` | `d3bf83c3de7bbae20b6cc3e5ce936c965c06c9a3543c000d49c84fb62a71d969` |

Launch 1 failure (retained in `.sdd/tank/phaseA-v25-launch1/`): every sweep stopped
after its 0.80 rows with ERROR 2408 (syntax error) at the fill loop, because a
command line ending in `for (...)` is complete without its body. The loop and
`if` headers now carry their opening brace on the same line. No other change;
the sweep-command hash above is the corrected file. The ring up-sweeps did not
start (no fill-0.20 dump).

## Amendment V25-up (recorded before its runs)

Production rows at 0.80–0.60 show the W3 lobes beyond the ±x windows
collapsing at fill 0.80, where they are not wanted. Once collapsed they cannot
regrow, and at lower fills the main bubble then presses on the same window
planes (wall contacts at r 0.25–0.40, z 0.04–0.32 in W1, W2 and W3 dumps). The
ring down-sweep also collapses at 0.80, so its 0.20 state cannot start a fair
upward sweep. Added: W3 and W4 (ring) prepared fresh at fill 0.20 (`gomesh` at
seed volume, then `setfill(0.20)` and the Bond ramp), then swept up to 0.80 with
the same rows ([sweep-up](PT2-ring-phaseA-V25-sweep-up.cmd)). Nothing else changes; every bound,
cap and check above applies. Runner stage `upfresh`.

| File | SHA256 |
|---|---|
| `planning/fluid/validation/PT2-ring-phaseA-V25-sweep-up.cmd` | `d3369c389bc85602ace86b1fba8cb867698198186626f9aad5a8c832ba8f8a80` |
| `planning/fluid/validation/PT2-ring-v25.cjs` (with `upfresh`) | `0bebfb3a8f7f8d3d069d405555b6ed75c23dca0ceb5b977ed51779b087a852d8` |

## V25b: normal motion (recorded before its runs)

V25 production (`.sdd/tank/phaseA-v25/`, retained) was stopped by hand after
12–16 audit lines per down-sweep and 5–8 per fresh up-sweep. Most rows failed only on
convergence, spread or volume, and very few rows were valid: W2 had 3 valid post-push
rows at Bo 0 and 2 at Bo 0.3, and the fresh ring had 1 at each Bond number. The small elements were seam edges and
thin facets where the bubble wraps the vane tip (r = 0.15) near the window corners.
One upkeep pass restores spreads 62.6/148.6 -> 6.6/25.9, but tangential vertex drift
crowds the corners again within about 100 steps. In the ring at fill 0.20, 6000 more
V25 steps never converged. Upkeep moved the energy by about 1e-4 per pass.
Scratchpad probe from the same V25 dumps (ring, Bo 0, fills 0.20 and 0.25) with
`normal_motion on`: four successive `relax(1000)` calls each converged in
50–350 steps. Spreads stayed at 9.0–10.0 / 23–30, and the volume residual was about 1e-8.

V25b changes only this: the model sets `normal_motion on` (gradient motion along
the vertex normal; stationary states are unchanged and upkeep redistributes vertices).
The seeds are regenerated from that model. Raw outputs go to `.sdd/tank/phaseA-v25b/`.
Every other setting, bound, cap, check and the V25-up amendment are unchanged. Both runner stages
(`sweeps`, `upfresh`) run again from fresh seeds.

| File | SHA256 |
|---|---|
| `fe/vanetank-zero-thickness.fe` (V25b) | `b218df8df73f70a2b21c79a9731b22ffd4756f63bdc10a0928640880367034b4` |
| `planning/fluid/validation/PT2-ring-v25.cjs` (V25b dir) | `a62741b7e97a92d4a32034b7fa64989268b3288f746c7daedfc0f956c6a5840d` |

## V25c: normal-motion polish (recorded before its runs)

V25b (`.sdd/tank/phaseA-v25b/`, retained) was stopped by hand after 2–10 audit lines per run.
With normal motion on from the start, refinement and the fill ramps left zero-area
slivers with finite edges (area spread infinite, edge spread about 4–5). W2 at Bo 0
and fill 0.80, valid in V25, failed with 2 degenerate facets. V25b is not used.

V25c keeps the V25 model (no `normal_motion` line) and adds procedure `polish(maxit)`:
if the preceding `relax` did not converge, it runs `relax(maxit)` with
`normal_motion` on, then switches normal motion off again. Rows become
`relax(2000); polish(1500)` before each audit, both before and after the transverse push
([sweep](PT2-ring-phaseA-V25c-sweep.cmd), [sweep-up](PT2-ring-phaseA-V25c-sweep-up.cmd)).
The fresh up-sweep also settles its fill-0.20 start with `relax(3000); polish(3000)`
before the first row. Scratchpad pilot (two rows per run, fresh seeds):
- W2 rows at 0.80 and 0.75 for both Bond numbers converged without the polish and are
  unchanged;
- ring rows at 0.25 converged after the polish in 30–350 steps for both Bond numbers;
- the ring's fresh 0.20 row at Bo 0 still stopped at its cap, hence the settle step.

Raw outputs go to `.sdd/tank/phaseA-v25c/`. Every bound and check is unchanged.

| File | SHA256 |
|---|---|
| `fe/vanetank-zero-thickness.fe` (V25c) | `eb4019cf51e183981e3f9a1e1388bc52e536ac7dc066b1935ddbefb9043d350f` |
| `planning/fluid/validation/PT2-ring-phaseA-V25c-sweep.cmd` | `c69e5c0f59cb13a8cd2a083e6f06420d05ce48aa7feaf2d47d74e446cc7e2a33` |
| `planning/fluid/validation/PT2-ring-phaseA-V25c-sweep-up.cmd` | `345c6bfb90ec8e425c975853b381e95e3f7fae746db02cf02904fa2ae9e5fd34` |
| `planning/fluid/validation/PT2-ring-v25.cjs` (V25c) | `ee0f3ba78e7a9cf48d910ed4d6ed892ae21df6c44b11e79671d6f778d7620851` |

## Range rule clarification (recorded before the final table)

The range uses only valid states that survived a push: the post-push sweep rows
and the valid vent/outflow rows. A valid pre-push row whose own push led to a
different state (for example W1 at Bo 0, fill 0.80, which then pressed on a window
plane) is listed in the rows table but is not stable, so it is not a range member.
Mesh-study rows are reported separately. Reporting only; no run changes.

## Outcome (2026-10-16)

Neither production launch (V25, V25c) completed, and the `pushes` and `mesh`
stages did not run. The user accepted the V25c model as the Phase A hand
reference (D-205). Compiled rows, valid states, unresolved fills, the
independent audit of the valid dumps and receipts:
[V25 results](PT2-ring-phaseA-V25-results.md). The settings above are unchanged.
