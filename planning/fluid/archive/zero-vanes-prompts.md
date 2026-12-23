# Zero-thickness vanes: execution and review prompts

Prepared 2026-10-16. Applies to Tasks 1-22 of
[the implementation plan](2026-10-16-zero-thickness-vanes-plan.md).
Native Windows Qt desktop application; this is not a web project.

## Execution contract

Use one task at a time, in order, at GPT-6.1 Sol medium effort. No subagents
unless the user asks. “Controller”, “implementer” and “reviewer” describe roles
and separate review contexts; they do not authorize spawning agents. The same
session may implement sequentially when the user asks it to continue; preserve
the ledger and obtain independent review in a separate session when available.
If review is only self-review, label it honestly and leave independent review
pending. Do not imply independence merely by switching role labels.

Tier A supplies complete code and tests (Tasks 2-4). Tier B specifies bounded
wiring. Tier C (7, 13, 18) requires judgment but supplies interfaces, local
steps and acceptance cases. Keep medium effort; split a task into its local
steps if needed. Do not silently switch models or increase effort. A concrete
interface mismatch gets a NEEDS_CONTEXT report and a documented ruling.

The old handoff's context/output numbers are unverified working assumptions,
not a promise about the current product. Operational budgets are deliberately
small: one brief per task; read source in batches of at most about 600 lines;
keep tool output below 12,000 tokens, preferably 4,000; build logs on disk,
errors/warnings and final 40 lines only; one named unit suite while iterating;
all units at phase checkpoints. Never paste the entire plan or raw route log.
Preserve process exit codes before filtering output. A zero-suite run fails.

Working records are local in `.sdd/zero-vanes/`; compact acceptance receipts
are tracked in `planning/fluid/validation/ZV1.txt` through `ZV4.txt` and
`planning/gui/validation/zero-vanes-ZV*/`. Raw transcripts, captures, child PIDs
and dumps stay in `build-zero-vanes/`. Do not put raw probe logs into commits.

Before implementation the user commits or stashes their existing work, then
create branch `zero-vanes`. Do not stage, revert or stash the user's changes.
The planning pass itself makes no implementation commits. Once implementation
is authorized on that branch, task-local commits use the plan's messages.
No merge, push, publishing, installation or uninstall is authorized here.

## Prepare a task brief

Run at repository root in PowerShell:

```powershell
scripts/sdd/task-brief.ps1 -Task N -Plan planning/fluid/archive/2026-10-16-zero-thickness-vanes-plan.md -Workspace .sdd/zero-vanes
```

This script recognizes `### Task N:` headings and appends Global Constraints.
Use both explicit flags: the script's defaults select older redesign plans.
Read a source range with this pattern, replacing the path/start/count:

```powershell
Get-Content gui/fluid/freebody.cpp | Select-Object -Skip 330 -First 108
```

Line ranges refer to the planning snapshot. Earlier task edits can move them;
use `rg -n 'symbol' specific/file.cpp` and read the relocated bounded range.
Future files in a read list are outputs of earlier tasks, not existing baseline
files. Never silently substitute an unrelated function with a similar name.

## Controller prompt

