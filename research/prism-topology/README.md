# Contact topology changes in a regular prism (SE-FIT D5)

A separate research review of three surface surgeries for liquid in a container. It is card D5 of
[the SE-FIT plan](../../planning/gui/SE-FIT-PLAN.md). Nothing here is a feature of the program: no
release depends on it, it adds no screen or control, and it is not evidence that the program supports
topology changes. The card cites S4 (Chen et al., AIAA 2011-1319) section VIII.C. That section was not
available, so the stage definitions below are this study's reading of the card, not the paper's.

## Setup

One container: a square prism, |x| <= 1, |y| <= 1, base z = 0, open upwards. Lengths are in half
widths, energy in sigma times length squared. No gravity. One liquid body. Walls are flat with one
contact angle theta and no hysteresis. The free surface is a triangle mesh; wetted wall areas are
line integrals round their edges.

For 45 < theta < 135 the pool that covers the base has a known surface, a sphere of radius
1/|cos theta|. It gives the exact liquid volume at which each of the first two events starts.

| Stage | theta | Event | Surgery |
|---|---|---|---|
| 1 dry patch at the base | 60 | the lowest point of the pool, over the base centre, reaches the base | cut a hole in the free surface and put its rim on the base |
| 2 three-wall corner splitting | 120 | the contact point on a vertical edge reaches the corner of two walls and the base | split that vertex in two, one on each base edge, with a contact line across the base between them |
| 3 edge merging | 120 | two such points meet on one base edge, so the dry parts of that edge join | reconnect there: the contact line on the base and the one on the wall separate |

Stage 3 starts from the state that stage 2 leaves.

## Tolerances

Declared before each stage was run; the commit history shows the order. V is the liquid volume.

All stages:
- Mesh lengths h = 0.2, 0.1 and 0.05.
- Volume of every accepted relaxed state: within 1e-6 V of its target. A second volume, summed over the
  closed liquid boundary from a shifted origin, agrees within 1e-9.
- Orientation: tolerance zero. Every directed edge of the closed liquid boundary (free surface plus
  wetted walls) is matched once by its reverse; one liquid component; V and every wetted area positive.
- Contact loops are closed and simple, and their number is the expected one.
- No free vertex is beyond a wall by more than 1e-6.
- A surgery is a transaction on a copy. A failed test, or more than one candidate, restores the saved
  state, and its hash must be unchanged.

Stage 1:
- Trial when the film over the centre is 0.005 thick. The lowest vertex must be unique within the patch.
- The surgery changes the volume by at most 0.5% of V, and turns no kept triangle by more than 45 degrees.
- Expected: contact loops 1 to 2, Euler number of the closed liquid boundary 2 to 0, and the new loop
  runs round a dry area (signed area on the base negative).
- Event volume within 1% of the exact value on the finest mesh, with the error falling on each refinement.
- Control: the same surgery on a film 0.3 thick must close up again under relaxation and be rolled back.
  (Changed after the first run: the limits above already refuse this surgery, so the control alone uses
  10% and 90 degrees. Otherwise the relaxation would not be tested.)

Stage 2, declared after stage 1 was run and before stage 2 was:
- Trial when the four contact points on the vertical edges are 0.005 above the base on average.
- Each corner is a transaction of its own. There must be exactly one contact point on its vertical edge.
- Each split changes the volume by at most 0.5% of V and turns no kept triangle by more than 45 degrees.
- Expected after each split: one contact loop, Euler number 2, one more contact arc on the base.
- Event volume: as in stage 1.
- Control: the same splits with the points 0.3 above the base must refill the corners under relaxation
  and be rolled back. The control uses 10% and 90 degrees. (Changed after the first runs: it cuts 0.05
  off each corner on every mesh, not h/4, because on the finest mesh cleaning removed the smaller cut.)

Stage 3, declared at the same time:
- Trial when the wetted part of a base edge is shorter than h/2 and both its ends are contact points.
  A base edge with two such parts is refused.
- Each merge is a transaction of its own, with the volume and turning limits of stage 2.
- Expected after each merge: one more contact loop, Euler number still 2.
- Control: a merge tried on the state right after stage 2, where the wetted part is long, is refused.
- Start (added after stage 2 and before stage 3 was run): stage 2 ends at a saddle that is symmetric in x
  and y. To take the same way down on every mesh, the liquid is first made 10% thinner along y (2% in
  the first run, which did not leave the saddle on the finest mesh). This picks
  the walls y = 1 and y = -1; nothing in the physics prefers them.

## Run

From this folder, about a minute for stages 1 and 2 together and half a minute for stage 3:

```sh
py study.py ../../bin/evolver.exe 1 &  py study.py ../../bin/evolver.exe 2 &  wait
py study.py ../../bin/evolver.exe 3     # reads the states of stage 2
py refusals.py                          # reads the states of stages 1 and 2 at h = 0.1
```

Raw files go to `runs/` (ignored). [reports/review.md](reports/review.md) has the results and limits.
`prism.py` holds the mesh, its checks and the engine calls; `surgery.py` the three changes.
