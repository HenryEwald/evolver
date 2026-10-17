# PT2 ring Phase A — V25/V25c results and acceptance (2026-10-16)

**ACCEPTED BY USER DECISION ([D-205](../../gui/DECISIONS.md)).** On 2026-10-16
the user wrote: "I'm now happy with the performance of
vanetank-zero-thickness.fe in respect to the homework problem and the
propellant tank plan." The model below is therefore the Phase A hand reference
for the zero-thickness vane method. The automatic V25 schedule was **not**
completed, and this record does not claim that it was. The sections below list
which rows met the frozen V25 checks and which fills remain unresolved.

Settings, seeds, acceptance rules and the V25b/V25c amendments:
[V25 settings](PT2-ring-phaseA-V25-settings.md). Earlier histories stay as
recorded: [V16/V17](PT2-ring-phaseA.md) and
[V18–V24](PT2-ring-phaseA-V18-followup.md) (both FAIL; they describe the
ring-only schedule that V25 replaced).

## What is accepted

- **Model:** [`fe/vanetank-zero-thickness.fe`](../../../fe/vanetank-zero-thickness.fe),
  the V25c file (SHA256 below). Geometry is unchanged from D-198: RD 1, cylinder
  |z| ≤ 0.6, 2:1 elliptic domes, vanes on the four axis half-planes, window
  r ≥ 0.15 and −0.6 ≤ z ≤ 0.95.
- **Method:** zero-thickness vanes (no plate distance, no crossing refinement).
  Each sector of the bubble carries one-sided sector locks (`xpos`, `xneg`,
  `ypos`, `yneg`). The seam vertices that cross a vane window lie on the vane
  plane (`xzero`/`yzero`) and carry the window inequalities (`xpv`… and `vz`).
  The tank is the global `constraint 1`.
- **Seeds:** the ring W4 (the model itself) and the open seeds W1–W3 derived
  by [`PT2-ring-seeds.cjs`](PT2-ring-seeds.cjs). The seed fixes which windows
  the bubble crosses; several seeds are needed to find the state the bubble
  actually takes.
- **Procedures:** `gomesh`, `relax` with bounded upkeep, `polish` (normal
  motion only after a capped relax), `meshmaint` with link-filtered
  deletion, `topocheck`, `sectorcheck` (wall contacts and collapsed crossings),
  `setfill`, `rampbond`, `pushrelax` and `report`.
- **Row validity:** the frozen V25 per-row checks (constraints, degeneracy,
  edge spread ≤ 10, area spread ≤ 100, volume ≤ 1e-7, convergence, Euler
  characteristic, no wall contact, no collapsed crossing, ≥ 3000 facets,
  buoyancy sign at Bo 0.3, area ≥ free sphere − 0.2%).

## What was not completed

- Both production launches stopped before their 5400 s budgets, and the
  runner wrote no exit records. V25 stopped after about 47 minutes (12–18
  audit lines per down-sweep, 6–10 per fresh up-sweep). V25c stopped after
  about 31 minutes (2–11 audit lines per run).
- The vertical vent/outflow pushes (`pushes` stage) and the mesh study
  (`mesh` stage) were not run.
- The range rule (min–max over valid post-push states) has one member at
  each resolved fill, so each "range" below is a single state.
- Fills with no valid post-push state are unresolved; no other state
  replaces them (V25 selection rule).

## Run summary

Rows compiled with the runner's `table` stage from the local logs (V25 by
pointing the same code at `.sdd/tank/phaseA-v25/`). Each sweep step has two
audit rows: the relaxed state and the state after the transverse push
("post-push"). Only post-push rows are range members.