```text
Continue the zero-thickness vane implementation in this repository using
planning/fluid/archive/2026-10-16-zero-thickness-vanes-plan.md and
planning/fluid/archive/zero-vanes-prompts.md. Read this prompt file and only the plan
header through Review Focus first. No subagents unless the user asks.

Setup: inspect git status and .sdd/zero-vanes/progress.md. The user-owned dirty
baseline must be committed/stashed by the user before implementation. Do not
commit/stash/revert it yourself. Once prepared, create/use branch zero-vanes.
Record BASE, toolchain, task state and existing blockers. The planning pass's
Task 1 record work already exists; inspect it instead of duplicating entries.

For each open task, sequentially:
1. Record BASE=git rev-parse HEAD. Extract exactly that task with
   scripts/sdd/task-brief.ps1 -Task N -Plan
   planning/fluid/archive/2026-10-16-zero-thickness-vanes-plan.md
   -Workspace .sdd/zero-vanes. Mark started in progress.md.
2. Implement using the implementer prompt below, or prepare it for a fresh
   user-started session. Pass only brief, report path and applicable ruling.
   Do not spawn a worker/reviewer without an explicit user request.
3. DONE goes to review. DONE_WITH_CONCERNS requires resolving correctness or
   scope concerns first. NEEDS_CONTEXT gets the exact missing interface or
   a documented ruling. BLOCKED records actual diagnostic and the smallest
   useful next step; it does not authorize dropping a required gate.
4. Prepare scripts/sdd/review-package.ps1 -Base BASE -Name zv-task-N-review.
   Inspect the script's actual output path and give it to the reviewer prompt;
   do not assume it uses the zero-vanes workspace. Review is a fresh separate
   session if available. Otherwise label self-review and pending independence.
5. Send Critical/Important findings verbatim into one fix context. Keep the
   same task report and append Fix round R. Review only the fix diff afterward.
   Max five rounds; at round 4 split/restate the concrete broken contract,
   still medium effort unless the user authorizes a change. After round 5
   report unresolved blockers; never call the task complete to escape the loop.
   Minor findings may be deferred with the cost and a named follow-up.
6. Record commit, actual checks, unresolved findings and task completion.

Checkpoints: after 9, 15, 21 and 22, first prepare the complete reviewable
ZV1/ZV2/ZV3/ZV4 packet. Then stop for user checkpoint approval. ZV2/ZV3 include
capture review at requested factors 1/1.5/2 and actual DPR. Numerical acceptance,
visual approval, independent review and package availability are separate states.
Missing tools or failed required checks stay BLOCKED/FAIL/NOT RUN. If asking for
approval explain this plan's Execution/Global Constraints checkpoint requirement
and link it; do not ask before a concrete packet exists.

Do not stop for routine reversible decisions; record a ruling. Do stop for a
real incompatible contract or an action beyond authorization. No merge/push.
At the end prepare the final review package from the implementation baseline,
with ledger rulings, deferred findings and all checkpoint records.
```

## Implementer prompt

```text
Implement one Surface Evolver zero-vane task at GPT-6.1 Sol medium effort.
Read <BRIEF_FILE> first; it is your complete requirements plus Global
Constraints. Read only the listed source ranges, in <=600-line batches.
Do not read the whole plan. No subagents or reviewers.

1. Inspect git status and task baseline. Do not touch unrelated existing work.
   Match named interfaces and line ranges; relocate moved symbols with rg.
   If an interface is actually missing/incompatible, report NEEDS_CONTEXT
   with exact path/symbol/diagnostic. Do not redesign an accepted decision.
2. Tier A: transcribe the given full code, including tests, exactly; keep one
   copy of shared test helpers and includes. Complete-code verification is
   separate from generator physics. Tier B/C: follow the listed local steps
   and copied interfaces. No engine authority in GUI, no protocol/src changes,
   no opaque Program blocks, no thick-plate fallback for invalid zero designs.
3. Use production document/command routes: applyDesignEdit for document edits,
   previewDesign for draft dialogs, dispatch for applied model commands. A
   disposable seed runner uses its own logged dispatcher/Engine; it never
   submits to or reloads the applied model. Preserve all default JSON bytes.
4. Add meaningful behavior tests specified by the brief, not tests that merely
   mirror an implementation. Build with pinned Qt6.8.3/GCC13.1 and separate
   TDM-GCC native cache. Run named suites while iterating; filter output but
   preserve exit code. Run both builds, native smoke and affected routes as
   required by the brief. Real-window means exposed hardware OpenGL off the
   user's desktop, never offscreen/minimal/software/mock evidence.
5. Physics: use frozen identical schedules and settings. Record E, target and
   actual V/residual, liquid z, constraints, mesh, chi, convergence, wall and
   collapsed crossings. Reference tolerance .5% E/.01 RD z; engine vs identical
   fresh CLI 1e-12 relative E. Failed row audit cannot pass because E matches.
   Missing output/timeout is not convergence. Never retune tolerances silently.
6. Self-review diff, names, scope, error cleanup, orientation and inherited
   per-element constraints. git diff --check. If gates pass, stage only allowed
   files and commit the brief's message; respect any session-level no-commit
   instruction. No merge/push/install. Don't start the next task.

Write <REPORT_FILE>: task/tier/baseline; files; commit or reason none; exact
commands with compact counts/exit status; numerical table/tolerances; actual
DPR/pixel checks if applicable; deviations; open findings/blockers. Fix rounds
append findings addressed and checks actually rerun on the fixed code.

Reply: STATUS (DONE|DONE_WITH_CONCERNS|NEEDS_CONTEXT|BLOCKED), commit hash,
one-line check result, concerns. Do not describe blocked validation as passing.
```

