# Capillary channels: results review and report draft

Date: 2026-11-17. Scope: the Problem 5 campaign in `research/jaron-2008`
(elliptic tube; drop, plug, sleeve) and its comparison with Jaron and
Collicott (AIAA 2008-826), Jaron's thesis (2007) and Collicott, Lindsley and
Frazer (Phys. Fluids 2006).

This file has three parts:

- **Part A** is the review: what is solid, what is wrong or unproven, and what
  to do about each item. It is written for the agent that manages the final
  runs (Tasks 52-55) and for anyone who fixes the findings.
- **Part B** is the first draft of the capillary-channels report. It will be
  finalized when the final results are in. It ends with its own list of open
  questions.
- **Part C** is the full list of ambiguities that need a decision.

Status of this file: advisory. No engine was run. No target status, table,
result file or `research.json` entry was changed. Every number comes from the
frozen map (`data/results/ellipse-map-3`), the run records under `runs/`, the
approved traces under `figures/`, the result files in `data/results/`, and
the text of the three source PDFs. The checks are reproducible with

```
py -3 research/jaron-2008/scripts/review_checks.py [branches|limits|filament|regime|fig13|reach]
```

That script is read-only. Its output is review evidence, not a research
result; a finding becomes a result only when its producer under `matlab/` or
`scripts/` is changed and the target is re-evaluated.

Notation: V* = V/L_ref³, E* = E/(σ L_ref²), P* = P L_ref/σ, with
L_ref = sqrt(A/π). θ is the contact angle in the liquid. "Stadium" is Jaron's
cross-section (two flats and two semicircular end caps); "ellipse" is the
campaign's cross-section. Both have perimeter 2π.

---

# Part A. Review

## A.0 Read this first

Eight items change what the final report may say. Details are in A.3.

| # | Item | Engine time | Finding |
|---|---|---|---|
| 1 | Jaron's "side droplet" is the campaign's **end drop**. Paper Fig. 10 is the **flat droplet**, not the end-cap drop. D-28 is wrong as written. | none | RV-01 |
| 2 | Paper Fig. 15's drop/plug boundary at AR 1.1 is the side droplet's **maximum volume in Jaron's model**, not an energy crossing. This explains D-29. | none | RV-03 |
| 3 | Paper Fig. 13 does not reduce to the circular annulus (0.5-0.75 E* low at AR 1.01). J-05's +1.0 and +1.5 E* offsets are a figure problem, not a shape shift. | none | RV-04 |
| 4 | "No connected sleeve at AR 1.5" was tested only at V* 2 and 3. The stadium annulus at AR 1.5 exists only above V* 3.3 (10°) and 2.9 (20°). J-06 is not established. | about 4-8 job-h | RV-05 |
| 5 | Four end-drop branches (60° and 80° at AR 1.1 and 1.5) jump to a different state before their reported limit. | none (rebuild map) | RV-06 |
| 6 | AR 3.0 end-drop limits (2.34, 5.88, 0.29) are numerical. The stadium values are 18.4, 14.1 and 10.7. The AR 3.0 "split sleeve wins" cells are artifacts, and at 60° the plug probably wins above V* ≈ 4.8. | optional | RV-07, RV-12 |
| 7 | At θ ≤ 20° the stability probe reports 1-7 negative modes on plugs that are physically stable. Limits whose only evidence is one small negative mode are not established. | none (relabel) | RV-08 |
| 8 | A 2-D filament model explains the low-angle behaviour and predicts that at AR 3.0 the plug is never the minimum for θ below about 17°. It needs one engine confirmation. | about 2-6 job-h | RV-09 |

Budget at the time of writing: 363.8 of 407 job-hours used, so about 43
remain. The engine items above fit; a full redo of the circular baseline
(RV-13) does not, unless it is trimmed.

## A.1 State of the campaign

- Tasks 1-53 are committed on branch `capillary-channels`. Task 54 (the
  replay matrix against stock 2.30c and the native CLI) is running under
  session `evolver-a1`; Task 55 (the equivalence report) follows it. The
  Task 52 package hashes are held for mcp-research Task 53.
- The elliptic map is `data/results/ellipse-map-3` (687 points, 62
  boundaries; 1054 points with the derived split sleeve; 685 winner rows).
  End drops are at refinement 2 (R-78); plugs and sleeves at refinement 1.
- Targets: 2 matched (J-01, J-02), 2 discrepancy (C-02, C-07), 22
  needs_review, 5 not_started (J-04, J-12, J-16, T-1, T-2).
- `reports/problem5.html` is the current readable report and
  `reports/replication.html` the evidence appendix. `reports/replication.md`
  has a stale status table (J-05 and J-06 still read not_started).
- Tasks 54 and 55 test engine equivalence. They do not change any physics
  result below unless the stock engine disagrees on a gate model.

## A.2 What is solid

These were re-checked and stand.

1. **Geometry (P5-1).** Recomputed a, b, A and L_ref for AR 1.01 to 5.0 agree
   with the report table to all printed digits. The stadium at the same AR and
   perimeter has almost the same area at low AR: the area ratio
   ellipse/stadium is 1.0002 (AR 1.1), 0.9993 (1.5), 0.991 (2.0), 0.966 (3.0)
   and 0.923 (5.0). So V* and E* scales differ by under 0.1 % at AR 1.1 and
   1.5, and comparisons there are like for like.
2. **Plug law.** On every plug branch at θ ≥ 40° the pressure equals the
   prism value P* = −cos θ · 2/L_ref within 0.1 % (for example AR 1.5, 60°:
   −1.031 against −1.0309). The energy slope matches within 0.15 % at all
   angles (T-5). The reading of thesis Eq. 4.18 (D-09) is sound.
3. **Plug minimum volume.** Ellipse values at AR 1.1 and 1.5 are within 0.06
   V* of the stadium (thesis Fig. 5.8, paper Figs. 15-16) and within 0.05 of
   the circular formula's trend (circle: 2.017, 1.840, 1.359, 0.822, 0.274 at
   10°-80°). The cause is `self_proximity` with clean failure records.
4. **Thesis Fig. 5.9 is one meniscus (D-08).** The circular half-energies
   from Eqs. 2-4 are 0.161, 0.548, 1.580, 2.525 and 3.070 at 10°-80°. Fig. 5.9
   at AR 1.1 reads 0.147, 0.536, 1.534, 2.512 and 3.057. The resolution is
   correct.
5. **Branch continuity.** The test E(V₂) − E(V₁) = ½(P₁ + P₂)(V₂ − V₁) holds
   within 0.01 E* on every plug branch and on every end-drop branch at 10°,
   20° and 40°. So those branches are single equilibrium families and their
   energies and pressures are mutually consistent. The exceptions are in
   RV-06 and RV-08.
6. **AR 1.5 drop/plug energy boundary.** The solved crossings (4.61, 4.20,
   4.02, 3.95 at 20°-80°) are within 0.15 V* of paper Fig. 16 (4.66, 4.35,
   4.14, 3.99). The paper states that this boundary is an energy boundary
   below 130°, so the comparison is like for like.
7. **End-drop maximum volume at AR 1.5** agrees in pattern with the stadium
   (RV-07): a low value at 10°, a maximum near 20°-40°, then a decline.