| Run | V25c rows / valid / valid post-push | V25 rows / valid / valid post-push | Main V25c failure |
|---|---|---|---|
| W1 Bo0 down | 8 / 1 / 0 | 14 / 1 / 0 | wall (7) |
| W2 Bo0 down | 11 / 8 / 4 | 18 / 7 / 3 | wall (3) |
| W3 Bo0 down | 7 / 0 / 0 | 15 / 0 / 0 | collapsed (7) |
| W4 Bo0 down | 5 / 0 / 0 | 14 / 0 / 0 | collapsed, unconverged (5) |
| W3 Bo0 up (fresh 0.20) | 3 / 0 / 0 | 6 / 0 / 0 | wall (3) |
| W4 Bo0 up (fresh 0.20) | 7 / 6 / 2 | 10 / 5 / 2 | volume, unconverged (1) |
| W1 Bo0.3 down | 8 / 1 / 0 | 17 / 1 / 0 | wall (7) |
| W2 Bo0.3 down | 11 / 4 / 2 | 17 / 4 / 2 | wall (7) |
| W3 Bo0.3 down | 8 / 0 / 0 | 14 / 0 / 0 | collapsed (8) |
| W4 Bo0.3 down | 4 / 0 / 0 | 13 / 0 / 0 | collapsed, unconverged (4) |
| W3 Bo0.3 up (fresh 0.20) | 2 / 0 / 0 | 6 / 0 / 0 | volume, unconverged (2) |
| W4 Bo0.3 up (fresh 0.20) | 2 / 1 / 0 | 8 / 2 / 2 | volume, unconverged (1) |

The polish removes most V25 convergence, spread and volume failures. What
remains in V25c is a branch failure: either a crossing collapses or the bubble
presses on a lock plane inside a window. Both show that the seed is wrong for
that fill, not that the mesh is wrong.

## Valid post-push states (range members)

Liquid centroid is the complement of the gas in the tank (model units, RD = 1).
The homework's vertical is z. "Ver" is the run version that produced the row;
where V25 and V25c both have a valid row with identical numbers, V25c is
listed.

| Bo | Fill | Seed | Ver | Energy | Liquid x | Liquid y | **Liquid z** | Facets |
|---|---|---|---|---|---|---|---|---|
| 0 | 0.25 | W4 ring | V25c | 14.72845 | −0.0001 | 0.0000 | **−0.5231** | 3968 |
| 0 | 0.30 | W4 ring | V25c | 13.96158 | 0.0003 | 0.0001 | **−0.4084** | 4008 |
| 0 | 0.35 | W4 ring | V25 | 13.24859 | 0.0000 | 0.0000 | **−0.3250** | 4002 |
| 0 | 0.40 | W4 ring | V25 | 12.56973 | −0.0001 | 0.0000 | **−0.2552** | 3982 |
| 0 | 0.65 | W2 | V25c | 8.55377 | −0.1668 | −0.1662 | **−0.0833** | 4382 |
| 0 | 0.70 | W2 | V25c | 7.57246 | −0.1444 | −0.1444 | **−0.0644** | 4602 |
| 0 | 0.75 | W2 | V25c | 6.59064 | −0.1222 | −0.1143 | **−0.0358** | 4744 |
| 0 | 0.80 | W2 | V25c | 5.58051 | −0.0927 | −0.0911 | **−0.0030** | 4726 |
| 0.3 | 0.30 | W4 ring | V25 | 13.94417 | −0.0001 | −0.0640 | **−0.4083** | 4012 |
| 0.3 | 0.35 | W4 ring | V25 | 13.22603 | 0.0000 | −0.0852 | **−0.3249** | 4050 |
| 0.3 | 0.75 | W2 | V25c | 6.39047 | −0.0400 | −0.1620 | **−0.0579** | 4368 |
| 0.3 | 0.80 | W2 | V25c | 5.42001 | −0.0391 | −0.1247 | **−0.0289** | 4340 |

At Bo 0 the W2 states have rotated copies in the other three quadrant pairs,
so their liquid x and y are fixed only up to that symmetry; z is unaffected.
At Bo 0.3 the buoyancy sign check holds (gas y > 0, liquid y < 0).

