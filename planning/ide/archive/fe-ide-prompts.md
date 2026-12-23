# Editor workspace: execution prompts

Prepared 2026-11-04 for [the plan](../2026-11-04-fe-ide-plan.md) and
[its task cards](2026-11-04-fe-ide-tasks.md). This is a native Windows Qt
desktop application with a C engine; it is not a web project.

## Execution contract

- **Sessions.** One task card per session, in order.
  - These cards touch disjoint files and may run in parallel sessions after
    their prerequisites:
    - Tasks 4, 5 and 6 after Task 3;
    - Task 11 and Task 15 after Task 10;
    - Tasks 19 and 20 after Task 18;
    - Task 25 after Task 10.
  - Merge order is by task number.
  - Task 34 runs as one card per batch (34.1, 34.2, …) from
    `planning/ide/route-triage.csv`.
- **Model.** A small-context agent (for example GPT-6.1 Sol at medium
  effort) or Claude. Tier C cards need high effort or Opus: 1, 2, 3, 5, 8,
  10, 13, 21, 23, 28, 29, 30 and 33. Do not switch model or raise effort
  silently. No subagents unless the user asks.
- **Budgets.**
  - One brief per task.
  - Read source in batches of at most 600 lines.
  - Keep each tool output under 12,000 tokens (prefer 4,000).
  - Send build logs to a file, then show the errors and the last 40 lines.
  - Run one unit suite while iterating, and all suites before the commit.
- **Records.** Working records live in `.sdd/fe-ide/` (local, excluded from
  git by `task-brief.ps1`). Compact evidence goes to
  `planning/ide/validation/`. Raw logs stay in `build-ide-gui/` and
  `build-ide-native/`.
- **Branch.** Use branch `fe-ide`, created from the commit the user names.
  The user owns any dirty baseline: the controller never commits, stashes
  or reverts the user's changes. No merge, push, publish, install or
  uninstall.
- **Checkpoints A-F.** They come after Tasks 9, 17, 22, 26, 31 and step 1 of
  Task 38. At each one, stop for the user's approval of the captures
  against `planning/ide/mockup-v1.html`. Approval is never inferred from
  elapsed time. A rejected capture becomes a fix card before the next phase.
- **Blocking results.**
  - A Task 2 BLOCKED result (QScintilla does not build with the pinned
    kit) stops the plan. Report it to the user; do not switch components
    without them (U-1).
  - A Task 3 result that removes a planned feature is recorded as a ruling
    with the fallback from plan section 9.
- **Gates per phase.** Run only the new or changed routes, plus the visual
  route with full-window captures. The full regression batch, numerics and
  the package run once, in Task 38.
- **Windows.** GUI routes run off the desktop
  (`-qwindowgeometry 1600x960+-4000+-4000`) or minimized. Never run them
  over the user's screen, and never on the offscreen platform.

Extract a brief:

```powershell
scripts/sdd/task-brief.ps1 -Task N -Plan planning/ide/archive/2026-11-04-fe-ide-tasks.md -Workspace .sdd/fe-ide
```

Prepare a review package (BASE is the commit recorded before the task, never
`HEAD~1`):

```powershell
scripts/sdd/review-package.ps1 -Base <BASE> -Name ide-task-N-review
```

## Controller prompt

```text
Continue the Editor workspace implementation using
planning/ide/2026-11-04-fe-ide-plan.md (read sections 0, 2 and 8 only) and
planning/ide/archive/fe-ide-prompts.md. No subagents unless the user asks.

Setup: check git status and .sdd/fe-ide/progress.md. If the tree has user
changes, ask the user to commit or stash them; do not do it yourself. Ask
the user which commit to branch from if fe-ide does not exist. Create or
switch to branch fe-ide. Record BASE, the toolchains found and the task
states in progress.md.

For each open task in order:
1. Record BASE = git rev-parse HEAD. Extract the brief with task-brief.ps1.
   Mark the task started.
2. Give the implementer prompt the brief path and the report path. If the
   user starts a fresh session for it, hand over exactly those two paths.
3. Handle the status:
   - DONE goes to review.
   - DONE_WITH_CONCERNS: resolve correctness or scope concerns first.
   - NEEDS_CONTEXT: supply the exact missing interface, or record a ruling
     (what mismatched, what you chose, the evidence, the cost if wrong).
   - BLOCKED: record the real diagnostic and the smallest next step. A
     required gate is never dropped.
4. Build the review package and run the reviewer prompt in a fresh session
   when possible. Otherwise label it SELF-REVIEW and keep independent
   review pending.
5. Send Critical and Important findings verbatim to one fix round. Review
   only the fix diff. Allow at most five rounds; after round 5, report what
   is unresolved instead of calling the task complete.
6. Record the commit, the checks actually run, the open findings and the
   completion.

At a checkpoint (after Tasks 9, 17, 22, 26, 31 and Task 38 step 1), put the
captures and the README in planning/ide/validation/checkpoint-<letter>/,
show the user the paths, and stop until they approve. Do not stop for
routine reversible choices; record a ruling instead.
```

