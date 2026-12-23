# SE-FIT progress review, 22 December 2026

The [plan](../SE-FIT-PLAN.md) is in step 2 on the study branch. Claude
also implemented step 5 on a separate branch. The combined application
has no release verdict. In particular, unattended execution remains open.

## Codex study and job work through session 177

Reviewed `claude/admiring-dirac-vdqef6` at `ae7f7966`. Session numbers
count investigations and validation as well as implementation.

| Area | Evidence | Remaining work |
|---|---|---|
| A1, A2 | Body extrema and signed Bond number search delivered. [First milestone checks](../validation/se-fit-1a/checks.txt) | Positive bubble volume and runtime parameter adapters. Screens 01–03 still have partial visual verdicts. |
| B1, B2 | Worker monitoring and bounded replacement in search and grid. Fixture R passed six lanes in session 36. | Keep the fault evidence separate from the unattended gate. |
| A3–A5 | Span flags, prediction, widening, cold fallback, trace scheduling, Study history, plot and CSV. Seven synthetic cases took 54 predicted probes versus 84 cold, including verification. All intervals overlapped. [Family checks](../validation/se-fit-2/checks.txt) | This comparison used a synthetic threshold. The session 50 engine smoke had unconverged 10 degree probes. Screens 04–06 remain partial. |
| B3–B5 | Study exposes failed attempts. Existing sweep retry is restricted to cold starts. | Failure policies, explicit branch restart, persistent queue, resume checks and solve-view audit. Screen 07 pending. |
| C1–C5, D1–D4 | No delivery recorded in this relay. | Numerical workflow and gate, then model work and physics checks. D5 is separate research. |

The [screen record](../validation/se-fit-2/screens.md) supersedes the
earlier ledger snapshot. Screen 05 gap status passed review in 12 saved
clients. User review still needs to resolve trace order versus grouping
by angle. Screen 06 passed the session 177 recalled failure check as part
of 1145/1145 assertions. Saved logs alone cannot prove restart behavior.

## Claude export and review work through session 20

Reviewed `claude/se-fit-export` at `3d1c2b0b`. Its branch-local
`planning/gui/se-fit-export-loop/INTEGRATION.md` and final ledger cover
E1–E5. They record STL export from live and retained meshes, transformed
copies and welding, sequence playback, a read-only viewer and overlays.

| Recorded final branch check | Passed |
|---|---:|
| GUI unit tests across 453 suites | 15,042 |
| STL route | 145 |
| Independent reader on 12 files | 116 |
| Sequence route | 125 |

Claude recorded the output gate on that branch. Screens 12–13 passed
agent review with differences including ribbon and footer controls,
camera fit and the light theme viewport. User visual and scientific
review of overlay definitions remain open. Tests did not cover 150%
scaling, physical mouse drag, installed entry points or CAD import.

## Integration and next checks

The tips have 65 study-only and 53 export-only commits since `690b4a49`.
`git merge-tree --write-tree` reported no conflicts. This inspected the
merge without changing either branch. After integration, rebuild the
engine and GUI, check the additive transform protocol fields, run all
GUI units and affected Results, Design and viewport routes, then repeat
both export routes, the independent reader and the output gate.

For B3, [the sweep executor](../../../gui/mcp/tools_sweep.cpp) records
the failed point and calls `stop` after retry handling. The next test
should fail a middle cold case and show that explicit Skip preserves
its evidence and allows the next independent case. Keep Stop as the
default. Separately verify that warm descendants stay blocked, a new
cold branch records parentage, and the reverse trace remains independent.
The [Screen 06 and 07 gates](../se-fit-mockups/GATES.md) also require
visible gaps and selective resume after an include changes.

Keep two mechanisms separate in that test. In
[readyJobs](../../../gui/fluid/limitsearch.cpp), each trace can use an
earlier qualified interval to choose new probe bounds. An unresolved
case on the same branch does not erase that interval. This is a search
hint with fresh endpoint checks. A warm sweep instead needs the actual
predecessor state. Test blocking with a real dependency and verify that
an independent cold case remains eligible. The automatic fallback in
`finishJob` creates a numbered branch but does not exercise the user's
explicit restart action.

## Session 178 follow-up

Extended the real-window [limit-search route](../../../gui/verify_limitsearch.cpp)
with a synthetic recalled unresolved row containing one completed probe
and two failed attempts. The new assertion passed. Only failures appeared
in the selector. After a saved log was changed, its verification error
replaced the previous log and the intact sibling reopened. The reverse
row stayed unchanged. This exercises the saved row shape produced by
`finishJob`. It does not inject a solver failure.