**Unresolved fills** (no valid post-push state): Bo 0 at 0.20 and 0.45–0.60;
Bo 0.3 at 0.20, 0.25 and 0.40–0.70. At Bo 0, fill 0.20, the fresh ring's
relaxed row is valid (liquid z −0.5934), but its post-push row did not
converge. In the mid-fill band every seed fails a branch check. The open
seeds press on a window they were not seeded through (wall), and the ring and
W3 collapse a crossing. The bubble is changing between the two-window family
(high fill) and the ring family (low fill) there.

**Independent audit** ([`PT2-ring-audit.cjs`](PT2-ring-audit.cjs)) of the 12
dumps behind the table (each written after its post-push row): topology,
quality and branch pass for all 12. Every dump has Euler characteristic equal
to its seed's (0 ring, 2 W2), zero tag, constraint, degeneracy, wall and
collapse failures, edge spread 4.4–7.7 and area spread 9.0–22.8.

## Consequences

- The zero-thickness method with sector locks and seam seeds replaces the
  0.02-thick plates for vanes whose plane contains the tank axis (D-206).
  The Design tool must generate it before Task 15 (Phase C in the
  [ring handoff](PT2-ring-handoff.md)).
- A generated model must reproduce this file's W4 seed and constraints, and
  replay it in the plain CLI to 1e-12 relative energy. The table above is the
  numerical reference for the regenerated Task 11 check 3 at the fills it
  covers (energy within 0.5%, liquid centroid within 0.01 RD).
- The unresolved fills, the vertical pushes and the mesh study remain open
  work. A later run of those stages records its results here as V25d or a
  new version; it does not change the accepted model.

## Receipts (SHA256)

Raw logs, dumps, preambles and compiled rows stay local in
`.sdd/tank/phaseA-v25/` and `.sdd/tank/phaseA-v25c/`.

| File | SHA256 |
|---|---|
| `fe/vanetank-zero-thickness.fe` (V25c, accepted) | `eb4019cf51e183981e3f9a1e1388bc52e536ac7dc066b1935ddbefb9043d350f` |
| `planning/fluid/validation/PT2-ring-seeds.cjs` | `9ab724ff327ddb79b6acfca754e0467d66e4f37bcc50bb1653cb09c561680792` |
| `planning/fluid/validation/PT2-ring-v25.cjs` (V25c) | `ee0f3ba78e7a9cf48d910ed4d6ed892ae21df6c44b11e79671d6f778d7620851` |
| `planning/fluid/validation/PT2-ring-audit.cjs` | `535dc1b4910cbf77534b8904aeac506f52e34a14ba52a24d9b0d4501af5faf45` |
| `planning/fluid/validation/PT2-ring-phaseA-V25c-sweep.cmd` | `c69e5c0f59cb13a8cd2a083e6f06420d05ce48aa7feaf2d47d74e446cc7e2a33` |
| `planning/fluid/validation/PT2-ring-phaseA-V25c-sweep-up.cmd` | `345c6bfb90ec8e425c975853b381e95e3f7fae746db02cf02904fa2ae9e5fd34` |
| `planning/fluid/validation/PT2-ring-phaseA-V25-sweep.cmd` | `43ebb7cae0961e2fe1d54ac968953dae15b95093f4b62964e1223a7afd618cd6` |
| `planning/fluid/validation/PT2-ring-phaseA-V25-sweep-up.cmd` | `d3369c389bc85602ace86b1fba8cb867698198186626f9aad5a8c832ba8f8a80` |
| `build-native/bin/evolver.exe` | `d3bf83c3de7bbae20b6cc3e5ce936c965c06c9a3543c000d49c84fb62a71d969` |
| `.sdd/tank/phaseA-v25/rows.csv` (compiled 2026-10-16) | `2966205e3cede60f0bd8a586b852694c9e570066e87cb15f974974db46801fe4` |
| `.sdd/tank/phaseA-v25c/rows.csv` (compiled 2026-10-16) | `3c597ec3c3533705d379b6883b1ae1be9db09fec20e48d79c9e13efde0b5025b` |

The model, scripts, command files and executable match the hashes frozen in
the V25 settings before the runs.