8. **Migration to the ends (U-8).** Side-seeded drops converge with a
   negative mode or move to an end. Jaron saw the same in the stadium
   (thesis 4.4.3: a drop wetting two end caps and one flat "finds a minimum
   energy solution by migrating to one side of the tube").
9. **Replays.** Every cited boundary run replays at 1e-12.

## A.3 Findings

Each finding gives the evidence, the targets it affects and an action.

### RV-01. Family names: Jaron's side droplet is the campaign's end drop; Fig. 10 is the flat droplet

Evidence from the paper:

- Fig. 2 caption: "side droplet wetting both the circular and flat portions
  of the tube", "axisymmetric droplet wetting the circular portion of the
  tube", "droplet wetting the flat portion of the tube".
- Thesis 4.4.3: "we shall call a droplet which wets one circular end cap and
  both upper and lower plates a side droplet."
- Section IV.A.1 is "Droplet on Flat Plate Only" and its figure is Fig. 10,
  captioned "Flat droplet Energy vs volume plots".
- The plan already lists J-07 as "Flat drop E-V ... Fig. 10" (deferred).

Mapping:

| Jaron (stadium) | Campaign (ellipse) |
|---|---|
| End-cap droplet: wets the circular end only | end-drop family at small V (classifier label "End-cap drop") |
| Side droplet: wets one end cap and both flats | end-drop family above the `class_change` (classifier label "Side drop") |
| Flat droplet: wets a flat only | side-seeded family (labels "Flat drop", "Drop") |
| Annulus | connected sleeve |
| Plug | plug |
| Bridge | not in the campaign |
| (not considered; a single interface was assumed lower) | split sleeve: two end drops of V/2 (U-9, CC-22) |

Consequences:

- J-08 compares the end drop with Fig. 11 (side droplet). That is the right
  pairing, and the J-08 offsets stand.
- D-28 says Fig. 10 is the "end-cap drop E-V" and that its labels "are not
  contact angles". Both statements are wrong. Fig. 10 is the flat droplet,
  which is a spherical cap, and each curve ends at a circle marker labelled
  with its contact angle. Check: at AR 3.0 the stadium has R_E = 0.4399 and
  L_F = 0.8798. A cap whose contact circle just reaches the edge of the flat
  has V* = 0.52 at 30° and 1.21 at 60°; a hemisphere that touches the
  opposite flat has V* = 2.51 at 90°. Fig. 10's markers are at 0.5, 1.2 and
  2.5. At AR 1.1 the single curve is the free-sphere energy
  (36π)^(1/3) V^(2/3) (11.15 at V* 3.5; the figure reads 11.2).
- Fig. 10's ordinate does not follow paper Eq. 16. The spherical-cap energies
  at those three points are 0.71, 2.94 and 7.07 E*; the figure reads about
  1.5, 6.2 and 15. All three, and the AR 1.1 value, fit E divided by
  (A/π)³ instead of (A/π). This is a guess at a plotting slip. It does not
  matter for Problem 5, because the flat droplet is deferred.

Action (no engine): remove the Fig. 10 traces from J-08's figure list and
attach them to the deferred J-07; rewrite D-28 as resolved with the text
above; use the mapping table in the report, and never write "side drop" for
the campaign's side-seeded family without saying it is Jaron's flat droplet.

### RV-02. The end-cap/side boundary is a geometric transition, not an energy crossing

Paper IV.A.2: "The maximum volume limit where the a droplet wetting only the
circular portion of the tube may exist is also the minimum volume limit of a
side droplet." So the boundary between the two drop regions in Figs. 15-17 is
the volume at which the contact line leaves the end cap. It is one family
changing label.

The Task 50 scripts define `endcap-side` as an equal-energy crossing between
the end-drop and side-seeded families, find none, and report a "definitional
gap" with the note that the classifier's `class_change` "is not Jaron's
energy boundary". The note is wrong: `class_change` is the nearest analog.

The comparison is still definition-dependent, because an ellipse has no
junction between a cap and a flat. Recorded values (class_change against the
stadium trace): AR 1.5: 0.175/0.49 (20°), 0.24/0.91 (60°), 0.35/1.02 (80°);
AR 3.0: 0.34/0.26 (40°), 0.28/0.32 (60°), 0.26/0.46 (80°).

Action (no engine): in J-09 to J-11 and P5-4, report this boundary as a
geometric transition whose position depends on where the "end" region is
taken to stop, and drop the energy-crossing definition.

### RV-03. D-29 explained: Fig. 15's drop/plug boundary is the side droplet's maximum volume

Paper IV.C.1 (AR 1.1): "The boundary between the plug and side droplet is
determined by the droplet maximum volume value. This is very different than
in the perfectly circular case, where the drop-plug boundary is dictated only
by minimum energy. A droplet in a tube with AR = 1.1 is always lower energy
than the plug." Paper IV.A.3 gives the cause: "At low aspect ratios, when
volume is large, the contact line touches the second circular endcap. This
wetting causes the interface to become unstable."

Evidence that this is what the figure shows:

- Fig. 11's AR 1.1 curves end at V* 2.2, 1.8, 2.1, 2.4 and 2.5 (10°-80°; the
  common ranges in `J-08.result.json`). Fig. 15's boundary is at 2.25, 2.03,
  2.24, 2.43 and 2.60.
