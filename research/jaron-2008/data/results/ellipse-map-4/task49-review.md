# Task 49 existence review (2026-11-15)

Henry's standing order (2026-11-15) is to take the recommended option, so
this review is recorded and Task 50 proceeds. Henry can overrule any line.

Sources:
- Batches: cc-task49 (first), restart, cc-task49b, cc-seedv, cc-s2b8,
  cc-s2b9.
- Latest valid search per case. A search with infrastructure errors in its
  existence.csv rows is superseded by its rerun.
- Servers s2b4 to s2b9.
- All 60+ boundary replays pass.
- V* uses sqrt(A/pi); limits are [V_ok, V_fail] brackets.

## Plugs (minimum volume; the branch runs downward from V* 4)

| AR \ theta | 10 | 20 | 40 | 60 | 80 |
|---|---|---|---|---|---|
| 1.1 | 2.06 sp | 1.89 sp | 1.40 sp | 0.85 sp | 0.30 sp |
| 1.5 | 2.05 sp | 1.95 sp | 1.45 sp | 0.87 sp | 0.30 sp |
| 3.0 | unresolved | unresolved | ~1.47* | unresolved | unresolved |

sp = self_proximity, the two menisci meeting. Reference circle V_min: 2.02,
1.84, 1.36, 0.82, 0.27.

AR 3.0 detail:
- 10 and 20 deg: seeds run away (E* -14 to -35, wall_touch).
- 40 deg: contact_fold and loop_proximity non-terminal. The limit is read
  as the largest V below which min_loop_ratio < 0.1 at every lower point,
  so V_min is between 1.574 and 1.374. The fold is 2-4% of the contact
  line at most points.
- 60 deg: V_min 2.55 and 80 deg: V_min 3.39 both come from broken meshes
  (self ratio 0, erratic loop ratios), so they are implausible.
- Cause: the contact line folds where the high-curvature ends (b^2/a =
  0.157) meet the flats. A finer mesh makes the fold worse (0.40 to 3.74
  contact length), and E depends on the mesh.

Check:
- AR 1.1/1.5 plug limits and energies are unchanged by seed-at-target (40
  deg spot checks: same V_min to 1e-3, E* within 1e-4).
- The plug limit grows slowly with AR at low theta, as Jaron's stadium does.

## End drops (maximum volume; low end)

| AR \ theta | 10 | 20 | 40 | 60 | 80 |
|---|---|---|---|---|---|
| 1.1 | 5.81 sp | 5.74 un | 5.36 un | 4.88 un | 4.40 fold |
| 1.5 | 3.93 un | 4.49 un | 2.59 un | 5.65 sp | 5.40 un |
| 3.0 | unresolved | unresolved | 0.34-2.35 un | 0.28-5.88 un | 0.25-0.29 un |

un = unstable (the first negative mode).

- AR 3.0 lower bounds are class_change (the end-cap drop becomes a side
  drop below them).
- AR 3.0 at 10 and 20 deg: the seed at the sharp end is too coarse (106
  facets). After 'u'/'r' the omitted-wall volume reads wrong and E* runs
  away to -90 to -107. Unresolved.
- AR 1.5 is non-monotone in theta (2.59 at 40, 5.65 at 60), which needs a
  look before it is cited.

## Side drops (P5-5)

- Most cases have no usable start (no_seed). Exceptions:
  - AR 1.1 at 10 deg: 1.11-4.11.
  - AR 1.1 at 80 deg: 0.20 un.
  - AR 1.5 at 20 deg: 0.20 un.
- Every side-seeded drop converges with exactly one negative eigenvalue,
  or migrates. This matches U-8: drops migrate to the major-axis ends.

## Sleeves (connected), theta 10 and 20 (plus Task 48 at 60)

- AR 1.1: 10 deg exists over the whole range 1-4.5. 20 deg: 1 to 4.25
  (loop_proximity). 60 deg: no_seed.
- AR 1.5, 2.0 and 3.0: no_seed. CLI diagnosis at AR 1.5, 10 deg, V* 3:
  - Under both schedules the film drains monotonically off the flat sides
    (along the minor axis, over the whole length) until it touches the
    wall.
  - The connected sleeve is not an equilibrium there; it splits (U-9).
  - The split sleeve's range is derived from the end drop (CC-22).
- Circle gate G-CC5 passes (5.4e-4 and 4.6e-4 against 2e-3).

## Product changes made during Task 49

- f60727ec: drop seed at the inradius.
- 3083a38c: structured sleeve ends.
- 20b6e0f0: wall-facet fold count.
- ce452f01 + e831ed05: seed at the target volume, with fallback.
- 4cf24ce3: chord split after mesh operations.
- 42f1e2e7: seed generation off the event loop.
- b1a06a27: 120 s load wait.
- Template 16/17 generation hashes changed; re-authoring is due in Task 52.

## Open items carried to Task 50/51

1. AR 3.0 at low theta (plugs, end drops) and AR 3.0 plugs at all theta:
   unresolved mesh failures at the sharp ends. Report them as gaps with the
   evidence.
2. The residual-fold criterion on strongly curved walls is unchanged.
3. AR 1.5 end-drop non-monotonicity in theta.
4. J-06: in the ellipse, the connected sleeve already fails at AR 1.5 at 10
   deg (stadium: up to AR 1.7).

## Map-4 (2026-11-17): branches cut at jumps to another state

Map-4 is map-3 with one change, from review RV-06
(`reports/capillary-channels-review.md`). `research/tools/t49_regime_folder.py`
ends a branch at the last point before a step that breaks energy continuity,
|dE - (P1 + P2)/2 dV| > 0.01 E*, onto a point whose contact signature differs
from the branch's first point. The branch then ends with a `state_jump`
boundary. Four end-drop branches are cut:

| AR | theta | last point | first point after the jump | residual E* | map-3 limit |
|---|---|---|---|---|---|
| 1.1 | 60 | 4.4 | 4.6 | -0.173 | 4.875 unstable |
| 1.1 | 80 | 4.2 | 4.4 | -0.355 | 4.40 contact_fold |
| 1.5 | 60 | 5.6 | 5.65 | -0.021 | 5.65 self_proximity |
| 1.5 | 80 | 5.2 | 5.4 | -0.322 | 5.40 unstable |

No other branch meets the rule. 680 points, 62 boundaries; the energy stage
(regime_map_run, stage energy, derived split_sleeve) was rerun on the folder.
