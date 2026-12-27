# Engine performance: execution prompts

Status: superseded by [2026-12-25-engine-overhaul-plan.md](2026-12-25-engine-overhaul-plan.md).
Kept until its Task 34, because the thread cards there cite this text.

Prepared 2026-10-25 for [the plan](2026-10-25-engine-performance-plan.md).
The work is in the legacy C engine (`src/`), shared by the CLI and the GUI's
`evolver-engine`. Only Tasks 28-29 touch the Qt GUI, MCP and packaging.

## Execution contract

- One task card per session, in numeric order within a phase. Phase S
  (Tasks 17-27) may run in parallel with Phase T (Tasks 6-16) in separate
  sessions after Task 3, because they touch different files. Merge by task
  number. Shared files (`src/extern.h`, `src/variable.c`, `src/proto.h`,
  `src/CMakeLists.txt`) keep both sides' additions.
- Model: a small-context agent (for example GPT-6.1 Sol at medium effort) or
  Claude. Tier C cards (judgment inside the stated interfaces) should use high
  effort or Opus. Do not switch model or raise effort silently. No subagents
  unless the user asks.
- Budgets: one brief per task. Read source in batches of at most 600 lines,
  and never read a `src/*.c` file whole. Keep each tool output under 12,000
  tokens (prefer 4,000). Send build logs to a file, then show the errors and
  the last 40 lines.
- Tiers: A gives the exact interface and tests, B gives bounded wiring with
  anchors, and C needs judgment inside the stated interfaces. If a Tier C card
  grows past about 400 lines, split it at its numbered steps. Each step gets
  its own commit and report section.
- Working records live in `.sdd/engine-perf/` (local, excluded from git by
  `task-brief.ps1`). Compact evidence goes to `planning/perf/validation/`.
  Raw logs stay in `build-native/` and `.sdd/engine-perf/`.
- Branch as decided in PD-0. The user owns any dirty baseline: the controller
  never commits, stashes or reverts the user's changes. No merge, push,
  publish, install or uninstall.
- User decisions PD-0 to PD-8 stop the card that needs them. Never infer
  approval from elapsed time.

Extract a brief:

```powershell
scripts/sdd/task-brief.ps1 -Task N -Plan planning/engine/2026-10-25-engine-performance-plan.md -Workspace .sdd/engine-perf
```

Prepare a review package (BASE is the commit recorded before the task, never
`HEAD~1`):

```powershell
scripts/sdd/review-package.ps1 -Base <BASE> -Name perf-task-N-review
```

## Controller prompt

```text
Continue the engine performance plan using
planning/engine/2026-10-25-engine-performance-plan.md (sections 1-4, Global
Constraints and the current card) and planning/engine/engine-perf-prompts.md.
No subagents unless the user asks.

Setup: check git status and .sdd/engine-perf/progress.md. If the tree has user
changes, ask the user to commit or stash them; do not do it yourself. Switch
to the PD-0 branch. Record BASE, the toolchains found, and the task states in
progress.md.

For each open task in order:
1. Record BASE = git rev-parse HEAD. Extract the brief with task-brief.ps1.
   Mark the task started.
2. Give the implementer (or measure) prompt the brief path and the report
   path. If the user starts a fresh session for it, hand over exactly those
   two paths.
3. DONE goes to review. DONE_WITH_CONCERNS: resolve correctness or scope
   concerns first. NEEDS_CONTEXT: supply the exact missing interface, or
   record a ruling (what mismatched, what you chose, the evidence, the cost if
   wrong). BLOCKED: record the real diagnostic and the smallest next step. A
   required gate is never dropped.
4. Build the review package and run the reviewer prompt in a fresh session
   when possible. Otherwise label it SELF-REVIEW and keep the independent
   review pending.
5. Send Critical and Important findings verbatim to one fix round. Review
   only the fix diff. At most five rounds. After round 5, report what is
   unresolved instead of calling the task complete.
6. Record the commit, the checks actually run, the open findings and the
   completion.

At a user decision (PD-n), put the evidence the card names in front of the
user and stop. Do not stop for routine reversible choices; record a ruling
instead.
```

## Implementer prompt