- In the solved ellipse the end drop's contact line first passes
  x = −L_F = −0.094 (where the stadium's second cap begins) between V* 1.2
  and 1.4 (10°), 1.4-1.6 (20°), 1.8-2.0 (40°), 2.2-2.4 (60°) and 2.4-2.6
  (80°). At 40°-80° that is within 0.25 V* of Fig. 15's boundary.
- The ellipse drop passes this point smoothly. It keeps zero negative modes
  and a continuous energy up to V* 4.2-5.8.

So the 0.8-2.0 V* "shift" in P5-4 is a difference in what the family is
allowed to do. Jaron's side-droplet model ends when the contact line reaches
the second cap. The campaign's model does not, and with the drop continued
the AR 1.1 map joins the circular map: the drop/plug crossings (4.03, 3.66,
3.47, 3.40 at 20°-80°) lie within 0.15 V* of the circular curve IKC (3.99,
3.54, 3.33, 3.24). The paper itself expects continuity ("the minimum energy
topology do not change drastically between AR = 1.0 and AR = 1.1"), but its
Fig. 15 boundary is 1.0-2.1 V* below its Fig. 6 boundary.

One correction to the D-29 text: below about 21° the circular curve IKC is
the annulus/plug crossing, not drop/plug. At AR 1.1 and 10° the like-for-like
value is the sleeve/plug crossing, 4.3-4.4 against 4.36. The drop/plug value
4.28 is close by coincidence.

J-12 ("AR 1.1: the drop has lower energy than the plug wherever both exist")
can be evaluated now from map-3 without engine time. In the ellipse the
statement is false: the plug is lower than the end drop above V* 3.4-4.3
while the drop still exists.

Action (no engine): rewrite D-29 with this explanation; label the AR 1.1
`side-plug` rows in P5-4 as "stadium: existence limit of the side-droplet
model; ellipse: energy crossing"; write the J-12 result. Whether the stadium
drop is physically unstable at the second cap is question Q-2 in Part C.

### RV-04. Paper Fig. 13 does not reduce to the circular annulus

`review_checks.py fig13` compares the AR 1.01 traces with the axisymmetric
annulus in a circular tube (the same oracle as G-CC5). The trace is lower by
0.47-0.63 E* at 10°, 0.58 at 15°, 0.60-0.63 at 20°, 0.65-0.68 at 25°, and
0.71-0.77 at 30°-45°, over the whole volume range. At AR 1.01 the stadium is
a circle to four digits, so the figure is offset; the trace follows the
printed curves.

The figure is also inconsistent with the paper's own maps. Fig. 13 gives the
AR 1.5 annulus E* ≈ −7.4 at 10° for V* 3.2-5.8, independent of volume. The
plug at the same volumes has E* from −2.4 to −7.7 and the side droplet −3.9
to −6.9, so Fig. 13 would make the annulus the minimum up to V* ≈ 5.6. The
paper says the annulus is never the minimum at AR 1.5.

The solved AR 1.1 sleeve agrees with the circular oracle: at 10° it is
0.02-0.03 E* below it over V* 2-4.5 (for example −2.787 against −2.756 at
V* 3), which is a plausible effect of AR 1.1. At 20° it is 0.05-0.11 above,
but that branch is not clean (RV-08).

Action (no engine): record a new discrepancy for Fig. 13 (offset at AR 1.01,
volume-independent AR 1.5 curves). Change J-05 to compare the AR 1.1 sleeve
with the circular oracle, and report the Fig. 13 offsets (+1.53 and +1.02
E*) as a property of the figure. Do not present them as an ellipse/stadium
shape shift.

### RV-05. "No connected sleeve at AR 1.5" was not tested where the stadium annulus exists

The AR 1.5 sleeve searches used seeds at V* 3 and 2 only (the trimmed card,
`progress-b.md` 2026-11-15 05:50), and the CLI diagnosis used V* 3 at 10°.
The stadium annulus at AR 1.5 exists only for V* 3.26-5.63 at 10° and
2.91-5.60 at 20° (traces `paper-fig16-GF`, `-IF`, `-GH`, `-HI`; Fig. 13's
AR 1.5 curves start at 3.2 and 2.9). So every ellipse seed was at or below
the stadium's lower limit. Draining off the flats at V* 3 is what the stadium
does too: thesis 5.3 says that outside its range the annulus "becomes a side
droplet wetting both the flat and a circular portion".

So J-06 ("the ellipse loses the connected sleeve at a lower AR than the
stadium") and the P5-6 statement "no connected sleeve exists at AR 1.5" are
not supported. The supported statement is narrower: no connected sleeve was
found at AR 1.5 for V* ≤ 3.

Action (engine, about 4-8 job-h): target-seeded sleeve points at AR 1.5,
θ = 10° and 20°, V* 4.0, 4.5 and 5.0 (a target-seeded sleeve point cost
5200-6500 s). If all drain, J-06 stands with real evidence. If one holds, run
a short search from it. Until then, word J-06 as untested above V* 3.

### RV-06. Four end-drop branches jump to another state before their reported limit

`review_checks.py branches` shows a large continuity residual at the top of
four branches. In each case the signature gains `end -u`, the pressure
jumps, and the contact line reaches x = −a (it has gone all the way round to
the far end).

| AR | θ | Last point on the branch | First point after the jump | ΔE* against continuity | Reported limit | Bracket to report |
|---|---|---|---|---|---|---|
| 1.1 | 60° | 4.4 (P* −0.27) | 4.6 (P* −0.85) | −0.17 | 4.875 unstable | 4.4-4.6 |
| 1.1 | 80° | 4.2 (P* +0.29) | 4.4 (P* −0.26) | −0.35 | 4.40 contact_fold | 4.2-4.4 |
| 1.5 | 60° | 5.6 | 5.65 | −0.02 | 5.65 self_proximity | 5.6-5.65 |
| 1.5 | 80° | 5.2 (P* +0.19) | 5.4 (P* −0.34) | −0.32 | 5.40 unstable | 5.2-5.4 |

The new state has lower energy than the branch would have had, keeps the
class "Side drop" and raises no event, so the F-S2B check accepted it after
its warm rerun. It is a drop that has wrapped the cross-section. Whether it
is a real equilibrium near occlusion or an under-resolved plug with a gas
channel is not known (Q-6). The circular references are consistent with the
corrected brackets: 4.33-4.39 at 60° and 4.04 at 80°.

Winners do not change, because the plug already wins from V* 3.4-4.0 at these
angles. P5-2's upper ends, P5-6's "end drop V* max" column and J-08's maximum
offsets do change.

Action (no engine): in `research/tools/t49_regime_folder.py`, end a branch
at the last point before a signature change whose energy residual exceeds
0.01 E*; rebuild the map and rerun the MATLAB producers. Render the first
post-jump dump of each case for the report. Product follow-up: make F-S2B
treat a signature change with a failed energy test as a boundary
(`class_change`-like), not as a continuation.

### RV-07. End-drop maximum volume against the stadium: agreement at AR 1.5, none at AR 3.0

The paper's maps carry the side droplet's maximum-volume curve (DEF). It is
traced (`paper-fig16-DE-dotted`, `-EF-dotted`, `paper-fig17-FE-lower`,
`-E-upper`) but no producer compares it.

| AR | θ | Ellipse end-drop maximum | Stadium (DEF) |
|---|---|---|---|
| 1.5 | 10° | 4.09 | 4.37 |
| 1.5 | 20° | above 6 (range end) | 5.63 |
| 1.5 | 40° | above 6 (range end) | 6.36 |
| 1.5 | 60° | 5.6-5.65 (RV-06) | 5.33 |
| 1.5 | 80° | 5.2-5.4 (RV-06) | 4.95 |
| 3.0 | 10°, 20° | unresolved | 9.1, 11.0 |
| 3.0 | 40° | 2.34 | 18.4 |
| 3.0 | 60° | 5.88 | 14.1 |
| 3.0 | 80° | 0.29 | 10.7 |

At AR 1.5 the two sections agree within 0.3-0.45 V* where both are resolved,
and both show the low value at 10°. This is the best support there is for
the AR 1.5 limits, including the 10° value that the Task 49 review flagged as
suspicious.

At AR 3.0 the ellipse values are 2 to 37 times smaller, and the failure
records do not show a physical limit:

- 40°: the first failed point has one negative mode with λ = −1.6e-4. Along
  the branch P* levels off at −1.12 and E* is linear in V*, which is a drop
  that is lengthening along the end. Nothing in that state suggests a limit.
- 60°: one negative mode, at V* 5.89.
- 80°: `contact_fold`, with Ritz values near +1.3. The branch has 4 points.

All AR 3.0 end-drop points also used the shared seed ramped from V* 1,
because the target-volume seed was refused ("Too big for a drop here"), and
RV-11 shows the ramp can trap AR 3.0 states.

Action: add the DEF comparison to J-10 and J-11 (no engine). Report the AR
3.0 values as "resolved up to", not as existence limits. Optional engine work
(about 5-10 job-h): continue the AR 3.0 branches at 40° and 60° to V* 8 from
their last accepted dumps, at refinement 2 or 3.

### RV-08. What the stability verdict measures, and which limits it supports

How the probe works (`gui/fluid/results.cpp`, `stabilityCommand` and
`parseStability`): gap energy is switched off, `g 5` runs, then
`eigenprobe 0` gives the inertia count (`negative`) and `ritz(-1e-3, 6)`
gives six eigenvalues nearest −1e-3; `lambda_min` is the smallest of those
six. Two consequences:

- `lambda_min` is not the most negative eigenvalue. Five failure records
  have `negative` = 1 with a positive `lambda_min` (for example AR 1.5, 80°:
  +0.0075). The negative mode there lies outside the Ritz window, so it is
  large and the instability is robust. The record should store the most
  negative eigenvalue.
- The probe state is not an equilibrium of the probe energy (gap off, five
  steps). At low angle this gives small spurious negative counts.

Evidence for the second point: the plug searches ran with `unstable`
disabled, so their accepted points keep their counts. Plugs in the circle are
stable (G-CC8), and these branches follow the prism law to 0.15 %. Yet:

| Branch | Points with negative modes | Largest count | Most negative λ |
|---|---|---|---|
| AR 1.1 plug, 10° | 11 of 24 | 7 | −5.5e-3 |
| AR 1.5 plug, 10° | 17 of 23 | 5 | −2.7e-3 |
| AR 1.5 plug, 20° | 5 of 23 | 2 | −6.8e-3 |
| AR 1.1 plug, 20° | 2 of 24 | 1 | −1.5e-3 |
| Plugs at 40°-80° | 0-4 | 1 | positive Ritz values |

So at θ ≤ 20°, one or two negative modes with |λ| below about 7e-3 do not
establish an instability. The end-drop limits sort as follows.

| Limit | First failed point | Reading |
|---|---|---|
| AR 1.1, 40°, upper 4.99 | 1 negative, λ = −8.9 | robust |
| AR 1.1, 10°, upper 5.76 | `self_proximity`, 0 negative | robust (the drop closes over) |
| AR 1.1, 20°, upper 5.71 | 1 negative, λ = −1.4e-4 | marginal; plausible, since the loop is near closure |
| AR 1.5, 10°, upper 4.09 | 1 negative, λ = −1.4e-3 | marginal; supported by the stadium (RV-07), see RV-09 |
| AR 1.5, 10°, lower 0.825 | 2 negative, λ = −2.0e-3 | marginal; AR 1.1 runs to 0.1 at the same angle |
| AR 3.0, 40°, upper 2.34 | 1 negative, λ = −1.6e-4 | not a limit (RV-07) |
| Lower limits at 0.11-0.41 (seven cases at AR 1.1 and 1.5) | 2-13 negative, `contact_fold`, some `loop_proximity` | mesh failure on small drops |

A true stability limit found by bisection also has a small λ at its first
failed point, so a small value does not by itself rule a limit out. The
approach along the branch decides it. At AR 1.5 and 10°, `lambda_min` wanders
between 3e-4 and 1e-3 and then reads −1.4e-3, which is not a clean approach
to zero.

Sleeves: the AR 1.1 sleeve at 10° has 2-4 negative modes on 4 of 8 points
(λ ≥ −7e-4), the same size as the plug noise. The AR 1.1 sleeve at 20° has
negative modes on 7 of 8 points, up to 79, and a continuity residual of 0.12
E*. It is not a clean branch and should not be reported as an existence
range.

Actions (no engine): report small-drop lower limits as "resolved down to";
mark the marginal limits; remove the 20° sleeve range or mark it
unconfirmed; drop the single-point "side drop wins at V* 0.2" cell at AR
1.1, 80°, which exists only because the end family's lower limit is 0.21.
Product follow-up: record the most negative eigenvalue; consider
re-equilibrating at gap 0 before the probe (the unbuilt half of F-S2A).

### RV-09. Low angles: the end drop is a liquid filament, and a 2-D model predicts where the plug cannot win

At AR 1.5 and 10° the end-drop branch has constant pressure (P* −1.19 to
−1.17 over V* 1-4.09) and an energy linear in volume (slope −1.186 per V*).
Free and wetted area grow in proportion to V. This is a liquid filament
lying along the end of the major axis, which lengthens as volume is added.

A 2-D model reproduces it. Take a circular-arc meniscus across the end of
the ellipse, symmetric about the major axis and meeting both walls at θ.
For each filling it gives the pressure P* and the energy per unit volume
e/A, which is the slope dE*/dV* of a long filament. A filament regime exists
when e/A has an interior minimum (there P* = e/A).
`review_checks.py filament` and `regime` give:

| AR | Filament optimum exists for | e/A at the optimum | Plug slope −cos θ · 2/L_ref |
|---|---|---|---|
| 1.1 | no angle | | −1.97 (10°) |
| 1.5 | θ ≤ about 10° | −1.208 (10°) | −2.030 |
| 2.0 | θ ≤ about 15° | −1.706 (10°), −1.466 (15°) | −2.148, −2.106 |
| 3.0 | θ ≤ about 30° | −2.981 (10°), −2.482 (15°), −2.096 (20°), −1.537 (30°) | −2.419, −2.372, −2.308, −2.127 |
| 5.0 | θ ≤ about 35° | −6.26 (10°), −4.27 (20°), −2.96 (30°) | −2.945, −2.810, −2.590 |

What follows:

1. **Check at AR 1.5, 10°.** The model's slope is −1.208; the engine branch
   gives −1.186 (1.8 % smaller in magnitude) and P* −1.17 to −1.19 against
   −1.209. That is the same size as the low-angle pressure error on plugs
   (RV-10). The model is a known answer for long end drops at low angle,
   where the campaign has no other oracle.
2. **One piece or two.** With a linear E(V), one filament of volume V and two
   of V/2 differ only by the end-cap cost. In the data the difference is
   0.004-0.009 E* over V* 3.6-4.09. The winner table's "split sleeve from
   3.8" at AR 1.5, 10° is below the resolution. The supported statement is:
   end filament up to its limit, two half-volume filaments from there to
   V* 5.03, plug above.
3. **Is the limit at 4.09 physical?** At AR 1.5 and 10° the optimum is
   shallow: the barrier in e/A toward fuller cross-sections is 0.009, and the
   optimum sits next to the pressure maximum (P* −1.19). The filament is
   near neutral stability, so a finite limit is plausible and also sensitive
   to the mesh. The stadium has 4.37. This is question Q-3.
4. **At AR 3.0 the filament undercuts the plug for θ below about 17°.**
   There e/A at the optimum is more negative than the plug slope (−2.98
   against −2.42 at 10°). A filament can lengthen without limit in an
   infinite tube, so its energy falls faster with volume than any plug's. In
   that range the plug is not the minimum at any volume, and a plug in
   contact with wetted ends would lose liquid to them, because the filament
   pressure is lower. The stadium does not do this: in a semicircular cap of
   radius R_E the lowest filament pressure is −cos θ L_ref/R_E = −1.85 at AR
   3.0 and 10°, above the plug's −2.38, so Jaron's AR 3.0 map has a plug
   region at every angle. This is a real difference between the two sections,
   and it follows U-8 and U-9: the liquid goes to the sharp ends and stays
   there.
5. **The AR 3.0 low-angle failures fit this picture.** The plugs at 10° and
   20° "run away" with `wall_touch`; the plug contact line at 40°-60° runs
   out along the ends (to |z| 1.5 against 0.82 on the flats); the end drops
   at 10° and 20° find no start. The predicted filament at 10° sits at
   x/a ≈ 0.92 with a meniscus radius of 0.28 in an end whose radius of
   curvature is 0.157. A mesh length of 0.2 cannot hold it. Part of what was
   recorded as mesh failure may be the liquid trying to wick into the ends.

This is a 2-D argument. It ignores the end caps of a finite filament and any
3-D instability. It is advisory until one engine run confirms it (Q-1).

Actions: add the filament law to the report as an advisory oracle (no
engine). Engine confirmation (about 2-6 job-h): at AR 3.0, θ = 10° or 15°,
seed a filament in one end with the model's cross-section (contact at
x/a ≈ 0.92 or 0.88), mesh length about 0.03 at the end, V* 0.3-1, and
compare dE*/dV* and P* with −2.98 or −2.48. If confirmed, candidate gate
G-CC14 (the next free number).

### RV-10. Low-angle plug pressure is 1-3 % low and drifts with volume

| Branch | P* from the engine, V* 3 → 6 | Prism value |
|---|---|---|
| AR 1.1, 10° | −1.961 → −1.938 | −1.973 |
| AR 1.1, 20° | −1.876 → −1.865 | −1.883 |
| AR 1.5, 10° | −1.996 → −1.971 | −2.030 |
| AR 1.5, 20° | −1.921 → −1.909 | −1.937 |

The energies on the same branches follow the prism law to 0.15 %. A pressure
that disagrees with dE/dV means the states are not exact minimizers; the
energy error is second order and the multiplier error first order. This
extends D-19 (C-07, θ = 20°, V = 5: 1.856 against 1.879): the deficit is
systematic at θ ≤ 20°, grows with volume, and appears at AR 1.1 and 1.5. It
is consistent with the spurious negative modes of RV-08, since both point to
low-angle states that have not finished relaxing along the wall.

No energy-based conclusion is affected. Pressure-based statements at θ ≤ 20°
carry a 1-3 % caveat. Action: add this table to D-19 (no engine).

### RV-11. Large end drops still start from a ramped seed

Every end-drop row above the seed size records `seed_fallback`: "Seed at
target volume: Too big for a drop here". So the seed-at-target fix
(`ce452f01`) does not reach them; they are cold from the shared V* 1 seed or
warm from a neighbour. At AR 1.1 and 1.5 the continuity residuals are under
0.01 E*, so there is no sign of a trapped state. At AR 3.0 the ramp trap was
demonstrated for plugs (−2.30 against −3.106), and the end drops there have
no independent check. Product follow-up: an elongated drop seed at the target
volume.

### RV-12. The AR 3.0 map is not a minimum-energy map

- The plug exists in the table only at 40°, from a run with `contact_fold`
  and `loop_proximity` non-terminal. Twelve of its 13 points have negative
  modes (up to 17), its continuity residual is 0.06 E*, its energy is
  mesh-dependent (T-4: −0.21; T-5 slope −6 %).
- The end-drop branches stop early (RV-07), which creates the "split sleeve
  wins" cells: 2.4-4.6 at 40°, 5.9-6.0 at 60°, 0.4-0.5 at 80°. Where a single
  end drop exists it beats two half drops, so these cells are artifacts.
- The plug probably wins inside the window at 60°. The s2b7 gate run
  `20261115-083609-1` gave a plug at V* 8 with E* = −4.685 (3.1 % residual
  fold). With the prism slope −1.228 this line crosses the end-drop branch
  at V* ≈ 4.8. The fold makes that uncertain by roughly ±0.5. The map
  currently says the end drop wins to 5.8.
- At 40° the same estimate gives a crossing at V* 4.7-5.6 (the folded plug
  branch against the end drop extrapolated at its P* of −1.12, or the
  stadium's plug values from thesis Figs. 5.8-5.9).
- The stadium boundary is at 6.0-6.7 (Fig. 17), outside the campaign window
  of V* ≤ 6.

Action (no engine): present AR 3.0 as existence and energy data for the end
drop only, with the estimates above marked as estimates, and no winner map.
J-16 stays open. Engine option: one clean large-volume plug at 60° or 80°
gives the whole plug line through the prism law.

### RV-13. The circular-tube map targets still rest on the Task 47 map

After the F-S2B fix only C-01 was re-collected. J-03, C-04, C-05, C-06 and
J-14 still use the Task 47 regime map, in which the drop branch ended at
V* 1.1-1.6 (a tool artifact). J-03's ten gaps and C-04's 71 coverage gaps
follow from that. C-02 and C-03 use sleeve runs from before the seed fix
`3083a38c`; that evidence is recorded as invalid.

What is independently established for the circle: plugs (exact, J-01, J-02);
drop limits at 30°-70° within 0.03-0.07 of PoF Fig. 6 (C-01); drop energies
within 0.005 of PoF Fig. 13 where they exist; the annulus/plug crossing from
the oracle within 0.004 of curve IKC at 10° and 20°; G-CC5.

Action: either rerun the circular drop family for the map on the current
server and re-collect (roughly 8 searches at 0.6-1 job-h each at refinement
2, more than half the remaining budget with replays), or state in the report
that these five targets are stale and list the independent checks. This is
decision Q-8.

### RV-14. Winner margins at AR 1.1, 10° are below the resolution

Three wetting states are almost degenerate there:

| V* | End drop | Connected sleeve (negative modes) | Side-seeded drop | Plug |
|---|---|---|---|---|
| 3.0 | −2.793 | −2.787 (0) | −2.732 | −1.620 |
| 3.5 | −3.310 | −3.325 (0) | −3.263 | −2.605 |
| 4.0 | −3.840 | −3.895 (4) | −3.809 | −3.592 |
| 4.3 | −4.166 | −4.249 (2) | | −4.183 |

The sleeve's margin is 0.004 at V* 3.2, 0.015 at 3.5 and 0.055-0.066 at
4.0-4.3. The sleeve branch has a 0.5 V* step (linear interpolation error
about 0.004), up to four negative modes, and the campaign's energy gates are
0.02-0.05 E*. So the lower edge of the sleeve window (reported 3.2) is not
resolved: the end drop and the sleeve are tied from about V* 2.5 to 3.5. The
upper edge (4.3-4.4, sleeve to plug) is resolved and agrees with the circular
value 4.36.

Action (no engine): give the winner table a tie threshold (0.02 E* is the
J-02 gate) and print ties as "unresolved between A and B". Optional engine
work: the AR 1.1, 10° sleeve at step 0.1 over V* 2.5-4.5.

### RV-15. The side-seeded branch at AR 1.1, 10°

The side-seeded family keeps a branch at AR 1.1 and 10° (V* 0.5-4.1, 24
points, zero negative modes). Its energy is 0.03-0.06 E* above the end drop
at every volume. U-8 says a drop centred on the flatter side is an
equilibrium by symmetry but should have one unstable mode (sliding toward an
end). At AR 1.1 that mode is weak, and the probe cannot see eigenvalues
below a few 1e-3 (RV-08). So the report should call this a higher-energy
equilibrium whose stability is not resolved, not a stable side drop. A cheap
CLI test settles it: rotate the state a few degrees about the tube axis and
relax.

### RV-16. Record hygiene

- `reports/replication.md` has a stale status table; regenerate it or delete
  it in favour of the HTML.
- `README.md` describes Task 47 and the re-baseline but not map-3, Tasks
  49-51 or the Problem 5 report.
- P5-1 has gate kind `numeric` with no tolerance, so `target_evaluate`
  cannot pass it. The quantity is an analytic identity (engine E*/energy
  against 1/L_ref²). A tolerance has to be fixed with a recorded reason
  (Q-9).
- D-07 (annulus lower limit at AR 1.1): the solved sleeve at 10° exists down
  to V* 1.0, which is the search's range end, so no lower limit was found.
  Say so.
- Deferred targets (J-04, J-12, J-16, T-1, T-2, and the IDs never created)
  must stay visible in the final report. J-12 can be closed now (RV-03).

## A.4 Assessment by target

| Target | Recorded status | Assessment |
|---|---|---|
| J-01, J-02 | matched | Sound. |
| J-03, C-04, C-05, C-06, J-14 | needs_review | Stale: built on the Task 47 map (RV-13). |
| C-01 | needs_review | Sound at 30°-70° (0.03-0.07 above PoF). 10° runs to the range end; 80° unresolved. |
| C-02, C-03 | discrepancy, needs_review | Sleeve evidence invalid; not rerun after the seed fix. |
| C-07 | discrepancy | One pressure metric; part of the systematic low-angle deficit (RV-10). |
| J-05 | needs_review | Offsets are a figure problem (RV-04). Compare with the oracle instead. |
| J-06 | needs_review | Not established (RV-05). |
| J-08 | needs_review | Pairing with Fig. 11 is right; Fig. 10 does not belong here (RV-01). Recompute after RV-06. |
| J-09 | needs_review | `side-plug` is not like for like (RV-03); `endcap-side` needs RV-02. |
| J-10 | needs_review | `side-plug` sound. Add the DEF comparison (RV-07). |
| J-11 | needs_review | Only one comparable value; AR 3.0 unresolved (RV-12). |
| J-12 | not_started | Can be written now: false in the ellipse (RV-03). |
| J-16 | not_started | Blocked by RV-12. |
| P5-1 | needs_review | Correct; gate has no tolerance (RV-16). |
| P5-2 | needs_review | Needs RV-05, RV-06, RV-07 and RV-08 before it is cited. |
| P5-3 | needs_review | AR 1.1 and 1.5 sound except the tie zones (RV-09 item 2, RV-14). AR 3.0 is not a winner map (RV-12). |
| P5-4 | needs_review | Plug minimum sound. AR 1.1 `side-plug` relabel (RV-03). |
| P5-5 | needs_review | Sound; add RV-15. |
| P5-6 | needs_review | Connected-sleeve statement depends on RV-05. AR 3.0 row is an artifact. AR 1.5, 10° stands if the 4.09 limit is accepted. |
| T-3, T-4, T-5 | needs_review | Sound at AR 1.1 and 1.5. AR 3.0 values carry the fold caveat. |
| J-04, T-1, T-2 | not_started | Deferred (U-14, U-15). |

## A.5 Work list

No engine time:

1. Truncate the four jumped branches and rebuild the map (RV-06).
2. Add the tie threshold to the winner tables (RV-14, RV-09 item 2).
3. Fix D-28 and D-29; add the Fig. 13 discrepancy; update D-19 (RV-01,
   RV-03, RV-04, RV-10).
4. J-05 against the oracle; J-08 without Fig. 10; J-10 and J-11 with the DEF
   curve; `endcap-side` as a geometric transition; J-12 result (RV-01 to
   RV-04, RV-07).
5. Relabel limits in P5-2: robust, marginal, "resolved to" (RV-07, RV-08).
6. AR 3.0 section without a winner map (RV-12).
7. Report text: family mapping table, filament law, stale circular targets
   (RV-01, RV-09, RV-13).

Engine time, in priority order (about 43 job-h remain):

1. AR 1.5 sleeves at V* 4-5, θ 10° and 20° (RV-05): 4-8 job-h.
2. Filament confirmation at AR 3.0, θ 10° or 15° (RV-09): 2-6 job-h.
3. AR 3.0 end drops at 40° and 60° continued to V* 8 (RV-07): 5-10 job-h.
4. One clean AR 3.0 plug at large volume, 60° or 80° (RV-12): 2-4 job-h.
5. Circular drop family for J-03 (RV-13): 8-12 job-h. Only if Q-8 says so.

Single-host rule still applies: check `ListAgents` and the live runner state
before starting anything, and append to a live batch instead of starting a
second runner.

---

# Part B. Report draft

Draft 1, 2026-11-17. Numbers are from `data/results/ellipse-map-3` unless
stated. Passages marked **[pending]** depend on a finding in Part A or on a
final run.

## B.1 Question

Course Problem 5: in an elliptic tube, compare the droplet, the plug and the
sleeve. (a) Over what range does each shape exist? (b) Where more than one
exists, which has the lowest energy? Compare with Jaron's thesis.

Setting: zero gravity, a wetting liquid (θ from 10° to 80°), an infinite
straight tube whose cross-section is a true ellipse with perimeter 2π. The
aspect ratios are 1.1, 1.5 and 3.0 and the angles 10°, 20°, 40°, 60° and
80°. Volumes run from V* 0.1 to 6.

## B.2 Method

- **Engine.** Surface Evolver 2.30c as built on this branch, driven through
  the fluid modeler. Its difference from stock 2.30c is measured in
  `planning/fluid/validation/CC12-engine-equivalence.md` **[pending: Tasks
  54-55]**.
- **Model.** The tube wall is an exact level set and is not meshed. Wetting
  energy, the volume under the omitted wall and the gap energy on the concave
  wall are line integrals on the contact line (Collicott guide ch. 10,
  `CONVEX` constraint; every reported energy uses gap constant 1). Models are
  full 3-D, with no symmetry planes.
- **Energy.** E = A_free − cos θ · A_wetted with σ = 1. Scaling uses
  L_ref = sqrt(A/π), the scale of paper Eqs. 15-16.
- **Families.** Each family is a starting shape followed in volume by
  continuation: end drop (a drop at an end of the major axis), side-seeded
  drop (a drop on the flatter side), plug, connected sleeve, and the split
  sleeve, which is two end drops of half the volume each and is derived from
  the end-drop branch.
- **Existence.** A branch ends at a terminal event: `self_proximity` (two
  sheets meet), `loop_proximity` (two contact loops meet), `contact_fold`,
  `wall_touch`, or `unstable` (a negative Hessian eigenvalue). Limits are
  bisected to 0.0125 V*. A point is accepted only if its energy is
  continuous with its neighbour's energy and pressure.
- **Energy comparison.** After the existence stage, the lowest-energy family
  at each (AR, θ, V*) on a 0.1 grid. Differences under 0.02 E* are reported
  as ties **[pending: RV-14]**.
- **Mesh.** Mesh length 0.2; end drops at refinement 2, plugs and sleeves at
  refinement 1.
- **Evidence.** Every boundary run and every cited point replays in a fresh
  CLI process at 1e-12 relative energy.

Naming against Jaron (stadium):

| Jaron | This report |
|---|---|
| End-cap droplet (wets the circular end only) | end drop, small volumes |
| Side droplet (wets one end cap and both flats) | end drop, larger volumes |
| Flat droplet (wets a flat only) | side-seeded drop |
| Annulus | connected sleeve |
| Plug | plug |

## B.3 Validation

| Check | Result |
|---|---|
| Plug minimum volume, circular tube, against the closed form (J-01) | within 0.05 V* at eight angles |
| Minimum plug energy, circular tube (J-02) | within 0.02 E* |
| Plug energy slope in the ellipse against −cos θ · P/A (T-5) | within 0.15 %; pressure within 0.1 % at θ ≥ 40°, 1-3 % low at θ ≤ 20° |
| Sleeve in a circular tube, θ = 10°, V* = 3, against the axisymmetric solution (G-CC5) | 5.4e-4 and 4.6e-4 against a gate of 2e-3 |
| Drop maximum volume, circular tube, against PoF Fig. 6 (C-01) | 0.03-0.07 above at 30°-70°; 10° and 80° not resolved |
| Drop energy over free-sphere energy, circular tube, against PoF Fig. 13 | within 0.005 where the drop was solved |
| Engine scaling against 1/L_ref² (P5-1) | equal at AR 1.1, 1.5, 3.0 |

Known limits of the validation:

- The circular minimum-energy map (J-03) and the claims that depend on it
  were computed before a tool fix and have not been redone **[pending:
  Q-8]**.
- The stability probe gives small spurious negative counts at θ ≤ 20°
  (RV-08). Limits that rest only on such a count are marked "marginal"
  below.
- Sleeve energies are validated at one point (θ = 10°, V* = 3).

## B.4 Ellipse geometry

| AR | a | b | A | L_ref | End radius of curvature b²/a |
|---|---|---|---|---|---|
| 1.1 | 1.0470 | 0.9518 | 3.1309 | 0.9983 | 0.865 |
| 1.5 | 1.1881 | 0.7921 | 2.9564 | 0.9701 | 0.528 |
| 3.0 | 1.4104 | 0.4701 | 2.0831 | 0.8143 | 0.157 |

The stadium with the same AR and perimeter has an end-cap radius of 0.940,
0.759 and 0.440. At AR 3.0 the ellipse's ends are almost three times
sharper, and that difference drives the largest disagreements with Jaron.

## B.5 Existence ranges (part a)

### Plug

The plug exists for every volume above a minimum, where its two menisci
meet.

| AR \ θ | 10° | 20° | 40° | 60° | 80° |
|---|---|---|---|---|---|
| Circle (closed form) | 2.02 | 1.84 | 1.36 | 0.82 | 0.27 |
| 1.1 | 2.06 | 1.89 | 1.40 | 0.85 | 0.30 |
| 1.5 | 2.05 | 1.95 | 1.45 | 0.875 | 0.30 |
| 3.0 | unresolved | unresolved | 1.37-1.57 (fold caveat) | unresolved | unresolved |

At AR 3.0 the plug's contact line runs out along the sharp ends and the mesh
folds there; refining makes it worse. At 10° and 20° the solve does not
settle at all. Section B.7 gives a physical reason to expect this at low
angle.

### End drop

Upper limit of the single drop at an end of the major axis:

| AR \ θ | 10° | 20° | 40° | 60° | 80° |
|---|---|---|---|---|---|
| Circle (PoF Fig. 6) | 4.98 | 5.39 | 4.77 | 4.33 | 4.04 |
| 1.1 | 5.76 (closes over itself) | 5.71 (marginal) | 4.99 (unstable) | 4.4-4.6 | 4.2-4.4 |
| 1.5 | 4.09 (marginal) | above 6 | above 6 | 5.6-5.65 | 5.2-5.4 |
| Stadium AR 1.5 (paper Fig. 16) | 4.37 | 5.63 | 6.36 | 5.33 | 4.95 |
| 3.0 | unresolved | unresolved | at least 2.34 | at least 5.88 | at least 0.29 |

**[pending: RV-06 for the 60° and 80° brackets; RV-07 for AR 3.0.]**

- The drop grows around the wall as volume increases. At AR 1.1 its contact
  line reaches the far end of the major axis near V* 4-5, and the branch ends
  soon after, as in the circular tube.
- At 60° and 80° the branch ends in a jump to a lower-energy state in which
  the contact line has gone all the way round. That state is not counted as
  the end drop **[pending: Q-6]**.
- At AR 1.5 the ellipse and the stadium agree within 0.3-0.45 V*.
- At AR 3.0 the listed values are where the computation stopped. The stadium
  drop exists to V* 10-18.
- Small drops were resolved down to V* 0.1-0.2 (0.4 at AR 1.5, 40°; 0.83 at
  AR 1.5, 10°). These are limits of the mesh, since a small drop at the end
  exists at any volume.

### Side-seeded drop

A drop started on the flatter side does not give a stable branch. Of 15
searches, 12 found no acceptable start: the starts converged with one or
more negative modes or as a drop at an end. The exception is AR 1.1 at 10°
(V* 0.5-4.1), where a side-centred state persists with an energy 0.03-0.06
E* above the end drop; its stability is not resolved **[pending: RV-15]**.
This is Collicott's point that the liquid migrates to the small sides, and it
differs from the stadium, where a drop can rest on a flat.

### Connected sleeve

| AR | θ | Result |
|---|---|---|
| 1.1 | 10° | exists over the whole searched range, V* 1-4.5 |
| 1.1 | 20° | states found for V* 1-4.25, but with many negative modes; not confirmed |
| 1.1 | 60° | no start (the film folds or touches the wall) |
| 1.5 | 10°, 20°, 60° | no start at V* 2 and 3: the film drains off the flatter sides until it touches the wall |
| 2.0, 3.0 | 10° (2.0), 20° (3.0) | no start at V* 2 and 3 |

**[pending: RV-05.]** The AR 1.5 result covers only V* ≤ 3. Jaron's stadium
annulus at AR 1.5 exists only above V* 3.3 (10°) and 2.9 (20°), so the two
do not yet contradict each other.

### Split sleeve

Two end drops of half the volume, one at each end of the major axis, exist
wherever the end drop of half the volume exists. In an infinite tube the two
pieces need not face each other. The split sleeve matters only above the
single end drop's maximum volume, because below it one drop has lower energy
than two.

## B.6 Minimum-energy shapes (part b)

Volume at which the plug takes over from the lowest wall-bound state:

| AR \ θ | 10° | 20° | 40° | 60° | 80° |
|---|---|---|---|---|---|
| Circle (PoF Fig. 16, curve IKC) | 4.36 | 3.99 | 3.54 | 3.33 | 3.24 |
| 1.1 | 4.3-4.4 (from the sleeve) | 4.03 | 3.66 | 3.47 | 3.40 |
| 1.5 | 5.03 (from two end filaments) | 4.61 | 4.20 | 4.02 | 3.95 |
| Stadium AR 1.5 (paper Fig. 16) | 4.19 | 4.66 | 4.35 | 4.14 | 3.99 |
| 3.0 | see B.7 | see B.7 | about 4.7-5.6 (estimate) | about 4.8 (estimate) | unresolved |
| Stadium AR 3.0 (paper Fig. 17) | 6.67 | 6.50 | 6.15 | 5.98 | 5.95 |

**AR 1.1.** The end drop is lowest up to V* 3.4-4.0 and the plug above. At
10° the connected sleeve is lowest between them and gives way to the plug at
4.3-4.4, as the annulus does in the circular tube (4.36). Below about V* 3.5
the sleeve and the end drop differ by less than 0.02 E*, so where the sleeve
window starts is not resolved **[pending: RV-14]**. The map is continuous
with the circular map.

**AR 1.5.** The end drop is lowest up to V* 3.95-4.6 and the plug above, in
agreement with Jaron's stadium within 0.15 V* at 20°-80°. At 10° the end drop
is a filament along the end (B.7). It ends at V* 4.09; from there to 5.03 two
half-volume filaments are lower than the plug **[pending: Q-3]**. Jaron has
the plug from 4.19; he did not consider two droplets.

**AR 3.0.** No minimum-energy map can be given. The end drop is the lowest
resolved state wherever it was resolved. The plug was not solved reliably.
Estimates from the plug's exact energy slope put the takeover near V* 5 at
40° and 60°, below the stadium's 6.0-6.2 **[pending: RV-12]**.

Split sleeve against plug above the end drop's maximum (P5-6): the plug is
lower by 1.7-5.5 E* at AR 1.1 and by 3.5-4.5 at AR 1.5 for 60°-80°. The split
sleeve is lower only at AR 1.5, 10°, up to V* 5.03.

## B.7 Physics

**The liquid goes to the ends (U-8).** For a wetting liquid the wall energy
favours the most curved part of a concave wall. Every drop that is free to
move ends at an end of the major axis.

**Low angles: filaments.** At AR 1.5 and 10° the end drop has a constant
pressure (P* ≈ −1.18) and an energy linear in volume (−1.186 per V*): the
liquid lies along the end as a filament of fixed cross-section that lengthens
with volume. A 2-D model of that cross-section (a circular meniscus across
the end, meeting the walls at θ) gives −1.208, within 2 %. The model says
when such a filament exists: for θ up to about 10° at AR 1.5, 15° at AR 2,
30° at AR 3 and 35° at AR 5, and never at AR 1.1. At larger angles the end
drop stays compact and grows fatter.

**Sharp ends can keep the plug from ever winning [pending: Q-1].** A filament
gains energy −P* per unit volume without limit, since it can always
lengthen. At AR 3.0 the model's filament gains 2.98 per V* at 10° and 2.48
at 15°, more than the plug's 2.42 and 2.37. So for θ below about 17° at AR
3.0 (and below about 35° at AR 5.0) the plug is not the minimum at any
volume, and a plug touching wetted ends would drain into them. In Jaron's
stadium the end cap is blunter (radius 0.44 against 0.157), the filament
gains only 1.85, and the plug wins at large volume at every angle. This is
the main qualitative difference the ellipse makes, and it is a prediction of
the 2-D model, not yet an engine result.

**The sleeve splits (U-9).** At AR 1.5 and V* ≤ 3 a connected sleeve thins
on the flatter sides until the film touches the wall, leaving liquid at the
two ends. The same preference for the ends appears in Jaron's Fig. 14.
Whether a connected sleeve survives at larger volume at AR 1.5 is open
**[pending: RV-05]**.

**One piece or two.** Jaron argues from concave E(V) curves that a single
interface always beats two half-volume ones. That holds where the single
piece exists. Above its maximum volume, two pieces can be the lowest state,
as at AR 1.5 and 10°. For a filament E(V) is linear, so one piece and two
differ only by the cost of the extra pair of ends (under 0.01 E* here).

## B.8 Comparison with Jaron

| Quantity | Ellipse against stadium | Reading |
|---|---|---|
| Plug minimum volume, AR 1.1 and 1.5 | within 0.06 V* | no shape effect at this resolution |
| Minimum plug energy (thesis Fig. 5.9 is one meniscus) | within 0.07 E* | agrees |
| Plug E-V lines (thesis Fig. 5.10) | slope 0.15 %, level 0.015 E* | agrees; settles thesis Eq. 4.18 |
| Drop/plug boundary, AR 1.5 | within 0.15 V* at 20°-80° | agrees |
| End-drop maximum volume, AR 1.5 | within 0.3-0.45 V* | agrees in pattern |
| End-drop E-V (paper Fig. 11) | mean offset within 0.04 E* (AR 1.1), 0.01-0.15 (AR 1.5), 0.24-0.36 (AR 3.0) | agrees at low AR; AR 3.0 differs, as the end shapes do |
| Drop/plug boundary, AR 1.1 | ellipse 3.4-4.3, paper Fig. 15 2.0-2.6 | not comparable: the paper's line is where its side-droplet model ends (contact line at the second end cap); the ellipse value is an energy crossing and matches the circular tube |
| Annulus E-V (paper Fig. 13) | ellipse 1.0-1.5 E* above | the figure is 0.5-0.75 E* below the circular annulus at AR 1.01; not usable for levels |
| Largest AR with a connected sleeve | stadium 1.7; ellipse at least 1.1 | open (RV-05) |
| AR 3.0 map | not obtained | see B.7 |
| Flat droplet (paper Fig. 10), bridge | not solved | outside the campaign |

Notes on the sources, recorded as discrepancies: paper Eq. 13 has a sign
slip (D-01); the inequality signs in Eqs. 1 and 4 are misprinted (D-02);
Fig. 10's ordinate does not follow Eq. 16 (RV-01); the 2006 paper's worked
example is rounded (D-12).

## B.9 Limitations

1. AR 3.0 is unresolved for plugs at all angles and for end drops at 10° and
   20°; no winner map.
2. Stability verdicts at θ ≤ 20° are noisy; four limits are marked marginal.
3. Sleeves were searched only at 10°, 20° and 60°, with seeds at V* 2 and 3
   above AR 1.1.
4. Plug pressures at θ ≤ 20° are 1-3 % low; energies are not affected.
5. The circular minimum-energy map was not redone after the tool fix.
6. AR 1.01, 2.0 and 5.0, the bridge, the flat droplet, non-wetting angles
   and the stadium itself were not solved (J-04, J-12, J-16, T-1, T-2 and
   the deferred targets).
7. The window is V* ≤ 6; the stadium's AR 3.0 boundaries lie beyond it.

## B.10 Open questions in this report

1. Does the engine confirm the filament model at AR 3.0 and low angle, and
   with it the statement that the plug never wins there? (Q-1)
2. Is the end-drop limit at AR 1.5, 10° (4.09) a physical limit? (Q-3)
3. Does a connected sleeve exist at AR 1.5 for V* 4-5? (RV-05, Q-4)
4. What is the wrapped state that the 60° and 80° end drops jump to? (Q-6)
5. Should "split sleeve" be reported as a shape in its own right, given that
   it is two independent end drops? (Q-5)
6. How should the AR 1.1 difference from paper Fig. 15 be stated to
   Collicott? (Q-2)
7. Is the stale circular map acceptable for the final report? (Q-8)

---

# Part C. Ambiguities to sort out

Science questions (for Henry, and where marked, for Professor Collicott):

- **Q-1. Filament model and "no plug" at sharp ends.** The 2-D model
  predicts that at AR 3.0 the plug is never the minimum for θ below about
  17°. It ignores filament end caps and 3-D instabilities. Confirm with one
  engine run (RV-09) before it goes in the report as a result. Collicott
  will know whether this is the expected critical-wetting behaviour for a
  smooth section.
- **Q-2. Paper Fig. 15 (Collicott).** The paper says the AR 1.1 side droplet
  becomes unstable when its contact line touches the second end cap, and
  draws the plug as the minimum from there. The ellipse drop continues to
  V* 4.2-5.8 and the plug takes over by energy at 3.4-4.3, as in the circular
  tube. Is the stadium instability physical, or a limit of the side-droplet
  datafile (contact line bound to one cap and the flats)? The answer decides
  how P5-4 words the AR 1.1 difference.
- **Q-3. End-drop limit at AR 1.5, 10°.** 4.09 in the ellipse and 4.37 in
  the stadium agree, but the probe evidence is one small negative mode, and
  a filament in an infinite tube has no obvious maximum. The 2-D model puts
  this case at the edge of the filament regime (barrier 0.009). If the limit
  is not physical, the split-sleeve window 4.09-5.03 disappears and the end
  filament simply continues to the plug crossing near 5.0.
- **Q-4. Connected sleeve at AR 1.5.** Untested above V* 3 (RV-05).
- **Q-5. What the split sleeve is (Collicott, U-9).** The campaign derives
  it as two independent end drops, E = 2 E_drop(V/2). Is that the object
  meant by "liquid on top and bottom, split", or is it a single connected
  state with a thin film between the two ends? If two independent drops, it
  can win only above the single drop's maximum volume, and it is the same
  thing as "two droplets".
- **Q-6. The wrapped state** after the jump at 60° and 80° (RV-06): a real
  equilibrium near occlusion, or an under-resolved plug? Pictures of the
  post-jump dumps would settle the wording.
- **Q-7. Which limits are physical.** The marginal limits in RV-08 (AR 1.1
  at 20°, AR 1.5 at 10° upper and lower, AR 3.0 at 40°) need either a
  targeted check or a "not established" label. Choose per limit.
- **Q-8. Circular baseline.** Rerun the circular drop family so that J-03,
  C-04, C-05, C-06 and J-14 are current (8-12 job-h), or report them as
  stale with the independent checks listed in RV-13?
- **Q-9. P5-1 tolerance.** The gate needs a tolerance fixed with a reason.
  The quantity is an analytic identity; a relative 1e-6 would be natural.
- **Q-10. AR 3.0 in the final report.** Present it as unresolved with
  estimates (RV-12), or spend the remaining budget on the runs in A.5 items
  2-4 to get a partial map?
- **Q-11. Tie threshold.** 0.02 E* is proposed (the J-02 gate). It turns the
  lower edge of the AR 1.1, 10° sleeve window and the AR 1.5, 10°
  one-or-two-filament question into reported ties.
- **Q-12. Low-angle pressure deficit** (RV-10): accept as a stated 1-3 %
  caveat, or investigate (longer relaxation at one point) before the report
  is final? C-07 stays a discrepancy either way.

Definitions to fix in the text (no decision needed, but they have caused
errors):

- "Side droplet" (Jaron) is the end drop here; the campaign's side-seeded
  drop is Jaron's flat droplet (RV-01).
- Paper Fig. 10 is the flat droplet; paper Fig. 11 is the side droplet.
- The end-cap/side line in Jaron's maps is a geometric transition (RV-02).
- Curve IKC of the circular map is annulus/plug below about 21° and
  drop/plug above (RV-03).
- `lambda_min` in the run records is the smallest of six Ritz values near
  −1e-3, not the most negative eigenvalue (RV-08).
- A reported end-drop "limit" may be a physical limit, a jump to another
  state, or the point where the computation stopped. The report must say
  which (RV-06, RV-07, RV-08).

Process items:

- The findings in Part A are review evidence. None is a research result
  until its producer is changed and the target re-evaluated.
- D-28 and D-29 need rewriting, a new discrepancy is needed for Fig. 13, and
  D-19 needs the table in RV-10. These are `research.json` writes through
  the research tools.
- Tasks 54-55 may add an engine-difference caveat to B.2. Nothing else in
  this file depends on them.
