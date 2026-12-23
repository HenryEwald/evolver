# MCP server and research coordination: execution prompts

Prepared 2026-10-20 for [the plan](../2026-10-20-mcp-research-plan.md) and
[its task cards](../2026-10-20-mcp-research-tasks.md). Native Windows Qt desktop
application with a C engine; this is not a web project.

## Execution contract

- One task card per session, in order within a phase. Phases P4 (Tasks
  25-29), P5 (Task 31) and P6 (Tasks 34, 36, 37) may run in parallel with P1
  on separate sessions, because they touch different files; merge order is
  by task number.
- Model: a small-context agent (for example GPT-6.1 Sol at medium effort) or
  Claude. Do not switch model or raise effort silently. No subagents unless
  the user asks.
- Budgets: one brief per task; read source in batches of at most 600 lines;
  keep each tool output under 12,000 tokens (prefer 4,000); build logs to a
  file, then show errors and the last 40 lines; one unit suite while
  iterating, all suites before the commit.
- Tiers: A gives the exact interface and tests; B gives bounded wiring with
  anchors; C needs judgment inside the stated interfaces. A Tier C card that
  grows past about 400 lines is split at its numbered steps, each step with
  its own commit and report section.
- Working records live in `.sdd/mcp-research/` (local, excluded from git by
  `task-brief.ps1`). Compact evidence goes to
  `planning/agent/validation/`. Raw logs stay in `build-mcp-gui/` and
  `build-native/`.
- Branch `mcp-research` from `main`. The user owns any dirty baseline: the
  controller never commits, stashes or reverts the user's changes. No merge,
  push, publish, install or uninstall.
- Checkpoints after Tasks 13, 29, 45 and 50 stop for user approval.
  Approval is never inferred from elapsed time.

Extract a brief:

```powershell
scripts/sdd/task-brief.ps1 -Task N -Plan planning/agent/2026-10-20-mcp-research-tasks.md -Workspace .sdd/mcp-research
```

Prepare a review package (BASE is the commit recorded before the task, never
`HEAD~1`):

```powershell
scripts/sdd/review-package.ps1 -Base <BASE> -Name mcp-task-N-review
```

## Controller prompt

```text
Continue the MCP and research implementation using
planning/agent/2026-10-20-mcp-research-plan.md (read sections 0, 3 and 10
only) and planning/agent/archive/mcp-research-prompts.md. No subagents unless the
user asks.

Setup: check git status and .sdd/mcp-research/progress.md. If the tree has
user changes, ask the user to commit or stash them; do not do it yourself.
Create or switch to branch mcp-research. Record BASE, toolchains found, and
task states in progress.md.

For each open task in order:
1. Record BASE = git rev-parse HEAD. Extract the brief with task-brief.ps1.
   Mark the task started.
2. Give the implementer prompt the brief path and the report path. If the
   user starts a fresh session for it, hand over exactly those two paths.
3. DONE goes to review. DONE_WITH_CONCERNS: resolve correctness or scope
   concerns first. NEEDS_CONTEXT: supply the exact missing interface, or
   record a ruling (what mismatched, what you chose, the evidence, the cost if
   wrong). BLOCKED: record the real diagnostic and the smallest next step; a
   required gate is never dropped.
4. Build the review package and run the reviewer prompt in a fresh session
   when possible. Otherwise label it SELF-REVIEW and keep independent review
   pending.
5. Send Critical and Important findings verbatim to one fix round. Review
   only the fix diff. At most five rounds; after round 5 report what is
   unresolved instead of calling the task complete.
6. Record the commit, the checks actually run, open findings and completion.

At a checkpoint (after Tasks 13, 29, 45, 50), assemble the packet named in
the task card and stop for the user. Do not stop for routine reversible
choices; record a ruling instead.
```

## Implementer prompt

