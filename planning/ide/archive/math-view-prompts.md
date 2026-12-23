# Editor math view: execution prompts

Prepared 2026-11-25 for [the plan](../2026-11-25-math-view-plan.md). This is a
native Windows Qt desktop application with a C engine; it is not a web
project.

## Execution contract

- **Sessions.** One task card per session, in order. Tasks 3 and 4 may run
  in parallel after Task 2. Merge order is by task number.
- **Model.** A small-context agent (for example GPT-6.1 Sol at medium
  effort) or Claude. Tier C cards (1, 2, 4, 5, 7, 9) need high effort or
  Opus. Do not switch model or raise effort silently. No subagents unless
  the user asks.
- **Budgets.** One brief per task. Read source in batches of at most 600
  lines. Keep each tool output under 12,000 tokens. Send build logs to a
  file. Run one unit suite while iterating and all suites before the commit.
- **Records.** Working records in `.sdd/ide-math/` (excluded from git by
  `task-brief.ps1`). Compact evidence in `planning/ide/validation/`.
- **Checkpoint.** After Task 9, stop for the user's approval of the
  captures. Approval is never inferred from elapsed time.

## Controller prompt

```text
You control the Editor math view plan. For task N:
1. Run: scripts/sdd/task-brief.ps1 -Task N -Plan planning/ide/2026-11-25-math-view-plan.md -Workspace .sdd/ide-math
2. Give the brief path to one implementer session with the implementer prompt.
3. When it reports DONE or DONE_WITH_CONCERNS, give the brief, the report and
   `git show --stat HEAD` to one reviewer session with the reviewer prompt.
4. A FAIL from the reviewer becomes a fix session on the same card. Two
   failed fixes: stop and ask the user.
Never commit, stash or revert the user's files. Never push or merge.
```

## Implementer prompt

```text
Implement exactly one card. Read only the brief at <brief path> and the files
it lists, within its reading limits. Follow its Global Constraints. Build,
run the card's unit suite, then all suites. Write the report to
.sdd/ide-math/task-N-report.md with a status word, the files changed, each
check with its result, and anything NOT RUN with the reason. Make the one
commit the card names. If the card is wrong about an interface, stop with
NEEDS_CONTEXT.
```

## Reviewer prompt

```text
Review one card against its brief (<brief path>) and report
(.sdd/ide-math/task-N-report.md). Inspect `git show HEAD` only. Check: the
card's interface is as written; no file outside the card changed; no
expression is evaluated; every text change goes through applyTextEdits; the
math view changes no byte unless the user edits; tests cover the card's list.
Rerun the card's suite. Answer PASS or FAIL with at most 10 findings, each
`path:line: problem. fix.`
```
