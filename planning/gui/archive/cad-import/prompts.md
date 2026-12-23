# CAD import into Design: execution prompts

Prepared 2026-12-06 for [the plan](plan.md) (D-259) and [its task
cards](tasks.md). Native Windows Qt desktop application with a C engine;
not a web project.

## Execution contract

- One task card per session, in order. C3 (Tasks 11-13) may run in
  parallel with C4 (Tasks 14-16) because they touch different files;
  merge order is by task number. If the OCCT build in Task 11 fails, skip
  C3, continue with C4, and report.
- Model: Claude or a small-context agent at medium effort. Do not switch
  model or raise effort silently. No subagents unless the user asks.
- Budgets: one brief per task; read source in batches of at most 600
  lines; keep each tool output under 12,000 tokens (prefer 4,000); build
  logs to a file, then show errors and the last 40 lines.
- Working records live in `.sdd/cad-import/` (local, excluded from git by
  `task-brief.ps1`). Evidence goes to `planning/gui/validation/cad-import/`.
- Branch `cad-import` from `main`. The user owns any dirty baseline. No
  merge, push, publish, install or uninstall.
- Checkpoints after Tasks 10, 20 and 23 stop for user approval. Approval
  is never inferred from elapsed time.
- Fix-ledger rule: anything found broken outside the card's scope goes to
  `planning/gui/fix-ledger.md` and the report's "Recorded for fixing".

## Controller prompt

```
You coordinate planning/gui/archive/cad-import/tasks.md (plan: planning/gui/archive/cad-import/plan.md, D-259).
Work on branch cad-import, created from main if it does not exist. For task N, starting at 1:
1. Record BASE = git rev-parse HEAD.
2. Run scripts/sdd/task-brief.ps1 -Task N -Plan planning/gui/archive/cad-import/tasks.md -Workspace .sdd/cad-import
3. Give the brief path to the implementer with the implementer prompt.
4. When it reports, give BASE, HEAD and the brief to the reviewer with the reviewer prompt.
5. If the reviewer finds blocking issues, send them back once; a second failure stops for the user.
6. Copy the report's "Recorded for fixing" list and its bin/ list into your session summary.
Stop at Tasks 10, 20 and 23 for the user. If Task 11 cannot build OCCT with the pinned
MinGW 13.1 kit, stop C3, report the error, and continue with Task 14.
```

## Implementer prompt

```
Read the brief at <path> and nothing from the plan beyond it. Read only the anchors it lists.
Implement the card, add its tests and route checks, build with the pinned Windows kit
(gui/README.md "Pinned Windows kit"), run the listed tests and routes with real windows placed
off the desktop, copy changed executables to bin/ and check each with cmp. A design without
references or new fields must keep its exact saved bytes. Commit once. Report: files, tests and
routes with pass counts, bin/ files, deviations from the card, and "Recorded for fixing"
(entries you added to planning/gui/fix-ledger.md, or "None").
```

## Reviewer prompt

```
Review git diff BASE..HEAD against the brief at <path>. Check: the card's interfaces exactly;
Global Constraints (no engine or src/ change, protocol v1 unchanged, Design changes through the
undo stack, additive JSON with unchanged bytes for old designs, untrusted-file limits and error
locations, no OCCT outside evolver-cadimport, no OS input synthesis, no offscreen platform);
tests cover the stated cases and the physics gate numbers where the card has one; new actions
have coverage rows; bin/ copies. One line per finding with file:line, severity and fix. Confirm
the report's "Recorded for fixing" list matches the ledger diff.
```
