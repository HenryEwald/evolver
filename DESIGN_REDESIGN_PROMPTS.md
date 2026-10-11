# Design workspace redesign: execution guide and prompts

How to run the Design workspace redesign task by task, with a fresh
implementer and a fresh reviewer per task. It has two plans:

| Plan | Phases | Tasks | Checkpoints |
| --- | --- | --- | --- |
| [R1-R3 plan](planning/fluid/2026-10-06-design-workspace-redesign-plan.md) | R1 shell, R2 sketch core, R3 datafiles | 1-31 (all complete and approved) | 10, 23, 31 |
| [R4-R7 plan](planning/fluid/2026-10-08-design-workspace-r4-r7-plan.md) | R4 sketch entities and edit tools, R5 command dialogs and history, R6 parametric walls and general roles, R7 release | 32-63 | 41, 49, 58, 63 |

The [spec](planning/fluid/2026-10-06-design-workspace-redesign-design.md)
(RD-1 to RD-21, amended by D-176 and D-177) is the binding authority; the
plans argue from it. Section 11 below records where the work stands.

**Nothing here needs superpowers or any plugin.** Codex agents, Claude agents
and people all use the same repository scripts and the same prompts below.
A Claude Code controller may additionally use the superpowers
subagent-driven-development skill (section 4), but implementers and reviewers
never depend on it.

## 1. Tools in this repository

| Tool | What it does |
| --- | --- |
| `scripts/sdd/task-brief.ps1 -Task N` | Writes `.sdd/redesign/task-N-brief.md`: the plan's `### Task N:` block plus its Global Constraints. This is the implementer's whole requirement. Tasks 1-31 come from the R1-R3 plan and Tasks 32 onward from the R4-R7 plan unless `-Plan` names one. |
| `scripts/sdd/review-package.ps1 -Base <sha> [-Head <sha>] -Name <name>` | Writes `.sdd/redesign/<name>.diff`: commit list, files changed, full diff with context. |
| `scripts/sdd/task-brief.sh`, `scripts/sdd/review-package.sh` | Git Bash twins of the two scripts (same outputs). |
| `.sdd/redesign/` | The working folder: briefs, reports, review packages, ledger. The scripts add `/.sdd/` to `.git/info/exclude`, so it is never committed. |

Ledger: `.sdd/redesign/progress.md`. First line `# Ledger - plans: planning/fluid/2026-10-06-design-workspace-redesign-plan.md, planning/fluid/2026-10-08-design-workspace-r4-r7-plan.md`. The `.sdd/` folder is never committed, so a new machine or container starts without it: rebuild it from `git log` and section 11 before Task 32 continues. One line per event:

```
Task N: started (base <sha7>, implementer <agent or session id>, tier <A|B|C>)
Task N: fix round R/5 (<X> addressed, <Y> open - <one-liners>; commits <a7>..<b7>)
Task N: minor (deferred): <one-liner>
Task N: Ruling: <what was decided> - <why> - <what it costs if wrong>
Task N: complete (commits <base7>..<head7>, review clean)
Checkpoint Rn: user approved on <date> | user asked for: <changes>
```

## 2. Who does what

| Role | Who | Effort / model |
| --- | --- | --- |
| Controller | One long session: Codex (section 3) or Claude Code (section 4) | Codex high or Claude Opus/Sonnet |
| Implementer, tier A (complete code given) | Fresh Codex session | Codex GPT sol 6.1, medium |
| Implementer, tier B (code plus wiring) | Fresh Codex session | Codex GPT sol 6.1, medium; rounds 4-5 of a fix loop: high, or Claude Opus |
| Implementer, tier C (judgment: overlays, input routing, editor, R6 wall fields and emission) | Fresh Codex session or Claude | Codex GPT sol 6.1, high; or Claude Opus |
| Task reviewer | Fresh session, not the implementer's | Codex medium or Claude Sonnet; tier C: Codex high or Claude Opus |
| Final branch reviewer | Fresh session | Claude Opus, or Codex high |

Each task's tier is in the plan's task index and on the line under its heading.

