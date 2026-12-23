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
| 1 | B3 independent cold failures | Start with a failing middle case. Keep Stop as the default. Show that explicit Skip retains stderr, attempts and the gap, then runs an unrelated case. Exercise retry once, exhausted retry and cancellation. |
| 2 | B3 dependencies and Screen 06 | Block warm descendants after failure. Require explicit cold restart with parentage and a distinct branch. Preserve the reverse trace. Verify that the plot breaks and both failure logs fit in compact light and dark clients. |
| 3 | B4 persistence and Screen 07 | Reopen after four of ten cases complete. Prove the six remaining cases can resume unchanged. In a separate run change case 5's include, hold 5–7, resume only 8–10 and compare hashes and timestamps of the first four. Cover insufficient budget and cancellation. |
| 4 | B5 and unattended gate | Audit solve views. Reconcile remaining B2 fault evidence and A3–A5 real-engine comparisons, including the unconverged tilted case. Close functional and agent visual gaps on Screens 01–07. Run the unattended gate before claiming unattended operation. |
| 5 | Remaining A2 adapters | Deliver positive bubble volume and runtime parameters separately. Verify each against cold inputs with the plan's units, bounds and failure cases. |
| 6 | Numerical workflow and models | C1, C5, C2, C3, opt-in C4 and the numerical gate, then D1–D4 by dependency. Cover Screens 08–11. Keep D5 and AVM research separate. |

A shared regression takes precedence over new work when it blocks the
next check. Pair visual evidence with each affected feature. If an item
needs human review, record it and continue independent work.

## Export and review

E1–E5 are in the combined tree. Maintain them here. Use the
[export record](se-fit-export-loop/INTEGRATION.md) and
[combined checks](validation/se-fit-integration/checks.txt) before repeating
work. Recheck the output gate after changes to mesh selection, transforms,
sequence loading or review overlays. Retain the independent STL reader,
read-only isolation and destination preservation checks.

## Decisions still open

- User visual sign-off, including Screen 05 trace order and the
  [Screen 12–13 differences](validation/se-fit-export/screens.md).
- FIX-184 solver policy and scientific review of overlays, particularly
  curvature sign, surface closure and density requirements.
- Viewer packaging and installed entry point. Keep desktop-only checks,
  including physical drag and outstanding display scaling, visible.

Follow the [development workflow](../development/WORKFLOW.md). Keep raw
runs in the build tree and compact evidence in the relevant validation
folder. Update the shared session handoff, ledger and [status](STATUS.md)
at close. The [pre-merge review](se-fit-loop/PROGRESS-178.md) records
the two original baselines.