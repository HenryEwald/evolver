# Review of the three surgeries

Square prism, no gravity, bin/evolver.exe 2.70a, 2026-12-24. Setup and tolerances are in
[the README](../README.md); numbers are from `stage1.csv` to `stage3.csv` and `refusals.txt` here.

## Result

All three surgeries work on this one prism at h = 0.2, 0.1 and 0.05, within the declared volume and
turning limits. Every kept state passed the check of oriented boundary, body sign, loops, Euler number,
connectivity and volume. **None of the equilibria reached after stages 1 and 2 is stable.**

| | h = 0.2 | h = 0.1 | h = 0.05 |
|---|---|---|---|
| **1** event volume, exact 0.71227 | +0.85% | +0.52% | -0.03% |
| volume change in surgery (limit 0.5%) | -0.45% | -0.08% | -0.01% |
| largest turn (limit 45 degrees) | 4 | 8 | 10 |
| contact loops, Euler number | 2, 0 | 2, 0 | 2, 0 |
| dry area at the equilibrium | 1.525 | 1.552 | 1.557 |
| energy at the equilibrium | 0.4272 | 0.4221 | 0.4208 |
| unstable modes | 2 | 2 | 2 |
| **2** event volume, exact 1.63087 | -2.13% | -0.42% | -0.01% |
| largest volume change in a split | 0.026% | 0.004% | 0.0002% |
| largest turn | 7 | 10 | 19 |
| corners split; loops, Euler number | 4; 1, 2 | 4; 1, 2 | 4; 1, 2 |
| wetted length left on a base edge | 0.253, not settled | 0.288 | 0.287 |
| energy | 6.527, not settled | 6.5795 | 6.5769 |
| unstable modes | not counted | 3 | 3 |
| **3** merges; loops, Euler number | 1; 2, 2 | 1; 2, 2 | 1; 2, 2 |
| volume change in the merge | 0.014% | 0.003% | 0.0008% |
| largest turn | 11 | 7 | 6 |
| wetted wall patch at the merge | 0.0136 | 0.0074 | 0.0059 |

Accepted relaxed states held their target volume to 1e-14 V.

## What it means

1. **Dry patch.** Once open, the patch grows and the liquid forms a ring round the base. The ring is an
   equilibrium of the symmetric shape only. With two unstable modes it would gather to one side if disturbed.
2. **Corner splitting.** All four corners dry and the contact points run along the base edges until about
   0.29 of each edge is still wetted. This too is a saddle.
3. **Edge merging.** From the saddle, leaned along y, one wetted part closes. The contact line then has a
   loop on the base and a separate loop round a small patch on the wall. That patch shrinks away.
   Its disappearance is a fourth topology change, which is not implemented, so the run ends there.

Which of the two leaned walls merges first is decided by mesh noise (y = 1 on the coarsest mesh, y = -1 on
the others). By symmetry it has no meaning.

## Controls and rollback

- A patch cut in a film 0.3 thick closes again, and corners split 0.3 above the base refill, on all meshes.
  Both were rolled back to a state with the same hash.
- A merge tried right after stage 2 is refused.
- 13 ambiguous or damaged cases are refused with the saved state unchanged (`refusals.txt`): two lowest
  points, a corner already split, a reversed triangle, a reversed body, a missing triangle and others.

## Limits

- One shape, one contact angle per stage (60 and 120 degrees), no gravity, no hysteresis.
- The path between equilibria is that of the minimizer, not of a flow. It says nothing about time or rate.
- Stage 2 at h = 0.2 did not settle in 120 blocks: cleaning keeps changing the coarse mesh. Stage 3 there
  starts from that state.
- Stage 3 is the least robust. Its relaxation rules (the 10% lean, shorter blocks near the event, repeated
  blocks) were changed several times after failed first runs, which overran the event or stalled on a
  jammed mesh. The surgery limits were not changed. Stage 3 was run once per mesh with the final rules.
- The lean and the trigger h/2 were not varied. The wall patch at the merge depends on h, as the trigger does.
- S4 section VIII.C could not be read. No agreement with that paper is claimed.

A useful next step would be gravity, which may make the ring stable, or removal of the wall patch.
Neither is planned here.
