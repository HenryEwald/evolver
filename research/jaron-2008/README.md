# Capillary channels: Jaron 2008 and Problem 5

Task 47 is complete. The manifest records each target's current status,
fixed tolerance and trace approvals. The engine is the numerical authority.
Every reported result needs a run id and passing fresh CLI replay at 1e-12
relative energy, or oracle provenance.

The November 10 continuation uses the schema repair in product commit
`b74a2ea8` (`data/inputs/map-schema-release.json`). All 351 selected family
runs have recorded replay passes. The circular map has completed both stages:
327 accepted points, 44 boundaries and 244 winner rows. Its 351 replay sources
also include 24 successful boundary diagnostics. The completed tables retain
their original hashes. Henry raised the job-hour total to 205 and 210 on
November 11 and to 212 on November 13 (`data/inputs/budget-approvals.json`);
the budget is 212 job-hours, six engines, 16 GB and 20000 points. A host exit
on November 12 left interrupted records, recovered with Henry's approval; the
recovery fault it exposed is fixed in `ea18a91f`, and the five ledger rows it
wrote are corrected in `data/inputs/ledger-corrections.json`.

**Re-baseline (November 13-14, Option B session 2).**

- **Why.** The Task 47 drop limits (1.1-1.6 V*) were tool artifacts. Henry
  approved two fixes:
  - F-S2B (`e4aac339`, `dfefb751`): warm reruns on a signature change, an
    energy jump or a terminal cause;
  - `contact_fold` (`7595c932`).
- **Budget.** Henry approved 407 job-hours, 32 GB and 13 concurrent engines.
- **Runs.** The drop maxima were rerun through `research/tools/campaign.py`
  with the job lists in `data/inputs/rebaseline-*.json`. Pinned servers are in
  `data/inputs/s2b-release.json`. θ = 50 and 80 used refinement 2 (ruling
  R-78).
- **C-01.** Re-collected (`scripts/assemble_rebaseline_raw.py`, then the
  collector and MATLAB) and now `needs_review`. Limits at 30-70 lie 0.03-0.07
  above PoF Fig. 6. θ = 10 runs to the range end, and θ = 80 stops where its
  contact line folds.
- **Sleeves.** Annulus spot checks against the axisymmetric oracle fail by
  0.12-0.37 E* even at CG 3000. The C-02/C-03 sleeve evidence is therefore
  invalid, and sleeve work waits for a product fix card (Henry, November
  14).
- **Records.** Both findings are recorded as discrepancies. The analysis is in
  `.sdd/capillary-channels/session2-triage.md`.

**Problem 5 (Tasks 48-51, November 15-17).**

- **Map.** The elliptic map is `data/results/ellipse-map-4` (AR 1.1, 1.5 and
  3.0; 10-80 deg; V* 0.1-6). It is built by `research/tools/t49_regime_folder.py`
  and the `regime_map_run` energy stage. `scripts/collect_ellipse_evidence.py`
  freezes it into `data/tables/ellipse-regime/` and `data/inputs/`.
  `matlab/ellipse_map_comparisons.m`, `matlab/ellipse_maps.m` and
  `matlab/ellipse_sleeves.m` write the J, T and P5 results.
- **Map-4.** Map-4 is map-3 with four end-drop branches cut where they jump to
  another state (review RV-06). Its `task49-review.md` lists them.
- **Reports.** `reports/problem5.html` is the readable report
  (`scripts/build_problem5_report.py`); `reports/replication.html` is the
  evidence appendix.
- **Review.** `reports/capillary-channels-review.md` (2026-11-17) is the review
  behind the second edition. Its no-engine items are done. Its engine runs
  (RV-05 sleeves, RV-09 filament, RV-06 replays) used
  `data/inputs/rv05-sleeve-jobs.json` on state `build-mcp-gui/cc-rv05`.
- **Open questions.** Q-1 to Q-12 in that review are Henry's decisions.

