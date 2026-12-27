# SE-FIT shared priorities

Codex and Claude now use one queue on `claude/admiring-dirac-vdqef6`.
Merge `bcb405a5` joins Study session 178 (`0af522af`) and export session
20 (`3d1c2b0b`). Continue from the current descendant of that merge.
The planning baseline and the completed export relay are historical.

Start with the [current session](se-fit-loop/HANDOFF.md), [ledger](se-fit-loop/LEDGER.md)
and [charter](se-fit-loop/GOAL.md). Use this page for priority order,
the session handoff for the immediate task and the [plan](SE-FIT-PLAN.md)
and [visual gates](se-fit-mockups/GATES.md) for acceptance. Record active
ownership in the shared handoff before concurrent work. Keep one owner
for each shared file and build tree.

## Next sessions

| Order | Work | Evidence to leave |
|---|---|---|
| 1 | B3 failure policy and cold branches (delivered 2026-12-23) | Evidence in validation/se-fit-2/checks.txt, relay B3. |
| 2 | B4 persistence and Screen 07 (delivered 2026-12-23) | Evidence in validation/se-fit-2/checks.txt, relay B4. |
| 3 | Unattended gate (B5 delivered 2026-12-23) | B5 evidence in validation/se-fit-2/checks.txt, relay B5. Reconcile remaining B2 fault evidence and A3–A5 real-engine comparisons, including the unconverged tilted case. Close functional and agent visual gaps on Screens 01–07. Run the unattended gate before claiming unattended operation. |
| 4 | A2 adapters (delivered 2026-12-23) | Signed Bo, gas volume and runtime parameters share one job, form and MCP tool. Evidence in validation/se-fit-1a/checks.txt. |
| 5 | Numerical workflow and models | C1, C2, C3, opt-in C4 and C5 (delivered 2026-12-23), the Screen 08 cleanup and loop controls and the numerical gate (D1, D2, D3 with Screens 09 to 11 and the D4 fixtures delivered 2026-12-23, evidence in validation/se-fit-3/checks.txt). D3 is preview only: review its evidence, then set `SpinQualified` in gui/fluid/spin.h. Cover Screen 08. D5 was reviewed on 2026-12-24 in research/prism-topology (research only, no product support). Keep AVM research separate. |

A shared regression takes precedence over new work when it blocks the
next check. Pair visual evidence with each affected feature. If an item
needs human review, record it and continue independent work.

Run sweeps in parallel (D-280): one `sweep_run` for all independent cases,
with `parallel` left out. The [plan](SE-FIT-PLAN.md) names the exceptions
under Parallel sweeps.

## Export and review

E1–E5 are in the combined tree. Maintain them here. Use the
[export record](se-fit-export-loop/INTEGRATION.md) and
[combined checks](validation/se-fit-integration/checks.txt) before repeating
work. Recheck the output gate after changes to mesh selection, transforms,
sequence loading or review overlays. Retain the independent STL reader,
read-only isolation and destination preservation checks.
E4 was rechecked with no project on 2026-12-24 (route `viewer`, D-EXP-10):
saved frames no longer run their own commands.

The branch was reviewed on 2026-12-24 before its merge to main. Ten defects
were fixed, FIX-336 to FIX-345 ([checks](validation/se-fit-review/checks.txt)).

## Decisions still open

- User visual sign-off, including Screen 05 trace order and the
  [Screen 12–13 differences](validation/se-fit-export/screens.md).
- FIX-184 solver policy and scientific review of overlays, particularly
  curvature sign, surface closure and density requirements.
- Viewer packaging and installed entry point (none exists; optional). Keep desktop-only checks,
  including physical drag and outstanding display scaling, visible.

Follow the [development workflow](../development/WORKFLOW.md). Keep raw
runs in the build tree and compact evidence in the relevant validation
folder. Update the shared session handoff, ledger and [status](STATUS.md)
at close. The [pre-merge review](se-fit-loop/PROGRESS-178.md) records
the two original baselines.