```text
Implement one task of the engine performance plan.
Read <BRIEF_FILE> first: it is the whole requirement plus the Global
Constraints. Read only the files and anchors it lists, in batches of at most
600 lines. Never read a src/*.c file whole; use rg -n and read about 80 lines
around the anchor. Do not read the whole plan.

1. Check git status. Do not touch unrelated changes. Find moved symbols with
   rg -n. If an interface named in the brief is missing or different, stop
   and report NEEDS_CONTEXT with the path, the symbol and the diagnostic.
2. Implement exactly the brief. Keep to the listed files; if one more file is
   unavoidable, name it and say why in the report. Follow the legacy C style
   of the file you edit (ARGS macros, REAL, kb_error, outstring, temp_calloc).
3. Write the tests the brief names. Tests check behavior, not a copy of the
   implementation.
4. Build with the commands in Global Constraints (log to a file; show the
   errors and the last 40 lines; keep the exit code). Run the smoke check,
   the named model runs, and, from Task 7 on, scripts/perf/determinism.ps1
   (quick matrix while iterating, full matrix before the commit). Run the WSL
   check when the brief says so.
5. Self-review: scope, names, error paths (kb_error longjmps; nothing after
   it runs), both thread APIs, no element attributes for private data, no
   change of floating-point flags, and the determinism result. Run
   git diff --check. Stage only your files and commit with the brief's
   message. Do not start the next task.

Write <REPORT_FILE>: task, baseline, files, commit, exact commands with
results, determinism and timing tables where relevant, deviations, open items.
Reply with STATUS (DONE | DONE_WITH_CONCERNS | NEEDS_CONTEXT | BLOCKED), the
commit hash, a one-line check summary, and concerns. A check that was not run
is NOT RUN, never PASS.
```

## Measure prompt (Tasks 2, 3, 16, 19, 22, 27)

```text
Run one measurement card of the engine performance plan. Read <BRIEF_FILE>.
Change no engine source unless the card says so (Task 16 step 2 allows at
most two bounded changes, each with its own commit).

Rules:
- Every number comes from an engine run, the EVOLVER_PERF report or a script
  output file. Never type a result by hand.
- Timings are wall time, best of the stated repeats, on an otherwise idle
  machine. Record the CPU, the build commit and the thread counts.
- Large inputs (matrix dumps, raw logs) stay in .sdd/engine-perf/. Commit only
  compact summaries, CSV files and SHA-256 values.
- Third-party downloads and installs belong to the user (PD-7): list exactly
  what to fetch, with versions and SHA-256 values, and wait.
- At a user decision, write the evidence the card names and stop.

Write <REPORT_FILE> and the card's summary file, commit the scripts and the
evidence with the brief's message, and reply with STATUS, the commit hash and
the main numbers.
```

## Reviewer prompt

```text
Review Task N of the engine performance plan independently. Read
<BRIEF_FILE>, <REPORT_FILE> and <REVIEW_PACKAGE>. Read other source only in
bounded ranges, to verify the touched behavior. No code edits and no
subagents. Rerun a check only when the report's evidence is missing or
inconsistent.

Give two verdicts: spec PASS or FAIL, and quality APPROVED or CHANGES. Each
finding: Critical, Important or Minor; path:line; the failing behavior; the
brief or rule it breaks; the smallest correction. Check in particular:
data races (two bands writing one vertex in the same phase, a deferred write
applied out of band order, a shared accumulator on one cache line), results
that can depend on the thread count or the schedule, kb_error reached in a
worker without the trap, barriers that can deadlock after an error, partition
data stored as element attributes, both WINTHREADS and PTHREADS builds,
temp_calloc ownership across threads, inertia mapping (pos, neg, zero,
degencon) in both constraint modes, plug-in handles freed on every path,
protocol additions optional, no floating-point flag changes, and honest
NOT RUN labels. Do not invent requirements. Write <REVIEW_OUT>. If you also
implemented the task, label this SELF-REVIEW.
```

## Resume prompt

```text
Resume the engine performance work. Read this prompt file,
.sdd/engine-perf/progress.md, git status, and git log since the recorded
baseline. Completed tasks with commits and review evidence stay complete.
Resume the first incomplete task or fix round with a freshly extracted brief.
If the next task needs a user decision (PD-n) that progress.md does not
record, the task stays pending until the user answers.
```

## Progress record form

```text
Baseline: <sha>, branch <PD-0 branch>, dirty baseline handled by the user: yes/no
Toolchains: TDM-GCC 10.3 <path>, Qt 6.8.3 + GCC 13.1.0 (gfortran) <path>, WSL Ubuntu <yes/no>
Task N: started <BASE> | DONE <commit> | review <verdicts> | fix rounds <n>
Determinism after Task N: <models PASS>/<models> ; failing: <names and reason>
Ruling R-k (Task N): <mismatch>; chose <resolution>; evidence <ref>; cost if wrong <text>
Decision PD-n: <answer> (<date>, user)
```
