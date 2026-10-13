# Integrated GUI implementation status

Updated: 2026-10-13 (P11 physics gate resumed)

## Current state

**Design workspace redesign (D-174): R7 approved; final branch check pending.**
R1-R7 are implemented ([spec](../fluid/2026-10-06-design-workspace-redesign-design.md),
[R1-R3 plan](../fluid/2026-10-06-design-workspace-redesign-plan.md),
[R4-R7 plan](../fluid/2026-10-08-design-workspace-r4-r7-plan.md)). R1-R3 were
approved earlier; the R7 checkpoint and its captures were approved by the
user's 2026-10-11 request. Summaries: [R1](../fluid/validation/R1.txt) to
[R7](../fluid/validation/R7.txt); controller state in the
[R4-R7 ledger](../fluid/validation/R4-R7-ledger.md) and
[handoff](../fluid/validation/R4-R7-handoff.md).

- R7 checkpoint binaries passed the exhaustive 113-route matrix: 113 PASS,
  13538/13538 checks, every GUI exit 0, no FAIL/KNOWN/retries. Units passed
  90 suites/2805 checks; protocol, nine native numerical fixtures, CLI smoke
  and coverage passed. The staged package matched all 185 payload hashes and
  passed 22/22 real-window developer-machine checks. DPR 1 captures were NOT RUN.
- D-179 additions (finished sketch curves in the 3D viewport, direct planar
  solid-face sketch picking, draggable Extrude, Revolve and primitive dimension
  arrows) are implemented after the checkpoint. Units pass 92 suites/2904
  checks; the nine affected real-window routes pass 1545/1545 with no retries;
  the new route passes 110/110 at factors 1/1.5/2; the matching 185-file
  package passes its manifest hashes and the 22/22 staged runtime gate
  ([checks](validation/design-interaction/checks.txt),
  [captures](validation/design-interaction/captures/index.md)). The inventory
  now has 114 routes and the full matrix has **not** been rerun since.
- Installer install/uninstall and clean-machine gates are **NOT RUN**: the
  existing-installation guard stops the selftest before it changes the user's
  per-user installation.

Open items:

- **D-178 remains binding:** Boundary and Auto/Level-set spline walls are
  experimental and unaccepted; their failed physics gates were not rerun or
  tuned (summary in [R6](../fluid/validation/R6.txt)).
- The verifier owner-shutdown correction is validated, but the original
  heap-corrupting writer is unidentified.
- Deferred to the final branch review: the RawCopies 1/222 aggregate audit
  issue and the Fillet extra-Tab/spec 6.8 sequence discrepancy.
- No release acceptance, merge, push or publishing is claimed.

## Completed work

- **GUI phases 01-24 and visual authoring V01-V14** ([GUI_PLAN.md](../../GUI_PLAN.md)).
  Phase 24's selected 94-route matrix passed; phase 23 is accepted by D-140 on
  the developer-machine install (independent clean machine untested). Coverage:
  operational 202/202 ([report](coverage-operational.md)), visual authoring
  80/80 ([report](coverage-authoring.md)). The release installer was finalized
  locally and never published ([release checklist](release-checklist.md)).
- **Viewport plan VP1-VP7 (D-142)** and **fluid modeler FM1-FM7 (D-143)**:
  complete; summaries in `../viewport/validation/VP*.txt` and
  `../fluid/validation/FM*.txt`. FM7 added the fluid templates and a locally
  rebuilt, unpublished package.

## Pruned evidence

The detailed per-card and per-phase evidence (transcripts, captures, logs,
first attempts), most session cards, `STATUS-history.md` and the completed
`*_PROMPTS.md` files were removed in the repository cleanup. The last commit
that has all of them is `257c2a93`; recover a file with
`git show 257c2a93:<path>` or list removals with
`git log --diff-filter=D --name-only -- planning`. The files still read by
verify routes and scripts (fixtures, prior `checks.txt`, engine-rules,
`V14-native` CSVs, `VP1-baseline/probes.json`, the R6 `.evfd` wall fixtures and
the session cards `V14-coverage.py` checks) were kept.

## Regressions

Run [validation/regressions.ps1](validation/regressions.ps1) from the
repository root (every route in
[validation/regression-routes.txt](validation/regression-routes.txt), four at
a time, windows off the desktop). Raw route output stays untracked under
`<build>/regressions/`; commit only the one-line-per-route `-Summary`.

## Next

Next plan: [Propellant tanks in the Design workspace (PT1-PT4)](../fluid/2026-10-11-propellant-tank-plan.md),
with [`fe/vanetank.fe`](../../fe/vanetank.fe) as the physics reference.
PT1 Tasks 1-6 are implemented and independently reviewed: document fields,
containment, domed geometry and moments, convex pieces and plate obstacles.
Decisions D-180 to D-189 apply; [PT1 evidence](../fluid/validation/PT1.txt)
records the checks and remaining limitations. Task 7 (film-separated generation)
is implemented and independently reviewed ([Task 7 evidence](../fluid/validation/PT2-task7.txt)).
Task 8 (dimensionless scales and Bond input) is also implemented and independently
reviewed ([Task 8 evidence](../fluid/validation/PT2-task8.txt)). Task 9
(centroids and container complements) is implemented and independently reviewed
([Task 9 evidence](../fluid/validation/PT2-task9.txt)); four affected desktop
routes pass 596/596 checks. Task 10 (obstacle procedures and sweeps) is
implemented ([Task 10 evidence](../fluid/validation/PT2-task10.txt)): 14 targeted
unit suites pass 533 checks, six CLI fixtures pass, and three affected desktop
routes pass 424 checks. Final feature route passes 163/163 after the last source
fixes. D-192 records physical crossing groups, refinement protection, signed
ramps and acceleration-labelled pushes. Task 11 (matched tank physics gates)
has an implemented gate harness and remains open: the zero-g sphere and Bo5
containment/sign gates pass, but paired tank runs time out or fail the unchanged containment,
reference energy and centroid bounds. D-193 records the matched cube seed,
exact disconnected vane profiles and physical union constraints. Gate parsing
checks completed rows even when later rows are missing. [PT2 evidence](../fluid/validation/PT2.txt)
and the [P11 handoff](../fluid/validation/PT2-task11-handoff.md) preserve the
numbers and next diagnostic work. No PT2 physics acceptance or checkpoint
approval is claimed. Task 12 remains unstarted; the plan requires the user's
PT2 approval before that task.
D-190 records exact containment families, scoped constraints and clear starts;
D-191 records closed signed moments, current report volumes and explicit
container membership. Shared and open body centroids remain unavailable.
D-193 reconciles the reference-vane geometry required by D-189; tank physics
and the new controls are not yet accepted.

1. Review the D-179 additions (evidence and captures above).
2. Run the final R7 branch check on the resulting binary, including the full
   114-route matrix, and resolve the deferred review items.
3. Installer lifecycle and clean-machine gates still need a machine without
   the user's per-user installation; publishing has not been requested.
