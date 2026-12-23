# Live agent assist: execution prompts

Prepared 2026-12-06 for [the plan](plan.md) and [its task cards](tasks.md).
Native Windows Qt desktop application with a C engine; not a web project.

## Execution contract

- One task card per session, in order. M2b (Tasks 9-10) may run in
  parallel with M1 content cards (Tasks 4-6) because they touch different
  files; merge order is by task number.
- Model: a small-context agent (for example GPT-6.1 Sol at medium effort)
  or Claude. Do not switch model or raise effort silently. No subagents
  unless the user asks.
- Budgets: one brief per task; read source in batches of at most 600
  lines; keep each tool output under 12,000 tokens (prefer 4,000); build
  logs to a file, then show errors and the last 40 lines.
- Working records live in `.sdd/agent-assist/` (local, excluded from git by
  `task-brief.ps1`). Evidence goes to
  `planning/gui/validation/agent-assist/`.
- Branch `agent-assist` from `main`. The user owns any dirty baseline. No
  merge, push, publish, install or uninstall.
- Checkpoints after Tasks 6, 16 and 22 stop for user approval. Approval is
  never inferred from elapsed time.
- Fix-ledger rule: anything found broken outside the card's scope goes to
  `planning/gui/fix-ledger.md` and the report's "Recorded for fixing".

## Controller prompt

```
You coordinate planning/gui/archive/agent-assist/tasks.md. For task N:
1. Record BASE = git rev-parse HEAD.
2. Run scripts/sdd/task-brief.ps1 -Task N -Plan planning/gui/archive/agent-assist/tasks.md -Workspace .sdd/agent-assist
3. Give the brief path to the implementer with the implementer prompt.
4. When it reports, give BASE, HEAD and the brief to the reviewer.
5. If the reviewer finds blocking issues, send them back once; a second
   failure stops for the user.
6. Copy the report's "Recorded for fixing" list into your session summary.
Stop at Tasks 6, 16 and 22 for the user.
```

## Implementer prompt

```
Read the brief at <path> and nothing from the plan beyond it. Read only the
anchors it lists. Implement the card, build with the pinned Windows kit,
run the listed tests and routes, copy changed executables to bin/ and
check each with cmp. Commit once. Report: files, tests and routes with pass
counts, bin/ files, deviations from the card, and "Recorded for fixing"
(entries you added to planning/gui/fix-ledger.md, or "None").
```

## Reviewer prompt

```
Review git diff BASE..HEAD against the brief at <path>. Check: the card's
interfaces exactly; Global Constraints (no OS input synthesis, tutorial
player never acts, engine through Shell::dispatch, Design through the undo
stack, protocol unchanged); tests cover the stated cases; tools.csv rows
for new tools; bin/ copies. One line per finding with file:line, severity
and fix. Confirm the report's "Recorded for fixing" list matches the ledger
diff.
```