```text
Implement one task of the Evolver MCP and research plan.
Read <BRIEF_FILE> first: it is the whole requirement plus the Global
Constraints. Read only the files and anchors it lists, in batches of at most
600 lines. Do not read the whole plan.

1. Check git status. Do not touch unrelated changes. Find moved symbols with
   rg -n. If an interface named in the brief is missing or different, stop
   and report NEEDS_CONTEXT with path, symbol and diagnostic.
2. Implement exactly the brief. Keep to the listed files; if one more file is
   unavoidable, name it and why in the report.
3. Write the tests the brief names. Tests check behaviour, not a copy of the
   implementation.
4. Build with the commands in Global Constraints (logs to a file; show the
   errors and the last 40 lines; keep the exit code). Run the named suite,
   then all unit suites. Run any route, harness or smoke the brief requires.
5. Self-review: scope, names, error paths, units, default JSON and generated
   bytes unchanged where required. git diff --check. Stage only your files and
   commit with the brief's message. Do not start the next task.

Write <REPORT_FILE>: task, baseline, files, commit, exact commands with
results, numbers and tolerances where relevant, deviations, open items.
Reply with STATUS (DONE | DONE_WITH_CONCERNS | NEEDS_CONTEXT | BLOCKED), the
commit hash, a one-line check summary, and concerns. A check not run is
NOT RUN, never PASS.
```

## Campaign agent prompt (Tasks 46-50)

```text
You are running one replication card of research/veal-2026 using tools, not
by changing product code. Read <BRIEF_FILE>, research/veal-2026/README.md and
the MCP resource evolver://guide/research. Use the Evolver MCP server (tools
listed by tools/list) and, for MATLAB targets, the MATLAB MCP Core Server
(run_matlab_file, run_matlab_test_file).

Rules:
- Every number you report comes from an Evolver run (with its run id and a
  passing replay_cli) or from a MATLAB result file written by a script under
  research/veal-2026/matlab/. Never type a result by hand.
- Run Chapter 3 targets with both coefficient variants (published and
  hydrostatic) and report both.
- Fix a gate tolerance only at the first run, and write why. Never widen one
  silently.
- Record each guess as an assumption and each mismatch with the thesis as a
  discrepancy, with evidence.
- Stay inside the budget. Ask the user (ui_ask or the client's prompt) before
  overwriting, exceeding the budget, or approving anything that needs a
  person (trace overlays, review gates).
- If a tool fails because of a product bug, stop and report NEEDS_CONTEXT
  with the call and its result. Do not patch product code here.

Finish with target_evaluate for each target in the card, then commit the
research files with the brief's message. Report targets by status.
```

## Reviewer prompt

```text
Review Task N of the Evolver MCP and research plan independently. Read
<BRIEF_FILE>, <REPORT_FILE> and <REVIEW_PACKAGE>. Read other source only in
bounded ranges, to verify touched behaviour. No code edits and no subagents.
Rerun a check only when the report's evidence is missing or inconsistent.

Give two verdicts: spec PASS or FAIL, and quality APPROVED or CHANGES. Each
finding: Critical, Important or Minor; path:line; the failing behaviour; the
brief or rule it breaks; the smallest correction. Check in particular: engine
authority (no snapshot floats as results), one dispatcher, protocol additions
optional, policy checks on every path a tool touches, budget and confirmation
rules, no blocking of the GUI event loop, cancellation and child-process
cleanup, compact outputs (MR-4), unchanged default JSON and generated bytes,
physics gates with fixed tolerances and CLI replay, and honest NOT RUN
labels. Do not invent requirements. Write <REVIEW_OUT>. If you also
implemented the task, label this SELF-REVIEW.
```

## Resume prompt

```text
Resume the MCP and research work. Read this prompt file,
.sdd/mcp-research/progress.md, git status, and git log since the recorded
baseline. Completed tasks with commits and review evidence stay complete.
Resume the first incomplete task or fix round with a freshly extracted brief.
If the last completed task is 13, 29, 45 or 50, check for the user's
checkpoint approval first; without it, the checkpoint stays pending.
```

## Progress record form

```text
Baseline: <sha>, branch mcp-research, dirty baseline handled by the user: yes/no
Toolchains: TDM-GCC 10.3 <path>, Qt 6.8.3 + GCC 13.1.0 <path>, MATLAB R2025b, Python + mcp 1.27.1
Task N: started <BASE> | DONE <commit> | review <verdicts> | fix rounds <n>
Ruling R-k (Task N): <mismatch>; chose <resolution>; evidence <ref>; cost if wrong <text>
Checkpoint <A|B|C|D>: packet <path>; user approval <date or pending>
```