The [November 18 diagnostics](reports/plug-diagnostics.md) follow up on the
low-angle filament argument, the pressure deficit and the folded AR 3 plugs.
They include independent height-graph calculations and paired native CLI
runs, with reproduction commands and links to the numerical records.

The [November 18–19 rerun](reports/channel-rerun.md) records the production
60° plug controls, the 40° proximity brackets, and the AR 1.5 filament
continuation tests. The linked job list and evidence include the supplied
meshes' provenance and fresh replay results.
The [rerun handoff](reports/rerun-handoff.md) gives the next production
cases, their starting dumps, acceptance checks and available run budget.

The circular-tube targets J-03, C-04, C-05, C-06 and J-14 below still rest on
the Task 47 map and are stale (review RV-13, decision Q-8).

All 351 map replay sources pass. The map tables are frozen in
`data/tables/circular-regime/`. J-03 is `needs_review`: its result is partial,
with 10 gaps where the IKC and OK boundaries have no unique equal-energy
crossing inside adjacent winner cells (discrepancy D-27). C-06 and J-14 are
`needs_review` by design and wait for human review.

## Sources

- J. M. Jaron and S. H. Collicott, Two-phase Static Capillary Phenomena in Flattened Tubes, 46th AIAA Aerospace Sciences Meeting, AIAA 2008-826, DOI 10.2514/6.2008-826.
  Local file: `source/jaron-collicott-2008.pdf`; SHA-256 `c77e6ae6e6baff1c567f40df2d4475ade4fcb17779dc76204cad3d81855ef008`.
- J. M. Jaron, Static Two-Phase Solutions in a Laterally-Compressed Circular Cylinder in Zero Gravity, M.S. thesis, Purdue University, August 2007.
  Local file: `source/jaron-2007-ms-thesis.pdf`; SHA-256 `5b21af429409215283a9de7bf7994923e98229edad9dea4807207eb524b57940`.
- S. H. Collicott, W. G. Lindsley and D. G. Frazer, Zero-gravity liquid-vapor interfaces in circular cylinders, Phys. Fluids 18, 087109 (2006), DOI 10.1063/1.2345026.
  Local file: `source/collicott-lindsley-frazer-2006.pdf`; SHA-256 `b0a2c613ba2902294abe89787ff34de3027c11e8a7b8fed9c6f351af93e2ad8e`.

`source/` is ignored and is never committed. Published crops and page renders
also stay ignored; commit extraction recipes, hashes, traces and approvals.
Thesis PDF page = thesis page + 12 for pages 1-70, + 13 for pages 71-72,
and + 14 for Appendix A pages 73-121 (one-based page numbers).

## Course problem and choices

> 5. Elliptic tube: droplet vs. plug vs. sleeve. Compare to Jaron's
> thesis. (a) Ranges of existence for each shape. (b) Which shape is
> minimum energy where there are multiple solutions?

The Problem 5 campaign solves the true ellipse at fixed perimeter 2π,
with L_ref = sqrt(A_xsec/π), V* = V/L_ref³ and E* = E/(σ L_ref²).
Jaron's stadium results supply comparison traces. The circular tube is a
known-answer case where ellipse and stadium coincide.