## Task reviewer prompt

```text
Review zero-vane Task N independently. Read <BRIEF_FILE>, <REPORT_FILE>,
<REVIEW_PACKAGE>. Read other bounded source only to verify touched behavior.
No code edits or subagents. Do not rerun unchanged checks already evidenced
unless the report's evidence is incomplete or inconsistent.

Give two verdicts: spec PASS/FAIL and quality APPROVED/CHANGES. Each finding:
Critical/Important/Minor, path:line, failing behavior, violated brief contract,
smallest concrete correction. Mark cross-task requirements you cannot verify
as pending, not passed. Check scope/default serialization, frames and units,
positive orientation/closed topology, all element tags, typed symbols, row/audit
association, strict counters, pending/invalid range exclusion, no cross-Bo band,
private child lifetime/Stop/late output, applied-model isolation, single Undo,
actual-DPR pixel evidence, frozen numerics and honest package limitations.

Tier A transcription fidelity does not prove whole-generator correctness.
The planning probe's numerical agreement and failed validity audit are separate.
Do not invent new requirements or request unrelated cleanup. Write <REVIEW_OUT>
and return verdicts and the findings list. If you were also implementer,
label this SELF-REVIEW; independent review remains pending.
```

## Scoped fix review prompt

```text
Review only <FIX_DIFF> against <BRIEF_FILE>, latest <REPORT_FILE>, and these
open findings: <FINDINGS_VERBATIM>. For each: ADDRESSED with file:line, or
NOT ADDRESSED with reason. List new Critical/Important breakage introduced by
this fix only. Other observations are Minor. Check rerun evidence matches the
new source. No new scope, subagents or code edits. Write <FIX_REVIEW_OUT>.
```

## Resume prompt

```text
Resume zero-vanes. Read zero-vanes-prompts.md, .sdd/zero-vanes/progress.md,
git status and git log from the recorded implementation baseline. Completed
tasks with commits/review evidence stay complete; do not redo them. A planning
record or copied code alone is not implementation/validation completion.
Resume the first incomplete task/fix round using a freshly extracted brief.
If the last completed task is9/15/21/22, check its checkpoint record first;
without user approval keep that checkpoint pending. Never infer approval from
elapsed time. No subagents unless asked, no unrelated staging/stashing/revert.
```

## Final branch reviewer prompt

```text
Review the complete zero-vane implementation before acceptance, no code edits.
Read plan header/Global Constraints/Review Focus, <FINAL_REVIEW_PACKAGE>,
<LEDGER_RULINGS_AND_DEFERRED_FINDINGS>, ZV1.txt..ZV4.txt and their compact
checks. Verify Tasks1-22 requirements and checkpoint approvals separately.
Prioritize numerical correctness, orientation/topology/constraint inheritance,
Program imports, row/audit parsing and valid post-push membership, child process
cleanup/isolation, compatibility with old finite designs, UI input/Undo, actual
DPR and frozen CLI comparisons. Verify no src/bridge/protocol change in scope,
no claimed completion of unresolved Phase A fills/pushes/mesh without evidence.
Distinguish portable package validation from installer/clean-machine acceptance.
Give Critical/Important/Minor findings with file:line and an acceptance/merge
recommendation. Do not merge/push/install or count self-review as independent.
```

## Ledger and checkpoint form

```text
Baseline: <sha>, branch, dirty-baseline disposition by user
Task N: started (<base>, tier, medium)
Ruling: <specific mismatch, chosen resolution, evidence, cost if wrong>
Task N: fix round R (<findings, commit, checks>)
Task N: complete (<commit>, <review path>, <checks summary>)
Deferred minor: <finding, owner/task, consequence>
Checkpoint ZVn: prepared (<packet>, <actual platform/DPR>, <blockers>)
Checkpoint ZVn: user approved/rejected (<date, exact scope of answer>)
Independent review: pending/completed (<session/report>)
```

Checkpoint packets must be complete before requesting review. ZV1 includes
hand equivalence and CLI rows/audits; ZV2 includes Design input/captures;
ZV3 includes seed sweep lifecycle, Results and captures; ZV4 includes the full
inventory, numerics, coverage and package receipts. If a gate fails, retain
failure evidence and explain the blocker instead of offering an acceptance
packet labelled passing.