Run tasks one at a time, in order: most of them touch `gui/shell.h`. In R4-R7
the pure-logic tasks (32-39, 43, 47's model, 51-52) touch only `gui/fluid/`,
`gui/tests/` and `gui/CMakeLists.txt`; R6's physics tasks (50, 54, 55, 56)
also run the CLI `evolver` and write evidence under `planning/fluid/validation/`.

## 3. Controller prompt (Codex or any agent; no superpowers)

```text
You are the controller for the Surface Evolver Design workspace redesign,
phases R4-R7: planning/fluid/2026-10-08-design-workspace-r4-r7-plan.md,
Tasks 32-63 (Tasks 1-31 of the R1-R3 plan are complete and approved).
Read DESIGN_REDESIGN_PROMPTS.md sections 1-2 and 11, and from the plan only
its header sections (How this plan is executed, Global Constraints, Review
Focus, Task index). Read the spec it names when you must rule on a conflict.
You do not write product code yourself, and you never fix a finding yourself.

Setup: if .sdd/redesign/progress.md exists, resume (section 8). Otherwise
create it with its first line, add a "complete" line for every task section
11 lists as complete (with its commits from git log), then scan the plan
once: for every pair of tasks that share a file or interface, note what one
produces and the other consumes, and record any conflict with a Ruling line
before the first open task.

For each open task N in order:
1. BASE = git rev-parse HEAD. Run scripts/sdd/task-brief.ps1 -Task N.
   Append "Task N: started (...)".
2. Start a fresh implementer session (a new Codex session or subagent) at the
   tier's effort with prompt 5, filling in the brief path
   .sdd/redesign/task-N-brief.md and the report path
   .sdd/redesign/task-N-report.md. Add, only if needed, one line on where the
   task fits and any ruling from the ledger that affects it. Never paste the
   plan or earlier tasks' history.
3. Handle the reply:
   - DONE: go to 4.
   - DONE_WITH_CONCERNS: read the concerns; if they question correctness or
     scope, resolve them (answer, or rule and record) before 4.
   - NEEDS_CONTEXT: answer exactly what is missing and send it back to the
     same session.
   - BLOCKED: give more context, or move up a tier, or split the task, or
     rule on a plan defect (record it), then restart.
4. Run scripts/sdd/review-package.ps1 -Base BASE -Name task-N-review and start a
   fresh reviewer session with prompt 6 (brief, report, package paths).
5. If the review says spec not met, or lists Critical or Important findings:
   fix round R (max 5). Rounds 1-3: send the findings verbatim to the same
   implementer session (or a fresh one with brief + report + findings).
   Rounds 4-5: a fresh implementer one tier higher, told "A prior implementer
   attempted this task R-1 times; read the report file for what was tried."
   Require the fix report to name the tests re-run and their output. Then
   FIX_BASE = the head the last review saw; run review-package.ps1 -Base
   FIX_BASE -Name task-N-fix-R and start a reviewer with prompt 7. Append the
   fix-round line. Minor findings never enter the loop: record them as
   "minor (deferred)". A finding that contradicts the plan text: rule on it
   with the spec as authority, record the ruling, then act.
   After round 5, adjudicate each open finding (park with a ruling, or rule
   on the smallest change that unblocks later tasks) and continue.
6. Append "Task N: complete (...)".
7. Checkpoints: after Tasks 41, 49, 58 and 63 are complete, STOP and ask
   the user to approve the captures in planning/fluid/validation/R4-captures/,
   R5-captures/, R6-captures/ or R7-captures/. Record the answer in the
   ledger and in planning/fluid/validation/Rn.txt (a small commit by an
   implementer). Requested changes become extra tasks before the next phase.
   Captures or route runs made on a development platform (Linux, Xvfb, any
   software renderer) are labelled as such; they never replace the pinned
   Windows real-window gate, which the checkpoint lists as still to run.

Do not stop between tasks for anything else, except: an irreversible or
destructive operation, a security-sensitive action, a merge or push, or a
plan defect that leaves every way forward a guess. Decide everything else and
record it as a Ruling line.

After Task 63 is approved: run review-package.ps1 -Base <the commit before
Task 32, the R4-R7 plan commit 06b34d1's parent d929fab> -Name final-review
and start the final reviewer (prompt 9) with the ledger's deferred-minor and
Ruling lines.
Send all its findings to ONE fix session, re-review that fix range once with
prompt 7, record what remains, and report to the user with every Ruling line
(what it costs if wrong). Do not merge or push.
```

## 4. Controller prompt (Claude Code)

```text
Execute planning/fluid/2026-10-08-design-workspace-r4-r7-plan.md (Tasks
32-63, starting at the first task section 11 does not list as complete) with
the loop in DESIGN_REDESIGN_PROMPTS.md section 3. You may use the
superpowers:subagent-driven-development skill for its discipline, but use the
repository scripts (scripts/sdd/task-brief.ps1, review-package.ps1), the
.sdd/redesign/ folder and the prompts in this file instead of the skill's own
scripts and templates, so Codex workers see exactly the same inputs.

When you dispatch Claude subagents, set the model per section 2. Tasks meant
for Codex (tiers A and B) cannot be dispatched from here: write their brief
with task-brief.ps1, give the user prompt 5 with the paths filled in, and
wait for the user to say the Codex session reported; then review as usual.
Checkpoints 41, 49, 58 and 63 stop for user approval. If the user asks
this session to implement the tasks itself rather than dispatch them, keep
the same order, briefs, tests, commits and checkpoint records, and say in
each Rn.txt which checks ran on which platform.
```

## 5. Implementer prompt (Codex GPT sol 6.1; no skills needed)

```text
You are implementing one task of the Surface Evolver Design workspace
redesign in this repository (Windows; PowerShell 5.1 for builds, where
"&&" does not exist: chain with "; if ($?) { ... }"; Git Bash also exists).

Read your brief first: <BRIEF_FILE>. It is your complete requirements: which
files to read (only those, only the line ranges given), the rules, the
interfaces, the code or exact behaviour, the tests, the commands and the
commit. Use its values verbatim. Do not read the plan.

How to work:
1. If anything in the brief is unclear, or a file, function or line range it
   names does not match the repository, stop and reply NEEDS_CONTEXT with the
   exact mismatch. Do not guess and do not redesign.
2. Follow the brief's steps in order. Where it gives a failing test: write
   the test, build, run it and see it fail for the stated reason, then
   implement, then see it pass.
3. Build and test with the brief's commands. While iterating, run only the
   unit suite the brief names. Before committing, run all unit suites once:
   ctest --test-dir build-21-gui -R gui-unit --output-on-failure
   Run real-window routes only when the brief says so. They open real GUI
   windows off the desktop; if your sandbox cannot start GUI processes,
   or has no hardware OpenGL, reply BLOCKED saying so (the controller will
   run the route on the pinned Windows kit). A run under Xvfb or a
   software renderer may be reported as a development check, never as the
   route passing.
4. Keep to the brief's files. One statement per line in new or moved code.
   No new dependencies. No change under src/, the bridge or the protocol.
   New Design or Sketch JSON keys are written only when they differ from
   their default, so existing designs and templates keep their bytes.
   Sketch edit tools must leave danglingReferences(sketch) empty.
   For a physics gate (R6), run the CLI evolver on the generated or
   hand-written datafile with the brief's schedule, keep its transcript
   under the brief's evidence folder, and report the numbers and the
   tolerance; never widen a tolerance without saying why.
5. Self-review your diff before committing: everything the brief requires is
   there; nothing it did not ask for; names match what things do; tests
   check behaviour, not implementation details; no leftover debug output.
6. Commit with the brief's message (git add the brief's files only).
7. Do not start other agents or reviewers. Review happens after you report.

Write your full report to <REPORT_FILE> (create it): files changed; commands
run with their key output lines (build result, PASS/FAIL counts, route
checks.txt summary); any deviation from the brief and why; open concerns.
For a fix round, append a "Fix round R" section to the same file with the
findings addressed, the tests re-run, the command and its output.

Reply with only: STATUS (DONE | DONE_WITH_CONCERNS | NEEDS_CONTEXT |
BLOCKED), commit hashes, one-line test summary, concerns.
```

## 6. Task reviewer prompt

```text
You review one completed task of the Surface Evolver Design workspace
redesign. You did not write it. Read three files:
- the brief (the requirements, with the plan's Global Constraints appended): <BRIEF_FILE>
- the implementer's report: <REPORT_FILE>
- the review package (commits, files, full diff): <REVIEW_FILE>
Read other repository files only to check something the diff touches.

Give two verdicts.
1. Spec compliance (PASS or FAIL): the diff does everything the brief
   requires, nothing it forbids, and nothing it did not ask for. List each
   gap with the brief's words and the file:line. A requirement that lives in
   unchanged code or spans tasks: list it as "Cannot verify from diff".
2. Quality (APPROVED or CHANGES): correctness bugs, edge cases the brief's
   Review Focus names, tests that assert nothing or test the implementation
   instead of behaviour, duplicated logic, misleading names, lines with
   several statements in new code, files over about 600 new lines.
Label each finding Critical, Important or Minor, with file:line and one
sentence on the failure it causes.
Do not re-run tests the report already ran on the same code. Do not ask for
work outside the brief. Write the review to <REVIEW_OUT> (for example
.sdd/redesign/task-N-review.md) and reply with the two verdicts and the
findings list.
```

## 7. Scoped re-review prompt (after a fix round)

```text
You re-check fixes for one task of the Design workspace redesign. Read:
- the brief: <BRIEF_FILE>
- the report, including its latest fix-round section: <REPORT_FILE>
- the fix diff only: <FIX_REVIEW_FILE>
- the open findings:
<FINDINGS, verbatim>
For each finding say ADDRESSED (with file:line) or NOT ADDRESSED (why).
Then list any new Critical or Important breakage introduced by the fix diff
itself. Do not review code outside the fix diff; note other observations as
Minor only. Reply with the per-finding verdicts and the new-breakage list.
```

## 8. Resume prompt (any controller)

```text
Resume the Design workspace redesign. Read DESIGN_REDESIGN_PROMPTS.md
section 11, .sdd/redesign/progress.md (if this machine has it) and
git log --oneline d929fab..HEAD. Tasks with a "complete" line, or listed as
complete in section 11, are done: never redo them. Resume at the first task
without one; if its last line is a fix round, continue that loop at the
next round. If the last completed task is 41, 49, 58 or 63 and there is no
"Checkpoint Rn" line or Rn.txt approval, ask the user to approve the
captures first. Trust the ledger and git log over memory. Then continue with
the loop in DESIGN_REDESIGN_PROMPTS.md section 3.
```

## 9. Final branch review prompt

```text
You review the Design workspace redesign phases R4-R7 (Tasks 32-63) before
they are offered for merge. Read:
- the spec: planning/fluid/2026-10-06-design-workspace-redesign-design.md
  (sections 2, 6, 7, 8 and 11 are the acceptance criteria for R4-R7)
- the plan's Global Constraints and Review Focus:
  planning/fluid/2026-10-08-design-workspace-r4-r7-plan.md
- the package: <FINAL_REVIEW_FILE>
- the ledger lines for deferred minors and rulings: <LEDGER_EXCERPT>
- planning/fluid/validation/R4.txt, R5.txt, R6.txt, R7.txt
Check: every R4-R7 success criterion is met or explicitly deferred; the
section 6.8 budgets for fillet and trim are met by real input; no sketch
edit leaves a dangling reference; command dialog previews never change the
document and each OK is one Undo entry; every physics gate ran in the real
engine with its tolerance fixed at the first run; existing designs and
templates serialize unchanged; no element ID is typed or drawn in the
sketch UI; every Design edit goes through applyDesignEdit; no change under
src/, bridge or protocol; development-platform runs are not presented as
gate evidence; each deferred minor and ruling is acceptable or must be fixed
before merge (say which). Label findings Critical, Important or Minor with
file:line. Reply with a merge recommendation and the findings.
```

## 10. Running tasks by hand (no controller)

If no agent runs the loop, a person can:

1. `scripts/sdd/task-brief.ps1 -Task N`.
2. Open a fresh Codex session at the tier's effort and paste prompt 5 with
   `<BRIEF_FILE>` = `.sdd/redesign/task-N-brief.md` and `<REPORT_FILE>` =
   `.sdd/redesign/task-N-report.md`.
3. `scripts/sdd/review-package.ps1 -Base <sha before step 2> -Name task-N-review`,
   then paste prompt 6 into a second fresh session.
4. Send Critical or Important findings back to the first session, then use
   prompt 7 on the fix range.
5. Record the result in `.sdd/redesign/progress.md`, then do task N+1. Stop at
   Tasks 41, 49, 58 and 63 to look at the captures.

## 11. Where the work stands

Updated 2026-10-11. Task 63 native checkpoint evidence is prepared;
checkpoint approval, user capture approval and final branch review are pending.
Branch `claude/modeling-fusion-visual-editing-286m6z`; validated final product source `e06407af60cb4bb1dde0a0fb873d48a939c94268`.

| Task | State | Commit |
| --- | --- | --- |
| 1-31 (R1-R3) | complete; R3 captures approved 2026-10-07 | up to d929fab |
| R4-R7 plan | written | 06b34d1 |
| 32 Spline entity, point ids, shared sampling | complete (no ledger review) | 55bcf63 |
| 33 Splines in solver, snaps, selection, profiles; curvature | complete (no ledger review) | 353bccc |
| 34 Create tools: centre rectangle, circles, arcs, point | complete (no ledger review) | 813d50d |
| 35 Create tools: polygon, slot, spline | complete with 34 (no ledger review) | 813d50d |
| 36 Trim, extend, break | complete, reviewed clean | 6786fc9, a4e2f5e |
| 37 Fillet and offset | complete, reviewed clean | ba64b23, 606c016, ef0bec9 |
| 38 Mirror, pattern, project | complete, reviewed clean | 8fb40a1 |
| 39 Controller edit tools | complete, reviewed clean | 2d00c92, 14eedcc, ef0bec9 |
| 40 Sketch ribbon, drawing, route | complete, reviewed clean | 6847b22 |
| 40a Well-constrained slots | complete, reviewed clean | f045d3c, 06542ca |
| 41 Checkpoint R4 | approved 2026-10-08 | d3de1ec |
| 41a Pattern alignment (R4 change) | complete, reviewed clean | f338e9c |
| 42 Construction planes and axes; open-profile features | complete, reviewed clean | 3e726b7, 3583da8 |
| 43 Pure command model and Measure | complete, reviewed clean | 741bda2 |
| 44 Command dialog overlay with live preview | complete, reviewed clean | 7c6349f, 4a10fd9 |
| 45 Open command dialogs from the ribbon | complete, reviewed clean | 22cba4f, a70cf07 |
| 46 Local section plane | complete, reviewed clean | 6e2a6d2 |
| 47 History bar | complete, reviewed clean | a48f4d9 |
| 48 design-commands route | complete, reviewed clean | 5df607f |
| 49 Checkpoint R5 | approved 2026-10-09, no changes | 5a1029f |
| 50 R6 boundary spike | complete; gate FAILED (2.56e-4 vs 1e-6), Level-set stays the default | 465d0b1, d7b148c, 0b44a48 |
| 51 Revolved profile and Chebyshev fits | complete, two fix rounds, reviewed clean | c4bf28d, 41c1c51, df15936 |
| 52 Spline-wall fields and self-check | complete, reviewed clean | 328ef7a |
| 53 Level-set and boundary walls of revolution | complete; run and reviewed on the pinned Windows kit | fe0aab8, edb5c7b |
| 54 Wall representation physics gates | complete; Exact/Level-set PASS 2.17e-10, Boundary gates FAIL (3.29e-2, 6.37e-3); run and reviewed on the pinned Windows kit | b033469, c34896f |
| 55 Film and Boundary-curve roles | complete, reviewed clean; catenoid PASS 0.011 percent vs 0.5 percent after the CG recovery tail | fe4858b, 5da8fb9 |
| 56 Constraint role | complete, reviewed clean; Constraint vs Wall drop PASS about 1e-11 vs 1e-6 | 357a867, 574345a |
| 57 UI for roles and wall representations | complete, reviewed clean; fluid-walls route 149 PASS (development check) | d75fa89 |
| 58 Checkpoint R6 | evidence and development captures recorded; approved 2026-10-09, no changes | 3482c4e |
| 59-62b | implementation/fixes complete; final native validation in R7 | see R7.txt |
| 63 Checkpoint R7 | native evidence/captures prepared; independent review and approval pending | this checkpoint commit |

The fresh exhaustive matrix passes 113 unique routes/13538 checks, every actual
GUI exit 0, no retries/KNOWN/null exits. Verified focus 27 plus fresh resumed
complement 86 form the exact disjoint inventory. Interrupted and earlier failed
attempts remain labelled, byte-preserved and excluded. Final units pass 90 suites,
2805 checks. Protocol 2/2 + 22 + 50, numerical 9/9 exact at 17 digits/tolerance 0,
exact native smoke and coverage 202/202 + 80/80 pass. Latest staged package
matches all 185 payload entries and validated binaries; its 22/22 real-window
result is a developer-machine pre-check. Installer/install/uninstall selftest and
clean-machine gate were NOT RUN because the user's per-user install remains.

[Native capture packet](planning/fluid/validation/R7-captures/index.md) records
requested factors 1/1.5/2 and actual DPR 1.5/2.25/3 on the Windows 150-percent
display; DPR 1 was NOT RUN. Original QWidget grabs and optional composited
counterparts remain unchanged. R6 shows actual Front, expanded Properties,
pre-Generate/pre-Apply/pre-Solve authoring with prior-engine status; state/replay
supplies numerical endpoints and capped catenoid/Constraint cases are unconverged.
Fresh standard-window layout checks establish the budgets separately.

D-178 failed Boundary and spline-wall families stay experimental/unaccepted;
no gate/tolerance retuning or failed-family rerun occurred. The pinned Constraint
gate is cited. The verified owner-shutdown correction does not identify the
original heap-corrupting writer. The old aggregate copy-audit issue and Fillet
extra-Tab/spec 6.8 sequence remain deferred for final branch review. No new
accepted decision, release acceptance, merge, push or publishing is claimed.
[Complete native R7 evidence](planning/fluid/validation/R7.txt).

Next: independent Task 63 review, user capture/checkpoint approval, then final
branch review. User approval is not granted by this checkpoint preparation.