| ID | Guidance and choice |
| --- | --- |
| U-1 | Both cross-sections: the stadium reproduces the paper exactly; a true ellipse answers Problem 5. The ellipse is matched to Jaron by aspect ratio at constant perimeter 2π. **Narrowed 2026-10-29 by U-12:** the campaign solves the ellipse only. The product keeps the slot level set (CC-3), and the gates still use it where only a flat wall has a known answer (G-CC3, G-CC6). |
| U-2 | Try to get Jaron's MS thesis. It is not online: Collicott's student list names it (August 2008) with no PDF, and no repository holds it. Plan the paper targets now and keep thesis target slots (T-1 to T-3) that unblock when the PDF is placed in `research/jaron-2008/source/`. **Update 2026-10-24:** the user supplied the thesis (section 0.1). The slots became thesis targets T-1 to T-11 (section 7), and none is blocked. **2026-10-29:** T-6 to T-11 are deferred (U-7, U-12). |
| U-3 | All six shapes. The Problem 5 answer groups the drop subtypes. **2026-10-29:** the product still builds all six starting shapes. The Problem 5 campaign uses drop, plug and sleeve (connected and split, U-9). Bridge and flat-drop targets are deferred. |
| U-4 | Physics first: walls, starting shapes, classifier, stability and the existence finder are validated against known answers (and usable by agents over MCP) before the user-facing UI is built on them. |
| U-5 | Everything must be generic (any sketch profile, any starting shape, any study), not tube-specific, and user friendly, with warnings when walls will not constrain the fluid. |
| U-6 | Implementers are small-context agents. Work is cut into task cards with exact interfaces, interaction tables and object names. |
| U-7 | Stick with wetting liquids. Campaign angles are 10°-80° in 10° steps (A-02). Engine gates use θ < 90° only. Nonwetting targets are deferred (J-13). The oracles keep both branches because they are pure formulas, and the Checks panel reports θ ≥ 90° on a Tube wall as unvalidated (`theta_unvalidated`, 4.8). |
| U-8 | The liquid will migrate to the small sides. A wetting liquid gathers at the ends of the major axis, where the wall curvature is largest (2.6). A Drop's default anchor is that end (4.5). On a profile without straight segments, no in-plane pin holds a drop on a side, so the drift stays visible (CC-9). G-CC11 and P5-5 test the claim. |
| U-9 | The sleeve has liquid on top and bottom, split. In the ellipse, the sleeve family includes a split sleeve: two separate pieces of liquid, one at each end of the major axis ("top and bottom" when that axis is drawn vertically). It is a derived family (CC-22). G-CC10 and P5-6 test it. |
| U-10 | Use chapter 10 of the Collicott guide for the concave wall. `convex` will be needed to account for the area gap next to the curve. The inside of a tube is a concave wall for the liquid, so a straight contact edge cuts a gap between itself and the wall. Tube-wall contact constraints are declared `CONVEX` with Brakke's gap energy (CC-21; `reference/collicott-guide/ch10-11-curved-walls-nonnegative.md`). |
| U-11 | Look for existence first, then minimum energy. The regime map runs in two stages: existence (branches and limits) and then energy (winners) (CC-12). The campaign stops for a review of the existence ranges before it compares energies (Task 49). |
| U-12 | Use a true ellipse, not a stadium. Every Problem 5 run uses the Ellipse profile. Jaron's stadium results are compared through published traces, with a review gate (section 7). Own stadium maps are deferred. |

## Paper-to-thesis map

Figure and equation map (paper → thesis): Fig. 4 → 2.3, Fig. 6 → 2.5,
Fig. 8 → 3.1, Fig. 10 → 5.3, Fig. 11 → 5.4, Fig. 12 → 5.5, Fig. 13 → 5.6,
Fig. 14 → 5.7, Fig. 15 → 5.12, Fig. 16 → 5.13, Fig. 17 → 5.14;
Eqs. 1-4 → 2.1-2.4, Eqs. 5-8 → 3.1-3.4, Eqs. 9-13 → 3.5-3.9,
Eqs. 14-16 → 3.10-3.12.

## Target scopes and run order

The manifest has 31 targets: 13 J, 7 C, 6 P5 and 5 T. `validate` compares
with known circular/near-circular answers; `compare` places elliptic results
beside stadium traces with a human review gate; `review` covers original
Problem 5 results. J-05 validates only AR 1.01; AR 1.1 and 1.5 comparisons
require human review. The latter are not numerical validation failures.
T-3/T-4 include circular checks within comparison targets; T-5's prism
energy slope is validated independently of its stadium-line comparison.

Deferred IDs (not created in research.json): J-07, J-13, J-15, T-6, T-7, T-8, T-9, T-10, T-11.