## Implementer prompt

```text
Implement one task of the Evolver Editor workspace plan.
Read <BRIEF_FILE> first: it is the whole requirement plus the Global
Constraints. Read only the files and anchors it lists, in batches of at most
600 lines. Do not read the whole plan.

1. Check git status. Do not touch unrelated changes. Find moved symbols with
   rg -n. If an interface named in the brief is missing or different, stop
   and report NEEDS_CONTEXT with the path, the symbol and the diagnostic.
2. Implement exactly the brief. Keep to the listed files. If one more file
   is unavoidable, name it and say why in the report.
3. Write the tests the brief names. Tests check behaviour, not a copy of the
   implementation. Datafile facts in tests (line numbers, labels, counts)
   come from the real fe/ files, not from the mockup.
4. Build with the commands in Global Constraints (logs to a file; show the
   errors and the last 40 lines; keep the exit code). Run the named suite,
   then all unit suites. Run any route or smoke the brief requires.
5. Self-review:
   - scope and names: object names exactly as in plan 5.1;
   - pure files include no widget header;
   - files keep their bytes (IDE-8);
   - no expression is evaluated in the GUI (IDE-2);
   - every engine command goes through Shell::dispatch;
   - the UI thread is never blocked by an index or a preview engine.
   Then run git diff --check. Stage only your files and commit with the
   brief's message. Do not start the next task.

Write <REPORT_FILE>: the task, the baseline, the files, the commit, the
exact commands with their results, the measured budgets where the brief asks
for them, deviations, and open items. Reply with STATUS (DONE |
DONE_WITH_CONCERNS | NEEDS_CONTEXT | BLOCKED), the commit hash, a one-line
check summary and any concerns. A check not run is NOT RUN, never PASS.
```

## Reviewer prompt

```text
Review Task N of the Evolver Editor workspace plan independently. Read
<BRIEF_FILE>, <REPORT_FILE> and <REVIEW_PACKAGE>. Read other source only in
bounded ranges, to verify the touched behaviour. No code edits and no
subagents. Rerun a check only when the report's evidence is missing or
inconsistent.

Give two verdicts: spec PASS or FAIL, and quality APPROVED or CHANGES. For
each finding give:
- the severity (Critical, Important or Minor);
- path:line;
- the failing behaviour;
- the brief or rule it breaks;
- the smallest correction.

Check in particular:
- the engine is the numerical authority: no expression is evaluated, and
  session values appear only when in sync (IDE-6);
- every command goes through Shell::dispatch;
- files are byte-exact (IDE-8);
- the formatter's token guard;
- stale index or preview results are dropped by revision;
- no widget header in pure files;
- object names, keys and interactions exactly as in plan section 5;
- no local patch to the vendored QScintilla;
- route checks that keep the old independent engine and CLI comparisons
  when porting;
- honest NOT RUN labels.

Do not invent requirements. Write <REVIEW_OUT>. If you also implemented the
task, label this SELF-REVIEW.
```

## Resume prompt

```text
Resume the Editor workspace work. Read this prompt file,
.sdd/fe-ide/progress.md, git status, and git log since the recorded
baseline. Completed tasks with commits and review evidence stay complete.
Resume the first incomplete task or fix round with a freshly extracted
brief. If the last completed task is 9, 17, 22, 26 or 31, or Task 38 step 1,
check for the user's checkpoint approval first; without it, the checkpoint
stays pending.
```

## Progress record form

```text
Baseline: <sha>, branch fe-ide from <user-named commit>, dirty baseline handled by the user: yes/no
Toolchains: TDM-GCC 10.3 <path>, Qt 6.8.3 + GCC 13.1.0 <path>, QScintilla <version> <sha256>
Task N: started <BASE> | DONE <commit> | review <verdicts> | fix rounds <n>
Ruling R-k (Task N): <mismatch>; chose <resolution>; evidence <ref>; cost if wrong <text>
Checkpoint <A-F>: packet <path>; user approval <date or pending>
```