1. Task 47: published figure tracing and circular baseline.
2. Task 48: sleeves in near-circular ellipses.
3. Task 49: elliptic existence ranges and limit causes, then the user's
   existence review before any energy comparison (U-11).
4. Task 50: elliptic energy maps and stadium-trace comparisons.
5. Task 51: Problem 5 answer and report (checkpoint D).

Original budget: 6 engines, 200 job-hours, 16 GB and 20000 sweep points.
See the November re-baseline above for the approved increases. One elliptic
existence stage is about 32 jobs per AR (4 families × 8 angles), each 40-60
points. Approval is required before exceeding the budget. Keep reporting
gap constant 1; fix tolerances before first evaluation and record the reason.
For figures in both Jaron sources trace the paper; trace thesis-only figures
from the thesis and circular-tube figures from the 2006 publication.

## Trace reproduction and review

`data/inputs/fig-traces.json` records crop recipes, axis calibrations and
pixel-selection guides. In MATLAB, run `clear functions` first, add the
project's `matlab/` and `research/lib/matlab/` directories to the path, then
run `matlab/fig_traces.m`. Set `only` to a cell array of trace names to select
a subset; `overwrite` defaults to false. `matlab/fig_overlay.m` draws the
selected crop's traces over its published pixels when `crop` names that crop.
Review `figures/<crop>/page-overlay.png`; source-derived images stay local.

The Python scripts in `scripts/` select labelled PDF vector strokes to guide
the raster mask. They check the source hash and refuse duplicate additions;
the resulting guides are already in the input JSON. These guides identify
pixels; `digitize_curve.m` supplies the traced measurements. Overlapping
strokes retain the source image's resolution limits. Map CSV headers state
their axis units; transposed traces use angle as the independent coordinate.

`data/inputs/overlay-approvals.json` preserves the user's approvals and exact
artifact hashes. Expanded overlays require another review; earlier approvals
apply to their recorded versions and scope. Unresolved curve identities stay
explicit gaps. A passing replay establishes reproducibility, while geometry
checks and the validity-hold record determine whether a run supports a target.

## Circular comparison producers

After the maximum searches, downward curves and their CLI replays finish,
`scripts/collect_circular_evidence.py --raw <campaign-folder>` collects the
replayed engine values for `matlab/circular_family_comparisons.m` (C-01 to
C-05). It refuses incomplete batches or unreplayed numerical inputs. The
MATLAB script compares samples only inside each trace's domain, records
boundary causes and coverage gaps, and leaves missing evidence partial.
Unidentified PoF Fig. 10 pressure curves remain gaps.

`data/inputs/circular-regime-spec.json` contains the production J-03 map
request. Its existence and energy stages are complete, as are the 351 source
replays. After every reported map run's replay, `scripts/collect_regime_evidence.py
<map-folder>` preserves the production tables and their sidecars under
`data/tables/circular-regime/`. Run `matlab/circular_regime_comparisons.m`
for J-03 and `matlab/circular_claim_checks.m` for the finite C-06/J-14 evidence.
Both claim targets retain their human review gates. The Task 47 circular
map predates the drop continuation repair described above (RV-13).

`matlab/circular_map_trace_check.m` compares the two published maps' common
OK and IKC wetting boundaries independently of the engine map. Its result
is `data/results/D-13.result.json`; agreement of these traced boundaries
does not establish that one publication redrew the other.

## Raw run data

`runs/` (except `runs/ledger.csv`), `source/`, the ignored figure overlays and
`.sdd/capillary-channels/` are not in git. A snapshot from 2026-11-19 (28.9 GB,
2.2 GB compressed) is attached to the GitHub release
[`data-jaron-2008-20261119`](https://github.com/HenryEwald/evolver/releases/tag/data-jaron-2008-20261119).
Restore it from the repository root:

```sh
gh release download data-jaron-2008-20261119 -R HenryEwald/evolver -p 'jaron-2008-data.tar.zst.part*'
cat jaron-2008-data.tar.zst.part* | zstd -d --long=27 | tar -xf -
```
